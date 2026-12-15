#include "network.h"
#include "game.h"
#include "protocol.h"
#include <assert.h>
#include <stdio.h>
static Network host,c[3];static GameState g,cg[3];static unsigned now;
static void pump(int count,int ticks){for(int t=0;t<ticks;t++){now+=20;assert(network_tick(&host,&g,false,now));for(int i=0;i<count;i++)assert(network_tick(&c[i],&cg[i],false,now));}}
int main(void){
 game_reset(&g);assert(network_room(&host,28871));
 /* A legacy client is rejected without killing the room. */
 Socket raw=net_connect("127.0.0.1",28871);assert(raw!=BAD_SOCKET);Connection bad;net_connection(&bad,raw);assert(net_queue(&bad,MSG_PLAYER_READY,NULL,0));assert(net_flush(&bad));pump(0,20);assert(host.ready==1&&!host.started);net_close(raw);
 for(int i=0;i<3;i++){game_reset(&cg[i]);assert(network_open(&c[i],"127.0.0.1",1,28871));pump(i+1,30);assert(host.ready==i+2);assert(!host.started);}
 assert(!g.turn.turn_number);network_close(&c[2]);pump(2,30);assert(host.ready==3&&!host.started);
 assert(network_start_room(&host,&g));pump(2,40);
 assert(host.total==3&&host.started);for(int i=0;i<2;i++){assert(c[i].total==3&&c[i].started&&c[i].seat==i+1);}
 /* Backpressure must wait, not reject a healthy session. */
 host.mini.phase=LAN_MINI_READY;host.mini.epoch++;
 for(int t=0;t<3000;t++){now+=50;assert(network_tick(&host,&g,false,now));}
 pump(2,300);
 for(int i=0;i<2;i++)assert(c[i].mini.phase==LAN_MINI_READY);
 network_close(&c[0]);network_close(&c[1]);network_close(&host);
 for(int count=2;count<=4;count++){
  game_reset(&g);assert(network_room_count(&host,28871,count));assert(host.total==count);
  for(int i=0;i<count-1;i++){
   assert(!network_start_room(&host,&g));game_reset(&cg[i]);assert(network_open(&c[i],"127.0.0.1",1,28871));pump(i+1,30);
  }
  assert(network_start_room(&host,&g));pump(count-1,30);
  for(int i=0;i<count-1;i++){assert(c[i].total==count&&c[i].started);network_close(&c[i]);}network_close(&host);
 }
 puts("Room: old-version rejection, staggered joining, waiting disconnect, explicit host start and slow receiving passed.");
}
