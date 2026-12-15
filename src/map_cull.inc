/* Conservative frustum tests. Keep original triangle order and all geometry.
 * A group is skipped only if its entire AABB is outside one clipping plane. */
static int map_submitted,map_skipped_batches;
static bool map_batch_visible(const MapBatch *batch){
 unsigned common=31;
 Vec3 forward=board_forward();
 for(int i=0;i<8;i++){
  float x=((i&1)?batch->high.x:batch->low.x)-camera_x;
  float y=((i&2)?batch->high.y:batch->low.y)-camera_y-1.3f;
  float z=((i&4)?batch->high.z:batch->low.z)-camera_z;
  float across=x*forward.z-z*forward.x;z=x*forward.x+z*forward.z;x=across;
  float depth=6.4f+.8660254f*z-.5f*y;
  float sx=440*depth+680*x,sy=240*depth-680*(.5f*z+.8660254f*y);
  /* Two logical pixels of guard band prevent boundary roundoff popping. */
  unsigned out=0;
  if(depth<.1999f)out|=1;
  if(sx+2*depth<-.001f)out|=2;
  if((WINDOW_WIDTH+2)*depth-sx<-.001f)out|=4;
  if(sy+2*depth<-.001f)out|=8;
  if((WINDOW_HEIGHT+2)*depth-sy<-.001f)out|=16;
  common&=out;if(!common)return true;
 }
 return common==0;
}
static void draw_map(bool cull){
 if (++map_projection_frame == 0) {
  if (map_projected_vertices)
   memset(map_projected_vertices, 0, map_vertex_count * sizeof *map_projected_vertices);
  map_projection_frame = 1;
 }
 map_work_begin(0xffffffffu);
 map_submitted=map_skipped_batches=0;
 if(cull&&map_batches){
  for(int b=0;b<map_batch_count;b++){
   MapBatch *batch=&map_batches[b];
   batch->visible=map_batch_visible(batch);
   if(batch->visible)map_submitted+=batch->count;
   else map_skipped_batches++;
  }
  for(int i=0;i<stage_model.count;i++)
   if(map_batches[map_face_batch[i]].visible)draw_map_triangle(&stage_model.triangles[i]);
 }else{
  for(int i=0;i<stage_model.count;i++)draw_map_triangle(&stage_model.triangles[i]);
  map_submitted=stage_model.count;
 }
 map_work_finish();
}
