#include "turn.h"

#include "config.h"
#include <stdlib.h>

void turn_roll(TurnState *turn,int seat) {
    turn->dice_prepared_mask&=~(1u<<seat);
    turn->coin_delta=0;
    turn->hp_delta=0;
    int total=0;
    for(int i=0;i<BOARD_MAX_DICE;i++){
        turn->roll_faces[seat][i]=i<=turn->extra_dice[seat]?1+rand()%DIE_SIDES:0;
        total+=turn->roll_faces[seat][i];
    }
    turn->extra_dice[seat]=0;
    turn->roll_values[seat]=total;
    turn->has_rolled[seat]=true;
    turn->turn_number++;
}

bool turn_step(TurnState *turn, uint32_t now) {
    if (turn->dice_pending) {
        if (now - turn->last_step_ms < DICE_ANIMATION_MS)return false;
        turn->dice_pending=false;
        turn->last_step_ms += DICE_ANIMATION_MS;
    }
    if (turn->phase != PHASE_MOVE || now - turn->last_step_ms < STEP_MS)
        return false;
    turn->last_step_ms = now;
    turn->steps_left--;
    return true;
}
