#include "online_menu.h"
#include "defense.h"
#include <string.h>
#include <math.h>

static float blend(float a,float b,float t){return a+(b-a)*t;}
static float blend_angle(float a,float b,float t){
  return a+remainderf(b-a,6.283185307f)*t;
}

/* Draw one snapshot interval behind. Scores, item creation, round changes
 * and input handling always use the latest authoritative state. */
static void interpolate_minigame(MiniMenu *menu,const Network *lan,float dt) {
  const MiniSession *s=&lan->mini,*previous=&lan->previous_mini;
  menu->field=s->field;
  menu->arrows=s->arrows;
  menu->rope=s->rope;
  menu->timber=s->timber;
  menu->defense=s->defense;
  if(lan->host || s->phase!=LAN_MINI_PLAY)return;
  if(menu->snapshot_sequence!=lan->mini_sequence){
    menu->snapshot_sequence=lan->mini_sequence;
    menu->snapshot_age=0;
  }else menu->snapshot_age+=dt;
  uint32_t period=lan->mini_received-lan->previous_mini_received;
  if(lan->mini_sequence<2 || !period || period>250 || s->epoch!=previous->epoch ||
     s->phase!=previous->phase || s->kind!=previous->kind)return;
  float t=fminf(1,fmaxf(0,1000*menu->snapshot_age/period));
  if(s->kind==MINI_DODGE && s->defense.serial==previous->defense.serial &&
     s->defense.seed==previous->defense.seed){
    for(int i=0;i<menu->players;i++){
      const DefensePawn *a=&previous->defense.pawns[i],*b=&s->defense.pawns[i];
      menu->defense.pawns[i].x=(int)blend(a->x,b->x,t);
      menu->defense.pawns[i].y=(int)blend(a->y,b->y,t);
    }
  }else if(mini_is_attack(s->kind)){
    /* Use the latest event and advance its clock between 30 Hz snapshots. */
    menu->round.elapsed+=fminf(menu->snapshot_age,period*.001f);
  }else if(s->kind==MINI_HERBS && s->field.count==previous->field.count){
    for(int i=0;i<s->field.count;i++){
      const HerbPlayer *a=&previous->field.players[i],*b=&s->field.players[i];
      HerbPlayer *p=&menu->field.players[i];
      p->x=blend(a->x,b->x,t);
      p->z=blend(a->z,b->z,t);
      p->yaw=blend_angle(a->yaw,b->yaw,t);
      p->moving= t<1 && (a->x!=b->x || a->z!=b->z) ? true : b->moving;
    }
    for(int i=0;i<HERB_ITEMS;i++){
      const FallingItem *a=&previous->field.items[i],*b=&s->field.items[i];
      if(a->active && b->active && a->id==b->id && a->bomb==b->bomb){
        menu->field.items[i].height=blend(a->height,b->height,t);
        if(a->height<=0 && b->height<=0)menu->field.items[i].fuse=blend(a->fuse,b->fuse,t);
      }
    }
  }else if(s->kind==MINI_ARROWS && s->arrows.count==previous->arrows.count){
    for(int i=0;i<s->arrows.count;i++){
      const ArrowPlayer *a=&previous->arrows.players[i],*b=&s->arrows.players[i];
      ArrowPlayer *p=&menu->arrows.players[i];
      if(a->out != b->out)continue;
      p->x=blend(a->x,b->x,t);
      p->z=blend(a->z,b->z,t);
      p->yaw=blend_angle(a->yaw,b->yaw,t);
      p->knock_age=blend(a->knock_age,b->knock_age,t);
    }
    for(int i=0;i<ARROW_SLOTS;i++){
      const ArrowDrop *a=&previous->arrows.drops[i],*b=&s->arrows.drops[i];
      if(b->id && a->id==b->id)menu->arrows.drops[i].height=blend(a->height,b->height,t);
    }
  }else if(s->kind==MINI_ROPE && s->rope.serial==previous->rope.serial &&
           s->rope.phase==previous->rope.phase && s->rope.count==previous->rope.count){
    menu->rope.timer=blend(previous->rope.timer,s->rope.timer,t);
    for(int i=0;i<s->rope.count;i++){
      const RopePlayer *a=&previous->rope.players[i],*b=&s->rope.players[i];
      menu->rope.players[i].x=blend(a->x,b->x,t);
      menu->rope.players[i].z=blend(a->z,b->z,t);
      menu->rope.players[i].yaw=blend_angle(a->yaw,b->yaw,t);
    }
  }else if(s->kind==MINI_TREE && s->timber.phase==previous->timber.phase &&
           s->timber.count==previous->timber.count){
    menu->timber.fall=blend(previous->timber.fall,s->timber.fall,t);
    for(int i=0;i<s->timber.count;i++){
      const TimberPlayer *a=&previous->timber.players[i],*b=&s->timber.players[i];
      TimberPlayer *p=&menu->timber.players[i];
      if(a->swings!=b->swings || a->busy!=b->busy)continue;
      if(b->busy)p->animation=blend(a->animation,b->animation,t);
      else if(a->direction==b->direction)p->gauge=blend(a->gauge,b->gauge,t);
      else{
        float edge=a->direction>0?1:0;
        float first=fabsf(edge-a->gauge),last=fabsf(b->gauge-edge);
        float distance=t*(first+last);
        p->gauge=distance<first?a->gauge+a->direction*distance:
                                  edge+b->direction*(distance-first);
      }
    }
  }
}

