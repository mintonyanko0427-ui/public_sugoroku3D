#ifndef SUGOROKU_NPC_H
#define SUGOROKU_NPC_H
#include "arrow_field.h"
#include "defense.h"
#include "herb_field.h"
#include "rope_field.h"
#include "timber_field.h"

InputState npc_herbs(const HerbField *field,int seat);
InputState npc_arrows(const ArrowField *field,int seat);
InputState npc_timber(const TimberField *field,int seat);
InputState npc_rope(const RopeField *field,int seat);
int npc_defense(const DefenseState *defense,int seat,uint32_t now);
#endif
