#include "network.h"
#include "protocol.h"
#include "game.h"
#include "inventory.h"
#include "config.h"
#include "battle.h"
#include "defense.h"
#include "map.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Network host,client[MAX_PLAYERS];
static GameState board,copy[MAX_PLAYERS];
static int humans,players;
static uint32_t now;

static void pump(uint32_t advance){
    now+=advance;
    assert(network_tick(&host,&board,false,now));
    for(int i=0;i<humans;i++)assert(network_tick(&client[i],&copy[i],false,now));
}

static void sync(uint32_t advance){
    pump(advance);
    int64_t deadline=net_now()+3000;
    for(;;){
        bool ready=host.ready==humans;
        for(int i=0;i<humans;i++)
            ready&=client[i].revision==host.revision &&
                   client[i].mini.epoch==host.mini.epoch &&
                   client[i].mini.phase==host.mini.phase;
        if(ready)return;
        assert(net_now()<deadline);
        pump(0);
    }
}

static void begin(int count,int port,bool npc){
    humans=count;players=npc?MAX_PLAYERS:count;now=0;
    game_reset(&board);
    assert(network_server(&host,count,port));
    host.fill_npcs=npc;
    for(int i=0;i<count;i++){
        game_reset(&copy[i]);
        assert(network_open(&client[i],"127.0.0.1",count,port));
    }
    sync(0);
    assert(copy[0].scene.selected_player_count==players && game_human_count(&copy[0])==humans);
    assert(network_start_jobs(&client[0],&copy[0]));
    /* Two confirmed requests for the same job carry the same initial view. */
    const char *name="ゆうしゃ";
    for(int i=0;i<2;i++)assert(network_select_named_job(&client[i],&copy[i],JOB_HERO,name));
    int64_t deadline=net_now()+3000;
    while(game_job_owner(&board,JOB_HERO)<0){assert(net_now()<deadline);pump(0);}
    int hero=game_job_owner(&board,JOB_HERO);
    int deferred=1-hero;
    for(int i=2;i<count;i++)
        assert(network_select_job(&client[i],&copy[i],(JobKind)i));
    while(count>2 && board.players[count-1].job_id==JOB_UNSET){
        assert(net_now()<deadline);
        pump(0);
    }
    sync(1500);
    assert(!game_jobs_ready(&board) && !board.jobs_started && board.turn.turn_number==0);
    assert(board.players[deferred].job_id==JOB_UNSET);
    assert(!strcmp(copy[deferred].players[hero].name,name));
    assert(network_select_job(&client[deferred],&copy[deferred],JOB_THIEF));
    while(!game_jobs_ready(&board)){assert(net_now()<deadline);pump(0);}
    sync(1600);
    assert(!host.mini.from_board);
    assert(!board.jobs_started && !board.turn.turn_number);
    assert(network_start_jobs(&client[0],&copy[0]));
    while(!board.jobs_started){assert(net_now()<deadline);pump(0);}
    sync(0);
    assert(network_mini_command(&client[0],MINI_BOARD,0,now));
    while(!host.mini.from_board){assert(net_now()<deadline);pump(0);}
    sync(0);
    for(int i=0;i<count;i++){
        assert(client[i].mini.from_board && client[i].mini.phase==LAN_MINI_OFF);
        assert(copy[i].jobs_started && copy[i].players[deferred].job_id==JOB_THIEF);
        unsigned assigned=0;
        for(int j=0;j<players;j++){
            JobKind job=copy[i].players[j].job_id;
            assert(job>=JOB_HERO && job<JOB_COUNT && !(assigned&(1u<<job)));
            assigned|=1u<<job;
        }
    }
}

static void close_room(void){
    for(int i=0;i<humans;i++)network_close(&client[i]);
    int tries=0;
    while(network_tick(&host,&board,false,now))assert(++tries<100000);
    network_close(&host);
}

static int tile_of(TileType type){
    for(int i=1;i<map_shop_position();i++)if(map_landing_type(i)==type)return i;
    assert(false);return 0;
}

static void land(int position,int steps){
    board.turn.phase=PHASE_MOVE;
    board.turn.steps_left=steps;
    board.turn.dice_pending=false;
    board.turn.coin_delta=board.turn.hp_delta=0;
    board.turn.last_step_ms=now;
    board.map.vehicle_position=position-1;
    host.revision++;
    sync(STEP_MS);
}

