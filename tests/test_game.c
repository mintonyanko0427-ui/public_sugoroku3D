#include "game.h"
#include "battle.h"
#include "defense.h"
#include "herb_field.h"
#include "joycon_swing.h"
#include "config.h"
#include "map.h"
#include "inventory.h"
#include "minigame.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void move_to(GameState *g,int position,int steps,uint32_t now){
    g->map.vehicle_position=position-1;
    g->turn.phase=PHASE_MOVE;
    g->turn.last_step_ms=now-STEP_MS;
    g->turn.dice_pending=false;
    g->turn.steps_left=steps;
    game_update(g,now);
}

static int find_tile(TileType type){
    for(int i=1;i<BOARD_TILE_COUNT-1;i++)
        if(map_landing_type(i)==type)return i;
    assert(false);
    return 0;
}

static void test_group_roll(void){
    GameState g;game_reset(&g);g.scene.selected_player_count=4;
    g.players[1].items[SHOP_DOUBLE_DICE]=1;
    uint32_t now=0;
    int total=0;
    const int seats[]={2,1,3,0};
    for(int tap=0;tap<4;tap++){
        int i=seats[tap];
        assert(game_can_roll(&g,i));
        assert(game_roll_choice(&g,i,i==1?1:0,now));
        assert(!game_roll_choice(&g,i,0,now));
        if(i==1){
            assert(!g.players[1].items[SHOP_DOUBLE_DICE]);
            assert(g.turn.roll_values[i]==g.turn.roll_faces[i][0]+g.turn.roll_faces[i][1]);
        }else assert(g.turn.roll_values[i]==g.turn.roll_faces[i][0]);
        assert(g.turn.has_rolled[i]);
        total+=g.turn.roll_values[i];
        if(tap<3){
            assert(g.turn.phase==PHASE_ROLL && g.turn.steps_left==0);
            game_update(&g,now+=10);
            assert(g.map.vehicle_position==0);
        }
    }
    assert(g.turn.phase==PHASE_MOVE && g.turn.steps_left==total);
    game_update(&g,now+DICE_ANIMATION_MS);
    assert(g.map.vehicle_position==0);
    game_update(&g,now+DICE_ANIMATION_MS+STEP_MS);
    assert(g.map.vehicle_position==1 && g.turn.steps_left==total-1);

    game_reset(&g);
    game_add_npcs(&g,1);
    game_update(&g,850);
    assert(g.turn.turn_number==3 && game_can_roll(&g,0) && !g.turn.steps_left);
    assert(game_roll_choice(&g,0,0,900));
    assert(g.turn.phase==PHASE_MOVE && g.turn.turn_number==4);
}

