/* SPDX-License-Identifier: GPL-3.0-or-later
 * 3DFX flight trial. Keep the measurements and geometry independent of Win32 and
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

/* Keep the actual contact streak independent of the log window boundary. */
typedef struct { uint32_t obstacle,run; float ticks; } ScBirdStreak;
static inline int sc_bird_stuck(ScBirdStreak *s,uint32_t hit,uint32_t flags,float dt){
    if(!hit||flags!=0x80u||!(dt>=0.f&&dt<=8.f)){*s=(ScBirdStreak){0};return 0;}
    if(hit!=s->obstacle)*s=(ScBirdStreak){.obstacle=hit};
    ++s->run;
    /* Eight nominal 60 Hz updates correspond to 1.6 engine ticks.
     * Limit the contribution of a single stall to one 30 Hz update. */
    if(s->ticks<1.6f)s->ticks+=dt<0.4f?dt:0.4f;
    return dt>0.f&&s->ticks>=1.59999f;
}

/* The native response has just put the matrix origin at top + 0.075.
 * The collision query tests the transformed sphere centre, including
 * equality at top + radius. Clear it by 0.005, never lower the bird
 * or allow a displacement larger than the original clearance. */
static inline float sc_bird_lift(const float *m,const float *center,float radius,float top){
    /* Exact binary32 0.1 on x87 as well as SSE. */
    if(radius!=0x1.99999ap-4f||!(top>=-128.f&&top<=128.f))return 0.f;
    float error=m[13]-(top+0.075f);
    if(!(error>=-0.0001f&&error<=0.0001f))return 0.f;
    float offset=0.f;
    for(unsigned i=0;i<3;i++){
        float axis=m[4*i+1],c=center[i];
        if(!(axis>=-1.01f&&axis<=1.01f&&c>=-radius&&c<=radius))return 0.f;
        offset+=axis*c;
    }
    float lift=top+radius+0.005f-offset-m[13];
    return lift>0.f&&lift<=0.075f?lift:0.f;
}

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
