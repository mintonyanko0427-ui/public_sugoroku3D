#include "lobby.h"
#include "drawing.h"
#include "render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct HostnameJoin {
 SDL_atomic_t references,done;
 Network connection;
 bool success;
 int port;
 char address[256];
};

static void release_join(HostnameJoin *join){
 if(SDL_AtomicDecRef(&join->references)){
  if(join->success)network_close(&join->connection);
  free(join);
 }
}

static int resolve_and_connect(void *data){
 HostnameJoin *join=data;
 join->success=network_open(&join->connection,join->address,1,join->port);
 SDL_AtomicSet(&join->done,1);
 release_join(join);
 return 0;
}

/* Command-line hosts may require DNS. The task owns its socket even when
 * the player leaves the screen before DNS has returned. */
void lobby_join_hostname(Lobby *l,const char *address,int port){
 l->page=1;
 if(SDL_strlcpy(l->address,address,sizeof l->address)>=sizeof l->address){
  snprintf(l->error,sizeof l->error,"サーバー名が長すぎます。");
  return;
 }
 HostnameJoin *join=calloc(1,sizeof *join);
 if(join){
  SDL_AtomicSet(&join->references,2);
  join->port=port;
  SDL_strlcpy(join->address,address,sizeof join->address);
  SDL_Thread *thread=SDL_CreateThread(resolve_and_connect,"LAN hostname",join);
  if(thread){l->hostname_join=join;SDL_DetachThread(thread);return;}
  free(join);
 }
 snprintf(l->error,sizeof l->error,"接続を開始できませんでした。");
}

void lobby_cancel_join(Lobby *l,Network *lan){
 if(l->pending_ipv4){network_close(lan);l->pending_ipv4=false;}
 if(l->hostname_join){release_join(l->hostname_join);l->hostname_join=NULL;}
}

static int poll_join(Lobby *l,Network *lan,uint32_t now){
 if(l->hostname_join){
  HostnameJoin *join=l->hostname_join;
  if(!SDL_AtomicGet(&join->done))return 0;
  int result=join->success?1:-1;
  if(join->success){*lan=join->connection;join->success=false;}
  release_join(join);
  l->hostname_join=NULL;
  return result;
 }
 int result=network_poll_join(lan,now);
 if(result)l->pending_ipv4=false;
 return result;
}

/* A focused button uses the same enlarged rectangle for rendering and input. */
static SDL_Rect lobby_button_bounds(int page,int choice,bool selected){
 SDL_Rect bounds;
 switch(page){
 case 0: bounds=(SDL_Rect){0,96+178*choice,494,130};break;
 case 3: bounds=(SDL_Rect){0,112+154*choice,374,98};break;
 case 4: bounds=(SDL_Rect){0,166+96*choice,370,86};break;
 default: return (SDL_Rect){WINDOW_WIDTH/2-174,316,348,76};
 }
 if(selected){
  int extra_w=bounds.w/30;
  int extra_h=bounds.h/30;
  bounds.w+=2*extra_w;
  bounds.h+=2*extra_h;
  bounds.y-=extra_h;
 }
 bounds.x=(WINDOW_WIDTH-bounds.w)/2;
 return bounds;
}

static bool lobby_hit(InputState input,SDL_Rect bounds){
 SDL_Point pointer={input.mouse_x,input.mouse_y};
 return SDL_PointInRect(&pointer,&bounds);
}

