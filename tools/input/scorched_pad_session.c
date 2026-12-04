/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scorched_sdl3.h"
#include "scorched_pad_session.h"
#include "scorched_native_winmm.h"
#include "scorched_winmm_binding.h"

static ScSdl3 pad;
static unsigned attempted,reported,last_id,last_armed,last_focus;
static wchar_t runtime_path[1024];
static ScWinmmPort native_port;
static unsigned native_selection_attempted;
static unsigned native_requested,native_route_decided,native_route_active;
static ScWinmmBinding binding;
static ScNativeWinmm binding_original;
static HWND binding_window,escape_window;
static unsigned escape_owner,escape_pending,escape_reports;
static ScPadReport binding_report;
static unsigned binding_attempted,binding_installed,binding_live,binding_seen_count,binding_late,binding_seen_caps,binding_seen_poll;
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
    if(n==1u&&enabled[0]==L'1'){
        native_requested=1;
        sc_pad_session_begin(report);
    }
}
void sc_pad_session_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    if(binding_live)binding_window=hwnd;
    unsigned foreground=hwnd&&GetForegroundWindow()==hwnd&&!IsIconic(hwnd);
    ScPadEdges edges={0};
    if(!attempted&&foreground)sc_pad_session_begin(report);
    if(!pad.module)return;
    if(!sc_sdl3_poll(&pad,foreground,&edges)){escape_pending=0;return;}
    if(!foreground||!pad.state.armed||!native_route_active||!binding_live||
       (escape_pending&&(escape_owner!=pad.id||escape_window!=hwnd)))escape_pending=0;
    if(foreground&&pad.state.armed&&native_route_active&&binding_live&&(edges.pressed&SP_START)){
        escape_pending=1;escape_owner=pad.id;escape_window=hwnd;
    }
    if(native_port.reserved)
        sc_winmm_update(&native_port,pad.id!=0,&pad.state,&native_map);
    if((pad.id!=last_id||pad.state.armed!=last_armed||foreground!=last_focus||
        edges.pressed||edges.released)&&reported<128u){
        ++reported;note(report,"sample",pad.id,edges);
    }
    last_id=pad.id;last_armed=pad.state.armed;last_focus=foreground;
}
/* Only the outer renderer boundary may consume a Start edge. A queued
 * game-window Escape pair follows the ordinary message path, without
 * synchronous re-entry into the guest callback or system-wide key events. */
void sc_pad_session_outer_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    sc_pad_session_tick(window,report);
    if(!escape_pending)return;
    escape_pending=0;
    if(!native_route_active||!binding_live||!pad.state.armed||
       !hwnd||hwnd!=escape_window||pad.id!=escape_owner||
       GetForegroundWindow()!=hwnd||IsIconic(hwnd))return;
    BOOL down=PostMessageA(hwnd,WM_KEYDOWN,VK_ESCAPE,(LPARAM)0x00010001u);
    BOOL up=down?PostMessageA(hwnd,WM_KEYUP,VK_ESCAPE,(LPARAM)0xC0010001u):FALSE;
    if(escape_reports<32u){
        ++escape_reports;
        note(report,down&&up?"escape_queued":"escape_queue_failed",pad.id,(ScPadEdges){0});
    }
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

/* Opt-in SDL mode: prefer the mapped SDL controller before the game caches
 * capabilities. Expose exactly one slot through these three game-local
 * calls, never combine native and SDL samples. If SDL is absent, preserve
 * the complete original WinMM route. Freeze this choice until teardown. */
UINT sc_pad_native_count(const ScNativeWinmm *original,ScPadReport report){
    if(!original||!original->count||!original->caps||!original->poll)return 0;
    if(!native_requested||!pad.module||pad.thread!=GetCurrentThreadId())
        return original->count();
    if(native_route_decided)return native_route_active?1u:original->count();
    native_route_decided=1;
    if(!sc_pad_session_select_native(0,report)){
        UINT count=original->count();
        note(report,"native_route_no_sdl",count,(ScPadEdges){0});
        return count;
    }
    native_route_active=1;
    note(report,"native_route_sdl",0,(ScPadEdges){0});
    return 1;
}
MMRESULT sc_pad_native_caps(const ScNativeWinmm *original,UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    if(!native_route_active)return original&&original->caps?original->caps(slot,caps,size):MMSYSERR_NODRIVER;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot!=0)return JOYERR_PARMS;
    return sc_winmm_caps(&native_port,0,caps,size);
}
MMRESULT sc_pad_native_poll(const ScNativeWinmm *original,void *window,UINT slot,LPJOYINFOEX info,ScPadReport report){
    if(!native_route_active)return original&&original->poll?original->poll(slot,info):MMSYSERR_NODRIVER;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot!=0||!info||info->dwSize!=sizeof(*info))
        return JOYERR_PARMS;
    if(info->dwFlags!=0&&info->dwFlags!=0x83)return JOYERR_PARMS;
    sc_pad_session_tick(window,report);
    return sc_winmm_poll(&native_port,slot,info);
}


