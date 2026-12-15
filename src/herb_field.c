#include "herb_field.h"
#include <math.h>
static float clamp(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}
void herb_field_start(HerbField *f,int players){
 *f=(HerbField){0};f->count=players<1?1:players>MAX_PLAYERS?MAX_PLAYERS:players;
 for(int i=0;i<f->count;i++)f->players[i]=(HerbPlayer){.x=(i-(f->count-1)*.5f)*1.6f,.z=-1.4f};
}
HerbItemKind herb_item_kind(const HerbField *f,const FallingItem *o) {
 return f->grape_boost>0 && !o->bomb ? ITEM_LEAF : o->kind;
}

/* Resolve X and Z separately so players can slide along each other.
 * Every player proposes a move before contacts are checked. Reject only
 * movement into a contact and recheck any contact affected by a rejection. */
void resolve_player_contacts(const float before[MAX_PLAYERS],float next[MAX_PLAYERS],
                             const float other[MAX_PLAYERS],int active_mask,float diameter) {
 const float diameter_squared=diameter*diameter;
 bool changed;
 do {
  changed = false;
  for (int i=0;i<MAX_PLAYERS;i++) {
   if(!(active_mask&(1<<i)))continue;
   for (int j=i+1;j<MAX_PLAYERS;j++) {
    if(!(active_mask&(1<<j)))continue;
    float gap = before[j] - before[i], end_gap = next[j] - next[i];
    float side = other[j] - other[i];
    /* Crossing the other centre along this axis has minimum gap zero,
       even when the final position alone would appear clear. */
    float closest = gap * end_gap <= 0 ? 0 : fabsf(end_gap);
    if (closest >= fabsf(gap) || closest*closest + side*side >= diameter_squared)
     continue;
    if ((next[i] - before[i]) * gap > 0) {
     next[i] = before[i];
     changed = true;
    }
    if ((next[j] - before[j]) * gap < 0) {
     next[j] = before[j];
     changed = true;
    }
   }
  }
 } while (changed);
}

static void move_axis(HerbField *field, const float delta[MAX_PLAYERS], bool along_x) {
 float before[MAX_PLAYERS]={0},next[MAX_PLAYERS]={0},other[MAX_PLAYERS]={0};
 for(int i=0;i<field->count;i++){
  const HerbPlayer *p=&field->players[i];
  before[i]=along_x?p->x:p->z;
  other[i]=along_x?p->z:p->x;
  next[i]=clamp(before[i]+delta[i],-3.7f,3.7f);
 }
 resolve_player_contacts(before,next,other,(1<<field->count)-1,2*HERB_PLAYER_RADIUS);
 for (int i=0;i<field->count;i++) {
  HerbPlayer *player = &field->players[i];
  if (along_x) player->x = next[i];
  else player->z = next[i];
  player->moving |= next[i] != before[i];
 }
}

static void step(HerbField *f,const InputState in[MAX_PLAYERS],float dt){
 f->elapsed=fminf(HERB_DURATION,f->elapsed+dt);
 f->grape_boost=clamp(f->grape_boost-dt,0,HERB_BUFF_SECONDS);
 float move_x[MAX_PLAYERS]={0}, move_z[MAX_PLAYERS]={0};
 for(int i=0;i<f->count;i++){
  HerbPlayer *p=&f->players[i];float dx=(float)in[i].right-in[i].left,dz=(float)in[i].up-in[i].down;
  float length=sqrtf(dx*dx+dz*dz);
  p->moving=false;
  float speed=p->speed_boost>0?5.1f:3.4f;
  p->speed_boost=clamp(p->speed_boost-dt,0,HERB_BUFF_SECONDS);
  if(length>0){
   dx/=length;dz/=length;
   move_x[i]=dx*speed*dt;
   move_z[i]=dz*speed*dt;
   p->yaw=atan2f(-dx,-dz);
  }
  p->invulnerable=clamp(p->invulnerable-dt,0,HERB_BOMB_GRACE_MS/1000.0f);
 }
 move_axis(f,move_x,true);
 move_axis(f,move_z,false);
 /* One shared spawn list. Repeating positions are deterministic for reproducible tests. */
 int wanted=(int)(f->elapsed*HERB_DROPS_PER_SECOND);
 while(f->spawned<wanted){
  int n=f->spawned++,index=n%HERB_ITEMS;
  HerbItemKind kind=n%3==0?ITEM_LEAF:ITEM_APPLE;
  bool bomb=n%4==3;
  /* Keep the rare fruit spaced throughout the round as the other drops increase. */
  if(n%25==5 && f->mikan_spawned<5){kind=ITEM_MIKAN;bomb=false;f->mikan_spawned++;}
  if(n==60){kind=ITEM_GRAPES;bomb=false;f->grapes_spawned++;}
  f->items[index]=(FallingItem){.x=-3.3f+(float)((n*173+71)%661)/100,.z=-3.3f+(float)((n*257+319)%661)/100,.height=HERB_FALL_HEIGHT,.bomb=bomb,.kind=kind,.active=true,.id=n};
 }
 for(int i=0;i<HERB_ITEMS;i++){
  FallingItem *o=&f->items[i];if(!o->active)continue;
  if(o->height>0)o->height-=HERB_FALL_SPEED*dt;
  if(o->bomb){
   if(o->height>0)continue;
   o->height=0;o->fuse+=dt;
   if(o->fuse<HERB_BOMB_FUSE_MS/1000.0f)continue;
   for(int j=0;j<f->count;j++){
    HerbPlayer *p=&f->players[j];float dx=p->x-o->x,dz=p->z-o->z;
    if(dx*dx+dz*dz<=HERB_BOMB_RADIUS*HERB_BOMB_RADIUS && p->invulnerable<=0){p->score=p->score>3?p->score-3:0;p->invulnerable=HERB_BOMB_GRACE_MS/1000.0f;}
   }
   o->active=false;
  }else if(o->height<=0){o->active=false;
  }else if(o->height<=1.0f){
   int winner=-1;float nearest=.65f*.65f;
   /* Closest player wins. Exact ties rotate by item id, never duplicate awards. */
   for(int k=0;k<f->count;k++){int j=(o->id+k)%f->count;HerbPlayer *p=&f->players[j];float dx=p->x-o->x,dz=p->z-o->z,d=dx*dx+dz*dz;
    if(d<nearest){nearest=d;winner=j;}}
   if(winner>=0){
    HerbPlayer *p=&f->players[winner];
    switch(herb_item_kind(f,o)){
     case ITEM_APPLE:p->score++;break;
     case ITEM_LEAF:p->score+=5;break;
     case ITEM_MIKAN:p->speed_boost=HERB_BUFF_SECONDS;break;
     case ITEM_GRAPES:f->grape_boost=HERB_BUFF_SECONDS;break;
     default:break;
    }
    o->active=false;
   }
  }
 }
 if(f->elapsed>=HERB_DURATION){f->elapsed=HERB_DURATION;f->done=true;for(int i=0;i<f->count;i++)f->players[i].moving=false;}
}
void herb_field_update(HerbField *f,const InputState in[MAX_PLAYERS],float dt){
 if(f->done||!isfinite(dt)||dt<=0)return;
 dt=clamp(dt,0,.25f);
 while(dt>0&&!f->done){float part=dt>.02f?.02f:dt;step(f,in,part);dt-=part;}
}
