#ifndef ROPE_FIELD_H
#define ROPE_FIELD_H
#include "game_types.h"
#define ROPE_SAMPLES 129
#define ROPE_WORDS 39
#define ROPE_TURN_SECONDS 5.0f
#define ROPE_FIRST_COUNTDOWN_SECONDS 3.0f
#define ROPE_NEXT_COUNTDOWN_SECONDS 1.0f
#define ROPE_WAIT_SECONDS .5f
#define ROPE_ANSWER_SECONDS 1.25f
typedef struct {float x,y,z;} RopePoint;
typedef struct {float x,z,yaw;bool moving;} RopePlayer;
typedef enum {ROPE_COUNTDOWN,ROPE_PLAY,ROPE_WAIT,ROPE_ANSWER,ROPE_DONE} RopePhase;
typedef struct {
 int count,active,shape,target,serial;unsigned seed;
 float span,amplitude,timer,cut,cut_yaw;bool selected;
 RopePhase phase;RopePlayer players[MAX_PLAYERS];int scores[MAX_PLAYERS];
} RopeField;
static inline float rope_countdown_seconds(const RopeField *f){
 return f->active?ROPE_NEXT_COUNTDOWN_SECONDS:ROPE_FIRST_COUNTDOWN_SECONDS;
}
void rope_field_start(RopeField *f,int count,unsigned seed,bool countdown);
void rope_field_update(RopeField *f,const InputState inputs[MAX_PLAYERS],float dt);
RopePoint rope_point(const RopeField *f,float t);
float rope_fraction(const RopeField *f,float t);
float rope_target_position(const RopeField *f);
bool rope_aim(const RopeField *f,int player,float *position);
void rope_encode(int *words,const RopeField *f);
bool rope_decode(const int *words,RopeField *f,int players);
#endif
