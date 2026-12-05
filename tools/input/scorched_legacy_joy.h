/* SPDX-License-Identifier: GPL-3.0-or-later
 * Pure SDL3 -> legacy joystick conversion. No OS calls or game modifications.
 * Axis limits are a proposed symmetric capability contract, not original
 * device calibration values. Four button assignments must be explicit. */
#ifndef SCORCHED_LEGACY_JOY_H
#define SCORCHED_LEGACY_JOY_H
#include "scorched_pad.h"
enum {SC_JOY_MIN=0,SC_JOY_CENTER=32767,SC_JOY_MAX=65534,SC_JOY_DEADZONE=8000};
typedef struct {uint32_t x,y,buttons;} ScLegacyJoy;
typedef struct {uint32_t source[4];} ScLegacyButtonMap;
static inline uint32_t sc_legacy_axis(int16_t input){
    int v=input;
    unsigned magnitude=(unsigned)(v<0?-v:v);
    if(magnitude<=SC_JOY_DEADZONE)return SC_JOY_CENTER;
    unsigned end=v<0?32768u:32767u;
    unsigned span=end-SC_JOY_DEADZONE;
    /* All products fit in unsigned 32-bit; round to nearest. */
    unsigned offset=((magnitude-SC_JOY_DEADZONE)*SC_JOY_CENTER+span/2u)/span;
    return v<0?SC_JOY_CENTER-offset:SC_JOY_CENTER+offset;
}
static inline uint32_t sc_legacy_direction(int16_t axis,uint32_t physical,uint32_t negative,uint32_t positive){
    unsigned n=(physical&negative)!=0,p=(physical&positive)!=0;
    if(n&&p)return SC_JOY_CENTER;
    if(n)return SC_JOY_MIN;
    if(p)return SC_JOY_MAX;
    return sc_legacy_axis(axis);
}
static inline int sc_legacy_map_valid(const ScLegacyButtonMap *map){
    if(!map)return 0;
    const uint32_t allowed=(SP_BUTTONS|SP_LT|SP_RT)&~(SP_UP|SP_DOWN|SP_LEFT|SP_RIGHT|SP_GUIDE);
    uint32_t used=0;
    for(unsigned i=0;i<4;i++){
        uint32_t v=map->source[i];
        if(v&&((v&~allowed)||(v&(v-1u))||(used&v)))return 0;
        used|=v;
    }
    return 1;
}
/* Returns a neutral snapshot for unavailable/unarmed input. The consumer
 * must decide connection status separately; neutral is not a fake device.
 * An invalid map returns failure and leaves only neutral output. */
static inline int sc_legacy_snapshot(const ScPadState *s,const ScLegacyButtonMap *map,ScLegacyJoy *out){
    if(!out)return 0;
    *out=(ScLegacyJoy){SC_JOY_CENTER,SC_JOY_CENTER,0};
    if(!sc_legacy_map_valid(map))return 0;
    if(!s||!s->owner||!s->armed)return 1;
    out->x=sc_legacy_direction(s->lx,s->physical,SP_LEFT,SP_RIGHT);
    out->y=sc_legacy_direction(s->ly,s->physical,SP_UP,SP_DOWN);
    uint32_t buttons=s->physical|(s->analog&(SP_LT|SP_RT));
    for(unsigned i=0;i<4;i++)if(buttons&map->source[i])out->buttons|=1u<<i;
    return 1;
}
#endif
