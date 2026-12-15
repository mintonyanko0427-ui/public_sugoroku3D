#include "mini_render.h"
#include "battle.h"
#include "drawing.h"
#include "render.h"
#include "defense.h"
#include "npc.h"
#include "game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const char *gallery_titles[MINI_STANDARD_COUNT] = {"薬草集め", "木を切れ", "ロープカット", "矢をよけろ"};
static const char *const rules[MINI_STANDARD_COUNT][8] = {
    [MINI_HERBS] = {
        "空から降ってくる様々な品物を集めよう！",
        "ただし、たまに爆弾が紛れ込んでいるので",
        "要注意。爆弾に当たると今まで集めてた",
        "品物が落ちてしまいます。",
        "30秒以内により多くの品物を手に入れた",
        "プレイヤーの勝利です。",
    },
    [MINI_ROPE] = {
        "画面の上に表示された割合(例6:4)通りに、",
        "ロープを正確に切り分けよう！",
        "たわんでいるところも長さに入るので",
        "要注意。1人5秒で位置を決めてカットし、",
        "提示された割合に一番近かったプレイヤーの",
        "勝利です。",
    },
    [MINI_TREE] = {
        "ゲージの動きに合わせてタイミングよく",
        "木を切り倒そう！",
        "ぶつかるとバーの速度が変わるので要注意。",
        "制限時間30秒で、最大5回切れます。",
        "ゲージからの距離が得点となり合計点が",
        "高かったプレイヤーの勝利です。",
    },
    [MINI_ARROWS] = {
        "足元の赤い丸を見て、落ちてくる矢を",
        "よけよう！矢に当たると場外へ。",
        "制限時間は30秒。落ちてくる矢の数は",
        "だんだん増えていきます。",
        "最後まで残ったプレイヤーは全員1位です。",
        "スティック・やじるしでいどう",
    },
};

enum { GALLERY_COLUMNS=4 };
static int gallery_slot(int i){return i+(i>=MINI_ATTACK_CUT);}
static SDL_Rect game_card(int i) {
  int slot=gallery_slot(i);
  return (SDL_Rect){90+(slot%GALLERY_COLUMNS)*196,81+(slot/GALLERY_COLUMNS)*115,180,102};
}

bool mini_gallery_pick(MiniMenu *menu,int x,int y) {
  SDL_Point cursor={x,y};
  for(int i=0;i<MINI_COUNT;i++){
    SDL_Rect card=game_card(i);
    if(SDL_PointInRect(&cursor,&card)){menu->selection=i;return true;}
  }
  return false;
}

static const char *mini_title(MiniKind kind){
  if(mini_is_attack(kind))return combat_title(kind);
  if(mini_is_defense(kind))return render_defense_title(mini_defense_kind(kind));
  return gallery_titles[kind];
}

static const char *const mini_control[MINI_COUNT]={
  "移動","振る / Enter","移動 ＋ 決定","移動",
  "振る / Enter","方向へ振る","移動",
  "振る / Enter","連続で振る","方向を入力"
};

static const char *const mini_time[MINI_COUNT]={
  "20 秒","15 秒","1人 15 秒","60 秒",
  "15 秒","15 秒","15 秒",
  "一発勝負","3 秒","4 秒"
};

static void draw_game_gallery(SDL_Renderer *r,const MiniMenu *menu) {
  static const unsigned themes[]={0x1d7061,0x56477c,0xa44b34};
  static const char *const groups[]={"通常","防御","攻撃"};
  menu_header(r,"ミニゲームをえらぶ",ink);
  for(int i=0;i<menu->players;i++)
    player_badge(r,855-(menu->players-i)*71,18,i,i>=menu->human_players);
  SDL_Texture *thumbnails=drawing_gallery(r,false);
  for(int i=0;i<MINI_COUNT;i++){
    SDL_Rect card=game_card(i);
    int slot=gallery_slot(i),row=slot/GALLERY_COLUMNS;
    if(slot%GALLERY_COLUMNS==0){
      panel(r,18,card.y,57,card.h,9,themes[row]);
      label_centered(r,46,card.y+39,groups[row],3,white);
    }
    bool focus=i==menu->selection;
    if(focus){card.x-=4;card.y-=3;card.w+=8;card.h+=6;}
    int cx=card.x+card.w/2;
    panel(r,card.x,card.y+3,card.w,card.h,10,0xb9cec2);
    panel(r,card.x,card.y,card.w,card.h,10,focus?ink:0xcadbd0);
    panel(r,card.x+2,card.y+2,card.w-4,card.h-4,8,focus?0xffda72:0xffffff);
    int h=focus?76:72,w=h*432/240;
    SDL_Rect preview={cx-w/2,card.y+4,w,h};
    SDL_Rect source={0,240*i,432,240};
    if(thumbnails)SDL_RenderCopy(r,thumbnails,&source,&preview);
    label_centered(r,cx,card.y+card.h-21,mini_title((MiniKind)i),2,ink);
    if(focus){
      circle(r,card.x+13,card.y+14,7,ink);
      circle(r,card.x+13,card.y+14,3,gold);
    }
  }
  const int k=menu->selection;
  SDL_Rect info=game_card(MINI_COUNT);
  int x=info.x+info.w/2,y=info.y;
  label_centered(r,x,y+7,"操作と制限時間",2,green);
  box(r,info.x+16,y+31,info.w-32,1,0xb6cec0);
  label_centered(r,x,y+42,mini_control[k],3,ink);
  label_centered(r,x,y+73,mini_time[k],2,ink);
  menu_footer(r,"B  戻る",menu->online && menu->player!=0?
              "P1 が選択中です":"上下左右で選択     A / Enter  決定");
}

