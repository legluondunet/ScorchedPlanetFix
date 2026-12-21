/* SPDX-License-Identifier: GPL-3.0-or-later
 * Active shared controller policy. SDL state is already focus/owner rearmed.
 * Gesture state is reset by the caller on context, window or owner change. */
#ifndef SCORCHED_LAYOUT_H
#define SCORCHED_LAYOUT_H
#include "scorched_legacy_joy.h"

enum {
    SC_LAYOUT_TARGET=1u<<17, SC_LAYOUT_WEAPON_NEXT=1u<<18,
    SC_LAYOUT_WEAPON_PREV=1u<<19, SC_LAYOUT_ITEM_NEXT=1u<<20,
    SC_LAYOUT_ITEM_PREV=1u<<21
};
enum {SC_LAYOUT_LONG_MS=450, SC_LAYOUT_WEAPON_COUNT=10};
typedef struct {uint32_t started;unsigned held,long_sent;} ScLayoutPress;
typedef struct {
    uint32_t previous_physical;
    unsigned target_held;
    ScLayoutPress weapon,item;
} ScLayoutState;

/* A hold produces exactly one previous action; a short release produces
 * exactly one next action. Unsigned subtraction tolerates tick wrap. */
static inline unsigned sc_layout_press(ScLayoutPress *p,unsigned held,uint32_t now,
                                      unsigned next,unsigned prev){
    if(held){
        if(!p->held){p->held=1;p->started=now;p->long_sent=0;}
        if(!p->long_sent&&now-p->started>=SC_LAYOUT_LONG_MS){p->long_sent=1;return prev;}
        return 0;
    }
    if(!p->held)return 0;
    unsigned result=p->long_sent?0:(now-p->started>=SC_LAYOUT_LONG_MS?prev:next);
    *p=(ScLayoutPress){0};
    return result;
}
static inline unsigned sc_layout_target(ScLayoutState *s,int x,int y){
    int threshold=s->target_held?10000:16000;
    unsigned active=x<=-threshold||x>=threshold||y<=-threshold||y>=threshold;
    unsigned edge=active&&!s->target_held;
    s->target_held=active;
    return edge?SC_LAYOUT_TARGET:0;
}
/* Use the physical D-pad, not the combined digitized left stick. */
static inline unsigned sc_layout_gameplay(ScLayoutState *s,const ScPadState *pad,
                                         unsigned pressed,uint32_t now){
    uint32_t physical=pad->physical;
    unsigned edge=physical&~s->previous_physical;
    s->previous_physical=physical;
    unsigned result=pressed&(SP_RB|SP_RSTICK|SP_WEST|SP_NORTH);
    if((physical&(SP_UP|SP_DOWN))!=(SP_UP|SP_DOWN))result|=edge&(SP_UP|SP_DOWN);
    result|=sc_layout_target(s,pad->rx,pad->ry);
    result|=sc_layout_press(&s->weapon,pad->held&SP_LT,now,SC_LAYOUT_WEAPON_NEXT,SC_LAYOUT_WEAPON_PREV);
    result|=sc_layout_press(&s->item,physical&SP_LB,now,SC_LAYOUT_ITEM_NEXT,SC_LAYOUT_ITEM_PREV);
    return result;
}
/* Independent steering, acceleration (R2) and fire (Cross).
 * A release and a second R2 press reach the original game's acceleration
 * handler unchanged, including while the stick or fire is held. */
static const ScLegacyButtonMap sc_layout_native_map={{SP_SOUTH,SP_RT,0,0}};
static inline unsigned sc_layout_stick_active(const ScPadState *pad){
    return sc_legacy_axis(pad->lx)!=SC_JOY_CENTER||sc_legacy_axis(pad->ly)!=SC_JOY_CENTER;
}
static inline ScPadState sc_layout_native(const ScPadState *pad){
    ScPadState native=*pad;
    native.physical&=~(SP_UP|SP_DOWN|SP_LEFT|SP_RIGHT);
    return native;
}
static inline unsigned sc_layout_weapon_index(unsigned current,unsigned previous){
    if(current>=SC_LAYOUT_WEAPON_COUNT)return previous?SC_LAYOUT_WEAPON_COUNT-1u:0u;
    return (current+(previous?SC_LAYOUT_WEAPON_COUNT-1u:1u))%SC_LAYOUT_WEAPON_COUNT;
}
#endif
