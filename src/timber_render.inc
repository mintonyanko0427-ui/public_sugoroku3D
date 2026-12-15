static void timber_project_pawn(TimberModel *model, int first, int next,
                                float blend, float x, float z, bool face_right) {
    int begin = 0;
    for (int group=0;group<model->groups;group++) {
        size_t a = ((size_t)first*model->groups + group)*12;
        size_t b = ((size_t)next*model->groups + group)*12;
        float matrix[12];
        for (int i=0;i<12;i++)
            matrix[i] = model->transforms[a+i] +
                        (model->transforms[b+i]-model->transforms[a+i])*blend;
        int end = (int)model->group_ends[group];
        for (int i=begin;i<end;i++) {
            Vec3 base = model->poses[i];
            Vec3 v = {
                matrix[0]*base.x + matrix[1]*base.y + matrix[2]*base.z + matrix[3],
                matrix[4]*base.x + matrix[5]*base.y + matrix[6]*base.z + matrix[7],
                matrix[8]*base.x + matrix[9]*base.y + matrix[10]*base.z + matrix[11],
            };
            if (face_right) v = (Vec3){-v.z,v.y,v.x};
            v.x += x;
            v.z += z;
            model->scratch[i] = project(v);
        }
        begin = end;
    }
    size_t stride = (size_t)(model->vertices - model->rigid_vertices)*3;
    for (int i=begin;i<model->vertices;i++) {
        size_t offset = (size_t)(i-begin)*3;
        const Sint16 *a = &model->samples[(size_t)first*stride + offset];
        const Sint16 *b = &model->samples[(size_t)next*stride + offset];
        Vec3 v = {
            (a[0] + (b[0]-a[0])*blend)*TIMBER_POSITION_SCALE,
            (a[1] + (b[1]-a[1])*blend)*TIMBER_POSITION_SCALE,
            (a[2] + (b[2]-a[2])*blend)*TIMBER_POSITION_SCALE,
        };
        if (face_right) v = (Vec3){-v.z,v.y,v.x};
        v.x += x;
        v.z += z;
        model->scratch[i] = project(v);
    }
}

static void timber_model(TimberModel *a,float x,float z,float progress,float fall,int seat){
 bool face_right=seat>=0;
 if(!a->faces)return;
 float sample=maximum(0,minimum(1,progress))*(a->frames-1);int first=(int)sample,next=first+1<a->frames?first+1:first;float blend=sample-first;
 if(a->groups){
  timber_project_pawn(a,first,next,blend,x,z,face_right);
 }else{
  float angle=fall*1.5707963268f,cs=cosf(angle),sn=sinf(angle);
  for(int i=0;i<a->vertices;i++){
   Vec3 t=a->poses[first*a->vertices+i],u=a->poses[next*a->vertices+i];Vec3 v={t.x+(u.x-t.x)*blend,t.y+(u.y-t.y)*blend,t.z+(u.z-t.z)*blend};
   if(fall>0){float y=v.y-1.23f,z0=v.z;v.y=1.23f+y*cs-z0*sn;v.z=y*sn+z0*cs;}
   if(face_right)v=(Vec3){-v.z,v.y,v.x};
   v.x+=x;v.z+=z;a->scratch[i]=project(v);
  }
 }
 draw_mesh(a,first,0,seat);
}
static void timber_score_card(SDL_Renderer *r,const TimberPlayer *p,int seat,SDL_Rect panel){
 unsigned shade=seat_color(seat);
 drawing_player_frame(r,seat,panel);
 char text[32];
 snprintf(text,sizeof text,"P%d",seat+1);
 label(r,panel.x+13,panel.y+8,text,2,shade);
 snprintf(text,sizeof text,"SCORE %d",p->score);
 label_centered(r,panel.x+panel.w*2/3,panel.y+8,text,2,0xffffff);
 box(r,panel.x+12,panel.y+25,panel.w-24,1,0x747474);
 for(int swing=0;swing<TIMBER_SWINGS;swing++){
  int y=panel.y+31+swing*13;
  snprintf(text,sizeof text,"%d",swing+1);
  unsigned tone=swing<p->swings?0xffffff:0xd2d2d2;
  label(r,panel.x+13,y,text,2,tone);
  if(swing<p->swings)snprintf(text,sizeof text,"%d",p->swing_scores[swing]);
  else snprintf(text,sizeof text,"-");
  label_centered(r,panel.x+panel.w-31,y,text,2,tone);
 }
}

