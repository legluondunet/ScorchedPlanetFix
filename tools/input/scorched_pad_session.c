/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scorched_sdl3.h"
#include "scorched_pad_session.h"

static ScSdl3 pad;
static unsigned attempted,reported,last_id,last_armed,last_focus;
static wchar_t runtime_path[1024];

static void note(ScPadReport report,const char *kind,unsigned id,ScPadEdges e){
    if(report)report(kind,id,e.held,e.pressed,e.released);
}
void sc_pad_session_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    unsigned foreground=hwnd&&GetForegroundWindow()==hwnd&&!IsIconic(hwnd);
    ScPadEdges edges={0};
    if(!attempted){
        if(!foreground)return;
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
    if(!pad.module)return;
    if(!sc_sdl3_poll(&pad,foreground,&edges))return;
    if((pad.id!=last_id||pad.state.armed!=last_armed||foreground!=last_focus||
        edges.pressed||edges.released)&&reported<128u){
        ++reported;note(report,"sample",pad.id,edges);
    }
    last_id=pad.id;last_armed=pad.state.armed;last_focus=foreground;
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
    attempted=reported=last_id=last_armed=last_focus=0;
}
