#include "render.h"
#include "motion.h"
#include "config.h"
#include "player.h"
#include "game.h"
#include "inventory.h"
#include "map.h"
#include "battle.h"
#include "defense.h"
#include "minigame.h"
#include "drawing.h"
#include <stdio.h>
#include <stdlib.h>
#include <float.h>
#include <math.h>
#include <string.h>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
/* SDL2 software 3D renderer. Z-buffer resolves the imported hero and tiles. */
static inline float minimum(float a,float b){return a<b?a:b;}
static inline float maximum(float a,float b){return a>b?a:b;}
typedef struct { float x,y,z; } Vec3;
static Vec3 disc_ring[25],sphere_points[9][13];
static void build_primitive_tables(void) {
    const float pi=3.14159265f;
    for(int i=0;i<=24;i++) {
        float angle=i*pi/12;
        disc_ring[i]=(Vec3){cosf(angle),0,sinf(angle)};
    }
    for(int row=0;row<9;row++) {
        float lat=row*pi/8-pi/2;
        for(int col=0;col<13;col++) {
            float lon=col*pi/6;
            sphere_points[row][col]=(Vec3){cosf(lat)*cosf(lon),sinf(lat),cosf(lat)*sinf(lon)};
        }
    }
}
static bool herb_view,map_open,timber_view;
static float timber_zoom,defense_zoom,defense_center_y;
/* Match the vertical projection to the destination used by copy_frame_to.
 * The battle log reserves more space than the defense timer. */
static int arena_height=DEFENSE_FIELD_HEIGHT;
static bool defense_first_person;
static Vec3 defense_eye;
static float defense_sin,defense_cos;
typedef struct {float x,y;Uint8 flash;} HitVisual;
static HitVisual defense_hit_view;
static struct {
    DefenseState pose;
    Uint64 started;
    int serial,seed,elapsed,last_hit,watched;
} defense_hit;
enum { HIT_STOP_MS=60, HIT_FLASH_MS=85, HIT_SHAKE_MS=260 };

static HitVisual hit_visual(float age){
    if(age<0 || age>=HIT_SHAKE_MS)return (HitVisual){0};
    float shake=1-age/HIT_SHAKE_MS;
    float flash=fmaxf(0,1-age/HIT_FLASH_MS);
    return (HitVisual){10*shake*shake*cosf(age*.083f),
                       6*shake*shake*cosf(age*.109f+.55f),(Uint8)(175*flash*flash)};
}

static void draw_hit_flash(SDL_Renderer *r,HitVisual hit){
    if(!hit.flash)return;
    SDL_BlendMode previous=SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(r,&previous);
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r,255,255,255,hit.flash);
    SDL_RenderFillRect(r,&(SDL_Rect){0,0,WINDOW_WIDTH,WINDOW_HEIGHT});
    SDL_SetRenderDrawBlendMode(r,previous);
}
typedef struct {Uint32 index[3],color;} TimberFace;
typedef struct {
    int frames,vertices,count;
    float duration;
    TimberFace *faces;
    Vec3 *poses,*scratch;
    Uint32 *group_ends;
    float *transforms;
    Sint16 *samples;
    Uint32 *pose_colors,*corner_colors;
    Uint8 *cloth;
    int groups,rigid_vertices;
} TimberModel;
static TimberModel timber_pawns[4],timber_trees[3];
static TimberModel idle_animation,dice_model,characters[3],fruit_models[ITEM_KIND_COUNT];
static TimberModel rope_mesh,rope_bodies[4],rope_arms[4];
static TimberModel enemy_models[ENEMY_COUNT];
static float enemy_center_height[ENEMY_COUNT];
static TimberModel joycon_body,joycon_stick;
static JobKind render_jobs[MAX_PLAYERS]={JOB_HERO,JOB_THIEF,JOB_TANK,JOB_MAGE};
static unsigned cloth_colors[MAX_PLAYERS][256];
static bool timber_scene_valid;

static JobKind seat_job(const Player *p,int seat) {
    return p->job_id==JOB_UNSET?(JobKind)seat:p->job_id;
}

void render_set_jobs(const GameState *game) {
    for(int i=0;i<MAX_PLAYERS;i++){
        JobKind job=seat_job(&game->players[i],i);
        if(render_jobs[i]!=job)timber_scene_valid=false;
        render_jobs[i]=job;
    }
}

void render_portrait(SDL_Renderer *r,int seat,SDL_Rect dst){
    SDL_Texture *portrait=drawing_gallery(r,true);
    SDL_Rect src={176*render_jobs[seat],205*seat,176,205};
    if(portrait)SDL_RenderCopy(r,portrait,&src,&dst);
}

static bool prepare_cloth(TimberModel *model,JobKind job) {
    int color_frames=model->pose_colors?model->frames:1;
    model->cloth=malloc((size_t)model->count*color_frames);
    if(!model->cloth)return false;
    for(int frame=0;frame<color_frames;frame++)for(int i=0;i<model->count;i++){
        size_t index=(size_t)frame*model->count+i;
        unsigned color=model->pose_colors?model->pose_colors[index]:model->faces[i].color;
        unsigned r=(color>>16)&255,g=(color>>8)&255,b=color&255;
        unsigned shade=0;
        if(job==JOB_HERO && b>r+17 && 10*b>11*g)shade=b;
        if(job==JOB_THIEF && g>r+10 && g>b+10)shade=g;
        if((job==JOB_TANK || job==JOB_MAGE) && r>62 && 10*r>15*g && 10*r>13*b && 10*b>=9*g)shade=r;
        if(job==JOB_TANK && r>=22 && b<62 && b>=g+3 && g>=r+2)shade=65+b/2;
        model->cloth[index]=(Uint8)shade;
    }
    return true;
}

static void prepare_seat_colors(void) {
    for(int seat=0;seat<MAX_PLAYERS;seat++){
        unsigned base=seat_color(seat);
        for(unsigned shade=1;shade<256;shade++){
            unsigned light=38+shade*217/255;
            cloth_colors[seat][shade]=(((base>>16)*light/255)<<16) |
                ((((base>>8)&255)*light/255)<<8) | ((base&255)*light/255);
        }
    }
}
#include "rope_pivots.h"
static SDL_Texture *board_icons[3][4];
void render_set_map(bool open){map_open=open;}
bool render_map_open(void){return map_open;}
typedef struct {
    Uint64 started;
    Vec3 origin;
    int faces[BOARD_MAX_DICE],count;
} BoardDice;
static BoardDice board_dice[MAX_PLAYERS];
static int dice_round;
static unsigned dice_seen;
static struct {
    int serial,coins,hp,seat;
    Vec3 feet;
    Uint64 started;
} board_effect;
static const float board_effect_seconds=.90f;
static SDL_Texture *frame;
static Uint32 *pixels,*frame_storage;
static bool frame_locked;
static int preview_seat=-1;
static bool map_culling=true,map_cache=true;
static int frame_width,frame_height;
static float *depths;
static float camera_x,camera_z,camera_y;
typedef struct {
 Vec3 v[3],n[3];
 float base[4],metallic,roughness,emission[3],specular,clearcoat,coat_roughness;
 Uint32 double_sided;
} MapTriangle;
typedef struct {MapTriangle *triangles;int count;} MapModel;
static MapModel stage_model;
#include "map_vertices.inc"
static Uint32 *map_saved_pixels;
static float *map_saved_depths;
static bool map_saved_valid,map_saved_rear,map_saved_cull;
static int map_saved_width,map_saved_height;
static float map_saved_x,map_saved_y,map_saved_z,map_saved_fx,map_saved_fz;
static void free_map_snapshot(void){free(map_saved_pixels);free(map_saved_depths);map_saved_pixels=NULL;map_saved_depths=NULL;map_saved_valid=false;}

typedef struct {Vec3 low,high;int count;bool visible;} MapBatch;
static bool map_batch_visible(const MapBatch *batch);
static int *map_face_batch;
static MapBatch *map_batches;
static int map_batch_count;
static Vec3 *map_colors[2];
static void free_map_colors(void){
 free_map_snapshot();
 free_map_vertices();
 for(int i=0;i<2;i++){free(map_colors[i]);map_colors[i]=NULL;}
 free(map_batches);map_batches=NULL;map_batch_count=0;
 free(map_face_batch);map_face_batch=NULL;
}
/* Group nearby faces for tighter bounds, but submit visible triangles in
 * authored order so equal-depth faces still resolve as before. */
