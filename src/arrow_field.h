#ifndef SUGOROKU_ARROW_FIELD_H
#define SUGOROKU_ARROW_FIELD_H
#include "minigame.h"

enum { ARROW_DURATION = MINI_STANDARD_SECONDS, ARROW_SLOTS = 40, ARROW_SCORE_HZ = 10 };
#define ARROW_START_HEIGHT 6.0f
#define ARROW_FLIGHT_OUT 0.7f
#define ARROW_HIT_RADIUS .72f
#define ARROW_FIELD_LIMIT 3.7f

typedef struct {
    float x, z, yaw, knock_age;
    int score;
    bool out, moving;
} ArrowPlayer;

typedef struct {
    float x, z, height, speed;
    int id; /* Zero is an empty slot. */
} ArrowDrop;

typedef struct {
    ArrowPlayer players[MAX_PLAYERS];
    ArrowDrop drops[ARROW_SLOTS];
    float elapsed, next_wave;
    uint32_t rng;
    int count, spawned;
    bool done;
} ArrowField;

void arrow_field_start(ArrowField *field, int count, uint32_t seed);
void arrow_field_update(ArrowField *field, const InputState inputs[MAX_PLAYERS], float dt);
int arrow_field_survivors(const ArrowField *field);

#endif
