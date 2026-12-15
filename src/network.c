#include "network.h"
#include "game.h"
#include "protocol.h"
#include "battle.h"
#include "inventory.h"
#include <string.h>
#include <stdio.h>

void network_close(Network *lan) {
  net_close(lan->listener);
  lan->listener=BAD_SOCKET;
  for (int i = 0; i < MAX_PLAYERS; i++){
    net_close(lan->peers[i].fd);
    lan->peers[i].fd=BAD_SOCKET;
  }
  lan->joining=false;
  net_cleanup();
}

static bool network_init(Network *lan,int total,bool host) {
  memset(lan, 0, sizeof *lan);
  lan->listener = BAD_SOCKET;
  for (int i = 0; i < MAX_PLAYERS; i++)
    lan->peers[i].fd = BAD_SOCKET;
  if (!net_init())
    return false;
  lan->host = host;
  lan->started=true;
  lan->total = total;
  lan->participants=total;
  return true;
}

static bool client_hello(Network *lan,Socket fd){
  net_connection(&lan->peers[0],fd);
  unsigned char hello[12];
  net_put32(hello,PROTOCOL_VERSION);
  net_put32(hello+4,STATE_BYTES);
  net_put32(hello+8,MINI_STATE_BYTES);
  return net_queue(&lan->peers[0], MSG_PLAYER_READY, hello, sizeof hello);
}

bool network_begin_join(Network *lan,const char *address,int port,uint32_t now) {
  if(!network_init(lan,1,false))return false;
  Socket fd=net_connect_begin(address,port);
  if(fd==BAD_SOCKET){network_close(lan);return false;}
  lan->peers[0].fd=fd;
  lan->joining=true;
  lan->join_started=now;
  return true;
}

int network_poll_join(Network *lan,uint32_t now) {
  if(!lan->joining)return -1;
  int result=net_connect_poll(lan->peers[0].fd);
  if(result==0 && now-lan->join_started<5000)return 0;
  if(result==1 && client_hello(lan,lan->peers[0].fd)){
    lan->joining=false;
    return 1;
  }
  network_close(lan);
  return -1;
}

// NULL address starts a host; peer slot 0 on clients is their link to the host.
bool network_open(Network *lan, const char *address, int total, int port) {
  if(!network_init(lan,total,address==NULL))return false;
  if (lan->host && total >= 2 && total <= MAX_PLAYERS) {
    lan->listener = net_listen(NULL, port);
    if (lan->listener != BAD_SOCKET) {
      lan->members.connected[0] = lan->members.ready[0] = true;
      lan->first_remote_seat = 1;
      lan->ready = 1;
      lan->revision = 1;
      return true;
    }
  } else if (!lan->host) {
    Socket fd = net_connect(address, port);
    if (fd != BAD_SOCKET && client_hello(lan,fd))return true;
  }
  network_close(lan);
  return false;
}

// The dedicated server has no local seat. All players enter through accept().
bool network_server(Network *lan, int total, int port) {
  if (!network_open(lan, NULL, total, port))
    return false;
  lan->members.connected[0] = lan->members.ready[0] = false;
  lan->ready = lan->first_remote_seat = 0;
  return true;
}

static bool room_ready(const Network *lan){
  return lan->started && lan->ready==lan->total && lan->ready>=2;
}

static bool board_ready(const Network *lan,const GameState *game){
  return room_ready(lan) && game->jobs_started &&
         lan->mini.from_board && lan->mini.phase==LAN_MINI_OFF;
}
static int shop_visit(const GameState *game){
  return game->turn.turn_number*BOARD_TILE_COUNT+game->map.vehicle_position;
}
static bool current_shop_action(const Network *lan,const GameState *game,int seat,
                                ShopAction action,int revision,int visit){
  // A purchase is unique per displayed snapshot. Leaving on that same snapshot
  // is safe: inventory_action clears the seat's pending bit exactly once.
  return game->turn.phase==PHASE_SHOP && visit==shop_visit(game) &&
         revision>=lan->shop_open_revision && revision<=lan->sent_revision[seat] &&
         (revision>lan->shop_action_revision[seat] ||
          (action==SHOP_LEAVE && revision==lan->shop_action_revision[seat]));
}
static bool allowed(const Network *lan, const GameState *game, int seat) {
  if(!board_ready(lan,game))return false;
  if (game->game_over)
    return seat == lan->members.host_player_id;
  return game_can_roll(game,seat);
}

static int roll_request_stamp(const Network *lan,const GameState *game){
  return game->game_over ? -lan->revision-1 : game->turn.roll_round;
}

