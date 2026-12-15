#ifndef SUGOROKU_RENDER_H
#define SUGOROKU_RENDER_H
#include "game_types.h"
#include "herb_field.h"
#include "arrow_field.h"
#include "rope_field.h"
#include "timber_field.h"
#include "minigame.h"
#include <SDL.h>
enum { WINDOW_WIDTH = 880, WINDOW_HEIGHT = 480,
       DEFENSE_FIELD_HEIGHT = WINDOW_HEIGHT - 54,
       RENDER_MAX_WIDTH = 1920, RENDER_MAX_HEIGHT = 1080 };
bool render_init(SDL_Renderer *renderer);
void render_set_jobs(const GameState *game);
void render_portrait(SDL_Renderer *renderer,int seat,SDL_Rect dst);
void render_destroy(void);
void render_release_stage(void);
/* Use a particular player's job and color in practice. -1 restores play. */
void render_set_preview(int seat);
void render_set_defense_viewer(int seat);
void render_set_map(bool open);
bool render_map_open(void);
void render_set_shop_menu(int viewer,int selection);
void render_set_dice_choices(const int choices[MAX_PLAYERS]);
int render_inventory_choice(int x,int y);
void render_set_board_back(bool open,bool yes);
int render_board_back_choice(int x,int y);
void render_toggle_camera(void);
bool render_rear_camera(void);
/* Advance once per board frame, before drawing or checking the landing pause. */
bool render_update_board(const GameState *game, Uint64 frame_counter);
bool render_busy(const GameState *game);
const char *render_defense_title(DefenseKind kind);
void render_defense_ready(SDL_Renderer *renderer,DefenseKind kind,int players_mask,
                          int ready_mask,bool shared,int humans);
void render_defense_field(SDL_Renderer *renderer,const DefenseState *defense,int players,int viewer,int humans);
void render_herb_field(SDL_Renderer *renderer,const HerbField *field,int local_player);
void render_arrow_field(SDL_Renderer *renderer,const ArrowField *field,int local_player);
void render_rope_field(SDL_Renderer *renderer,const RopeField *field);
void render_timber_field(SDL_Renderer *renderer,const TimberField *field,int local_player);
void render_combat_field(SDL_Renderer *renderer,const MiniRound *round,EnemyKind enemy,int seat);
void render_frame(SDL_Renderer *renderer, const GameState *game);
#endif
