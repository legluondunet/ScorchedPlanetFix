/* SPDX-License-Identifier: GPL-3.0-or-later
 * 3DFX diagnostic only. Keep the measurement independent of Win32 and
 * the game's memory layout so the same logic runs on synthetic samples. */
#ifndef SCORCHED_BIRD_PROBE_H
#define SCORCHED_BIRD_PROBE_H
#include <stdint.h>

enum { SC_WORKERS=24, SC_SOLDIERS=12, SC_FLYERS=SC_WORKERS+SC_SOLDIERS,
       SC_BIRD_STRIDE=0x160, SC_BIRD_WINDOW_MS=1200 };
typedef struct {
    uint32_t calls,turns,last,run,peak,mask;
} ScBirdContacts;
typedef struct {
    float x,y,z,fx,fz;
} ScBirdSample;
typedef struct {
    ScBirdContacts contact;
    ScBirdSample origin;
    uint32_t matrix,model,begin,samples;
    float max_r2,max_dy,min_dot;
} ScBirdTrack;

static inline unsigned sc_bird_slot(uint32_t actor,uint32_t workers,uint32_t soldiers){
    uint32_t w=actor-workers,s=actor-soldiers;
    if(w<SC_WORKERS*SC_BIRD_STRIDE&&w%SC_BIRD_STRIDE==0)return w/SC_BIRD_STRIDE;
    if(s<SC_SOLDIERS*SC_BIRD_STRIDE&&s%SC_BIRD_STRIDE==0)return SC_WORKERS+s/SC_BIRD_STRIDE;
    return SC_FLYERS;
}
static inline void sc_bird_contact(ScBirdContacts *c,uint32_t obstacle,uint32_t flags){
    ++c->calls;
    if(!obstacle||!(flags&0x1390u)){
        c->last=c->run=0;
        return;
    }
    ++c->turns;
    c->run=obstacle==c->last?c->run+1u:1u;
    c->last=obstacle;
    if(c->run>c->peak){c->peak=c->run;c->mask=flags;}
}
/* The native world wraps independently at 64 on X and Z. */
static inline float sc_bird_delta(float d){
    return d>32.f?d-64.f:d< -32.f?d+64.f:d;
}
static inline int sc_bird_valid(ScBirdSample p){
    return p.x>=0.f&&p.x<=64.f&&p.z>=0.f&&p.z<=64.f&&
           p.y>=-128.f&&p.y<=128.f&&p.fx>=-1.01f&&p.fx<=1.01f&&
           p.fz>=-1.01f&&p.fz<=1.01f;
}
static inline void sc_bird_sample(ScBirdTrack *t,uint32_t now,uint32_t matrix,
                                  uint32_t model,ScBirdSample p){
    if(!matrix||!sc_bird_valid(p)){*t=(ScBirdTrack){0};return;}
    if(!t->samples||t->matrix!=matrix||t->model!=model){
        *t=(ScBirdTrack){.origin=p,.matrix=matrix,.model=model,.begin=now,
                        .samples=1,.min_dot=1.f};
        return;
    }
    ++t->samples;
    float x=sc_bird_delta(p.x-t->origin.x),z=sc_bird_delta(p.z-t->origin.z);
    float r2=x*x+z*z,dy=p.y-t->origin.y;
    if(r2>t->max_r2)t->max_r2=r2;
    if(dy<0.f)dy=-dy;
    if(dy>t->max_dy)t->max_dy=dy;
    float dot=p.fx*t->origin.fx+p.fz*t->origin.fz;
    if(dot<t->min_dot)t->min_dot=dot;
}
static inline int sc_bird_tight(const ScBirdTrack *t){
    /* Require a substantial heading reversal within a small envelope.
     * A return to the start after a wide orbit is not a tight turn. */
    return t->samples>=8u&&t->min_dot<=-0.25f&&t->max_r2<=0.09f&&t->max_dy<=0.3f;
}
static inline int sc_bird_repeated(const ScBirdTrack *t){
    return t->contact.peak>=8u||t->contact.turns>=16u;
}
#endif
