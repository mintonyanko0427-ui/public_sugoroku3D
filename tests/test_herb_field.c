#define SDL_MAIN_HANDLED
#include "herb_field.h"
#include "game.h"
#include "config.h"
#include "protocol.h"
#include "net.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){
 HerbField f;InputState inputs[MAX_PLAYERS]={0};herb_field_start(&f,4);
 f.players[0]=(HerbPlayer){.x=-.5f};
 f.players[1]=(HerbPlayer){.x=.5f};
 f.players[2]=(HerbPlayer){.x=-.5f,.z=1};
 f.players[3]=(HerbPlayer){.x=.5f,.z=1};
 f.items[0]=(FallingItem){.active=true,.height=.9f,.id=0};herb_field_update(&f,inputs,.01f);
 assert(f.players[0].score==1 && !f.items[0].active);for(int i=1;i<4;i++)assert(f.players[i].score==0);
 herb_field_update(&f,inputs,.01f);assert(f.players[0].score==1);
 f.items[1]=(FallingItem){.active=true,.height=.9f,.id=1};herb_field_update(&f,inputs,.01f);assert(f.players[1].score==1);
 for(int i=0;i<4;i++)f.players[i].score=10;
 f.items[2]=(FallingItem){.active=true,.z=.5f,.height=0,.fuse=1.999f,.bomb=true};herb_field_update(&f,inputs,.01f);
 for(int i=0;i<4;i++)assert(f.players[i].score==7 && f.players[i].invulnerable>0);
 f.items[3]=(FallingItem){.active=true,.z=.5f,.height=0,.fuse=1.999f,.bomb=true};herb_field_update(&f,inputs,.01f);assert(f.players[0].score==7);
 /* Two boosted players cannot swap through each other, even at full delta.
    They can still move along the contact and then separate. */
 herb_field_start(&f,2);
 f.players[0].speed_boost=f.players[1].speed_boost=5.0f;
 inputs[0].right=inputs[1].left=true;
 herb_field_update(&f,inputs,.25f);
 assert(f.players[1].x-f.players[0].x>=2*HERB_PLAYER_RADIUS);
 assert(f.players[0].x>-.8f && f.players[1].x<.8f);
 inputs[1]=(InputState){0};
 float at_contact=f.players[0].x;
 inputs[0].up=true;
 herb_field_update(&f,inputs,.25f);
 assert(f.players[0].z>f.players[1].z+.5f);
 assert(f.players[0].x>=at_contact);
 memset(inputs,0,sizeof inputs);
 herb_field_start(&f,1);float x=f.players[0].x,z=f.players[0].z;inputs[0]=(InputState){.up=true,.right=true};herb_field_update(&f,inputs,.1f);
 float dx=f.players[0].x-x,dz=f.players[0].z-z;assert(fabsf(sqrtf(dx*dx+dz*dz)-.34f)<.001f && f.players[0].moving);
 for(int i=0;i<1502;i++){herb_field_update(&f,inputs,.02f);}
 assert(f.done && f.elapsed==30 && f.spawned==150 && f.players[0].x<=3.7f && f.players[0].z<=3.7f);
 assert(f.mikan_spawned==5 && f.grapes_spawned==1);
 /* Item scores, personal speed and shared conversion. Disable spawns here. */
 herb_field_start(&f,2);f.spawned=100;memset(inputs,0,sizeof inputs);
 f.players[0].x=f.players[0].z=0;f.players[1].x=3;f.players[1].z=3;
 f.items[0]=(FallingItem){.active=true,.height=.8f,.kind=ITEM_LEAF};
 herb_field_update(&f,inputs,.01f);assert(f.players[0].score==5);
 f.items[0]=(FallingItem){.active=true,.height=.8f,.kind=ITEM_MIKAN};
 herb_field_update(&f,inputs,.01f);assert(f.players[0].speed_boost==5 && f.players[1].speed_boost==0);
 inputs[0].right=true;herb_field_update(&f,inputs,.1f);assert(fabsf(f.players[0].x-.51f)<.001f);inputs[0].right=false;
 f.items[0]=(FallingItem){.active=true,.height=.8f,.x=.51f,.kind=ITEM_GRAPES};
 herb_field_update(&f,inputs,.01f);assert(f.grape_boost==5);
 f.items[0]=(FallingItem){.active=true,.height=.8f,.x=3,.z=3,.kind=ITEM_APPLE};
 herb_field_update(&f,inputs,.01f);assert(f.players[1].score==5);
 for(int i=0;i<501;i++)herb_field_update(&f,inputs,.01f);
 assert(f.grape_boost==0 && f.players[0].speed_boost==0);
 /* Food disappears on contact even if a player stands at its landing point. */
 f.items[0]=(FallingItem){.active=true,.height=.01f,.x=.51f,.kind=ITEM_APPLE};
 herb_field_update(&f,inputs,.01f);assert(!f.items[0].active && f.players[0].score==5);
 /* Ground bomb waits two seconds, then affects only the yellow circle. */
 f.items[0]=(FallingItem){.active=true,.height=0,.bomb=true};
 f.players[0].x=.9f;f.players[0].z=0;f.players[0].score=10;
 f.players[1].x=1.9f;f.players[1].z=0;f.players[1].score=10;
 for(int i=0;i<199;i++)herb_field_update(&f,inputs,.01f);
 assert(f.items[0].active && f.players[0].score==10);
 for(int i=0;i<3;i++)herb_field_update(&f,inputs,.01f);
 assert(!f.items[0].active && f.players[0].score==7 && f.players[1].score==10);
 GameState g;game_reset(&g);g.scene.selected_player_count=4;int scores[]={3,9,9,1};game_rank_order(&g,scores);
 assert(g.turn.order[0]==1 && g.turn.order[1]==2 && g.turn.order[2]==0 && g.turn.order[3]==3);
 int tied[]={5,5,5,5};game_rank_order(&g,tied);assert(g.turn.order[0]==1 && g.turn.order[1]==2);

 unsigned char state[STATE_BYTES];protocol_state(state,&g,1,0,4);GameState client;game_reset(&client);int revision=0,seat=0,ready=0;assert(protocol_apply(state,sizeof state,&client,&revision,&seat,&ready));assert(client.turn.order[0]==1);
 net_put32(state+15*4,1);revision=0;assert(!protocol_apply(state,sizeof state,&client,&revision,&seat,&ready));
 MiniSession s={0},copy={0};s.kind=MINI_HERBS;s.phase=LAN_MINI_PLAY;herb_field_start(&s.field,4);s.field.items[0]=(FallingItem){.x=1,.z=2,.height=3,.active=true,.bomb=true,.id=8};
 s.field.grape_boost=4.5f;s.field.mikan_spawned=5;s.field.grapes_spawned=1;
 s.field.players[0].speed_boost=3.5f;s.field.players[0].score=125;s.rounds[0].score=125;
 s.field.items[1]=(FallingItem){.active=true,.kind=ITEM_MIKAN,.height=3};
 s.field.items[0].fuse=1.25f;
 unsigned char packet[MINI_STATE_BYTES];protocol_mini_encode(packet,&s,4,2);assert(protocol_mini_decode(packet,sizeof packet,&copy,4,2));assert(copy.field.count==4 && copy.field.items[0].bomb && copy.field.items[0].height==3);
 assert(copy.field.grape_boost==4.5f && copy.field.players[0].speed_boost==3.5f && copy.field.players[0].score==125 && copy.field.items[1].kind==ITEM_MIKAN && copy.field.items[0].fuse==1.25f);
 int boost_offset=4*(MINI_SHARED_OFFSET+MINI_HERB_BOOST_AT);
 net_put32(packet+boost_offset,5001);assert(!protocol_mini_decode(packet,sizeof packet,&copy,4,2));net_put32(packet+boost_offset,4500);
 net_put32(packet+4*(MINI_SHARED_OFFSET+MINI_HERB_ITEMS_AT+2),9000);assert(!protocol_mini_decode(packet,sizeof packet,&copy,4,2));
 puts("Shared herb exclusivity, rotating ties, bombs, normalized movement, timeout, ranked turns and packet validation passed.");
}
