#define SDL_MAIN_HANDLED
#include "game.h"
#include "render.h"
#include "input.h"
#include "mini_render.h"
#include "mini_session.h"
#include "title.h"
#include "job_menu.h"
#include "lobby.h"
#include "map.h"
#include "battle.h"
#include "drawing.h"
#include <assert.h>
#include <stdio.h>
static void save(SDL_Renderer *r,const char *name) {
 SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,880,480,32,SDL_PIXELFORMAT_ARGB8888);
 assert(SDL_RenderReadPixels(r,NULL,s->format->format,s->pixels,s->pitch)==0);
 assert(SDL_SaveBMP(s,name)==0);SDL_FreeSurface(s);
}
static void check_room_button(SDL_Renderer *r,int y,bool selected) {
 Uint8 rgb[4];
 const SDL_Rect area={234,y,1,1};
 assert(SDL_RenderReadPixels(r,&area,SDL_PIXELFORMAT_RGBA32,rgb,4)==0);
 assert(selected ? rgb[0]>rgb[2]+40 : rgb[1]>rgb[0]+15);
}
static void gallery(SDL_Renderer *r) {
 TitleScreen title;
 assert(title_init(&title,r));
 title.settings=true;
 title.option=TITLE_BGM+1;
 title.volume[TITLE_BGM]=65;
 title_draw(&title,r);
 save(r,"volume.bmp");
 GameState game;
 game_reset(&game);
 Network lan={0};
 bool online=false;
 Lobby lobby={.page=3};
 lobby_draw(&lobby,&lan,&title,r);
 save(r,"play-style.bmp");
 lobby.page=4;
 lobby.selection=1;
 lobby_draw(&lobby,&lan,&title,r);
 save(r,"player-count.bmp");
 lobby.page=0;
 lobby.selection=0;
 lobby_draw(&lobby,&lan,&title,r);
 check_room_button(r,156,true);
 check_room_button(r,334,false);
 save(r,"room-create-selected.bmp");
 InputState hover={.mouse_moved=true,.mouse_x=440,.mouse_y=334};
 assert(lobby_update(&lobby,&lan,&game,&online,0,hover,0)==0);
 assert(lobby.selection==1);
 lobby_draw(&lobby,&lan,&title,r);
 check_room_button(r,156,false);
 check_room_button(r,334,true);
 save(r,"room-join-selected.bmp");
 game_add_npcs(&game,1);
 job_menu_load_art(r);
 job_menu_draw(r,&title,&(JobMenu){.choice=JOB_HERO},&game,false);
 save(r,"jobs.bmp");
 GameState named;
 game_reset(&named);
 game_add_npcs(&named,4);
 JobMenu job_menu={.seat=0,.choice=JOB_HERO};
 assert(drawing_text_supported("ノア20"));
 assert(!drawing_text_supported("🙂"));
 assert(job_menu_input(&job_menu,&named,(InputState){.edit_name=true},true)==JOB_MENU_NAME_EDIT);
 assert(job_menu_input(&job_menu,&named,(InputState){.text="ノア"},true)==JOB_MENU_NONE);
 assert(!strcmp(job_menu.name,"ノア"));
 assert(job_menu_input(&job_menu,&named,(InputState){.enter=true},true)==JOB_MENU_NONE);
 assert(!job_menu.editing_name);
 assert(game_confirm_job(&named,0,JOB_HERO,job_menu.name));
 assert(game_confirm_job(&named,1,JOB_MAGE,"ユイ"));
 job_menu=(JobMenu){.seat=2,.choice=JOB_THIEF};
 job_menu_draw(r,&title,&job_menu,&named,true);
 save(r,"jobs-online.bmp");
 assert(game_confirm_job(&named,2,JOB_THIEF,"レン"));
 assert(game_confirm_job(&named,3,JOB_TANK,"ナギ"));
 job_menu=(JobMenu){.seat=0,.choice=JOB_HERO};
 job_menu_draw(r,&title,&job_menu,&named,true);
 save(r,"jobs-ready.bmp");
 assert(job_menu_input(&job_menu,&named,(InputState){.confirm=true},true)==JOB_MENU_START);
 job_menu_destroy_art();
 game.players[0].job_id=JOB_HERO;
 render_set_jobs(&game);
 MiniMenu menu;
 mini_menu_init(&menu,4);
 menu.human_players=1;
 menu.board_round=true;
 menu.screen=MENU_RESULT;
 menu.scores[0]=28;
 menu.scores[1]=12;
 menu.scores[2]=23;
 menu.scores[3]=12;
 mini_menu_draw(r,&menu);
 save(r,"ranking.bmp");
 render_update_board(&game,SDL_GetPerformanceCounter());
 render_frame(r,&game);
 save(r,"board.bmp");
 render_toggle_camera();
 for(int i=1;i<=90;i++)render_update_board(&game,SDL_GetPerformanceCounter()+i*(SDL_GetPerformanceFrequency()/120));
 render_frame(r,&game);
 save(r,"party-rear.bmp");
 render_toggle_camera();
 render_set_map(true);
 render_frame(r,&game);
 save(r,"overview.bmp");
 render_set_map(false);
 render_release_stage();
 game.map.vehicle_position=map_shop_position();
 game.turn.phase=PHASE_SHOP;
 game.turn.shop_pending=3;
 game.turn.steps_left=6;
 game.players[0].coins=91;
 game.players[0].items[SHOP_DOUBLE_DICE]=1;
 render_set_shop_menu(0,SHOP_TRIPLE_DICE);
 render_update_board(&game,SDL_GetPerformanceCounter());
 assert(!render_busy(&game));
 render_frame(r,&game);
 save(r,"store.bmp");
 render_release_stage();
 game.map.vehicle_position=BOARD_TILE_COUNT-1;
 game.turn.phase=PHASE_BATTLE;
 battle_start(&game,true,0);
 render_update_board(&game,SDL_GetPerformanceCounter());
 render_frame(r,&game);
 save(r,"boss.bmp");
 game.battle.phase=BATTLE_WON;
 game.battle.hp=0;
 game.battle.log_count=5;
 for(int i=0;i<4;i++)
   game.battle.log[i]=(BattleLog){BATTLE_LOG_ATTACK,i,10+i};
 game.battle.log[4]=(BattleLog){BATTLE_LOG_WIN,-1,0};
 render_frame(r,&game);
 save(r,"victory.bmp");
 title_destroy(&title);
}
int main(void) {
 SDL_SetMainReady();SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));
 SDL_Window *w=SDL_CreateWindow("test",0,0,880,480,0);SDL_Renderer *r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);assert(r);
 assert(render_init(r));GameState g;game_reset(&g);render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);save(r,"hero-start.bmp");
 g.turn.turn_number=1;g.map.vehicle_position=7;
 Uint32 begin=SDL_GetTicks();for(int i=0;i<60;i++){render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);SDL_Delay(5);}printf("60 frames including waits: %u ms\n",SDL_GetTicks()-begin);save(r,"hero-moved.bmp");
 assert(!render_rear_camera());
 render_toggle_camera();assert(render_rear_camera());
 render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);save(r,"hero-rear.bmp");
 render_toggle_camera();assert(!render_rear_camera());
 SDL_Event xkey;SDL_zero(xkey);xkey.type=SDL_KEYDOWN;xkey.key.keysym.sym=SDLK_x;
 SDL_PushEvent(&xkey);assert(input_read().switch_view);
 xkey.key.repeat=1;SDL_PushEvent(&xkey);assert(!input_read().switch_view);
 SDL_Event e;SDL_zero(e);e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_b;SDL_PushEvent(&e);assert(input_read().back);
 MiniMenu menu;mini_menu_init(&menu,2);menu.screen=MENU_PLAY;mini_menu_update(&menu,(InputState){.back=true},0,0);assert(menu.screen==MENU_READY);
 mini_menu_update(&menu,(InputState){.back=true},0,0);assert(menu.screen==MENU_GAMES);
 mini_menu_update(&menu,(InputState){.back=true},0,0);assert(menu.screen==MENU_MODE);
 MiniSession session={0};session.phase=LAN_MINI_PLAY;
 mini_session_command(&session,2,1,0,MINI_BACK,0,0);assert(session.phase==LAN_MINI_READY);
 mini_session_command(&session,2,0,0,MINI_BACK,0,0);assert(session.phase==LAN_MINI_READY);
 mini_session_command(&session,2,1,session.epoch,MINI_BACK,0,0);assert(session.phase==LAN_MINI_SELECT);
 mini_session_command(&session,2,1,session.epoch,MINI_BACK,0,0);assert(session.phase==LAN_MINI_OFF);
 if(SDL_getenv("MINIGAME_SCREENSHOTS"))gallery(r);
 render_destroy();drawing_destroy();SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();puts("Hero rendering, movement, keyboard B, local and shared Back transitions passed.");
}
