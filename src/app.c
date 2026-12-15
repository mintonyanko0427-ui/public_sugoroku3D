#define SDL_MAIN_HANDLED
#include "game.h"
#include "battle.h"
#include "defense.h"
#include "input.h"
#include "inventory.h"
#include "joycon.h"
#include "network.h"
#include "render.h"
#include "motion.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "launch.h"
#include "mini_render.h"
#include "online_menu.h"
#include "title.h"
#include "drawing.h"
#include "lobby.h"
#include "music.h"
#include "job_menu.h"

static JobMenu job_menu_for_seat(const GameState *game,int seat){
    JobMenu menu={.seat=seat,.choice=game_suggest_job(game,seat)};
    memcpy(menu.name,game->players[seat].name,sizeof menu.name);
    return menu;
}

static void update_board(const GameState *game,Uint64 counter){
    if(render_update_board(game,counter))music_effect(SE_MOVE);
}

static Music board_music(const GameState *game,bool busy){
    if(busy || game->turn.phase!=PHASE_BATTLE)return MUSIC_MAP;
    const BattleState *battle=&game->battle;
    if(!battle->boss || battle_preparing_defense(battle) || battle_defending(battle))
        return MUSIC_BATTLE;
    /* Keep the battle track between a boss defense and the next attack cue. */
    if(battle->phase==BATTLE_PLAYER && battle->defense.serial>0)return MUSIC_BATTLE;
    return MUSIC_BOSS;
}

static Music minigame_music(const MiniMenu *menu){
    MiniKind kind=menu->round.kind;
    if(mini_is_attack(kind) || mini_is_defense(kind)){
        if(menu->screen==MENU_PLAY ||
           (menu->screen==MENU_READY && menu->countdown>0) ||
           (menu->screen==MENU_RESULT && menu->board_round))
            return MUSIC_BATTLE;
    }
    if(menu->screen==MENU_PLAY)return MUSIC_MINI_PLAY;
    if(menu->screen==MENU_READY)return MUSIC_MINI_EXPLANATION;
    return MUSIC_SILENT;
}

static void draw_board_scene(SDL_Renderer *renderer,const GameState *game){
    music_select(board_music(game,render_busy(game)));
    render_frame(renderer,game);
}

static void draw_minigame_scene(SDL_Renderer *renderer,const MiniMenu *menu){
    music_select(minigame_music(menu));
    mini_menu_draw(renderer,menu);
}


typedef struct {int selected,direction,shopper;} InventoryMenu;
typedef struct {bool open;int choice,direction;} DiceMenu;

static int board_dice_input(DiceMenu *menu,const GameState *game,int seat,InputState *input,bool available){
    if(!available){*menu=(DiceMenu){0};return -1;}
    const Player *p=&game->players[seat];
    bool used=(game->turn.item_used_mask&(1u<<seat))!=0;
    bool owns[]={true,inventory_can_use(p,SHOP_DOUBLE_DICE,used),inventory_can_use(p,SHOP_TRIPLE_DICE,used)};
    if(!menu->open){
        if(!input->prepare_dice)return -1;
        input->confirm=false;
        if(!owns[1] && !owns[2])return 0;
        menu->open=true;
        return -1;
    }
    InputState choice=*input;
    *input=(InputState){0};
    if(choice.back || choice.open_map){*menu=(DiceMenu){0};return -1;}
    int step=(choice.down || choice.right)-(choice.up || choice.left);
    if(step && step!=menu->direction){
        do menu->choice=(menu->choice+step+BOARD_MAX_DICE)%BOARD_MAX_DICE;
        while(!owns[menu->choice]);
        music_effect(SE_FOCUS);
    }
    menu->direction=step;
    if(!choice.prepare_dice)return -1;
    int extra=menu->choice;
    *menu=(DiceMenu){0};
    return extra;
}
typedef struct {bool open, yes;} BoardBackMenu;

