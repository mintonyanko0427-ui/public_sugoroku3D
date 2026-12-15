#include "battle.h"
#include "game.h"
#include "map.h"
#include "config.h"
#include "npc.h"
#include "defense.h"
#include "player.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int min,max; } Range;
typedef struct { Range hp,attack,exp,coins; } EnemyStats;

static const EnemyStats enemies[STAGE_COUNT]={
    [STAGE_FIRST_GRASSLAND]={{15,20},{15,20},{10,12},{3,4}},
    [STAGE_DESERT]={{40,60},{25,35},{13,15},{5,7}},
    [STAGE_JUNGLE]={{60,90},{40,50},{23,27},{13,17}},
    [STAGE_LAVA]={{90,120},{60,80},{100,150},{25,28}},
};

bool battle_on_tile(int position) {
    TileType type=map_landing_type(position);
    return type==TILE_BATTLE || type==TILE_GATEKEEPER;
}

static int roll_range(Range range) {
    return range.min+rand()%(range.max-range.min+1);
}

static bool party_alive(const GameState *game) {
    for(int i=0;i<game->scene.selected_player_count;i++)
        if(game->players[i].hp>0)return true;
    return false;
}

static void write_log(BattleState *battle,BattleLogKind kind,int seat,int amount) {
    if(battle->log_count==BATTLE_LOG_LENGTH){
        memmove(battle->log,battle->log+1,(BATTLE_LOG_LENGTH-1)*sizeof *battle->log);
        battle->log_count--;
    }
    battle->log[battle->log_count++]=(BattleLog){kind,seat,amount};
    battle->sequence++;
}

static int add_up_to(int value,int increase,int limit) {
    return increase>=limit-value?limit:value+increase;
}

void battle_award(Player *p,int exp,int coins,bool heal_on_win) {
    int previous_level=p->level,previous_max_hp=p->max_hp;
    long long experience=(long long)p->exp+exp;
    long long next=player_exp_to_next_level(p);
    while(experience>=next && p->level<INT_MAX){
        experience-=next;
        p->level++;
        p->max_hp=add_up_to(p->max_hp,20,INT_MAX);
        p->attack=add_up_to(p->attack,2,INT_MAX);
        next=player_exp_to_next_level(p);
    }
    p->exp=(int)(experience>INT_MAX?INT_MAX:experience);
    p->coins=add_up_to(p->coins,coins,INT_MAX);
    int recovery=p->level>previous_level?p->max_hp-previous_max_hp:
                 (heal_on_win?p->max_hp/3:0);
    p->hp=add_up_to(p->hp,recovery,p->max_hp);
}

static void restore_half(GameState *game) {
    for(int i=0;i<game->scene.selected_player_count;i++)
        game->players[i].hp=(int)(((long long)game->players[i].max_hp+1)/2);
}

void battle_start(GameState *game,bool boss,uint32_t now) {
    BattleState *battle=&game->battle;
    BattleState encounter={.phase=BATTLE_INTRO,.boss=boss,.actor=-1,.last_ms=now};
    *battle=encounter;
    if(boss){
        battle->enemy=ENEMY_KING;
        battle->hp=2*(80+28*(game->scene.selected_player_count-1));
        battle->attack=DEFENSE_BOSS_ATTACK;
    }else{
        static const EnemyKind by_stage[]={ENEMY_SLIME,ENEMY_SLIME,ENEMY_REAPER,ENEMY_GOLEM,ENEMY_DARK_KING,ENEMY_DARK_KING};
        int position=game->map.vehicle_position;
        StageType area=map_area(position);
        battle->enemy=by_stage[area];
        if(area==STAGE_JUNGLE){
            int earlier=0;
            for(int i=1;i<position;i++)
                earlier+=map_area(i)==area && battle_on_tile(i);
            if(earlier%2)battle->enemy=ENEMY_BLUE_GHOST;
        }
        StageType tier=area;
        if(tier==STAGE_STARTING_TOWN)tier=STAGE_FIRST_GRASSLAND;
        if(tier==STAGE_DEMON_CASTLE)tier=STAGE_LAVA;
        EnemyStats stats=enemies[tier];
        battle->hp=roll_range(stats.hp);
        battle->attack=roll_range(stats.attack);
        battle->reward_exp=roll_range(stats.exp);
        battle->reward_coins=roll_range(stats.coins);
    }
    battle->attack=(3*battle->attack+1)/2;
    battle->max_hp=battle->hp;
    if(!party_alive(game))restore_half(game);
    write_log(battle,BATTLE_LOG_START,-1,0);
}

