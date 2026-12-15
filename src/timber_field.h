#ifndef TIMBER_FIELD_H
#define TIMBER_FIELD_H
#include "minigame.h"
#define TIMBER_SWINGS 5
#define TIMBER_SWING_SECONDS (2.75f / 1.25f)
#define TIMBER_FALL_SECONDS 2.5f
#define TIMBER_LIMIT_SECONDS MINI_STANDARD_SECONDS
#define TIMBER_HEADER_WORDS 4
#define TIMBER_PLAYER_WORDS (9 + TIMBER_SWINGS)
#define TIMBER_WORDS (TIMBER_HEADER_WORDS + MAX_PLAYERS * TIMBER_PLAYER_WORDS)
typedef enum {TIMBER_ACTIVE,TIMBER_FALL,TIMBER_DONE} TimberPhase;
typedef struct {
    float gauge,target,speed,animation;
    int direction,swings,score,last_score;
    int swing_scores[TIMBER_SWINGS];
    bool busy,held;
} TimberPlayer;
typedef struct {int count;TimberPhase phase;float fall,elapsed;uint32_t random;float targets[TIMBER_SWINGS];TimberPlayer players[MAX_PLAYERS];} TimberField;
void timber_start(TimberField *f,int players,unsigned seed);
void timber_update(TimberField *f,const InputState inputs[MAX_PLAYERS],float dt);
void timber_encode(int *out,const TimberField *f);
bool timber_decode(const int *in,TimberField *f,int players);
#endif
