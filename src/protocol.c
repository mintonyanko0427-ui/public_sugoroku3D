#include "protocol.h"
#include "config.h"
#include "game.h"
#include "battle.h"
#include "defense.h"
#include "map.h"
#include "net.h"
#include <string.h>

enum { STAT_HP, STAT_MAX_HP, STAT_ATTACK, STAT_LEVEL, STAT_EXP, STAT_COINS, STAT_JOB,
       STAT_WEAPON, STAT_ITEMS };
enum { BOARD_EXTRA_DICE = 21, BOARD_ROLL_FACES=BOARD_EXTRA_DICE+MAX_PLAYERS,
       BOARD_HUMANS = BOARD_ROLL_FACES+MAX_PLAYERS*BOARD_MAX_DICE,
       BOARD_ITEM_USED, BOARD_SHOP_PENDING, BOARD_COIN_DELTA, BOARD_HP_DELTA, BOARD_EFFECT_SEAT, BOARD_EFFECT_SERIAL,
       BOARD_ROLL_MASK, BOARD_MINIGAMES, BOARD_COLORS };
_Static_assert(BOARD_COLORS+1==STATE_BOARD_WORDS,"Board snapshot size");

static void encode_battle(unsigned char *data,const GameState *game) {
  const BattleState *b=&game->battle;
  const int words[STATE_BATTLE_META_WORDS]={b->phase,b->boss,b->hp,b->max_hp,b->attack,
    b->actor,b->enemy,b->log_count,b->sequence,game->victory,
    b->defense_countdown_ms};
  for(int i=0;i<STATE_BATTLE_META_WORDS;i++)net_put32(data+4*i,words[i]);
  for(int i=0;i<BATTLE_LOG_LENGTH;i++){
    const BattleLog log=b->log[i];
    unsigned char *out=data+4*(STATE_BATTLE_META_WORDS+3*i);
    net_put32(out,log.kind);net_put32(out+4,log.seat);net_put32(out+8,log.amount);
  }
}

static void encode_defense(int *data,const DefenseState *d){
  const int meta[STATE_DEFENSE_META]={d->kind,d->serial,d->seed,d->elapsed,d->duration,
    d->active_mask,d->defended_mask,d->warning_mask};
  for(int i=0;i<STATE_DEFENSE_META;i++)data[i]=meta[i];
  for(int i=0;i<MAX_PLAYERS;i++){
    const DefensePawn *p=&d->pawns[i];
    const int words[STATE_DEFENSE_PAWN]={p->x,p->y,p->locked_at,p->hits,p->hit_at,p->flags,
      d->warned[i].x,d->warned[i].y};
    for(int j=0;j<STATE_DEFENSE_PAWN;j++)data[STATE_DEFENSE_META+i*STATE_DEFENSE_PAWN+j]=words[j];
  }
}

static bool decode_defense(const int *f,DefenseState *d,int players,bool present){
  int players_mask=(1<<players)-1;
  DefenseKind kind=(DefenseKind)f[0];
  int serial=f[1],seed=f[2],elapsed=f[3],duration=f[4];
  int active=f[5],defended=f[6],warning=f[7];
  if((unsigned)kind>=DEFENSE_COUNT || serial<0 || seed<0 || seed>32767 ||
     elapsed<0 || elapsed>duration || (active&~players_mask) || (defended&~active) ||
     (warning && (kind!=DEFENSE_DODGE || warning!=active)))return false;
  if(present ? (!serial || !active || duration!=defense_duration(kind))
             : (kind || serial || seed || duration || active))return false;
  *d=(DefenseState){.kind=kind,.serial=serial,.seed=seed,.elapsed=elapsed,.duration=duration,
    .active_mask=active,.defended_mask=defended,.warning_mask=warning};
  for(int i=0;i<MAX_PLAYERS;i++){
    const int *w=f+STATE_DEFENSE_META+i*STATE_DEFENSE_PAWN;
    if(w[0]<0 || w[0]>1000 || w[1]<0 || w[1]>1000 || w[2]<-1 || w[2]>elapsed ||
       w[3]<0 || w[3]>DEFENSE_WAVES || w[4]<-1 || w[4]>elapsed || (w[5]&~DEFENSE_CONTROL_MASK) ||
       w[6]<0 || w[6]>1000 || w[7]<0 || w[7]>1000)return false;
    if(!(warning&(1<<i)) && (w[6] || w[7]))return false;
    if(!(active&(1<<i)) && w[3])return false;
    d->pawns[i]=(DefensePawn){.x=w[0],.y=w[1],.locked_at=w[2],.hits=w[3],.hit_at=w[4],.flags=w[5]};
    d->warned[i]=(DefensePoint){w[6],w[7]};
  }
  return true;
}

