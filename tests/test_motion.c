#include "config.h"
#include "motion.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static void check(float dt) {
  BoardMotion m = {0};
  motion_reset(&m, 0);
  float top = 0, lag = 0, peak = 0, last_x = 0, last_z = 0;
  for (int i = 0; i < (int)((6 * STEP_MS / 1000.0f + 2) / dt); i++) {
    float time = i * dt;
    int target = 1 + (int)(time / (STEP_MS / 1000.0f));
    if (target > 6)
      target = 6;
    motion_update(&m, target, dt);
    float velocity = hypotf(m.velocity_x, m.velocity_z);
    assert(velocity <= motion_camera_max_speed() + 0.001f);
    assert(hypotf(m.camera_x - last_x, m.camera_z - last_z) <=
           motion_camera_max_speed() * dt + 0.001f);
    assert(m.height >= 0 && m.height <= HOP_HEIGHT + 0.001f);
    assert(m.camera_x <= m.x + 0.001f);
    if (m.height > top)
      top = m.height;
    if (m.x - m.camera_x > lag)
      lag = m.x - m.camera_x;
    if (velocity > peak)
      peak = velocity;
    last_x = m.camera_x;
    last_z = m.camera_z;
  }
  assert(top > 0.43f && lag > 0.1f && peak > motion_camera_max_speed() * 0.9f);
  assert(!motion_busy(&m) && m.height == 0 && m.landed == 6);
  assert(fabsf(m.camera_x - m.x) < 0.01f);
  motion_update(&m, 0, dt);
  assert(m.landed == 0 && m.camera_x == 0 && m.height == 0);
}
static void check_directions(void){
 motion_use_world(true);
  for(int tile=0;tile<BOARD_TILE_COUNT-1;tile++){
   BoardMotion m;motion_reset(&m,tile);
   float dx=motion_tile_x(tile+1)-motion_tile_x(tile),dz=motion_tile_z(tile+1)-motion_tile_z(tile),length=hypotf(dx,dz);
   assert(length>0);
   motion_update(&m,tile+1,.01f);
   assert(fabsf(m.facing_x-dx/length)<.00001f&&fabsf(m.facing_z-dz/length)<.00001f);
   for(int i=0;i<6;i++)motion_update(&m,tile+1,.1f);
   assert(!motion_busy(&m));
   assert(fabsf(m.facing_x-dx/length)<.00001f&&fabsf(m.facing_z-dz/length)<.00001f);
  }
  BoardMotion goal;motion_reset(&goal,BOARD_TILE_COUNT-1);
  assert(isfinite(goal.facing_x)&&fabsf(hypotf(goal.facing_x,goal.facing_z)-1)<.00001f);
 motion_use_world(false);
}

static void check_rear_follow(float dt){
  motion_use_world(true);
  BoardMotion m={0};
  motion_reset(&m,0);
  motion_set_rear_view(&m,true);
  assert(fabsf(motion_view_heading(&m))<.00001f);
  for(float time=0;time<1.2f;time+=dt)motion_update(&m,0,dt);
  assert(m.view_offset==0 && fabsf(remainderf(motion_view_heading(&m)-m.heading,6.2831853f))<.0001f);
  float last_yaw=motion_view_heading(&m);
  float last_y=m.camera_y;
  for(int tile=1;tile<BOARD_TILE_COUNT;tile++){
    while(m.landed<tile){
      motion_update(&m,tile,dt);
      float yaw=motion_view_heading(&m);
      assert(fabsf(remainderf(yaw-last_yaw,6.2831853f))/dt<10);
      assert(fabsf(m.camera_y-last_y)/dt<12);
      assert(fabsf(yaw-m.heading)<.0001f);
      last_yaw=yaw;
      last_y=m.camera_y;
    }
  }
  motion_set_rear_view(&m,false);
  assert(fabsf(remainderf(motion_view_heading(&m)-last_yaw,6.2831853f))<.0001f);
  for(float time=0;time<1.2f;time+=dt)motion_update(&m,BOARD_TILE_COUNT-1,dt);
  assert(motion_view_heading(&m)==0);
  motion_use_world(false);
}
static void check_formation(void){
  motion_use_world(true);
  BoardMotion m;
  for(int tile=0;tile<BOARD_TILE_COUNT;tile++){
    motion_reset(&m,tile);
    BoardPathPose leader=motion_party_pose(&m,0,4);
    BoardPathPose tail=motion_party_pose(&m,3,4);
    if(tile>=2)assert(hypotf(leader.x-m.x,leader.z-m.z)<.001f);
    assert(hypotf(leader.x-tail.x,leader.z-tail.z)>.8f);
    for(int slot=0;slot<4;slot++){
      BoardPathPose p=motion_party_pose(&m,slot,4);
      bool on_path=false;
      for(int i=0;i<BOARD_TILE_COUNT-1;i++){
        float x=motion_tile_x(i),z=motion_tile_z(i);
        float dx=motion_tile_x(i+1)-x,dz=motion_tile_z(i+1)-z;
        float u=((p.x-x)*dx+(p.z-z)*dz)/(dx*dx+dz*dz);
        if(u>=-.001f && u<=1.001f && hypotf(p.x-x-u*dx,p.z-z-u*dz)<.001f){
          on_path=true;
          break;
        }
      }
      assert(on_path && isfinite(p.heading));
    }
  }
  motion_use_world(false);
}
int main(void) {
  check_formation();
  check_directions();
  BoardWait wait={0};
  assert(!motion_wait_ready(&wait,true,true,500,1000));
  assert(!motion_wait_ready(&wait,true,false,900,1000));
  assert(!motion_wait_ready(&wait,true,false,1899,1000));
  assert(motion_wait_ready(&wait,true,false,1900,1000));
  assert(!motion_wait_ready(&wait,false,false,2000,1000));
  assert(!motion_wait_ready(&wait,true,false,3000,1000));
  assert(!motion_wait_ready(&wait,true,true,3100,1000));
  assert(!motion_wait_ready(&wait,true,false,3200,1000));
  assert(!motion_wait_ready(&wait,true,false,4199,1000));
  assert(motion_wait_ready(&wait,true,false,4200,1000));
  wait=(BoardWait){0};
  assert(!motion_wait_ready(&wait,true,false,UINT32_MAX-100,1000));
  assert(motion_wait_ready(&wait,true,false,899,1000));
  check(1.0f / 30);
  check(1.0f / 60);
  check(1.0f / 144);
  check_rear_follow(1.0f/30);
  check_rear_follow(1.0f/60);
  check_rear_follow(1.0f/144);
  BoardMotion m = {0};
  motion_reset(&m, 0);
  motion_update(&m, 1, 1.0f / 240);
  assert(hypotf(m.velocity_x, m.velocity_z) < motion_camera_max_speed() * 0.1f);
  puts("Motion: 30/60/144 FPS, hops, speed cap, ease-in/out and rear camera passed.");
}
