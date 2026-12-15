#ifndef SUGOROKU_BATTLE_H
#define SUGOROKU_BATTLE_H
#include "game_types.h"

enum { BATTLE_INTRO_MS = 1250, BATTLE_ACTION_MS = 520, BATTLE_RESULT_MS = 2700,
       BATTLE_CUE_MS = 3000, BATTLE_ATTACK_RESULT_MS = 1200 };
static inline bool battle_defending(const BattleState *battle){return battle->phase==BATTLE_ENEMY;}
static inline bool battle_preparing_defense(const BattleState *battle){
    return battle->phase==BATTLE_DEFENSE_COUNTDOWN;
}
bool battle_on_tile(int position);
void battle_start(GameState *game,bool boss,uint32_t now);
bool battle_update(GameState *game,uint32_t now);
void battle_attack_result(GameState *game,const int scores[MAX_PLAYERS],uint32_t now);
void battle_award(Player *player,int exp,int coins,bool heal_on_win);
bool battle_defense_input(GameState *game,int seat,int serial,int seed,int flags,uint32_t now);

#endif
