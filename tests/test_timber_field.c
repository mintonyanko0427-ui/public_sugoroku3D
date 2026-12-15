#include "timber_field.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){
 TimberField f;InputState input[MAX_PLAYERS]={0};timber_start(&f,4,123);
 for(int i=0;i<4;i++)assert(f.players[i].target==f.players[0].target);
 f.players[0].gauge=.999f;float old=f.players[0].speed;
 timber_update(&f,input,.02f);assert(f.players[0].direction==-1&&f.players[0].speed!=old);
 for(int j=0;j<22;j++){timber_update(&f,input,.02f);for(int i=0;i<4;i++)assert(f.players[i].gauge>=0&&f.players[i].gauge<=1&&f.players[i].speed>=.65f&&f.players[i].speed<=1.8001f);}
 for(int swing=0;swing<5;swing++){
  for(int i=0;i<4;i++){f.players[i].gauge=f.players[i].target;input[i].confirm=true;}
  timber_update(&f,input,.01f);
  for(int i=0;i<4;i++)assert(f.players[i].swings==swing+1&&f.players[i].last_score==100&&
    f.players[i].swing_scores[swing]==100&&f.players[i].busy);
  for(int j=0;j<219;j++)timber_update(&f,input,.01f);
  assert(f.players[0].busy);
  for(int j=0;j<2;j++)timber_update(&f,input,.01f);
  for(int i=0;i<4;i++)assert(!f.players[i].busy&&f.players[i].swings==swing+1);
  if(swing<4){assert(f.phase==TIMBER_ACTIVE);memset(input,0,sizeof input);timber_update(&f,input,.01f);}
 }
 assert(f.phase==TIMBER_FALL);for(int i=0;i<4;i++)assert(f.players[i].score==500);
 for(int j=0;j<260;j++)timber_update(&f,input,.01f);
 assert(f.phase==TIMBER_DONE);
 int words[TIMBER_WORDS];timber_encode(words,&f);TimberField decoded={0};assert(timber_decode(words,&decoded,4));assert(decoded.players[3].score==500&&decoded.phase==TIMBER_DONE);
 for(int i=0;i<TIMBER_SWINGS;i++)assert(decoded.players[3].swing_scores[i]==100);
 words[TIMBER_HEADER_WORDS+9]=99;assert(!timber_decode(words,&decoded,4));words[TIMBER_HEADER_WORDS+9]=100;
 TimberField before=decoded;words[TIMBER_HEADER_WORDS+6]=501;assert(!timber_decode(words,&decoded,4));assert(!memcmp(&before,&decoded,sizeof before));
 timber_start(&f,2,234);f.players[0].swings=5;f.players[1].swings=4;timber_update(&f,input,.01f);assert(f.phase==TIMBER_ACTIVE);
 timber_start(&f,1,123);f.players[0].gauge=0;f.players[0].target=.9f;input[0].confirm=true;timber_update(&f,input,.01f);assert(f.players[0].swings==1&&f.players[0].swing_scores[0]==0);
 timber_start(&f,4,123);memset(input,0,sizeof input);
 for(int i=0;i<299;i++)timber_update(&f,input,.1f);
 assert(f.phase==TIMBER_ACTIVE);
 input[0].confirm=true;timber_update(&f,input,.1f);
 assert(f.phase==TIMBER_FALL&&f.elapsed==TIMBER_LIMIT_SECONDS&&f.players[0].swings==0);
 puts("PASS: five swings, exact/zero scores, random bounce speeds, hold/animation lock, all-player barrier, falling and validated snapshots.");return 0;
}
