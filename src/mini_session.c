#include "mini_session.h"
#include "battle.h"
#include "defense.h"
#include "npc.h"
#include <string.h>
#include <stdlib.h>

static void change_phase(MiniSession *session, MiniPhase phase, uint32_t now) {
  session->phase = phase;
  session->epoch++;
  session->last_update = now;
  memset(session->inputs, 0, sizeof session->inputs);
}

static void reset_prepared(MiniSession *s,int players){
  int humans=s->human_players?s->human_players:players;
  for(int i=0;i<MAX_PLAYERS;i++)s->prepared[i]=i>=humans && i<players;
}

static void reset_rounds(MiniSession *s,int players){
  if(mini_is_attack(s->kind))combat_start_rounds(s->rounds,players,s->kind,(unsigned)rand());
  else for(int i=0;i<players;i++)minigame_start(&s->rounds[i],s->kind);
}

void mini_session_command(MiniSession *s, int players, int seat, int epoch,
                          MiniCommand command, int value, uint32_t now) {
  if (seat < 0 || seat >= players || epoch != s->epoch)
    return;
  if (s->from_board && s->phase != LAN_MINI_OFF &&
      (command == MINI_BACK || (command == MINI_RETURN && seat == 0 && s->phase == LAN_MINI_RESULT))) {
    change_phase(s, LAN_MINI_OFF, now);
    return;
  }
  if (command == MINI_BACK && s->phase != LAN_MINI_OFF) {
    MiniPhase previous = LAN_MINI_READY;
    if (s->phase == LAN_MINI_SELECT) previous = LAN_MINI_OFF;
    else if (s->phase == LAN_MINI_READY) previous = LAN_MINI_SELECT;
    reset_prepared(s,players);
    s->countdown_ms = 0;
    reset_rounds(s,players);
    change_phase(s, previous, now);
    return;
  }
  if (seat == 0 && command == MINI_BOARD && s->phase == LAN_MINI_OFF) {
    /* Broadcast the host's choice even though the minigame itself stays off. */
    s->from_board = true;
    s->kind = MINI_HERBS;
    reset_rounds(s,players);
    change_phase(s, LAN_MINI_OFF, now);
  } else if (seat == 0 && command == MINI_OPEN && s->phase == LAN_MINI_OFF) {
    s->from_board = false;
    change_phase(s, LAN_MINI_SELECT, now);
  } else if (seat == 0 && command == MINI_FOCUS && s->phase == LAN_MINI_SELECT &&
             value >= 0 && value < MINI_COUNT && value != (int)s->kind) {
    /* Keep the same epoch so selecting immediately after a move is valid. */
    s->kind=(MiniKind)value;
    for(int i=0;i<players;i++)minigame_start(&s->rounds[i],s->kind);
  } else if (seat == 0 && command == MINI_CHOOSE &&
             s->phase == LAN_MINI_SELECT && value >= 0 && value < MINI_COUNT) {
    s->kind = (MiniKind)value;
    reset_prepared(s,players);
    reset_rounds(s,players);
    change_phase(s, LAN_MINI_READY, now);
  } else if (command == MINI_PREPARE && s->phase == LAN_MINI_READY) {
    s->prepared[seat] = true;
    bool all = true;
    for (int i = 0; i < players; i++)
      all &= s->prepared[i];
    if (all) {
      s->countdown_ms = DEFENSE_COUNTDOWN_MS;
      change_phase(s, LAN_MINI_COUNTDOWN, now);
    }
  } else if (command == MINI_CONTROL && s->phase == LAN_MINI_PLAY &&
             value >= 0 && value <= (mini_is_defense(s->kind)?DEFENSE_CONTROL_MASK:31)) {
    if(mini_is_attack(s->kind)){
      InputState input={.confirm=(value&1)!=0,.left=(value&2)!=0,.right=(value&4)!=0,
                        .up=(value&8)!=0,.down=(value&16)!=0};
      MiniRound *round=&s->rounds[seat];
      combat_input(round,input,round->elapsed+(now-s->last_update)*.001f);
      return;
    }
    // Keep a press until the next simulation step; later direction packets
    // cannot erase it.
    s->inputs[seat].confirm |= (value & 1) != 0;
    if(value&DEFENSE_GUARD_MASK)s->inputs[seat].defense_gesture=(unsigned)value&DEFENSE_GUARD_MASK;
    s->inputs[seat].left = (value & 2) != 0;
    s->inputs[seat].right = (value & 4) != 0;
    s->inputs[seat].up = (value & 8) != 0;
    s->inputs[seat].down = (value & 16) != 0;
    s->input_time[seat] = now;
  } else if (seat == 0 && command == MINI_RETURN &&
             (s->phase == LAN_MINI_RESULT || s->phase == LAN_MINI_READY)) {
    change_phase(s, LAN_MINI_SELECT, now);
  } else if (seat == 0 && command == MINI_CLOSE &&
             s->phase == LAN_MINI_SELECT) {
    change_phase(s, LAN_MINI_OFF, now);
  }
}

