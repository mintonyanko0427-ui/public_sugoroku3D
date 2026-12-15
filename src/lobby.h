#ifndef LOBBY_H
#define LOBBY_H
#include "title.h"
#include "network.h"
typedef struct HostnameJoin HostnameJoin;
typedef struct {
 int page,selection;
 bool previous_up,previous_down,pending_ipv4;
 HostnameJoin *hostname_join;
 char address[256],ips[256],error[192];
} Lobby;
/* Pages: 0 room choice, 1 IP, 2 waiting, 3 solo/group, 4 capacity.
 * Results: 1 online setup, 2 solo setup, -1 title, 0 stay. */
int lobby_update(Lobby *l,Network *lan,GameState *game,bool *online,int port,InputState input,uint32_t now);
void lobby_draw(const Lobby *l,const Network *lan,const TitleScreen *title,SDL_Renderer *renderer);
void lobby_join_hostname(Lobby *l,const char *address,int port);
void lobby_cancel_join(Lobby *l,Network *lan);
#endif