static bool decode_battle(const unsigned char *data,BattleState *battle,bool *victory,
                          int players,int phase,int position) {
  int v[STATE_BATTLE_META_WORDS];
  for(int i=0;i<STATE_BATTLE_META_WORDS;i++)v[i]=net_get32(data+4*i);
  if(v[0]<BATTLE_OFF || v[0]>BATTLE_LOST || v[1]<0 || v[1]>1 || v[2]<0 || v[2]>v[3] ||
     v[3]<0 || v[3]>400 || v[4]<0 || v[4]>120 || v[5]<-1 || v[5]>=players ||
     v[6]<0 || v[6]>=ENEMY_COUNT || v[7]<0 || v[7]>BATTLE_LOG_LENGTH ||
     v[8]<v[7] || v[9]<0 || v[9]>1 || v[10]<0 || v[10]>BATTLE_CUE_MS)return false;
  bool active=phase==PHASE_BATTLE,boss=v[1]!=0;
  if(active!=(v[0]!=BATTLE_OFF) || (v[9] && phase!=PHASE_RESULT))return false;
  if(active){
    if(v[3]==0 || v[4]==0 || v[5]!=-1 || v[7]==0 || (v[0]==BATTLE_WON && v[2]!=0) ||
       (v[0]==BATTLE_LOST && v[2]==0) || boss!=(v[6]==ENEMY_KING))return false;
    if(boss?map_landing_type(position)!=TILE_GOAL:!battle_on_tile(position))return false;
  }else if(boss || v[3] || v[4] || v[6] || v[7] || v[8])return false;
  *battle=(BattleState){.phase=(BattlePhase)v[0],.boss=boss,.hp=v[2],.max_hp=v[3],.attack=v[4],
    .actor=v[5],.enemy=(EnemyKind)v[6],.log_count=v[7],.sequence=v[8],
    .defense_countdown_ms=v[10]};
  if((v[10]>0)!=battle_preparing_defense(battle))return false;
  for(int i=0;i<battle->log_count;i++){
    const unsigned char *entry=data+4*(STATE_BATTLE_META_WORDS+3*i);
    int kind=net_get32(entry),seat=net_get32(entry+4),amount=net_get32(entry+8);
    if(kind<0 || kind>=BATTLE_LOG_COUNT || seat<-1 || seat>=players || amount<0)return false;
    if(kind==BATTLE_LOG_COVER && (seat<0 || amount>=players || amount==seat || boss))return false;
    if(kind==BATTLE_LOG_MAGIC && seat<0)return false;
    battle->log[i]=(BattleLog){(BattleLogKind)kind,seat,amount};
  }
  *victory=v[9]!=0;
  return true;
}

// Wire order: revision, recipient, seats, ready, tiles, position, rolls taken,
// active seat, phase, steps remaining, dice, turn order, stage, player stats.
void protocol_state(unsigned char *data, const GameState *game, int revision,
                    int seat, int ready) {
  const GameMap *map=&game->map;
  const TurnState *turn = &game->turn;
  int fields[] = {revision,
                  seat,
                  game->scene.selected_player_count,
                  ready,
                  BOARD_TILE_COUNT,
                  map->vehicle_position,
                  turn->turn_number,
                  turn->order[0],
                  turn->phase,
                  turn->steps_left};
  for (int i = 0; i < 10; i++)
    net_put32(data + i * 4, fields[i]);
  for (int i = 0; i < MAX_PLAYERS; i++)
    net_put32(data + (10 + i) * 4, turn->roll_values[i]);
  for(int i=0;i<MAX_PLAYERS;i++)net_put32(data+(14+i)*4,turn->order[i]);
  net_put32(data+18*4,turn->roll_round);
  net_put32(data+19*4,turn->dice_prepared_mask);
  net_put32(data+20*4,map_area(map->vehicle_position));
  net_put32(data+BOARD_HUMANS*4,game->human_players);
  net_put32(data+BOARD_ITEM_USED*4,turn->item_used_mask);
  net_put32(data+BOARD_SHOP_PENDING*4,turn->shop_pending);
  net_put32(data+BOARD_COIN_DELTA*4,turn->coin_delta);
  net_put32(data+BOARD_HP_DELTA*4,turn->hp_delta);
  net_put32(data+BOARD_EFFECT_SEAT*4,turn->effect_seat);
  net_put32(data+BOARD_EFFECT_SERIAL*4,turn->effect_serial);
  unsigned rolled=0;
  for(int i=0;i<MAX_PLAYERS;i++)if(turn->has_rolled[i])rolled|=1u<<i;
  net_put32(data+BOARD_ROLL_MASK*4,rolled);
  net_put32(data+BOARD_MINIGAMES*4,turn->minigame_tiles);
  net_put32(data+BOARD_COLORS*4,turn->color_tiles);
  for(int seat_index=0;seat_index<MAX_PLAYERS;seat_index++){
    net_put32(data+(BOARD_EXTRA_DICE+seat_index)*4,turn->extra_dice[seat_index]);
    for(int i=0;i<BOARD_MAX_DICE;i++)
      net_put32(data+(BOARD_ROLL_FACES+seat_index*BOARD_MAX_DICE+i)*4,turn->roll_faces[seat_index][i]);
  }
  for (int i = 0; i < MAX_PLAYERS; i++) {
    const Player *p = &game->players[i];
    int stats[STATE_PLAYER_WORDS] = {p->hp, p->max_hp, p->attack, p->level,
                                    p->exp, p->coins, p->job_id, p->weapon_id};
    for(int item=0;item<SHOP_ITEM_COUNT;item++)stats[STAT_ITEMS+item]=p->items[item];
    for (int stat = 0; stat < STATE_PLAYER_WORDS; stat++)
      net_put32(data + (STATE_BOARD_WORDS + i * STATE_PLAYER_WORDS + stat) * 4,
                stats[stat]);
  }
  encode_battle(data+4*STATE_BATTLE_OFFSET,game);
  const BattleState *b=&game->battle;
  DefenseState empty={0};
  int defense[DEFENSE_STATE_WORDS];
  encode_defense(defense,battle_defending(b)||battle_preparing_defense(b)?&b->defense:&empty);
  for(int i=0;i<DEFENSE_STATE_WORDS;i++)net_put32(data+4*(STATE_DEFENSE_OFFSET+i),defense[i]);
  data[STATE_JOBS_STARTED_BYTE]=game->jobs_started;
  for(int i=0;i<MAX_PLAYERS;i++)
    memcpy(data+STATE_PLAYER_NAMES_BYTE+i*PLAYER_NAME_BYTES,game->players[i].name,PLAYER_NAME_BYTES);
}