static bool board_back_input(BoardBackMenu *menu,InputState *input){
    InputState choice=*input;
    *input=(InputState){0};
    if(choice.back){menu->open=false;return false;}
    if(choice.left || choice.up)menu->yes=true;
    if(choice.right || choice.down)menu->yes=false;
    int clicked=choice.clicked?render_board_back_choice(choice.mouse_x,choice.mouse_y):-1;
    if(clicked>=0)menu->yes=clicked!=0;
    if(!(choice.confirm || choice.open_items || clicked>=0))return false;
    menu->open=false;
    return menu->yes;
}

static bool board_shop_input(InventoryMenu *menu,GameState *game,Network *online,InputState *input){
    int viewer=online?online->seat:-1;
    if(game->turn.phase!=PHASE_SHOP){
        *menu=(InventoryMenu){.shopper=-1};
        render_set_shop_menu(viewer,0);
        return true;
    }
    int active=inventory_shopper(game,viewer);
    bool entered=active!=menu->shopper;
    if(entered)*menu=(InventoryMenu){.shopper=active};
    render_set_shop_menu(viewer,menu->selected);
    InputState choice=*input;
    *input=(InputState){0};
    render_set_map(false);
    if(active<0 || render_busy(game) || (online && online->ready!=online->total))return true;

    int step=(int)choice.down-(int)choice.up;
    int options=SHOP_ITEM_COUNT+1;
    if(step && step!=menu->direction){
        menu->selected=(menu->selected+step+options)%options;
        music_effect(SE_FOCUS);
    }
    menu->direction=step;
    int clicked=choice.clicked?render_inventory_choice(choice.mouse_x,choice.mouse_y):-1;
    if(clicked>=0)menu->selected=clicked;
    if(choice.back)menu->selected=SHOP_ITEM_COUNT;
    render_set_shop_menu(viewer,menu->selected);
    if(choice.back || (clicked<0 && (entered || !(choice.confirm || choice.open_items))))return true;

    ShopAction action=menu->selected==SHOP_ITEM_COUNT?SHOP_LEAVE:SHOP_BUY;
    ShopItem item=action==SHOP_BUY?(ShopItem)menu->selected:SHOP_POTION;
    if(action==SHOP_BUY && !inventory_can_buy(&game->players[active],item))return true;
    if(online)return network_inventory_action(online,game,action,item);
    inventory_action(game,active,action,item);
    return true;
}

static InputState shared_defense_input(int seat,bool *held,unsigned *held_directions){
    static const SDL_Scancode keys[3][5]={
        {SDL_SCANCODE_A,SDL_SCANCODE_D,SDL_SCANCODE_W,SDL_SCANCODE_S,SDL_SCANCODE_F},
        {SDL_SCANCODE_J,SDL_SCANCODE_L,SDL_SCANCODE_I,SDL_SCANCODE_K,SDL_SCANCODE_O},
        {SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_6,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_5,SDL_SCANCODE_KP_ENTER}
    };
    const SDL_Scancode *map=keys[seat-1];
    const Uint8 *state=SDL_GetKeyboardState(NULL);
    bool press=state[map[4]]!=0;
    InputState input={.left=state[map[0]],.right=state[map[1]],.up=state[map[2]],.down=state[map[3]],.confirm=press && !*held};
    *held=press;
    unsigned directions=(input.left?DEFENSE_GUARD_LEFT:0) |
                        (input.right?DEFENSE_GUARD_RIGHT:0) |
                        (input.up?DEFENSE_GUARD_UP:0) |
                        (input.down?DEFENSE_GUARD_DOWN:0);
    input.defense_gesture=directions & ~*held_directions;
    *held_directions=directions;
    return input;
}

/* 120 Hz frame budget includes rendering; expensive frames do not add a delay. */
static void finish_frame(Uint64 start,double frequency,double *deadline) {
  double interval=frequency/TARGET_FPS;
  if(!*deadline || start>*deadline+interval)*deadline=(double)start;
  *deadline+=interval;
  double remaining=(*deadline-SDL_GetPerformanceCounter())*1000.0/frequency;
  if(remaining>0)SDL_Delay((Uint32)ceil(remaining));
}