void mini_menu_init(MiniMenu *menu, int players) {
  *menu = (MiniMenu){.players = players,.human_players=players};
  minigame_start(&menu->round, MINI_HERBS);
}

static void reset_ready_menu(MiniMenu *menu){
  menu->prepared_mask=0;
  menu->countdown=0;
}

static void prepare_local_game(MiniMenu *menu,MiniKind kind){
  if(mini_is_attack(kind)){
    combat_start_rounds(menu->attack_rounds,menu->players,kind,(unsigned)rand());
    menu->round=menu->attack_rounds[0];
  }else minigame_start(&menu->round,kind);
  reset_ready_menu(menu);
  if(menu->human_players>0)
    menu->prepared_mask=((1<<menu->players)-1) & ~((1<<menu->human_players)-1);
  menu->screen=MENU_READY;
}

void mini_menu_start_battle_attack(MiniMenu *menu,MiniKind kind,Uint32 now){
  prepare_local_game(menu,kind);
  menu->countdown_started=now;
  menu->countdown=(BATTLE_CUE_MS+999)/1000;
}

static void update_local_attack(MiniMenu *menu,InputState input,Uint32 now,float dt){
  menu->local_inputs[0]=input;
  if(menu->screen==MENU_READY){
    if(!menu->countdown){
      int all=(1<<menu->players)-1;
      menu->prepared_mask|=all & ~((1<<menu->human_players)-1);
      for(int i=0;i<menu->human_players;i++)
        if(menu->local_inputs[i].confirm)menu->prepared_mask|=1<<i;
      if(menu->prepared_mask!=all)return;
      menu->countdown=3;
      menu->countdown_started=now;
      return;
    }
    Uint32 elapsed=now-menu->countdown_started;
    Uint32 duration=menu->board_round?BATTLE_CUE_MS:DEFENSE_COUNTDOWN_MS;
    if(elapsed<duration){
      menu->countdown=(duration-elapsed+999)/1000;
      return;
    }
    menu->countdown=0;
    menu->screen=MENU_PLAY;
    return;
  }
  bool done=true;
  for(int i=0;i<menu->players;i++){
    MiniRound *round=&menu->attack_rounds[i];
    InputState command=i<menu->human_players?menu->local_inputs[i]:combat_npc(round,i,round->elapsed+dt);
    combat_map_swing(round->kind,&command);
    combat_step(round,command,dt);
    menu->scores[i]=round->score;
    done&=round->done;
  }
  menu->round=menu->attack_rounds[0];
  if(done){
    menu->player=menu->players-1;
    menu->attack_result_started=now;
    menu->screen=MENU_RESULT;
  }
}