bool protocol_apply(const unsigned char *data, size_t size, GameState *game,
                    int *revision, int *seat, int *ready) {
  if (size != STATE_BYTES)
    return false;
  int fields[STATE_BOARD_WORDS];
  for (int i = 0; i < STATE_BOARD_WORDS; i++)
    fields[i] = net_get32(data + i * 4);
  int rev = fields[0], id = fields[1], count = fields[2], joined = fields[3];
  int tiles = fields[4], pos = fields[5], rolls = fields[6], player = fields[7];
  int phase = fields[8], left = fields[9];
  int humans=fields[BOARD_HUMANS]?fields[BOARD_HUMANS]:count;
  if (rev <= *revision || count < 2 || count > MAX_PLAYERS || id < 0 ||
      humans<2 || humans>count || id >= humans || joined < 1 || joined > humans ||
      tiles!=BOARD_TILE_COUNT || pos < 0 || pos >= tiles || rolls < 0 ||
      rolls > BOARD_TILE_COUNT+MAX_PLAYERS || player < 0 || player >= count ||
      (phase != PHASE_ROLL && phase != PHASE_MOVE && phase != PHASE_RESULT &&
       phase != PHASE_BATTLE && phase!=PHASE_SHOP &&
       phase!=PHASE_MINIGAME) ||
      left < 0 || left > count*BOARD_MAX_DICE*DIE_SIDES || (phase==PHASE_MOVE && left==0) ||
      (phase!=PHASE_MOVE && phase!=PHASE_BATTLE && phase!=PHASE_SHOP && left>0) ||
      (phase==PHASE_RESULT && pos!=tiles-1) ||
      (pos==tiles-1 && phase!=PHASE_RESULT && phase!=PHASE_BATTLE))
    return false;
  for (int i = 0; i < MAX_PLAYERS; i++)
    if (fields[10 + i] < 0 || fields[10 + i] > BOARD_MAX_DICE*DIE_SIDES)
      return false;

  if(fields[18]<0 || fields[19]<0 || fields[19]>=(1<<count) ||
     fields[20]!=(int)map_area(pos))return false;
  if(phase==PHASE_SHOP && pos!=map_shop_position())return false;
  int eligible=phase==PHASE_SHOP?(1<<count)-1:0;
  if(fields[BOARD_SHOP_PENDING]<0 || (fields[BOARD_SHOP_PENDING]&~eligible))return false;
  int coin_delta=fields[BOARD_COIN_DELTA];
  TileType tile=map_landing_type(pos);
  if(coin_delta<-2 || coin_delta>4 ||
     (coin_delta && (phase!=PHASE_ROLL ||
      (tile!=TILE_HAPPENING && tile!=(coin_delta>0?TILE_BLUE:TILE_RED)))))return false;
  int hp_delta=fields[BOARD_HP_DELTA],effect_seat=fields[BOARD_EFFECT_SEAT],effect_serial=fields[BOARD_EFFECT_SERIAL];
  if(hp_delta<-3 || effect_seat<0 || (effect_seat>=count && effect_seat!=BOARD_EFFECT_ALL) ||
     effect_serial<0 || ((coin_delta || hp_delta) && (phase!=PHASE_ROLL || !effect_serial)) ||
     (hp_delta<0 && tile!=TILE_RED && tile!=TILE_HAPPENING))return false;
  int rolled=fields[BOARD_ROLL_MASK];
  if(rolled<0 || rolled>=(1<<count) || fields[BOARD_MINIGAMES]<0 || fields[BOARD_COLORS]<0)return false;
  if((fields[19]&rolled) || (phase!=PHASE_ROLL && fields[19]) ||
     fields[BOARD_ITEM_USED]<0 || fields[BOARD_ITEM_USED]>=(1<<count))return false;
  for(int i=0;i<MAX_PLAYERS;i++){
    int extra=fields[BOARD_EXTRA_DICE+i],bit=1<<i;
    if(extra<0 || extra>=BOARD_MAX_DICE ||
       (extra && (i>=count || phase!=PHASE_ROLL || (rolled&bit) || !(fields[BOARD_ITEM_USED]&bit))))return false;
    int total_faces=0;
    bool end_of_faces=false;
    for(int die=0;die<BOARD_MAX_DICE;die++){
      int face=fields[BOARD_ROLL_FACES+i*BOARD_MAX_DICE+die];
      if(face<0 || face>DIE_SIDES || (end_of_faces && face))return false;
      end_of_faces|=face==0;
      total_faces+=face;
    }
    if(total_faces!=((rolled&bit)?fields[10+i]:0))return false;
  }
  int seen=0;
  for(int i=0;i<count;i++){int value=fields[14+i];if(value<0||value>=count||(seen&(1<<value)))return false;seen|=1<<value;}
  if(player!=fields[14])return false;
  int stats[MAX_PLAYERS][STATE_PLAYER_WORDS];
  for (int i = 0; i < MAX_PLAYERS; i++) {
    int *p = stats[i];
    for (int stat = 0; stat < STATE_PLAYER_WORDS; stat++)
      p[stat] = net_get32(data + (STATE_BOARD_WORDS + i * STATE_PLAYER_WORDS + stat) * 4);
    if (p[STAT_HP] < 0 || p[STAT_MAX_HP] < 1 || p[STAT_HP] > p[STAT_MAX_HP] ||
        p[STAT_ATTACK] < 0 || p[STAT_LEVEL] < 1 || p[STAT_EXP] < 0 || p[STAT_COINS] < 0 ||
        p[STAT_JOB] < JOB_UNSET || p[STAT_JOB] >= JOB_COUNT || p[STAT_WEAPON]<0 || p[STAT_WEAPON]>1 ||
        p[STAT_ITEMS+SHOP_WEAPON]>1-p[STAT_WEAPON])
      return false;
    int items=0;
    for(int item=0;item<SHOP_ITEM_COUNT;item++){
      int quantity=p[STAT_ITEMS+item];
      if(quantity<0 || quantity>INVENTORY_SLOTS-items)return false;
      items+=quantity;
    }
  }
  BattleState battle;
  bool victory;
  if(!decode_battle(data+4*STATE_BATTLE_OFFSET,&battle,&victory,count,phase,pos))return false;
  int defense[DEFENSE_STATE_WORDS];
  for(int i=0;i<DEFENSE_STATE_WORDS;i++)defense[i]=net_get32(data+4*(STATE_DEFENSE_OFFSET+i));
  bool preparing=battle_preparing_defense(&battle);
  if(!decode_defense(defense,&battle.defense,count,preparing||battle_defending(&battle)) ||
     (preparing && battle.defense.elapsed))return false;
  if(phase==PHASE_BATTLE && left && tile!=TILE_GATEKEEPER)return false;
  unsigned jobs_started=data[STATE_JOBS_STARTED_BYTE];
  if(jobs_started>1 || (game->jobs_started && !jobs_started))return false;
  char names[MAX_PLAYERS][PLAYER_NAME_BYTES];
  unsigned taken=0;
  for(int i=0;i<MAX_PLAYERS;i++){
    int job=stats[i][STAT_JOB];
    const char *name=(const char *)data+STATE_PLAYER_NAMES_BYTE+i*PLAYER_NAME_BYTES;
    const char *end=memchr(name,0,PLAYER_NAME_BYTES);
    if(!end || game_copy_player_name(names[i],name)!=(size_t)(end-name))return false;
    if(job==JOB_UNSET && name[0])return false;
    if(jobs_started && i<count){
      if(job==JOB_UNSET || (taken&(1u<<job)))return false;
      taken|=1u<<job;
    }
  }
  game->turn.dice_prepared_mask=(unsigned)fields[19];
  game->turn.item_used_mask=(unsigned)fields[BOARD_ITEM_USED];
  game->turn.shop_pending=(unsigned)fields[BOARD_SHOP_PENDING];
  game->turn.coin_delta=coin_delta;
  game->turn.hp_delta=hp_delta;
  game->turn.effect_seat=effect_seat;
  game->turn.effect_serial=effect_serial;
  game->turn.minigame_tiles=fields[BOARD_MINIGAMES];
  game->turn.color_tiles=fields[BOARD_COLORS];
  game->turn.dice_pending=false;
  game->turn.roll_round=fields[18];
  for(int i=0;i<MAX_PLAYERS;i++)game->turn.order[i]=fields[14+i];
  *revision = rev;
  *seat = id;
  *ready = joined;
  game->map.vehicle_position=pos;
  game->scene.selected_player_count = count;
  game->human_players=fields[BOARD_HUMANS];
  game->jobs_started=jobs_started!=0;
  SceneType scene = phase==PHASE_RESULT?SCENE_RESULT:phase==PHASE_BATTLE?(battle.boss?SCENE_BOSS:SCENE_BATTLE):SCENE_MAP;
  if (game->scene.current != scene) {
    game->scene.previous = game->scene.current;
    game->scene.current = scene;
  }
  game->game_over = phase==PHASE_RESULT;
  game->victory = victory;
  game->battle = battle;
  game->turn.turn_number = rolls;
  game->turn.phase = (GamePhase)phase;
  game->turn.steps_left = left;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    Player *p = &game->players[i];
    p->hp = stats[i][STAT_HP];
    p->max_hp = stats[i][STAT_MAX_HP];
    p->attack = stats[i][STAT_ATTACK];
    p->level = stats[i][STAT_LEVEL];
    p->exp = stats[i][STAT_EXP];
    p->coins = stats[i][STAT_COINS];
    p->job_id = (JobKind)stats[i][STAT_JOB];
    memcpy(p->name,names[i],PLAYER_NAME_BYTES);
    p->weapon_id=stats[i][STAT_WEAPON];
    for(int item=0;item<SHOP_ITEM_COUNT;item++)p->items[item]=stats[i][STAT_ITEMS+item];
    game->turn.roll_values[i] = fields[10 + i];
    game->turn.has_rolled[i] = (rolled&(1<<i))!=0;
    game->turn.extra_dice[i]=fields[BOARD_EXTRA_DICE+i];
    for(int die=0;die<BOARD_MAX_DICE;die++)
      game->turn.roll_faces[i][die]=fields[BOARD_ROLL_FACES+i*BOARD_MAX_DICE+die];
  }
  return true;
}