static void wait_mini(MiniPhase phase){
    int64_t deadline=net_now()+3000;
    while(host.mini.phase!=phase){assert(net_now()<deadline);pump(0);}
    sync(0);
}

static void test_roll_and_shop(int count){
    begin(count,29420+count,false);
    board.players[0].items[SHOP_TRIPLE_DICE]=1;
    board.players[count-1].items[SHOP_DOUBLE_DICE]=1;
    host.revision++;
    sync(0);
    int total=0;
    int early=count-1;
    assert(network_roll_dice(&client[early],&copy[early],1,now));
    assert(network_roll_dice(&client[early],&copy[early],0,now));
    int64_t roll_deadline=net_now()+3000;
    while(!board.turn.has_rolled[early]){assert(net_now()<roll_deadline);pump(0);}
    sync(0);
    assert(board.turn.turn_number==1 && copy[0].turn.phase==PHASE_ROLL);
    sync(DICE_ANIMATION_MS+STEP_MS);
    assert(!board.map.vehicle_position && board.turn.phase==PHASE_ROLL);
    for(int seat=early-1;seat>=0;seat--)
        assert(network_roll_dice(&client[seat],&copy[seat],seat==0?2:0,now));
    while(board.turn.phase==PHASE_ROLL){assert(net_now()<roll_deadline);pump(0);}
    sync(0);
    for(int seat=0;seat<count;seat++){
        assert(copy[0].turn.has_rolled[seat]);
        total+=board.turn.roll_values[seat];
        assert(copy[0].map.vehicle_position==0);
    }
    assert(copy[0].turn.phase==PHASE_MOVE && copy[0].turn.steps_left==total);
    assert(!copy[count-1].players[0].items[SHOP_TRIPLE_DICE]);
    assert(!copy[0].players[early].items[SHOP_DOUBLE_DICE]);
    int shop=map_shop_position();
    board.players[0].hp=40;
    land(shop,3);
    assert(copy[0].turn.shop_pending==(1u<<count)-1u && copy[0].turn.steps_left==2);
    assert(network_inventory_action(&client[0],&copy[0],SHOP_BUY,SHOP_POTION));
    assert(network_inventory_action(&client[1],&copy[1],SHOP_BUY,SHOP_WEAPON));
    int64_t deadline=net_now()+3000;
    while(board.players[0].hp!=100 || !board.players[1].weapon_id){
        assert(net_now()<deadline);pump(0);
    }
    sync(0);
    assert(copy[count-1].players[1].attack==15 && !copy[count-1].players[1].items[SHOP_WEAPON]);
    assert(copy[count-1].players[0].coins==20 && !copy[count-1].players[0].items[SHOP_POTION]);
    for(int i=0;i<count-1;i++)assert(network_inventory_action(&client[i],&copy[i],SHOP_LEAVE,SHOP_POTION));
    while(board.turn.shop_pending!=(1u<<(count-1))){assert(net_now()<deadline);pump(0);}
    assert(board.turn.phase==PHASE_SHOP && board.map.vehicle_position==shop);
    sync(0);
    assert(network_inventory_action(&client[count-1],&copy[count-1],SHOP_LEAVE,SHOP_POTION));
    while(board.turn.phase==PHASE_SHOP){assert(net_now()<deadline);pump(0);}
    sync(0);
    assert(copy[0].turn.phase==PHASE_MOVE && copy[0].turn.steps_left==2);
    sync(STEP_MS);
    assert(copy[count-1].map.vehicle_position==shop+1 && copy[count-1].turn.steps_left==1);
    close_room();
}

