#include "minigame.h"
#include <math.h>
#include <stdlib.h>

#define CUT_OVERLAP_SECONDS 1.85f
#define CUT_WINDOW_SECONDS .36f
#define COMBAT_EFFECT_SECONDS 1.15f
#define CHARGE_SECONDS 3.0f
#define CHARGE_SWING_INTERVAL .08f
#define CHARGE_PERFECT_SWINGS 10
#define PRESS_SECONDS 4.0f

MiniKind combat_pick(void){
    return (MiniKind)(MINI_ATTACK_CUT+rand()%(MINI_COUNT-MINI_ATTACK_CUT));
}

const char *combat_title(MiniKind kind){
    static const char *const titles[]={"ねらって きれ！","チャージしろ！","おせ！"};
    return titles[kind-MINI_ATTACK_CUT];
}

void combat_start_rounds(MiniRound rounds[MAX_PLAYERS],int count,MiniKind kind,unsigned seed){
    minigame_start(&rounds[0],kind);
    if(kind==MINI_ATTACK_PRESS){
        AttackRound *attack=&rounds[0].attack;
        attack->length=3+(int)(seed&1u);
        for(int i=0;i<attack->length;i++){
            seed=seed*1664525u+1013904223u;
            attack->arrows[i]=(AttackDirection)(ATTACK_UP+(seed>>30));
        }
    }
    for(int i=1;i<count;i++)rounds[i]=rounds[0];
}

float combat_limit(MiniKind kind){
    return kind==MINI_ATTACK_CUT?CUT_OVERLAP_SECONDS+CUT_WINDOW_SECONDS:
           kind==MINI_ATTACK_CHARGE?CHARGE_SECONDS:PRESS_SECONDS;
}

float combat_ring_scale(float elapsed){
    return fmaxf(.62f,2.9f-1.9f*elapsed/CUT_OVERLAP_SECONDS);
}

AttackDirection combat_direction(InputState input){
    int horizontal=input.right-input.left, vertical=input.down-input.up;
    if(horizontal && vertical)return ATTACK_NEUTRAL;
    if(horizontal)return horizontal>0?ATTACK_RIGHT:ATTACK_LEFT;
    if(vertical)return vertical>0?ATTACK_DOWN:ATTACK_UP;
    return ATTACK_NEUTRAL;
}

void combat_map_swing(MiniKind kind,InputState *input){
    if(kind==MINI_ATTACK_CUT)input->confirm|=input->timber_swing;
    if(kind==MINI_ATTACK_CHARGE)input->confirm|=input->parry_swing;
}

void combat_input(MiniRound *round,InputState input,float at){
    AttackRound *attack=&round->attack;
    if(attack->finished_at>=0 || at>=combat_limit(round->kind))return;
    if(round->kind==MINI_ATTACK_CUT && input.confirm){
        float accuracy=fmaxf(0,1-fabsf(at-CUT_OVERLAP_SECONDS)/CUT_WINDOW_SECONDS);
        round->score=(int)(100*accuracy+.5f);
        attack->finished_at=at;
        if(round->score)attack->hit_at=at;
    }else if(round->kind==MINI_ATTACK_CHARGE && input.confirm &&
             (attack->hit_at<0 || at-attack->hit_at>=CHARGE_SWING_INTERVAL)){
        attack->progress++;
        int score=100*attack->progress/CHARGE_PERFECT_SWINGS;
        round->score=score>100?100:score;
        attack->hit_at=at;
    }else if(round->kind==MINI_ATTACK_PRESS){
        /* Ignore diagonal input without releasing the last cardinal direction. */
        if((input.left || input.right) && (input.up || input.down))return;
        AttackDirection direction=combat_direction(input);
        bool pressed=direction!=ATTACK_NEUTRAL && direction!=attack->held;
        attack->held=direction;
        if(!pressed)return;
        if(direction==attack->arrows[attack->progress]){
            attack->progress++;
            attack->hit_at=at;
        }else attack->progress=0;
        round->score=100*attack->progress/attack->length;
        if(attack->progress==attack->length)attack->finished_at=at;
    }
}

void combat_update(MiniRound *round,float dt){
    AttackRound *attack=&round->attack;
    float limit=combat_limit(round->kind);
    round->elapsed=fminf(round->elapsed+dt,limit+COMBAT_EFFECT_SECONDS);
    if(attack->finished_at<0 && round->elapsed>=limit)attack->finished_at=limit;
    if(attack->finished_at>=0 && round->elapsed>=attack->finished_at+COMBAT_EFFECT_SECONDS)
        round->done=true;
}

void combat_step(MiniRound *round,InputState input,float dt){
    if(round->done)return;
    dt=fmaxf(0,dt);
    combat_input(round,input,round->elapsed+dt);
    combat_update(round,dt);
}

InputState combat_npc(const MiniRound *round,int seat,float at){
    const AttackRound *attack=&round->attack;
    if(attack->finished_at>=0)return (InputState){0};
    if(round->kind==MINI_ATTACK_CUT)
        return (InputState){.confirm=at>=CUT_OVERLAP_SECONDS-.16f+.078f*seat};
    if(round->kind==MINI_ATTACK_CHARGE)
        return (InputState){.confirm=at>=.16f+(attack->progress+1)*(.24f+seat*.055f)};
    float step=.37f+.07f*seat;
    int tap=(int)(at/step);
    if(tap<=attack->progress || at-tap*step>=step*.5f)return (InputState){0};
    AttackDirection direction=attack->arrows[attack->progress];
    return (InputState){.up=direction==ATTACK_UP,.right=direction==ATTACK_RIGHT,
                        .down=direction==ATTACK_DOWN,.left=direction==ATTACK_LEFT};
}
