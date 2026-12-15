#include "defense.h"
#include <limits.h>
#include <stdlib.h>

static const int input_hold_ms=300;

static int clamp(int value,int low,int high){
    return value<low?low:value>high?high:value;
}

int defense_duration(DefenseKind kind){
    return (unsigned)kind<DEFENSE_COUNT?DEFENSE_MAX_MS:0;
}

int defense_wave(const DefenseState *d){
    return clamp(d->elapsed/DEFENSE_WAVE_MS,0,DEFENSE_WAVES-1);
}

DefenseAttack defense_attack(const DefenseState *d,int wave){
    static const int guard_directions[]={
        DEFENSE_GUARD_UP,DEFENSE_GUARD_LEFT,DEFENSE_GUARD_RIGHT,DEFENSE_GUARD_DOWN
    };
    int start=wave*DEFENSE_WAVE_MS;
    unsigned draw=(unsigned)d->seed*1664525u+(unsigned)wave*1013904223u;
    draw^=draw>>16;
    DefenseAttack attack={
        .cue_ms=start+500,
        .impact_ms=start+500+DEFENSE_WARNING_MS,
        .end_ms=start+DEFENSE_WAVE_MS,
        .direction=guard_directions[draw%4u],
    };
    if(d->kind==DEFENSE_PARRY){
        attack.cue_ms=start+1600+(int)(draw%500u);
        attack.impact_ms=attack.cue_ms+DEFENSE_PARRY_RUSH_MS;
    }
    attack.settle_ms=attack.impact_ms;
    if(d->kind==DEFENSE_PARRY)attack.settle_ms+=DEFENSE_PARRY_LATE_MS+1;
    return attack;
}

void defense_start(DefenseState *d,DefenseKind kind,int serial,int mask,int count,unsigned now){
    *d=(DefenseState){
        .kind=kind,.serial=serial,.seed=rand()%32768,.active_mask=mask,.started=now,
        .duration=defense_duration(kind),
    };
    for(int i=0;i<MAX_PLAYERS;i++){
        d->pawns[i]=(DefensePawn){
            .x=i<count?500+(2*i-count+1)*105:500,
            .y=640,
            .locked_at=-1,.hit_at=-1,
        };
    }
}

int defense_flags(InputState input){
    return ((input.confirm || input.parry_swing)?DEFENSE_CONFIRM:0) |
           (input.left?DEFENSE_LEFT:0) | (input.right?DEFENSE_RIGHT:0) |
           (input.up?DEFENSE_UP:0) | (input.down?DEFENSE_DOWN:0) |
           ((int)input.defense_gesture & DEFENSE_GUARD_MASK);
}

int defense_damage(const DefenseState *d,int seat,int attack){
    return (int)(((long long)attack*d->pawns[seat].hits+DEFENSE_WAVES-1)/DEFENSE_WAVES);
}

bool defense_dodge_unsafe(const DefenseState *d,int x,int y,int margin){
    int radius=DEFENSE_DODGE_RADIUS+margin;
    for(int i=0;i<MAX_PLAYERS;i++){
        if(!(d->warning_mask&(1<<i)))continue;
        int dx=x-d->warned[i].x,dy=y-d->warned[i].y;
        if(dx*dx+dy*dy<=radius*radius)return true;
    }
    return false;
}

static void move_pawns(DefenseState *d,int end){
    for(int seat=0;seat<MAX_PLAYERS;seat++){
        if(!(d->active_mask&(1<<seat)))continue;
        DefensePawn *p=&d->pawns[seat];
        if(!p->flags)continue;
        unsigned expires=(p->input_ms-d->started)+(unsigned)input_hold_ms;
        int until=expires<(unsigned)end?(int)expires:end;
        if(until<=d->elapsed){p->flags=0;continue;}
        int dx=((p->flags&DEFENSE_RIGHT)!=0)-((p->flags&DEFENSE_LEFT)!=0);
        int dy=((p->flags&DEFENSE_DOWN)!=0)-((p->flags&DEFENSE_UP)!=0);
        int speed=dx && dy?38:54;
        int distance=until*speed/100-d->elapsed*speed/100;
        p->x=clamp(p->x+dx*distance,DEFENSE_ARENA_MIN,DEFENSE_ARENA_MAX);
        p->y=clamp(p->y+dy*distance,DEFENSE_ARENA_MIN,DEFENSE_ARENA_MAX);
        if(expires<=(unsigned)end)p->flags=0;
    }
}

static void mark_dodge_targets(DefenseState *d){
    d->warning_mask=d->active_mask;
    for(int i=0;i<MAX_PLAYERS;i++){
        if(d->active_mask&(1<<i))
            d->warned[i]=(DefensePoint){d->pawns[i].x,d->pawns[i].y};
    }
}

static void settle_attack(DefenseState *d){
    for(int i=0;i<MAX_PLAYERS;i++){
        int bit=1<<i;
        if(!(d->active_mask&bit))continue;
        DefensePawn *p=&d->pawns[i];
        if(d->kind==DEFENSE_DODGE && !defense_dodge_unsafe(d,p->x,p->y,0))
            d->defended_mask|=bit;
        if(d->defended_mask&bit)continue;
        p->hits++;
        p->hit_at=d->elapsed;
    }
}

static void reset_wave(DefenseState *d){
    d->defended_mask=d->warning_mask=0;
    for(int i=0;i<MAX_PLAYERS;i++){
        d->pawns[i].locked_at=-1;
        d->warned[i]=(DefensePoint){0};
    }
}

bool defense_update(DefenseState *d,unsigned now){
    unsigned age=now-d->started;
    if(age>(unsigned)INT_MAX)return false;
    int target=clamp((int)age,0,d->duration);
    while(d->elapsed<target){
        const DefenseAttack attack=defense_attack(d,defense_wave(d));
        int boundary=d->elapsed<attack.cue_ms?attack.cue_ms:
                     d->elapsed<attack.settle_ms?attack.settle_ms:attack.end_ms;
        int next=target<boundary?target:boundary;
        if(d->kind==DEFENSE_DODGE)move_pawns(d,next);
        d->elapsed=next;
        if(next==attack.cue_ms && d->kind==DEFENSE_DODGE)mark_dodge_targets(d);
        if(next==attack.settle_ms)settle_attack(d);
        if(next==attack.end_ms && next<d->duration)reset_wave(d);
    }
    return d->elapsed>=d->duration;
}

void defense_input(DefenseState *d,int seat,int flags,unsigned now){
    if(seat<0 || seat>=MAX_PLAYERS || !(d->active_mask&(1<<seat)) ||
       flags<0 || (flags&~DEFENSE_CONTROL_MASK))return;
    unsigned age=now-d->started;
    if(age<(unsigned)d->elapsed || age>(unsigned)d->duration)return;
    if(defense_update(d,now))return;
    DefensePawn *p=&d->pawns[seat];
    p->flags=flags & (DEFENSE_LEFT|DEFENSE_RIGHT|DEFENSE_UP|DEFENSE_DOWN);
    p->input_ms=now;

    const DefenseAttack attack=defense_attack(d,defense_wave(d));
    if(d->elapsed<attack.cue_ms || d->elapsed>=attack.settle_ms || p->locked_at>=0)return;
    bool defended=d->kind==DEFENSE_PARRY && (flags&DEFENSE_CONFIRM);
    if(d->kind==DEFENSE_GUARD)defended=(flags&DEFENSE_GUARD_MASK)==attack.direction;
    if(defended){
        p->locked_at=d->elapsed;
        d->defended_mask|=1<<seat;
    }
}
