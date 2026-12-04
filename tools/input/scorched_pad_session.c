/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scorched_sdl3.h"
#include "scorched_pad_session.h"
#include "scorched_winmm.h"

static ScSdl3 pad;
static unsigned attempted,reported,last_id,last_armed,last_focus;
static wchar_t runtime_path[1024];
static ScWinmmPort native_port;
static unsigned native_selection_attempted;
/* Provisional physical button order only. Original four native action
 * meanings are not yet established. No semantic trigger assumption. */
static const ScLegacyButtonMap native_map={{SP_SOUTH,SP_EAST,SP_WEST,SP_NORTH}};

static void note(ScPadReport report,const char *kind,unsigned id,ScPadEdges e){
    if(report)report(kind,id,e.held,e.pressed,e.released);
}
void sc_pad_session_begin(ScPadReport report){
    if(attempted)return;
    ScPadEdges edges={0};
    attempted=1;
        DWORD n=GetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",runtime_path,
            (DWORD)(sizeof(runtime_path)/sizeof(runtime_path[0])));
        if(!n||n>=sizeof(runtime_path)/sizeof(runtime_path[0])){
            note(report,"unavailable",0,edges);return;
        }
        if(!sc_sdl3_init(&pad,runtime_path)){
            note(report,"init_failed",0,edges);return;
        }
        note(report,"ready",0,edges);
}
void sc_pad_session_begin_early(ScPadReport report){
    wchar_t enabled[4]={0};
    DWORD n=GetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",enabled,4);
    if(n==1u&&enabled[0]==L'1')sc_pad_session_begin(report);
}
void sc_pad_session_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    unsigned foreground=hwnd&&GetForegroundWindow()==hwnd&&!IsIconic(hwnd);
    ScPadEdges edges={0};
    if(!attempted&&foreground)sc_pad_session_begin(report);
    if(!pad.module)return;
    if(!sc_sdl3_poll(&pad,foreground,&edges))return;
    if(native_port.reserved)
        sc_winmm_update(&native_port,pad.id!=0,&pad.state,&native_map);
    if((pad.id!=last_id||pad.state.armed!=last_armed||foreground!=last_focus||
        edges.pressed||edges.released)&&reported<128u){
        ++reported;note(report,"sample",pad.id,edges);
    }
    last_id=pad.id;last_armed=pad.state.armed;last_focus=foreground;
}
int sc_pad_session_select_native(unsigned slot,ScPadReport report){
    if(native_selection_attempted)return 0;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot>=32u)return 0;
    native_selection_attempted=1;
    ScPadEdges edges={0};
    /* Enumerate once before capabilities are cached, even if the native
     * window has not become foreground yet. Never publish this first sample
     * as gameplay: immediately clear and require neutral rearming. */
    if(!sc_sdl3_poll(&pad,1,&edges))return 0;
    unsigned connected=pad.id!=0;
    if(!sc_sdl3_poll(&pad,0,&edges)||!connected)return 0;
    if(!sc_winmm_reserve(&native_port,slot))return 0;
    sc_winmm_update(&native_port,connected,&pad.state,&native_map);
    note(report,"native_selected",pad.id,(ScPadEdges){0});
    return 1;
}
int sc_pad_session_native_snapshot(void *window,unsigned *x,unsigned *y,unsigned *buttons,ScPadReport report){
    if(!x||!y||!buttons)return 0;
    *x=*y=SC_JOY_CENTER;*buttons=0;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||!native_port.reserved)return 0;
    sc_pad_session_tick(window,report);
    JOYINFOEX info;
    info.dwSize=sizeof(info);info.dwFlags=0x83;
    if(sc_winmm_poll(&native_port,native_port.slot,&info)!=JOYERR_NOERROR)return 0;
    *x=info.dwXpos;*y=info.dwYpos;*buttons=info.dwButtons;
    return 1;
}
void sc_pad_session_stop(ScPadReport report){
    if(pad.module){
        ScPadEdges edges={0};
        unsigned old_id=pad.id;
        if(!sc_sdl3_shutdown(&pad,&edges)){
            note(report,"foreign_thread_stop_ignored",old_id,edges);return;
        }
        note(report,"stopped",old_id,edges);
    }
    sc_winmm_release(&native_port);
    native_selection_attempted=0;
    attempted=reported=last_id=last_armed=last_focus=0;
}