void mini_session_update(MiniSession *s, int players, uint32_t now) {
  uint32_t elapsed = now - s->last_update;
  if(s->phase==LAN_MINI_RESULT){
    if(s->from_board && mini_is_attack(s->kind) && elapsed>=BATTLE_ATTACK_RESULT_MS)
      change_phase(s,LAN_MINI_OFF,now);
    return;
  }
  s->last_update = now;
  if (s->phase == LAN_MINI_COUNTDOWN) {
    if (elapsed >= (uint32_t)s->countdown_ms) {
      s->countdown_ms = 0;
      if(s->kind==MINI_HERBS)herb_field_start(&s->field,players);
      if(s->kind==MINI_TREE)timber_start(&s->timber,players,(unsigned)rand());
      if(s->kind==MINI_ROPE)rope_field_start(&s->rope,players,(unsigned)rand(),false);
      if(s->kind==MINI_ARROWS)arrow_field_start(&s->arrows,players,(unsigned)rand());
      if(mini_is_defense(s->kind))
        defense_start(&s->defense,mini_defense_kind(s->kind),s->epoch+1,(1<<players)-1,players,now);
      change_phase(s, LAN_MINI_PLAY, now);
    } else
      s->countdown_ms -= (int)elapsed;
  } else if (s->phase == LAN_MINI_PLAY) {
    // The same server time step and spawn pattern are used for every player.
    float dt = elapsed / 1000.0f;
    int humans=s->human_players?s->human_players:players;
    for(int i=0;i<players;i++)if(now-s->input_time[i]>500)s->inputs[i]=(InputState){0};
    if(mini_is_defense(s->kind)){
      for(int i=0;i<players;i++){
        int flags=i<humans?defense_flags(s->inputs[i]):npc_defense(&s->defense,i,now);
        defense_input(&s->defense,i,flags,now);
        s->inputs[i].confirm=false;
        s->inputs[i].defense_gesture=0;
      }
      if(defense_update(&s->defense,now)){
        for(int i=0;i<players;i++){
          s->rounds[i].score=defense_damage(&s->defense,i,DEFENSE_BOSS_ATTACK);
          s->rounds[i].done=true;
        }
        change_phase(s, LAN_MINI_RESULT, now);
      }
      return;
    }
    if(s->kind==MINI_ARROWS){
      for(int i=humans;i<players;i++)s->inputs[i]=npc_arrows(&s->arrows,i);
      arrow_field_update(&s->arrows,s->inputs,dt);
      for(int i=0;i<players;i++){
        s->rounds[i].score=s->arrows.players[i].score;
        s->rounds[i].elapsed=s->arrows.elapsed;
        s->rounds[i].done=s->arrows.done || s->arrows.players[i].out;
        s->inputs[i].confirm=false;
      }
      if(s->arrows.done)change_phase(s,LAN_MINI_RESULT,now);
      return;
    }
    if(s->kind==MINI_HERBS) {
      for(int i=humans;i<players;i++)s->inputs[i]=npc_herbs(&s->field,i);
      herb_field_update(&s->field,s->inputs,dt);
      for(int i=0;i<players;i++){s->rounds[i].score=s->field.players[i].score;s->rounds[i].elapsed=s->field.elapsed;s->rounds[i].done=s->field.done;s->inputs[i].confirm=false;}
      if(s->field.done)change_phase(s,LAN_MINI_RESULT,now);
      return;
    }
    if(s->kind==MINI_TREE){
      for(int i=humans;i<players;i++)s->inputs[i]=npc_timber(&s->timber,i);
      timber_update(&s->timber,s->inputs,dt);
      for(int i=0;i<players;i++){s->rounds[i].score=s->timber.players[i].score;s->rounds[i].done=s->timber.phase==TIMBER_DONE;s->inputs[i].confirm=false;}
      if(s->timber.phase==TIMBER_DONE)change_phase(s,LAN_MINI_RESULT,now);
      return;
    }
    if(s->kind==MINI_ROPE){
      if(s->rope.active>=humans)s->inputs[s->rope.active]=npc_rope(&s->rope,s->rope.active);
      rope_field_update(&s->rope,s->inputs,dt);
      for(int i=0;i<players;i++){s->rounds[i].score=s->rope.scores[i];s->rounds[i].done=s->rope.phase==ROPE_DONE;s->inputs[i].confirm=false;}
      if(s->rope.phase==ROPE_DONE)change_phase(s,LAN_MINI_RESULT,now);
      return;
    }
    bool all = true;
    for (int i = 0; i < players; i++) {
      MiniRound *round=&s->rounds[i];
      if(i>=humans)combat_input(round,combat_npc(round,i,round->elapsed+dt),round->elapsed+dt);
      combat_update(round,dt);
      all &= round->done;
    }
    if (all)
      change_phase(s, LAN_MINI_RESULT, now);
  }
}

static void start_board_event(MiniSession *s,int players,MiniKind kind,uint32_t now){
    s->from_board = true;
    s->kind = kind;
    bool attack=mini_is_attack(kind);
    s->countdown_ms = attack?BATTLE_CUE_MS:0;
    reset_prepared(s,players);
    reset_rounds(s,players);
    change_phase(s,attack?LAN_MINI_COUNTDOWN:LAN_MINI_READY,now);
}

void mini_session_start_board(MiniSession *s,int players,MiniKind kind,uint32_t now){
    start_board_event(s,players,kind,now);
}

void mini_session_start_attack(MiniSession *s,int players,uint32_t now){
    start_board_event(s,players,combat_pick(),now);
}
