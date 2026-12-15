#ifndef SUGOROKU_NETWORK_H
#define SUGOROKU_NETWORK_H
#include "game_types.h"
#include "mini_session.h"
#include "net.h"
typedef struct {
  MiniSession mini, previous_mini;
  uint32_t mini_sent,mini_received,previous_mini_received,mini_sequence;
  uint32_t defense_snapshot_at;
  uint32_t join_started;
  Socket listener;
  Connection peers[MAX_PLAYERS];
  NetworkState members;
  int seat, total, participants, ready, revision, required_players;
  bool host, manual_start, started, joining, fill_npcs, board_round_pending;
  int sent_revision[MAX_PLAYERS], sent_mini_epoch[MAX_PLAYERS];
  int shop_open_revision, shop_action_revision[MAX_PLAYERS];
  char error[192];
  int first_remote_seat;
} Network;
bool network_open(Network *lan, const char *address, int total, int port);
bool network_begin_join(Network *lan,const char *address,int port,uint32_t now);
int network_poll_join(Network *lan,uint32_t now);
bool network_server(Network *lan, int total, int port);
bool network_tick(Network *lan, GameState *game, bool confirm, uint32_t now);
bool network_mini_command(Network *lan, MiniCommand command, int value,
                          uint32_t now);
bool network_room(Network *lan,int port);
bool network_room_count(Network *lan,int port,int players);
bool network_start_room(Network *lan,GameState *game);
void network_local_addresses(char *text,size_t size);
void network_close(Network *lan);
bool network_prepare_dice(Network *lan,GameState *game);
bool network_roll_dice(Network *lan,GameState *game,int extra,uint32_t now);
bool network_inventory_action(Network *lan,GameState *game,ShopAction action,ShopItem item);
bool network_select_job(Network *lan,GameState *game,JobKind job);
bool network_select_named_job(Network *lan,GameState *game,JobKind job,const char *name);
bool network_start_jobs(Network *lan,GameState *game);
bool network_defense_input(Network *lan,GameState *game,int flags,uint32_t now);
#endif