enum { ARROW_META_WORDS = 4, ARROW_PLAYER_WORDS = 6, ARROW_DROP_WORDS = 4 };
enum { ATTACK_SEQUENCE, ATTACK_PROGRESS=ATTACK_SEQUENCE+ATTACK_MAX_ARROWS,
       ATTACK_LENGTH, ATTACK_FINISHED_AT, ATTACK_HIT_AT };
enum {
  HERB_SPEED_AT=MINI_HERB_BOOST_AT+3,
  HERB_EXTRA_AT=HERB_SPEED_AT+MAX_PLAYERS
};
_Static_assert(ARROW_META_WORDS + MAX_PLAYERS * ARROW_PLAYER_WORDS +
               ARROW_SLOTS * ARROW_DROP_WORDS <= MINI_HERB_WORDS &&
               TIMBER_WORDS <= MINI_HERB_WORDS && ROPE_WORDS <= MINI_HERB_WORDS &&
               (int)DEFENSE_STATE_WORDS <= (int)MINI_HERB_WORDS &&
               ATTACK_HIT_AT + 1 <= MINI_HERB_WORDS, "Minigame payload must fit");

static void arrows_encode(int *f, const ArrowField *field) {
  f[0]=(int)(field->elapsed*1000);f[1]=field->count;f[2]=field->spawned;f[3]=field->done;
  for(int i=0;i<MAX_PLAYERS;i++){
    const ArrowPlayer *p=&field->players[i];
    int *a=f+ARROW_META_WORDS+i*ARROW_PLAYER_WORDS;
    a[0]=(int)(p->x*1000);a[1]=(int)(p->z*1000);a[2]=(int)(p->yaw*1000);
    a[3]=(int)(p->knock_age*1000);a[4]=p->score;a[5]=p->out+2*p->moving;
  }
  for(int i=0;i<ARROW_SLOTS;i++){
    const ArrowDrop *drop=&field->drops[i];
    int *a=f+ARROW_META_WORDS+MAX_PLAYERS*ARROW_PLAYER_WORDS+i*ARROW_DROP_WORDS;
    if(!drop->id)continue;
    a[0]=(int)(drop->x*1000);a[1]=(int)(drop->z*1000);
    a[2]=(int)(drop->height*1000);a[3]=drop->id;
  }
}