static void build_map_batches(void){
 enum { SIDE=20, CELLS=SIDE*SIDE, BATCH_FACES=128 };
 float min_x=FLT_MAX,min_z=FLT_MAX,max_x=-FLT_MAX,max_z=-FLT_MAX;
 for(int i=0;i<stage_model.count;i++)for(int v=0;v<3;v++){
  Vec3 p=stage_model.triangles[i].v[v];
  min_x=minimum(min_x,p.x);min_z=minimum(min_z,p.z);
  max_x=maximum(max_x,p.x);max_z=maximum(max_z,p.z);
 }
 float scale_x=(SIDE-1)/maximum(.001f,max_x-min_x);
 float scale_z=(SIDE-1)/maximum(.001f,max_z-min_z);
 MapBatch *batches=calloc(CELLS+(size_t)stage_model.count/BATCH_FACES,sizeof *batches);
 int *face_batch=malloc((size_t)stage_model.count*sizeof *face_batch);
 if(!batches||!face_batch){free(batches);free(face_batch);return;}
 int latest[CELLS];
 for(int i=0;i<CELLS;i++)latest[i]=-1;
 int count=0;
 for(int i=0;i<stage_model.count;i++){
  const Vec3 *p=stage_model.triangles[i].v;
  float x=(p[0].x+p[1].x+p[2].x)/3,z=(p[0].z+p[1].z+p[2].z)/3;
  int col=(int)minimum(SIDE-1,maximum(0,(x-min_x)*scale_x));
  int row=(int)minimum(SIDE-1,maximum(0,(z-min_z)*scale_z));
  int cell=row*SIDE+col,slot=latest[cell];
  if(slot<0 || batches[slot].count==BATCH_FACES){
   slot=latest[cell]=count++;
   batches[slot].low=(Vec3){FLT_MAX,FLT_MAX,FLT_MAX};
   batches[slot].high=(Vec3){-FLT_MAX,-FLT_MAX,-FLT_MAX};
  }
  MapBatch *batch=&batches[slot];
  face_batch[i]=slot;
  batch->count++;
  for(int v=0;v<3;v++){
   Vec3 q=p[v];
   batch->low.x=minimum(batch->low.x,q.x);batch->low.y=minimum(batch->low.y,q.y);batch->low.z=minimum(batch->low.z,q.z);
   batch->high.x=maximum(batch->high.x,q.x);batch->high.y=maximum(batch->high.y,q.y);batch->high.z=maximum(batch->high.z,q.z);
  }
 }
 map_batches=batches;map_face_batch=face_batch;map_batch_count=count;
}
static BoardMotion motion;
static bool rear_camera;
static Vec3 camera_forward={0,0,1};
static int dice_choices[MAX_PLAYERS]={-1,-1,-1,-1};
void render_set_dice_choices(const int choices[MAX_PLAYERS]){
    for(int i=0;i<MAX_PLAYERS;i++)dice_choices[i]=choices[i];
}
void render_toggle_camera(void) {rear_camera=!rear_camera;}
bool render_rear_camera(void) {return rear_camera;}
static Vec3 board_forward(void){
    return camera_forward;
}
static void board_camera_follow(int count){
    BoardPathPose lead=motion_party_pose(&motion,0,count);
    BoardPathPose tail=motion_party_pose(&motion,count-1,count);
    float follow=.12f+.53f*motion.rear_mix;
    camera_x=motion.camera_x+(lead.x-motion.x)+(tail.x-lead.x)*follow;
    camera_z=motion.camera_z+(lead.z-motion.z)+(tail.z-lead.z)*follow;
    camera_y=motion.camera_y+(lead.y-motion.ground_y)+(tail.y-lead.y)*follow;
    float heading=motion_view_heading(&motion);
    camera_forward=(Vec3){sinf(heading),0,cosf(heading)};
}
static Uint64 board_frame_counter;
static double board_counter_frequency;
static bool load_map(MapModel *model,const char *name){
 char path[4096];char *base=SDL_GetBasePath();snprintf(path,sizeof path,"%sassets/%s",base?base:"",name);SDL_free(base);
 SDL_RWops *file=SDL_RWFromFile(path,"rb");if(!file){snprintf(path,sizeof path,"assets/%s",name);file=SDL_RWFromFile(path,"rb");}if(!file)return false;
 char magic[4];size_t got=SDL_RWread(file,magic,1,4);Uint32 count=SDL_ReadLE32(file);
 if(got!=4||memcmp(magic,"MAP2",4)||count<1||count>2000000||sizeof(MapTriangle)!=124){SDL_RWclose(file);return false;}
 MapTriangle *data=calloc(count,sizeof *data);if(!data){SDL_RWclose(file);return false;}
 bool ok=SDL_RWread(file,data,sizeof *data,count)==count;SDL_RWclose(file);
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
 for(size_t i=0;i<(size_t)count*sizeof *data;i+=4){Uint32 v;memcpy(&v,(Uint8*)data+i,4);v=SDL_Swap32(v);memcpy((Uint8*)data+i,&v,4);}
#endif
 for(Uint32 i=0;ok&&i<count;i++){
  for(int j=0;j<3;j++){Vec3 v=data[i].v[j],n=data[i].n[j];if(!isfinite(v.x)||!isfinite(v.y)||!isfinite(v.z)||!isfinite(n.x)||!isfinite(n.y)||!isfinite(n.z))ok=false;}
  for(int j=0;j<4;j++)if(!isfinite(data[i].base[j]))ok=false;
  if(!isfinite(data[i].metallic)||!isfinite(data[i].roughness))ok=false;
  if(!isfinite(data[i].specular)||!isfinite(data[i].clearcoat)||!isfinite(data[i].coat_roughness))ok=false;
  for(int j=0;j<3;j++)if(!isfinite(data[i].emission[j]))ok=false;
 }
 if(!ok){free(data);return false;}*model=(MapModel){data,(int)count};return true;
}
#include "timber_assets.inc"
static float edge(Vec3 a,Vec3 b,float x,float y);
static int sample_after(float at,int limit);
#include "render_gl.inc"

static struct {
    TimberModel pawns[4],trees[3];
    SDL_Thread *thread;
    SDL_atomic_t done;
    bool success,failed;
} timber_loading;

static int read_timber_assets(void *unused){
    (void)unused;
    const char *names[]={"timber_hero","timber_thief","timber_tank","timber_mage"};
    const char *trees[]={"timber_tree.ian","timber_tree_stump.ian","timber_tree_upper.ian"};
    bool ok=true;
    for(int i=0;ok && i<4;i++){
        char path[32];
        snprintf(path,sizeof path,"%s.iat",names[i]);
        if(!load_timber(&timber_loading.pawns[i],path)){
            snprintf(path,sizeof path,"%s.ian",names[i]);
            ok=load_timber(&timber_loading.pawns[i],path);
        }
        if(ok)ok=prepare_cloth(&timber_loading.pawns[i],(JobKind)i);
    }
    for(int i=0;ok && i<3;i++)ok=load_timber(&timber_loading.trees[i],trees[i]);
    timber_loading.success=ok;
    SDL_AtomicSet(&timber_loading.done,1);
    return 0;
}

static void clear_timber_loading(void){
    if(timber_loading.thread)SDL_WaitThread(timber_loading.thread,NULL);
    for(int i=0;i<4;i++)free_timber(&timber_loading.pawns[i]);
    for(int i=0;i<3;i++)free_timber(&timber_loading.trees[i]);
    memset(&timber_loading,0,sizeof timber_loading);
}

static bool ensure_timber_assets(void){
    if(timber_pawns[3].faces && timber_trees[2].faces)return true;
    if(timber_loading.failed)return false;
    if(!timber_loading.thread){
        timber_loading.thread=SDL_CreateThread(read_timber_assets,"Timber assets",NULL);
        if(!timber_loading.thread)timber_loading.failed=true;
        return false;
    }
    if(!SDL_AtomicGet(&timber_loading.done))return false;
    SDL_WaitThread(timber_loading.thread,NULL);
    timber_loading.thread=NULL;
    if(!timber_loading.success){
        clear_timber_loading();
        timber_loading.failed=true;
        return false;
    }
    memcpy(timber_pawns,timber_loading.pawns,sizeof timber_pawns);
    memcpy(timber_trees,timber_loading.trees,sizeof timber_trees);
    memset(&timber_loading,0,sizeof timber_loading);
    return true;
}

/* Preserve the logical aspect ratio and cap the 3D buffer at Full HD,
 * even when the display or high-DPI scale gives SDL a larger output. */
static bool resize_frame(SDL_Renderer *r) {
    int w,h; if(SDL_GetRendererOutputSize(r,&w,&h)!=0 || w<1 || h<1)return false;
    if(w>RENDER_MAX_WIDTH)w=RENDER_MAX_WIDTH;
    if(h>RENDER_MAX_HEIGHT)h=RENDER_MAX_HEIGHT;
    if(w*WINDOW_HEIGHT<=h*WINDOW_WIDTH)h=w*WINDOW_HEIGHT/WINDOW_WIDTH;
    else w=h*WINDOW_WIDTH/WINDOW_HEIGHT;
    if(w<1)w=1;
    if(h<1)h=1;
    if(preview_seat>=0){w=(w+1)/2;h=(h+1)/2;}
    if(frame && w==frame_width && h==frame_height)return true;
    Uint32 *new_pixels=malloc((size_t)w*h*sizeof *pixels);
    float *new_depths=malloc((size_t)w*h*sizeof *depths);
    SDL_Texture *new_frame=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,w,h);
    if(!new_pixels||!new_depths||!new_frame){free(new_pixels);free(new_depths);SDL_DestroyTexture(new_frame);return frame!=NULL;}
    gpu.target=NULL;
    free(frame_storage);free(depths);SDL_DestroyTexture(frame);
    pixels=frame_storage=new_pixels;depths=new_depths;frame=new_frame;frame_width=w;frame_height=h;
    timber_scene_valid=false;
    return true;
}
void render_set_preview(int seat) {preview_seat=seat;}
static int pawn_seat(int index) {return preview_seat>=0?preview_seat:index;}

static void begin_software_frame(SDL_Renderer *r){
    void *target;
    int pitch;
    pixels=frame_storage;
    timber_scene_valid=false;
    frame_locked=false;
    if(gpu_begin(r,frame,frame_width,frame_height))return;
    if(SDL_LockTexture(frame,NULL,&target,&pitch)==0){
        if(pitch==frame_width*(int)sizeof *pixels){
            pixels=target;
            frame_locked=true;
        }else SDL_UnlockTexture(frame);
    }
}
static void copy_frame_to(SDL_Renderer *r,const SDL_Rect *destination){
    if(gpu.drawing){
        gpu_flush_triangles();
        gpu_end();
    }else if(frame_locked){
        SDL_UnlockTexture(frame);
        frame_locked=false;
        pixels=frame_storage;
    }else SDL_UpdateTexture(frame,NULL,pixels,frame_width*(int)sizeof *pixels);
    SDL_RenderCopy(r,frame,NULL,destination);
}

static void copy_software_frame(SDL_Renderer *r){copy_frame_to(r,NULL);}

bool render_init(SDL_Renderer *r) {
    build_primitive_tables();
    prepare_seat_colors();
    gpu_init(r);
    const char *culling=SDL_getenv("SUGOROKU_MAP_CULLING");
    const char *cache=SDL_getenv("SUGOROKU_MAP_CACHE");
    map_culling=!culling||strcmp(culling,"0")!=0;
    map_cache=!cache||strcmp(cache,"0")!=0;
    if(!load_timber(&idle_animation,"hero_idle.ian") || !prepare_cloth(&idle_animation,JOB_HERO) ||
       !load_timber(&dice_model,"dice.ian")) {render_destroy();return false;}
    const char *names[]={"thief.ian","tank.ian","mage.ian"};
    for(int i=0;i<3;i++)if(!load_timber(&characters[i],names[i]) || !prepare_cloth(&characters[i],(JobKind)(i+1))){render_destroy();return false;}
    if(!load_timber(&rope_mesh,"rope_mesh.ian")){render_destroy();return false;}
    const char *pawn_names[]={"hero","thief","tank","mage"};
    for(int i=0;i<4;i++){
        char path[100];snprintf(path,sizeof path,"rope_%s_body.ian",pawn_names[i]);
        if(!load_timber(&rope_bodies[i],path) || !prepare_cloth(&rope_bodies[i],(JobKind)i)){render_destroy();return false;}
        snprintf(path,sizeof path,"rope_%s_arm.ian",pawn_names[i]);
        if(!load_timber(&rope_arms[i],path) || !prepare_cloth(&rope_arms[i],(JobKind)i)){render_destroy();return false;}
    }
    const char *fruits[]={"apple.ian","leaf.ian","mikan.ian","grapes.ian"};
    for(int i=0;i<ITEM_KIND_COUNT;i++)if(!load_timber(&fruit_models[i],fruits[i])){render_destroy();return false;}
    const char *enemies[]={"slime","shinigami","iron_golem","yami_no_ou","blue_ghost","last_ghost"};
    for(int i=0;i<ENEMY_COUNT;i++){
        char path[64];snprintf(path,sizeof path,"enemy_%s.ian",enemies[i]);
        TimberModel *enemy=&enemy_models[i];
        if(!load_timber(enemy,path))SDL_Log("Could not load %s",path);
        float low=0,high=0;
        for(int v=0;v<enemy->vertices;v++){
            low=minimum(low,enemy->poses[v].y);
            high=maximum(high,enemy->poses[v].y);
        }
        enemy_center_height[i]=(low+high)*.5f;
    }
    if(!load_timber(&joycon_body,"joycon_body.ian") || !load_timber(&joycon_stick,"joycon_stick.ian")){
        render_destroy();return false;
    }
    const char *icons[]={"dice_icon","Joy-Con_buttonlayout","map_icon"};
    for(int i=0;i<3;i++)for(int level=0;level<4;level++){
      char name[96];snprintf(name,sizeof name,"%s_%d.rgba",icons[i],64<<level);
      if(!(board_icons[i][level]=drawing_load_image(r,name))){render_destroy();return false;}
    }
    map_open=false;
    dice_round=-1;dice_seen=0;SDL_zero(board_dice);
    SDL_zero(board_effect);
    SDL_zero(defense_hit);
    defense_hit.last_hit=-1;
    defense_hit_view=(HitVisual){0};
    if(!resize_frame(r)) {render_destroy();return false;}
    motion=(BoardMotion){0}; rear_camera=false; return true;
}
static void map_workers_destroy(void);
static void prepare_map_lighting(const MapModel *model,Vec3 *output[2]);