bool online_menu_update(MiniMenu *menu, Network *lan, InputState input,
                        uint32_t now, float dt) {
  const MiniSession *s = &lan->mini;
  bool changed = menu->network_epoch != s->epoch;
  menu->network_epoch = s->epoch;
  menu->online = true;
  menu->can_resume = s->phase==LAN_MINI_OFF && s->from_board;
  menu->board_round = s->from_board && s->phase != LAN_MINI_OFF;
  input.back|=input.joycon_back && !menu->board_round;
  menu->player = lan->seat;
  menu->players = lan->participants;
  menu->human_players=lan->total;
  menu->connected = lan->ready == lan->total && lan->ready >= 2;
  menu->prepared_count = 0;
  menu->prepared_mask=0;
  for (int i = 0; i < lan->participants; i++) {
    menu->scores[i] = s->rounds[i].score;
    menu->prepared_count += s->prepared[i];
    if(s->prepared[i])menu->prepared_mask|=1<<i;
  }
  menu->prepared = s->prepared[lan->seat];
  menu->countdown = (s->countdown_ms + 999) / 1000;
  if (input.back && s->phase != LAN_MINI_OFF)
    return network_mini_command(lan, MINI_BACK, 0, now);
  if (s->phase == LAN_MINI_OFF) {
    if (changed && s->from_board) {
      menu->screen = MENU_BOARD;
      return true;
    }
    if (changed) {
      menu->screen = MENU_MODE;
      menu->selection = 0;
    }
    if(menu->screen==MENU_MODE && lan->seat!=0){
      menu->selection=0;
      if(s->from_board && input.confirm)menu->screen=MENU_BOARD;
      return true;
    }
    InputState navigation = input;
    navigation.confirm = false;
    mini_menu_update(menu, navigation, now, dt);
    if (input.confirm && menu->screen == MENU_MODE) {
      return network_mini_command(lan,menu->selection==1?MINI_OPEN:MINI_BOARD,0,now);
    }
  } else if (s->phase == LAN_MINI_SELECT) {
    menu->screen = MENU_GAMES;
    if (changed || lan->seat!=0)
      menu->selection=s->kind;
    if (lan->seat == 0) {
      int previous=menu->selection;
      InputState navigation = input;
      if(input.clicked && mini_gallery_pick(menu,input.mouse_x,input.mouse_y))input.confirm=true;
      navigation.confirm = navigation.back = navigation.clicked = false;
      mini_menu_update(menu, navigation, now, dt);
      if (input.back)
        return network_mini_command(lan, MINI_CLOSE, 0, now);
      if (input.confirm)
        return network_mini_command(lan, MINI_CHOOSE, menu->selection, now);
      if(menu->selection!=previous)
        return network_mini_command(lan,MINI_FOCUS,menu->selection,now);
    }
  } else if (s->phase == LAN_MINI_READY || s->phase == LAN_MINI_COUNTDOWN) {
    menu->screen = MENU_READY;
    if(mini_is_attack(s->kind))
      menu->round=s->rounds[lan->seat];
    else if (changed)
      minigame_start(&menu->round, s->kind);
    InputState practice = input;
    practice.confirm = practice.back = false;
    if(!mini_is_defense(s->kind) && !mini_is_attack(s->kind))mini_menu_update(menu, practice, now, dt);
    if (s->phase == LAN_MINI_READY) {
      if (input.back && lan->seat == 0)
        return network_mini_command(lan, MINI_RETURN, 0, now);
      if (input.confirm)
        return network_mini_command(lan, MINI_PREPARE, 0, now);
    }
  } else {
    menu->round = s->rounds[lan->seat];
    interpolate_minigame(menu,lan,dt);
    menu->screen = s->phase == LAN_MINI_PLAY ? MENU_PLAY : MENU_RESULT;
    if(s->kind==MINI_TREE)input.confirm|=input.timber_swing;
    combat_map_swing(s->kind,&input);
    int flags = input.confirm | (input.left << 1) | (input.right << 2) |
                (input.up << 3) | (input.down << 4);
    if(mini_is_defense(s->kind))flags=defense_flags(input);
    bool action=(flags&(DEFENSE_CONFIRM|DEFENSE_GUARD_MASK))!=0;
    if (s->phase == LAN_MINI_PLAY && !menu->round.done &&
        (action || now - menu->last_control >= 33 || changed ||
         (s->kind==MINI_ATTACK_PRESS && flags!=menu->last_control_flags))) {
      menu->last_control = now;
      menu->last_control_flags=flags;
      return network_mini_command(lan, MINI_CONTROL, flags, now);
    }
    if (s->phase == LAN_MINI_RESULT && lan->seat == 0 &&
        (input.confirm || input.back))
      return network_mini_command(lan, MINI_RETURN, 0, now);
  }
  return true;
}