static bool arrows_decode(const int *f, ArrowField *field, int players, int phase) {
  if(f[0]<0 || f[0]>ARROW_DURATION*1000 || f[1]<0 || f[1]>players ||
     f[2]<0 || f[2]>2500 || f[3]<0 || f[3]>1)return false;
  if((phase==LAN_MINI_PLAY || phase==LAN_MINI_RESULT) &&
     (f[1]!=players || (f[3]!=0)!=(phase==LAN_MINI_RESULT)))return false;
  *field=(ArrowField){.elapsed=f[0]/1000.0f,.count=f[1],.spawned=f[2],.done=f[3]!=0};
  const int edge=(int)(ARROW_FIELD_LIMIT*1000), height=(int)(ARROW_START_HEIGHT*1000);
  for(int i=0;i<MAX_PLAYERS;i++){
    const int *a=f+ARROW_META_WORDS+i*ARROW_PLAYER_WORDS;
    if(a[0]<-edge || a[0]>edge || a[1]<-edge || a[1]>edge || a[2]<-3142 || a[2]>3142 ||
       a[3]<0 || a[3]>(int)(ARROW_FLIGHT_OUT*1000) || a[4]<0 || a[4]>ARROW_DURATION*ARROW_SCORE_HZ ||
       a[5]<0 || a[5]>2)return false;
    field->players[i]=(ArrowPlayer){.x=a[0]/1000.0f,.z=a[1]/1000.0f,.yaw=a[2]/1000.0f,
      .knock_age=a[3]/1000.0f,.score=a[4],.out=(a[5]&1)!=0,.moving=(a[5]&2)!=0};
  }
  for(int i=0;i<ARROW_SLOTS;i++){
    const int *a=f+ARROW_META_WORDS+MAX_PLAYERS*ARROW_PLAYER_WORDS+i*ARROW_DROP_WORDS;
    if(a[0]<-edge || a[0]>edge || a[1]<-edge || a[1]>edge || a[2]<0 || a[2]>height || a[3]<0 || a[3]>f[2])return false;
    field->drops[i]=(ArrowDrop){.x=a[0]/1000.0f,.z=a[1]/1000.0f,.height=a[2]/1000.0f,.id=a[3]};
  }
  return true;
}