static SDL_Renderer *create_game_renderer(SDL_Window *window){
  const char *requested=SDL_getenv("SUGOROKU_RENDERER");
  const char *sync=SDL_getenv("SUGOROKU_VSYNC");
  if(!requested || strcmp(requested,"software")){
    for(int i=0;i<SDL_GetNumRenderDrivers();i++){
      SDL_RendererInfo info;
      if(SDL_GetRenderDriverInfo(i,&info)!=0 || strcmp(info.name,"opengl"))continue;
      Uint32 flags=SDL_RENDERER_ACCELERATED;
      if(sync && !strcmp(sync,"1"))flags|=SDL_RENDERER_PRESENTVSYNC;
      SDL_Renderer *renderer=SDL_CreateRenderer(window,i,flags);
      if(!renderer && (flags&SDL_RENDERER_PRESENTVSYNC))
        renderer=SDL_CreateRenderer(window,i,SDL_RENDERER_ACCELERATED);
      if(renderer)return renderer;
      break;
    }
  }
  SDL_Log("SDL software renderer selected");
  return SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
}

int run_window(bool online, const char *address, int players, int port, bool local_only) {
  static Network lan;
  bool join_on_start=online && address;
  if(join_on_start)online=false;
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    SDL_Log("%s", SDL_GetError());
    return 1;
  }
  SDL_Window *window = SDL_CreateWindow(
      "ノーゲーム ノーパーティー", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
      1920, 1080, SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE);
  SDL_Renderer *renderer = window ? create_game_renderer(window) : NULL;
  if (!renderer) {
    SDL_Log("%s", SDL_GetError());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }
  if (SDL_RenderSetLogicalSize(renderer, WINDOW_WIDTH, WINDOW_HEIGHT) != 0) {
    SDL_Log("%s", SDL_GetError());
    drawing_destroy();
  SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }
  srand((unsigned)time(NULL));
  GameState game;
  game_reset(&game);
  game.scene.selected_player_count = players;
  if (online && !network_open(&lan, address, players, port)) {
    fprintf(stderr, "Could not %s on TCP port %d.\n",
            address ? "connect" : "listen", port);
    drawing_destroy();
  SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }
  if(online && lan.host)lan.fill_npcs=true;
  TitleScreen title_screen;
  if (!title_init(&title_screen, renderer)) {
    SDL_Log("Could not load title UI assets: %s", SDL_GetError());
    if (online) network_close(&lan);
    drawing_destroy();
  SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }
  if (!render_init(renderer)) {
    SDL_Log("Could not load hero/dice animation assets: %s", SDL_GetError());
    title_destroy(&title_screen);
    if (online) network_close(&lan);
    drawing_destroy();
  SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window); SDL_Quit();
    return 1;
  }
  SDL_StopTextInput();
  job_menu_load_art(renderer);
  bool showing_title = true, showing_room=false, choosing_job=false;
  JobMenu jobs={0};
  Lobby lobby={.page=3};
  if(online){lobby.page=2;snprintf(lobby.address,sizeof lobby.address,"%s",address?address:"");}
  bool pending_local_minigame = false;
  InventoryMenu inventory={0};
  BoardBackMenu board_back={0};
  BoardWait local_wait={0}, online_wait={0};
  joycon_start();
  music_init();
  MiniMenu menu;
  mini_menu_init(&menu, players);
  Uint64 last_frame=SDL_GetPerformanceCounter();
  double frequency=(double)SDL_GetPerformanceFrequency(),deadline=0;
  Uint32 defense_sent=0;
  int old_defense_flags=-1,old_defense_serial=0;
  bool shared_pressed[MAX_PLAYERS]={0};
  unsigned shared_directions[MAX_PLAYERS]={0};
  DiceMenu dice_menu[MAX_PLAYERS]={0};
  char old_title[120] = "";
  for (;;) {
    Uint64 frame_started=SDL_GetPerformanceCounter();
    float dt=(float)((frame_started-last_frame)/frequency);
    last_frame=frame_started;
    InputState input = input_read();
    bool entering_board_minigame=online && lan.mini.from_board && lan.mini.phase!=LAN_MINI_OFF;
    if(showing_title || showing_room || choosing_job || menu.screen==MENU_MODE ||
       (menu.screen==MENU_BOARD && !entering_board_minigame))
      input.back|=input.joycon_back;
    if (input.cancel && !(input.escape && choosing_job && jobs.editing_name)) break;
    if(showing_room){
      music_select(MUSIC_START);
      int old_page=lobby.page,old_selection=lobby.selection;
      int result=lobby_update(&lobby,&lan,&game,&online,port,input,SDL_GetTicks());
      if(online && lan.host)lan.fill_npcs=true;
      if(!result && old_page==lobby.page && old_selection!=lobby.selection)music_effect(SE_FOCUS);
      if(result<0){showing_room=false;showing_title=true;}
      else if(result==2){
        showing_room=false;online=false;players=1;game_reset(&game);game_add_npcs(&game,players);
        mini_menu_init(&menu,MAX_PLAYERS);menu.human_players=players;choosing_job=true;
        jobs=job_menu_for_seat(&game,0);
      }
      else if(result==1){
        showing_room=false;mini_menu_init(&menu,lan.participants);menu.online=online;players=lan.total;
        menu.human_players=players;menu.player=lan.seat;menu.network_epoch=lan.mini.epoch;
        choosing_job=true;jobs=job_menu_for_seat(&game,lan.seat);
      }
      else lobby_draw(&lobby,&lan,&title_screen,renderer);
      finish_frame(frame_started,frequency,&deadline);continue;
    }
    int roll_choice[MAX_PLAYERS]={-1,-1,-1,-1};
    int dice_choices[MAX_PLAYERS]={-1,-1,-1,-1};
    Uint32 now=SDL_GetTicks();
    bool leave_board=board_back.open && board_back_input(&board_back,&input);
    if(!board_back.open && !leave_board && !showing_title && !choosing_job &&
       menu.screen==MENU_BOARD && game.turn.phase==PHASE_BATTLE){
      if(battle_defending(&game.battle)){
        const DefenseState *d=&game.battle.defense;
        if(online){
          int flags=defense_flags(input);
          if(flags!=old_defense_flags || d->serial!=old_defense_serial ||
             (flags&(DEFENSE_CONFIRM|DEFENSE_GUARD_MASK)) || now-defense_sent>=33){
            if(!network_defense_input(&lan,&game,flags,now))goto lan_disconnected;
            defense_sent=now;
            old_defense_flags=flags;old_defense_serial=d->serial;
          }
        }else for(int seat=0;seat<players;seat++){
          InputState control=seat==0?input:shared_defense_input(seat,&shared_pressed[seat],&shared_directions[seat]);
          if(d->active_mask==(1<<seat))control=input;
          battle_defense_input(&game,seat,d->serial,d->seed,defense_flags(control),now);
        }
      }
      input=(InputState){0};
    }
    if(!board_back.open && !leave_board && !showing_title && !choosing_job && menu.screen==MENU_BOARD){
      bool waiting=online?lan.mini.phase!=LAN_MINI_OFF:pending_local_minigame;
      if(!board_shop_input(&inventory,&game,online?&lan:NULL,&input))goto lan_disconnected;
      if(input.open_map){render_set_map(!render_map_open());input.confirm=false;}
      if(input.back && render_map_open()){render_set_map(false);input.back=false;}
      bool available=!waiting && !game.game_over && !render_busy(&game);
      int first=online?lan.seat:0,last=online?first+1:game_human_count(&game);
      for(int seat=first;seat<last;seat++){
        InputState secondary={0};
        InputState *command=&input;
        if(!online && seat>0){
          secondary=shared_defense_input(seat,&shared_pressed[seat],&shared_directions[seat]);
          secondary.prepare_dice=secondary.confirm;
          command=&secondary;
        }
        roll_choice[seat]=board_dice_input(&dice_menu[seat],&game,seat,command,
                            available && (!online || lan.ready==lan.total) && game_can_roll(&game,seat));
        if(dice_menu[seat].open)dice_choices[seat]=dice_menu[seat].choice;
        if(dice_menu[seat].open || roll_choice[seat]>=0)render_set_map(false);
      }
      if(render_map_open() || !game.game_over)input.confirm=false;
    }else{
      memset(dice_menu,0,sizeof dice_menu);
      inventory=(InventoryMenu){0};
      render_set_shop_menu(online?lan.seat:-1,0);
      render_set_map(false);
    }
    render_set_dice_choices(dice_choices);
    if (!showing_title && menu.screen==MENU_BOARD && input.switch_view)
      render_toggle_camera();
    if (!showing_title && !choosing_job && input.back && menu.screen == MENU_MODE) {
      if(online)goto leave_room;
      showing_title = local_only;
      if(!showing_title){showing_room=true;lobby.page=3;lobby.selection=0;}
      title_screen.settings = false;
      input = (InputState){0};
    }
    if (!showing_title && !choosing_job && input.back && menu.screen == MENU_BOARD) {
      board_back=(BoardBackMenu){.open=true};
      input=(InputState){0};
    }
    if(leave_board){
      render_release_stage();
      menu.screen = MENU_MODE;
      menu.selection = 0;
      input = (InputState){0};
    }
    render_set_board_back(board_back.open,board_back.yes);
    if (online) {
      if(roll_choice[lan.seat]>=0 && !network_roll_dice(&lan,&game,roll_choice[lan.seat],now))goto lan_disconnected;
      if (!network_tick(&lan, &game, !choosing_job && menu.screen == MENU_BOARD && input.confirm && !render_busy(&game),
                        now))goto lan_disconnected;
      char title[120];
      if (!lan.revision || lan.ready < lan.total)
        snprintf(title, sizeof title,
                 "Sugoroku | Waiting for players: %d connected", lan.ready);
      else
        snprintf(title,sizeof title,"Sugoroku | P%d | %d players",lan.seat+1,lan.total);
      if (strcmp(old_title, title) != 0) {
        SDL_SetWindowTitle(window, title);
        snprintf(old_title, sizeof old_title, "%s", title);
      }
    }
    if (showing_title) {
      if (online && lan.mini.phase != LAN_MINI_OFF) {
        showing_title = false;
      } else {
        int old_selection=title_screen.selection;
        bool old_settings=title_screen.settings;
        int old_option=title_screen.option;
        int old_bgm=title_screen.volume[TITLE_BGM],old_se=title_screen.volume[TITLE_SE];
        bool old_fullscreen=title_screen.fullscreen;
        bool start=title_update(&title_screen,window,input);
        bool preview_se=old_se!=title_screen.volume[TITLE_SE];
        if(preview_se || old_bgm!=title_screen.volume[TITLE_BGM])
          music_set_volume(title_screen.volume[TITLE_BGM],title_screen.volume[TITLE_SE]);
        if(start || (!old_settings && title_screen.settings))music_effect(SE_START);
        else if(old_settings && (preview_se || old_option!=title_screen.option ||
                old_fullscreen!=title_screen.fullscreen))music_effect(SE_FOCUS);
        else if(!title_screen.settings && old_selection!=title_screen.selection)music_effect(SE_FOCUS);
        if (start){
          showing_title=false;showing_room=!local_only;
          if(local_only){
            game_reset(&game);game_add_npcs(&game,players);
            menu.players=MAX_PLAYERS;menu.human_players=players;choosing_job=true;
            jobs=job_menu_for_seat(&game,0);
          }
          if(join_on_start){lobby_join_hostname(&lobby,address,port);join_on_start=false;}
          else if(!online){lobby.page=3;lobby.selection=0;}
        }
        music_select(title_screen.settings?MUSIC_OPTION:MUSIC_START);
        title_draw(&title_screen, renderer);
        finish_frame(frame_started,frequency,&deadline);
        continue;
      }
    }
    if(choosing_job){
      JobKind old_choice=jobs.choice;
      int old_seat=jobs.seat;
      bool was_editing=jobs.editing_name;
      if(jobs.pending){
        if(game.players[jobs.seat].job_id!=JOB_UNSET)jobs.pending=false;
        else if(game_job_owner(&game,jobs.choice)>=0){
          jobs.pending=false;
          jobs.rejected=true;
        }
      }
      if(game.jobs_started){
        choosing_job=false;
        menu.screen=MENU_MODE;
        menu.selection=0;
      }else if(input.back && !was_editing){
        if(online)goto leave_room;
        int previous=game.players[old_seat].job_id!=JOB_UNSET?old_seat:old_seat-1;
        if(previous>=0){
          jobs=job_menu_for_seat(&game,previous);
          game_release_job(&game,previous);
        }else{
          choosing_job=false;
          showing_title=local_only;
          showing_room=!local_only;
          lobby.page=3;
          lobby.selection=0;
        }
      }else{
        JobMenuAction action=job_menu_input(&jobs,&game,input,online);
        if(action==JOB_MENU_CONFIRM){
          if(online){
            if(!network_select_named_job(&lan,&game,jobs.choice,jobs.name))goto lan_disconnected;
            jobs.pending=game.players[jobs.seat].job_id==JOB_UNSET;
          }else if(game_confirm_job(&game,jobs.seat,jobs.choice,jobs.name) &&
                   jobs.seat+1<game_human_count(&game)){
            jobs=job_menu_for_seat(&game,jobs.seat+1);
          }
        }else if(action==JOB_MENU_START){
          if(online){
            if(!network_start_jobs(&lan,&game))goto lan_disconnected;
          }else game_start_jobs(&game);
        }
      }
      if(was_editing!=jobs.editing_name || !choosing_job){
        if(choosing_job && jobs.editing_name)SDL_StartTextInput();
        else SDL_StopTextInput();
      }
      if(choosing_job && !jobs.pending && jobs.seat==old_seat && jobs.choice!=old_choice)music_effect(SE_FOCUS);
      if(choosing_job){
        music_select(MUSIC_START);
        job_menu_draw(renderer,&title_screen,&jobs,&game,online);
      }
      finish_frame(frame_started,frequency,&deadline);
      continue;
    }
    render_set_jobs(&game);
    render_set_defense_viewer(online?lan.seat:-1);
    if(board_back.open){
      update_board(&game,frame_started);
      draw_board_scene(renderer,&game);
      finish_frame(frame_started,frequency,&deadline);
      continue;
    }
    /* Keep rendering and receiving packets throughout the post-landing pause. */
    if (online && menu.screen == MENU_BOARD)
      update_board(&game, frame_started);
    bool online_pending=online && menu.screen==MENU_BOARD && lan.mini.phase!=LAN_MINI_OFF;
    if (online_pending && !mini_is_attack(lan.mini.kind)) {
      if (!motion_wait_ready(&online_wait,true,render_busy(&game),now,MINI_TRANSITION_WAIT_MS)) {
        draw_board_scene(renderer,&game);finish_frame(frame_started,frequency,&deadline);continue;
      }
    } else online_wait.waiting=false;
    bool was_board = menu.screen == MENU_BOARD;
    menu.battle_round=game.turn.phase==PHASE_BATTLE;
    menu.battle_enemy=game.battle.enemy;
    MenuScreen old_screen=menu.screen;
    int old_selection=menu.selection;
    title_mode_input(&menu, &input);
    if (online) {
      if(old_screen==MENU_MODE && input.confirm && lan.mini.phase==LAN_MINI_OFF &&
         (lan.seat==0 || lan.mini.from_board))music_effect(SE_MODE);
      if (!online_menu_update(&menu, &lan, input, now, dt))goto lan_disconnected;
    }
    if (!was_board || menu.screen != MENU_BOARD) {
      bool returning_to_board = menu.board_round;
      bool completed_local=menu.screen==MENU_RESULT && menu.player+1==menu.players;
      if (!online) {
        const Uint8 *keys=SDL_GetKeyboardState(NULL);
        const SDL_Scancode bindings[3][4]={{SDL_SCANCODE_A,SDL_SCANCODE_D,SDL_SCANCODE_W,SDL_SCANCODE_S},{SDL_SCANCODE_J,SDL_SCANCODE_L,SDL_SCANCODE_I,SDL_SCANCODE_K},{SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_6,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_5}};
        for(int i=1;i<players;i++)menu.local_inputs[i]=(InputState){.left=keys[bindings[i-1][0]],.right=keys[bindings[i-1][1]],.up=keys[bindings[i-1][2]],.down=keys[bindings[i-1][3]]};
        if(menu.round.kind==MINI_TREE || mini_is_attack(menu.round.kind))
          for(int i=1;i<players;i++)menu.local_inputs[i].confirm=shared_defense_input(i,&shared_pressed[i],&shared_directions[i]).confirm;
        if(mini_is_defense(menu.round.kind))
          for(int i=1;i<players;i++)menu.local_inputs[i]=shared_defense_input(i,&shared_pressed[i],&shared_directions[i]);
        mini_menu_update(&menu, input, now, dt);
      }
      if(!online && old_screen==MENU_MODE && (menu.screen==MENU_BOARD || menu.screen==MENU_GAMES))music_effect(SE_MODE);
      else if((old_screen==MENU_MODE || old_screen==MENU_GAMES) && menu.screen==old_screen && old_selection!=menu.selection)music_effect(SE_FOCUS);
      if (menu.screen == MENU_BOARD) {
        if (!online && !returning_to_board) {
          pending_local_minigame = false;
          game_restart(&game);
          game_add_npcs(&game,players);
          game.turn.last_step_ms=now;
        }
        if(!online && returning_to_board)
          game_complete_minigame(&game,completed_local?menu.scores:NULL,now);
        menu.board_round = false;
        update_board(&game, frame_started);
        draw_board_scene(renderer,&game);
      } else {
        if (menu.screen == MENU_MODE){
          music_select(MUSIC_SILENT);
          title_mode_draw(&title_screen,renderer,&menu);
        }else draw_minigame_scene(renderer,&menu);
      }
      finish_frame(frame_started,frequency,&deadline);
      continue;
    }
    if (!online) {
      for(int seat=0;seat<game_human_count(&game);seat++)
        if(roll_choice[seat]>=0)game_roll_choice(&game,seat,roll_choice[seat],now);
      if (input.confirm && !pending_local_minigame && !render_busy(&game) && game.game_over)
        game_confirm(&game, now);
      if(!pending_local_minigame)game_update(&game, now);
      update_board(&game, frame_started);
      if(game_wants_minigame(&game))pending_local_minigame=true;
      if (motion_wait_ready(&local_wait,pending_local_minigame,render_busy(&game),now,MINI_TRANSITION_WAIT_MS)) {
        pending_local_minigame = false;
        menu.board_round = true;
        menu.player = 0;
        memset(menu.scores, 0, sizeof menu.scores);
        if(menu.battle_round){
          mini_menu_start_battle_attack(&menu,combat_pick(),now);
        }else{
          minigame_start(&menu.round,minigame_pick_board(&game.turn.played_minigames));
          menu.screen=MENU_READY;
        }
        draw_minigame_scene(renderer,&menu);
        finish_frame(frame_started,frequency,&deadline);
        continue;
      }
    }
    draw_board_scene(renderer,&game);
    finish_frame(frame_started,frequency,&deadline);
    continue;

lan_disconnected:
    SDL_Log("LAN session ended: %s",lan.error[0]?lan.error:"connection closed");
    snprintf(lobby.error,sizeof lobby.error,"通信が切れました。もう一度へやに入ってください。");
leave_room:
    /* Both voluntary exits and lost connections must release the host port
       and any per-session overlays before the player joins another room. */
    lobby.selection=lan.host?0:1;
    SDL_StopTextInput();
    network_close(&lan);
    online=false;
    showing_room=true;
    showing_title=choosing_job=false;
    lobby.page=0;
    lobby.previous_up=lobby.previous_down=false;
    old_title[0]=0;
    SDL_SetWindowTitle(window,"ノーゲーム ノーパーティー");
    render_release_stage();
    render_set_map(false);
    render_set_board_back(false,false);
    render_set_shop_menu(-1,0);
    board_back=(BoardBackMenu){0};
    inventory=(InventoryMenu){.shopper=-1};
    memset(dice_menu,0,sizeof dice_menu);
    online_wait=(BoardWait){0};
    old_defense_flags=-1;
    pending_local_minigame=false;
    game_reset(&game);
    mini_menu_init(&menu,1);
  }
  music_close();
  lobby_cancel_join(&lobby,&lan);
  SDL_StopTextInput();
  joycon_stop();
  job_menu_destroy_art();
  title_destroy(&title_screen);
  render_destroy();
  if (online)
    network_close(&lan);
  drawing_destroy();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