static void test_tiles(void){
    const TileType types[]={TILE_HAPPENING,TILE_MINIGAME,TILE_BATTLE,TILE_BLUE,TILE_RED,
                            TILE_START,TILE_GOAL,TILE_GATEKEEPER};
    const int expected[]={39,19,19,20,19,1,1,2};
    int counts[8]={0};
    for(int pos=0;pos<BOARD_TILE_COUNT;pos++){
        TileType type=map_landing_type(pos);
        for(int i=0;i<8;i++)if(type==types[i])counts[i]++;
    }
    for(int i=0;i<8;i++)assert(counts[i]==expected[i]);
    assert(map_landing_type(0)==TILE_START && map_landing_type(119)==TILE_GOAL);
    assert(map_landing_type(44)==TILE_GATEKEEPER && map_landing_type(89)==TILE_GATEKEEPER);
    GameState g;game_reset(&g);g.scene.selected_player_count=4;
    int orange=find_tile(TILE_MINIGAME),event=find_tile(TILE_HAPPENING);
    int blue=find_tile(TILE_BLUE),red=find_tile(TILE_RED);
    move_to(&g,blue,2,500);
    assert(!g.turn.color_tiles && g.turn.phase==PHASE_MOVE);
    move_to(&g,event,1,1000);
    assert(game_wants_minigame(&g) && g.turn.minigame_tiles==1 && g.turn.color_tiles==0);
    const int scores[]={80,100,80,30};
    game_complete_minigame(&g,scores,1100);
    assert(g.players[0].coins==70 && g.players[0].exp==15);
    assert(g.players[1].coins==80 && g.players[1].exp==20);
    assert(g.players[2].coins==70 && g.players[3].coins==60);
    assert(g.turn.order[0]==1 && g.turn.phase==PHASE_ROLL);
    move_to(&g,event,1,2000);
    assert(g.turn.phase==PHASE_ROLL && g.turn.color_tiles==1 && g.turn.minigame_tiles==1);
    assert(g.turn.effect_seat==BOARD_EFFECT_ALL);
    move_to(&g,event,1,2500);
    assert(g.turn.phase==PHASE_ROLL && !g.turn.color_tiles && !g.turn.minigame_tiles);
    int cash[4],hp[4];
    for(int i=0;i<4;i++){cash[i]=g.players[i].coins;hp[i]=g.players[i].hp;}
    move_to(&g,red,1,3000);
    for(int i=0;i<4;i++){
        assert(g.players[i].hp==hp[i]+g.turn.hp_delta);
        assert(g.players[i].coins==cash[i]+g.turn.coin_delta);
    }
    assert(g.turn.color_tiles==1 && g.turn.hp_delta<0 && g.turn.coin_delta<0);
    move_to(&g,blue,1,3500);
    assert(g.turn.color_tiles==2 && g.turn.coin_delta>=2 && !g.turn.hp_delta);
    move_to(&g,event,1,4000);
    assert(game_wants_minigame(&g) && g.turn.minigame_tiles==1 && g.turn.color_tiles==2);
    game_complete_minigame(&g,scores,4100);
    move_to(&g,event,1,4500);
    assert(!g.turn.minigame_tiles && !g.turn.color_tiles && g.turn.coin_delta!=0);
    move_to(&g,orange,1,5000);
    assert(g.turn.phase==PHASE_MINIGAME && g.turn.minigame_tiles==1);
}

static void test_rank_growth(void){
    GameState g;game_reset(&g);game_add_npcs(&g,1);
    g.players[0].exp=20;
    g.players[0].hp=34;
    move_to(&g,find_tile(TILE_MINIGAME),1,STEP_MS);
    int scores[MAX_PLAYERS]={40,30,20,10};
    game_complete_minigame(&g,scores,STEP_MS+100);
    const int expected_exp[]={10,15,10,7},expected_coins[]={80,70,65,60};
    for(int i=0;i<MAX_PLAYERS;i++){
        assert(g.players[i].exp==expected_exp[i] && g.players[i].coins==expected_coins[i]);
    }
    assert(g.players[0].level==2 && g.players[0].attack==7);
    assert(g.players[0].max_hp==120 && g.players[0].hp==54);
    /* Even a large battle reward only restores the increase in maximum HP. */
    battle_award(&g.players[0],85,0,true);
    assert(g.players[0].level==4 && g.players[0].exp==5 && g.players[0].attack==11);
    assert(g.players[0].max_hp==160 && g.players[0].hp==94);
}