typedef struct {
    SDL_Thread *thread;
    SDL_atomic_t done;
    MapModel map;
    Vec3 *colors[2];
    GpuMapVertex *mesh;
    MapBatch *gpu_ranges;
    int gpu_range_count;
    bool use_gpu;
} StageLoad;

static StageLoad loading_stage;
static bool map_software_prepared,stage_load_failed;

static int read_stage(void *data){
    StageLoad *job=data;
    const char *name="world_map_120.map";
    if(load_map(&job->map,name)){
        if(job->use_gpu)job->mesh=gpu_build_map_vertices(&job->map,&job->gpu_ranges,&job->gpu_range_count);
        else prepare_map_lighting(&job->map,job->colors);
    }else SDL_Log("Map model unavailable: %s",name);
    SDL_AtomicSet(&job->done,1);
    return 0;
}

static void clear_stage_load(void){
    if(loading_stage.thread)SDL_WaitThread(loading_stage.thread,NULL);
    free(loading_stage.map.triangles);
    free(loading_stage.mesh);
    free(loading_stage.gpu_ranges);
    for(int i=0;i<2;i++)free(loading_stage.colors[i]);
    memset(&loading_stage,0,sizeof loading_stage);
}

void render_release_stage(void) {
    motion=(BoardMotion){0};
    board_frame_counter=0;
    dice_round=-1;
    dice_seen=0;
    SDL_zero(board_dice);
    SDL_zero(board_effect);
    gpu_release_stage();
    free(gpu_map_data);
    gpu_map_data=NULL;
    free_map_colors();
    free(stage_model.triangles);
    stage_model = (MapModel){0};
    map_software_prepared=false;
    stage_load_failed=false;
}

static void prepare_software_stage(void){
    if(!stage_model.triangles || map_software_prepared)return;
    build_map_batches();
    build_map_vertices();
    if(!map_colors[0] && !map_colors[1])prepare_map_lighting(&stage_model,map_colors);
    map_software_prepared=true;
}

static void render_load_world(void){
    if(loading_stage.thread){
        if(!SDL_AtomicGet(&loading_stage.done))return;
        SDL_WaitThread(loading_stage.thread,NULL);
        loading_stage.thread=NULL;
        stage_model=loading_stage.map;
        gpu_map_data=loading_stage.mesh;
        gpu_batches=loading_stage.gpu_ranges;
        gpu_batch_count=loading_stage.gpu_range_count;
        memcpy(map_colors,loading_stage.colors,sizeof map_colors);
        memset(&loading_stage,0,sizeof loading_stage);
        stage_load_failed=!stage_model.triangles;
        if(!gpu.available)prepare_software_stage();
        return;
    }
    if(stage_model.triangles || stage_load_failed)return;
    loading_stage.use_gpu=gpu.available;
    loading_stage.thread=SDL_CreateThread(read_stage,"World map", &loading_stage);
    if(!loading_stage.thread){
        SDL_Log("Cannot start map loader: %s",SDL_GetError());
        stage_load_failed=true;
    }
}

void render_destroy(void) {
    map_workers_destroy();
    clear_timber_loading();
    clear_stage_load();
    for(int i=0;i<4;i++)free_timber(&timber_pawns[i]);
    for(int i=0;i<3;i++)free_timber(&timber_trees[i]);

    render_release_stage();
    gpu_destroy();
    board_frame_counter = 0;
    free_timber(&rope_mesh);
    for(int i=0;i<4;i++){free_timber(&rope_bodies[i]);free_timber(&rope_arms[i]);}
    for(int i=0;i<3;i++)for(int level=0;level<4;level++){SDL_DestroyTexture(board_icons[i][level]);board_icons[i][level]=NULL;}
    for(int i=0;i<ITEM_KIND_COUNT;i++)free_timber(&fruit_models[i]);
    for(int i=0;i<ENEMY_COUNT;i++)free_timber(&enemy_models[i]);
    free_timber(&joycon_body);
    free_timber(&joycon_stick);
    for(int i=0;i<3;i++)free_timber(&characters[i]);
    free_timber(&idle_animation);
    free_timber(&dice_model);
    SDL_DestroyTexture(frame);frame=NULL;free(frame_storage);frame_storage=pixels=NULL;free(depths);depths=NULL;motion=(BoardMotion){0};
}
static Vec3 project(Vec3 v) {
    if(defense_first_person){
        float x=v.x-defense_eye.x,y=v.y-defense_eye.y,z=v.z-defense_eye.z;
        float depth=z*defense_cos+x*defense_sin;
        if(depth<.20f)return (Vec3){0,0,depth};
        float right=x*defense_cos-z*defense_sin;
        return (Vec3){(.5f+(defense_hit_view.x+1.04f*right*DEFENSE_FIELD_HEIGHT/depth)/WINDOW_WIDTH)*frame_width,
                      (.52f-1.04f*y/depth+defense_hit_view.y/arena_height)*frame_height,depth};
    }
    if(defense_zoom){
        float depth=20+.76f*v.z-.65f*v.y;
        float scale=defense_zoom/depth;
        return (Vec3){(440+defense_hit_view.x+v.x*scale)*frame_width/WINDOW_WIDTH,
            (defense_center_y+defense_hit_view.y-(.65f*v.z+.76f*v.y)*scale)*frame_height/arena_height,depth};
    }
    if(timber_view)return (Vec3){(440+timber_zoom*v.x)*frame_width/WINDOW_WIDTH,(320-timber_zoom*(.90f*v.y+.32f*v.z))*frame_height/WINDOW_HEIGHT,30+.90f*v.z-.32f*v.y};

    if(herb_view){float depth=18+.76f*v.z-.65f*v.y;
        return (Vec3){(440+900*v.x/depth)*frame_width/WINDOW_WIDTH,(270-900*(.65f*v.z+.76f*v.y)/depth)*frame_height/WINDOW_HEIGHT,depth};}

    float x=v.x-camera_x,z=v.z-camera_z,y=v.y-camera_y-1.3f;
    Vec3 forward=board_forward();
    float across=x*forward.z-z*forward.x;
    z=x*forward.x+z*forward.z;x=across;
    float depth=6.4f+0.8660254f*z-0.5f*y;
    return (Vec3){(440+680*x/depth)*frame_width/WINDOW_WIDTH,(240-680*(0.5f*z+0.8660254f*y)/depth)*frame_height/WINDOW_HEIGHT,depth};
}
static float edge(Vec3 a,Vec3 b,float x,float y) {return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);}
/* First pixel centre on or after a geometric edge, clamped to the target. */
static int sample_after(float at,int limit){
    float sample=at-.5f;
    if(sample<=0)return 0;
    if(sample>=limit)return limit;
    int row=(int)sample;
    return row+(sample>row);
}
static void triangle_rows(Vec3 a,Vec3 b,Vec3 c,unsigned color,int first_row,int end_row) {
    if(a.z<0.2f||b.z<0.2f||c.z<0.2f) return;
    float area=edge(a,b,c.x,c.y);if(area<0.001f)return; /* Closed meshes: reject faces pointing away. */
    int x0=(int)maximum(0,floorf(minimum(a.x,minimum(b.x,c.x))));
    int x1=(int)minimum(frame_width-1,ceilf(maximum(a.x,maximum(b.x,c.x))));
    int y0=sample_after(minimum(a.y,minimum(b.y,c.y)),end_row);
    int y1=sample_after(maximum(a.y,maximum(b.y,c.y)),end_row);
    if(y0<first_row)y0=first_row;
    if(y0>=y1||x0>x1)return;
    /* Scanline span + incremental inverse depth: no per-pixel divisions or
       barycentric inside tests. Pixel centres use the same depth plane. */
    float inva=1/a.z,invb=1/b.z,invc=1/c.z;
    float dx=((c.y-b.y)*(inva-invc)+(a.y-c.y)*(invb-invc))/area;
    float dy=((b.x-c.x)*(inva-invc)+(c.x-a.x)*(invb-invc))/area;
    Vec3 vertices[3]={a,b,c};
    for(int y=y0;y<y1;y++) {
        float yy=y+0.5f,lo=FLT_MAX,hi=-FLT_MAX;
        for(int j=0;j<3;j++) {
            Vec3 v=vertices[j],q=vertices[(j+1)%3];
            if(yy<minimum(v.y,q.y)||yy>=maximum(v.y,q.y))continue;
            float xx=v.x+(yy-v.y)*(q.x-v.x)/(q.y-v.y);
            lo=minimum(lo,xx);hi=maximum(hi,xx);
        }
        if(lo>hi)continue;
        int first=(int)maximum(x0,ceilf(lo-0.5f)),last=(int)minimum(x1,floorf(hi-0.5f));
        float inverse=inva+dx*(first+0.5f-a.x)+dy*(yy-a.y);
        int index=y*frame_width+first;
        for(int x=first;x<=last;x++,index++,inverse+=dx) {
            if(inverse>depths[index]) {depths[index]=inverse;pixels[index]=0xff000000|color;}
        }
    }
}
#include "map_raster.inc"
#include "map_cull.inc"
#include "map_cache.inc"

