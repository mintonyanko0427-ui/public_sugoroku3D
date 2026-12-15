#include "game.h"

#include "config.h"
#include "battle.h"
#include "map.h"
#include "inventory.h"
#include "player.h"
#include "scene.h"
#include "turn.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

void game_reset(GameState *game) {
    *game = (GameState){.scene.selected_player_count = 1};
    for (int i = 0; i < MAX_PLAYERS; i++)
        player_init(&game->players[i], i);
    scene_change(&game->scene, SCENE_MAP);
    game->turn.phase=PHASE_ROLL;
    for(int i=0;i<MAX_PLAYERS;i++)game->turn.order[i]=i;
}

void game_restart(GameState *game) {
    int count=game->scene.selected_player_count;
    int humans=game->human_players;
    int round=game->turn.roll_round;
    bool jobs_started=game->jobs_started;
    Player roster[MAX_PLAYERS];
    memcpy(roster,game->players,sizeof roster);
    game_reset(game);
    game->scene.selected_player_count=count;
    game->human_players=humans;
    game->turn.roll_round=round+1;
    game->jobs_started=jobs_started;
    for(int i=0;i<MAX_PLAYERS;i++){
        game->players[i].job_id=roster[i].job_id;
        memcpy(game->players[i].name,roster[i].name,sizeof roster[i].name);
    }
}

int game_job_owner(const GameState *game,JobKind job){
    if(job<JOB_HERO || job>=JOB_COUNT)return -1;
    for(int i=0;i<game_human_count(game);i++)
        if(game->players[i].job_id==job)return i;
    return -1;
}

static JobKind next_free_job(int preference,unsigned taken){
    for(int offset=0;offset<JOB_COUNT;offset++){
        JobKind job=(JobKind)((preference+offset)%JOB_COUNT);
        if(!(taken&(1u<<job)))return job;
    }
    return JOB_UNSET;
}

JobKind game_suggest_job(const GameState *game,int seat){
    if(seat<0 || seat>=game->scene.selected_player_count)return JOB_UNSET;
    int humans=game_human_count(game);
    unsigned taken=0;
    for(int i=0;i<humans;i++){
        JobKind job=game->players[i].job_id;
        if(job<JOB_HERO || job>=JOB_COUNT)continue;
        if(i==seat)return job;
        taken|=1u<<job;
    }
    if(seat<humans)return next_free_job(seat,taken);
    // CPU previews reserve jobs behind humans. Allocate in seat order.
    JobKind job=JOB_UNSET;
    for(int i=humans;i<=seat;i++){
        job=next_free_job(i,taken);
        if(job==JOB_UNSET)break;
        taken|=1u<<job;
    }
    return job;
}

static void assign_cpu_jobs(GameState *game){
    for(int i=game_human_count(game);i<game->scene.selected_player_count;i++)
        game->players[i].job_id=game_suggest_job(game,i);
}

void game_add_npcs(GameState *game,int humans){
    game->human_players=humans;
    game->scene.selected_player_count=MAX_PLAYERS;
    assign_cpu_jobs(game);
}

bool game_jobs_ready(const GameState *game) {
    for(int i=0;i<game->scene.selected_player_count;i++)
        if(game->players[i].job_id==JOB_UNSET)return false;
    return true;
}

size_t game_copy_player_name(char dest[PLAYER_NAME_BYTES],const char *text){
    const unsigned char *read=(const unsigned char *)text;
    size_t bytes=0;
    for(int chars=0;*read && chars<PLAYER_NAME_LENGTH;){
        unsigned lead=*read;
        int width=lead<0x80?1:lead>=0xc2 && lead<=0xdf?2:
                  lead>=0xe0 && lead<=0xef?3:lead>=0xf0 && lead<=0xf4?4:0;
        if(!width){read++;continue;}
        unsigned scalar=lead & (0xffu>>(width==1?1:width+1));
        int i=1;
        for(;i<width && (read[i]&0xc0)==0x80;i++)scalar=(scalar<<6)|(read[i]&0x3f);
        if(i!=width){read+=i;continue;}
        static const unsigned minimum[]={0,0,0x80,0x800,0x10000};
        if(scalar>=minimum[width] && scalar<=0x10ffff &&
           (scalar<0xd800 || scalar>0xdfff) &&
           !(scalar<0x20 || (scalar>=0x7f && scalar<=0x9f) ||
             (scalar>=0x200b && scalar<=0x200f) ||
             (scalar>=0x2028 && scalar<=0x202e) ||
             (scalar>=0x2060 && scalar<=0x206f) || scalar==0xfeff)){
            memmove(dest+bytes,read,(size_t)width);
            bytes+=(size_t)width;
            chars++;
        }
        read+=width;
    }
    memset(dest+bytes,0,PLAYER_NAME_BYTES-bytes);
    return bytes;
}

