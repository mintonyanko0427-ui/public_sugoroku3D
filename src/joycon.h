#ifndef SUGOROKU_JOYCON_H
#define SUGOROKU_JOYCON_H
#include "game_types.h"

/* 右Joy-Conの押下を既存の入力に加える。 */
void joycon_start(void);
void joycon_poll(InputState *input);
void joycon_stop(void);
#endif
