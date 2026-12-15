/* Reuse the exact static-map view for as long as the camera coordinates match,
 * including the frame that queues a move. Save only settled views. Pawns, dice
 * and UI are drawn afterwards against the restored map depth buffer. */
static void draw_map_cached(bool cull,bool reuse,bool camera_settled){
 size_t count=(size_t)frame_width*frame_height;
 Vec3 forward=board_forward();
 if(map_saved_width!=frame_width||map_saved_height!=frame_height)free_map_snapshot();
 if(reuse&&map_saved_valid&&map_saved_x==camera_x&&map_saved_y==camera_y&&map_saved_z==camera_z&&
    map_saved_fx==forward.x&&map_saved_fz==forward.z&&map_saved_rear==rear_camera&&map_saved_cull==cull){
  memcpy(pixels,map_saved_pixels,count*sizeof *pixels);memcpy(depths,map_saved_depths,count*sizeof *depths);return;
 }
 draw_map(cull);
 if(!reuse){map_saved_valid=false;return;}
 if(!camera_settled)return;
 if(!map_saved_pixels){
  map_saved_pixels=malloc(count*sizeof *pixels);map_saved_depths=malloc(count*sizeof *depths);
  if(!map_saved_pixels||!map_saved_depths){free_map_snapshot();return;}
 }
 memcpy(map_saved_pixels,pixels,count*sizeof *pixels);memcpy(map_saved_depths,depths,count*sizeof *depths);
 map_saved_width=frame_width;map_saved_height=frame_height;map_saved_x=camera_x;map_saved_y=camera_y;map_saved_z=camera_z;
 map_saved_fx=forward.x;map_saved_fz=forward.z;map_saved_rear=rear_camera;map_saved_cull=cull;map_saved_valid=true;
}