static void test_shop(void){
    GameState g;game_reset(&g);g.scene.selected_player_count=2;
    g.players[0].coins=400;g.players[0].hp=25;
    int shop=map_shop_position();
    assert(shop==59 && map_landing_type(shop)==TILE_RED);
    move_to(&g,shop,4,STEP_MS);
    assert(g.turn.phase==PHASE_SHOP && g.turn.steps_left==3 && g.turn.shop_pending==3);
    for(int i=0;i<3;i++)assert(inventory_action(&g,0,SHOP_BUY,SHOP_DOUBLE_DICE));
    assert(!inventory_action(&g,0,SHOP_BUY,SHOP_TRIPLE_DICE));
    assert(inventory_action(&g,0,SHOP_BUY,SHOP_POTION));
    assert(g.players[0].hp==100 && !g.players[0].items[SHOP_POTION]);
    assert(inventory_action(&g,0,SHOP_BUY,SHOP_WEAPON));
    assert(g.players[0].attack==15 && !g.players[0].items[SHOP_WEAPON]);
    assert(inventory_count(&g.players[0])==3 && g.players[0].coins==175);
    assert(inventory_action(&g,0,SHOP_LEAVE,SHOP_POTION));
    game_update(&g,2*STEP_MS);
    assert(g.turn.phase==PHASE_SHOP && g.turn.shop_pending==2);
    assert(inventory_action(&g,1,SHOP_LEAVE,SHOP_POTION));
    game_update(&g,2*STEP_MS);
    assert(g.turn.phase==PHASE_MOVE && g.turn.steps_left==3);
    game_update(&g,3*STEP_MS);
    assert(g.map.vehicle_position==shop+1 && g.turn.steps_left==2 && g.turn.phase==PHASE_MOVE);

    /* Exactly landing on the shop applies the tile only once the last human leaves. */
    game_reset(&g);game_add_npcs(&g,1);
    for(int i=1;i<MAX_PLAYERS;i++)g.players[i].coins=130;
    move_to(&g,shop,1,STEP_MS);
    assert(g.turn.shop_pending==15 && !g.turn.steps_left && !g.turn.color_tiles);
    game_update(&g,2000);
    assert(g.turn.shop_pending==1 && g.turn.phase==PHASE_SHOP && !g.turn.color_tiles);
    for(int i=1;i<MAX_PLAYERS;i++){
        assert(g.players[i].attack==15 && g.players[i].coins==15);
        assert(g.players[i].items[SHOP_TRIPLE_DICE]==1);
    }
    assert(inventory_action(&g,0,SHOP_LEAVE,SHOP_POTION));
    game_update(&g,2100);
    assert(g.turn.phase==PHASE_ROLL && g.turn.color_tiles==1 && g.turn.hp_delta<0);
    for(int i=0;i<MAX_PLAYERS;i++)assert(g.players[i].hp==100+g.turn.hp_delta);
    game_update(&g,3000);
    assert(g.turn.color_tiles==1 && game_can_roll(&g,0));
    for(int i=1;i<MAX_PLAYERS;i++){
        assert(g.turn.has_rolled[i] && !inventory_count(&g.players[i]));
        assert(g.turn.roll_faces[i][2]>0);
    }
}

static void test_battle(void){
    for(int win=0;win<=1;win++){
        GameState g;game_reset(&g);g.scene.selected_player_count=2;
        int position=find_tile(TILE_BATTLE);
        move_to(&g,position,2,STEP_MS);
        assert(g.turn.phase==PHASE_MOVE);
        move_to(&g,position,1,2*STEP_MS);
        assert(g.turn.phase==PHASE_BATTLE && g.battle.phase==BATTLE_INTRO);
        assert(g.battle.attack>=23 && g.battle.attack<=30);
        uint32_t now=2*STEP_MS+BATTLE_INTRO_MS;
        game_update(&g,now);
        int starting_hp=g.battle.hp;
        game_update(&g,now+=1500);
        assert(g.battle.hp==starting_hp && game_wants_minigame(&g));
        int scores[MAX_PLAYERS]={win?100:15,win?100:0};
        int reward=g.battle.reward_coins,exp=g.battle.reward_exp;
        game_complete_minigame(&g,scores,now);
        assert(g.battle.phase==BATTLE_DEFENSE_COUNTDOWN && g.battle.hp<starting_hp);
        int aimed_damage=(g.battle.attack*g.battle.hp+g.battle.max_hp-1)/g.battle.max_hp;
        defense_start(&g.battle.defense,DEFENSE_PARRY,1,3,2,now);
        assert(!battle_defense_input(&g,0,1,g.battle.defense.seed,DEFENSE_CONFIRM,now));
        game_update(&g,now+BATTLE_CUE_MS-1);
        assert(battle_preparing_defense(&g.battle) && g.battle.defense.elapsed==0);
        game_update(&g,now+=BATTLE_CUE_MS);
        assert(battle_defending(&g.battle));
        game_update(&g,now+=g.battle.defense.duration);
        assert(g.battle.phase==(win?BATTLE_WON:BATTLE_LOST));
        assert(g.players[0].hp==100-aimed_damage && g.players[1].hp==100-aimed_damage);
        assert(g.players[0].coins==50+(win?reward:reward/2));
        assert(g.players[1].exp==(win?exp:exp/2));
        game_update(&g,now+BATTLE_RESULT_MS);
        assert(g.turn.phase==PHASE_ROLL);
    }
    GameState boss;game_reset(&boss);
    boss.scene.selected_player_count=4;
    move_to(&boss,BOARD_TILE_COUNT-1,4,STEP_MS);
    assert(boss.turn.phase==PHASE_BATTLE && boss.battle.boss && !boss.turn.steps_left);
    assert(boss.battle.hp==328 && boss.battle.attack==38);
    uint32_t now=STEP_MS+BATTLE_INTRO_MS;
    assert(!battle_update(&boss,now) && game_wants_minigame(&boss));
    int scores[MAX_PLAYERS]={60,60,60,60};
    game_complete_minigame(&boss,scores,now);
    assert(boss.battle.hp==288 && boss.battle.phase==BATTLE_DEFENSE_COUNTDOWN);
    battle_update(&boss,now+=BATTLE_CUE_MS);
    battle_update(&boss,now+=boss.battle.defense.duration);
    assert(game_wants_minigame(&boss) && boss.battle.hp==288);
    boss.players[0].attack=200;
    game_complete_minigame(&boss,scores,now);
    assert(!boss.battle.hp && boss.battle.phase==BATTLE_WON);
    GameState gate;
    for(int position=44;position<=89;position+=45){
        game_reset(&gate);
        move_to(&gate,position,3,STEP_MS);
        assert(gate.turn.phase==PHASE_BATTLE && !gate.battle.boss && gate.turn.steps_left==2);
        gate.battle.phase=BATTLE_LOST;
        game_update(&gate,STEP_MS+BATTLE_RESULT_MS);
        assert(gate.turn.phase==PHASE_MOVE && gate.turn.steps_left==2);
        game_update(&gate,2*STEP_MS+BATTLE_RESULT_MS);
        assert(gate.map.vehicle_position==position+1 && gate.turn.steps_left==1);
        assert(gate.battle.phase==BATTLE_OFF);
        game_restart(&gate);
    }
}