static void triangle_screen(Vec3 a,Vec3 b,Vec3 c,unsigned color) {
    if(gpu.drawing){gpu_triangle(a,b,c,color);return;}
    if(!map_collect){triangle_rows(a,b,c,color,0,frame_height);return;}
    if(a.z<.2f || b.z<.2f || c.z<.2f)return;
    submit_raster_job((MapRasterJob){.a=a,.b=b,.c=c,.fill.solid=color,.solid=true});
}
static void triangle(Vec3 a,Vec3 b,Vec3 c,unsigned color) {
    triangle_screen(project(a),project(b),project(c),color);
}
static void quad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,unsigned color) {
    triangle(a,b,c,color);triangle(a,c,d,color);
}
static Vec3 tile_position(int index) {
    /* Always advance right; only depth meanders. No row turns or overlaps. */
    return (Vec3){motion_tile_x(index),motion_tile_y(index),motion_tile_z(index)};
}
static unsigned tile_marker_color(TileType type,unsigned plain) {
    if(type==TILE_BLUE)return 0x2b88f5;
    if(type==TILE_RED)return 0xeb3b3b;
    if(type==TILE_GREEN)return 0x91d2a3;
    if(type==TILE_SHOP)return 0xffda65;
    if(type==TILE_MINIGAME)return 0xffa41b;
    if(type==TILE_HAPPENING)return 0x3cc965;
    if(type==TILE_BATTLE)return 0x7b3fe4;
    if(type==TILE_GATEKEEPER)return 0xa6192e;
    if(type==TILE_START)return 0x3ee0ac;
    if(type==TILE_GOAL)return 0xffe047;
    return plain;
}

static void tile(Vec3 p,TileType type) {
    float h=1.10f,y=p.y;
    Vec3 a={p.x-h,y,p.z-h},b={p.x+h,y,p.z-h},c={p.x+h,y,p.z+h},d={p.x-h,y,p.z+h};
    float bottom=y-.12f;
    Vec3 aa={a.x,bottom,a.z},bb={b.x,bottom,b.z},cc={c.x,bottom,c.z},dd={d.x,bottom,d.z};
    quad(a,b,bb,aa,0xcacaca);quad(b,c,cc,bb,0xd5d5d5);
    quad(c,d,dd,cc,0xd5d5d5);quad(d,a,aa,dd,0xcacaca);
    quad(a,b,c,d,0xe2e2e2);
    /* Thin border belongs to the tile itself; no HUD or labels. */
    float inset=0.025f;
    a.x+=inset;a.z+=inset;b.x-=inset;b.z+=inset;c.x-=inset;c.z-=inset;d.x+=inset;d.z-=inset;
    a.y=b.y=c.y=d.y=y+0.001f;
    quad(a,b,c,d,tile_marker_color(type,0xfafafa));
}
static BoardPathPose board_pawn_pose(const GameState *game,int seat){
    int count=game->scene.selected_player_count;
    int slot=0;
    while(slot+1<count && game->turn.order[slot]!=seat)slot++;
    return motion_party_pose(&motion,slot,count);
}

bool render_update_board(const GameState *game, Uint64 now) {
    if (board_frame_counter && now == board_frame_counter) return false;
    if (!board_counter_frequency) board_counter_frequency = (double)SDL_GetPerformanceFrequency();
    float dt = board_frame_counter && now>board_frame_counter ?
               (float)((now-board_frame_counter)/board_counter_frequency) : 0;
    board_frame_counter = now;
    if(!motion.initialized){
      motion_use_world(true);
      motion_reset(&motion,game->map.vehicle_position);
      dice_round=-1;
      dt=0;
    }
    int tile=game->map.vehicle_position;
    bool moving=motion_busy(&motion);
    int landed=motion.landed;
    motion_set_rear_view(&motion,rear_camera);
    motion_update(&motion,tile,dt);
    board_camera_follow(game->scene.selected_player_count);
    if(game->turn.roll_round!=dice_round){
        dice_round=game->turn.roll_round;
        dice_seen=0;SDL_zero(board_dice);
    }
    bool rolling=game->turn.phase==PHASE_ROLL || game->turn.phase==PHASE_MOVE;
    for(int seat=0;seat<game->scene.selected_player_count;seat++){
        unsigned bit=1u<<seat;
        BoardDice *dice=&board_dice[seat];
        if(rolling && game->turn.has_rolled[seat] && !(dice_seen&bit)){
            dice_seen|=bit;
            dice->started=now;
            BoardPathPose pose=board_pawn_pose(game,seat);
            dice->origin=(Vec3){pose.x,pose.y,pose.z};
            const int *faces=game->turn.roll_faces[seat];
            for(int i=0;i<BOARD_MAX_DICE && faces[i]>0;i++)dice->faces[dice->count++]=faces[i];
        }
        if(dice->started && (now-dice->started)/board_counter_frequency>=DICE_ANIMATION_MS/1000.0)
            dice->started=0;
    }
    const TurnState *turn=&game->turn;
    if(turn->effect_serial<board_effect.serial)SDL_zero(board_effect);
    if(turn->effect_serial!=board_effect.serial && !motion_busy(&motion) &&
       (turn->coin_delta || turn->hp_delta)){
        board_effect.serial=turn->effect_serial;
        board_effect.coins=turn->coin_delta;
        board_effect.hp=turn->hp_delta;
        board_effect.seat=turn->effect_seat;
        board_effect.feet=(Vec3){motion.x,motion.ground_y,motion.z};
        board_effect.started=now;
    }
    return motion_busy(&motion) && (!moving || landed!=motion.landed);
}

bool render_busy(const GameState *game) {
    if(!motion.initialized)return false;
    if(motion_busy(&motion) || motion.landed<game->map.vehicle_position)return true;
    if(game->turn.phase==PHASE_ROLL)return false;
    for(int i=0;i<MAX_PLAYERS;i++)if(board_dice[i].started)return true;
    return false;
}
static int player_exp_percent(const Player *p) {
    long long needed = player_exp_to_next_level(p);
    long long percent = 100LL * p->exp / needed;
    return percent > 100 ? 100 : (int)percent;
}

static void draw_player_status(SDL_Renderer *r,const GameState *game) {
    enum { PANEL_X=508, PANEL_Y=12, PANEL_W=360, HEADER_H=25, ROW_H=26 };
    static const int center[]={530,579,644,708,771,830};
    static const char *const headings[]={"P","コイン","HP","レベル","ATK","EXP"};
    const int count=game->scene.selected_player_count;
    box(r,PANEL_X,PANEL_Y,PANEL_W,HEADER_H,0x173e38);
    for(int col=0;col<6;col++)
        label_centered(r,center[col],PANEL_Y+5,headings[col],2,0xffffff);

    for(int seat=0;seat<count && seat<MAX_PLAYERS;seat++){
        const Player *p=&game->players[seat];
        int y=PANEL_Y+HEADER_H+seat*ROW_H;
        bool active=game_can_roll(game,seat);
        box(r,PANEL_X,y,PANEL_W,ROW_H-1,active?0xe1f2da:0xf7f9f7);
        box(r,PANEL_X,y,active?5:3,ROW_H-1,seat_color(seat));
        char text[48];
        snprintf(text,sizeof text,seat<game_human_count(game)?"P%d":"CPU%d",seat+1);
        label_centered(r,center[0],y+6,text,2,0x173e38);
        snprintf(text,sizeof text,"%d",p->coins);
        label_centered(r,center[1],y+6,text,2,0x715009);
        snprintf(text,sizeof text,"%d/%d",p->hp,p->max_hp);
        label_centered(r,center[2],y+3,text,2,0x173e38);
        int hp_width=p->max_hp>0 && p->hp>0 ? (int)(60LL*p->hp/p->max_hp):0;
        if(hp_width>60)hp_width=60;
        box(r,center[2]-30,y+20,60,3,0xd9e4dd);
        if(hp_width>0)box(r,center[2]-30,y+20,hp_width,3,
                          hp_width<=20?0xc84b49:0x3f9164);
        snprintf(text,sizeof text,"%d",p->level);
        label_centered(r,center[3],y+6,text,2,0x173e38);
        snprintf(text,sizeof text,"%d",p->attack);
        label_centered(r,center[4],y+6,text,2,ink);
        snprintf(text,sizeof text,"%d%%",player_exp_percent(p));
        label_centered(r,center[5],y+6,text,2,0x173e38);
    }
}

enum { STORE_X=174, STORE_Y=102, STORE_W=532, STORE_ROW_Y=168, STORE_ROW_H=43 };
static int inventory_viewer=-1,inventory_selection;

static bool board_back_open,board_back_yes;
static const SDL_Rect back_choices[]={{462,247,138,44},{280,247,138,44}};

void render_set_board_back(bool open,bool yes){board_back_open=open;board_back_yes=yes;}

int render_board_back_choice(int x,int y){
    SDL_Point point={x,y};
    for(int i=0;i<2;i++)if(SDL_PointInRect(&point,&back_choices[i]))return i;
    return -1;
}

static void dim_board(SDL_Renderer *r){
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r,14,29,27,140);
    SDL_RenderFillRect(r,NULL);
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_NONE);
}

static void draw_board_back_dialog(SDL_Renderer *r){
    if(!board_back_open)return;
    dim_board(r);
    box(r,215,162,450,160,0xf7faf1);
    box(r,215,162,450,6,0x173e38);
    label_centered(r,440,197,"前の画面に戻りますか？",4,ink);
    for(int i=0;i<2;i++){
        const SDL_Rect *rect=&back_choices[i];
        bool selected=i==board_back_yes;
        box(r,rect->x,rect->y,rect->w,rect->h,selected?0xffdf86:0xdceadf);
        label_centered(r,rect->x+rect->w/2,rect->y+11,i?"はい":"いいえ",3,ink);
    }
}

void render_set_shop_menu(int viewer,int selection){
    inventory_viewer=viewer;
    inventory_selection=selection;
}

int render_inventory_choice(int x,int y){
    if(x<STORE_X+14 || x>=STORE_X+STORE_W-14 || y<STORE_ROW_Y ||
       y>=STORE_ROW_Y+(SHOP_ITEM_COUNT+1)*STORE_ROW_H)return -1;
    return (y-STORE_ROW_Y)/STORE_ROW_H;
}

