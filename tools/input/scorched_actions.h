/* SPDX-License-Identifier: GPL-3.0-or-later
 * Historical semantic proposal (not used by the game or current test).
 * Active controller policy is in scorched_layout.h.
 * Semantic game actions, independent of OS, renderer and native key binding.
 * Unknown/transition context emits no actions. Menu bindings are proposals;
 * no claim that the original menu processes cursor or Return keys. */
#ifndef SCORCHED_ACTIONS_H
#define SCORCHED_ACTIONS_H
#include "scorched_pad.h"
typedef enum {SC_CONTEXT_UNKNOWN=0,SC_CONTEXT_MENU,SC_CONTEXT_GAMEPLAY} ScActionContext;
enum {
    SC_ACT_UP=1u<<0, SC_ACT_DOWN=1u<<1, SC_ACT_LEFT=1u<<2, SC_ACT_RIGHT=1u<<3,
    SC_ACT_ACCELERATE=1u<<4, SC_ACT_FIRE=1u<<5,
    SC_ACT_TRANSFORM=1u<<6, SC_ACT_HATCH=1u<<7, SC_ACT_MAP=1u<<8,
    SC_ACT_TURN=1u<<9, SC_ACT_CAMERA_PREV=1u<<10, SC_ACT_CAMERA_NEXT=1u<<11,
    SC_ACT_PAUSE=1u<<12, SC_ACT_CONFIRM=1u<<13, SC_ACT_BACK=1u<<14
};
typedef struct {
    uint32_t owner,held,previous_buttons;
    ScActionContext context;
    unsigned armed;
} ScActionState;
typedef struct {uint32_t held,pressed,released,pulses;} ScActions;
static inline uint32_t sc_actions_direction(uint32_t buttons){
    uint32_t actions=0;
    if(buttons&SP_UP)actions|=SC_ACT_UP;
    if(buttons&SP_DOWN)actions|=SC_ACT_DOWN;
    if(buttons&SP_LEFT)actions|=SC_ACT_LEFT;
    if(buttons&SP_RIGHT)actions|=SC_ACT_RIGHT;
    if((actions&(SC_ACT_UP|SC_ACT_DOWN))==(SC_ACT_UP|SC_ACT_DOWN))actions&=~(SC_ACT_UP|SC_ACT_DOWN);
    if((actions&(SC_ACT_LEFT|SC_ACT_RIGHT))==(SC_ACT_LEFT|SC_ACT_RIGHT))actions&=~(SC_ACT_LEFT|SC_ACT_RIGHT);
    return actions;
}
/* caller must supply verified game context and raw neutral-rearmed SDL3
 * state, not infer context from FPS or the absence of triangles.
 * No generated key events, OS injection or direct game-memory writes. */
static inline ScActions sc_actions_step(ScActionState *s,ScActionContext context,
    uint32_t owner,unsigned ready,uint32_t buttons){
    uint32_t previous=s->held,held=0,pulses=0;
    buttons&=SP_BUTTONS|SP_LT|SP_RT;
    if(!owner||!ready||(context!=SC_CONTEXT_MENU&&context!=SC_CONTEXT_GAMEPLAY)){
        *s=(ScActionState){0};
    }else{
        if(s->owner!=owner||s->context!=context){
            *s=(ScActionState){0};
            s->owner=owner;s->context=context;
        }
        if(!s->armed){
            if(!buttons)s->armed=1;
        }else{
            uint32_t down=buttons&~s->previous_buttons;
            held=sc_actions_direction(buttons);
            if(context==SC_CONTEXT_GAMEPLAY){
                if(buttons&SP_LT)held|=SC_ACT_ACCELERATE;
                if(buttons&SP_RT)held|=SC_ACT_FIRE;
                if(down&SP_SOUTH)pulses|=SC_ACT_TRANSFORM;
                if(down&SP_WEST)pulses|=SC_ACT_HATCH;
                if(down&SP_NORTH)pulses|=SC_ACT_MAP;
                if(down&SP_EAST)pulses|=SC_ACT_TURN;
                if(down&SP_LB)pulses|=SC_ACT_CAMERA_PREV;
                if(down&SP_RB)pulses|=SC_ACT_CAMERA_NEXT;
                if(down&SP_START)pulses|=SC_ACT_PAUSE;
                /* Simultaneous camera cycle commands cancel. */
                if((pulses&(SC_ACT_CAMERA_PREV|SC_ACT_CAMERA_NEXT))==
                    (SC_ACT_CAMERA_PREV|SC_ACT_CAMERA_NEXT))
                    pulses&=~(SC_ACT_CAMERA_PREV|SC_ACT_CAMERA_NEXT);
            }else{
                if(down&SP_SOUTH)pulses|=SC_ACT_CONFIRM;
                if(down&SP_EAST)pulses|=SC_ACT_BACK;
                /* Never confirm and cancel in the same frame. */
                if((pulses&(SC_ACT_CONFIRM|SC_ACT_BACK))==(SC_ACT_CONFIRM|SC_ACT_BACK))
                    pulses&=~(SC_ACT_CONFIRM|SC_ACT_BACK);
            }
            s->held=held;
        }
        s->previous_buttons=buttons;
    }
    return (ScActions){held,held&~previous,previous&~held,pulses};
}
/* Reference keyboard defaults only. These are documented mappings,
 * NOT a claim about the original game's internal input/action IDs.
 * Unknown menu, pause and camera-cycle bindings remain unresolved. */
static inline unsigned sc_action_default_vk(uint32_t action){
    switch(action){
    case SC_ACT_UP:return 0x26u;
    case SC_ACT_DOWN:return 0x28u;
    case SC_ACT_LEFT:return 0x25u;
    case SC_ACT_RIGHT:return 0x27u;
    case SC_ACT_ACCELERATE:return 0x10u;
    case SC_ACT_FIRE:return 0x11u;
    case SC_ACT_TRANSFORM:return 0x23u;
    case SC_ACT_HATCH:return 0x24u;
    case SC_ACT_MAP:return 0x09u;
    case SC_ACT_TURN:return 0x20u;
    default:return 0;
    }
}
#endif
