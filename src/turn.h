#ifndef SUGOROKU_TURN_H
#define SUGOROKU_TURN_H
#include "game_types.h"
void turn_roll(TurnState *turn,int seat);
bool turn_step(TurnState *turn, uint32_t now);
#endif