static void test_combat_attacks(void){
    MiniRound rounds[MAX_PLAYERS];
    const InputState swing={.confirm=true};
    combat_start_rounds(rounds,MAX_PLAYERS,MINI_ATTACK_CUT,0);
    combat_step(&rounds[0],swing,1.85f);
    combat_step(&rounds[1],swing,1.45f);
    assert(fabsf(combat_ring_scale(1.85f)-1)<.0001f && rounds[0].score==100 && rounds[1].score==0);
    assert(!rounds[0].done && rounds[0].attack.finished_at>=0);
    combat_update(&rounds[0],1.2f);
    assert(rounds[0].done);

    combat_start_rounds(rounds,MAX_PLAYERS,MINI_ATTACK_CHARGE,0);
    for(int i=0;i<12;i++)combat_step(&rounds[0],swing,.15f);
    assert(rounds[0].elapsed<3 && rounds[0].score==100 && rounds[0].attack.progress==12);
    combat_input(&rounds[0],swing,rounds[0].elapsed+.02f);
    assert(rounds[0].attack.progress==12);
    combat_update(&rounds[0],1.3f);
    assert(rounds[0].attack.finished_at==3 && !rounds[0].done);
    combat_update(&rounds[0],1.2f);
    assert(rounds[0].done);
    combat_input(&rounds[1],swing,3);
    assert(!rounds[1].score);

    combat_start_rounds(rounds,MAX_PLAYERS,MINI_ATTACK_PRESS,1);
    assert(rounds[0].attack.length==4 && rounds[3].attack.arrows[3]==rounds[0].attack.arrows[3]);
    AttackRound *attack=&rounds[0].attack;
    attack->arrows[0]=attack->arrows[1]=ATTACK_UP;
    const InputState up={.up=true};
    combat_step(&rounds[0],up,.1f);
    combat_step(&rounds[0],up,.1f);
    assert(attack->progress==1);
    combat_step(&rounds[0],(InputState){0},.1f);
    combat_step(&rounds[0],up,.1f);
    assert(attack->progress==2);
    InputState wrong=attack->arrows[2]==ATTACK_RIGHT?(InputState){.left=true}:(InputState){.right=true};
    combat_step(&rounds[0],wrong,.1f);
    assert(attack->progress==0 && rounds[0].score==0);
}

