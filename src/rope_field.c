#include "rope_field.h"
#include <math.h>
#include <string.h>
static float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static unsigned random_next(RopeField *f){f->seed=f->seed*1664525u+1013904223u;return f->seed;}
RopePoint rope_point(const RopeField *f,float t){
 float u=clamp(t,0,1),pi=3.14159265f,z=0,y=.85f;
 if(f->shape==1)y-=.55f*sinf(pi*u);
 if(f->shape==2)z=f->amplitude*sinf(2*pi*u);
 if(f->shape==3){z=f->amplitude*sinf(4*pi*u);y-=.3f*sinf(pi*u);}
 if(f->shape==4)z=f->amplitude*sinf(pi*u);
 return (RopePoint){(t-.5f)*f->span,y,z};
}
static float distance(RopePoint a,RopePoint b){float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return sqrtf(x*x+y*y+z*z);}
float rope_fraction(const RopeField *f,float t){
 float total=0,left=0;t=clamp(t,0,1);
 for(int i=0;i<ROPE_SAMPLES-1;i++){
  float a=i/(float)(ROPE_SAMPLES-1),b=(i+1)/(float)(ROPE_SAMPLES-1);
  float length=distance(rope_point(f,a),rope_point(f,b));total+=length;
  if(t>=b)left+=length;else if(t>a)left+=length*(t-a)/(b-a);
 }
 return total>0?left/total:0;
}
float rope_target_position(const RopeField *f){float a=0,b=1;for(int i=0;i<20;i++){float m=(a+b)*.5f;if(rope_fraction(f,m)<f->target/100.0f)a=m;else b=m;}return (a+b)*.5f;}
static void next_rope(RopeField *f){
 int old_shape=f->shape,old_target=f->target;
 f->shape=(int)(random_next(f)%5);if(f->serial && f->shape==old_shape)f->shape=(f->shape+1)%5;
 f->target=15+(int)(random_next(f)%71);if(f->target==old_target)f->target=15+(f->target-15+17)%71;
 f->span=6+(random_next(f)%401)/100.0f;f->amplitude=.6f+(random_next(f)%91)/100.0f;
 f->serial++;f->timer=0;f->cut=0;f->cut_yaw=0;f->selected=false;
 int spectator=0;
 for(int i=0;i<f->count;i++){
  if(i==f->active)f->players[i]=(RopePlayer){.z=2.4f};
  else f->players[i]=(RopePlayer){.x=(spectator++-(f->count-2)*.5f)*1.3f,.z=-2.4f,.yaw=3.14159265f};
 }
}
void rope_field_start(RopeField *f,int count,unsigned seed,bool countdown){
 *f=(RopeField){.count=count<1?1:count>MAX_PLAYERS?MAX_PLAYERS:count,.seed=seed};next_rope(f);f->phase=countdown?ROPE_COUNTDOWN:ROPE_PLAY;
}
/* Ray from the character's facing direction intersects the fixed rope in XZ.
   Only intersections within arm reach are accepted; movement never deforms it. */
