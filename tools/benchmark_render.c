#define SDL_MAIN_HANDLED
#include "render.h"
#include "drawing.h"
#include "game.h"
#include <assert.h>
#include <stdio.h>
int main(void){SDL_SetMainReady();SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));SDL_Window *w=SDL_CreateWindow("bench",0,0,1920,1080,0);SDL_Renderer *r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);assert(r);SDL_RenderSetLogicalSize(r,880,480);assert(render_init(r));GameState g;game_reset(&g);for(int k=0;k<2;k++){SDL_SetWindowSize(w,k?3840:1920,k?2160:1080);render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);Uint64 begin=SDL_GetPerformanceCounter();for(int i=0;i<20;i++){render_update_board(&g,SDL_GetPerformanceCounter());render_frame(r,&g);}printf("%d x %d: %.2f ms/frame\n",k?3840:1920,k?2160:1080,1000.0*(SDL_GetPerformanceCounter()-begin)/SDL_GetPerformanceFrequency()/20);}render_destroy();drawing_destroy();SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();}
