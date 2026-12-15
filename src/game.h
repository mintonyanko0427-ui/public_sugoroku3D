#ifndef SUGOROKU_GAME_H
#define SUGOROKU_GAME_H
#include "game_types.h"
#include <stddef.h>
bool game_wants_minigame(const GameState *game);
void game_complete_minigame(GameState *game,const int scores[MAX_PLAYERS],uint32_t now);
void game_minigame_reward(int rank,int *exp,int *coins);
void game_rank_order(GameState *game,const int scores[MAX_PLAYERS]);
void game_reset(GameState *game);
void game_restart(GameState *game);
bool game_jobs_ready(const GameState *game);
int game_job_owner(const GameState *game,JobKind job);
JobKind game_suggest_job(const GameState *game,int seat);
size_t game_copy_player_name(char dest[PLAYER_NAME_BYTES],const char *text);
bool game_confirm_job(GameState *game,int seat,JobKind job,const char *name);
void game_release_job(GameState *game,int seat);
bool game_start_jobs(GameState *game);
void game_add_npcs(GameState *game,int humans);
static inline int game_human_count(const GameState *game){
    return game->human_players?game->human_players:game->scene.selected_player_count;
}
void game_confirm(GameState *game, uint32_t now);
bool game_can_roll(const GameState *game,int seat);
bool game_roll_choice(GameState *game,int seat,int extra,uint32_t now);
void game_update(GameState *game, uint32_t now);
#endif
