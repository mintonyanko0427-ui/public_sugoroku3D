#include "rope_field.h"
#include "protocol.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void advance(RopeField *f,float seconds){InputState in[MAX_PLAYERS]={0};for(int i=0;i<(int)lroundf(seconds*100);i++)rope_field_update(f,in,.01f);}
int main(void){
 RopeField f;rope_field_start(&f,4,451,false);f.shape=0;
 assert(f.players[0].z>0);
 for(int i=1;i<4;i++)assert(f.players[i].z<0);
 assert(fabsf(rope_fraction(&f,.45f)-.45f)<.0001f);
 for(int shape=0;shape<5;shape++){f.shape=shape;f.target=45;float t=rope_target_position(&f);assert(fabsf(rope_fraction(&f,t)-.45f)<.0001f);}
 f.shape=4;assert(fabsf(rope_fraction(&f,.25f)-.25f)>.001f);
 f.shape=0;f.target=45;RopePoint q=rope_point(&f,.45f);f.players[0]=(RopePlayer){.x=q.x,.z=q.z+.8f};
 float position;assert(rope_aim(&f,0,&position)&&fabsf(position-.45f)<.001f);
 f.players[0].yaw=3.14159265f;assert(!rope_aim(&f,0,&position));f.players[0].yaw=0;
 InputState in[MAX_PLAYERS]={0};in[1].confirm=true;rope_field_update(&f,in,.01f);assert(f.phase==ROPE_PLAY);
 in[0].confirm=true;rope_field_update(&f,in,.01f);assert(f.phase==ROPE_WAIT&&f.selected&&f.scores[0]==100);
 advance(&f,ROPE_WAIT_SECONDS-.02f);assert(f.phase==ROPE_WAIT);advance(&f,.04f);assert(f.phase==ROPE_ANSWER);
 int old_target=f.target,old_shape=f.shape;advance(&f,ROPE_ANSWER_SECONDS-.06f);assert(f.phase==ROPE_ANSWER);advance(&f,.08f);assert(f.phase==ROPE_COUNTDOWN&&f.active==1&&f.target!=old_target&&f.shape!=old_shape);
 assert(f.players[1].z>0 && f.players[0].z<0 && f.players[2].z<0 && f.players[3].z<0);
 advance(&f,.85f);assert(f.phase==ROPE_COUNTDOWN);advance(&f,.16f);assert(f.phase==ROPE_PLAY);
 advance(&f,4.9f);assert(f.phase==ROPE_PLAY);advance(&f,.12f);assert(f.phase==ROPE_WAIT&&!f.selected&&f.scores[1]==0);
 rope_field_start(&f,4,451,false);
 advance(&f,29.9f);assert(f.phase==ROPE_ANSWER&&f.active==3);
 advance(&f,.12f);assert(f.phase==ROPE_DONE);
 rope_field_start(&f,1,19,false);f.shape=0;f.players[0].z=.5f;memset(in,0,sizeof in);in[0].down=true;
 for(int i=0;i<100;i++){rope_field_update(&f,in,.01f);}assert(f.players[0].z>=.229f);assert(rope_point(&f,.5f).z==0);
 f.players[0].x=6;
 for(int i=0;i<100;i++)rope_field_update(&f,in,.01f);
 assert(f.players[0].z>=.229f);
 int w[ROPE_WORDS];RopeField copy;rope_encode(w,&f);assert(rope_decode(w,&copy,1));assert(copy.shape==f.shape&&copy.target==f.target);
 w[2]=6;assert(!rope_decode(w,&copy,1));
 MiniSession s={0},decoded={0};s.kind=MINI_ROPE;s.phase=LAN_MINI_PLAY;s.rope=f;unsigned char packet[MINI_STATE_BYTES];protocol_mini_encode(packet,&s,1,0);assert(protocol_mini_decode(packet,sizeof packet,&decoded,1,0));assert(decoded.rope.target==f.target);
 puts("Rope: arc length, facing ray, score, five-second turns, 30-second four-player round, collision and packets passed.");
}