static void accept_roll_request(Network *lan,GameState *game,int seat,int stamp,uint32_t now){
  if(!allowed(lan,game,seat) || stamp!=roll_request_stamp(lan,game))return;
  if(game->game_over)game_confirm(game,now);
  else if(!game_roll_choice(game,seat,0,now))return;
  lan->revision++;
}

static void choose_job(Network *lan,GameState *game,int seat,int job,const char *name) {
  if(room_ready(lan) && game_confirm_job(game,seat,(JobKind)job,name))lan->revision++;
}

static void start_jobs(Network *lan,GameState *game,int seat){
  if(room_ready(lan) && seat==lan->members.host_player_id && game_start_jobs(game))
      lan->revision++;
}

bool network_select_named_job(Network *lan,GameState *game,JobKind job,const char *name) {
  if(!room_ready(lan) || job<JOB_HERO || job>=JOB_COUNT)return true;
  if(lan->host){choose_job(lan,game,lan->seat,job,name);return true;}
  unsigned char data[4+PLAYER_NAME_BYTES];
  net_put32(data,job);
  game_copy_player_name((char *)data+4,name);
  return net_queue(&lan->peers[0],MSG_PLAYER_JOB,data,sizeof data);
}

bool network_select_job(Network *lan,GameState *game,JobKind job) {
  return network_select_named_job(lan,game,job,"");
}

bool network_start_jobs(Network *lan,GameState *game){
  if(!room_ready(lan) || lan->seat!=0 || game->jobs_started)return true;
  if(lan->host){start_jobs(lan,game,lan->seat);return true;}
  return net_queue(&lan->peers[0],MSG_START_JOBS,NULL,0);
}

