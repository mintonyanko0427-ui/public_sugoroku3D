#ifndef SUGOROKU_DEFENSE_TYPES_H
#define SUGOROKU_DEFENSE_TYPES_H

typedef enum { DEFENSE_PARRY, DEFENSE_GUARD, DEFENSE_DODGE, DEFENSE_COUNT } DefenseKind;

enum {
    DEFENSE_WAVE_MS=3750, DEFENSE_WAVES=4,
    DEFENSE_MAX_MS=DEFENSE_WAVE_MS*DEFENSE_WAVES,
    DEFENSE_WARNING_MS=2500,
    DEFENSE_PARRY_RUSH_MS=200, DEFENSE_PARRY_LATE_MS=100,
    DEFENSE_DODGE_RADIUS=186, DEFENSE_ARENA_MIN=40, DEFENSE_ARENA_MAX=960,
    DEFENSE_COUNTDOWN_MS=3000, DEFENSE_BOSS_ATTACK=25,
    DEFENSE_CONFIRM=1, DEFENSE_LEFT=2, DEFENSE_RIGHT=4, DEFENSE_UP=8, DEFENSE_DOWN=16,
    DEFENSE_GUARD_LEFT=32, DEFENSE_GUARD_RIGHT=64, DEFENSE_GUARD_UP=128, DEFENSE_GUARD_DOWN=256,
    DEFENSE_GUARD_MASK=DEFENSE_GUARD_LEFT|DEFENSE_GUARD_RIGHT|DEFENSE_GUARD_UP|DEFENSE_GUARD_DOWN,
    DEFENSE_CONTROL_MASK=31|DEFENSE_GUARD_MASK
};

typedef struct { int x,y; } DefensePoint;
typedef struct {
    int cue_ms,impact_ms,settle_ms,end_ms;
    int direction;
} DefenseAttack;
typedef struct {
    int x,y,locked_at,hits,hit_at,flags;
    unsigned input_ms;
} DefensePawn;
typedef struct {
    DefenseKind kind;
    int serial,seed,elapsed,duration,active_mask,defended_mask,warning_mask;
    unsigned started;
    DefensePoint warned[MAX_PLAYERS];
    DefensePawn pawns[MAX_PLAYERS];
} DefenseState;

#endif