static void update_local_defense(MiniMenu *menu,InputState input,Uint32 now){
  menu->local_inputs[0]=input;
  if(menu->screen==MENU_READY){
    int all=(1<<menu->players)-1;
    menu->prepared_mask|=all & ~((1<<menu->human_players)-1);
    for(int i=0;i<menu->players;i++)
      if(menu->local_inputs[i].confirm)menu->prepared_mask|=1<<i;
    if(menu->prepared_mask!=all)return;
    if(!menu->countdown){
      menu->countdown=3;
      menu->countdown_started=now;
      return;
    }
    Uint32 elapsed=now-menu->countdown_started;
    if(elapsed<DEFENSE_COUNTDOWN_MS){
      menu->countdown=(DEFENSE_COUNTDOWN_MS-elapsed+999)/1000;
      return;
    }
    defense_start(&menu->defense,mini_defense_kind(menu->round.kind),1,all,menu->players,now);
    menu->countdown=0;
    menu->screen=MENU_PLAY;
  }else{
    for(int i=0;i<menu->players;i++){
      int flags=i<menu->human_players?defense_flags(menu->local_inputs[i]):npc_defense(&menu->defense,i,now);
      defense_input(&menu->defense,i,flags,now);
    }
    if(!defense_update(&menu->defense,now))return;
    for(int i=0;i<menu->players;i++)menu->scores[i]=defense_damage(&menu->defense,i,DEFENSE_BOSS_ATTACK);
    menu->player=menu->players-1;
    menu->round.done=true;
    menu->round.score=menu->scores[menu->player];
    menu->screen=MENU_RESULT;
  }
}