static bool drop_peer(Network *lan,int seat,const char *reason){
 snprintf(lan->error,sizeof lan->error,"P%d: %s",seat+1,reason);
 fprintf(stderr,"%s\n",lan->error);
 bool abort=lan->members.ready[seat] && lan->started && lan->ready==lan->total;
 if(lan->members.ready[seat])lan->ready--;
 net_close(lan->peers[seat].fd);net_connection(&lan->peers[seat],BAD_SOCKET);
 lan->members.ready[seat]=lan->members.connected[seat]=false;lan->sent_revision[seat]=0;lan->revision++;
 return !abort;
}
static bool host_tick(Network *lan, GameState *game, bool confirm,
                      uint32_t now) {
  int before = lan->revision;
  if(lan->fill_npcs && lan->started){
    if(game->human_players!=lan->total)game_add_npcs(game,lan->total);
  }else game->scene.selected_player_count=lan->total;
  lan->participants=game->scene.selected_player_count;
  lan->mini.human_players=lan->total;
  // Selecting jobs, choosing a mode and playing a standalone game take no board time.
  if(!board_ready(lan,game) && game->turn.phase==PHASE_ROLL)game->turn.last_step_ms=now;
  for (int seat = lan->first_remote_seat; seat < lan->total; seat++) {
    Connection *peer = &lan->peers[seat];
    if (!lan->members.connected[seat]) {
      Socket fd = accept(lan->listener, NULL, NULL);
      if (fd == BAD_SOCKET)
        continue;
      if (!net_nonblock(fd)) {
        net_close(fd);
        continue;
      }
      net_connection(peer, fd);
      lan->members.connected[seat] = true;
    }
    if (!net_read(peer)){if(!drop_peer(lan,seat,"Disconnected while receiving"))return false;continue;}
    unsigned char data[FRAME_MAX];
    int type, result;
    size_t length;
    while ((result = net_frame(peer, &type, data, &length)) > 0) {
      if(type==MSG_PLAYER_READY && !lan->members.ready[seat]){
        if(length!=12 || net_get32(data)!=PROTOCOL_VERSION || net_get32(data+4)!=STATE_BYTES || net_get32(data+8)!=MINI_STATE_BYTES){
          const char *message="Version mismatch. Update and rebuild server and ALL clients.";
          net_queue(peer,MSG_CONNECTION_ERROR,message,strlen(message));net_flush(peer);
          drop_peer(lan,seat,message);break;
        }
        lan->members.ready[seat] = true;
        lan->ready++;
        lan->revision++;
      } else if(type==MSG_PLAYER_JOB && length==4+PLAYER_NAME_BYTES && lan->members.ready[seat]){
        const char *name=(const char *)data+4;
        if(!memchr(name,0,PLAYER_NAME_BYTES)){if(!drop_peer(lan,seat,"Invalid player name"))return false;break;}
        choose_job(lan,game,seat,net_get32(data),name);
      } else if(type==MSG_START_JOBS && length==0 && lan->members.ready[seat]){
        start_jobs(lan,game,seat);
      } else if(type==MSG_ROLL_CHOICE && length==8 && lan->members.ready[seat]){
        if(net_get32(data)==game->turn.roll_round && allowed(lan,game,seat) &&
           game_roll_choice(game,seat,net_get32(data+4),now))lan->revision++;
      } else if(type==MSG_DEFENSE_INPUT && length==12 && lan->members.ready[seat]){
        battle_defense_input(game,seat,net_get32(data),net_get32(data+4),net_get32(data+8),now);
      } else if (type == MSG_MINI_COMMAND && length == 12 &&
                 lan->members.ready[seat]) {
        int epoch = net_get32(data), command = net_get32(data + 4),
            value = net_get32(data + 8);
        if(command<MINI_OPEN||command>MINI_BACK){if(!drop_peer(lan,seat,"Invalid command"))return false;break;}
        if (room_ready(lan) && game->jobs_started)
          mini_session_command(&lan->mini, lan->participants, seat, epoch,
                               (MiniCommand)command, value, now);
      } else if(type==MSG_DICE_PREPARE && length==4 && lan->members.ready[seat]) {
        unsigned bit=1u<<seat;
        if(net_get32(data)==game->turn.roll_round && allowed(lan,game,seat) &&
           !game->game_over && !(game->turn.dice_prepared_mask&bit)){
          game->turn.dice_prepared_mask|=bit;lan->revision++;
        }
      } else if(type==MSG_INVENTORY_ACTION && length==16 && lan->members.ready[seat]){
        int revision=net_get32(data);
        ShopAction action=(ShopAction)net_get32(data+4);
        bool shop=action==SHOP_BUY || action==SHOP_LEAVE;
        bool current=shop?current_shop_action(lan,game,seat,action,revision,net_get32(data+12)):
                          net_get32(data+12)==game->turn.roll_round;
        if(current && board_ready(lan,game) &&
           inventory_action(game,seat,action,(ShopItem)net_get32(data+8))){
          if(shop)lan->shop_action_revision[seat]=revision;
          lan->revision++;
        }
      } else if (type == MSG_ROLL_REQUEST && length == 4 &&
                 lan->members.ready[seat]) {
        accept_roll_request(lan,game,seat,net_get32(data),now);
      } else {if(!drop_peer(lan,seat,"Unexpected packet"))return false;break;}
    }
    if(result<0 && !drop_peer(lan,seat,"Invalid packet header"))return false;
  }
  if(lan->first_remote_seat==1 && confirm)
    accept_roll_request(lan,game,0,roll_request_stamp(lan,game),now);
  int previous=game->map.vehicle_position;
  if (board_ready(lan,game) && !lan->board_round_pending) {
    GamePhase previous_phase = game->turn.phase;
    int previous_rolls=game->turn.turn_number;
    BattlePhase previous_battle=game->battle.phase;
    int previous_log=game->battle.sequence;
    int previous_countdown=(game->battle.defense_countdown_ms+999)/1000;
    unsigned previous_shoppers=game->turn.shop_pending;
    game_update(game, now);
    if(previous_phase!=PHASE_SHOP && game->turn.phase==PHASE_SHOP)
      lan->shop_open_revision=lan->revision+1;
    if(previous_phase!=game->turn.phase || previous_shoppers!=game->turn.shop_pending ||
       previous_rolls!=game->turn.turn_number)lan->revision++;
    if((previous_phase==PHASE_BATTLE || game->turn.phase==PHASE_BATTLE) &&
       (previous_battle!=game->battle.phase || previous_log!=game->battle.sequence ||
        previous_countdown!=(game->battle.defense_countdown_ms+999)/1000))lan->revision++;
    if(battle_defending(&game->battle) && now-lan->defense_snapshot_at>=33){
      lan->defense_snapshot_at=now;
      lan->revision++;
    }
    if(game_wants_minigame(game)){
      if(game->turn.phase==PHASE_BATTLE)mini_session_start_attack(&lan->mini,lan->participants,now);
      else mini_session_start_board(&lan->mini,lan->participants,
                                    minigame_pick_board(&game->turn.played_minigames),now);
      lan->board_round_pending=true;
    }
  }
  if(lan->started)mini_session_update(&lan->mini, lan->participants, now);
  bool attack_round=mini_is_attack(lan->mini.kind);
  if(lan->board_round_pending && (lan->mini.phase==LAN_MINI_OFF ||
       (lan->mini.phase==LAN_MINI_RESULT && !attack_round))){
    int scores[MAX_PLAYERS];
    bool all_done=true;
    for(int i=0;i<lan->participants;i++){
      scores[i]=lan->mini.rounds[i].score;
      all_done&=lan->mini.rounds[i].done;
    }
    game_complete_minigame(game,all_done?scores:NULL,now);
    lan->board_round_pending=false;
    lan->revision++;
  }
  if (previous!=game->map.vehicle_position)
    lan->revision++;
  uint32_t since_mini=now-lan->mini_sent;
  bool send_mini=since_mini>=33 || before!=lan->revision;
  if(send_mini){
    if(before!=lan->revision || since_mini>=66)lan->mini_sent=now;
    else lan->mini_sent+=33;
  }
  for (int i = lan->first_remote_seat; i < lan->total; i++) {
    if (!lan->members.ready[i])
      continue;
    if(!net_flush(&lan->peers[i])){if(!drop_peer(lan,i,"Disconnected while sending"))return false;continue;}
    /* A slow renderer gets the latest snapshot after its pending packet drains. */
    if(lan->peers[i].output_size)continue;
    bool state_changed=lan->sent_revision[i]!=lan->revision;
    if (state_changed) {
      unsigned char data[STATE_BYTES];
      protocol_state(data, game, lan->revision, i, lan->ready);
      if (!net_queue(&lan->peers[i], MSG_GAME_STATE, data, sizeof data))return false;
      unsigned char room[16];net_put32(room,lan->manual_start);net_put32(room+4,lan->started);net_put32(room+8,lan->ready);net_put32(room+12,lan->total);
      if(!net_queue(&lan->peers[i],MSG_ROOM_STATE,room,sizeof room))return false;
      lan->sent_revision[i]=lan->revision;
    }
    if ((state_changed && game->turn.phase!=PHASE_BATTLE) || lan->sent_mini_epoch[i]!=lan->mini.epoch || (send_mini && lan->mini.phase!=LAN_MINI_OFF)) {
      unsigned char data[MINI_STATE_BYTES];
      protocol_mini_encode(data, &lan->mini, lan->participants, i);
      lan->sent_mini_epoch[i]=lan->mini.epoch;
      if (!net_queue(&lan->peers[i], MSG_MINI_STATE, data, sizeof data))
        return false;
    }
    if(!net_flush(&lan->peers[i]) && !drop_peer(lan,i,"Disconnected while sending"))return false;
  }
  return true;
}

