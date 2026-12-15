#include "npc.h"
#include <math.h>
#include <stdlib.h>
#include <limits.h>

static float distance_squared(float x,float y){return x*x+y*y;}
static InputState direction_to(float x,float z,float margin){
    return (InputState){.left=x < -margin,.right=x > margin,.up=z > margin,.down=z < -margin};
}

InputState npc_herbs(const HerbField *f,int seat){
    const HerbPlayer *p=&f->players[seat];
    float best=100,dx=-p->x*.15f,dz=-p->z*.15f,avoid_x=0,avoid_z=0;
    for(int i=0;i<HERB_ITEMS;i++){
        const FallingItem *o=&f->items[i];
        if(!o->active)continue;
        float x=o->x-p->x,z=o->z-p->z;
        float distance=distance_squared(x,z);
        if(o->bomb){
            if(o->height<=0 && o->fuse>1.15f && distance<2.1f){
                avoid_x-=x;avoid_z-=z;
            }
            continue;
        }
        float cost=distance*.35f+o->height*.55f-(herb_item_kind(f,o)==ITEM_LEAF?.5f:0);
        if(cost<best){best=cost;dx=x;dz=z;}
    }
    if(fabsf(avoid_x)+fabsf(avoid_z)>.02f)return direction_to(avoid_x,avoid_z,.10f);
    return direction_to(dx,dz,.14f);
}

InputState npc_arrows(const ArrowField *f,int seat){
    const ArrowPlayer *p=&f->players[seat];
    if(p->out)return (InputState){0};
    float dx=-p->x*.16f,dz=-p->z*.16f;
    for(int i=0;i<ARROW_SLOTS;i++){
        const ArrowDrop *a=&f->drops[i];
        float x=p->x-a->x,z=p->z-a->z;
        float distance=distance_squared(x,z);
        if(a->id && a->height>0 && a->height<2.6f && distance<2.6f){
            /* Targeted arrows spawn exactly over a player. Give the dodge a
               direction even if the arrow has no horizontal offset. */
            if(distance<.04f){
                if(fabsf(a->x)>.5f)x=a->x>0?-1:1;
                else x=(seat&1)?1:-1;
            }
            dx+=x*(3-a->height);
            dz+=z*(3-a->height);
        }
    }
    return direction_to(dx,dz,.24f);
}

InputState npc_timber(const TimberField *f,int seat){
    const TimberPlayer *p=&f->players[seat];
    float tolerance=.08f+.018f*(seat+p->swings%3);
    return (InputState){.confirm=p->swings<TIMBER_SWINGS && !p->busy &&
                       (fabsf(p->gauge-p->target)<tolerance || f->elapsed>TIMBER_LIMIT_SECONDS-1.3f)};
}

InputState npc_rope(const RopeField *f,int seat){
    if(f->phase!=ROPE_PLAY || f->active!=seat)return (InputState){0};
    const RopePlayer *p=&f->players[seat];
    float target=(f->target-50)*.01f*f->span+.16f*(seat-1);
    if(f->timer>ROPE_TURN_SECONDS*.75f){
        float cut;
        if(rope_aim(f,seat,&cut))return (InputState){.confirm=true};
    }
    if(fabsf(p->x-target)>.11f)return direction_to(target-p->x,0,.11f);
    RopePoint rope=rope_point(f,p->x/f->span+.5f);
    if(p->z>rope.z+.84f)return (InputState){.down=true};
    float cut;
    return (InputState){.down=fabsf(p->yaw)>.05f,
                       .confirm=fabsf(p->yaw)<=.05f && rope_aim(f,seat,&cut)};
}

static int npc_dodge(const DefenseState *d,int seat){
    const DefensePawn *p=&d->pawns[seat];
    if(!defense_dodge_unsafe(d,p->x,p->y,18))return 0;
    int best_x=p->x,best_y=p->y,best_distance=INT_MAX;
    for(int y=70;y<=930;y+=86)for(int x=70;x<=930;x+=86){
        if(defense_dodge_unsafe(d,x,y,48))continue;
        int dx=x-p->x,dy=y-p->y,distance=dx*dx+dy*dy;
        if(distance<best_distance){best_x=x;best_y=y;best_distance=distance;}
    }
    return defense_flags(direction_to(best_x-p->x,p->y-best_y,12));
}

int npc_defense(const DefenseState *d,int seat,uint32_t now){
    if(!(d->active_mask&(1<<seat)))return 0;
    int elapsed=(int)(now-d->started);
    int wave=defense_wave(d);
    DefenseAttack attack=defense_attack(d,wave);
    if(elapsed<attack.cue_ms || elapsed>=attack.settle_ms)return 0;
    if(d->kind==DEFENSE_DODGE)return npc_dodge(d,seat);
    if(d->defended_mask&(1<<seat))return 0;
    if((d->seed+17*wave+11*seat)%11==0)return 0;
    if(d->kind==DEFENSE_PARRY){
        int reacts=attack.cue_ms+125+(d->seed+29*seat+37*wave)%110;
        return elapsed>=reacts?DEFENSE_CONFIRM:0;
    }
    int reacts=attack.cue_ms+470+125*seat+(d->seed+63*wave)%350;
    return elapsed>=reacts?attack.direction:0;
}