bool game_confirm_job(GameState *game,int seat,JobKind job,const char *name){
    if(game->jobs_started || seat<0 || seat>=game_human_count(game) ||
       job<JOB_HERO || job>=JOB_COUNT || game_job_owner(game,job)>=0 ||
       game->players[seat].job_id!=JOB_UNSET)return false;
    game->players[seat].job_id=job;
    game_copy_player_name(game->players[seat].name,name);
    assign_cpu_jobs(game);
    return true;
}

void game_release_job(GameState *game,int seat){
    if(game->jobs_started || seat<0 || seat>=game_human_count(game))return;
    game->players[seat].job_id=JOB_UNSET;
    memset(game->players[seat].name,0,sizeof game->players[seat].name);
    assign_cpu_jobs(game);
}

bool game_start_jobs(GameState *game){
    if(game->jobs_started || !game_jobs_ready(game))return false;
    game->jobs_started=true;
    return true;
}

static void enter_battle(GameState *game,bool boss,uint32_t now) {
    game->game_over=game->victory=false;
    game->turn.phase=PHASE_BATTLE;
    scene_change(&game->scene,boss?SCENE_BOSS:SCENE_BATTLE);
    battle_start(game,boss,now);
}

static void finish_stage(GameState *game,bool victory) {
    game->turn.steps_left=0;
    game->turn.phase=PHASE_RESULT;
    game->game_over=true;
    game->victory=victory;
    scene_change(&game->scene,SCENE_RESULT);
}

static void finish_turn(GameState *game) {
    TurnState *turn=&game->turn;
    memset(turn->has_rolled,0,sizeof turn->has_rolled);
    memset(turn->roll_faces,0,sizeof turn->roll_faces);
    turn->roll_round++;
    turn->phase=PHASE_ROLL;
    turn->shop_pending=0;
    turn->item_used_mask=turn->dice_prepared_mask=0;
}

static void arrive_on_tile(GameState *game,uint32_t now){
    TileType type=map_landing_type(game->map.vehicle_position);
    TurnState *turn=&game->turn;
    if(turn->steps_left>0){
        turn->phase=PHASE_MOVE;
        return;
    }
    bool reset=false;
    if(type==TILE_HAPPENING){
        reset=turn->minigame_tiles>0 && turn->color_tiles>0;
        type=turn->minigame_tiles>0?(rand()%2?TILE_RED:TILE_BLUE):TILE_MINIGAME;
    }
    if(type==TILE_MINIGAME){
        turn->minigame_tiles++;
        turn->phase=PHASE_MINIGAME;
        return;
    }
    if(type==TILE_BATTLE){
        enter_battle(game,false,now);
        return;
    }
    if(type==TILE_BLUE || type==TILE_RED){
        int coins=type==TILE_BLUE?2+rand()%3:-(1+rand()%2);
        int hp=type==TILE_RED?-(1+rand()%3):0;
        for(int i=0;i<game->scene.selected_player_count;i++){
            Player *p=&game->players[i];
            long long total=(long long)p->coins+coins;
            p->coins=total>INT_MAX?INT_MAX:total<0?0:(int)total;
            p->hp=p->hp < -hp ? 0 : p->hp+hp;
        }
        if(reset)turn->minigame_tiles=turn->color_tiles=0;
        else turn->color_tiles++;
        turn->coin_delta=coins;
        turn->hp_delta=hp;
        turn->effect_seat=BOARD_EFFECT_ALL;
        turn->effect_serial++;
    }
    finish_turn(game);
}

void game_confirm(GameState *game, uint32_t now) {
    if (game->scene.current == SCENE_RESULT) {
        if(!game->victory)enter_battle(game,true,now);
        else game_restart(game);
    }else game_roll_choice(game,0,0,now);
}

bool game_can_roll(const GameState *game,int seat){
    return game->turn.phase==PHASE_ROLL && seat>=0 &&
           seat<game->scene.selected_player_count && !game->turn.has_rolled[seat];
}