// Mini snapshot: phase metadata, all scores, then the current game's payload.
// Floating point values are transmitted as signed thousandths.
void protocol_mini_encode(unsigned char *data, const MiniSession *s,
                          int players, int seat) {
  const MiniRound *r = &s->rounds[seat];
  int fields[MINI_STATE_WORDS] = {0};
  fields[MINI_FROM_BOARD] = s->from_board;
  fields[MINI_ELAPSED] = (int)(r->elapsed*1000);
  int *shared=fields+MINI_SHARED_OFFSET;
  fields[0] = s->epoch;
  fields[1] = s->phase;
  fields[2] = s->kind;
  fields[3] = s->countdown_ms;
  fields[4] = players;
  fields[5] = seat;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    fields[6 + i] = s->prepared[i];
    fields[10 + i] = s->rounds[i].score;
    fields[14 + i] = s->rounds[i].done;
  }
  if(mini_is_attack(s->kind)){
    int *attack=shared;
    for(int i=0;i<ATTACK_MAX_ARROWS;i++)attack[ATTACK_SEQUENCE+i]=r->attack.arrows[i];
    attack[ATTACK_LENGTH]=r->attack.length;
    attack[ATTACK_PROGRESS]=r->attack.progress;
    attack[ATTACK_FINISHED_AT]=(int)(r->attack.finished_at*1000);
    attack[ATTACK_HIT_AT]=(int)(r->attack.hit_at*1000);
  }else if(mini_is_defense(s->kind)){
    if(s->phase==LAN_MINI_PLAY || s->phase==LAN_MINI_RESULT)
      encode_defense(shared,&s->defense);
  }else if(s->kind==MINI_ARROWS){
    arrows_encode(shared,&s->arrows);
  }else if(s->kind==MINI_ROPE){
    rope_encode(shared,&s->rope);
  }else if(s->kind==MINI_TREE){
    timber_encode(shared,&s->timber);
  }else{
    const HerbField *h=&s->field;
    shared[0]=(int)(h->elapsed*1000);shared[1]=h->spawned;shared[2]=h->done;shared[3]=h->count;
    for(int i=0;i<MAX_PLAYERS;i++) {
      int at=MINI_HERB_PLAYERS_AT+i*6;const HerbPlayer *p=&h->players[i];
      shared[at]=(int)(p->x*1000);shared[at+1]=(int)(p->z*1000);shared[at+2]=(int)(p->yaw*1000);
      shared[at+3]=(int)(p->invulnerable*1000);shared[at+4]=p->score;shared[at+5]=p->moving;
    }
    for(int i=0;i<HERB_ITEMS;i++) {
      int at=MINI_HERB_ITEMS_AT+i*6;const FallingItem *o=&h->items[i];
      shared[at]=(int)(o->x*1000);shared[at+1]=(int)(o->z*1000);shared[at+2]=(int)(o->height*1000);
      shared[at+3]=o->bomb;shared[at+4]=o->active;shared[at+5]=o->id;
    }
    shared[MINI_HERB_BOOST_AT]=(int)(h->grape_boost*1000);
    shared[MINI_HERB_BOOST_AT+1]=h->mikan_spawned;
    shared[MINI_HERB_BOOST_AT+2]=h->grapes_spawned;
    for(int i=0;i<MAX_PLAYERS;i++)shared[HERB_SPEED_AT+i]=(int)(h->players[i].speed_boost*1000);
    for(int i=0;i<HERB_ITEMS;i++){shared[HERB_EXTRA_AT+i*2]=h->items[i].kind;shared[HERB_EXTRA_AT+1+i*2]=(int)(h->items[i].fuse*1000);}
  }
  for (int i = 0; i < MINI_STATE_WORDS; i++)
    net_put32(data + i * 4, fields[i]);
}