/* The exact legacy import contract is observed, not inferred from SDL
 * events. A first capability/position call before count is evidence of
 * late attachment; do not switch routes for that session. */
static UINT WINAPI sc_bound_count(void){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.count();
    unsigned first=!binding_seen_count;
    binding_seen_count=1;
    UINT result=binding_late?binding_original.count():sc_pad_native_count(&binding_original,binding_report);
    if(first)note(binding_report,"native_call_count",result,(ScPadEdges){0});
    return result;
}
static MMRESULT WINAPI sc_bound_caps(UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.caps(slot,caps,size);
    if(!binding_seen_count&&!binding_late){
        binding_late=1;note(binding_report,"native_binding_late",0,(ScPadEdges){0});
    }
    if(!binding_seen_caps){binding_seen_caps=1;note(binding_report,"native_call_caps",(unsigned)slot,(ScPadEdges){0});}
    return sc_pad_native_caps(&binding_original,slot,caps,size);
}
static MMRESULT WINAPI sc_bound_poll(UINT slot,LPJOYINFOEX info){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.poll(slot,info);
    if(!binding_seen_count&&!binding_late){
        binding_late=1;note(binding_report,"native_binding_late",0,(ScPadEdges){0});
    }
    if(!binding_seen_poll){binding_seen_poll=1;note(binding_report,"native_call_poll",slot,(ScPadEdges){0});}
    return sc_pad_native_poll(&binding_original,binding_window,slot,info,binding_report);
}
void sc_pad_session_begin_game(void *window,ScPadReport report){
    sc_pad_session_begin_early(report);
    if(!native_requested||!pad.module||pad.thread!=GetCurrentThreadId()||binding_attempted)return;
    binding_attempted=1;
    binding_report=report;
    binding_window=(HWND)window;
    HMODULE exe=GetModuleHandleW(NULL),winmm=GetModuleHandleW(L"winmm.dll"),self=NULL;
    if(!winmm||!sc_find_game_winmm((unsigned char*)exe,&binding)){
        note(report,"native_binding_imports_unavailable",0,(ScPadEdges){0});return;
    }
    static const char *const names[3]={"joyGetNumDevs","joyGetDevCapsA","joyGetPosEx"};
    for(unsigned i=0;i<3;i++){
        binding.original[i]=(DWORD)(uintptr_t)GetProcAddress(winmm,names[i]);
        if(!binding.original[i]||*binding.slot[i]!=binding.original[i]){
            note(report,"native_binding_original_mismatch",i,(ScPadEdges){0});return;
        }
    }
    binding_original.count=(UINT (WINAPI *)(void))(uintptr_t)binding.original[0];
    binding_original.caps=(MMRESULT (WINAPI *)(UINT_PTR,LPJOYCAPSA,UINT))(uintptr_t)binding.original[1];
    binding_original.poll=(MMRESULT (WINAPI *)(UINT,LPJOYINFOEX))(uintptr_t)binding.original[2];
    binding.replacement[0]=(DWORD)(uintptr_t)sc_bound_count;
    binding.replacement[1]=(DWORD)(uintptr_t)sc_bound_caps;
    binding.replacement[2]=(DWORD)(uintptr_t)sc_bound_poll;
    /* Keep wrapper code resident even if teardown cannot restore an IAT
     * slot. No hook remains active after the session is stopped. */
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                         (LPCWSTR)(uintptr_t)sc_bound_count,&self)||
       !sc_change_game_winmm(&binding,1)){
        note(report,"native_binding_install_failed",0,(ScPadEdges){0});return;
    }
    binding_installed=binding_live=1;
    note(report,"native_binding_installed",3,(ScPadEdges){0});
}
static void sc_stop_game_binding(ScPadReport report){
    binding_live=0;
    binding_window=NULL;
    if(binding_installed){
        if(!sc_change_game_winmm(&binding,0)){
            note(report,"native_binding_restore_failed_passthrough",0,(ScPadEdges){0});
            return;
        }
        binding_installed=0;
        note(report,"native_binding_restored",3,(ScPadEdges){0});
    }
    binding_attempted=binding_seen_count=binding_late=binding_seen_caps=binding_seen_poll=0;
    binding_report=NULL;
}

void sc_pad_session_stop(ScPadReport report){
    if(pad.module&&pad.thread!=GetCurrentThreadId()){
        note(report,"foreign_thread_stop_ignored",pad.id,(ScPadEdges){0});return;
    }
    sc_stop_game_binding(report);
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
    native_requested=native_route_decided=native_route_active=0;
    escape_pending=escape_owner=escape_reports=0;escape_window=NULL;
    attempted=reported=last_id=last_armed=last_focus=0;
}