bool network_tick(Network *lan, GameState *game, bool confirm, uint32_t now) {
  if (lan->host)
    return host_tick(lan, game, confirm, now);
  Connection *host = &lan->peers[0];
  if (confirm && allowed(lan, game, lan->seat)) {
    unsigned char request[4];
    net_put32(request,roll_request_stamp(lan,game));
    if (!net_queue(host, MSG_ROLL_REQUEST, request, sizeof request))
      return false;
  }
  if (!net_flush(host) || !net_read(host))
    return false;
  unsigned char data[FRAME_MAX];
  size_t length;
  int type, result;
  while ((result = net_frame(host, &type, data, &length)) > 0) {
    if (type == MSG_GAME_STATE) {
      if (!protocol_apply(data, length, game, &lan->revision, &lan->seat,
                          &lan->ready))
        return false;
      lan->participants=game->scene.selected_player_count;
      lan->total=game_human_count(game);
    } else if (type == MSG_MINI_STATE) {
      /* A batch received at one instant shares one previous timestamp. */
      if(lan->mini_sequence && lan->mini_received!=now){
        lan->previous_mini=lan->mini;
        lan->previous_mini_received=lan->mini_received;
      }
      if (!protocol_mini_decode(data, length, &lan->mini, lan->participants,
                                lan->seat))
        return false;
      lan->mini_received=now;
      lan->mini_sequence++;
    } else if(type==MSG_ROOM_STATE && length==16){
      int manual=net_get32(data),started=net_get32(data+4);
      if(manual<0||manual>1||started<0||started>1)return false;
      lan->manual_start=manual!=0;lan->started=started!=0;
    } else if(type==MSG_CONNECTION_ERROR){
      snprintf(lan->error,sizeof lan->error,"%.*s",(int)length,(const char*)data);return false;
    } else return false;
  }
  return result == 0;
}