static void test_npc_shop(int count){
    begin(count,29440+count,true);
    sync(850);
    assert(board.turn.turn_number==MAX_PLAYERS-humans);
    for(int i=0;i<MAX_PLAYERS;i++){
        assert(copy[0].turn.has_rolled[i]==(i>=humans));
        assert(copy[0].turn.roll_values[i]==board.turn.roll_values[i]);
    }
    for(int i=0;i<humans;i++)assert(network_roll_dice(&client[i],&copy[i],0,now));
    int64_t deadline=net_now()+3000;
    while(board.turn.phase==PHASE_ROLL){assert(net_now()<deadline);pump(0);}
    sync(0);
    assert(copy[1].turn.phase==PHASE_MOVE && copy[1].turn.turn_number==MAX_PLAYERS);
    int before_entry=client[0].revision;
    board.players[0].coins=200;
    land(map_shop_position(),2);
    assert(copy[0].battle.phase==BATTLE_OFF);
    assert(copy[1].turn.shop_pending==15);

    // A stale request, two identical buys, and immediate exit share one TCP batch.
    unsigned char old[16];
    net_put32(old,before_entry);
    net_put32(old+4,SHOP_BUY);
    net_put32(old+8,SHOP_TRIPLE_DICE);
    net_put32(old+12,board.turn.turn_number*BOARD_TILE_COUNT+board.map.vehicle_position);
    assert(net_queue(&client[0].peers[0],MSG_INVENTORY_ACTION,old,sizeof old));
    for(int i=0;i<2;i++)
        assert(network_inventory_action(&client[0],&copy[0],SHOP_BUY,SHOP_DOUBLE_DICE));
    for(int i=0;i<humans;i++)
        assert(network_inventory_action(&client[i],&copy[i],SHOP_LEAVE,SHOP_POTION));
    unsigned npcs=((1u<<MAX_PLAYERS)-1u) & ~((1u<<humans)-1u);
    while(board.turn.shop_pending!=npcs){assert(net_now()<deadline);pump(0);}
    sync(0);
    assert(copy[1].players[0].coins==150 && copy[1].players[0].items[SHOP_DOUBLE_DICE]==1);
    assert(!copy[1].players[0].items[SHOP_TRIPLE_DICE]);
    sync(720);
    assert(copy[1].turn.phase==PHASE_MOVE && copy[1].turn.steps_left==1 && !copy[1].turn.shop_pending);
    for(int i=humans;i<players;i++)assert(copy[0].players[i].weapon_id==1);
    close_room();
}

static void test_defense_stamps(void){
    /* Use the same seeded parry window regardless of the gatekeeper's area. */
    board.battle.defense.kind=DEFENSE_PARRY;
    host.revision++;
    sync(0);
    const DefenseState *d=&copy[1].battle.defense;
    assert(d->kind==DEFENSE_PARRY);
    DefenseAttack attack=defense_attack(d,0);
    sync((uint32_t)attack.cue_ms+15);
    for(int i=0;i<2;i++){
        unsigned char packet[12];
        net_put32(packet,d->serial-(i==0));
        net_put32(packet+4,d->seed^(i==1));
        net_put32(packet+8,DEFENSE_CONFIRM);
        assert(net_queue(&client[1].peers[0],MSG_DEFENSE_INPUT,packet,sizeof packet));
    }
    assert(network_defense_input(&client[1],&copy[1],DEFENSE_LEFT,now));
    int64_t deadline=net_now()+3000;
    while(board.battle.defense.pawns[1].flags!=DEFENSE_LEFT){
        assert(net_now()<deadline);pump(0);
    }
    sync(33);
    assert(copy[0].battle.defense.pawns[1].locked_at<0);
    assert(network_defense_input(&client[1],&copy[1],DEFENSE_CONFIRM,now));
    while(board.battle.defense.pawns[1].locked_at<0){assert(net_now()<deadline);pump(0);}
    sync(33);
    assert(copy[0].battle.defense.pawns[1].locked_at==board.battle.defense.pawns[1].locked_at);
}