static void test_defense_rules(void){
    DefenseState d;
    defense_start(&d,DEFENSE_PARRY,1,3,2,0);
    for(int wave=0;wave<DEFENSE_WAVES;wave++){
        DefenseAttack attack=defense_attack(&d,wave);
        defense_input(&d,0,DEFENSE_CONFIRM,attack.cue_ms-1);
        assert(!(d.defended_mask&1));
        defense_input(&d,0,DEFENSE_CONFIRM,attack.cue_ms);
        assert((d.defended_mask&1) && d.pawns[0].locked_at==attack.cue_ms);
        defense_input(&d,1,DEFENSE_CONFIRM,attack.settle_ms);
        assert(d.pawns[1].hits==wave+1);
    }
    assert(defense_update(&d,d.duration));
    assert(defense_damage(&d,0,DEFENSE_BOSS_ATTACK)==0);
    assert(defense_damage(&d,1,DEFENSE_BOSS_ATTACK)==DEFENSE_BOSS_ATTACK);

    defense_start(&d,DEFENSE_GUARD,2,3,2,100);
    for(int wave=0;wave<DEFENSE_WAVES;wave++){
        DefenseAttack attack=defense_attack(&d,wave);
        int wrong=attack.direction==DEFENSE_GUARD_UP?DEFENSE_GUARD_DOWN:DEFENSE_GUARD_UP;
        assert(attack.impact_ms-attack.cue_ms==2500);
        defense_input(&d,0,attack.direction,100+attack.cue_ms-1);
        defense_input(&d,0,wrong,100+attack.cue_ms);
        defense_input(&d,0,DEFENSE_CONFIRM|DEFENSE_UP,100+attack.cue_ms+50);
        assert(!d.defended_mask);
        defense_input(&d,0,attack.direction,100+attack.impact_ms-1);
        defense_input(&d,1,attack.direction,100+attack.impact_ms);
        assert((d.defended_mask&1) && d.pawns[1].hits==wave+1);
    }
    assert(defense_update(&d,100+d.duration) && d.pawns[0].hits==0);

    defense_start(&d,DEFENSE_DODGE,3,3,2,0);
    DefenseAttack attack=defense_attack(&d,0);
    assert(attack.impact_ms-attack.cue_ms==2500);
    defense_update(&d,attack.cue_ms-1);
    assert(!d.warning_mask);
    defense_update(&d,attack.cue_ms);
    DefensePoint mark=d.warned[0];
    assert(d.warning_mask==3 && mark.x==d.pawns[0].x && mark.y==d.pawns[0].y);
    for(int t=attack.cue_ms;t<attack.cue_ms+800;t+=20)
        defense_input(&d,0,DEFENSE_UP,t);
    assert(d.warned[0].x==mark.x && d.warned[0].y==mark.y && d.pawns[0].y<mark.y);
    defense_update(&d,attack.impact_ms);
    assert(d.pawns[0].hits==0 && d.pawns[1].hits==1 && (d.defended_mask&1));

    JoyconSwing swing={.age_ms=2000};
    for(int i=0;i<60;i++)assert(!joycon_swing_sample(&swing,2.5f,0,0));
    assert(!joycon_swing_sample(&swing,15,0,0));
    assert(!joycon_swing_sample(&swing,0,0,0));
    int events=0;
    for(int i=0;i<8;i++)events+=joycon_swing_sample(&swing,0,4.1f,0);
    assert(events==(JOYCON_PARRY_SWING|JOYCON_TIMBER_SWING));
    assert(joycon_guard_direction(swing.last_direction[0],swing.last_direction[1],swing.last_direction[2])=='i');
    assert(joycon_guard_direction(0,-1,0)=='k' && joycon_guard_direction(0,0,-1)=='j');
    assert(joycon_guard_direction(0,0,1)=='l' && !joycon_guard_direction(0,.7f,.7f));
}

static void test_board_minigame_rotation(void) {
    GameState game;
    game_reset(&game);
    const unsigned all=(1u<<MINI_STANDARD_COUNT)-1;
    for(int cycle=0;cycle<3;cycle++){
        unsigned seen=0;
        for(int i=0;i<MINI_STANDARD_COUNT;i++){
            MiniKind kind=minigame_pick_board(&game.turn.played_minigames);
            assert(kind>=0 && kind<MINI_STANDARD_COUNT && !(seen&(1u<<kind)));
            seen|=1u<<kind;
        }
        assert(seen==all);
    }
    game_restart(&game);
    assert(game.turn.played_minigames==0);
}

int main(void){
    test_group_roll();
    test_tiles();
    test_rank_growth();
    test_shop();
    test_battle();
    test_defense_rules();
    test_combat_attacks();
    test_board_minigame_rotation();
    puts("Group rolls, original tile counts, both gatekeepers, goal, landing effects, defenses and 3D attacks passed.");
}
