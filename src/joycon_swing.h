#ifndef SUGOROKU_JOYCON_SWING_H
#define SUGOROKU_JOYCON_SWING_H

#include <math.h>
#include <stdbool.h>

enum { JOYCON_PARRY_SWING=1, JOYCON_TIMBER_SWING=2 };

/* Raw right Joy-Con axes. Point the triggers toward the screen with the
 * buttons facing up. Pitch (Y) and yaw (Z) then follow the onscreen arrows. */
static inline char joycon_guard_direction(float x,float y,float z){
    float pitch=fabsf(y),yaw=fabsf(z);
    if(pitch>.5f && pitch>=1.2f*fmaxf(yaw,fabsf(x)))return y>0?'i':'k';
    if(yaw>.5f && yaw>=1.2f*fmaxf(pitch,fabsf(x)))return z>0?'l':'j';
    return 0;
}
typedef struct {
    float direction[3], last_direction[3];
    float angle;
    int samples, strong_samples, age_ms;
    bool fired;
} JoyconSwing;

/* joyconlib reports radians per second, with three 5 ms samples per report. */
static inline int joycon_swing_sample(JoyconSwing *s,float x,float y,float z){
    float speed=sqrtf(x*x+y*y+z*z);
    const float minimum_speed=3.5f*2/3;
    const float strong_speed=5.8f*2/3;
    if(s->age_ms<2000)s->age_ms+=5;
    float alignment=x*s->direction[0]+y*s->direction[1]+z*s->direction[2];
    if(!isfinite(speed) || speed<minimum_speed || (s->samples && alignment<speed*.55f)){
        s->samples=s->strong_samples=0;
        s->angle=0;
        s->fired=false;
    }
    if(!isfinite(speed) || speed<minimum_speed)return 0;
    if(!s->samples){
        s->direction[0]=x/speed;
        s->direction[1]=y/speed;
        s->direction[2]=z/speed;
    }
    if(s->fired)return 0;
    s->samples++;
    s->strong_samples=speed>=strong_speed?s->strong_samples+1:0;
    s->angle+=speed*.005f;
    if(s->strong_samples<3 || s->angle<.10f || s->age_ms<90)return 0;
    float previous=x*s->last_direction[0]+y*s->last_direction[1]+z*s->last_direction[2];
    bool return_stroke=s->age_ms<850 && previous < -speed*.40f;
    int event=JOYCON_PARRY_SWING;
    if(!return_stroke && s->age_ms>=320)event|=JOYCON_TIMBER_SWING;
    s->fired=true;
    s->age_ms=0;
    s->last_direction[0]=x/speed;
    s->last_direction[1]=y/speed;
    s->last_direction[2]=z/speed;
    return event;
}

#endif