static void draw_shop_menu(SDL_Renderer *r,const GameState *game){
    if(game->turn.phase!=PHASE_SHOP || render_busy(game))return;
    int shopper=inventory_shopper(game,inventory_viewer);
    dim_board(r);
    panel(r,STORE_X,STORE_Y-44,STORE_W,395,14,white);
    panel(r,STORE_X,STORE_Y-44,STORE_W,60,14,ink);
    box(r,STORE_X,STORE_Y,STORE_W,12,ink);
    box(r,STORE_X,STORE_Y+12,STORE_W,3,gold);
    label(r,STORE_X+22,STORE_Y-30,"ショップ",4,white);
    for(int i=0;i<game->scene.selected_player_count;i++){
        int x=STORE_X+14+i*127;
        bool pending=(game->turn.shop_pending&(1u<<i))!=0;
        panel(r,x,125,122,32,7,pending?0xfcebc6:0xdceee1);
        panel(r,x+4,131,5,20,2,seat_color(i));
        char line[40];
        snprintf(line,sizeof line,i<game_human_count(game)?"P%d %s":"CPU%d %s",
                 i+1,pending?"買い物中":"退出済み");
        label_centered(r,x+64,134,line,2,pending?0x73511e:green);
    }
    if(shopper<0){
        label_centered(r,WINDOW_WIDTH/2,259,"全員が店を出るまで待っています",3,ink);
        return;
    }
    const Player *p=&game->players[shopper];
    char text[80];
    player_badge(r,STORE_X+246,STORE_Y-31,shopper,false);
    snprintf(text,sizeof text,"%d コイン",p->coins);
    label_centered(r,STORE_X+414,STORE_Y-27,text,3,0xffe7a4);
    for(int i=0;i<=SHOP_ITEM_COUNT;i++){
        bool selected=i==inventory_selection;
        int x=STORE_X+14,y=STORE_ROW_Y+i*STORE_ROW_H,w=STORE_W-28;
        panel(r,x,y,w,STORE_ROW_H-3,7,selected?0xffe4a0:0xeef3ea);
        if(selected)panel(r,x+4,y+4,5,STORE_ROW_H-11,2,0xc68e24);
        if(i==SHOP_ITEM_COUNT){label(r,x+16,y+11,"店を出る",3,ink);continue;}
        const ShopProduct *product=&shop_products[i];
        bool available=inventory_can_buy(p,(ShopItem)i);
        unsigned fg=available?ink:0x475950;
        label(r,x+16,y+4,product->name,3,fg);
        label(r,x+16,y+24,product->effect,2,fg);
        snprintf(text,sizeof text,"%d コイン",product->price);
        label(r,x+292,y+6,text,2,fg);
        if(i==SHOP_WEAPON && p->weapon_id)label(r,x+292,y+23,"装備中",2,fg);
        else if(!available)label(r,x+292,y+23,p->coins<product->price?"コイン不足":
              i==SHOP_POTION?"HP全回復済み":i==SHOP_WEAPON?"購入済み":"持ち物がいっぱい",2,fg);
        else if(i>=SHOP_DOUBLE_DICE){
            snprintf(text,sizeof text,"所持 %d",p->items[i]);
            label(r,x+292,y+23,text,2,fg);
        }
    }
    label(r,STORE_X+20,395,"持ち物",2,ink);
    for(int i=0;i<INVENTORY_SLOTS;i++){
        int x=STORE_X+90+i*144;
        ShopItem slot=inventory_slot(p,i);
        panel(r,x,387,138,29,7,slot==SHOP_ITEM_COUNT?0xe9eee7:ink);
        label_centered(r,x+69,395,slot==SHOP_ITEM_COUNT?"空き":shop_products[slot].name,
                       2,slot==SHOP_ITEM_COUNT?0x536a62:white);
    }
    label(r,STORE_X+20,428,"決定  A / D / ENTER",2,ink);
    snprintf(text,sizeof text,"買い物のあと %d マス進む",game->turn.steps_left);
    label(r,STORE_X+302,428,game->turn.steps_left?text:"全員が店を出ると再開",2,ink);
}

static void draw_dice_choice(SDL_Renderer *r,const GameState *game){
    if(game->turn.phase!=PHASE_ROLL)return;
    int count=0;
    for(int i=0;i<MAX_PLAYERS;i++)count+=dice_choices[i]>=0;
    if(!count)return;
    dim_board(r);
    int y=240-(44+count*76)/2;
    box(r,227,y,426,44+count*76,0xf6f8ed);
    box(r,227,y,426,40,0x173e38);
    label_centered(r,440,y+8,"サイコロをえらぶ",3,0xffffff);
    y+=43;
    for(int seat=0;seat<MAX_PLAYERS;seat++){
        if(dice_choices[seat]<0)continue;
        const Player *p=&game->players[seat];
        bool used=(game->turn.item_used_mask&(1u<<seat))!=0;
        box(r,233,y,5,65,seat_color(seat));
        char text[24];snprintf(text,sizeof text,"P%d",seat+1);
        label(r,245,y+7,text,3,ink);
        const char *keys[]={"Y / A","F","O","NUM ENTER"};
        label(r,245,y+42,inventory_viewer>=0?"Y / A":keys[seat],2,ink);
        int x=332;
        for(int n=0;n<BOARD_MAX_DICE;n++){
            ShopItem item=n==1?SHOP_DOUBLE_DICE:SHOP_TRIPLE_DICE;
            if(n && !inventory_can_use(p,item,used))continue;
            box(r,x,y+1,97,64,n==dice_choices[seat]?0xffdea2:0xe1eee1);
            for(int i=0;i<=n;i++){
                int die_x=x+48-11*n+i*22;
                box(r,die_x-8,y+13,16,16,0xffffff);
                circle(r,die_x,y+21,2,0x173e38);
            }
            if(n){
                snprintf(text,sizeof text,"×%d",p->items[item]);
                label_centered(r,x+48,y+42,text,2,ink);
            }
            x+=104;
        }
        y+=76;
    }
}

static void next_stop(char *text,size_t size,int current){
    for(int i=current+1;i<BOARD_TILE_COUNT;i++){
        TileType type=map_landing_type(i);
        const char *name=i==map_shop_position()?"ショップ":
                         type==TILE_GATEKEEPER?"門番":type==TILE_GOAL?"魔王":NULL;
        if(name){
            snprintf(text,size,"%sまで あと %d マス",name,i-current);
            return;
        }
    }
    snprintf(text,size,"魔王の城");
}

static void draw_world_overview(SDL_Renderer *r,int current){
    dim_board(r);
    panel(r,35,27,810,425,14,white);
    panel(r,35,27,810,53,14,ink);
    box(r,35,64,810,16,ink);
    box(r,35,80,810,3,gold);
    label(r,55,39,"ワールドマップ",4,white);
    label(r,651,47,"閉じる  + / M / B",2,white);
    panel(r,52,98,446,336,10,0xe6efe7);
    float min_x=motion_tile_x(0),max_x=min_x,min_z=motion_tile_z(0),max_z=min_z;
    for(int i=1;i<BOARD_TILE_COUNT;i++){
        min_x=fminf(min_x,motion_tile_x(i));max_x=fmaxf(max_x,motion_tile_x(i));
        min_z=fminf(min_z,motion_tile_z(i));max_z=fmaxf(max_z,motion_tile_z(i));
    }
    float scale=302/fmaxf(max_x-min_x,max_z-min_z);
    float center_x=(min_x+max_x)*.5f,center_z=(min_z+max_z)*.5f;
    SDL_Point points[BOARD_TILE_COUNT];
    for(int i=0;i<BOARD_TILE_COUNT;i++)
        points[i]=(SDL_Point){275+(int)((motion_tile_x(i)-center_x)*scale),
                             266+(int)((motion_tile_z(i)-center_z)*scale)};
    color(r,0xa0aaa0);
    SDL_RenderDrawLines(r,points,BOARD_TILE_COUNT);
    color(r,green);
    if(current>0)SDL_RenderDrawLines(r,points,current+1);
    for(int i=0;i<BOARD_TILE_COUNT;i++){
        TileType type=map_landing_type(i);
        int radius=(type==TILE_START || type==TILE_GOAL || type==TILE_GATEKEEPER)?5:3;
        if(type==TILE_GOAL)circle(r,points[i].x,points[i].y,7,ink);
        circle(r,points[i].x,points[i].y,radius,tile_marker_color(type,0xfafafa));
    }
    SDL_Point shop=points[map_shop_position()];
    box(r,shop.x+3,shop.y-8,9,9,ink);
    box(r,shop.x+4,shop.y-7,7,7,tile_marker_color(TILE_SHOP,0xffffff));
    SDL_Point active=points[current];
    circle(r,active.x,active.y,10,ink);
    circle(r,active.x,active.y,7,gold);
    circle(r,active.x,active.y,3,ink);
    char text[80];
    circle(r,533,119,9,ink);
    circle(r,533,119,6,gold);
    circle(r,533,119,3,ink);
    snprintf(text,sizeof text,"現在地  %d / %d",current+1,BOARD_TILE_COUNT);
    label(r,556,107,text,3,ink);
    panel(r,519,142,300,33,7,ink);
    next_stop(text,sizeof text,current);
    label_centered(r,669,151,text,2,0xffe292);
    static const TileType types[]={TILE_BLUE,TILE_RED,TILE_HAPPENING,TILE_BATTLE,
        TILE_MINIGAME,TILE_GATEKEEPER,TILE_SHOP};
    static const char *const names[]={"コイン +","HP / コイン -","ハプニング","戦闘",
        "ミニゲーム","門番","ショップ"};
    for(int i=0;i<(int)SDL_arraysize(types);i++){
        int y=190+i*30;
        if(types[i]==TILE_SHOP){
            box(r,533,y-1,14,14,ink);
            box(r,535,y+1,10,10,tile_marker_color(TILE_SHOP,0xffffff));
        }else circle(r,540,y+6,7,tile_marker_color(types[i],0xffffff));
        label(r,562,y-1,names[i],2,ink);
    }
    snprintf(text,sizeof text,"ゴールまで %d マス",BOARD_TILE_COUNT-1-current);
    label(r,534,408,text,3,ink);
}

