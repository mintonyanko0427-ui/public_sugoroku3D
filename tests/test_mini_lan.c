#define _POSIX_C_SOURCE 200809L
#include "game.h"
#include "config.h"
#include "network.h"
#include "protocol.h"
#include "defense.h"
#include "npc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

static Network server, clients[MAX_PLAYERS];
static GameState authority, games[MAX_PLAYERS];
static uint32_t now;
static int count;
static void pump(void) {
  now += 20;
  assert(network_tick(&server, &authority, false, now));
  for (int i = 0; i < count; i++)
    assert(network_tick(&clients[i], &games[i], false, now));
#ifdef _WIN32
  Sleep(1);
#else
  const struct timespec pause = {0, 1000000};
  nanosleep(&pause, NULL);
#endif
}
static void wait_phase(MiniPhase phase) {
  for (int tries = 0; tries < 5500; tries++) {
    bool all = server.mini.phase == phase;
    for (int i = 0; i < count; i++)
      all &= clients[i].mini.phase == phase;
    if (all)
      return;
    pump();
  }
  fprintf(stderr, "Timed out waiting for phase %d (server %d)\n", phase,
          server.mini.phase);
  assert(0);
}
static void action(int seat, MiniCommand command, int value) {
  assert(network_mini_command(&clients[seat], command, value, now));
}

static void check_gallery_focus(MiniKind kind) {
  int epoch=server.mini.epoch;
  action(0,MINI_FOCUS,kind);
  for (int tries=0;tries<500;tries++) {
    pump();
    bool ready=server.mini.kind==kind;
    for(int i=0;i<count;i++){
      assert(clients[i].mini.phase==LAN_MINI_SELECT && clients[i].mini.epoch==epoch);
      ready&=clients[i].mini.kind==kind;
    }
    if(ready)return;
  }
  assert(0);
}

