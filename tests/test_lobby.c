#define SDL_MAIN_HANDLED
#include "lobby.h"
#include "game.h"
#include <assert.h>
#include <stdio.h>

static void test_settings(void){
 SDL_Window *window=SDL_CreateWindow("settings",0,0,880,480,SDL_WINDOW_HIDDEN);
 assert(window);
 TitleScreen title={.selection=1,.volume={100,100}};
 InputState enter={.confirm=true},down={.down=true},left={.left=true};
 assert(!title_update(&title,window,enter) && title.settings);
 title_update(&title,window,enter);
 assert(title.fullscreen);
 title_update(&title,window,(InputState){.clicked=true,.mouse_x=700,.mouse_y=120});
 assert(!title.fullscreen);
 title_update(&title,window,down);
 title_update(&title,window,left);
 assert(title.volume[TITLE_BGM]==95 && title.volume[TITLE_SE]==100);
 title_update(&title,window,enter);
 assert(!title.volume[TITLE_BGM]);
 title_update(&title,window,enter);
 assert(title.volume[TITLE_BGM]==95);
 title_update(&title,window,down);
 title_update(&title,window,(InputState){.clicked=true,.mouse_x=500,.mouse_y=296});
 assert(title.volume[TITLE_SE]==50 && title.volume[TITLE_BGM]==95);
 title_update(&title,window,(InputState){.clicked=true,.mouse_x=350,.mouse_y=296});
 title_update(&title,window,left);
 assert(!title.volume[TITLE_SE]);
 title_update(&title,window,(InputState){.right=true});
 assert(title.volume[TITLE_SE]==5);
 title_update(&title,window,(InputState){.clicked=true,.mouse_x=420,.mouse_y=380});
 assert(!title.settings);
 assert(!title_update(&title,window,enter) && title.settings);
 assert(title.volume[TITLE_SE]==5 && title.volume[TITLE_BGM]==95);
 title_update(&title,window,(InputState){.back=true});
 assert(!title.settings);
 SDL_DestroyWindow(window);
}

int main(void){
 SDL_SetMainReady(); SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_VIDEO));
 test_settings();
 static Network host,client;GameState hg,cg;game_reset(&hg);game_reset(&cg);Lobby h={.page=3},c={0};bool ho=false,co=false;
 InputState enter={.confirm=true},none={0};
 assert(lobby_update(&h,&host,&hg,&ho,28872,enter,0)==2);assert(!ho);
 h.selection=1;assert(!lobby_update(&h,&host,&hg,&ho,28872,enter,0));assert(h.page==0);
 assert(!lobby_update(&h,&host,&hg,&ho,28872,enter,0));assert(h.page==4);
 assert(!lobby_update(&h,&host,&hg,&ho,28872,enter,0));assert(ho&&h.page==2&&!host.started&&host.total==2);
 assert(!network_start_room(&host,&hg));
 c.selection=1;assert(!lobby_update(&c,&client,&cg,&co,28872,enter,0));assert(c.page==1);
 InputState text={0};SDL_strlcpy(text.text,"127.0.0.1",sizeof text.text);lobby_update(&c,&client,&cg,&co,28872,text,0);
 assert(!lobby_update(&c,&client,&cg,&co,28872,enter,0));
 assert(c.pending_ipv4&&!co&&c.page==1);
 for(int i=0;i<100;i++){assert(!lobby_update(&h,&host,&hg,&ho,28872,none,i));assert(!lobby_update(&c,&client,&cg,&co,28872,none,i));SDL_Delay(1);}
 assert(host.ready==2&&!host.started);assert(lobby_update(&h,&host,&hg,&ho,28872,enter,101)==1);
 int result=0;for(int i=0;i<100&&!result;i++){assert(network_tick(&host,&hg,false,102+i));result=lobby_update(&c,&client,&cg,&co,28872,none,102+i);SDL_Delay(1);}assert(result==1&&client.total==2);
 network_close(&client);network_close(&host);co=false;c.page=1;
 assert(!lobby_update(&c,&client,&cg,&co,28872,enter,300));
 for(int i=0;i<100 && c.pending_ipv4;i++){
  assert(!lobby_update(&c,&client,&cg,&co,28872,none,5300+i));
  SDL_Delay(1);
 }
 assert(!c.pending_ipv4&&!co&&c.page==1&&c.error[0]);
 assert(network_room_count(&host,28872,2));
 assert(!lobby_update(&c,&client,&cg,&co,28872,enter,5500));assert(c.pending_ipv4);
 assert(!lobby_update(&c,&client,&cg,&co,28872,(InputState){.back=true},5501));
 assert(!c.pending_ipv4&&!co&&c.page==1);
 network_close(&host);SDL_Quit();
 puts("Lobby: create, asynchronous join, host start, refused connection and cancel passed.");
 return 0;
}