static void board_hud(SDL_Renderer *r,const GameState *game) {
    const GameMap *map=&game->map;
    int current=SDL_max(0,SDL_min(motion.landed,BOARD_TILE_COUNT-1));
    char text[96];
    panel(r,12,12,246,93,10,ink);
    panel(r,15,15,240,50,8,white);
    snprintf(text,sizeof text,"ゴールまで %d マス",BOARD_TILE_COUNT-1-current);
    label_centered(r,135,24,text,3,ink);
    panel(r,25,52,220,6,3,0xcdded6);
    panel(r,25,52,220*(current+1)/BOARD_TILE_COUNT,6,3,green);
    next_stop(text,sizeof text,current);
    label_centered(r,135,77,text,2,0xffdf8f);
    draw_player_status(r,game);
    SDL_Rect icons[]={{18,376,52,52},{78,340,110,107},{196,376,52,52}};
    int output_w,output_h;SDL_GetRendererOutputSize(r,&output_w,&output_h);
    float ui_scale=minimum(output_w/(float)WINDOW_WIDTH,output_h/(float)WINDOW_HEIGHT);
    for(int i=0;i<3;i++){int level=0;while(level<3 && (64<<level)<icons[i].w*ui_scale)level++;SDL_RenderCopy(r,board_icons[i][level],NULL,&icons[i]);}
    panel(r,10,432,80,27,6,ink);
    label_centered(r,50,439,"Y / A",2,white);
    panel(r,187,432,70,27,6,ink);
    label_centered(r,222,439,"+ / M",2,white);
    panel(r,762,432,106,27,6,ink);
    label_centered(r,815,439,"視点  X",2,white);
    if((game->turn.phase==PHASE_ROLL || game->turn.phase==PHASE_MOVE ||
        game->turn.phase==PHASE_SHOP) && !game->game_over){
        int count=game->scene.selected_player_count,finished=0,total=0;
        int start=440-count*42;
        panel(r,start-4,420,count*84+8,43,9,ink);
        for(int i=0;i<count;i++){
            int x=start+2+i*84;
            bool spinning=board_dice[i].started &&
                (board_frame_counter-board_dice[i].started)/board_counter_frequency<1.20;
            bool settled=game->turn.has_rolled[i] && !spinning;
            panel(r,x,426,80,31,5,settled?0xffe1a0:white);
            panel(r,x+4,431,5,21,2,seat_color(i));
            const char *prefix=i<game_human_count(game)?"P":"CPU";
            if(settled){
                finished++;
                total+=game->turn.roll_values[i];
                snprintf(text,sizeof text,"%s%d  %d",prefix,i+1,game->turn.roll_values[i]);
            }else snprintf(text,sizeof text,"%s%d  %s",prefix,i+1,spinning?"...":"-");
            label_centered(r,x+45,434,text,2,ink);
        }
        if(finished<count)snprintf(text,sizeof text,"サイコロ  %d / %d",finished,count);
        else snprintf(text,sizeof text,"合計  %d マス",total);
        panel(r,353,390,174,34,8,ink);
        label_centered(r,440,399,text,2,finished==count?gold:white);
    }
    if(game->game_over){
        panel(r,211,342,458,104,14,ink);
        label_centered(r,440,360,game->victory?"魔王をたおした！":"全員がたおれた…",4,gold);
        label_centered(r,440,408,game->victory?"エンターでもういちど":"エンターで魔王に再挑戦",3,white);
    }
    if(map_open)draw_world_overview(r,map->vehicle_position);
    draw_shop_menu(r,game);
    draw_dice_choice(r,game);
}
typedef struct {float pitch_c,pitch_s,yaw_c,yaw_s;} ModelRotation;
static ModelRotation rotation(float pitch,float yaw) {
    return (ModelRotation){cosf(pitch),sinf(pitch),cosf(yaw),sinf(yaw)};
}
static Vec3 rotate_model(Vec3 v,ModelRotation m) {
    float y=m.pitch_c*v.y-m.pitch_s*v.z,z=m.pitch_s*v.y+m.pitch_c*v.z;
    return (Vec3){m.yaw_c*v.x+m.yaw_s*z,y,-m.yaw_s*v.x+m.yaw_c*z};
}
static Vec3 interpolate_pose(const TimberModel *mesh,int first,int next,float blend,int index) {
    Vec3 a=mesh->poses[(size_t)first*mesh->vertices+index];
    Vec3 b=mesh->poses[(size_t)next*mesh->vertices+index];
    return (Vec3){a.x+(b.x-a.x)*blend,a.y+(b.y-a.y)*blend,a.z+(b.z-a.z)*blend};
}
static void sample_pose(const TimberModel *mesh,double clock,int *first,int *next,float *blend) {
    double sample=fmod(clock,mesh->duration)/mesh->duration*mesh->frames;
    *first=(int)sample;
    *next=(*first+1)%mesh->frames;
    *blend=(float)(sample-*first);
}
static TimberModel *job_model(JobKind job) {
    return job==JOB_HERO?&idle_animation:&characters[job-1];
}

static Vec3 color_channels(unsigned rgb){
    return (Vec3){(rgb>>16)&255,(rgb>>8)&255,rgb&255};
}
static void draw_shaded_mesh(const TimberModel *mesh,int pose){
    const Uint32 *colors=mesh->corner_colors+(size_t)pose*mesh->count*3;
    for(int i=0;i<mesh->count;i++,colors+=3){
        const TimberFace *face=&mesh->faces[i];
        Vec3 a=mesh->scratch[face->index[0]],b=mesh->scratch[face->index[1]],c=mesh->scratch[face->index[2]];
        if(a.z<.2f || b.z<.2f || c.z<.2f)continue;
        if(gpu.drawing){
            if(face->color && edge(a,b,c.x,c.y)<0)gpu_shaded_triangle(a,c,b,colors[0],colors[2],colors[1]);
            else gpu_shaded_triangle(a,b,c,colors[0],colors[1],colors[2]);
        }else{
            map_raster_projected(a,b,c,color_channels(colors[0]),color_channels(colors[1]),
                                 color_channels(colors[2]),face->color!=0);
        }
    }
}
static void draw_mesh(const TimberModel *mesh,int pose,unsigned override_color,int seat) {
    if(mesh->corner_colors){draw_shaded_mesh(mesh,pose);return;}
    size_t offset=(size_t)pose*mesh->count;
    const Uint8 *cloth=seat>=0 && mesh->cloth?mesh->cloth+(mesh->pose_colors?offset:0):NULL;
    const unsigned *palette=cloth?cloth_colors[seat]:NULL;
    for(int i=0;i<mesh->count;i++) {
        const TimberFace *face=&mesh->faces[i];
        unsigned rgb=mesh->pose_colors?mesh->pose_colors[offset+i]:face->color;
        if(cloth && cloth[i])rgb=palette[cloth[i]];
        if(override_color)rgb=override_color;
        triangle_screen(mesh->scratch[face->index[0]],mesh->scratch[face->index[1]],
                        mesh->scratch[face->index[2]],rgb);
    }
}
static void disc(Vec3 center,float radius,unsigned color);
static void sphere(Vec3 center,float radius,unsigned color);
static void draw_board_coin(Vec3 center,float spin){
    float c=cosf(spin),s=sinf(spin);
    /* Octagonal front and back faces, with a shaded rim for the spin. */
    Vec3 front[8],back[8];
    for(int i=0;i<8;i++){
        Vec3 p=disc_ring[3*i];
        float x=p.x*.18f,y=p.z*.18f;
        front[i]=(Vec3){center.x+x*c+.036f*s,center.y+y,center.z-x*s+.036f*c};
        back[i]=(Vec3){center.x+x*c-.036f*s,center.y+y,center.z-x*s-.036f*c};
    }
    for(int i=0;i<8;i++){
        int j=(i+1)%8;
        quad(front[i],front[j],back[j],back[i],0xbb7824);
        if(i>0 && j>0){
            triangle(front[0],front[i],front[j],0xffd35a);
            triangle(back[0],back[j],back[i],0xffc746);
        }
    }
}

static void draw_board_effect(float age){
    Vec3 feet=board_effect.feet;
    Vec3 forward=board_forward();
    int coins=board_effect.coins;
    for(int i=0;i<abs(coins);i++){
        float t=(age-i*.085f)/.53f;
        if(t<0 || t>=1)continue;
        float rise=coins>0?1-t*t:1-(1-t)*(1-t);
        float side=(board_effect.hp<0?.58f:.33f)+(i-(abs(coins)-1)*.5f)*(.11f+.24f*rise);
        draw_board_coin((Vec3){feet.x+side*forward.z-.55f*forward.x,feet.y+.99f+1.50f*rise,
                               feet.z-side*forward.x-.55f*forward.z},
                        age*15+i*.8f);
    }
    if(board_effect.hp<0){
        if(age<.37f){
            float t=age/.37f;
            sphere((Vec3){feet.x-.36f*forward.x,feet.y+1.19f+1.82f*(1-t*t),
                          feet.z-.36f*forward.z},.24f,0x7d737c);
        }else if(age<.66f){
            float t=(age-.37f)/.29f;
            for(int i=0;i<5;i++){
                Vec3 dir=disc_ring[4*i];
                sphere((Vec3){feet.x+dir.x*t*.66f,feet.y+1.20f-.62f*t,feet.z+dir.z*t*.66f},
                       .105f*(1-t),0xed9571);
            }
        }
    }else if(board_effect.hp>0){
        TimberModel *leaf=&fruit_models[ITEM_LEAF];
        if(age<.63f){
            float pickup=fminf(1,fmaxf(0,(age-.19f)/.36f));
            float side=.79f-.36f*pickup;
            Vec3 at={feet.x+side*forward.z-.58f*forward.x,feet.y+.13f+1.28f*pickup,
                     feet.z-side*forward.x-.58f*forward.z};
            ModelRotation spin=rotation(.45f,age*7);
            for(int i=0;i<leaf->vertices;i++){
                Vec3 v=rotate_model(leaf->poses[i],spin);
                leaf->scratch[i]=project((Vec3){at.x+v.x*.85f,at.y+v.y*.85f,at.z+v.z*.85f});
            }
            draw_mesh(leaf,0,0,-1);
        }
        if(age>.48f){
            float t=(age-.48f)/.42f;
            for(int i=0;i<5;i++){
                Vec3 dir=disc_ring[(4*i+(int)(t*9))%24];
                sphere((Vec3){feet.x+dir.x*.58f,feet.y+.26f+1.70f*t,feet.z+dir.z*.58f},
                       .09f*(1-t),0x7ed773);
            }
        }
    }
}
/* All die vertices and the contact shadow are in the board's world coordinates.
   Camera changes affect only project(), just as they do for the pawn and tiles. */
