#define SDL_MAIN_HANDLED
#include "render.h"
#include "drawing.h"
#include "game.h"
#include "config.h"
#include "input.h"
#include <assert.h>
#include <stdio.h>
static void save(SDL_Renderer *r,const char *path){SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,880,480,32,SDL_PIXELFORMAT_ARGB8888);assert(!SDL_RenderReadPixels(r,NULL,s->format->format,s->pixels,s->pitch));assert(!SDL_SaveBMP(s,path));SDL_FreeSurface(s);}
int main(void){SDL_SetMainReady();SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));SDL_Window *w=SDL_CreateWindow("dice",0,0,880,480,0);SDL_Renderer *r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);assert(r);SDL_RenderSetLogicalSize(r,880,480);assert(render_init(r));GameState g;
/* Drain startup events before submitting the synthetic key press. */
(void)input_read();
SDL_Event e;SDL_zero(e);e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;
assert(SDL_PushEvent(&e)==1);assert(input_read().confirm);
for(int face=1;face<=6;face++){
 game_reset(&g);render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);if(face==1)save(r,"dice-idle.bmp");
 Uint32 start=SDL_GetTicks();game_confirm(&g,start);g.turn.roll_values[0]=g.turn.roll_faces[0][0]=face;g.turn.steps_left=face;render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);
 int captures=0;while(SDL_GetTicks()-start<1450){Uint32 age=SDL_GetTicks()-start;game_update(&g,SDL_GetTicks());render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);assert(g.map.vehicle_position==0);if(face==1 && captures==0 && age>=280){save(r,"dice-jump.bmp");captures++;}if(face==1 && captures==1 && age>=750){save(r,"dice-fall.bmp");captures++;}SDL_Delay(8);}
 char path[64];snprintf(path,sizeof path,"dice-face-%d.bmp",face);save(r,path);
 render_toggle_camera();render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);snprintf(path,sizeof path,"dice-world-rear-%d.bmp",face);save(r,path);render_toggle_camera();
 game_update(&g,start+DICE_ANIMATION_MS+STEP_MS);assert(g.map.vehicle_position==1);
}
render_destroy();drawing_destroy();SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();puts("Enter, six dice results, animation lock and delayed movement passed.");}