int lobby_update(Lobby *l,Network *lan,GameState *game,bool *online,int port,InputState input,uint32_t now){
 if(l->pending_ipv4 || l->hostname_join){
  if(input.back || input.erase){
   lobby_cancel_join(l,lan);
   SDL_StartTextInput();
   return 0;
  }
  int result=poll_join(l,lan,now);
  if(result>0){*online=true;l->page=2;SDL_StopTextInput();}
  else if(result<0){
   snprintf(l->error,sizeof l->error,"接続できません。IPアドレスと部屋の状態を確認してください。");
   SDL_StartTextInput();
  }
  return 0;
 }
 if(l->page==1){
  size_t n=strlen(l->address);if(input.erase&&n)l->address[--n]=0;
  for(const char *p=input.text;*p&&n+1<sizeof l->address;p++)if((*p>='0'&&*p<='9')||*p=='.'){l->address[n++]=*p;l->address[n]=0;}
  if(input.erase)input.back=false;
 }
 if(input.back){
  if(*online){network_close(lan);*online=false;}SDL_StopTextInput();
  if(l->page==3)return -1;
  l->page=l->page==0?3:0;l->selection=0;l->error[0]=0;
  l->previous_up=input.up;l->previous_down=input.down;return 0;
 }
 if(l->page==0 || l->page==3 || l->page==4){
  int count=l->page==4?3:2;
  if(input.up&&!l->previous_up)l->selection=(l->selection+count-1)%count;
  if(input.down&&!l->previous_down)l->selection=(l->selection+1)%count;
  l->previous_up=input.up;l->previous_down=input.down;
  if(input.mouse_moved || input.clicked){
   for(int i=0;i<count;i++){
    if(lobby_hit(input,lobby_button_bounds(l->page,i,i==l->selection))){
     l->selection=i;
     input.confirm|=input.clicked;
     break;
    }
   }
  }
  if(input.confirm){
   l->error[0]=0;
   if(l->page==3){if(l->selection==0)return 2;l->page=0;l->selection=0;}
   else if(l->page==4){
    if(network_room_count(lan,port,l->selection+2)){*online=true;l->page=2;network_local_addresses(l->ips,sizeof l->ips);}
    else snprintf(l->error,sizeof l->error,"部屋を作れません。ポート %d が使用中か確認してください。",port);
   }else if(l->selection==0){l->page=4;l->selection=0;}
   else{l->page=1;SDL_StartTextInput();}
  }
 }else if(l->page==1){
  if(input.clicked)input.confirm|=lobby_hit(input,lobby_button_bounds(l->page,0,true));
  if(input.confirm&&l->address[0]){
   l->error[0]=0;
   l->pending_ipv4=network_begin_join(lan,l->address,port,now);
   if(!l->pending_ipv4)snprintf(l->error,sizeof l->error,"接続できません。IPアドレスを確認してください。");
  }
 }else if(l->page==2 && *online){
  if(!network_tick(lan,game,false,now)){
   if(lan->error[0])SDL_Log("LAN: %s",lan->error);
   snprintf(l->error,sizeof l->error,"部屋との通信が切れました。全員が同じ版か確認してください。");
   network_close(lan);*online=false;l->page=0;return 0;
  }
  if(lan->host){
   if(input.clicked)input.confirm|=lobby_hit(input,lobby_button_bounds(l->page,0,true));
   if(input.confirm)network_start_room(lan,game);
  }
  if(lan->started && lan->ready==lan->total && lan->ready>=2)return 1;
 }
 return 0;
}
static void lobby_button(const Lobby *l,const TitleScreen *title,SDL_Renderer *r,
                         int choice,const char *text,bool selected,int scale){
 SDL_Rect bounds=lobby_button_bounds(l->page,choice,selected);
 if(l->page==0)title_draw_room_button(title,r,bounds,selected);
 else title_draw_menu_button(title,r,bounds);
 label_centered(r,WINDOW_WIDTH/2,bounds.y+bounds.h/2-4*scale,text,scale,0x131915);
}

static void lobby_waiting(const Lobby *l,const Network *lan,const TitleScreen *title,SDL_Renderer *r){
 const int cx=WINDOW_WIDTH/2;
 char text[320];
 label_centered(r,cx,50,lan->host?"へやをつくる":"へやにはいる",6,white);
 panel(r,100,119,680,54,12,0x244233);
 snprintf(text,sizeof text,"IP: %s",lan->host?l->ips:l->address);
 label_centered(r,cx,135,text,3,white);
 snprintf(text,sizeof text,"参加人数  %d / %d",lan->ready,lan->total);
 label_centered(r,cx,208,text,5,white);
 for(int i=0;i<lan->total;i++){
  int x=cx-46*lan->total+i*92+14;
  if(i<lan->ready)player_badge(r,x,265,i,false);
  else{
   panel(r,x,265,64,28,7,ink);
   label_centered(r,x+32,272,"待機中",2,white);
  }
 }
 if(lan->host){
  bool can_start=lan->ready>=2 && (!lan->required_players || lan->ready==lan->required_players);
  if(can_start)lobby_button(l,title,r,0,"ゲームスタート",true,5);
  else label_centered(r,cx,342,"参加者をまっています",3,white);
 }else label_centered(r,cx,342,"ホストのスタートをまっています",3,white);
}

void lobby_draw(const Lobby *l,const Network *lan,const TitleScreen *title,SDL_Renderer *r){
 const int cx=WINDOW_WIDTH/2;
 title_draw_menu_background(title,r);
 switch(l->page){
 case 0:
  lobby_button(l,title,r,0,"へやをつくる",l->selection==0,8);
  lobby_button(l,title,r,1,"へやにはいる",l->selection==1,8);
  break;
 case 3:
  lobby_button(l,title,r,0,"ひとりであそぶ",l->selection==0,6);
  lobby_button(l,title,r,1,"みんなであそぶ",l->selection==1,6);
  break;
 case 4:{
  static const char *const counts[]={"2","3","4"};
  label_centered(r,cx,47,"プレイ人数",9,white);
  label_centered(r,cx,119,"自分をふくめた人数",3,white);
  for(int i=0;i<3;i++)lobby_button(l,title,r,i,counts[i],l->selection==i,9);
  break;
 }
 case 1:{
  bool joining=l->pending_ipv4 || l->hostname_join;
  label_centered(r,cx,83,"IPアドレスを入力",7,white);
  label_centered(r,cx,150,"部屋を作った人のIPアドレス",3,white);
  panel(r,166,207,548,68,13,0x436654);
  panel(r,170,211,540,60,10,0xf9fbf6);
  label_centered(r,cx,222,l->address[0]?l->address:"0.0.0.0",5,
                 l->address[0]?ink:0x799084);
  lobby_button(l,title,r,0,joining?"接続中...":"せつぞく",true,5);
  break;
 }
 default:
  lobby_waiting(l,lan,title,r);
  break;
 }
 if(l->error[0]){
  panel(r,115,10,650,33,8,0x4d2530);
  label_centered(r,cx,19,l->error,2,0xffe6b0);
 }
 panel(r,24,445,103,26,8,0x243c2e);
 label_centered(r,75,451,"B  戻る",2,white);
 SDL_RenderPresent(r);
}
