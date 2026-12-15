#ifndef SUGOROKU_MINIGAME_H
#define SUGOROKU_MINIGAME_H
#include "game_types.h"

typedef enum {
    MINI_HERBS, MINI_TREE, MINI_ROPE, MINI_ARROWS,
    MINI_STANDARD_COUNT,
    MINI_PARRY=MINI_STANDARD_COUNT, MINI_GUARD, MINI_DODGE,
    MINI_ATTACK_CUT, MINI_ATTACK_CHARGE,
    MINI_ATTACK_PRESS, MINI_COUNT
} MiniKind;
enum { MINI_STANDARD_SECONDS=30 };
static inline bool mini_is_defense(MiniKind kind){return kind>=MINI_PARRY && kind<MINI_ATTACK_CUT;}
static inline DefenseKind mini_defense_kind(MiniKind kind){return (DefenseKind)(kind-MINI_PARRY);}
static inline bool mini_is_attack(MiniKind kind){return kind>=MINI_ATTACK_CUT && kind<MINI_COUNT;}
typedef enum { ATTACK_NEUTRAL, ATTACK_UP, ATTACK_RIGHT, ATTACK_DOWN, ATTACK_LEFT } AttackDirection;
enum { ATTACK_MAX_ARROWS=4, ATTACK_CHARGE_MAX_SWINGS=38 };
typedef struct {
    AttackDirection arrows[ATTACK_MAX_ARROWS], held;
    int length, progress;
    float finished_at, hit_at;
} AttackRound;
typedef struct {
    MiniKind kind;
    float elapsed;
    int score;
    bool done;
    AttackRound attack;
} MiniRound;
void minigame_start(MiniRound *round, MiniKind kind);
MiniKind minigame_pick_board(unsigned *played);
MiniKind combat_pick(void);
const char *combat_title(MiniKind kind);
void combat_start_rounds(MiniRound rounds[MAX_PLAYERS],int count,MiniKind kind,unsigned seed);
float combat_limit(MiniKind kind);
float combat_ring_scale(float elapsed);
void combat_input(MiniRound *round,InputState input,float at);
void combat_update(MiniRound *round,float dt);
void combat_step(MiniRound *round,InputState input,float dt);
InputState combat_npc(const MiniRound *round,int seat,float at);
void combat_map_swing(MiniKind kind,InputState *input);
AttackDirection combat_direction(InputState input);
#endif