bool rope_aim(const RopeField *f,int player,float *position){
 const RopePlayer *p=&f->players[player];float dx=-sinf(p->yaw),dz=-cosf(p->yaw),nearest=1.5f;bool hit=false;
 for(int i=0;i<ROPE_SAMPLES-1;i++){
  float t=i/(float)(ROPE_SAMPLES-1);RopePoint a=rope_point(f,t),b=rope_point(f,(i+1)/(float)(ROPE_SAMPLES-1));
  float sx=b.x-a.x,sz=b.z-a.z,qx=a.x-p->x,qz=a.z-p->z,den=dx*sz-dz*sx;
  if(fabsf(den)<.000001f)continue;
  float ray=(qx*sz-qz*sx)/den,u=(qx*dz-qz*dx)/den;
  if(ray>=0 && ray<nearest && u>=0 && u<=1){nearest=ray;*position=(i+u)/(ROPE_SAMPLES-1);hit=true;}
 }
 return hit;
}
static bool blocked(const RopeField *f,float x,float z){
 for(int i=0;i<ROPE_SAMPLES-1;i++){
  RopePoint a=rope_point(f,i/(float)(ROPE_SAMPLES-1)),b=rope_point(f,(i+1)/(float)(ROPE_SAMPLES-1));
  float dx=b.x-a.x,dz=b.z-a.z,u=clamp(((x-a.x)*dx+(z-a.z)*dz)/(dx*dx+dz*dz),0,1);
  float qx=x-a.x-u*dx,qz=z-a.z-u*dz;if(qx*qx+qz*qz<.23f*.23f)return true;
 }
 return false;
}
static bool can_move(const RopeField *f,int seat,float x,float z){
 float rope_z=rope_point(f,x/f->span+.5f).z;
 bool correct_side=seat==f->active?z>=rope_z+.23f:z<=rope_z-.23f;
 return correct_side && !blocked(f,x,z);
}
static void step(RopeField *f,const InputState in[MAX_PLAYERS],float dt){
 f->timer+=dt;
 if(f->phase==ROPE_COUNTDOWN){if(f->timer>=rope_countdown_seconds(f)){f->phase=ROPE_PLAY;f->timer=0;}return;}
 if(f->phase==ROPE_WAIT){if(f->timer>=ROPE_WAIT_SECONDS){f->phase=ROPE_ANSWER;f->timer=0;}return;}
 if(f->phase==ROPE_ANSWER){if(f->timer>=ROPE_ANSWER_SECONDS){if(++f->active>=f->count){f->active=f->count-1;f->phase=ROPE_DONE;}else{next_rope(f);f->phase=ROPE_COUNTDOWN;}}return;}
 if(f->phase!=ROPE_PLAY)return;
 for(int i=0;i<f->count;i++){
  RopePlayer *p=&f->players[i];float dx=(float)in[i].right-in[i].left,dz=(float)in[i].up-in[i].down,n=sqrtf(dx*dx+dz*dz);p->moving=n>0;
  if(n>0){
   float x=clamp(p->x+dx/n*3.2f*dt,-6.3f,6.3f),z=clamp(p->z+dz/n*3.2f*dt,-3.6f,3.6f);
   if(can_move(f,i,x,p->z))p->x=x;
   if(can_move(f,i,p->x,z))p->z=z;
   p->yaw=atan2f(-dx,-dz);
  }
 }
 float cut=0;
 if(f->timer>=ROPE_TURN_SECONDS){f->scores[f->active]=0;f->phase=ROPE_WAIT;f->timer=0;}
 else if(in[f->active].confirm && rope_aim(f,f->active,&cut)){
  f->cut=cut;f->cut_yaw=f->players[f->active].yaw;f->selected=true;
  float error=fabsf(100*rope_fraction(f,cut)-f->target);
  f->scores[f->active]=(int)lroundf(clamp(100-2*error,0,100));f->phase=ROPE_WAIT;f->timer=0;
 }
 if(f->phase!=ROPE_PLAY)for(int i=0;i<f->count;i++)f->players[i].moving=false;
}
void rope_field_update(RopeField *f,const InputState inputs[MAX_PLAYERS],float dt){
 if(f->count<1||f->phase==ROPE_DONE||!isfinite(dt)||dt<=0)return;
 dt=clamp(dt,0,.25f);InputState in[MAX_PLAYERS];memcpy(in,inputs,sizeof in);
 while(dt>0 && f->phase!=ROPE_DONE){
  float limit=ROPE_TURN_SECONDS;
  if(f->phase==ROPE_COUNTDOWN)limit=rope_countdown_seconds(f);
  else if(f->phase==ROPE_WAIT)limit=ROPE_WAIT_SECONDS;
  else if(f->phase==ROPE_ANSWER)limit=ROPE_ANSWER_SECONDS;
  float remaining=limit-f->timer;
  float part=fminf(dt,fminf(.01f,fmaxf(0,remaining)));
  RopePhase before=f->phase;
  step(f,in,part);dt-=part;
  for(int i=0;i<MAX_PLAYERS;i++)in[i].confirm=false;
  if(before!=f->phase)memset(in,0,sizeof in); /* Never carry input across turns. */
 }
}
void rope_encode(int *w,const RopeField *f){
 memset(w,0,ROPE_WORDS*sizeof *w);w[0]=f->count;w[1]=f->active;w[2]=f->shape;w[3]=f->target;w[4]=f->serial;w[5]=(int)(f->seed&0xffff);w[6]=(int)(f->seed>>16);
 w[7]=(int)(f->span*1000);w[8]=(int)(f->amplitude*1000);w[9]=(int)(f->timer*1000);w[10]=(int)(f->cut*1000000);w[11]=(int)(f->cut_yaw*1000);w[12]=f->selected;w[13]=f->phase;
 for(int i=0;i<MAX_PLAYERS;i++){int a=14+i*5;w[a]=(int)(f->players[i].x*1000);w[a+1]=(int)(f->players[i].z*1000);w[a+2]=(int)(f->players[i].yaw*1000);w[a+3]=f->players[i].moving;w[a+4]=f->scores[i];}
}
bool rope_decode(const int *w,RopeField *f,int players){
 if(w[0]<0||w[0]>players||w[1]<0||w[1]>=MAX_PLAYERS||w[2]<0||w[2]>4||w[3]<0||w[3]>85||w[4]<0||w[4]>MAX_PLAYERS||w[5]<0||w[5]>65535||w[6]<0||w[6]>65535||w[7]<0||w[7]>10000||w[8]<0||w[8]>1500||w[9]<0||w[9]>ROPE_TURN_SECONDS*1000||w[10]<0||w[10]>1000000||w[11]<-3142||w[11]>3142||w[12]<0||w[12]>1||w[13]<0||w[13]>ROPE_DONE)return false;
 if(w[0] && (w[1]>=w[0]||w[3]<15||w[7]<6000))return false;
 RopeField r={.count=w[0],.active=w[1],.shape=w[2],.target=w[3],.serial=w[4],.seed=(unsigned)w[5]|((unsigned)w[6]<<16),.span=w[7]/1000.0f,.amplitude=w[8]/1000.0f,.timer=w[9]/1000.0f,.cut=w[10]/1000000.0f,.cut_yaw=w[11]/1000.0f,.selected=w[12]!=0,.phase=(RopePhase)w[13]};
 for(int i=0;i<MAX_PLAYERS;i++){int a=14+i*5;if(w[a]<-6301||w[a]>6301||w[a+1]<-3601||w[a+1]>3601||w[a+2]<-3142||w[a+2]>3142||w[a+3]<0||w[a+3]>1||w[a+4]<0||w[a+4]>100)return false;r.players[i]=(RopePlayer){w[a]/1000.0f,w[a+1]/1000.0f,w[a+2]/1000.0f,w[a+3]!=0};r.scores[i]=w[a+4];}
 *f=r;return true;
}