static void draw_dice(Vec3 origin,float age,bool rolling,double clock,int face,int die,int count,bool group) {
    const float pi=3.14159265359f,tile_top=origin.y+.002f;
    float scale=(count>1?.60f:.75f)*(group?.80f:1.0f);
    float pitch=0,yaw=0,offset=0,lift=0;
    if(!rolling) {pitch=(float)fmod(clock*1.3,2*pi);yaw=(float)fmod(clock*2,2*pi);}
    else {
        /* Asset normals: +Y=1, -Y=6, -Z=2, +Z=5, +X=3, -X=4.
           Rotate the chosen face to world +Y, never toward the camera. */
        float target_pitch=face==6?pi:face==5?-pi/2:face==1?0:pi/2;
        float target_yaw=face==3?pi/2:face==4?-pi/2:0;
        float u=minimum(1,maximum(0,(age-.25f)/.95f));
        float ease=1-(1-u)*(1-u)*(1-u);
        pitch=((4+2*die)*pi+target_pitch)*ease;yaw=(4*pi+target_yaw)*ease;
        offset=.72f*ease;
        if(age>=.8f && age<1.2f)lift=.32f*sinf(pi*(age-.8f)/.4f);
    }
    /* Find the actual lower vertex of the rotated mesh, so rounded corners
       touch the tile during tumbling and the resting face lies flat on it. */
    float bottom=FLT_MAX;
    ModelRotation yaw_rotation=rotation(0,yaw),pitch_rotation=rotation(pitch,0);
    for(int i=0;i<dice_model.vertices;i++) {
        Vec3 v=rotate_model(rotate_model(dice_model.poses[i],yaw_rotation),pitch_rotation);
        dice_model.scratch[i]=(Vec3){v.x*scale,v.y*scale,v.z*scale};
        bottom=minimum(bottom,v.y*scale);
    }
    float contact=tile_top-bottom,height=contact+lift;
    if(!rolling)height=origin.y+2.73f+.06f*(float)sin(clock*3);
    else if(age<.25f)height=origin.y+2.73f;
    else if(age<.8f){float t=(age-.25f)/.55f;height=contact+(origin.y+2.73f-contact)*(1-t*t);}
    float side=(die-(count-1)*.5f)*(group?.63f:.79f);
    float x=origin.x+offset+side;
    float z=origin.z-offset+side;
    float altitude=maximum(0,height-contact);
    unsigned shade=(unsigned)(185+45*minimum(1,altitude/2.5f));
    disc((Vec3){x,tile_top,z},.33f,shade*0x010101u);
    for(int i=0;i<dice_model.vertices;i++) {
        Vec3 v=dice_model.scratch[i];
        dice_model.scratch[i]=project((Vec3){v.x+x,v.y+height,v.z+z});
    }
    draw_mesh(&dice_model,0,0,-1);
}

static void draw_battle(SDL_Renderer *r,const GameState *game);

void render_frame(SDL_Renderer *r,const GameState *game) {
    if(game->turn.phase==PHASE_BATTLE && !render_busy(game)){
        draw_battle(r,game);
        draw_board_back_dialog(r);
        SDL_RenderPresent(r);
        return;
    }
    if(!resize_frame(r))return;
    board_camera_follow(game->scene.selected_player_count);
    render_load_world();
    begin_software_frame(r);
    if(gpu.drawing){
      gpu_clear(0xffffffffu);
      if(!stage_model.triangles || !gpu_draw_map())
        for(int i=0;i<BOARD_TILE_COUNT;i++)tile(tile_position(i),map_landing_type(i));
    }else if(stage_model.triangles){
      prepare_software_stage();
      bool camera_settled=!motion_busy(&motion) && motion.camera_x==motion.x &&
                          motion.camera_y==motion.ground_y && motion.camera_z==motion.z &&
                          motion.rear_mix==(rear_camera?1.0f:0.0f) &&
                          motion.view_offset==0 && motion.heading_speed==0;
      draw_map_cached(map_culling,map_cache,camera_settled);
    }else{
      clear_map_rows(0,frame_height);
      for(int i=0;i<BOARD_TILE_COUNT;i++)tile(tile_position(i),map_landing_type(i));
    }
    double clock=board_frame_counter/board_counter_frequency;
    float effect_age=board_effect.started?(float)((board_frame_counter-board_effect.started)/board_counter_frequency):1;
    bool show_effect=effect_age<board_effect_seconds;
    for(int seat=0;seat<game->scene.selected_player_count;seat++){
        BoardPathPose pose=board_pawn_pose(game,seat);
        Vec3 feet={pose.x,pose.y+motion.height,pose.z};
        float pawn_facing_x=sinf(pose.heading),pawn_facing_z=cosf(pose.heading);
        const BoardDice *dice=&board_dice[seat];
        float age=dice->started?(float)((board_frame_counter-dice->started)/board_counter_frequency):0;
        float jump=dice->started && age<.6f?.95f*sinf(3.14159265f*age/.6f):0;
        float pitch=0,scale=seat==game->turn.order[0]?1.0f:.67f;
        if(show_effect && !dice->started &&
           (board_effect.seat==seat || board_effect.seat==BOARD_EFFECT_ALL)){
            if(board_effect.hp>0 && effect_age<.61f)pitch=-.65f*sinf(effect_age/.61f*3.14159265f);
            if(board_effect.hp<0 && effect_age>.36f && effect_age<.72f)
                pitch=.60f*sinf((effect_age-.36f)/.36f*3.14159265f);
        }
        TimberModel *pawn=job_model(seat_job(&game->players[seat],seat));
        int first,next;float blend;
        sample_pose(pawn,clock+.14*seat,&first,&next,&blend);
        ModelRotation react=rotation(pitch,0);
        for(int i=0;i<pawn->vertices;i++){
            Vec3 v=interpolate_pose(pawn,first,next,blend,i);
            if(pitch)v=rotate_model(v,react);
            pawn->scratch[i]=project((Vec3){
                feet.x-scale*(v.z*pawn_facing_x+v.x*pawn_facing_z),
                feet.y+scale*v.y+jump,
                feet.z+scale*(-v.z*pawn_facing_z+v.x*pawn_facing_x)});
        }
        disc((Vec3){feet.x,pose.y+.01f,feet.z},scale*.46f,seat_color(seat));
        draw_mesh(pawn,first,0,seat);
        if(dice->started){
            for(int i=0;i<dice->count;i++)
                draw_dice(dice->origin,age,true,clock,dice->faces[i],i,dice->count,
                          game->scene.selected_player_count>1);
        }else if((game->turn.dice_prepared_mask&(1u<<seat)) && !motion_busy(&motion)){
            int count=1+game->turn.extra_dice[seat];
            for(int i=0;i<count;i++)draw_dice(feet,0,false,clock+i*.4,1,i,count,
                                             game->scene.selected_player_count>1);
        }
    }
    if(show_effect)draw_board_effect(effect_age);
    copy_software_frame(r);
    if((loading_stage.thread && !stage_model.triangles) || (gpu.available && gpu_map_data))
      label_centered(r,440,300,"読み込み中...",3,0x173e38);
    board_hud(r,game);
    draw_board_back_dialog(r);
    SDL_RenderPresent(r);
}

static void disc(Vec3 center,float radius,unsigned color) {
    Vec3 v[25];
    for(int i=0;i<=24;i++)
        v[i]=project((Vec3){center.x+radius*disc_ring[i].x,center.y,center.z+radius*disc_ring[i].z});
    center=project(center);
    for(int i=0;i<24;i++)triangle_screen(center,v[i],v[i+1],color);
}
static void sphere(Vec3 center,float radius,unsigned color) {
    Vec3 v[9][13];
    for(int row=0;row<9;row++)for(int col=0;col<13;col++){
        Vec3 point=sphere_points[row][col];
        v[row][col]=project((Vec3){center.x+radius*point.x,center.y+radius*point.y,center.z+radius*point.z});
    }
    for(int row=0;row<8;row++){
        unsigned shade=(unsigned)(150+row*13);
        unsigned rgb=(((color>>16)*shade/255)<<16)|((((color>>8)&255)*shade/255)<<8)|((color&255)*shade/255);
        for(int col=0;col<12;col++){
            Vec3 a=v[row][col],b=v[row][col+1],c=v[row+1][col+1],d=v[row+1][col];
            triangle_screen(a,b,c,rgb);triangle_screen(a,c,d,rgb);
        }
    }
}
static void draw_catch_arena(void) {
    quad((Vec3){-4.2f,0,-4.2f},(Vec3){4.2f,0,-4.2f},(Vec3){4.2f,0,4.2f},(Vec3){-4.2f,0,4.2f},0xe3e8e3);
    for(int i=-4;i<=4;i++) {
        float x=(float)i;
        quad((Vec3){x,.002f,-4},(Vec3){x+.015f,.002f,-4},(Vec3){x+.015f,.002f,4},(Vec3){x,.002f,4},0xcbd4cb);
        quad((Vec3){-4,.002f,x},(Vec3){4,.002f,x},(Vec3){4,.002f,x+.015f},(Vec3){-4,.002f,x+.015f},0xcbd4cb);
    }
    /* Low rectangular boundary, keeping all players visible. */
    quad((Vec3){-4.2f,0,4.2f},(Vec3){4.2f,0,4.2f},(Vec3){4.2f,.35f,4.2f},(Vec3){-4.2f,.35f,4.2f},0xaab8aa);
    quad((Vec3){-4.2f,0,-4.2f},(Vec3){-4.2f,0,4.2f},(Vec3){-4.2f,.35f,4.2f},(Vec3){-4.2f,.35f,-4.2f},0xb8c6b8);
    quad((Vec3){4.2f,0,4.2f},(Vec3){4.2f,0,-4.2f},(Vec3){4.2f,.35f,-4.2f},(Vec3){4.2f,.35f,4.2f},0xb8c6b8);
}

static unsigned falling_warning_color(float height,float initial_height) {
    float proximity = 1 - maximum(0,height) / initial_height;
    unsigned fade = (unsigned)(210 - 165 * proximity);
    return 0xff0000 | (fade << 8) | fade;
}

static void draw_catch_bomb(float x,float z,float height,float disc_y){
    bool landed=height<=0;
    disc((Vec3){x,disc_y,z},landed?HERB_BOMB_RADIUS:HERB_BOMB_WARNING_RADIUS,
         landed?0xffd72b:falling_warning_color(height,HERB_FALL_HEIGHT));
    sphere((Vec3){x,maximum(0,height)+.3f,z},.3f,0x25252b);
}

static void draw_catch_pawn(int seat,int local_player,Vec3 feet,ModelRotation turn,
                            float clock,bool moving,bool grounded,unsigned flash) {
    int owner=pawn_seat(seat);
    TimberModel *model=job_model(render_jobs[owner]);
    if(grounded)disc((Vec3){feet.x,.02f,feet.z},seat==local_player?.54f:.44f,seat_color(owner));
    float swing=moving?sinf(clock*14+seat):0;
    float bounce=.09f*fabsf(swing);
    int first,next;float blend;
    sample_pose(model,clock,&first,&next,&blend);
    for(int j=0;j<model->vertices;j++) {
        Vec3 v=interpolate_pose(model,first,next,blend,j);
        if(moving){v.z-=v.y*.13f;v.x+=v.y*.035f*swing;}
        v=rotate_model(v,turn);
        model->scratch[j]=project((Vec3){v.x+feet.x,v.y+feet.y+bounce,v.z+feet.z});
    }
    draw_mesh(model,first,flash,owner);
}

