#define SDL_MAIN_HANDLED
#include "render.h"
#include "drawing.h"
#include "game.h"
#include "input.h"
#include "network.h"
#include <assert.h>
#include <stdio.h>
int main(void){SDL_SetMainReady();SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));SDL_Window*w=SDL_CreateWindow("ui",0,0,880,480,0);SDL_Renderer*r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);assert(r);assert(render_init(r));GameState g;game_reset(&g);assert(!g.turn.dice_prepared_mask);render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);g.turn.dice_prepared_mask=true;render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);render_set_map(true);assert(render_map_open());render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);render_set_map(false);
SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_d;SDL_PushEvent(&e);InputState in=input_read();assert(in.open_items&&!in.open_map&&!in.prepare_dice&&!in.confirm);
e.key.keysym.sym=SDLK_m;SDL_PushEvent(&e);in=input_read();assert(in.open_map&&!in.open_items);
e.key.keysym.sym=SDLK_KP_PLUS;SDL_PushEvent(&e);assert(input_read().open_map);
e.key.keysym.sym=SDLK_a;SDL_PushEvent(&e);in=input_read();assert(in.prepare_dice&&!in.open_map&&!in.confirm);e.key.repeat=1;SDL_PushEvent(&e);assert(!input_read().prepare_dice);
assert(render_inventory_choice(400,170)==SHOP_POTION&&render_inventory_choice(400,305)==SHOP_TRIPLE_DICE);
assert(render_board_back_choice(350,270)==1&&render_board_back_choice(520,270)==0&&render_board_back_choice(0,0)<0);
render_destroy();drawing_destroy();SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();
Network server,clients[2];GameState authority,games[2];game_reset(&authority);assert(network_server(&server,2,28777));for(int i=0;i<2;i++){game_reset(&games[i]);assert(network_open(&clients[i],"127.0.0.1",2,28777));}
for(int t=0;t<100;t++){assert(network_tick(&server,&authority,false,t*20));for(int i=0;i<2;i++)assert(network_tick(&clients[i],&games[i],false,t*20));}
assert(!game_jobs_ready(&authority));assert(network_select_job(&clients[0],&games[0],JOB_MAGE));assert(network_select_job(&clients[1],&games[1],JOB_HERO));
for(int t=100;t<120;t++){assert(network_tick(&server,&authority,false,t*20));for(int i=0;i<2;i++)assert(network_tick(&clients[i],&games[i],false,t*20));}
assert(game_jobs_ready(&authority)&&games[0].players[1].job_id==JOB_HERO&&games[1].players[0].job_id==JOB_MAGE);
assert(!authority.turn.dice_prepared_mask);
assert(network_start_jobs(&clients[0],&games[0]));
assert(network_mini_command(&clients[0],MINI_BOARD,0,2400));
for(int t=0;t<2000&&!clients[1].mini.from_board;t++){
 assert(network_tick(&server,&authority,false,2400));
 for(int i=0;i<2;i++)assert(network_tick(&clients[i],&games[i],false,2400));
}
assert(clients[1].mini.from_board);
assert(network_prepare_dice(&clients[1],&games[1]));for(int t=120;t<150;t++){assert(network_tick(&server,&authority,false,t*20));for(int i=0;i<2;i++)assert(network_tick(&clients[i],&games[i],false,t*20));}assert(authority.turn.dice_prepared_mask==2);
assert(network_prepare_dice(&clients[0],&games[0]));for(int t=150;t<220;t++){assert(network_tick(&server,&authority,false,t*20));for(int i=0;i<2;i++)assert(network_tick(&clients[i],&games[i],false,t*20));}assert(authority.turn.dice_prepared_mask==3&&games[0].turn.dice_prepared_mask==3&&games[1].turn.dice_prepared_mask==3);assert(!authority.turn.turn_number);game_confirm(&authority,4400);assert(authority.turn.dice_prepared_mask==2);for(int i=0;i<2;i++)network_close(&clients[i]);network_close(&server);puts("Board UI, keyboard edges, map toggle, job synchronization and authorized LAN dice preparation passed.");}
