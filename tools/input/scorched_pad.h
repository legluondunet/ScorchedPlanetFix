/* SPDX-License-Identifier: GPL-3.0-or-later
 * Shared SDL3 semantic input state. No OS, game memory or keyboard injection. */
#ifndef SCORCHED_PAD_H
#define SCORCHED_PAD_H
#include <stdint.h>
enum {
    SP_SOUTH=1u<<0, SP_EAST=1u<<1, SP_WEST=1u<<2, SP_NORTH=1u<<3,
    SP_BACK=1u<<4, SP_GUIDE=1u<<5, SP_START=1u<<6,
    SP_LSTICK=1u<<7, SP_RSTICK=1u<<8, SP_LB=1u<<9, SP_RB=1u<<10,
    SP_UP=1u<<11, SP_DOWN=1u<<12, SP_LEFT=1u<<13, SP_RIGHT=1u<<14,
    SP_LT=1u<<15, SP_RT=1u<<16, SP_BUTTONS=(1u<<15)-1u
};
typedef struct {
    uint32_t id,buttons;
    int16_t lx,ly,rx,ry,lt,rt;
} ScPadSample;
typedef struct {
    uint32_t owner,held,analog;unsigned armed;
    /* Retain native axis precision and the physical D-pad separately from
     * digitized directions. Cleared on focus loss or controller change. */
    int16_t lx,ly,rx,ry;
    uint32_t physical;
} ScPadState;
typedef struct {uint32_t held,pressed,released;} ScPadEdges;
static inline uint32_t sc_pad_direction(int value,uint32_t old,uint32_t negative,uint32_t positive){
    if(value<=-((old&negative)?8000:12000))return negative;
    if(value>=((old&positive)?8000:12000))return positive;
    return 0;
}
static inline uint32_t sc_pad_trigger(int value,uint32_t old,uint32_t bit){
    return value>=((old&bit)?10000:16000)?bit:0;
}
static inline int sc_pad_neutral(const ScPadSample *p){
    return !(p->buttons&SP_BUTTONS)&&p->lx>-8000&&p->lx<8000&&
        p->ly>-8000&&p->ly<8000&&p->rx>-8000&&p->rx<8000&&
        p->ry>-8000&&p->ry<8000&&p->lt<10000&&p->rt<10000;
}
static inline ScPadEdges sc_pad_step(ScPadState *s,int foreground,const ScPadSample *p){
    uint32_t previous=s->held,next=0;
    if(!foreground||!p||!p->id){
        *s=(ScPadState){0};
    }else{
        if(s->owner!=p->id){
            *s=(ScPadState){0};
            s->owner=p->id;
        }
        if(!s->armed){
            if(sc_pad_neutral(p))s->armed=1;
        }else{
            uint32_t analog=sc_pad_direction(p->lx,s->analog,SP_LEFT,SP_RIGHT)|
                sc_pad_direction(p->ly,s->analog,SP_UP,SP_DOWN)|
                sc_pad_trigger(p->lt,s->analog,SP_LT)|sc_pad_trigger(p->rt,s->analog,SP_RT);
            s->analog=analog;
            s->lx=p->lx;s->ly=p->ly;s->rx=p->rx;s->ry=p->ry;
            s->physical=p->buttons&SP_BUTTONS;
            next=(p->buttons&SP_BUTTONS)|analog;
            /* A D-pad and a stick represent the same semantic direction.
             * Opposing directions cancel rather than fighting each other. */
            if((next&(SP_LEFT|SP_RIGHT))==(SP_LEFT|SP_RIGHT))next&=~(SP_LEFT|SP_RIGHT);
            if((next&(SP_UP|SP_DOWN))==(SP_UP|SP_DOWN))next&=~(SP_UP|SP_DOWN);
            s->held=next;
        }
    }
    return (ScPadEdges){next,next&~previous,previous&~next};
}
#endif