void render_timber_field(SDL_Renderer *r,const TimberField *field,int local_player){
 if(!resize_frame(r))return;
 if(!ensure_timber_assets()){
  label_centered(r,440,210,timber_loading.failed?"ASSET LOAD FAILED":"LOADING...",3,0x173e38);
  return;
 }
 int count=field->count;if(count<1||count>MAX_PLAYERS)count=1;
 const int gap=14,top=37,bottom=351;
 const int widths[]={400,356,266,196};
 const int lane_width=widths[count-1];
 const int total_width=lane_width*count+gap*(count-1);
 const int first_lane=(WINDOW_WIDTH-total_width)/2;
 /* Timers, scores and cursors are SDL UI. If only they change, the
    existing world texture already has the exact trees and poses. */
 static int saved_count,saved_preview;
 static float saved_fall,saved_pose[4];
 static bool saved_standing;
 bool standing=field->phase==TIMBER_ACTIVE;
 float falling=field->phase==TIMBER_ACTIVE?0:minimum(1,field->fall/2.0f);falling=falling*falling;
 float pose[4]={0};
 for(int i=0;i<count;i++){
  const TimberPlayer *p=&field->players[i];
  if(p->busy)pose[i]=p->animation/TIMBER_SWING_SECONDS;
 }
 if(timber_scene_valid && count==saved_count && preview_seat==saved_preview && standing==saved_standing &&
    falling==saved_fall && !memcmp(saved_pose,pose,sizeof pose)){
  SDL_RenderCopy(r,frame,NULL,NULL);
 }else{
  timber_view=true;timber_zoom=count<3?48:count==3?40:32;
  begin_software_frame(r);
  map_work_begin(0xff674c40u);
  float half=total_width*.5f/timber_zoom;
  quad((Vec3){-half,0,-4},(Vec3){half,0,-4},(Vec3){half,0,5},(Vec3){-half,0,5},0x876b5d);
  for(int i=0;i<count;i++){
   /* Convert each lane's tree center to world space. Keep the pawn within
      axe reach of its tree and leave the right edge free for the gauge. */
   float center=first_lane+i*(lane_width+gap)+lane_width*.43f;
   const float tree_x = (center - WINDOW_WIDTH/2.0f)/timber_zoom;
   const float row_z = .65f;
   if(standing)timber_model(&timber_trees[0],tree_x,row_z,0,0,-1);
   else{
    timber_model(&timber_trees[1],tree_x,row_z,0,0,-1);
    timber_model(&timber_trees[2],tree_x,row_z,0,falling,-1);
   }
   int owner=pawn_seat(i);
   timber_model(&timber_pawns[render_jobs[owner]],tree_x-1.48f,row_z,pose[i],0,owner);
  }
  map_work_finish();
  timber_view=false;
  copy_software_frame(r);
  saved_count=count;saved_preview=preview_seat;saved_standing=standing;saved_fall=falling;
  memcpy(saved_pose,pose,sizeof pose);
  timber_scene_valid=true;
 }
 box(r,0,0,WINDOW_WIDTH,top,0xffffff);
 box(r,0,bottom,WINDOW_WIDTH,WINDOW_HEIGHT-bottom,0xffffff);
 box(r,0,top,first_lane,bottom-top,0xffffff);
 box(r,first_lane+total_width,top,first_lane,bottom-top,0xffffff);
 if(field->phase==TIMBER_ACTIVE){
  box(r,275,10,330,6,0xe1e8e0);
  box(r,275,10,(int)(330*fmaxf(0,1-field->elapsed/TIMBER_LIMIT_SECONDS)),6,0x36866f);
 }
 for(int i=0;i<count;i++){
  const TimberPlayer *p=&field->players[i];
  int left=first_lane+i*(lane_width+gap),seat=pawn_seat(i);
  if(i>0)box(r,left-gap,top,gap,bottom-top,0xffffff);
  if(i==local_player)box(r,left,top,lane_width,3,seat_color(seat));
  if(field->phase==TIMBER_DONE){
   int rank=1;
   for(int j=0;j<count;j++)if(field->players[j].score>p->score)rank++;
   char text[16];
   snprintf(text,sizeof text,"RANK %d",rank);
   label_centered(r,left+lane_width/2,top+15,text,3,0xffffff);
  }
  if(field->phase==TIMBER_DONE)timber_score_card(r,p,seat,(SDL_Rect){left+16,bottom+6,lane_width-32,101});
  else for(int swing=0;swing<TIMBER_SWINGS;swing++)
    circle(r,left+lane_width/2+(swing-2)*17,bottom+36,6,swing<p->swings?seat_color(seat):0xc9d2cb);
  const int gauge_x=left+lane_width-36,gauge_y=211,gauge_width=19,gauge_height=129;
  box(r,gauge_x,gauge_y,gauge_width,gauge_height,0xfffdf8);
  int target_y=gauge_y+gauge_height-6-(int)(p->target*(gauge_height-12));
  box(r,gauge_x,target_y-4,gauge_width,8,0xffe64d);
  int cursor_y=gauge_y+gauge_height-6-(int)(p->gauge*(gauge_height-12));
  box(r,gauge_x-5,cursor_y-2,gauge_width+10,4,p->busy?0x929292:0xd64040);
 }
}