void mini_menu_update(MiniMenu *menu, InputState input, Uint32 now, float dt) {
  input.back|=input.joycon_back && !menu->board_round;
  bool battle_result=menu->screen==MENU_RESULT && mini_is_attack(menu->round.kind) &&
                     now-menu->attack_result_started>=BATTLE_ATTACK_RESULT_MS;
  if (menu->board_round && (input.back ||
      (menu->screen == MENU_RESULT && (input.confirm || battle_result) && menu->player+1 == menu->players))) {
    menu->screen = MENU_BOARD;
    return;
  }
  if (input.back) {
    if (menu->screen == MENU_GAMES || menu->screen == MENU_BOARD)
      menu->screen = MENU_MODE;
    else if (menu->screen == MENU_PLAY || menu->screen == MENU_RESULT) {
      prepare_local_game(menu,menu->round.kind);
    } else if (menu->screen == MENU_READY)
      menu->screen = MENU_GAMES;
    menu->selection = menu->screen==MENU_GAMES?menu->round.kind:0;
    reset_ready_menu(menu);
    return;
  }
  if(mini_is_attack(menu->round.kind) && (menu->screen==MENU_READY || menu->screen==MENU_PLAY)){
    update_local_attack(menu,input,now,dt);
    return;
  }
  if(mini_is_defense(menu->round.kind) && (menu->screen==MENU_READY || menu->screen==MENU_PLAY)){
    update_local_defense(menu,input,now);
    return;
  }
  if (menu->screen == MENU_MODE || menu->screen == MENU_GAMES) {
    bool vertical=input.up || input.down;
    bool horizontal=menu->screen==MENU_GAMES && (input.left || input.right);
    bool edge=(input.up&&!menu->previous_up)||(input.down&&!menu->previous_down) ||
              (horizontal && ((input.left&&!menu->previous_left)||(input.right&&!menu->previous_right)));
    if((vertical || horizontal) && (edge || (Sint32)(now-menu->next_navigation)>=0)){
      if(menu->screen==MENU_MODE)menu->selection^=1;
      else if(vertical){
        int slot=gallery_slot(menu->selection);
        int direction=input.up?-GALLERY_COLUMNS:GALLERY_COLUMNS;
        for(int step=1;step<3;step++){
          int next=(slot+direction*step+12)%12;
          if(next==7 || next==11)continue;
          menu->selection=next-(next>7);
          break;
        }
      }else{
        int step=input.left?-1:1;
        menu->selection=(menu->selection+step+MINI_COUNT)%MINI_COUNT;
      }
      menu->next_navigation=now+220;
    }
    if(menu->screen==MENU_GAMES && (input.clicked || input.mouse_moved)){
      bool over=mini_gallery_pick(menu,input.mouse_x,input.mouse_y);
      input.confirm|=input.clicked && over;
    }
    menu->previous_up = input.up;
    menu->previous_down = input.down;
    menu->previous_left = input.left;
    menu->previous_right = input.right;
    if (input.confirm) {
      if (menu->screen == MENU_MODE) {
        menu->screen = menu->selection ? MENU_GAMES : MENU_BOARD;
        menu->selection = 0;
      } else {
        menu->player = 0;
        prepare_local_game(menu,(MiniKind)menu->selection);
      }
    }
  } else if (menu->screen == MENU_READY) {
    // Practice uses the same simulation and restarts automatically.
    InputState practice = input;
    practice.confirm = false;
    if(menu->round.kind==MINI_HERBS) {
      if(menu->field.count!=1 || menu->field.done)herb_field_start(&menu->field,1);
      InputState inputs[MAX_PLAYERS]={practice};herb_field_update(&menu->field,inputs,dt);
    } else if(menu->round.kind==MINI_TREE){
      if(menu->timber.count!=1 || menu->timber.phase==TIMBER_DONE)timber_start(&menu->timber,1,123);
      InputState commands[MAX_PLAYERS]={{.confirm=input.prepare_dice || input.timber_swing}};
      timber_update(&menu->timber,commands,dt);
    } else if(menu->round.kind==MINI_ROPE){
      if(menu->rope.count!=1 || menu->rope.phase==ROPE_DONE)
        rope_field_start(&menu->rope,1,123,false);
      practice.confirm=input.prepare_dice;
      InputState commands[MAX_PLAYERS]={practice};
      rope_field_update(&menu->rope,commands,dt);
    } else if(menu->round.kind==MINI_ARROWS){
      if(menu->arrows.count!=1 || menu->arrows.done)arrow_field_start(&menu->arrows,1,(unsigned)rand());
      InputState commands[MAX_PLAYERS]={practice};
      arrow_field_update(&menu->arrows,commands,dt);
    }
    if (input.confirm) {
      minigame_start(&menu->round, menu->round.kind);
      if(menu->round.kind==MINI_HERBS)herb_field_start(&menu->field,menu->players);
      if(menu->round.kind==MINI_TREE)timber_start(&menu->timber,menu->players,(unsigned)rand());
      if(menu->round.kind==MINI_ROPE)rope_field_start(&menu->rope,menu->players,(unsigned)rand(),true);
      if(menu->round.kind==MINI_ARROWS)arrow_field_start(&menu->arrows,menu->players,(unsigned)rand());
      menu->screen = MENU_PLAY;
    }
  } else if (menu->screen == MENU_PLAY) {
    if(menu->round.kind==MINI_ARROWS){
      menu->local_inputs[0]=input;
      for(int i=menu->human_players;i<menu->players;i++)menu->local_inputs[i]=npc_arrows(&menu->arrows,i);
      arrow_field_update(&menu->arrows,menu->local_inputs,dt);
      for(int i=0;i<menu->players;i++)menu->scores[i]=menu->arrows.players[i].score;
      menu->round.elapsed=menu->arrows.elapsed;
      if(menu->arrows.done){
        menu->player=menu->players-1;
        menu->round.done=true;
        menu->round.score=menu->scores[menu->player];
        menu->screen=MENU_RESULT;
      }
      return;
    }
    if(menu->round.kind==MINI_TREE){
      input.confirm|=input.timber_swing;
      menu->local_inputs[0]=input;
      for(int i=menu->human_players;i<menu->players;i++)menu->local_inputs[i]=npc_timber(&menu->timber,i);
      timber_update(&menu->timber,menu->local_inputs,dt);
      for(int i=0;i<menu->players;i++)menu->scores[i]=menu->timber.players[i].score;
      if(menu->timber.phase==TIMBER_DONE){menu->player=menu->players-1;menu->round.done=true;menu->round.score=menu->scores[menu->player];menu->screen=MENU_RESULT;}
      return;
    }

    if(menu->round.kind==MINI_ROPE){
      InputState commands[MAX_PLAYERS]={0};
      int seat=menu->rope.active;
      commands[seat]=seat<menu->human_players?input:npc_rope(&menu->rope,seat);
      rope_field_update(&menu->rope,commands,dt);
      for(int i=0;i<menu->players;i++)menu->scores[i]=menu->rope.scores[i];
      if(menu->rope.phase==ROPE_DONE){menu->player=menu->players-1;menu->round.done=true;menu->round.score=menu->scores[menu->player];menu->screen=MENU_RESULT;}
      return;
    }
    if(menu->round.kind==MINI_HERBS) {
      menu->local_inputs[0]=input;
      for(int i=menu->human_players;i<menu->players;i++)menu->local_inputs[i]=npc_herbs(&menu->field,i);
      herb_field_update(&menu->field,menu->local_inputs,dt);
      for(int i=0;i<menu->players;i++)menu->scores[i]=menu->field.players[i].score;
      menu->round.elapsed=menu->field.elapsed;menu->round.score=menu->scores[0];menu->round.done=menu->field.done;
      if(menu->field.done){menu->player=menu->players-1;menu->round.score=menu->scores[menu->player];menu->screen=MENU_RESULT;}
      return;
    }
  } else if (menu->screen == MENU_RESULT && input.confirm) {
    menu->player++;
    if (menu->player < menu->players) {
      minigame_start(&menu->round, menu->round.kind);
      menu->screen = MENU_READY;
    } else {
      menu->screen = MENU_GAMES;
      menu->selection = menu->round.kind;
    }
  }
}

