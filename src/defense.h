#ifndef SUGOROKU_DEFENSE_H
#define SUGOROKU_DEFENSE_H
#include "game_types.h"

void defense_start(DefenseState *d,DefenseKind kind,int serial,int mask,int count,unsigned now);
void defense_input(DefenseState *d,int seat,int flags,unsigned now);
bool defense_update(DefenseState *d,unsigned now);
int defense_flags(InputState input);
int defense_damage(const DefenseState *d,int seat,int attack);
int defense_duration(DefenseKind kind);
int defense_wave(const DefenseState *d);
DefenseAttack defense_attack(const DefenseState *d,int wave);
bool defense_dodge_unsafe(const DefenseState *d,int x,int y,int margin);

#endif
