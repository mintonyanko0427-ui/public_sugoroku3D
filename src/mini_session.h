#ifndef SUGOROKU_MINI_SESSION_H
#define SUGOROKU_MINI_SESSION_H
#include "minigame.h"
#include "herb_field.h"
#include "arrow_field.h"
#include "rope_field.h"
#include "timber_field.h"

typedef enum {
  LAN_MINI_OFF,
  LAN_MINI_SELECT,
  LAN_MINI_READY,
  LAN_MINI_COUNTDOWN,
  LAN_MINI_PLAY,
  LAN_MINI_RESULT
} MiniPhase;
typedef enum {
  MINI_OPEN,
  MINI_CHOOSE,
  MINI_PREPARE,
  MINI_CONTROL,
  MINI_RETURN,
  MINI_CLOSE,
  MINI_BOARD,
  MINI_FOCUS,
  MINI_BACK
} MiniCommand;
typedef struct {
  HerbField field;
  ArrowField arrows;
  RopeField rope;
  TimberField timber;
  DefenseState defense;
  bool from_board;
  int human_players;
  int epoch;
  MiniPhase phase;
  MiniKind kind;
  bool prepared[MAX_PLAYERS];
  MiniRound rounds[MAX_PLAYERS];
  InputState inputs[MAX_PLAYERS];
  uint32_t input_time[MAX_PLAYERS], last_update;
  int countdown_ms;
} MiniSession;
void mini_session_command(MiniSession *session, int players, int seat,
                          int epoch, MiniCommand command, int value,
                          uint32_t now);
void mini_session_start_board(MiniSession *session, int players, MiniKind kind, uint32_t now);
void mini_session_start_attack(MiniSession *session,int players,uint32_t now);
void mini_session_update(MiniSession *session, int players, uint32_t now);
#endif
