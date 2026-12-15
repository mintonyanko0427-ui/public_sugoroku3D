#include "motion.h"
#include "config.h"
#include <math.h>
#include "map.h"
static bool use_world_path;
static const float full_turn=6.28318530718f;
void motion_use_world(bool enabled){use_world_path=enabled;}
float motion_tile_x(int i){return use_world_path?map_tile_position(i)[0]:i*2.6f;}
float motion_tile_y(int i){return use_world_path?map_tile_position(i)[1]:.12f;}
float motion_tile_z(int i){return use_world_path?map_tile_position(i)[2]:1.4f*sinf(i*.55f);}
float motion_camera_max_speed(void) {
  return CAMERA_SPEED_RATIO * 2.6f / (STEP_MS / 1000.0f);
}
static void face_segment(BoardMotion *m,int from,int to){
 float dx=motion_tile_x(to)-motion_tile_x(from),dz=motion_tile_z(to)-motion_tile_z(from);
 float length=hypotf(dx,dz);
 if(length>.00001f){m->facing_x=dx/length;m->facing_z=dz/length;}
}
void motion_reset(BoardMotion *m, int tile) {
  *m = (BoardMotion){.initialized = true,
                     .landed = tile,
                     .target = tile,
                     .x = motion_tile_x(tile),
                     .ground_y = motion_tile_y(tile),
                     .z = motion_tile_z(tile),
                     .camera_x = motion_tile_x(tile),
                     .camera_y = motion_tile_y(tile),
                     .camera_z = motion_tile_z(tile),.facing_x=1};
  if(use_world_path && tile==BOARD_TILE_COUNT-1)face_segment(m,tile-1,tile);
  else face_segment(m,tile,tile+1);
  m->heading=atan2f(m->facing_x,m->facing_z);
}

float motion_view_heading(const BoardMotion *m){
  return (m->rear_view?m->heading:0)+m->view_offset;
}

void motion_set_rear_view(BoardMotion *m,bool rear){
  if(rear==m->rear_view)return;
  float previous=motion_view_heading(m);
  m->rear_view=rear;
  m->view_offset=remainderf(previous-(rear?m->heading:0),full_turn);
}

/* Analytic critically damped response, including the incoming velocity. */
static float damp(float error,float *velocity,float rate,float dt){
  if(fabsf(error)<.0001f && fabsf(*velocity)<.001f){
    *velocity=0;
    return 0;
  }
  float response=expf(-rate*dt);
  float combined=*velocity+rate*error;
  *velocity=(*velocity-rate*combined*dt)*response;
  return (error+combined*dt)*response;
}

bool motion_busy(const BoardMotion *m) { return m->landed < m->target; }
static void advance(BoardMotion *m, float dt) {
  const float duration = STEP_MS / 1000.0f;
  if (motion_busy(m)) {
    face_segment(m,m->landed,m->landed+1);
    m->elapsed += dt;
    if (m->elapsed >= duration) {
      m->elapsed -= duration;
      m->landed++;
      if (!motion_busy(m))
        m->elapsed = 0;
    }
  }
  if(motion_busy(m))face_segment(m,m->landed,m->landed+1);
  float u = motion_busy(m) ? m->elapsed / duration : 0;
  m->x = motion_tile_x(m->landed)+(motion_tile_x(m->landed+1)-motion_tile_x(m->landed))*u;
  m->ground_y=motion_tile_y(m->landed)+(motion_tile_y(m->landed+1)-motion_tile_y(m->landed))*u;
  m->z = motion_tile_z(m->landed);
  if (motion_busy(m))
    m->z += (motion_tile_z(m->landed + 1) - m->z) * u;
  m->height = 4 * HOP_HEIGHT * u * (1 - u);
  float direction=atan2f(m->facing_x,m->facing_z);
  m->heading=direction+damp(remainderf(m->heading-direction,full_turn),&m->heading_speed,13,dt);
  m->camera_y=m->ground_y+damp(m->camera_y-m->ground_y,&m->vertical_speed,14,dt);
  m->view_offset=damp(m->view_offset,&m->view_offset_speed,11,dt);
  float rear=m->rear_view?1.0f:0.0f;
  m->rear_mix=rear+damp(m->rear_mix-rear,&m->rear_mix_speed,11,dt);
  float dx = m->x - m->camera_x, dz = m->z - m->camera_z;
  float distance = hypotf(dx, dz), max_speed = motion_camera_max_speed();
  if(use_world_path){int from=motion_busy(m)?m->landed:m->landed>0?m->landed-1:0;
    max_speed=CAMERA_SPEED_RATIO*hypotf(motion_tile_x(from+1)-motion_tile_x(from),motion_tile_z(from+1)-motion_tile_z(from))/(STEP_MS/1000.0f);
    if(max_speed<.1f)max_speed=motion_camera_max_speed();
  }
  /* Distance-proportional desired velocity eases out; bounded acceleration
     eases in. The vector speed never exceeds 95% of the pawn's X speed. */
  float speed = fminf(max_speed, distance * 12.0f);
  float vx = distance > 0.000001f ? dx / distance * speed : 0;
  float vz = distance > 0.000001f ? dz / distance * speed : 0;
  float ax = vx - m->velocity_x, az = vz - m->velocity_z;
  float change = hypotf(ax, az), limit = max_speed / 0.10f * dt;
  float factor = change > limit ? limit / change : 1;
  m->velocity_x += ax * factor;
  m->velocity_z += az * factor;
  float step = hypotf(m->velocity_x, m->velocity_z) * dt;
  if (step >= distance) {
    m->camera_x = m->x;
    m->camera_z = m->z;
    m->velocity_x = m->velocity_z = 0;
  } else {
    m->camera_x += m->velocity_x * dt;
    m->camera_z += m->velocity_z * dt;
  }
}
void motion_update(BoardMotion *m, int tile, float dt) {
  if (!m->initialized || tile < m->target) {
    bool rear=m->rear_view;
    motion_reset(m, tile);
    m->rear_view=rear;
    return;
  }
  m->target = tile;
  if (!isfinite(dt) || dt <= 0)
    return;
  /* Small integration steps keep the ease stable across frame rates. */
  dt = fminf(dt, 0.1f);
  while (dt > 0) {
    float step = fminf(dt, 1.0f / 240);
    advance(m, step);
    dt -= step;
  }
}