static void check_board_switch(void) {
  action(0,MINI_CLOSE,0);
  wait_phase(LAN_MINI_OFF);
  int epoch=server.mini.epoch;
  action(1,MINI_BOARD,0);
  for(int i=0;i<10;i++)pump();
  assert(!server.mini.from_board && server.mini.epoch==epoch);
  action(0,MINI_BOARD,0);
  // The board and the mode selector are both LAN_MINI_OFF.
  for(int tries=0;tries<500;tries++){
    pump();
    bool ready=server.mini.from_board;
    for(int i=0;i<count;i++)
      ready&=clients[i].mini.from_board && clients[i].mini.epoch==epoch+1;
    if(ready)break;
  }
  for(int i=0;i<count;i++){
    assert(clients[i].mini.phase==LAN_MINI_OFF && clients[i].mini.from_board);
    assert(clients[i].mini.epoch==epoch+1);
  }
  action(0,MINI_OPEN,0);
  wait_phase(LAN_MINI_SELECT);
}
int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  for (count = 2; count <= MAX_PLAYERS; count++) {
    now = 0;
    game_reset(&authority);
    assert(network_server(&server, count, 28600 + count));
    for (int i = 0; i < count; i++) {
      game_reset(&games[i]);
      assert(network_open(&clients[i], "127.0.0.1", 1, 28600 + count));
    }
    for (int i = 0; i < 100; i++)
      pump();
    assert(server.ready == count);
    assert(!game_jobs_ready(&authority));
    assert(network_tick(&clients[0],&games[0],true,now));
    for(int i=0;i<count;i++)assert(network_select_job(&clients[i],&games[i],(JobKind)i));
    for(int i=0;i<20;i++)pump();
    assert(game_jobs_ready(&authority) && authority.turn.turn_number==0);
    for(int i=0;i<count;i++)for(int j=0;j<count;j++)assert(games[i].players[j].job_id==(JobKind)j);
    assert(network_start_jobs(&clients[0],&games[0]));
    for(int i=0;i<20;i++)pump();
    for(int i=0;i<count;i++)assert(games[i].jobs_started);
    action(1, MINI_OPEN, 0);
    for (int i = 0; i < 20; i++)
      pump();
    assert(server.mini.phase == LAN_MINI_OFF); // Only P1 selects.
    action(0, MINI_OPEN, 0);
    wait_phase(LAN_MINI_SELECT);
    check_gallery_focus(MINI_ATTACK_PRESS);
    action(1,MINI_FOCUS,MINI_ROPE);
    action(0, MINI_CHOOSE, 35);
    for(int i=0;i<20;i++)pump();
    assert(server.mini.phase==LAN_MINI_SELECT && server.mini.kind==MINI_ATTACK_PRESS);
    for (int kind = 0; kind < MINI_COUNT; kind++) {
      int board_hp[MAX_PLAYERS];
      for(int i=0;i<count;i++)board_hp[i]=authority.players[i].hp;
      // Focus and confirmation can arrive together before the next snapshot.
      action(0, MINI_FOCUS, kind);
      action(0, MINI_CHOOSE, kind);
      wait_phase(LAN_MINI_READY);
      assert(server.mini.kind==(MiniKind)kind);
      int old_epoch = server.mini.epoch;
      for (int i = 0; i < count - 1; i++)
        action(i, MINI_PREPARE, 0);
      for (int i = 0; i < 30; i++)
        pump();
      assert(server.mini.phase == LAN_MINI_READY);
      action(count - 1, MINI_PREPARE, 0);
      wait_phase(LAN_MINI_COUNTDOWN);
      assert(server.mini.countdown_ms > 0);
      wait_phase(LAN_MINI_PLAY);
      if(mini_is_defense((MiniKind)kind)){
        for(int i=0;i<count;i++){
          assert(clients[i].mini.defense.kind==mini_defense_kind((MiniKind)kind));
          assert(clients[i].mini.defense.active_mask==(1<<count)-1);
        }
      }
      if(kind==MINI_HERBS) {
        memset(server.mini.field.items,0,sizeof server.mini.field.items);
        server.mini.field.players[0]=(HerbPlayer){.x=-.5f};
        server.mini.field.players[1]=(HerbPlayer){.x=.5f};
        for(int i=2;i<count;i++)server.mini.field.players[i]=(HerbPlayer){.x=(float)i-2.5f,.z=2};
        server.mini.field.items[0]=(FallingItem){.height=.8f,.active=true,.id=0};
        for(int i=0;i<8;i++)pump();
        int total=0;for(int i=0;i<count;i++)total+=server.mini.field.players[i].score;
        assert(total==1 && !server.mini.field.items[0].active);
        for(int i=0;i<count;i++){assert(clients[i].mini.field.count==count);int received=0;for(int j=0;j<count;j++)received+=clients[i].mini.field.players[j].score;assert(received==1 && !clients[i].mini.field.items[0].active);}
        for(int step=0;step<16;step++){
          action(0,MINI_CONTROL,4);
          action(1,MINI_CONTROL,2);
          pump();
        }
        assert(server.mini.field.players[0].x==-.5f && server.mini.field.players[1].x==.5f);
        for(int i=0;i<count;i++)
          assert(clients[i].mini.field.players[1].x-clients[i].mini.field.players[0].x>=.959f);
        action(0,MINI_CONTROL,0);
        action(1,MINI_CONTROL,0);
      }
      if(kind==MINI_HERBS){
        server.mini.field.items[0]=(FallingItem){.height=.8f,.active=true,.kind=ITEM_GRAPES};
        for(int i=0;i<8;i++)pump();
        for(int i=0;i<count;i++)assert(clients[i].mini.field.grape_boost>4);
        server.mini.field.players[1].z=1.4f;
        server.mini.field.players[0].speed_boost=5;
        server.mini.field.items[23]=(FallingItem){.height=0,.active=true,.bomb=true,.fuse=.5f,.x=3,.z=3};
        for(int i=0;i<8;i++)pump();
        for(int i=0;i<count;i++){assert(clients[i].mini.field.players[0].speed_boost>4);assert(clients[i].mini.field.items[23].fuse>=.5f);}
      }
      if(kind==MINI_ARROWS){
        ArrowField *field=&server.mini.arrows;
        float initial_z=field->players[1].z;
        action(1,MINI_CONTROL,8);
        for(int i=0;i<8;i++)pump();
        assert(field->players[1].z>initial_z);
        action(1,MINI_CONTROL,0);
        field->elapsed=ARROW_DURATION-2;
        field->next_wave=ARROW_DURATION;
        field->drops[0]=(ArrowDrop){.x=field->players[0].x,.z=field->players[0].z,
                                   .height=1.3f,.speed=3,.id=++field->spawned};
        for(int i=0;i<6;i++)pump();
        for(int i=0;i<count;i++){
          assert(clients[i].mini.arrows.count==count);
          assert(clients[i].mini.arrows.drops[0].id==field->drops[0].id);
        }
        for(int i=0;i<15;i++)pump();
        assert(field->players[0].out && server.mini.phase==LAN_MINI_PLAY);
        for(int i=0;i<count;i++){
          assert(clients[i].mini.arrows.players[0].out);
          assert(clients[i].mini.arrows.players[0].knock_age>0);
          assert(arrow_field_survivors(&clients[i].mini.arrows)==count-1);
        }
        field->elapsed=ARROW_DURATION-.01f;
      }
      
      for (int tries = 0; tries < 1800 && server.mini.phase == LAN_MINI_PLAY;
           tries++) {
        for (int i = 0; i < count; i++) {
          int flags = 4;
          if(kind==MINI_ROPE){
            flags=0;
            if(server.mini.rope.phase==ROPE_PLAY && server.mini.rope.active==i){
              RopePoint at=rope_point(&server.mini.rope,rope_target_position(&server.mini.rope));
              server.mini.rope.players[i]=(RopePlayer){.x=at.x,.z=at.z+.8f};flags=1;
            }
          }
          if(kind==MINI_TREE && !clients[i].mini.timber.players[i].busy && clients[i].mini.timber.players[i].swings<5)flags|=1;
          if(mini_is_defense((MiniKind)kind)){
            const DefenseState *d=&server.mini.defense;
            DefenseAttack attack=defense_attack(d,defense_wave(d));
            flags=0;
            if(i==0 && d->elapsed>=attack.cue_ms && d->elapsed<attack.impact_ms){
              if(kind==MINI_PARRY)flags=DEFENSE_CONFIRM;
              else if(kind==MINI_GUARD)flags=attack.direction;
              else flags=npc_defense(d,i,now);
            }
          }
          action(i, MINI_CONTROL, flags);
        }
        pump();
      }
      wait_phase(LAN_MINI_RESULT);
      for (int i = 0; i < count; i++) {
        assert(clients[i].seat == i);
        for (int j = 0; j < count; j++) {
          assert(clients[i].mini.rounds[j].done);
          assert(clients[i].mini.rounds[j].score ==
                 server.mini.rounds[j].score);
        }
      }
      if (kind == MINI_HERBS) {
        assert(server.mini.field.players[0].x > 3.69f);
        assert(server.mini.rounds[0].elapsed==30);
        for(int i=0;i<count;i++)
          assert(clients[i].mini.field.elapsed==30 && clients[i].mini.field.spawned==150);
      }
      if(kind==MINI_ROPE){
        for(int i=0;i<count;i++){assert(server.mini.rope.scores[i]>=99);assert(clients[i].mini.rope.serial==count);assert(clients[i].mini.rope.phase==ROPE_DONE);}
      }
      if(mini_is_defense((MiniKind)kind)){
        assert(!server.mini.from_board);
        for(int i=0;i<count;i++){
          assert(server.mini.rounds[i].score<=DEFENSE_BOSS_ATTACK);
          assert(authority.players[i].hp==board_hp[i]);
          assert(server.mini.rounds[i].score==(i==0?0:DEFENSE_BOSS_ATTACK));
        }
      }
      if(kind==MINI_ARROWS){
        for(int i=0;i<count;i++){
          assert(clients[i].mini.arrows.elapsed==ARROW_DURATION);
          assert(clients[i].mini.rounds[0].score<ARROW_DURATION*ARROW_SCORE_HZ);
          for(int j=1;j<count;j++)assert(clients[i].mini.rounds[j].score==ARROW_DURATION*ARROW_SCORE_HZ);
        }
      }
      // Delayed commands from an old phase cannot replay or change a score.
      int score = server.mini.rounds[0].score;
      mini_session_command(&server.mini, count, 0, old_epoch, MINI_CONTROL, 1,
                           now);
      assert(server.mini.rounds[0].score == score);
      unsigned char snapshot[MINI_STATE_BYTES];
      protocol_mini_encode(snapshot, &server.mini, count, 0);
      MiniSession decoded = {0};
      assert(
          protocol_mini_decode(snapshot, sizeof snapshot, &decoded, count, 0));
      MiniSession before = decoded;
      net_put32(snapshot + 10 * 4, 1001);
      assert(
          !protocol_mini_decode(snapshot, sizeof snapshot, &decoded, count, 0));
      assert(!memcmp(&before, &decoded, sizeof before));
      action(1, MINI_RETURN, 0);
      for (int i = 0; i < 20; i++)
        pump();
      assert(server.mini.phase == LAN_MINI_RESULT);
      action(0, MINI_RETURN, 0);
      wait_phase(LAN_MINI_SELECT);
      if(kind==MINI_ARROWS || mini_is_defense((MiniKind)kind))check_board_switch();
      printf("%d players / game %d: ready barrier, countdown, inputs, scores, "
             "result and replay passed.\n",
             count, kind);
    }
    action(0, MINI_CLOSE, 0);
    wait_phase(LAN_MINI_OFF);
    action(0, MINI_OPEN, 0);
    wait_phase(LAN_MINI_SELECT);
    assert(!server.mini.from_board);
    network_close(&clients[count - 1]);
    int tries = 0;
    while (network_tick(&server, &authority, false, now))
      assert(++tries < 10000);
    network_close(&server);
    for (int i = 0; i < count - 1; i++)
      network_close(&clients[i]);
  }
  puts("All LAN minigame tests passed.");
  return 0;
}
