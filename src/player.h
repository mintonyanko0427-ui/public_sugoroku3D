#ifndef SUGOROKU_PLAYER_H
#define SUGOROKU_PLAYER_H
#include "game_types.h"
void player_init(Player *player, int id);
static inline long long player_exp_to_next_level(const Player *p){return 20+10LL*p->level;}
#endif