static float segment_length(int tile){
  return hypotf(motion_tile_x(tile+1)-motion_tile_x(tile),
                motion_tile_z(tile+1)-motion_tile_z(tile));
}

static float segment_heading(int tile){
  return atan2f(motion_tile_x(tile+1)-motion_tile_x(tile),
                motion_tile_z(tile+1)-motion_tile_z(tile));
}

BoardPathPose motion_party_pose(const BoardMotion *m,int slot,int count){
  const float spacing=1.24f;
  if(count<=1)return (BoardPathPose){m->x,m->ground_y,m->z,m->heading};
  const int goal=BOARD_TILE_COUNT-1;
  int tile=m->landed;
  float span=spacing*(count-1);
  float along=hypotf(m->x-motion_tile_x(tile),m->z-motion_tile_z(tile));
  /* At the starting tile use the available road ahead. The offset eases
     away over the first few metres and then the leader stands on the tile. */
  float travel=along;
  for(int i=tile-1;i>=0 && travel<2*span;i--)travel+=segment_length(i);
  float staging=fmaxf(0,1-travel/(2*span));
  along+=span*staging*staging-slot*spacing;
  while(along<0 && tile>0)along+=segment_length(--tile);
  while(tile<goal){
    float length=segment_length(tile);
    if(along<=length && length>0){
      float t=fmaxf(0,along/length);
      float angle=segment_heading(tile);
      /* Smooth facing near the join while keeping feet on the centreline. */
      if(t<.2f && tile>0)
        angle+=remainderf(segment_heading(tile-1)-angle,full_turn)*(.2f-t)*2.5f;
      else if(t>.8f && tile+1<goal)
        angle+=remainderf(segment_heading(tile+1)-angle,full_turn)*(t-.8f)*2.5f;
      if(slot==0 && staging==0)angle=m->heading;
      return (BoardPathPose){
        motion_tile_x(tile)+t*(motion_tile_x(tile+1)-motion_tile_x(tile)),
        motion_tile_y(tile)+t*(motion_tile_y(tile+1)-motion_tile_y(tile)),
        motion_tile_z(tile)+t*(motion_tile_z(tile+1)-motion_tile_z(tile)),
        angle
      };
    }
    along-=length;
    tile++;
  }
  return (BoardPathPose){motion_tile_x(goal),motion_tile_y(goal),motion_tile_z(goal),m->heading};
}

/* Start the pause only after the displayed pawn actually lands. */
bool motion_wait_ready(BoardWait *w,bool pending,bool moving,uint32_t now,uint32_t delay) {
    if(!pending || moving) {w->waiting=false;return false;}
    if(!w->waiting) {w->waiting=true;w->landed_at=now;}
    return (uint32_t)(now-w->landed_at)>=delay;
}