static void draw_defense(SDL_Renderer *r,const MiniMenu *menu){
  DefenseKind kind=mini_defense_kind(menu->round.kind);
  if(menu->screen==MENU_READY){
    if(menu->countdown>0){
      box(r,0,0,WINDOW_WIDTH,WINDOW_HEIGHT,0xeeeaf3);
      draw_battle_cue(r,render_defense_title(kind));
    }else render_defense_ready(r,kind,(1<<menu->players)-1,menu->prepared_mask,
                               !menu->online,menu->human_players);
  }else render_defense_field(r,&menu->defense,menu->players,menu->online?menu->player:-1,menu->human_players);
}

static void attack_arrow(SDL_Renderer *r,int x,int y,AttackDirection direction,unsigned rgb){
  int dx=(direction==ATTACK_RIGHT)-(direction==ATTACK_LEFT);
  int dy=(direction==ATTACK_DOWN)-(direction==ATTACK_UP);
  color(r,rgb);
  for(int offset=-2;offset<=2;offset++){
    int a=x-dy*offset,b=y+dx*offset;
    SDL_RenderDrawLine(r,a-12*dx,b-12*dy,a+12*dx,b+12*dy);
    SDL_RenderDrawLine(r,a+12*dx,b+12*dy,a+3*dx+8*dy,b+3*dy-8*dx);
    SDL_RenderDrawLine(r,a+12*dx,b+12*dy,a+3*dx-8*dy,b+3*dy+8*dx);
  }
}

/* Replay a short, successful example on a copy. Never advance the actual
 * local round or the host's snapshot while people are still getting ready. */
static void attack_example(MiniRound *demo){
  AttackRound *a=&demo->attack;
  int length=a->length;
  if(demo->kind==MINI_ATTACK_PRESS && (length<1 || length>ATTACK_MAX_ARROWS))return;
  Uint32 cycle=demo->kind==MINI_ATTACK_PRESS?800u*length+900u:
               (Uint32)(combat_limit(demo->kind)*1000)+1150u;
  Uint32 elapsed=SDL_GetTicks()%cycle;
  Uint32 step=demo->kind==MINI_ATTACK_PRESS?800u:demo->kind==MINI_ATTACK_CHARGE?240u:20u;
  for(Uint32 ms=step;ms<=elapsed && a->finished_at<0;ms+=step){
    float at=ms*.001f;
    InputState command={.confirm=true};
    if(demo->kind==MINI_ATTACK_PRESS){
      if(a->progress<0 || a->progress>=length)break;
      AttackDirection dir=a->arrows[a->progress];
      command=(InputState){.up=dir==ATTACK_UP,.right=dir==ATTACK_RIGHT,
                           .down=dir==ATTACK_DOWN,.left=dir==ATTACK_LEFT};
      combat_input(demo,(InputState){0},at); /* Release between identical arrows. */
    }else if(demo->kind==MINI_ATTACK_CUT && combat_ring_scale(at)>1)continue;
    combat_input(demo,command,at);
  }
  combat_update(demo,elapsed*.001f);
}

