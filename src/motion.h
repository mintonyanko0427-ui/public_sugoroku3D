#ifndef SUGOROKU_MOTION_H
#define SUGOROKU_MOTION_H
#include <stdbool.h>
#include <stdint.h>
/* Presentation only: never changes authoritative tile or turn state. */
#define HOP_HEIGHT 0.45f
#define CAMERA_SPEED_RATIO 0.95f
typedef struct {
  bool initialized, rear_view;
  int landed, target;
  float elapsed, x, z, height, ground_y;
  float facing_x, facing_z;
  float camera_x, camera_z, velocity_x, velocity_z;
  float heading, heading_speed;
  float camera_y, vertical_speed;
  float view_offset, view_offset_speed;
  float rear_mix, rear_mix_speed;
} BoardMotion;
typedef struct { float x,y,z,heading; } BoardPathPose;
void motion_use_world(bool enabled);
float motion_tile_x(int index);
float motion_tile_y(int index);
float motion_tile_z(int index);
float motion_camera_max_speed(void);
void motion_reset(BoardMotion *motion, int tile);
void motion_update(BoardMotion *motion, int tile, float dt);
void motion_set_rear_view(BoardMotion *motion,bool rear);
float motion_view_heading(const BoardMotion *motion);
BoardPathPose motion_party_pose(const BoardMotion *motion,int slot,int count);
bool motion_busy(const BoardMotion *motion);
typedef struct { bool waiting; uint32_t landed_at; } BoardWait;
bool motion_wait_ready(BoardWait *wait, bool pending, bool moving,
                       uint32_t now, uint32_t delay);
#endif