bool game_roll_choice(GameState *game,int seat,int extra,uint32_t now){
    if(!game_can_roll(game,seat) || extra<0 || extra>=BOARD_MAX_DICE)return false;
    if(extra && !inventory_action(game,seat,SHOP_USE,extra==1?SHOP_DOUBLE_DICE:SHOP_TRIPLE_DICE))
        return false;
    TurnState *turn=&game->turn;
    turn_roll(turn,seat);
    int total=0;
    for(int i=0;i<game->scene.selected_player_count;i++){
        if(!turn->has_rolled[i])return true;
        total+=turn->roll_values[i];
    }
    turn->steps_left=total;
    turn->last_step_ms=now;
    turn->dice_pending=true;
    turn->phase=PHASE_MOVE;
    return true;
}

void game_update(GameState *game, uint32_t now) {
    TurnState *turn = &game->turn;
    if(turn->phase==PHASE_SHOP){
        if(now-turn->last_step_ms>=720){
            for(int shopper=game_human_count(game);shopper<game->scene.selected_player_count;shopper++){
                if(!(turn->shop_pending&(1u<<shopper)))continue;
                Player *player=&game->players[shopper];
                if(player->hp<player->max_hp/2)
                    inventory_action(game,shopper,SHOP_BUY,SHOP_POTION);
                inventory_action(game,shopper,SHOP_BUY,SHOP_WEAPON);
                if(!inventory_action(game,shopper,SHOP_BUY,SHOP_TRIPLE_DICE))
                    inventory_action(game,shopper,SHOP_BUY,SHOP_DOUBLE_DICE);
                inventory_action(game,shopper,SHOP_LEAVE,SHOP_POTION);
            }
        }
        if(!turn->shop_pending){
            arrive_on_tile(game,now);
            turn->last_step_ms=now;
        }
        return;
    }
    if(turn->phase==PHASE_ROLL){
        if(now-turn->last_step_ms>=850){
            for(int seat=game_human_count(game);seat<game->scene.selected_player_count;seat++)
                if(!game_roll_choice(game,seat,2,now) && !game_roll_choice(game,seat,1,now))
                    game_roll_choice(game,seat,0,now);
        }
        return;
    }
    if(turn->phase==PHASE_BATTLE){
        if(!battle_update(game,now))return;
        bool boss=game->battle.boss,won=game->battle.phase==BATTLE_WON;
        game->battle=(BattleState){0};
        if(boss){finish_stage(game,won);return;}
        scene_change(&game->scene,SCENE_MAP);
        turn->last_step_ms=now;
        if(turn->steps_left>0)turn->phase=PHASE_MOVE;
        else finish_turn(game);
        return;
    }
    if (!turn_step(turn, now))
        return;
    GameMap *map=&game->map;
    if (map_advance(map)) {
        turn->steps_left=0;
        enter_battle(game,true,now);
    }else if(map_landing_type(map->vehicle_position)==TILE_GATEKEEPER){
        enter_battle(game,false,now);
    }else if(map->vehicle_position==map_shop_position()){
        turn->shop_pending=(1u<<game->scene.selected_player_count)-1u;
        turn->phase=PHASE_SHOP;
    }else arrive_on_tile(game,now);
}

bool game_wants_minigame(const GameState *game){
    return game->turn.phase==PHASE_MINIGAME ||
           (game->turn.phase==PHASE_BATTLE && game->battle.phase==BATTLE_PLAYER);
}

void game_minigame_reward(int rank,int *earned_exp,int *earned_coins){
    static const int exp[]={20,15,10,7},coins[]={30,20,15,10};
    *earned_exp=exp[rank];
    *earned_coins=coins[rank];
}

void game_complete_minigame(GameState *game,const int scores[MAX_PLAYERS],uint32_t now){
    if(game->turn.phase==PHASE_BATTLE){
        int no_attack[MAX_PLAYERS]={0};
        battle_attack_result(game,scores?scores:no_attack,now);
        return;
    }
    if(game->turn.phase!=PHASE_MINIGAME)return;
    if(scores){
        for(int i=0;i<game->scene.selected_player_count;i++){
            int rank=0;
            for(int j=0;j<game->scene.selected_player_count;j++)rank+=scores[j]>scores[i];
            int exp,coins;
            game_minigame_reward(rank,&exp,&coins);
            battle_award(&game->players[i],exp,coins,false);
        }
        game_rank_order(game,scores);
    }
    finish_turn(game);
    game->turn.last_step_ms=now;
}

/* Stable insertion sort: tied scores retain the previous dice order. */
void game_rank_order(GameState *g,const int scores[MAX_PLAYERS]) {
    int n=g->scene.selected_player_count;
    for(int i=1;i<n;i++) {
        int seat=g->turn.order[i],j=i;
        while(j>0 && scores[g->turn.order[j-1]]<scores[seat]) {g->turn.order[j]=g->turn.order[j-1];j--;}
        g->turn.order[j]=seat;
    }
}