static void draw_attack(SDL_Renderer *r,const MiniMenu *menu,const MiniRound *round,int seat){
  static const char *const rules[]={
    "黄色い輪に重なった瞬間に振ろう",
    "3秒間、何度も振ってエネルギーをためよう",
    "4秒以内にスティックを矢印の順に倒そう"
  };
  int kind=round->kind-MINI_ATTACK_CUT;
  bool ready=menu->screen==MENU_READY,result=menu->screen==MENU_RESULT;
  bool preview=ready && !menu->board_round && !menu->countdown;
  MiniRound example;
  if(preview){
    example=*round;
    attack_example(&example);
    round=&example;
  }
  render_combat_field(r,round,menu->board_round?menu->battle_enemy:ENEMY_KING,seat);
  const char *title=combat_title(round->kind);
  if(ready && (menu->board_round || menu->countdown>0)){
    draw_battle_cue(r,title);
    return;
  }
  const unsigned dark=0x163932;
  box(r,593,19,270,53,dark);
  label_centered(r,728,28,title,5,white);

  if(!result && round->kind==MINI_ATTACK_PRESS){
    const AttackRound *attack=&round->attack;
    int length=attack->length<=ATTACK_MAX_ARROWS?attack->length:0;
    for(int i=0;i<length;i++){
      int x=440-(length-1)*31+i*62;
      bool complete=i<attack->progress,current=i==attack->progress;
      box(r,x-26,238,52,52,dark);
      box(r,x-23,241,46,46,complete?0xc5e9d9:current?0xffdf64:0xfafbf7);
      attack_arrow(r,x,264,attack->arrows[i],dark);
      if(preview && current){
        panel(r,765,250,42,42,12,dark);
        panel(r,768,253,36,36,10,gold);
        attack_arrow(r,786,271,attack->arrows[i],dark);
      }
    }
  }

  char text[64];
  box(r,0,412,WINDOW_WIDTH,68,dark);
  if(result){
    label(r,25,436,"攻撃結果",3,white);
    for(int i=0;i<menu->players;i++){
      int x=210+i*110;
      box(r,x,430,4,30,seat_color(i));
      snprintf(text,sizeof text,"P%d  %3d",i+1,menu->scores[i]);
      label(r,x+11,437,text,2,white);
    }
    if(menu->board_round)label(r,689,437,"次の行動へ",2,gold);
    else if(!menu->online || seat==0)label(r,689,437,"A / ENTER",2,white);
    return;
  }

  if(ready){
    label(r,25,422,rules[kind],2,white);
    const char *controls=round->kind==MINI_ATTACK_PRESS?"スティック / 矢印キー":"Joy-Conを振る / Enter";
    label(r,25,451,controls,2,0xc2e0d8);
    int prepared=0;
    for(int i=0;i<menu->players;i++)prepared+=(menu->prepared_mask>>i)&1;
    snprintf(text,sizeof text,"準備完了 %d / %d",prepared,menu->players);
    label(r,657,422,text,2,white);
    bool waiting=menu->online && menu->prepared;
    label(r,657,451,waiting?"ほかの人を待っています":"A / ENTER",2,0xc2e0d8);
  }else{
    snprintf(text,sizeof text,"P%d",seat+1);
    label(r,25,433,text,3,white);
    float limit=combat_limit(round->kind);
    float remaining=round->attack.finished_at<0?fmaxf(0,1-round->elapsed/limit):0;
    int width=(int)(272*remaining);
    box(r,304,438,272,8,0x435f58);
    if(width>0)box(r,304,438,width,8,0xffdc4c);
    if(round->kind==MINI_ATTACK_CHARGE && round->attack.finished_at<0){
      snprintf(text,sizeof text,"%d 回",round->attack.progress);
      label_centered(r,440,451,text,2,white);
    }
  }
}

/* Defense scores are damage received. Lower is better; ties share a place. */
static void draw_standings(SDL_Renderer *r,const MiniMenu *menu){
  MiniKind kind=menu->round.kind;
  bool defense=mini_is_defense(kind);
  int n=menu->players,order[MAX_PLAYERS]={0};
  char text[96];
  menu_header(r,mini_title(kind),defense?0x403558:ink);
  label_centered(r,752,21,defense?"防御結果":mini_is_attack(kind)?"攻撃結果":"結果発表",3,gold);
  for(int i=0;i<n;i++){
    int at=i;
    while(at>0 && (defense?menu->scores[order[at-1]]>menu->scores[i]:
                            menu->scores[order[at-1]]<menu->scores[i])){
      order[at]=order[at-1];at--;
    }
    order[at]=i;
  }
  int rank=0;
  for(int row=0;row<n;row++){
    int seat=order[row],score=menu->scores[seat];
    if(row==0 || score!=menu->scores[order[row-1]])rank=row+1;
    int y=89+81*row;
    panel(r,34,y+3,812,71,11,0xcbdccf);
    panel(r,34,y,812,71,11,rank==1?0xffedb1:0xffffff);
    panel(r,46,y+10,85,51,8,rank==1?ink:0xe6eee9);
    snprintf(text,sizeof text,"%d 位",rank);
    label_centered(r,88,y+21,text,4,rank==1?gold:ink);
    render_portrait(r,seat,(SDL_Rect){149,y+3,56,65});
    player_badge(r,216,y+21,seat,seat>=menu->human_players);
    if(kind==MINI_ARROWS)snprintf(text,sizeof text,"%.1f 秒",score/(double)ARROW_SCORE_HZ);
    else snprintf(text,sizeof text,defense?"ダメージ %d":"%d 点",score);
    drawing_player_frame(r,seat,(SDL_Rect){294,y+12,214,47});
    label_centered(r,401,y+20,text,3,white);
    if(menu->board_round && !menu->battle_round){
      int exp,coins;
      game_minigame_reward(rank-1,&exp,&coins);
      snprintf(text,sizeof text,"EXP +%d",exp);label(r,544,y+25,text,3,green);
      snprintf(text,sizeof text,"コイン +%d",coins);label(r,677,y+25,text,3,0x855811);
    }else if(defense){
      if(!score)label(r,525,y+28,"防御成功",2,green);
      if(score){
        snprintf(text,sizeof text,"被弾 %d / %d",menu->defense.pawns[seat].hits,DEFENSE_WAVES);
        label(r,525,y+28,text,2,0x983f55);
      }
    }else if(kind==MINI_TREE){
      const TimberPlayer *p=&menu->timber.players[seat];
      for(int j=0;j<TIMBER_SWINGS;j++){
        if(j<p->swings)snprintf(text,sizeof text,"%d",p->swing_scores[j]);
        else snprintf(text,sizeof text,"-");
        panel(r,510+62*j,y+17,54,37,6,0xe4eee8);
        label_centered(r,537+62*j,y+28,text,2,ink);
      }
    }else{
      int best=menu->scores[order[0]];
      panel(r,525,y+31,281,10,5,0xe1ece4);
      if(best>0)panel(r,525,y+31,281*score/best,10,5,seat_color(seat));
    }
  }
  const char *action=menu->online && menu->player!=0?"P1 の決定を待っています":
                     menu->board_round?"A / Enter  すごろくに戻る":"A / Enter  一覧へ";
  menu_footer(r,defense?"ダメージが少ないほど上位":kind==MINI_TREE && !menu->board_round?"右の数字は各回の得点です":"同じ成績は同じ順位です",action);
}

