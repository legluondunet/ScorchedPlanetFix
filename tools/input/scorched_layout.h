/* SPDX-License-Identifier: GPL-3.0-or-later
 * Active shared controller policy. SDL state is already focus/owner rearmed.
 * Gesture state is reset by the caller on context, window or owner change. */
#ifndef SCORCHED_LAYOUT_H
#define SCORCHED_LAYOUT_H
#include "scorched_legacy_joy.h"

enum {SC_LAYOUT_TARGET=1u<<17, SC_LAYOUT_WEAPON_COUNT=10};
typedef struct {
    uint32_t previous_physical;
    unsigned target_held;
} ScLayoutState;

static inline unsigned sc_layout_target(ScLayoutState *s,int x,int y){
    int threshold=s->target_held?10000:16000;
    unsigned active=x<=-threshold||x>=threshold||y<=-threshold||y>=threshold;
    unsigned edge=active&&!s->target_held;
    s->target_held=active;
    return edge?SC_LAYOUT_TARGET:0;
}
/* Use the physical D-pad, not the combined digitized left stick. */
static inline unsigned sc_layout_gameplay(ScLayoutState *s,const ScPadState *pad,
                                         unsigned pressed){
    uint32_t physical=pad->physical;
    unsigned edge=physical&~s->previous_physical;
    s->previous_physical=physical;
    unsigned result=pressed&(SP_RB|SP_RSTICK|SP_WEST|SP_NORTH|SP_LB);
    result|=edge&(SP_UP|SP_LEFT|SP_RIGHT);
    result|=sc_layout_target(s,pad->rx,pad->ry);
    return result;
}
/* Independent steering, acceleration (R2) and fire (Cross).
 * A release and a second R2 press reach the original game's acceleration
 * handler unchanged, including while the stick or fire is held. */
static const ScLegacyButtonMap sc_layout_native_map={{SP_SOUTH,SP_RT,0,0}};
/* Opt-in alternative: R2 fires, Cross accelerates. The engine receives
 * the same native fire and acceleration bits, including release/repress. */
static const ScLegacyButtonMap sc_layout_swapped_map={{SP_RT,SP_SOUTH,0,0}};
static inline const ScLegacyButtonMap *sc_layout_button_map(unsigned swapped){
    return swapped?&sc_layout_swapped_map:&sc_layout_native_map;
}
static inline unsigned sc_layout_stick_active(const ScPadState *pad){
    return sc_legacy_axis(pad->lx)!=SC_JOY_CENTER||sc_legacy_axis(pad->ly)!=SC_JOY_CENTER;
}
static inline ScPadState sc_layout_native(const ScPadState *pad){
    ScPadState native=*pad;
    native.physical&=~(SP_UP|SP_DOWN|SP_LEFT|SP_RIGHT);
    return native;
}
static inline unsigned sc_layout_weapon_index(unsigned current){
    if(current>=SC_LAYOUT_WEAPON_COUNT)return 0u;
    return (current+1u)%SC_LAYOUT_WEAPON_COUNT;
}
#endif