bool protocol_mini_decode(const unsigned char *data, size_t size,
                          MiniSession *s, int players, int seat) {
  if (size != MINI_STATE_BYTES || seat < 0 || seat >= players ||
      players > MAX_PLAYERS)
    return false;
  int f[MINI_STATE_WORDS];
  for (int i = 0; i < MINI_STATE_WORDS; i++)
    f[i] = net_get32(data + i * 4);
  if (f[MINI_FROM_BOARD] < 0 || f[MINI_FROM_BOARD] > 1) return false;
  if (f[0] < s->epoch || f[1] < LAN_MINI_OFF || f[1] > LAN_MINI_RESULT ||
      f[2] < 0 || f[2] >= MINI_COUNT || f[3] < 0 || f[3] > 3000 ||
      f[4] != players || f[5] != seat)
    return false;
  for (int i = 0; i < MAX_PLAYERS; i++)
    if (f[6 + i] < 0 || f[6 + i] > 1 || f[10 + i] < 0 || f[10 + i] > 1000 ||
        f[14 + i] < 0 || f[14 + i] > 1)
      return false;
  int elapsed_limit=mini_is_attack((MiniKind)f[2]) || mini_is_defense((MiniKind)f[2]) ?
                    21000 : MINI_STANDARD_SECONDS*1000;
  if(f[MINI_ELAPSED]<0 || f[MINI_ELAPSED]>elapsed_limit)return false;
  const int *shared=f+MINI_SHARED_OFFSET;
  ArrowField arrows={0};HerbField h={0};RopeField rope={0};TimberField timber={0};DefenseState defense={0};
  AttackRound attack={.finished_at=-1,.hit_at=-1};
  if(mini_is_attack((MiniKind)f[2])){
    const int *a=shared;
    int max_progress=f[2]==MINI_ATTACK_CHARGE?ATTACK_CHARGE_MAX_SWINGS:
                     f[2]==MINI_ATTACK_PRESS?a[ATTACK_LENGTH]:0;
    if(a[ATTACK_LENGTH]<3 || a[ATTACK_LENGTH]>ATTACK_MAX_ARROWS ||
       a[ATTACK_PROGRESS]<0 || a[ATTACK_PROGRESS]>max_progress ||
       a[ATTACK_FINISHED_AT]<-1000 || a[ATTACK_FINISHED_AT]>f[MINI_ELAPSED] ||
       a[ATTACK_HIT_AT]<-1000 || a[ATTACK_HIT_AT]>f[MINI_ELAPSED])return false;
    for(int i=0;i<players;i++)
      if(f[10+i]>100 || (f[1]==LAN_MINI_RESULT && !f[14+i]))return false;
    for(int i=0;i<ATTACK_MAX_ARROWS;i++){
      if(a[ATTACK_SEQUENCE+i]<(i<a[ATTACK_LENGTH]?ATTACK_UP:ATTACK_NEUTRAL) ||
         a[ATTACK_SEQUENCE+i]>ATTACK_LEFT)return false;
      attack.arrows[i]=(AttackDirection)a[ATTACK_SEQUENCE+i];
    }
    attack.length=a[ATTACK_LENGTH];
    attack.progress=a[ATTACK_PROGRESS];
    attack.finished_at=a[ATTACK_FINISHED_AT]/1000.0f;
    attack.hit_at=a[ATTACK_HIT_AT]/1000.0f;
  }else if(mini_is_defense((MiniKind)f[2])){
    bool present=f[1]==LAN_MINI_PLAY || f[1]==LAN_MINI_RESULT;
    if(f[MINI_FROM_BOARD] || !decode_defense(shared,&defense,players,present) ||
       (present && (defense.kind!=mini_defense_kind((MiniKind)f[2]) || defense.active_mask!=(1<<players)-1)))return false;
    if(present)for(int i=0;i<players;i++)
      if(f[10+i]>DEFENSE_BOSS_ATTACK || f[14+i]!=(f[1]==LAN_MINI_RESULT))return false;
  }else if(f[2]==MINI_ARROWS){
    if(!arrows_decode(shared,&arrows,players,f[1]))return false;
  }else if(f[2]==MINI_ROPE){
    if(!rope_decode(shared,&rope,players))return false;
  }else if(f[2]==MINI_TREE){
    if(!timber_decode(shared,&timber,players))return false;
  }else{
    if(shared[0]<0||shared[0]>HERB_DURATION*1000||shared[1]<0||shared[1]>HERB_MAX_DROPS||shared[2]<0||shared[2]>1||shared[3]<0||shared[3]>players)return false;
    h=(HerbField){.elapsed=shared[0]/1000.0f,.spawned=shared[1],.done=shared[2]!=0,.count=shared[3]};
    for(int i=0;i<MAX_PLAYERS;i++) {
      int a=MINI_HERB_PLAYERS_AT+i*6;
      if(shared[a]<-4000||shared[a]>4000||shared[a+1]<-4000||shared[a+1]>4000||shared[a+2]<-3142||shared[a+2]>3142||shared[a+3]<0||shared[a+3]>1000||shared[a+4]<0||shared[a+4]>1000||shared[a+5]<0||shared[a+5]>1)return false;
      h.players[i]=(HerbPlayer){.x=shared[a]/1000.0f,.z=shared[a+1]/1000.0f,.yaw=shared[a+2]/1000.0f,.invulnerable=shared[a+3]/1000.0f,.score=shared[a+4],.moving=shared[a+5]!=0};
    }
    for(int i=0;i<HERB_ITEMS;i++) {
      int a=MINI_HERB_ITEMS_AT+i*6;
      if(shared[a]<-4000||shared[a]>4000||shared[a+1]<-4000||shared[a+1]>4000||shared[a+2]<-2300||shared[a+2]>6000||shared[a+3]<0||shared[a+3]>1||shared[a+4]<0||shared[a+4]>1||shared[a+5]<0||shared[a+5]>=HERB_MAX_DROPS)return false;
      h.items[i]=(FallingItem){.x=shared[a]/1000.0f,.z=shared[a+1]/1000.0f,.height=shared[a+2]/1000.0f,.bomb=shared[a+3]!=0,.active=shared[a+4]!=0,.id=shared[a+5]};
    }
    int boost=shared[MINI_HERB_BOOST_AT],mikan=shared[MINI_HERB_BOOST_AT+1],grapes=shared[MINI_HERB_BOOST_AT+2];
    if(boost<0 || boost>5000 || mikan<0 || mikan>5 || grapes<0 || grapes>1)return false;
    h.grape_boost=boost/1000.0f;
    h.mikan_spawned=mikan;
    h.grapes_spawned=grapes;
    for(int i=0;i<MAX_PLAYERS;i++){if(shared[HERB_SPEED_AT+i]<0||shared[HERB_SPEED_AT+i]>5000)return false;h.players[i].speed_boost=shared[HERB_SPEED_AT+i]/1000.0f;}
    for(int i=0;i<HERB_ITEMS;i++){
      if(shared[HERB_EXTRA_AT+i*2]<0||shared[HERB_EXTRA_AT+i*2]>=ITEM_KIND_COUNT||shared[HERB_EXTRA_AT+1+i*2]<0||shared[HERB_EXTRA_AT+1+i*2]>2030)return false;
      h.items[i].kind=(HerbItemKind)shared[HERB_EXTRA_AT+i*2];h.items[i].fuse=shared[HERB_EXTRA_AT+1+i*2]/1000.0f;
    }
  }
  s->arrows=arrows;
  s->timber=timber;
  s->defense=defense;
  s->rope=rope;
  s->field=h;
  s->from_board = f[MINI_FROM_BOARD] != 0;
  s->epoch = f[0];
  s->phase = (MiniPhase)f[1];
  s->kind = (MiniKind)f[2];
  s->countdown_ms = f[3];
  for (int i = 0; i < MAX_PLAYERS; i++) {
    s->prepared[i] = f[6 + i] != 0;
    s->rounds[i].score = f[10 + i];
    s->rounds[i].done = f[14 + i] != 0;
  }
  MiniRound *r = &s->rounds[seat];
  r->attack=attack;
  r->kind = s->kind;
  r->elapsed = f[MINI_ELAPSED] / 1000.0f;
  return true;
}