void mini_menu_draw(SDL_Renderer *r, const MiniMenu *menu) {
  color(r, paper);
  SDL_RenderClear(r);
  if(menu->screen==MENU_GAMES){draw_game_gallery(r,menu);SDL_RenderPresent(r);return;}
  if(menu->screen==MENU_RESULT && !(menu->board_round && mini_is_attack(menu->round.kind))){
    draw_standings(r,menu);SDL_RenderPresent(r);return;
  }
  if(mini_is_attack(menu->round.kind) &&
     (menu->screen==MENU_READY || menu->screen==MENU_PLAY || menu->screen==MENU_RESULT)){
    if(menu->screen==MENU_PLAY && !menu->online && menu->human_players>1){
      float sx,sy;
      SDL_Rect saved;
      SDL_RenderGetScale(r,&sx,&sy);
      SDL_RenderGetViewport(r,&saved);
      int count=menu->human_players;
      for(int i=0;i<count;i++){
        SDL_RenderSetScale(r,sx,sy);
        int y=count==2?WINDOW_HEIGHT/4:(i/2)*WINDOW_HEIGHT/2;
        SDL_Rect view={(i%2)*WINDOW_WIDTH/2,y,WINDOW_WIDTH/2,WINDOW_HEIGHT/2};
        SDL_RenderSetViewport(r,&view);
        SDL_RenderSetScale(r,sx*.5f,sy*.5f);
        draw_attack(r,menu,&menu->attack_rounds[i],i);
      }
      SDL_RenderSetScale(r,sx,sy);
      SDL_RenderSetViewport(r,&saved);
    }else draw_attack(r,menu,&menu->round,menu->online?menu->player:0);
    SDL_RenderPresent(r);
    return;
  }
  if(mini_is_defense(menu->round.kind) &&
     (menu->screen==MENU_READY || menu->screen==MENU_PLAY || menu->screen==MENU_RESULT)){
    draw_defense(r,menu);SDL_RenderPresent(r);return;
  }
  if (menu->screen == MENU_MODE) {
    label(r, 60, 42, "SELECT MODE", 6, ink);
    if (menu->online) {
      char identity[256];
      snprintf(identity, sizeof identity, "YOU P%d / %d", menu->player + 1,
               menu->players);
      label(r, 580, 82, identity, 3, ink);
    }
    for (int i = 0; i < 2; i++) {
      box(r, 100, 130 + i * 80, 680, 60, i == menu->selection ? gold : white);
      const char *text = i ? "MINIGAME MODE" : "SUGOROKU";
      label(r, 125, 150 + i * 80, text, 4, ink);
    }
    const char *hint = "UP DOWN / A SELECT / B BACK / ESC EXIT";
    if (menu->online) {
      if (!menu->connected)
        hint = "WAITING FOR PLAYERS / ESC EXIT";
      else if (menu->player != 0)
        hint = "P1 SELECTS MINIGAME / ESC EXIT";
    }
    label(r, 60, 430, hint, 2, ink);
  } else {
    const MiniRound *round = &menu->round;
    if(round->kind==MINI_ARROWS && menu->screen==MENU_PLAY){
      render_arrow_field(r,&menu->arrows,menu->online?menu->player:0);
      box(r,30,20,200,5,0xd4e3dc);
      box(r,30,20,(int)(200*fmaxf(0,1-menu->arrows.elapsed/ARROW_DURATION)),5,0x36866f);
      for(int i=0;i<menu->arrows.count;i++){
        bool out=menu->arrows.players[i].out;
        circle(r,40+32*i,456,8,out?0x848882:seat_color(i));
      }
      SDL_RenderPresent(r);
      return;
    }
    if(round->kind==MINI_TREE && menu->screen==MENU_PLAY){
      render_timber_field(r,&menu->timber,menu->online?menu->player:0);
      SDL_RenderPresent(r);return;
    }
    if(round->kind==MINI_ROPE && menu->screen==MENU_PLAY){render_rope_field(r,&menu->rope);SDL_RenderPresent(r);return;}
    if(round->kind==MINI_HERBS && menu->screen==MENU_PLAY){
      render_herb_field(r,&menu->field,menu->online?menu->player:0);
      box(r,30,20,200,5,0xd4e3dc);
      box(r,30,20,(int)(200*fmaxf(0,1-menu->field.elapsed/HERB_DURATION)),5,0x36866f);
      for(int i=0;i<menu->field.count;i++){
        int x=30+i*213,points=menu->field.players[i].score;
        box(r,x,455,170,5,0xd4e3dc);
        box(r,x,455,points>85?170:points*2,5,seat_color(i));
      }
      SDL_RenderPresent(r);return;
    }
    if (menu->screen == MENU_READY) {
      menu_header(r,mini_title(round->kind),ink);
      label_centered(r,711,21,mini_time[round->kind],3,gold);
      panel(r,24,97,450,280,12,0xffffff);
      panel(r,486,97,370,280,12,0xffffff);
      label(r,45,108,"れんしゅう",2,green);
      if(round->kind==MINI_TREE)label(r,176,108,"振る / Yボタン / Aキー",2,ink);
      if(round->kind==MINI_ROPE)label(r,176,108,"切る  Yボタン / Aキー",2,ink);
      // Render a live practice field in the left pane.
      SDL_Rect saved;
      float sx, sy;
      SDL_RenderGetViewport(r, &saved);
      SDL_RenderGetScale(r, &sx, &sy);
      SDL_Rect preview = {34, 134, 430, 235};
      SDL_RenderSetViewport(r, &preview);
      render_set_preview(menu->online?menu->player:0);
      SDL_RenderSetScale(r, sx * 430.0f / 880, sy * 235.0f / 480);
      if(round->kind==MINI_HERBS)render_herb_field(r,&menu->field,0);
      else if(round->kind==MINI_ROPE)render_rope_field(r,&menu->rope);
      else if(round->kind==MINI_TREE)render_timber_field(r,&menu->timber,0);
      else if(round->kind==MINI_ARROWS)render_arrow_field(r,&menu->arrows,0);
      render_set_preview(-1);
      SDL_RenderSetScale(r, sx, sy);
      SDL_RenderSetViewport(r, &saved);
      label(r,506,119,"あそびかた",4,green);
      for(int i=0;i<(int)SDL_arraysize(rules[0]) && rules[round->kind][i];i++)
        label(r,506,165+i*27,rules[round->kind][i],2,ink);
      label(r,506,341,mini_control[round->kind],2,green);
      const char *hint="A / Enter  はじめる";
      if(menu->online){
        hint=menu->prepared?"ほかのプレイヤーをまっています":"A / Enter  準備完了";
        for(int seat=0;seat<menu->players;seat++){
          int x=40+204*seat;
          player_badge(r,x,389,seat,seat>=menu->human_players);
          bool ready=(menu->prepared_mask&(1<<seat))!=0;
          label(r,x+76,396,ready?"準備完了":"準備中",2,ready?green:ink);
        }
      }
      if(menu->countdown>0)hint="まもなくスタート";
      menu_footer(r,menu->board_round?"すごろく  /  ミニゲーム":"B  戻る",hint);
      if(menu->countdown>0)draw_countdown(r,menu->countdown);
    }
  }
  SDL_RenderPresent(r);
}