// Actions carry the server phase epoch to reject delayed input after a restart.
bool network_mini_command(Network *lan, MiniCommand command, int value,
                          uint32_t now) {
  if (lan->ready != lan->total || lan->ready < 2)
    return true;
  if (lan->host) {
    mini_session_command(&lan->mini, lan->participants, 0, lan->mini.epoch, command,
                         value, now);
    return true;
  }
  unsigned char data[12];
  net_put32(data, lan->mini.epoch);
  net_put32(data + 4, command);
  net_put32(data + 8, value);
  return net_queue(&lan->peers[0], MSG_MINI_COMMAND, data, sizeof data);
}

bool network_prepare_dice(Network *lan,GameState *game) {
  unsigned bit=1u<<lan->seat;
  if(!allowed(lan,game,lan->seat)||game->game_over||(game->turn.dice_prepared_mask&bit))return true;
  if(lan->host){
    game->turn.dice_prepared_mask|=bit;lan->revision++;
    return true;
  }
  unsigned char request[4];net_put32(request,game->turn.roll_round);
  return net_queue(&lan->peers[0],MSG_DICE_PREPARE,request,sizeof request);
}

bool network_inventory_action(Network *lan,GameState *game,ShopAction action,ShopItem item){
  if(!board_ready(lan,game))return true;
  bool shop=action==SHOP_BUY || action==SHOP_LEAVE;
  if(shop?inventory_shopper(game,lan->seat)!=lan->seat:!game_can_roll(game,lan->seat))return true;
  if(lan->host){
    if(inventory_action(game,lan->seat,action,item))lan->revision++;
    return true;
  }
  unsigned char data[16];
  net_put32(data,lan->revision);
  net_put32(data+4,action);
  net_put32(data+8,item);
  net_put32(data+12,shop?shop_visit(game):game->turn.roll_round);
  return net_queue(&lan->peers[0],MSG_INVENTORY_ACTION,data,sizeof data);
}

bool network_roll_dice(Network *lan,GameState *game,int extra,uint32_t now) {
  if(!allowed(lan,game,lan->seat) || game->game_over)return true;
  if(lan->host){
    if(game_roll_choice(game,lan->seat,extra,now))lan->revision++;
    return true;
  }
  unsigned char data[8];
  net_put32(data,game->turn.roll_round);net_put32(data+4,extra);
  return net_queue(&lan->peers[0],MSG_ROLL_CHOICE,data,sizeof data);
}

bool network_defense_input(Network *lan,GameState *game,int flags,uint32_t now){
  const BattleState *battle=&game->battle;
  const DefenseState *d=&battle->defense;
  if(game->turn.phase!=PHASE_BATTLE || !battle_defending(battle) || !(d->active_mask&(1<<lan->seat)))return true;
  if(lan->host){
    battle_defense_input(game,lan->seat,d->serial,d->seed,flags,now);
    return true;
  }
  unsigned char data[12];
  net_put32(data,d->serial);net_put32(data+4,d->seed);net_put32(data+8,flags);
  return net_queue(&lan->peers[0],MSG_DEFENSE_INPUT,data,sizeof data);
}

bool network_room(Network *lan,int port){if(!network_open(lan,NULL,MAX_PLAYERS,port))return false;lan->manual_start=true;lan->started=false;return true;}
bool network_room_count(Network *lan,int port,int players){
 if(players<2||players>MAX_PLAYERS)return false;
 if(!network_open(lan,NULL,players,port))return false;
 lan->manual_start=true;lan->started=false;lan->required_players=players;return true;
}
bool network_start_room(Network *lan,GameState *game){
 if(!lan->host || !lan->manual_start || lan->started || lan->ready<2 || (lan->required_players && lan->ready!=lan->required_players))return false;
 int next=1;
 for(int i=1;i<lan->total;i++)if(lan->members.ready[i]){
  if(i!=next){net_close(lan->peers[next].fd);lan->peers[next]=lan->peers[i];memset(&lan->peers[i],0,sizeof lan->peers[i]);lan->peers[i].fd=BAD_SOCKET;lan->members.connected[next]=lan->members.ready[next]=true;lan->members.connected[i]=lan->members.ready[i]=false;}
  next++;
 }
 for(int i=next;i<lan->total;i++){net_close(lan->peers[i].fd);lan->peers[i].fd=BAD_SOCKET;lan->members.connected[i]=lan->members.ready[i]=false;}
 lan->total=lan->ready;lan->started=true;game_reset(game);
 if(lan->fill_npcs)game_add_npcs(game,lan->total);
 else game->scene.selected_player_count=lan->total;
 lan->participants=game->scene.selected_player_count;
 lan->revision++;return true;
}