static void test_events(MiniKind wanted){
    begin(2,29430+wanted-MINI_ATTACK_CUT,true);
    land(tile_of(TILE_RED),1);
    assert(copy[1].turn.coin_delta<0 && copy[1].turn.effect_seat==BOARD_EFFECT_ALL);
    for(int i=0;i<players;i++){
        assert(copy[1].players[i].hp==100+copy[1].turn.hp_delta);
        assert(copy[1].players[i].coins==50+copy[1].turn.coin_delta);
    }
    for(int cycle=0;cycle<2;cycle++){
        unsigned seen=0;
        for(int round=0;round<MINI_STANDARD_COUNT;round++){
            land(tile_of(TILE_MINIGAME),1);
            assert(copy[1].turn.phase==PHASE_MINIGAME && host.mini.from_board);
            assert(host.mini.kind<MINI_STANDARD_COUNT && client[1].mini.kind==host.mini.kind);
            assert(!(seen&(1u<<host.mini.kind)));
            seen|=1u<<host.mini.kind;
            assert(host.mini.prepared[2] && host.mini.prepared[3]);
            assert(network_mini_command(&client[0],MINI_BACK,0,now));
            wait_mini(LAN_MINI_OFF);
            assert(copy[1].turn.phase==PHASE_ROLL);
        }
        assert(seen==(1u<<MINI_STANDARD_COUNT)-1);
    }
    land(44,3);
    assert(copy[1].turn.phase==PHASE_BATTLE && copy[1].battle.phase==BATTLE_INTRO);
    for(unsigned seed=0;;seed++){
        srand(seed);
        if(combat_pick()==wanted){srand(seed);break;}
    }
    sync(BATTLE_INTRO_MS);
    assert(mini_is_attack(host.mini.kind) && client[1].mini.phase==LAN_MINI_COUNTDOWN);
    assert(client[1].mini.kind==wanted && host.mini.kind==wanted);
    sync(BATTLE_CUE_MS-1);
    assert(host.mini.phase==LAN_MINI_COUNTDOWN);
    sync(1);
    assert(host.mini.phase==LAN_MINI_PLAY);
    MiniKind kind=host.mini.kind;
    if(kind==MINI_ATTACK_CUT){
        sync(1800);
        for(int i=0;i<humans;i++)assert(network_mini_command(&client[i],MINI_CONTROL,1,now));
        pump(0);
        int64_t deadline=net_now()+3000;
        while(host.mini.rounds[0].score==0 || host.mini.rounds[1].score==0){
            assert(net_now()<deadline);pump(0);
        }
    }else if(kind==MINI_ATTACK_CHARGE){
        for(int tap=0;tap<4;tap++){
            for(int i=0;i<humans;i++)assert(network_mini_command(&client[i],MINI_CONTROL,1,now));
            int64_t deadline=net_now()+3000;
            while(host.mini.rounds[0].attack.progress<=tap || host.mini.rounds[1].attack.progress<=tap){
                assert(net_now()<deadline);pump(0);
            }
            sync(220);
        }
    }else{
        static const int direction_flags[]={0,8,4,16,2};
        const AttackRound *pattern=&client[1].mini.rounds[1].attack;
        for(int tap=0;tap<pattern->length;tap++){
            int flag=direction_flags[pattern->arrows[tap]];
            for(int i=0;i<humans;i++){
                assert(network_mini_command(&client[i],MINI_CONTROL,flag,now));
                assert(network_mini_command(&client[i],MINI_CONTROL,0,now));
            }
            int64_t deadline=net_now()+3000;
            while(host.mini.rounds[0].attack.progress<=tap || host.mini.rounds[1].attack.progress<=tap){
                assert(net_now()<deadline);pump(0);
            }
            sync(220);
        }
    }
    sync((uint32_t)(combat_limit(kind)*1000)+1200);
    assert(client[1].mini.phase==LAN_MINI_RESULT && copy[1].battle.phase==BATTLE_PLAYER);
    for(int i=0;i<humans;i++)assert(client[1].mini.rounds[i].score>0);
    sync(BATTLE_ATTACK_RESULT_MS);
    wait_mini(LAN_MINI_OFF);
    assert(copy[1].battle.phase==BATTLE_DEFENSE_COUNTDOWN);
    assert(copy[1].battle.hp<copy[1].battle.max_hp);
    assert(copy[1].battle.defense_countdown_ms==BATTLE_CUE_MS);
    sync(BATTLE_CUE_MS-1);
    assert(copy[1].battle.phase==BATTLE_DEFENSE_COUNTDOWN && copy[1].battle.defense.elapsed==0);
    sync(1);
    assert(copy[1].battle.phase==BATTLE_ENEMY);
    test_defense_stamps();
    sync((uint32_t)board.battle.defense.duration);
    assert(copy[1].battle.phase==BATTLE_WON || copy[1].battle.phase==BATTLE_LOST);
    sync(BATTLE_RESULT_MS);
    assert(copy[1].turn.phase==PHASE_MOVE && copy[1].turn.steps_left==2);
    sync(STEP_MS);
    assert(copy[1].map.vehicle_position==45 && copy[1].turn.steps_left==1);
    close_room();
}

int main(void){
  for(int count=2;count<=MAX_PLAYERS;count++)test_roll_and_shop(count);
  for(int count=2;count<MAX_PLAYERS;count++)test_npc_shop(count);
  for(int kind=MINI_ATTACK_CUT;kind<MINI_COUNT;kind++)test_events((MiniKind)kind);
  puts("2–4 TCP players: dice, shared shops, world and gatekeeper movement, tile events, NPCs, attack and defense synchronized.");
  return 0;
}