static void battle_reward(GameState *game,bool defeated,uint32_t now){
    BattleState *b=&game->battle;
    int exp=defeated?b->reward_exp:b->reward_exp/2;
    int coins=defeated?b->reward_coins:b->reward_coins/2;
    if(!b->boss){
        for(int i=0;i<game->scene.selected_player_count;i++)
            battle_award(&game->players[i],exp,coins,defeated);
        write_log(b,BATTLE_LOG_EXP,-1,exp);
        write_log(b,BATTLE_LOG_COINS,-1,coins);
    }
    b->phase=defeated?BATTLE_WON:BATTLE_LOST;
    write_log(b,defeated?BATTLE_LOG_WIN:BATTLE_LOG_LOSS,-1,0);
    b->last_ms=now;
}

void battle_attack_result(GameState *game,const int scores[MAX_PLAYERS],uint32_t now){
    BattleState *b=&game->battle;
    if(b->phase!=BATTLE_PLAYER)return;
    for(int i=0;i<game->scene.selected_player_count && b->hp>0;i++){
        const Player *p=&game->players[i];
        if(p->hp<=0 || scores[i]<=0)continue;
        int score=scores[i]>100?100:scores[i];
        long long hit=(long long)p->attack*score/30;
        int damage=hit>=b->hp?b->hp:hit>0?(int)hit:1;
        b->hp-=damage;
        write_log(b,p->job_id==JOB_MAGE?BATTLE_LOG_MAGIC:BATTLE_LOG_ATTACK,i,damage);
    }
    if(!b->hp && b->boss){battle_reward(game,true,now);return;}
    int mask=0;
    int count=game->scene.selected_player_count;
    for(int i=0;i<count;i++)if(game->players[i].hp>0)mask|=1<<i;
    if(!mask){battle_reward(game,false,now);return;}
    int serial=b->defense.serial+1;
    DefenseKind kind=b->boss?(DefenseKind)((serial-1)%DEFENSE_COUNT):
        (DefenseKind)((map_area(game->map.vehicle_position)+game->map.vehicle_position)%DEFENSE_COUNT);
    defense_start(&b->defense,kind,serial,mask,count,now);
    b->phase=BATTLE_DEFENSE_COUNTDOWN;
    b->defense_countdown_ms=BATTLE_CUE_MS;
    b->last_ms=now;
}

static void finish_defense(GameState *game,uint32_t now){
    BattleState *b=&game->battle;
    DefenseState *d=&b->defense;
    int attack=b->boss?b->attack:(b->attack*b->hp+b->max_hp-1)/b->max_hp;
    for(int i=0;i<game->scene.selected_player_count;i++){
        if(!(d->active_mask&(1<<i)))continue;
        Player *p=&game->players[i];
        int damage=defense_damage(d,i,attack);
        if(damage>p->hp)damage=p->hp;
        p->hp-=damage;
        write_log(b,damage?BATTLE_LOG_HIT:BATTLE_LOG_EVADE,i,damage);
    }
    if(!b->boss || !party_alive(game)){
        battle_reward(game,b->hp==0,now);
        return;
    }
    b->phase=BATTLE_PLAYER;
    b->last_ms=now;
}

bool battle_update(GameState *game,uint32_t now){
    BattleState *b=&game->battle;
    uint32_t elapsed=now-b->last_ms;
    switch(b->phase){
    case BATTLE_INTRO:
        if(elapsed>=BATTLE_INTRO_MS)b->phase=BATTLE_PLAYER;
        break;
    case BATTLE_DEFENSE_COUNTDOWN:
        if(elapsed>=BATTLE_CUE_MS){
            b->defense_countdown_ms=0;
            b->phase=BATTLE_ENEMY;
            b->defense.started=now;
        }else b->defense_countdown_ms=BATTLE_CUE_MS-(int)elapsed;
        break;
    case BATTLE_ENEMY:
        for(int i=game_human_count(game);i<game->scene.selected_player_count;i++)
            defense_input(&b->defense,i,npc_defense(&b->defense,i,now),now);
        if(defense_update(&b->defense,now))finish_defense(game,now);
        break;
    case BATTLE_WON: case BATTLE_LOST:
        if(elapsed<BATTLE_RESULT_MS)return false;
        if(!party_alive(game))restore_half(game);
        return true;
    case BATTLE_OFF: case BATTLE_PLAYER: break;
    }
    return false;
}

bool battle_defense_input(GameState *game,int seat,int serial,int seed,int flags,uint32_t now){
    BattleState *battle=&game->battle;
    DefenseState *d=&battle->defense;
    if(game->turn.phase!=PHASE_BATTLE || seat<0 || seat>=MAX_PLAYERS ||
       serial!=d->serial || seed!=d->seed || !(d->active_mask&(1<<seat)))return false;
    if(!battle_defending(battle) || flags<0 || flags>DEFENSE_CONTROL_MASK)return false;
    defense_input(d,seat,flags,now);
    return true;
}
