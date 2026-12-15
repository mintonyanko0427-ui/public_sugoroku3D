#include "minigame.h"
#include <stdlib.h>

MiniKind minigame_pick_board(unsigned *played) {
    const unsigned all=(1u<<MINI_STANDARD_COUNT)-1;
    if(*played==all)*played=0;
    MiniKind available[MINI_STANDARD_COUNT];
    int count=0;
    for(int i=0;i<MINI_STANDARD_COUNT;i++)
        if(!(*played&(1u<<i)))available[count++]=(MiniKind)i;
    MiniKind kind=available[rand()%count];
    *played|=1u<<kind;
    return kind;
}

void minigame_start(MiniRound *round,MiniKind kind){
    *round=(MiniRound){.kind=kind,.attack={.finished_at=-1,.hit_at=-1,.length=3,
                                          .arrows={ATTACK_UP,ATTACK_RIGHT,ATTACK_DOWN}}};
}
