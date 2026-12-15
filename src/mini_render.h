#ifndef SUGOROKU_MINI_RENDER_H
#define SUGOROKU_MINI_RENDER_H
#include "minigame.h"
#include "herb_field.h"
#include "arrow_field.h"
#include "rope_field.h"
#include "timber_field.h"
#include <SDL.h>
typedef enum {
  MENU_MODE,
  MENU_GAMES,
  MENU_READY,
  MENU_PLAY,
  MENU_RESULT,
  MENU_BOARD
} MenuScreen;
typedef struct {
  bool online, connected, prepared, board_round, battle_round;
  bool can_resume;
  EnemyKind battle_enemy;
  int prepared_count, countdown, network_epoch;
  int prepared_mask;
  Uint32 countdown_started, attack_result_started;
  Uint32 last_control;
  int last_control_flags;
  Uint32 snapshot_sequence;
  float snapshot_age;
  MenuScreen screen;
  int selection, players, human_players, player;
  int scores[MAX_PLAYERS];
  MiniRound round;
  MiniRound attack_rounds[MAX_PLAYERS];
  HerbField field;
  ArrowField arrows;
  RopeField rope;
  TimberField timber;
  DefenseState defense;
  InputState local_inputs[MAX_PLAYERS];
  bool previous_up, previous_down, previous_left, previous_right;
  Uint32 next_navigation;
} MiniMenu;
void mini_menu_init(MiniMenu *menu, int players);
void mini_menu_start_battle_attack(MiniMenu *menu,MiniKind kind,Uint32 now);
void mini_menu_update(MiniMenu *menu, InputState input, Uint32 now, float dt);
bool mini_gallery_pick(MiniMenu *menu,int x,int y);
void mini_menu_draw(SDL_Renderer *renderer, const MiniMenu *menu);
#endif
