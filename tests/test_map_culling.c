#define SDL_MAIN_HANDLED
/* Include renderer here so deterministic map pixels can be compared without
 * clocks, animated pawns or HUD changing between the two render paths. */
#include "../src/render.c"
#include <assert.h>
static void clear_map(void){for(int i=0;i<frame_width*frame_height;i++){pixels[i]=0xffffffff;depths[i]=0;}}
static double timed_map(bool cull,int frames){Uint64 start=SDL_GetPerformanceCounter();for(int i=0;i<frames;i++){draw_map(cull);}return 1000.0*(SDL_GetPerformanceCounter()-start)/SDL_GetPerformanceFrequency()/frames;}
int main(void){
 SDL_SetMainReady();SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));
 SDL_Window *w=SDL_CreateWindow("culling",0,0,880,480,0);assert(w);SDL_Renderer *r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);assert(r);
 int comparisons=0;
 SDL_setenv("SUGOROKU_MAP_THREADS","8",1);
 GameState board={0};
 Uint64 frequency=SDL_GetPerformanceFrequency(),start=frequency;
 render_update_board(&board,start);
 board.turn.turn_number=1;
 board.map.vehicle_position=1;
 Uint64 slightly_later=start+frequency/4000;
 render_update_board(&board,slightly_later);
 assert(motion.elapsed>0 && motion.elapsed<.001f && render_busy(&board));
 float submillisecond=motion.elapsed;
 for(int i=0;i<5;i++)assert(render_busy(&board));
 render_update_board(&board,slightly_later);
 assert(motion.elapsed==submillisecond);

 /* Oversized and high-DPI outputs must not allocate beyond Full HD. */
 SDL_SetWindowSize(w,3840,2160);assert(resize_frame(r));
 assert(frame_width==1920 && frame_height<=1080);
 SDL_SetWindowSize(w,2160,3840);assert(resize_frame(r));
 assert(frame_width==1920 && frame_height<=1080);

 assert(!stage_model.triangles);
 {
  render_load_world();
  for(int wait=0;wait<5000 && !stage_model.triangles && loading_stage.thread;wait++){
   SDL_Delay(1);
   render_load_world();
  }
  assert(stage_model.triangles && map_batches);
  assert(map_vertex_count>0 && map_vertex_count<(size_t)stage_model.count*3);
  MapTriangle *current=stage_model.triangles;
  render_load_world();
  assert(stage_model.triangles==current);
  motion_use_world(true);SDL_SetWindowSize(w,880,480);assert(resize_frame(r));size_t bytes=(size_t)frame_width*frame_height*sizeof *pixels;Uint32 *reference=malloc(bytes);assert(reference);
  for(int tile=0;tile<BOARD_TILE_COUNT;tile++)for(int view=0;view<2;view++){
   rear_camera=view!=0;
   motion_reset(&motion,tile);
   motion.rear_view=rear_camera;
   board_camera_follow(1);
   Vec3 projected=project((Vec3){motion.x,motion.ground_y+.5f,motion.z});
   assert(fabsf(projected.x-frame_width*.5f)<.01f);
   if(rear_camera)assert(board_forward().x*motion.facing_x+board_forward().z*motion.facing_z>.999f);
   /* Include halfway camera positions as well as the start and goal. */
   float blend=tile>0 && tile<BOARD_TILE_COUNT-1?.5f:0;
   camera_x=motion_tile_x(tile)+(motion_tile_x(tile+1)-motion_tile_x(tile))*blend;
   camera_z=motion_tile_z(tile)+(motion_tile_z(tile+1)-motion_tile_z(tile))*blend;camera_y=motion_tile_y(tile);
   map_serial=false;draw_map_cached(true,true,true);memcpy(reference,pixels,bytes);
   clear_map();draw_map_cached(true,true,false);assert(!memcmp(reference,pixels,bytes));
   map_serial=true;
   Uint32 *indices=map_vertex_indices;
   map_vertex_indices=NULL;draw_map(false);map_vertex_indices=indices;
   if(memcmp(reference,pixels,bytes)){fprintf(stderr,"Image mismatch tile %d view %d\n",tile,view);return 1;}
   assert(map_saved_valid);assert(!memcmp(map_saved_depths,depths,(size_t)frame_width*frame_height*sizeof *depths));
   comparisons++;
  }
  free(reference);
  camera_x=motion_tile_x(0);camera_z=motion_tile_z(0);camera_y=motion_tile_y(0);rear_camera=false;
  camera_forward=(Vec3){0,0,1};
  SDL_SetWindowSize(w,1920,1080);assert(resize_frame(r));
  draw_map(false);double baseline=timed_map(true,8);map_serial=false;double culled=timed_map(true,8);
  draw_map_cached(true,true,true);Uint64 idle_start=SDL_GetPerformanceCounter();for(int j=0;j<20;j++)draw_map_cached(true,true,true);double idle_ms=1000.0*(SDL_GetPerformanceCounter()-idle_start)/SDL_GetPerformanceFrequency()/20;
  printf("Static cache: %.2f ms/frame\n",idle_ms);
  printf("World: %d/%d triangles submitted, %.2f -> %.2f ms/frame (%.2fx), 1080p map-only\n",map_submitted,stage_model.count,baseline,culled,baseline/culled);fflush(stdout);
 }
 render_release_stage();
 assert(!stage_model.triangles && !map_batches && !map_vertex_indices);
 printf("PASS: %d pixel-identical map comparisons across every tile and both camera views.\n",comparisons);
 render_destroy();SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();return 0;
}
