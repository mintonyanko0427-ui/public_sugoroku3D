#include "timber_field.h"
#include <math.h>
#include <string.h>
static unsigned next(TimberField *f){f->random=f->random*1664525u+1013904223u;return f->random;}
static float random_speed(TimberField *f){return .65f+(next(f)%1001)/1000.0f*1.15f;}
void timber_start(TimberField *f,int players,unsigned seed){
 *f=(TimberField){.count=players<1?1:players>MAX_PLAYERS?MAX_PLAYERS:players,.random=seed};
 for(int i=0;i<TIMBER_SWINGS;i++)f->targets[i]=.15f+(next(f)%701)/1000.0f;
 for(int i=0;i<f->count;i++)f->players[i]=(TimberPlayer){.target=f->targets[0],.speed=random_speed(f),.direction=1};
}
void timber_update(TimberField *f,const InputState input[MAX_PLAYERS],float dt){
 if(f->phase==TIMBER_DONE||!isfinite(dt)||dt<=0)return;
 if(f->phase==TIMBER_FALL){f->fall=fminf(TIMBER_FALL_SECONDS,f->fall+dt);if(f->fall>=TIMBER_FALL_SECONDS)f->phase=TIMBER_DONE;return;}
 f->elapsed=fminf(TIMBER_LIMIT_SECONDS,f->elapsed+dt);
 bool timed_out=f->elapsed>=TIMBER_LIMIT_SECONDS-.0001f;
 if(timed_out)f->elapsed=TIMBER_LIMIT_SECONDS;
 dt=fminf(dt,.1f);
 bool all=true;
 for(int i=0;i<f->count;i++){
  TimberPlayer *p=&f->players[i];bool press=input[i].confirm&&!p->held;p->held=input[i].confirm;
  if(p->busy){p->animation+=dt;if(p->animation>=TIMBER_SWING_SECONDS){p->animation=0;p->busy=false;if(p->swings<TIMBER_SWINGS){p->target=f->targets[p->swings];p->speed=random_speed(f);}}}
  else if(!timed_out && p->swings<TIMBER_SWINGS){
   if(press){
    p->last_score=(int)fmaxf(0,100-fabsf(p->gauge-p->target)*200+.5f);
    p->swing_scores[p->swings++]=p->last_score;
    p->score+=p->last_score;p->busy=true;p->animation=0;
   }
   else{
    float remaining=dt;
    while(remaining>0){float distance=p->direction>0?1-p->gauge:p->gauge;float travel=distance/p->speed;
     if(travel>remaining){p->gauge+=p->direction*p->speed*remaining;break;}
     p->gauge=p->direction>0?1:0;p->direction=-p->direction;remaining-=travel;p->speed=random_speed(f);
    }
   }
  }
  all&=(timed_out || p->swings==TIMBER_SWINGS)&&!p->busy;
 }
 if(all){f->phase=TIMBER_FALL;f->fall=0;}
}
void timber_encode(int *v,const TimberField *f){
 memset(v,0,TIMBER_WORDS*sizeof *v);v[0]=f->count;v[1]=f->phase;v[2]=(int)(f->fall*1000);v[3]=(int)(f->elapsed*1000);
 for(int i=0;i<MAX_PLAYERS;i++){
  const TimberPlayer *p=&f->players[i];
  int a=TIMBER_HEADER_WORDS+i*TIMBER_PLAYER_WORDS;
  v[a]=(int)(p->gauge*10000);v[a+1]=(int)(p->target*10000);v[a+2]=(int)(p->speed*10000);
  v[a+3]=(int)(p->animation*1000);v[a+4]=p->direction;v[a+5]=p->swings;
  v[a+6]=p->score;v[a+7]=p->last_score;v[a+8]=p->busy;
  memcpy(v+a+9,p->swing_scores,sizeof p->swing_scores);
 }
}
bool timber_decode(const int *v,TimberField *f,int players){
 if(v[0]<0||v[0]>players||v[1]<0||v[1]>TIMBER_DONE||v[2]<0||v[2]>2501||v[3]<0||v[3]>TIMBER_LIMIT_SECONDS*1000)return false;
 TimberField result={.count=v[0],.phase=v[1],.fall=v[2]/1000.0f,.elapsed=v[3]/1000.0f};
 for(int i=0;i<MAX_PLAYERS;i++){
  int a=TIMBER_HEADER_WORDS+i*TIMBER_PLAYER_WORDS;
  if(v[a]<0||v[a]>10000||v[a+1]<0||v[a+1]>10000||v[a+2]<0||v[a+2]>18001||v[a+3]<0||v[a+3]>TIMBER_SWING_SECONDS*1000+1||v[a+4]<-1||v[a+4]>1||v[a+5]<0||v[a+5]>5||v[a+6]<0||v[a+6]>500||v[a+7]<0||v[a+7]>100||v[a+8]<0||v[a+8]>1)return false;
  result.players[i]=(TimberPlayer){.gauge=v[a]/10000.0f,.target=v[a+1]/10000.0f,.speed=v[a+2]/10000.0f,.animation=v[a+3]/1000.0f,.direction=v[a+4],.swings=v[a+5],.score=v[a+6],.last_score=v[a+7],.busy=v[a+8]!=0};
  TimberPlayer *p=&result.players[i];
  int total=0;
  for(int swing=0;swing<TIMBER_SWINGS;swing++){
   int points=v[a+9+swing];
   if(points<0 || points>100 || (swing>=p->swings && points))return false;
   p->swing_scores[swing]=points;
   total+=points;
  }
  if(total!=p->score || p->last_score!=(p->swings?p->swing_scores[p->swings-1]:0))return false;
 }
 *f=result;return true;
}
