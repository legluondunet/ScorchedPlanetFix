/* SPDX-License-Identifier: GPL-3.0-or-later
 * Local WinMM ABI adapter for the verified Scorched Planet joystick contract.
 * No global virtual device, API hook, game-memory modification or OS calls.
 * Caller owns the reserved logical slot and supplies live SDL state.
 */
#ifndef SCORCHED_WINMM_H
#define SCORCHED_WINMM_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "scorched_legacy_joy.h"

_Static_assert(sizeof(JOYCAPSA)==404,"Scorched expects JOYCAPSA size 404");
_Static_assert(sizeof(JOYINFOEX)==52,"Scorched expects JOYINFOEX size 52");
_Static_assert((JOY_RETURNX|JOY_RETURNY|JOY_RETURNBUTTONS)==0x83,"Scorched poll flags");

typedef struct {
    unsigned reserved,connected;
    UINT slot;
    ScLegacyJoy value;
} ScWinmmPort;

static inline void sc_winmm_release(ScWinmmPort *port){
    *port=(ScWinmmPort){0,0,0,{SC_JOY_CENTER,SC_JOY_CENTER,0}};
}
/* Explicit reservation only; the future integration must choose a free
 * logical slot BEFORE the original game caches joystick capabilities.
 * Never implicitly replace another physical WinMM joystick. */
static inline int sc_winmm_reserve(ScWinmmPort *port,UINT slot){
    if(!port||port->reserved||slot>=32u)return 0;
    sc_winmm_release(port);
    port->slot=slot;port->reserved=1;
    return 1;
}
/* Device availability and armed gameplay state are different. An attached
 * pad with lost focus can still be present, but its output must be neutral.
 * Unplugged active polling is successful and neutral only for this owned
 * slot, because the legacy caller otherwise retains stale axes/buttons.
 * A discovery probe still reports unplugged. */
static inline int sc_winmm_update(ScWinmmPort *port,unsigned connected,
                                  const ScPadState *state,const ScLegacyButtonMap *map){
    if(!port||!port->reserved)return 0;
    ScLegacyJoy sample;
    int ok=sc_legacy_snapshot(connected?state:NULL,map,&sample);
    port->value=sample;
    port->connected=connected!=0&&ok;
    return ok;
}
static inline MMRESULT sc_winmm_caps(const ScWinmmPort *port,UINT slot,JOYCAPSA *caps,UINT size){
    if(!port||!port->reserved||slot!=port->slot)return JOYERR_PARMS;
    if(!caps||size!=sizeof(*caps))return JOYERR_PARMS;
    /* Stable range even when the device is unplugged; capabilities are
     * cached by both game executables and must not track physical devices. */
    volatile unsigned char *bytes=(volatile unsigned char*)caps;
    for(unsigned i=0;i<sizeof(*caps);i++)bytes[i]=0;
    static const char name[]="ScorchedPlanetFix SDL3";
    for(unsigned i=0;i<sizeof(name);i++)caps->szPname[i]=name[i];
    caps->wXmin=caps->wYmin=SC_JOY_MIN;caps->wXmax=caps->wYmax=SC_JOY_MAX;
    caps->wNumButtons=caps->wMaxButtons=4;
    caps->wNumAxes=caps->wMaxAxes=2;
    return JOYERR_NOERROR;
}
static inline MMRESULT sc_winmm_poll(const ScWinmmPort *port,UINT slot,JOYINFOEX *info){
    if(!port||!port->reserved||slot!=port->slot||!info||info->dwSize!=sizeof(*info))
        return JOYERR_PARMS;
    DWORD flags=info->dwFlags;
    if(flags==0)return port->connected?JOYERR_NOERROR:JOYERR_UNPLUGGED;
    if(flags!=(JOY_RETURNX|JOY_RETURNY|JOY_RETURNBUTTONS))return JOYERR_PARMS;
    /* Write only requested fields, plus the corresponding button number.
     * No unsupported Z/R/U/V/POV data or arbitrary memory writes. */
    ScLegacyJoy sample=port->connected?port->value:
        (ScLegacyJoy){SC_JOY_CENTER,SC_JOY_CENTER,0};
    info->dwXpos=sample.x;info->dwYpos=sample.y;
    info->dwButtons=sample.buttons;info->dwButtonNumber=0;
    for(unsigned i=0;i<4;i++)if(sample.buttons&(1u<<i)){
        info->dwButtonNumber=i+1;break;
    }
    return JOYERR_NOERROR;
}
#endif