void render_herb_field(SDL_Renderer *r,const HerbField *field,int local_player) {
    if(!idle_animation.faces && !render_init(r))return;
    if(!resize_frame(r))return;
    HerbField preview;
    if(field->count<1){herb_field_start(&preview,1);field=&preview;}
    herb_view=true;
    begin_software_frame(r);
    map_work_begin(0xfff5f1e7u);
    draw_catch_arena();
    for(int i=0;i<HERB_ITEMS;i++) {
        const FallingItem *o=&field->items[i];if(!o->active)continue;
        float marker_y=.012f+i*.0003f;
        if(o->bomb)draw_catch_bomb(o->x,o->z,o->height,marker_y);
        else {
            disc((Vec3){o->x,marker_y,o->z},.55f,falling_warning_color(o->height,HERB_FALL_HEIGHT));
            TimberModel *model=&fruit_models[herb_item_kind(field,o)];
            ModelRotation turn=rotation(0,field->elapsed+o->id);
            float height=maximum(0,o->height);
            for(int i=0;i<model->vertices;i++){
                Vec3 v=rotate_model(model->poses[i],turn);
                model->scratch[i]=project((Vec3){v.x+o->x,v.y+height,v.z+o->z});
            }
            draw_mesh(model,0,0,-1);
        }
    }
    float clock=SDL_GetTicks()/1000.0f;
    for(int i=0;i<field->count;i++) {
        const HerbPlayer *p=&field->players[i];
        unsigned flash=p->invulnerable>0 && ((int)(field->elapsed*12)&1)?0xff7777:0;
        draw_catch_pawn(i,local_player,(Vec3){p->x,0,p->z},rotation(0,p->yaw),clock,p->moving,true,flash);
    }
    map_work_finish();
    copy_software_frame(r);
    if(field->grape_boost>0)box(r,30,33,(int)(120*field->grape_boost/5),5,0xa167cd);
    for(int i=0;i<field->count;i++)
        if(field->players[i].speed_boost>0)box(r,30+i*213,441,
            (int)(100*field->players[i].speed_boost/5),4,0xf1a248);
    herb_view=false;
}

static void draw_falling_arrow(const ArrowDrop *drop) {
    float x=drop->x, y=drop->height, z=drop->z;
    const Vec3 tip={x,y,z};
    static const float corner[][2]={{-.045f,-.045f},{.045f,-.045f},{.045f,.045f},{-.045f,.045f}};
    for(int side=0;side<4;side++) {
        const float *a=corner[side],*b=corner[(side+1)%4];
        quad((Vec3){x+a[0],y+.22f,z+a[1]},(Vec3){x+b[0],y+.22f,z+b[1]},
             (Vec3){x+b[0],y+.91f,z+b[1]},(Vec3){x+a[0],y+.91f,z+a[1]},
             side%2?0x916137:0xc39256);
        Vec3 edge_a={x+3*a[0],y+.23f,z+3*a[1]},edge_b={x+3*b[0],y+.23f,z+3*b[1]};
        triangle(edge_b,tip,edge_a,side%2?0x303642:0x6c7381);
        Vec3 tail={x,y+.98f,z};
        Vec3 feather={x+4*a[0],y+.97f,z+4*a[1]},stem={x,y+.68f,z};
        triangle(tail,feather,stem,0xd15d27);
        triangle(tail,stem,feather,0xd15d27);
    }
}

void render_arrow_field(SDL_Renderer *r,const ArrowField *field,int local_player) {
    if(!idle_animation.faces && !render_init(r))return;
    if(!resize_frame(r))return;
    ArrowField preview;
    if(!field->count){arrow_field_start(&preview,1,0);field=&preview;}
    herb_view=true;
    begin_software_frame(r);
    map_work_begin(0xfff5f1e7u);
    draw_catch_arena();
    for(int i=0;i<ARROW_SLOTS;i++){
        const ArrowDrop *drop=&field->drops[i];
        if(!drop->id)continue;
        disc((Vec3){drop->x,.012f+i*.0003f,drop->z},ARROW_HIT_RADIUS,
             falling_warning_color(drop->height,ARROW_START_HEIGHT));
        draw_falling_arrow(drop);
    }
    float clock=SDL_GetTicks()/1000.0f;
    for(int i=0;i<field->count;i++){
        const ArrowPlayer *p=&field->players[i];
        if(p->out && p->knock_age>=ARROW_FLIGHT_OUT)continue;
        float t=p->knock_age/ARROW_FLIGHT_OUT;
        Vec3 feet={p->x-8*t*sinf(p->yaw),9*t-12*t*t,p->z-8*t*cosf(p->yaw)};
        draw_catch_pawn(i,local_player,feet,rotation(-1.7f*t,p->yaw),clock,p->moving,!p->out,
                        p->out && t<.22f?0xff7777:0);
    }
    map_work_finish();
    copy_software_frame(r);
    herb_view=false;
}

/* End bridges remain at both ends for every rope shape and length. */
static void rope_bridge(float x0,float x1){
    quad((Vec3){x0,.08f,-.7f},(Vec3){x1,.08f,-.7f},(Vec3){x1,.08f,.7f},(Vec3){x0,.08f,.7f},0xb58b57);
    for(float x=x0;x<x1;x+=.25f)quad((Vec3){x,.081f,-.7f},(Vec3){x+.025f,.081f,-.7f},(Vec3){x+.025f,.081f,.7f},(Vec3){x,.081f,.7f},0x775c38);
    for(int side=-1;side<=1;side+=2){float z=side*.7f;quad((Vec3){x0,.1f,z},(Vec3){x1,.1f,z},(Vec3){x1,.4f,z},(Vec3){x0,.4f,z},0x947044);quad((Vec3){x0,.4f,z},(Vec3){x1,.4f,z},(Vec3){x1,.1f,z},(Vec3){x0,.1f,z},0x947044);}
}
static void rope_marker(const RopeField *f,float t,float yaw,unsigned color){
    RopePoint p=rope_point(f,t);float dx=-sinf(yaw)*.6f,dz=-cosf(yaw)*.6f;
    quad((Vec3){p.x-dx-.025f,p.y+.18f,p.z-dz},(Vec3){p.x+dx-.025f,p.y+.18f,p.z+dz},(Vec3){p.x+dx+.025f,p.y+.18f,p.z+dz},(Vec3){p.x-dx+.025f,p.y+.18f,p.z-dz},color);
    disc((Vec3){p.x,p.y+.17f,p.z},.14f,color);
}
void render_rope_field(SDL_Renderer *r,const RopeField *field){
    if(!idle_animation.faces && !render_init(r))return;
    if(!resize_frame(r))return;
    RopeField preview;if(!field->count){rope_field_start(&preview,1,235,true);field=&preview;}
    herb_view=true;
    begin_software_frame(r);
    map_work_begin(0xffffffffu);
    quad((Vec3){-7,0,-4},(Vec3){7,0,-4},(Vec3){7,0,4},(Vec3){-7,0,4},0xf2f4f3);
    rope_bridge(-6.5f,-field->span*.5f);rope_bridge(field->span*.5f,6.5f);
    for(int i=0;i<rope_mesh.vertices;i++){
        Vec3 v=rope_mesh.poses[i];
        RopePoint at=rope_point(field,(v.x+5)/10);
        rope_mesh.scratch[i]=project((Vec3){at.x,at.y+v.y*.25f,at.z+v.z*.25f});
    }
    for(int i=0;i<rope_mesh.count;i++){
        const TimberFace *face=&rope_mesh.faces[i];
        const Uint32 *v=face->index;
        float mid=(rope_mesh.poses[v[0]].x+rope_mesh.poses[v[1]].x+rope_mesh.poses[v[2]].x)/3;
        if(field->selected && fabsf((mid+5)/10-field->cut)<.012f)continue;
        triangle_screen(rope_mesh.scratch[v[0]],rope_mesh.scratch[v[1]],rope_mesh.scratch[v[2]],face->color);
    }
    float bounce=.06f*fabsf(sinf(SDL_GetTicks()*.014f));
    for(int i=0;i<field->count;i++){
        const RopePlayer *p=&field->players[i];
        int owner=pawn_seat(i);
        JobKind job=render_jobs[owner];
        disc((Vec3){p->x,.02f,p->z},i==field->active?.5f:.37f,seat_color(owner));
        float swing=field->selected && i==field->active && field->phase==ROPE_WAIT?
            sinf(field->timer/ROPE_WAIT_SECONDS*3.14159265f)*1.9f:0;
        ModelRotation arm=rotation(swing,0),turn=rotation(0,p->yaw);
        for(int part=0;part<2;part++){
            TimberModel *model=part?&rope_arms[job]:&rope_bodies[job];
            for(int j=0;j<model->vertices;j++){
                Vec3 v=model->poses[j];
                if(part){v=rotate_model(v,arm);v.x+=arm_pivots[job].x;v.y+=arm_pivots[job].y;v.z+=arm_pivots[job].z;}
                v=rotate_model(v,turn);
                model->scratch[j]=project((Vec3){v.x+p->x,v.y+(p->moving?bounce:0),v.z+p->z});
            }
            draw_mesh(model,0,0,owner);
        }
    }
    if(field->selected)rope_marker(field,field->cut,field->cut_yaw,0xe74343);
    if(field->phase==ROPE_ANSWER)rope_marker(field,rope_target_position(field),3.14159265f,0x20aa64);
    map_work_finish();
    copy_software_frame(r);
    char ratio[16];
    snprintf(ratio,sizeof ratio,"%d:%d",field->target,100-field->target);
    box(r,333,17,214,52,ink);
    label_centered(r,440,22,ratio,6,white);
    if(field->phase==ROPE_PLAY){
        box(r,333,72,214,5,0xd4e3dc);
        box(r,333,72,(int)(214*fmaxf(0,1-field->timer/ROPE_TURN_SECONDS)),5,0x36866f);
    }
    if(field->phase==ROPE_ANSWER){
        int actual=(int)lroundf(100*rope_fraction(field,field->cut));
        char result[64];
        panel(r,281,370,318,51,9,ink);
        if(field->selected)snprintf(result,sizeof result,"P%d   %d:%d    %d点",
            pawn_seat(field->active)+1,actual,100-actual,field->scores[field->active]);
        else snprintf(result,sizeof result,"時間切れ   0点");
        label_centered(r,440,385,result,3,gold);
    }
    if(field->phase==ROPE_COUNTDOWN){
      if(preview_seat<0)draw_countdown(r,(int)ceilf(rope_countdown_seconds(field)-field->timer));
    }
    for(int i=0;i<field->count;i++){
        int x=25+i*212;
        box(r,x,452,170,5,0xd4e3dc);
        box(r,x,452,field->scores[i]*170/100,5,seat_color(pawn_seat(i)));
    }
    herb_view=false;
}


#include "timber_render.inc"
#include "battle_render.inc"
#include "combat_render.inc"
