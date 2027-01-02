/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the production session using a deterministic SDL transport and
 * window focus fixture. Real Windows ABI, no physical pad or game assets.
 * The actual SDL loader remains covered by the separate lifecycle smoke. */
#include "scorched_sdl3.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static ScPadSample sample;
static unsigned foreground, minimized, polls, initializations, shutdowns;
static HWND fixture_window(void){return (HWND)(uintptr_t)1;}
static HWND fixture_foreground(void){return foreground?fixture_window():NULL;}
static BOOL fixture_iconic(HWND h){assert(h==fixture_window());return (BOOL)minimized;}
static unsigned escape_down,escape_up,extra_down,extra_up,pointer_moves,pointer_down,pointer_up;
static unsigned hatch_down,turn_down,target_down,lock_down,map_down,drop_down;
static unsigned weapon_down,last_weapon,item_next,item_prev;
static unsigned save_left,save_right,save_key_up;
static unsigned vk_expected_key,vk_expected_scan,vk_down,vk_up;
static DWORD fixture_now=100;
static DWORD fixture_tick(void){return fixture_now;}
static BOOL fixture_frequency(LARGE_INTEGER *q){q->QuadPart=10000000;return TRUE;}
static BOOL fixture_counter(LARGE_INTEGER *q){q->QuadPart=(LONGLONG)fixture_now*10000;return TRUE;}
static POINT fixture_cursor={100,100};
static BOOL fixture_get_cursor(LPPOINT p){*p=fixture_cursor;return TRUE;}
static BOOL fixture_screen(HWND h,LPPOINT p){assert(h==fixture_window());(void)p;return TRUE;}
static BOOL fixture_rect(HWND h,LPRECT r){assert(h==fixture_window());*r=(RECT){0,0,640,480};return TRUE;}
static BOOL fixture_set_cursor(int x,int y){fixture_cursor=(POINT){x,y};++pointer_moves;return TRUE;}
static SHORT fixture_async(int key){(void)key;return 0;}
static UINT fixture_mapvk(UINT key,UINT type){assert(key=='T'&&type==4u);return 0x14;}
static BOOL fixture_post(HWND h,UINT msg,WPARAM key,LPARAM flags){
    assert(h==fixture_window()&&foreground&&!minimized);
    if(msg==WM_LBUTTONDOWN){assert(key==MK_LBUTTON);++pointer_down;return TRUE;}
    if(msg==WM_LBUTTONUP){assert(!key);++pointer_up;return TRUE;}
    if(vk_expected_key){
        assert(key==vk_expected_key);
        if(msg==WM_KEYDOWN){
            assert((DWORD)flags==((vk_expected_scan<<16)|1u));++vk_down;
        }else{
            assert(msg==WM_KEYUP&&(DWORD)flags==((vk_expected_scan<<16)|0xC0000001u));++vk_up;
        }
        return TRUE;
    }
    if(key==VK_LEFT||key==VK_RIGHT){
        DWORD expected=(key==VK_LEFT?0x014B0000u:0x014D0000u);
        if(msg==WM_KEYDOWN){
            assert((DWORD)flags==(expected|1u));
            if(key==VK_LEFT)++save_left;else ++save_right;
        }else{
            assert(msg==WM_KEYUP&&(DWORD)flags==(expected|0xC0000001u));
            ++save_key_up;
        }
    }else if(key==VK_ESCAPE){
        if(msg==WM_KEYDOWN){assert((DWORD)flags==0x00010001u);++escape_down;}
        else{assert(msg==WM_KEYUP&&(DWORD)flags==0xC0010001u);++escape_up;}
    }else{
        assert(key==VK_HOME||key==VK_END||key==VK_TAB||key==VK_SPACE||
            key==VK_RETURN||key=='T'||key=='L'||(key>='0'&&key<='9')||
            key==VK_OEM_4||key==VK_OEM_6);
        if(msg==WM_KEYDOWN){
            ++extra_down;
            if(key==VK_HOME)++hatch_down;
            if(key==VK_SPACE)++turn_down;
            if(key=='T')++target_down;
            if(key=='L')++lock_down;
            if(key==VK_TAB)++map_down;
            if(key==VK_RETURN)++drop_down;
            if(key>='0'&&key<='9'){
                ++weapon_down;last_weapon=(unsigned)(key-'0');
                assert(((DWORD)flags&0x00ff0000u)==((last_weapon?last_weapon+1u:0x0Bu)<<16));
            }
            if(key==VK_OEM_4)++item_prev;
            if(key==VK_OEM_6)++item_next;
        }
        else{assert(msg==WM_KEYUP);++extra_up;}
    }
    return TRUE;
}
#define GetTickCount fixture_tick
#define QueryPerformanceCounter fixture_counter
#define QueryPerformanceFrequency fixture_frequency
#define PostMessageA fixture_post
#define GetCursorPos fixture_get_cursor
#define ScreenToClient fixture_screen
#define ClientToScreen fixture_screen
#define GetClientRect fixture_rect
#define SetCursorPos fixture_set_cursor
#define GetAsyncKeyState fixture_async
#define MapVirtualKeyA fixture_mapvk
#define GetForegroundWindow fixture_foreground
#define IsIconic fixture_iconic
#include "scorched_pad_session.c"
#undef GetForegroundWindow
#undef IsIconic
#undef GetTickCount
#undef QueryPerformanceCounter
#undef QueryPerformanceFrequency
#undef PostMessageA
#undef GetCursorPos
#undef ScreenToClient
#undef ClientToScreen
#undef GetClientRect
#undef SetCursorPos
#undef GetAsyncKeyState
#undef MapVirtualKeyA

int sc_sdl3_init(ScSdl3 *s,const wchar_t *path){
    assert(path&&lstrcmpW(path,L"C:\\test\\SDL3.dll")==0);
    assert(!s->module);
    *s=(ScSdl3){0};
    s->module=(HMODULE)(uintptr_t)1;
    s->thread=GetCurrentThreadId();
    ++initializations;return 1;
}
int sc_sdl3_poll(ScSdl3 *s,int active,ScPadEdges *out){
    assert(s->module&&s->thread==GetCurrentThreadId());
    ++polls;
    if(active)s->id=sample.id;
    *out=sc_pad_step(&s->state,active,active&&sample.id?&sample:NULL);
    return 1;
}
int sc_sdl3_controller_type(ScSdl3 *s){return s->module&&s->id?5:0;}
unsigned sc_sdl3_controller_label(ScSdl3 *s,char out[SC_CONTROLLER_LABEL_MAX+1]){
    out[0]=0;
    if(!s->module||!s->id)return 0;
    sc_controller_label(out,5,NULL);return 1;
}
int sc_sdl3_shutdown(ScSdl3 *s,ScPadEdges *out){
    assert(s->module&&s->thread==GetCurrentThreadId());
    *out=sc_pad_step(&s->state,0,NULL);
    *s=(ScSdl3){0};++shutdowns;return 1;
}
static void expect(int available,unsigned x,unsigned y,unsigned buttons){
    unsigned a=9,b=9,c=9;
    assert(sc_pad_session_native_snapshot(fixture_window(),&a,&b,&c,NULL)==available);
    assert(a==x&&b==y&&c==buttons);
}

static UINT real_count;
static MMRESULT real_result[32];
static unsigned real_calls,real_caps_calls;
static UINT WINAPI fixture_count(void){return real_count;}
static MMRESULT WINAPI fixture_caps(UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    (void)slot;(void)caps;(void)size;++real_caps_calls;return MMSYSERR_NODRIVER;
}
static MMRESULT WINAPI fixture_poll(UINT slot,LPJOYINFOEX info){
    assert(info&&slot<32u);++real_calls;return real_result[slot];
}
static const ScNativeWinmm original_api={fixture_count,fixture_caps,fixture_poll};
static void test_route(void){
    JOYCAPSA caps;
    JOYINFOEX info={0};
    info.dwSize=sizeof(info);
    /* Default/off preserves native hardware, including a nonzero slot. */
    sample=(ScPadSample){0};
    real_count=2;real_result[0]=JOYERR_UNPLUGGED;real_result[1]=JOYERR_NOERROR;
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",NULL));
    sc_pad_session_tick(fixture_window(),NULL);
    assert(sc_pad_native_count(&original_api,NULL)==2&&!native_route_active);
    assert(sc_pad_native_caps(&original_api,0,&caps,sizeof(caps))==MMSYSERR_NODRIVER&&real_caps_calls==1);
    assert(sc_pad_native_poll(&original_api,fixture_window(),1,&info,NULL)==JOYERR_NOERROR);
    sample.id=10;
    assert(sc_pad_native_count(&original_api,NULL)==2&&real_calls==1);
    sc_pad_session_stop(NULL);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",L"1"));

    /* A mapped SDL pad and a connected native joystick coexist, as in the
     * physical Wine test. SDL owns one slot, not a second virtual device. */
    sc_pad_session_begin_early(NULL);
    assert(sc_pad_native_count(&original_api,NULL)==1);
    assert(sc_pad_native_count(&original_api,NULL)==1);
    assert(sc_pad_native_caps(&original_api,0,&caps,sizeof(caps))==JOYERR_NOERROR);
    assert(caps.wXmin==0&&caps.wXmax==65534&&caps.wNumButtons==4);
    assert(sc_pad_native_caps(&original_api,1,&caps,sizeof(caps))==JOYERR_PARMS);
    assert(real_calls==1&&real_caps_calls==1);
    info.dwFlags=0;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    info.dwFlags=0x83;
    sample.lx=32767;sample.rt=32767;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(info.dwXpos==65534&&info.dwYpos==32767&&info.dwButtons==2);
    foreground=0;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&info.dwYpos==32767&&!info.dwButtons);
    foreground=1;
    sample=(ScPadSample){0};
    info.dwFlags=0;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_UNPLUGGED);
    info.dwFlags=0x83;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(!info.dwButtons&&info.dwXpos==32767);
    assert(sc_pad_native_poll(&original_api,fixture_window(),1,&info,NULL)==JOYERR_PARMS);
    sc_pad_session_stop(NULL);
    assert(sc_pad_native_count(&original_api,NULL)==2);

    /* Reproduce native Windows: WinMM sees hardware/16 slots before
     * SDL enumerates it. Reserve one logical slot regardless, then
     * accept SDL discovery without changing cached count or caps. */
    sample=(ScPadSample){0};
    real_count=16;real_result[0]=JOYERR_NOERROR;
    for(unsigned i=1;i<32u;i++)real_result[i]=JOYERR_UNPLUGGED;
    sc_pad_session_begin_early(NULL);
    assert(sc_pad_native_count(&original_api,NULL)==1&&native_waiting);
    assert(real_calls==1&&real_caps_calls==1);
    assert(sc_pad_native_caps(&original_api,0,&caps,sizeof(caps))==JOYERR_NOERROR);
    info.dwFlags=0;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_UNPLUGGED);
    info.dwFlags=0x83;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&info.dwYpos==32767&&!info.dwButtons);
    sample=(ScPadSample){.id=13,.rt=32767,.lx=32767};
    info.dwFlags=0;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR&&!native_waiting);
    info.dwFlags=0x83;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&!info.dwButtons);
    sample=(ScPadSample){.id=13};
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    sample.lx=32767;sample.rt=32767;
    assert(sc_pad_native_poll(&original_api,fixture_window(),0,&info,NULL)==JOYERR_NOERROR);
    assert(info.dwXpos==65534&&info.dwButtons==2);
    assert(sc_pad_native_count(&original_api,NULL)==1);
    sc_pad_session_stop(NULL);
    assert(!native_waiting&&!native_port.reserved);

    /* Without a usable SDL runtime, the opt-in still preserves WinMM. */
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",NULL));
    sample=(ScPadSample){0};real_count=2;real_result[0]=JOYERR_PARMS;
    sc_pad_session_begin_early(NULL);
    assert(!pad.module&&sc_pad_native_count(&original_api,NULL)==2&&!native_route_active);
    sc_pad_session_stop(NULL);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",L"C:\\test\\SDL3.dll"));

    /* Default/off: even a mapped SDL device never claims a slot. */
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",NULL));
    sample=(ScPadSample){.id=11};
    sc_pad_session_tick(fixture_window(),NULL);
    assert(sc_pad_native_count(&original_api,NULL)==2);
    sc_pad_session_stop(NULL);
}


/* Exercise real imports through a separately compiled game-like caller.
 * Keep SDL absent to verify stable reservation at startup; also test
 * late binding against the real WinMM API and restoration. */
extern UINT fixture_import_count(void);
extern MMRESULT fixture_import_caps(UINT_PTR,LPJOYCAPSA,UINT);
extern MMRESULT fixture_import_poll(UINT,LPJOYINFOEX);
extern BOOL fixture_import_peek(LPMSG,HWND,UINT,UINT,UINT);
static void test_controls_menu_operands(void){
    unsigned char code[37]={
        0xa1,0x00,0x20,0x60,0x00,0xc7,0x05,0x00,0x20,0x60,0x00,2,0,0,0,
        0xa3,0x00,0x30,0x60,0x00,0x33,0xc0,0xa3,0x1c,0x30,0x60,0x00,
        0xa3,0x20,0x30,0x60,0x00,0xe8,0,0,0,0};
    DWORD d=0,p=0,r=0;
    assert(sc_controls_menu_operands(code,0x602000,&d,&p,&r));
    assert(d==0x603000&&p==0x60301c&&r==0x603020);
    assert(!sc_controls_menu_operands(code,0x602004,&d,&p,&r));
    code[28]=0x24;
    assert(!sc_controls_menu_operands(code,0x602000,&d,&p,&r));
    code[28]=0x20;code[20]=0x90;
    assert(!sc_controls_menu_operands(code,0x602000,&d,&p,&r));
}
static void test_binding(void){
    JOYCAPSA caps;
    JOYINFOEX info={0};
    info.dwSize=sizeof(info);info.dwFlags=0;
    UINT before=fixture_import_count();
    MMRESULT caps_before=fixture_import_caps(0,&caps,sizeof(caps));
    MMRESULT poll_before=fixture_import_poll(0,&info);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",L"1"));
    sample=(ScPadSample){0};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&binding_live);
    for(unsigned n=0;n<3;n++)assert(*(volatile DWORD*)binding.slot[n]==binding.replacement[n]);
    UINT count=fixture_import_count();
    printf("WINMM_BINDING_COUNT before=%u after=%u seen=%u active=%u\n",
           before,count,binding_seen_count,native_route_active);
    fflush(stdout);
    assert(count==1u);
    assert(native_waiting&&native_route_active);
    assert(binding_seen_count);
    MMRESULT result=fixture_import_caps(0,&caps,sizeof(caps));
    printf("WINMM_BINDING_CAPS before=%u after=%u seen=%u\n",
           (unsigned)caps_before,(unsigned)result,binding_seen_caps);
    fflush(stdout);
    assert(result==JOYERR_NOERROR);
    assert(binding_seen_caps);
    result=fixture_import_poll(0,&info);
    printf("WINMM_BINDING_POLL before=%u after=%u seen=%u\n",
           (unsigned)poll_before,(unsigned)result,binding_seen_poll);
    fflush(stdout);
    assert(result==JOYERR_UNPLUGGED);
    assert(binding_seen_poll);
    sc_pad_session_stop(NULL);
    assert(!binding_installed&&!binding_live);
    assert(fixture_import_count()==before);
    for(unsigned n=0;n<3;n++)assert(*(volatile DWORD*)binding.slot[n]==binding.original[n]);

    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed);
    assert(fixture_import_caps(0,&caps,sizeof(caps))==caps_before);
    assert(binding_late&&!binding_seen_count);
    assert(fixture_import_count()==before);
    assert(fixture_import_poll(0,&info)==poll_before);
    assert(!native_route_active);
    sc_pad_session_stop(NULL);
    assert(!binding_installed);

    /* Actual imported calls with a deterministic mapped SDL device. Even
     * when native WinMM advertises slots, the game sees exactly one. */
    sample=(ScPadSample){.id=12};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed);
    assert(fixture_import_count()==1&&native_route_active);
    assert(fixture_import_caps(0,&caps,sizeof(caps))==JOYERR_NOERROR);
    info.dwSize=sizeof(info);info.dwFlags=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    sample.lx=-32768;sample.buttons=SP_SOUTH;
    info.dwFlags=0x83;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==0&&info.dwYpos==32767&&info.dwButtons==1);
    /* Start may first be sampled in a native poll; only the outer
     * boundary delivers it, once, without changing the four native bits. */
    sample=(ScPadSample){.id=12,.buttons=SP_START};
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(!info.dwButtons&&escape_pending&&!escape_down&&!escape_up);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==1&&escape_up==1&&!escape_pending);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==1&&escape_up==1);
    sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_START;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==2&&escape_up==2);
    sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_START;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&escape_pending);
    foreground=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!escape_pending&&escape_down==2&&escape_up==2);
    foreground=1;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==2&&escape_up==2);
    sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_START;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==3&&escape_up==3);
    sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.rx=32767;sample.ry=-32768;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!pointer_moves&&target_down==1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(target_down==1);
    sample.rx=sample.ry=0;sample.buttons=SP_RSTICK;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    assert(info.dwXpos==32767&&info.dwYpos==32767);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(lock_down==1&&!turn_down&&!hatch_down&&!drop_down);
    sample.buttons=SP_NORTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(turn_down==1&&lock_down==1&&!hatch_down&&!drop_down);
    sample.buttons=SP_LB;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(hatch_down==1&&turn_down==1&&lock_down==1&&!drop_down);
    sample.buttons=SP_RB|SP_UP;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!pointer_down&&!pointer_up&&extra_down==6&&extra_up==6);
    assert(hatch_down==1&&turn_down==1&&lock_down==1&&map_down==1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(extra_down==6&&extra_up==6);
    sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    /* A lone icon cannot establish a menu, even over many frames. */
    for(unsigned i=0;i<120;i++)sc_pad_session_menu_evidence(1,NULL);
    assert(!menu_active);
    sc_pad_session_menu_evidence(2,NULL);
    assert(!menu_active);
    sc_pad_session_menu_evidence(1,NULL);
    assert(!menu_active);
    sc_pad_session_menu_evidence(2,NULL);
    sc_pad_session_menu_evidence(2,NULL);
    assert(menu_active&&menu_rearm);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!menu_rearm);
    /* Flight actions, item/weapon selection and target stick are suppressed in menu. */
    sample.buttons=SP_LB|SP_NORTH|SP_WEST|SP_RSTICK|SP_UP|SP_DOWN|SP_LEFT|SP_RIGHT;
    sample.lt=sample.rt=32767;sample.rx=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&info.dwYpos==32767&&!info.dwButtons);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!weapon_down&&!item_next&&!item_prev&&!drop_down&&target_down==1&&map_down==1&&hatch_down==1&&turn_down==1);
    sample.buttons=0;sample.lt=sample.rt=0;sample.rx=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    /* Physical log: New Game and Quit each hide one of the two icons.
     * Remain in the same context indefinitely without rearming. */
    for(unsigned i=0;i<120;i++)sc_pad_session_menu_evidence(1,NULL);
    assert(menu_active&&!menu_rearm);
    fixture_cursor=(POINT){-1000,900};
    sample.lx=32767;sample.ly=-32768;sample.buttons=SP_SOUTH;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&info.dwYpos==32767&&!info.dwButtons);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_moves==1&&pointer_down==1&&pointer_up==1);
    assert(fixture_cursor.x==20&&fixture_cursor.y==459);
    sample.lx=sample.ly=0;sample.buttons=SP_EAST;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==1&&escape_down==3);
    sample.buttons=SP_RSTICK|SP_LB;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==1&&extra_down==6);
    sc_pad_session_menu_evidence(2,NULL);
    for(unsigned i=0;i<120;i++)sc_pad_session_menu_evidence(1,NULL);
    assert(menu_active&&!menu_rearm);
    sc_pad_session_menu_evidence(0,NULL);
    assert(!menu_active&&menu_rearm);
    sample.lx=32767;sample.buttons=SP_SOUTH;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&!info.dwButtons);
    sample.lx=0;sample.buttons=0;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.lx=32767;sample.buttons=SP_SOUTH;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==65534&&info.dwButtons==1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==1&&pointer_moves==1);
    /* Acceleration is controlled only by R2. Exercise two separate
     * native R2 presses during uninterrupted steering and firing. */
    unsigned accel_edges=native_accel_reports;
    sample.buttons=0;sample.rt=32767;sample.ly=-32768;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==65534&&info.dwYpos==0&&info.dwButtons==2);
    assert(native_accel_reports==accel_edges+1);
    sample.buttons=SP_SOUTH;
    for(unsigned i=0;i<8;i++){
        assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
        assert(info.dwXpos==65534&&info.dwYpos==0&&info.dwButtons==3);
        sc_pad_session_outer_tick(fixture_window(),NULL);
    }
    sample.rt=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==1);
    assert(info.dwXpos==65534&&info.dwYpos==0&&native_accel_reports==accel_edges+2);
    sample.rt=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==3);
    assert(native_accel_reports==accel_edges+3);
    sample.buttons=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==2);
    sample.rt=0;sample.buttons=SP_EAST;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    assert(info.dwXpos==65534&&info.dwYpos==0&&native_accel_reports==accel_edges+4);
    sample.lx=sample.ly=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sample.rt=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==2);
    sample.rt=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    /* The left stick cannot trigger map; a physical Up can, without steering. */
    sample=(ScPadSample){.id=12,.ly=-32768};
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(map_down==1);
    sample.buttons=SP_UP;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwYpos==0);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(map_down==2);
    sample=(ScPadSample){.id=12,.buttons=SP_DOWN};
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwYpos==32767&&!info.dwButtons);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!drop_down);
    sample.buttons=SP_WEST;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==1);
    /* A and R2 remain held while stepping weapons and inventory. */
    sample=(ScPadSample){.id=12,.buttons=SP_SOUTH|SP_LEFT,.rt=32767};
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==3&&info.dwXpos==32767);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(weapon_down==1&&last_weapon==0&&!item_next&&!item_prev);
    fixture_now+=1000;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(weapon_down==1);
    sample.buttons=SP_SOUTH|SP_RIGHT;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(weapon_down==1&&item_next==1&&!item_prev);
    sample.buttons=SP_SOUTH|SP_LEFT;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(weapon_down==2&&last_weapon==1&&item_next==1&&!item_prev);
    sample.buttons=SP_SOUTH|SP_LB;sample.lt=32767;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(hatch_down==2&&weapon_down==2&&item_next==1);
    fixture_now+=1000;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(hatch_down==2&&weapon_down==2&&item_next==1&&!item_prev);
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==3);
    /* Focus loss cancels a queued D-pad edge before delivery. */
    sample.lt=0;sample.buttons=SP_SOUTH|SP_RIGHT;
    sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_RIGHT);
    foreground=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR);
    assert(info.dwXpos==32767&&info.dwYpos==32767&&!info.dwButtons);
    foreground=1;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sample=(ScPadSample){.id=12};
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(weapon_down==2&&item_next==1&&!item_prev);
    sample.buttons=SP_SOUTH;sample.rt=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==3);
    sample=(ScPadSample){.id=12};
    sc_pad_session_stop(NULL);
    assert(!binding_installed&&fixture_import_count()==before);
}

/* Observed physical startup: count/caps already called, no native poll
 * until the menu. Skip once per Cross press, suppress gameplay commands,
 * and never deliver an Intro Enter after the first native poll/menu. */
static void test_intro(void){
    JOYINFOEX info={0};info.dwSize=sizeof(info);
    sample=(ScPadSample){.id=15};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1&&native_route_active);
    JOYCAPSA caps;
    assert(fixture_import_caps(0,&caps,sizeof(caps))==JOYERR_NOERROR);
    assert(!intro_ended&&!binding_seen_poll);
    unsigned before=drop_down,locks=lock_down,downs=extra_down,ups=extra_up;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_WEST;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(lock_down==locks&&extra_down==downs);
    sample.buttons=SP_SOUTH;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==before+1&&extra_down==downs+1&&extra_up==ups+1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==before+1);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_SOUTH);
    foreground=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!extra_pending&&drop_down==before+1);
    foreground=1;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_SOUTH);
    info.dwFlags=0x83;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    assert(intro_ended&&menu_rearm&&!extra_pending);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==before+1);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==before+1);
    sc_pad_session_stop(NULL);

    /* The menu recognizer can close the startup gate independently. */
    sample=(ScPadSample){.id=16};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_SOUTH);
    sc_pad_session_menu_evidence(2,NULL);sc_pad_session_menu_evidence(2,NULL);
    assert(intro_ended&&menu_active&&menu_rearm&&!extra_pending);
    unsigned clicks=pointer_down;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==before+1&&pointer_down==clicks);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==clicks+1&&drop_down==before+1);
    sc_pad_session_stop(NULL);
}

/* Engine phases repeat after New Game and subsequent missions. Only a
 * fresh Cross press may confirm a screen; neither held fire nor Square
 * can leak through any phase change, including native discovery polls. */
static void test_engine_screens(void){
    DWORD phase=4;
    JOYINFOEX info={0};info.dwSize=sizeof(info);info.dwFlags=0x83;
    /* SDL enumeration may complete after the original game starts
     * playing a movie. A held button on arrival must not skip it. */
    sample=(ScPadSample){0};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1&&native_waiting);
    engine_state=&phase;
    DWORD control_mode=2;
    JOYCAPSA caps;
    assert(fixture_import_caps(0,&caps,sizeof(caps))==JOYERR_NOERROR);
    engine_control_mode=&control_mode;
    unsigned enters=drop_down,locks=lock_down,clicks=pointer_down;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(native_waiting);
    sample=(ScPadSample){.id=17,.buttons=SP_SOUTH};
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!native_waiting&&drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_WEST;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(lock_down==locks&&drop_down==enters);
    sample.buttons=SP_SOUTH;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    phase=0;
    sc_pad_session_menu_evidence(2,NULL);sc_pad_session_menu_evidence(2,NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==clicks&&drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==++clicks&&drop_down==enters);
    DWORD submenu=0xffffffffu;
    engine_submenu=&submenu;
    unsigned backs=escape_down;
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_EAST;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==backs); /* Root remains safe. */
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    submenu=2;
    sample.buttons=SP_EAST;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==++backs&&escape_up==backs);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==backs);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sc_pad_session_menu_evidence(0,NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_EAST;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==++backs); /* Submenu without visual anchors. */
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_EAST;sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_EAST);
    submenu=0xffffffffu;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==backs); /* Stale back must not escape root. */
    phase=4;sc_pad_session_menu_evidence(0,NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters);
    /* Two New Game movies, even though first native poll and menu occurred. */
    for(unsigned n=0;n<2;n++){
        sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
        sample.buttons=SP_WEST;sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(lock_down==locks);
        sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(drop_down==++enters);
    }
    phase=1;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    phase=2;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.lx=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons&&info.dwXpos==65534);
    assert(control_mode==2); /* native polling does not write mode */
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters&&control_mode==1&&engine_mode_owned);
    /* Pending gameplay lock is discarded on transition to results. */
    sample.buttons=SP_RSTICK;sc_pad_session_tick(fixture_window(),NULL);
    assert(extra_pending&SP_RSTICK);
    phase=3;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(lock_down==locks&&drop_down==enters&&control_mode==2&&!engine_mode_owned);
    sample=(ScPadSample){.id=17};sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    /* Unknown phase fails neutral rather than guessing a confirmation. */
    phase=99;sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters);
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sc_pad_session_stop(NULL);
}

/* Test the actual results dispatch, including cross-context edge gating. */
static void test_score_keyboard(void){
    DWORD phase=3,stage=6,slot=0,lang=1,width=640,height=480;
    static uint16_t scans[6][256];
    scans[1][0x1e]='A';scans[1][0x30]='B';scans[1][0x1c]=13;
    scans[1][0x0e]=8;scans[1][0x39]=32;
    sample=(ScPadSample){.id=17};foreground=1;minimized=0;
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1);
    engine_state=&phase;score_stage=&stage;score_slot=&slot;score_vk_installed=1;
    score_width=&width;score_height=&height;
    save_vk_language=&lang;save_vk_scans=&scans[0][0];
    JOYCAPSA caps;assert(fixture_import_caps(0,&caps,sizeof(caps))==JOYERR_NOERROR);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    unsigned enters=drop_down,keys=vk_down,escapes=escape_down;
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    stage=7;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(score_vk.active&&!score_vk.armed&&drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(score_vk.armed);
    vk_expected_key='A';vk_expected_scan=0x1e;
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(vk_down==++keys&&vk_up==keys&&drop_down==enters);
    sc_pad_session_outer_tick(fixture_window(),NULL);assert(vk_down==keys);
    sample.buttons=0;sample.rx=22000;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(score_vk.selected==1);
    sample.rx=0;sample.buttons=SP_SOUTH;vk_expected_key='B';vk_expected_scan=0x30;
    sc_pad_session_outer_tick(fixture_window(),NULL);assert(vk_down==++keys);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_START;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(escape_down==escapes&&vk_down==keys);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_NORTH;vk_expected_key=13;vk_expected_scan=0x1c;
    sc_pad_session_outer_tick(fixture_window(),NULL);assert(vk_down==++keys);
    stage=8;vk_expected_key=0;
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!score_vk.active&&drop_down==enters);
    sample.buttons=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    sc_pad_session_stop(NULL);score_vk_installed=0;score_stage=score_slot=score_width=score_height=NULL;
    vk_down=vk_up=0;
}

/* Qualified native state is substituted explicitly; this fixture has
 * no retail game binary. Exercise the real session's routing, not a
 * duplicate mapper, with a simulated rotation/name-edit state. */
static void test_save_carousel(void){
    DWORD phase=0,submenu=1,edit=0,slot=2,rotation=0,opening=0,closing=0;
    foreground=1;minimized=0;
    sample=(ScPadSample){.id=19};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1);
    engine_state=&phase;engine_submenu=&submenu;
    save_menu_checked=1;
    save_edit=&edit;save_slot=&slot;save_rotation=&rotation;
    save_open=&opening;save_close=&closing;
    sc_pad_session_menu_evidence(2,NULL);sc_pad_session_menu_evidence(2,NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_menu_active&&save_nav.armed);
    unsigned moves=pointer_moves,left=save_left,right=save_right,ups=save_key_up,clicks=pointer_down;
    /* The left stick remains a pointer and the physical D-pad does
     * not drive either carousel. */
    sample.lx=-32768;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left&&save_right==right&&pointer_moves==++moves);
    sample.lx=0;sample.buttons=SP_RIGHT;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_moves==moves&&save_left==left&&save_right==right);
    sample.buttons=0;sample.rx=-32768;rotation=0xffffffffu;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==++left&&save_key_up==++ups&&pointer_moves==moves);
    rotation=8;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left);
    rotation=0xfffffd69u;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==++left&&save_key_up==++ups);
    sample.rx=0;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    /* Independent pointer and carousel turn. */
    sample.rx=32767;sample.lx=-32768;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_right==++right&&save_key_up==++ups&&pointer_moves==++moves);
    sample.rx=sample.lx=0;sample.buttons=SP_SOUTH;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(pointer_down==++clicks);
    sample.buttons=0;sample.rx=-32768;edit=1;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left&&!save_nav.armed);
    edit=0;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left); /* release required after editing */
    sample.rx=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.rx=-32768;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==++left&&save_key_up==++ups);
    submenu=0xffffffffu;sample.lx=-32768;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(!save_menu_active&&save_left==left&&pointer_moves==++moves);
    /* Controls selector and its detail pages receive the same native
     * left/right pulses, but not during keyboard remapping. */
    DWORD page=0;
    sc_status=(ScStatusRuntime){.submenu=&submenu,.page=&page,.rotation_count=&rotation,
        .transition_count=&closing,.guide_enabled=1};
    submenu=2;sample.lx=0;sample.rx=32767;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_right==right&&!controls_nav.armed);
    sample.rx=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.rx=32767;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_right==++right&&save_key_up==++ups);
    page=1;sc_status.guide_active=1;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_right==++right&&save_key_up==++ups);
    sc_status.edit_action=SC_K_LEFT;sample.rx=-32768;fixture_now+=300;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left&&!controls_nav.armed);
    sc_status.edit_action=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==left);
    sample.rx=0;sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.rx=-32768;sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(save_left==++left&&save_key_up==++ups);
    sc_status=(ScStatusRuntime){0};
    sc_pad_session_stop(NULL);
}

/* No rendering while the actual game's phase-1 input loop waits. The
 * fixture calls the real imported PeekMessageA in a separate TU. */
static void test_static_briefing(void){
    DWORD phase=4;
    MSG msg;
    JOYINFOEX info={0};info.dwSize=sizeof(info);info.dwFlags=0x83;
    sample=(ScPadSample){.id=18};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1);
    /* The fixture executable intentionally has no Scorched switch table. */
    assert(!engine_state&&!briefing_peek_installed);
    engine_state=&phase;
    sc_bind_briefing_peek((unsigned char*)GetModuleHandleW(NULL),NULL);
    assert(briefing_peek_installed&&*briefing_peek.slot[0]==briefing_peek.replacement[0]);
    unsigned enters=drop_down,locks=lock_down,prior=polls;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(polls==prior&&drop_down==enters);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    sample.buttons=SP_SOUTH;
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==++enters);
    /* Held video skip must not confirm briefing. No more renderer ticks. */
    phase=1;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(engine_phase==1&&menu_rearm&&drop_down==enters);
    sample.buttons=0;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(!menu_rearm);
    sample.buttons=SP_WEST;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(lock_down==locks&&drop_down==enters);
    sample.buttons=SP_SOUTH;fixture_now+=10;
    prior=polls;
    (void)fixture_import_peek(&msg,NULL,WM_KEYFIRST,WM_KEYLAST,PM_REMOVE);
    (void)fixture_import_peek(&msg,NULL,0,0,PM_NOREMOVE);
    assert(polls==prior&&drop_down==enters);
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(polls==prior+1&&drop_down==++enters);
    for(unsigned n=0;n<16;n++)(void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(polls==prior+1&&drop_down==enters);
    fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(drop_down==enters);
    /* After confirmation, the next native game poll neutralizes the held
     * button; a new press fires and accelerates without injecting Enter. */
    phase=2;prior=polls;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(polls==prior&&drop_down==enters);
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sample.buttons=0;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&!info.dwButtons);
    sample.buttons=SP_SOUTH;sample.rt=32767;
    assert(fixture_import_poll(0,&info)==JOYERR_NOERROR&&info.dwButtons==3);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(drop_down==enters);
    /* A second static briefing works without rendering in between. */
    phase=1;fixture_now+=10;
    sample=(ScPadSample){.id=18};
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    sample.buttons=SP_SOUTH;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(drop_down==++enters);
    foreground=0;fixture_now+=10;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(drop_down==enters);
    foreground=1;
    sc_pad_session_stop(NULL);
    assert(!briefing_peek_installed&&*briefing_peek.slot[0]==briefing_peek.original[0]);
    prior=polls;
    (void)fixture_import_peek(&msg,NULL,0,0,PM_REMOVE);
    assert(polls==prior);
}

static void test_menu_focus(void){
    DWORD phase=0;
    foreground=1;minimized=0;
    sample=(ScPadSample){.id=22};
    sc_pad_session_begin_game(fixture_window(),NULL);
    assert(binding_installed&&fixture_import_count()==1);
    engine_state=&phase;
    sc_pad_session_menu_evidence(2,NULL);
    sc_pad_session_menu_evidence(2,NULL);
    sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(context_menu()&&!menu_rearm);
    unsigned moves=pointer_moves,clicks=pointer_down;
    fixture_cursor=(POINT){100,100};
    for(unsigned pass=0;pass<2;pass++){
        /* A pending click must not survive the switch, even with repeated
         * changes to the set of visible icons while in the background. */
        sample.buttons=SP_SOUTH;
        sc_pad_session_tick(fixture_window(),NULL);
        assert(extra_pending&SP_SOUTH);
        foreground=0;sample.lx=32767;
        for(unsigned i=0;i<90;i++){
            fixture_now+=17;
            sc_pad_session_menu_evidence(i%3u?2u:0u,NULL);
            sc_pad_session_outer_tick(fixture_window(),NULL);
            assert(menu_active&&!extra_pending&&!pad.state.armed);
        }
        foreground=1;
        sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(!pad.state.armed&&pointer_moves==moves&&pointer_down==clicks);
        sample.lx=0;sample.buttons=0;
        sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(pad.state.armed&&!menu_rearm);
        LONG start=fixture_cursor.x;
        sample.lx=32767;
        sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(fixture_cursor.x==start+20);
        /* A missing visual anchor mid-gesture cannot rearm the pad. */
        fixture_now+=15;
        sc_pad_session_menu_evidence(0,NULL);
        sample.buttons=SP_SOUTH;
        sc_pad_session_outer_tick(fixture_window(),NULL);
        assert(fixture_cursor.x==start+38&&pointer_down==++clicks);
        fixture_now+=8;
        sc_pad_session_outer_tick(fixture_window(),NULL);
        moves+=3;
        assert(fixture_cursor.x==start+47&&pointer_moves==moves&&pointer_up==clicks);
        sample.lx=0;sample.buttons=0;
        sc_pad_session_outer_tick(fixture_window(),NULL);
    }
    /* A real phase change takes precedence, including a native poll
     * that runs before the renderer has supplied the next menu sample. */
    phase=2;sc_pad_session_tick(fixture_window(),NULL);
    assert(!menu_active&&!menu_hits);
    sc_pad_session_menu_evidence(2,NULL);sc_pad_session_menu_evidence(2,NULL);
    assert(!menu_active&&!menu_hits);
    phase=0;sc_pad_session_menu_evidence(2,NULL);
    assert(!menu_active);
    sc_pad_session_menu_evidence(2,NULL);sc_pad_session_outer_tick(fixture_window(),NULL);
    assert(context_menu());
    sc_pad_session_stop(NULL);
    puts("SCORCHED_MENU_FOCUS_PASS");
}

static unsigned editor_saves;
static DWORD editor_mode=2;
static int __cdecl fixture_save_keyboard(void){assert(editor_mode==1);++editor_saves;return 1;}
static void WINAPI fixture_guide_font(const char *text,DWORD texture,int x,int y,unsigned style){
    (void)text;(void)texture;(void)x;(void)y;(void)style;
}
static void WINAPI fixture_guide_blit(DWORD a,DWORD b,int c,int d,int e,int f,int g,int h,unsigned i){
    (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i;
}
static DWORD WINAPI fixture_guide_mouse(float x,float y,DWORD a,DWORD b){(void)x;(void)y;(void)a;(void)b;return 99;}
static unsigned arrow_calls,arrow_key,arrow_x,arrow_y;
static void WINAPI fixture_save_font(const char *text,DWORD texture,int x,int y,unsigned style){
    (void)text;(void)texture;(void)style;arrow_x=(unsigned)x;arrow_y=(unsigned)y;
}
static DWORD WINAPI fixture_save_key(DWORD key,DWORD modifiers,DWORD arg){
    assert(!modifiers&&!arg);arrow_key=key;++arrow_calls;return 0;
}
static unsigned model_opened,model_closed,model_found,model_loaded,model_attached,model_freed,model_moved,model_fail;
static float model_x,model_y;
/* i686 x87 may retain literals in extended precision while the native
 * call's float parameters (and the recorded values) are rounded to binary32. */
static unsigned fixture_model_near(float actual,float expected){
    return actual>=expected-0.000001f&&actual<=expected+0.000001f;
}
static DWORD WINAPI fixture_model_open(DWORD type,DWORD access,const char *path){
    assert(type==2&&access==1&&path[0]=='T');++model_opened;model_found=0;return 20;
}
static DWORD WINAPI fixture_model_close(DWORD stream,DWORD arg){
    assert((stream==20||stream==21)&&!arg);++model_closed;return 1;
}
static DWORD WINAPI fixture_model_find(DWORD stream,DWORD tag){
    assert(stream==20&&tag==(model_found?0x434c554du:0x5a5a5ac0u));
    ++model_found;return 1;
}
static DWORD WINAPI fixture_model_read(DWORD stream){
    assert(stream==20);return 512;
}
static DWORD WINAPI fixture_model_load(DWORD stream,DWORD tag,DWORD *out,DWORD arg){
    assert(stream==20&&tag==0x434c554du&&!arg&&model_found>=2u&&model_found<=6u);
    ++model_loaded;
    if(model_fail==model_found)return 0;
    *out=26u+model_found;return 1;
}
static DWORD WINAPI fixture_model_attach(DWORD parent,DWORD clump){
    assert(parent==8&&(clump==31||clump==32));++model_attached;return 1;
}
static DWORD WINAPI fixture_model_release(DWORD clump){
    assert((clump>=28&&clump<=32)||clump==9);++model_freed;return 1;
}
static DWORD WINAPI fixture_model_translate(void *m,float x,float y,float z,DWORD mode){
    assert(m&&mode==1&&fixture_model_near(z,-.1f)&&
        (fixture_model_near(x,-.33f)||fixture_model_near(x,.33f))&&
        (fixture_model_near(y,.15f)||fixture_model_near(y,4.0f)));
    model_x=x;model_y=y;return 1;
}
static DWORD WINAPI fixture_model_scale(void *m,float x,float y,float z,DWORD mode){
    assert(m&&x==.5f&&y==.5f&&z==.5f&&mode==2);return 1;
}
static DWORD WINAPI fixture_model_transform(DWORD clump,void *m,DWORD mode){
    assert(m&&mode==1&&clump==(model_x<0?32u:31u));++model_moved;return 1;
}
static unsigned model_draws,model_draw_sequence[16];
static DWORD WINAPI fixture_model_draw(DWORD clump){
    assert(clump==10u||clump==31u||clump==32u);
    assert(model_draws<sizeof(model_draw_sequence)/sizeof(model_draw_sequence[0]));
    model_draw_sequence[model_draws++]=clump;
    return clump+100u;
}
static void test_save_arrows(void){
    DWORD submenu=1,edit=0,slot=3,rotation=0,opening=0,closing=0,width=640,height=480;
    DWORD parent=8,loaded=1;
    save_submenu=&submenu;save_edit=&edit;save_slot=&slot;save_rotation=&rotation;
    save_open=&opening;save_close=&closing;save_name_font=fixture_save_font;save_arrow_report=NULL;
    save_models=(ScSaveModels){fixture_model_open,fixture_model_close,fixture_model_find,
        fixture_model_read,fixture_model_load,fixture_model_attach,
        fixture_model_release,fixture_model_translate,fixture_model_scale,fixture_model_transform,fixture_model_draw,
        "TITLEGEO.RWB",&parent,&loaded};
    sc_status=(ScStatusRuntime){.mouse=fixture_guide_mouse,.key=fixture_save_key,
        .save_arrow_mouse=sc_save_arrow_mouse,.menu_width=&width,.menu_height=&height};
    assert(sc_save_panel_stream_close(21,0)==1);
    assert(save_arrow_visible&&model_opened==1&&model_closed==2&&model_freed==3&&
        model_loaded==5&&model_attached==2&&model_moved==2);
    assert(sc_save_draw_models(10)==110&&model_draws==3);
    assert(model_draw_sequence[0]==10&&model_draw_sequence[1]==32&&model_draw_sequence[2]==31);
    assert(save_arrow_draw_reported);
    assert(sc_save_draw_models(10)==110&&model_draws==6);
    sc_save_name_draw("7:TESTX",0,8,84,1);
    assert(save_arrow_visible&&arrow_x==36&&arrow_y==84&&fixture_model_near(model_y,.15f));
    assert(sc_guide_mouse(-.36f,.2f,0,0)==0&&arrow_calls==1&&arrow_key==VK_LEFT);
    assert(sc_guide_mouse(.36f,.2f,0,0)==0&&arrow_calls==2&&arrow_key==VK_RIGHT);
    rotation=8;
    assert(sc_guide_mouse(.36f,.2f,0,0)==0&&arrow_calls==2);
    assert(sc_guide_mouse(0,.2f,0,0)==99&&arrow_calls==2);
    edit=1;assert(sc_save_draw_models(10)==110&&model_draws==7);
    sc_save_name_draw("7:TESTX",0,8,84,1);
    assert(!save_arrow_visible&&arrow_x==8&&model_y==4.0f&&model_moved==4&&sc_guide_mouse(.36f,.2f,0,0)==99);
    assert(sc_save_draw_models(10)==110&&model_draws==8);
    edit=0;sc_save_name_draw("7:TESTX",0,8,84,1);
    assert(save_arrow_visible&&arrow_x==36&&fixture_model_near(model_y,.15f)&&model_moved==6);
    assert(sc_save_draw_models(10)==110&&model_draws==11);
    submenu=2;assert(sc_save_draw_models(10)==110&&model_draws==12);
    submenu=1;
    assert(sc_save_panel_release(9)==1&&model_freed==6&&!save_arrow_visible&&!save_arrow_draw_reported);
    assert(sc_save_draw_models(10)==110&&model_draws==13);
    model_fail=6;
    assert(sc_save_panel_stream_close(21,0)==1&&model_freed==10&&!save_arrow_visible);
    assert(!save_arrow_models[0]&&!save_arrow_models[1]&&sc_guide_mouse(.36f,.2f,0,0)==99);
    assert(sc_save_draw_models(10)==110&&model_draws==14);
    model_fail=3;assert(sc_save_panel_stream_close(21,0)==1&&model_freed==11&&!save_arrow_visible);
    submenu=2;assert(sc_save_panel_stream_close(21,0)==1&&model_opened==3);
    /* A direct return to the mission destroys the native menu root.
     * Its child handles are no longer ours to release. On re-entry,
     * even if the native allocator recycles the same addresses, arrows
     * must be freshly loaded and positioned rather than reusing cards. */
    submenu=1;model_fail=0;
    assert(sc_save_panel_stream_close(21,0)==1&&model_opened==4&&model_freed==14);
    save_vk.active=save_vk_painted=1;
    sc_save_forget_models();
    assert(!save_arrow_models[0]&&!save_arrow_models[1]&&!save_arrow_visible&&
           !save_vk.active&&!save_vk_painted&&model_freed==14);
    assert(sc_save_panel_stream_close(21,0)==1&&model_opened==5&&model_freed==17);
    /* Also cover reconstruction without an intervening outer tick. */
    save_arrow_models[0]=100u;save_arrow_models[1]=101u;
    assert(sc_save_panel_stream_close(21,0)==1&&model_opened==6&&model_freed==20);
    assert(save_arrow_models[0]==32&&save_arrow_models[1]==31&&save_arrow_visible);
    model_draws=0;
    assert(sc_save_draw_models(10)==110&&model_draws==3);
    assert(model_draw_sequence[1]==32&&model_draw_sequence[2]==31);
    assert(sc_save_panel_release(9)==1&&model_freed==23);
    sc_status=(ScStatusRuntime){0};save_models=(ScSaveModels){0};save_submenu=NULL;
    save_edit=save_slot=save_rotation=save_open=save_close=NULL;
}
static unsigned vk_clears,vk_font_calls,vk_markers;
static void WINAPI fixture_vk_font(const char *text,DWORD texture,int x,int y,unsigned style){
    assert(texture==0&&x>=0&&x<128&&y>=0&&y<128&&style==1);
    ++vk_font_calls;
    if(text[0]=='>'&&!text[1])++vk_markers;
}
static void WINAPI fixture_vk_blit(DWORD source,DWORD dest,int a,int b,int c,int d,int w,int h,unsigned style){
    assert(source==0&&dest==0&&a==c&&b==d&&a==0&&w==128&&!style);
    assert((b==0&&h==84)||(b==92&&h==36));
    ++vk_clears;
}
static UINT WINAPI fixture_host_punctuation(UINT key,UINT type,HKL hkl){
    assert(type==2u&&hkl==(HKL)(uintptr_t)1);
    if(key==0xdbu)return '^';
    if(key==0xddu)return 0x00e9u;
    return 0;
}
static void test_international_keyboard(void){
    uint16_t scans[6][256]={{0}};
    DWORD lang=1;
    scans[1][0x2c]='Z';scans[1][0x11]='W';scans[1][0x15]='Y';
    scans[1][0x10]='Q';scans[1][0x1e]='A';scans[1][0x0b]='0';
    scans[1][0x56]=0xe2;
    save_vk_language=&lang;save_vk_scans=&scans[0][0];
    MSG msg={0};msg.message=WM_KEYDOWN;msg.wParam='Z';msg.lParam=0x00110001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x002c0001u);
    msg.message=WM_KEYUP;msg.wParam='W';msg.lParam=0xc02c0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0xc0110001u);
    msg.message=WM_KEYDOWN;msg.wParam='Q';msg.lParam=0x001e0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x00100001u);
    msg.wParam='Y';msg.lParam=0x002c0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x00150001u);
    msg.wParam='0';msg.lParam=0x000b0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x000b0001u);
    msg.wParam=0xe2;msg.lParam=0x00020001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x00560001u);
    msg.wParam=VK_LEFT;msg.lParam=0x014b0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x014b0001u);
    msg.wParam=VK_NUMPAD0;msg.lParam=0x00520001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x00520001u);
    msg.wParam='Z';msg.lParam=0x012c0001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x012c0001u);
    msg.message=WM_CHAR;msg.lParam=0x00110001u;
    sc_native_normalize_message(&msg);assert((DWORD)msg.lParam==0x00110001u);
    save_vk_language=NULL;save_vk_scans=NULL;
    char label[8];HKL layout=(HKL)(uintptr_t)1;
    sc_host_map_key=fixture_host_punctuation;
    assert(lstrcmpA(sc_guide_host_key_name(0xdbu,0,label,layout),"^")==0);
    assert(lstrcmpA(sc_guide_host_key_name(0xddu,0,label,layout),"U+00E9")==0);
    assert(lstrcmpA(sc_guide_host_key_name(0xe2u,0,label,layout),"KEYE2")==0);
    assert(lstrcmpA(sc_guide_host_key_name('Z',0,label,layout),"Z")==0);
    sc_host_map_key=NULL;
}
/* Use temporary fixture files, not user data. Check failure on a
 * different save name and collision-free retention of previous backups. */
static void test_save_delete_keys(void){
    DWORD submenu=1,edit=0,slot=3,rotation=0,opening=0,closing=0;
    save_submenu=&submenu;save_edit=&edit;save_slot=&slot;save_rotation=&rotation;
    save_open=&opening;save_close=&closing;
    save_delete_enabled=1;save_delete_valid=1;save_delete_slot=3;
    MSG msg={0};msg.message=WM_KEYDOWN;msg.wParam=VK_DELETE;msg.lParam=0x01530001;
    sc_save_delete_message(&msg,PM_NOREMOVE);
    assert(msg.message==WM_KEYDOWN&&!save_delete_pending);
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_NULL&&save_delete_pending);
    assert(sc_save_delete_key(VK_LEFT)&&save_delete_pending);
    msg.message=WM_KEYDOWN;msg.wParam=VK_ESCAPE;msg.lParam=0x00010001;
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_KEYDOWN&&save_delete_decision_key==VK_ESCAPE);
    assert(sc_save_delete_key(VK_ESCAPE)&&save_delete_pending);
    assert(save_delete_press.decision==SC_DELETE_NO);
    assert(sc_save_delete_key(VK_RETURN)&&save_delete_press.decision==SC_DELETE_NO);
    assert(!sc_save_delete_due(&save_delete_press,100));
    assert(!sc_save_delete_due(&save_delete_press,249));
    assert(sc_save_delete_due(&save_delete_press,250)==SC_DELETE_NO);
    assert(!sc_save_delete_commit(SC_DELETE_NO)&&!save_delete_pending);
    msg.message=WM_KEYDOWN;msg.wParam=VK_ESCAPE;msg.lParam=0x40010001;
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_NULL);
    msg.message=WM_KEYUP;msg.wParam=VK_ESCAPE;msg.lParam=0xc0010001;
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_KEYUP&&!save_delete_decision_key);
    msg.message=WM_KEYDOWN;msg.wParam=VK_DELETE;msg.lParam=0x41530001;
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_NULL&&!save_delete_pending);
    edit=1;msg.message=WM_KEYDOWN;msg.wParam=VK_DELETE;msg.lParam=0x01530001;
    sc_save_delete_message(&msg,PM_REMOVE);
    assert(msg.message==WM_KEYDOWN&&!save_delete_pending);
    sc_save_delete_reset();save_delete_enabled=0;
    save_submenu=save_edit=save_slot=save_rotation=save_open=save_close=NULL;
}
static DWORD WINAPI fixture_save_lock(DWORD map){
    DWORD *p=(DWORD*)(uintptr_t)map;
    p[10]|=1u;
    return p[0];
}
static DWORD WINAPI fixture_save_unlock(DWORD map,DWORD pixels){
    assert(((DWORD*)(uintptr_t)map)[0]==pixels);
    return map;
}
static void test_save_empty_atlas(void){
    static DWORD texture[2][6],map[2][11],atlas[2];
    static unsigned char pixels[2][32768],expected[32768],saved[8192];
    static unsigned char flags[8];
    static char names[128];
    static const char empty[16]="Empty";
    static const char *empty_ptr=empty;
    save_empty_atlases=atlas;save_empty_flags=flags;save_native_names=names;
    save_empty_name=&empty_ptr;save_empty_lock=fixture_save_lock;save_empty_unlock=fixture_save_unlock;
    for(unsigned bpp=8;bpp<=16;bpp+=8){
        unsigned pitch=128u*(bpp/8u);
        for(unsigned a=0;a<2;a++){
            atlas[a]=(DWORD)(uintptr_t)texture[a];
            texture[a][5]=(DWORD)(uintptr_t)map[a];
            map[a][0]=(DWORD)(uintptr_t)pixels[a];
            map[a][1]=map[a][2]=128;map[a][3]=bpp;map[a][4]=pitch;map[a][10]=0;
            for(unsigned n=0;n<128u*pitch;n++)pixels[a][n]=(unsigned char)(n*7u+n/128u+a);
        }
        for(unsigned i=0;i<8;i++)flags[i]=0;
        assert(sc_save_capture_empty());
        unsigned slot=5;
        for(unsigned n=0;n<sizeof(saved);n++)saved[n]=0xcc;
        sc_save_tile_copy(pixels[1],saved,slot,bpp,pitch,1);
        for(unsigned n=0;n<128u*pitch;n++)expected[n]=pixels[1][n];
        sc_save_tile_copy(expected,save_empty_tiles[slot],slot,bpp,pitch,1);
        ScSaveTile target;char name[16];
        assert(sc_save_empty_target(slot,&target,name));
        sc_save_restore_empty(slot,&target,name);
        assert(!memcmp(expected,pixels[1],128u*pitch));
        assert(map[1][10]==1&&map[0][10]==0&&!strcmp(names+16u*slot,"Empty"));
        for(unsigned i=0;i<8;i++)assert(flags[i]==(i==slot));
        assert(!sc_save_empty_target(slot,&target,name));
    }
    save_empty_atlases=NULL;save_empty_flags=NULL;save_native_names=NULL;
    save_empty_name=NULL;save_empty_lock=NULL;save_empty_unlock=NULL;
    save_empty_bpp[0]=save_empty_bpp[1]=0;
}
static void test_save_delete_files(void){
    wchar_t folder[MAX_PATH],path[MAX_PATH],backup1[MAX_PATH],backup2[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,folder)>0);
    assert(GetTempFileNameW(folder,L"spd",0,path));
    assert(sc_save_delete_api());
    assert(lstrlenW(path)+14<MAX_PATH);
    lstrcpyW(backup1,path);lstrcatW(backup1,L".deleted-0001");
    lstrcpyW(backup2,path);lstrcatW(backup2,L".deleted-0002");
    const unsigned char header[21]={0x56,2,0,0,0,'T','E','S','T',0};
    const char name[16]="TEST",wrong[16]="OTHER";
    for(unsigned i=0;i<2;i++){
        HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        assert(f!=INVALID_HANDLE_VALUE);
        DWORD written=0;
        assert(WriteFile(f,header,sizeof(header),&written,NULL)&&written==sizeof(header));
        CloseHandle(f);
        assert(!sc_save_delete_move(path,wrong));
        assert(sc_save_delete_check(path,name));
        assert(sc_save_delete_move(path,name));
        assert(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
        assert(sc_save_delete_check(backup1,name));
    }
    assert(sc_save_delete_check(backup2,name));
    assert(DeleteFileW(backup1)&&DeleteFileW(backup2));
}
static void test_save_keyboard(void){
    /* fixture_mapvk rejects any virtual-keyboard host layout lookup.
     * Exercise both queued key messages for the AZERTY-sensitive keys
     * as well as a digit and the four native editor commands. */
    static const unsigned keys[]={'Z','W','A','Q','M','0','9',32,8,13,27};
    static const unsigned scans[]={0x2c,0x11,0x1e,0x10,0x32,0x0b,0x0a,0x39,0x0e,0x1c,0x01};
    static uint16_t native_scans[6][256];
    DWORD language_id=1;
    foreground=1;minimized=0;
    save_vk_scans=&native_scans[0][0];save_vk_language=&language_id;
    for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++)
        native_scans[1][scans[i]]=(uint16_t)keys[i];
    for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++){
        vk_expected_key=keys[i];vk_expected_scan=scans[i];
        assert(queue_save_key(fixture_window(),keys[i],NULL));
    }
    /* Change the game's language while keeping the same OS fixture. */
    native_scans[2][0x11]='Z';native_scans[2][0x2c]='W';
    language_id=2;
    vk_expected_key='Z';vk_expected_scan=0x11;
    assert(queue_save_key(fixture_window(),'Z',NULL));
    vk_expected_key='W';vk_expected_scan=0x2c;
    assert(queue_save_key(fixture_window(),'W',NULL));
    vk_expected_key=0;
    assert(vk_down==sizeof(keys)/sizeof(keys[0])+2u&&vk_up==vk_down);
    assert(!queue_save_key(fixture_window(),0,NULL));
    language_id=6;assert(!queue_save_key(fixture_window(),'Z',NULL));
    save_vk_scans=NULL;save_vk_language=NULL;
    DWORD submenu=1,edit=1,width=640,height=480,background=0;
    const char *language="KEYBOARD";
    save_submenu=&submenu;save_edit=&edit;save_vk_installed=1;
    save_vk=(ScSaveKeyboard){0};save_vk.active=1;
    save_name_font=fixture_vk_font;save_models.draw=fixture_model_draw;
    sc_status=(ScStatusRuntime){.font=fixture_vk_font,.blit=fixture_vk_blit,
        .background=&background,.keyboard=&language,.key=fixture_save_key,
        .mouse=fixture_guide_mouse,.save_arrow_mouse=sc_save_arrow_mouse,.menu_width=&width,.menu_height=&height};
    model_draws=0;
    assert(sc_save_draw_models(10)==10&&sc_save_vk_clump(10)==10&&!model_draws);
    sc_save_name_draw("1:TEST",0,8,84,1);
    assert(save_vk_painted&&vk_clears==2&&vk_markers==1&&vk_font_calls==44);
    sc_save_name_draw("1:TEST",0,8,84,1);
    assert(vk_clears==2&&vk_font_calls==45);
    unsigned old=arrow_calls;
    assert(sc_guide_mouse(-.25f,-.35f,0,0)==0&&arrow_calls==old+1&&arrow_key=='A');
    assert(sc_guide_mouse(.1f,.28f,0,0)==0&&arrow_calls==old+2&&arrow_key==13);
    sc_save_name_draw("1:TEST",0,8,84,1);
    assert(vk_clears==4&&vk_markers==2);
    edit=0;sc_save_name_draw("1:TEST",0,8,84,1);
    assert(!save_vk_painted&&vk_clears==6&&sc_save_vk_clump(10)==110&&model_draws==1);
    assert(sc_guide_mouse(0,0,0,0)==99);
    sc_save_vk_reset();save_vk_installed=0;save_submenu=save_edit=NULL;
    save_models=(ScSaveModels){0};sc_status=(ScStatusRuntime){0};
}
static DWORD *hotplug_device;
static unsigned hotplug_turns;
static DWORD WINAPI fixture_hotplug_key(DWORD key,DWORD mod,DWORD arg){
    assert(key==VK_RIGHT&&!mod&&!arg&&*hotplug_device==1);
    *hotplug_device=0;++hotplug_turns;return 0;
}
static void __cdecl fixture_hotplug_init(void){}
static void test_controls_hotplug(void){
    DWORD submenu=2,page=0,mode=1,device=1,rotation=0,transition=0,texture=0;
    unsigned char available=1;
    const char *language="KEYBOARD";
    ScSdl3 controller={0};
    controller.module=(HMODULE)(uintptr_t)1;controller.id=7;
    hotplug_device=&device;
    sc_status=(ScStatusRuntime){.font=fixture_guide_font,.init=fixture_hotplug_init,
        .key=fixture_hotplug_key,.joystick_available=&available,.pad=&controller,
        .texture=&texture,.submenu=&submenu,.mode=&mode,.page=&page,.device=&device,
        .rotation_count=&rotation,.transition_count=&transition,.keyboard=&language,.guide_enabled=1};
    assert(sc_guide_capture_mode()==1&&available&&sc_status.old_mode==1);
    controller.id=0;rotation=3;
    sc_guide_sync_devices();
    assert(!available&&device==1&&hotplug_turns==0);
    rotation=0;sc_guide_sync_devices();
    assert(!available&&device==0&&hotplug_turns==1);
    assert(sc_guide_capture_mode()==0&&sc_status.old_mode==1);
    controller.id=8;sc_guide_sync_devices();
    assert(available&&device==0&&hotplug_turns==1);
    /* Removing the last pad from its detail pages restores keyboard. */
    page=1;device=1;sc_status.guide_active=sc_status.guide_device=1;
    controller.id=0;sc_guide_sync_devices();
    assert(!available&&page==0&&device==0&&!sc_status.guide_active&&hotplug_turns==2);
    sc_status=(ScStatusRuntime){0};hotplug_device=NULL;
}
static void test_keyboard_editor(void){
    static unsigned char map[SC_K_SIZE],available;
    static DWORD submenu=2,page=1,texture=0,background=0,transition=0,rotation=0,width=640,height=400;
    static const char *language="KEYBOARD";
    assert(sc_key_reset(map)==SC_KEY_OK);
    sc_status=(ScStatusRuntime){.font=fixture_guide_font,.blit=fixture_guide_blit,.mouse=fixture_guide_mouse,
        .save_keyboard=fixture_save_keyboard,.keymap=map,.joystick_available=&available,.menu_width=&width,.menu_height=&height,
        .pad=&pad,.texture=&texture,.background=&background,.submenu=&submenu,.mode=&editor_mode,
        .page=&page,.rotation_count=&rotation,.transition_count=&transition,.keyboard=&language,
        .guide_enabled=1,.guide_active=1,.editor_enabled=1,.old_mode=1};
    assert(sc_guide_mouse(-.1f,-.27f,0,0)==99&&!sc_status.edit_action);
    assert(sc_guide_mouse(.1f,-.27f,0,0)==0&&sc_status.edit_action==SC_K_LEFT);
    assert(!sc_guide_key('L',0,0)&&sc_status.edit_message==SC_EDIT_CONFLICT&&editor_saves==0);
    assert(!sc_guide_key(VK_ESCAPE,0,0)&&!sc_status.edit_action&&sc_status.edit_message==SC_EDIT_CANCELLED);
    assert(sc_key_find(map,SC_K_LEFT)==VK_LEFT);
    assert(sc_guide_mouse(.1f,-.27f,0,0)==0);
    assert(!sc_guide_key('G',0,0)&&sc_status.edit_message==SC_EDIT_SAVED&&editor_saves==1&&editor_mode==2);
    assert(sc_key_find(map,SC_K_LEFT)=='G');
    /* A supplemental controller pulse follows the user's live assignment. */
    assert(sc_key_rebind(map,SC_K_TARGET,'G')==SC_KEY_CONFLICT);
    assert(sc_key_rebind(map,SC_K_TARGET,'H')==SC_KEY_OK);
    assert(sc_key_rebind(map,SC_K_CALL,'T')==SC_KEY_OK);
    foreground=1;minimized=0;
    unsigned before=target_down;
    assert(queue_action(fixture_window(),SC_K_CALL,VK_HOME,0x01470000u,"hatch_queued",NULL));
    assert(target_down==before+1);
    sc_status.guide_page=5;
    assert(sc_guide_mouse(.1f,-.27f,0,0)==0&&sc_status.edit_action==SC_K_RESET);
    assert(!sc_guide_key(VK_RETURN,0,0)&&editor_saves==2&&editor_mode==2);
    assert(sc_key_find(map,SC_K_LEFT)==VK_LEFT&&sc_key_find(map,SC_K_CALL)==VK_HOME);
    sc_status=(ScStatusRuntime){0};
}

static struct {
    DWORD matrix,mode;
    float x,y,z,angle;
    unsigned calls;
} motion_rotation;
static DWORD WINAPI fixture_motion_rotate(DWORD matrix,float x,float y,float z,float angle,DWORD mode){
    motion_rotation.matrix=matrix;motion_rotation.mode=mode;
    motion_rotation.x=x;motion_rotation.y=y;motion_rotation.z=z;motion_rotation.angle=angle;
    ++motion_rotation.calls;
    return 0xabc12345u;
}
static void check_motion_call(ScMotionRotate fn,float x,float y,float z,float a,DWORD mode,float expected){
    unsigned calls=motion_rotation.calls;
    assert(fn(0x13572468u,x,y,z,a,mode)==0xabc12345u);
    assert(motion_rotation.calls==calls+1&&motion_rotation.matrix==0x13572468u&&motion_rotation.mode==mode);
    assert(motion_rotation.x==x&&motion_rotation.y==y&&motion_rotation.z==z);
    float error=motion_rotation.angle-expected;
    assert(error>-.0001f&&error<.0001f);
}
static void test_motion_transport(void){
    static const ScMotionRotate avoid[]={sc_motion_avoid_0,sc_motion_avoid_1,sc_motion_avoid_2,
                                         sc_motion_avoid_3,sc_motion_avoid_4};
    float dt=0.f;
    DWORD phase=2,demo=0,record=0;
    unsigned char pause=0;
    sc_motion_clock=(ScMotionClock){&dt,&phase,&demo,&record,&pause};
    sc_motion_original=fixture_motion_rotate;
    sc_motion_trial=1;
    /* Each row integrates one second. The last alternates 5 and 28 1/3 ms. */
    const unsigned rates[]={30,48,60,120,60};
    for(unsigned row=0;row<5;row++){
        unsigned fps=rates[row];
        sc_motion_stats=(ScMotionStats){0};
        for(unsigned n=0;n<fps;n++){
            dt=row==4?(n%2?.34f:.06f):12.f/fps;
            float scale=row==4?(n%2?.85f:.15f):30.f/fps;
            float yaw=n%2?-4.f:4.f;
            check_motion_call(sc_motion_yaw,0,-1,0,yaw,2,yaw*scale);
            for(unsigned i=0;i<5;i++){
                check_motion_call(avoid[i],0,1,0,10,2,10.f*scale);
                assert(sc_motion_stats.avoid[i]==n+1);
            }
        }
        assert(sc_motion_stats.yaw==fps&&sc_motion_stats.requested==4.f*fps);
        assert(sc_motion_stats.applied>119.999f&&sc_motion_stats.applied<120.001f);
        assert(sc_motion_stats.scaled==(fps==30?0u:6u*fps));
    }
    sc_motion_stats=(ScMotionStats){0};
    /* A zero tick never turns. A slow tick must never amplify a turn. */
    for(unsigned n=0;n<2;n++){
        dt=n?.8f:0.f;
        check_motion_call(sc_motion_yaw,0,-1,0,-3,2,n?-3.f:0.f);
        for(unsigned i=0;i<5;i++)check_motion_call(avoid[i],0,1,0,10,2,n?10.f:0.f);
    }
    assert(sc_motion_stats.yaw==2&&sc_motion_stats.requested==6.f&&sc_motion_stats.applied==3.f);
    assert(sc_motion_stats.scaled==6);
    for(unsigned i=0;i<5;i++)assert(sc_motion_stats.avoid[i]==2);
    sc_motion_stats=(ScMotionStats){0};
    /* Pass through inactive states, invalid deltas and unrelated rotations. */
    for(unsigned gate=0;gate<7;gate++){
        dt=gate==5?-.1f:gate==6?9.f:.2f;
        sc_motion_trial=gate!=0;phase=gate==1?1u:2u;
        pause=gate==2;demo=gate==3;record=gate==4;
        assert(sc_motion_delta()<0.f);
        check_motion_call(sc_motion_yaw,0,-1,0,4,2,4);
        for(unsigned i=0;i<5;i++)check_motion_call(avoid[i],0,1,0,10,2,10);
    }
    dt=.2f;
    check_motion_call(sc_motion_yaw,0,-1,0,0,2,0);
    check_motion_call(sc_motion_yaw,0,-1,0,5,2,5);
    check_motion_call(sc_motion_yaw,0,1,0,4,2,4);
    check_motion_call(sc_motion_yaw,0,-1,0,4,1,4);
    for(unsigned i=0;i<5;i++){
        check_motion_call(avoid[i],0,1,0,9,2,9);
        check_motion_call(avoid[i],0,-1,0,10,2,10);
        check_motion_call(avoid[i],0,1,0,10,3,10);
        assert(!sc_motion_stats.avoid[i]);
    }
    assert(!sc_motion_stats.yaw&&!sc_motion_stats.requested&&!sc_motion_stats.applied);
    assert(!sc_motion_stats.scaled&&!sc_motion_stats.flyers&&!sc_motion_stats.civilians&&!sc_motion_stats.shots);
    sc_motion_trial=0;sc_motion_original=NULL;sc_motion_clock=(ScMotionClock){0};
    puts("SCORCHED_MOTION_TRANSPORT_PASS");
}

static void test_ground_policy(void){
    assert(SetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",NULL));
    assert(SetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",NULL));
    assert(sc_ground_policy()==SC_GROUND_DEFAULT);
    assert(SetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",L"1"));
    assert(sc_ground_policy()==SC_GROUND_DEFAULT);
    assert(SetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",L"0"));
    assert(sc_ground_policy()==SC_GROUND_DISABLED);
    assert(SetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",L"1"));
    assert(SetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",L"1"));
    assert(sc_ground_policy()==SC_GROUND_CADENCE);
    assert(SetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",NULL));
    assert(sc_ground_policy()==SC_GROUND_CADENCE);
    assert(SetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",L"0"));
    assert(sc_ground_policy()==SC_GROUND_DEFAULT);
    assert(SetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",NULL));
}

static DWORD bird_actor,bird_hit,bird_queries;
static DWORD WINAPI fixture_bird_query(DWORD actor,DWORD mask){
    assert(actor==bird_actor&&mask==0x1391u);
    ++bird_queries;
    return bird_hit;
}
static unsigned bird_rotations;
static float bird_expected_angle=10.f;
static DWORD WINAPI fixture_bird_rotate(DWORD matrix,float x,float y,float z,float angle,DWORD mode){
    assert(!x&&y==1.f&&!z&&angle==bird_expected_angle&&mode==2u);
    ++bird_rotations;
    float *m=(float*)(uintptr_t)matrix;
    /* A non-zero local X offset projects onto Y only after rotation. */
    m[1]=1.f;m[5]=0.f;
    return matrix;
}
static void test_bird_clearance(void){
    ScBirdProfile profile=sc_bird_profiles[0];
    DWORD body[SC_BIRD_STRIDE/4]={0},obstacle[0x9c/4]={0};
    float m[16]={0},top=1.f,center_x=0.01f;
    DWORD matrix=(DWORD)(uintptr_t)m;
    profile.query=(DWORD)(uintptr_t)fixture_bird_query;
    profile.rotate=(DWORD)(uintptr_t)fixture_bird_rotate;
    sc_bird_profile=&profile;
    bird_actor=(DWORD)(uintptr_t)body;
    bird_hit=(DWORD)(uintptr_t)obstacle;
    obstacle[0x54/4]=0x80;
    memcpy(obstacle+0x98/4,&top,4);
    body[0x18/4]=matrix;body[0x30/4]=0x3dcccccdu;body[0x80/4]=1;
    memcpy(body+0x24/4,&center_x,4);
    unsigned before=bird_queries;
    for(unsigned test=0;test<6;++test){
        memset(&sc_birds,0,sizeof(sc_birds));
        sc_bird_clearance=test!=2u;
        sc_birds.active=1;sc_birds.level=test==3u?4u:1u+test%2u;
        profile.workers=test==1u?0x10000u:bird_actor;
        profile.soldiers=test==1u?bird_actor:0x20000u;
        body[0x54/4]=test==1u?0x20u:2u;
        body[0x84/4]=test==4u;
        body[0x18/4]=matrix+(test==5u?4u:0u);
        for(unsigned n=1;n<=8;n++){
            m[1]=0.f;m[5]=1.f;m[13]=1.075f;
            assert(sc_bird_query(bird_actor,0x1391u)==bird_hit);
            assert(sc_bird_rotate(matrix,0,1,0,10,2)==matrix);
            assert(!sc_birds.pending_actor&&sc_birds.longest==n&&sc_birds.turns==n);
            if(test<2u&&n==8u){
                assert(m[13]>1.09499f&&m[13]<1.09501f&&sc_birds.lifts==1u);
            }else assert(m[13]>1.07499f&&m[13]<1.07501f&&!sc_birds.lifts);
        }
        assert(sc_birds.attempts==(test!=2u&&test!=3u?1u:0u));
        assert(!sc_birds.misses);
    }
    assert(bird_queries-before==48&&bird_rotations==48);
    /* A high-rate run still waits 133 ms. Civilian and guided projectile
     * callers use the same code, but never inherit the previous turn. */
    DWORD phase=2,demo=0,record=0;
    unsigned char pause=0;
    float dt=.1f;
    sc_motion_profile=sc_motion_profiles;
    sc_motion_clock=(ScMotionClock){&dt,&phase,&demo,&record,&pause};
    sc_motion_trial=1;sc_motion_stats=(ScMotionStats){0};
    memset(&sc_birds,0,sizeof(sc_birds));
    sc_birds.active=1;sc_birds.level=1;
    body[0x18/4]=matrix;body[0x84/4]=0;
    bird_expected_angle=2.5f;
    for(unsigned n=1;n<=16;n++){
        m[13]=1.075f;
        assert(sc_bird_query(bird_actor,0x1391u)==bird_hit);
        assert(sc_bird_rotate(matrix,0,1,0,10,2)==matrix);
        assert(sc_birds.lifts==(n==16u));
    }
    assert(sc_motion_stats.flyers==16&&sc_motion_stats.scaled==16);
    bird_expected_angle=10.f;
    for(unsigned i=0;i<2;i++){
        bird_actor=i?sc_motion_profile->shots:sc_motion_profile->civilians;
        assert(sc_bird_query(bird_actor,0x1391u)==bird_hit);
        assert(sc_bird_rotate(matrix,0,1,0,10,2)==matrix);
    }
    assert(sc_birds.lifts==1&&sc_motion_stats.civilians==1&&sc_motion_stats.shots==1);
    assert(sc_motion_stats.scaled==16&&sc_birds.calls==16);
    sc_motion_trial=0;sc_motion_clock=(ScMotionClock){0};
    sc_motion_stats=(ScMotionStats){0};sc_motion_profile=NULL;
    sc_bird_profile=NULL;sc_bird_clearance=0;
    memset(&sc_birds,0,sizeof(sc_birds));
    puts("SCORCHED_BIRD_CLEARANCE_PASS");
}
static void test_bird_transport(void){
    ScBirdProfile profile=sc_bird_profiles[0];
    DWORD obstacle[0x58/4]={0};
    profile.query=(DWORD)(uintptr_t)fixture_bird_query;
    sc_bird_profile=&profile;
    bird_actor=profile.workers;
    bird_hit=(DWORD)(uintptr_t)obstacle;
    obstacle[0x54/4]=0x10;
    assert(sc_bird_query(bird_actor,0x1391u)==bird_hit&&!sc_birds.calls);
    sc_birds.active=1;
    for(unsigned i=0;i<8;i++)assert(sc_bird_query(bird_actor,0x1391u)==bird_hit);
    assert(sc_birds.calls==8&&sc_birds.turns==8&&sc_bird_repeated(&sc_birds.track[0]));
    bird_actor=profile.soldiers;
    obstacle[0x54/4]=1;
    assert(sc_bird_query(bird_actor,0x1391u)==bird_hit);
    bird_hit=0;
    assert(!sc_bird_query(bird_actor,0x1391u));
    assert(sc_birds.track[SC_WORKERS].contact.calls==2&&sc_birds.turns==8);
    bird_actor++;
    assert(!sc_bird_query(bird_actor,0x1391u));
    assert(bird_queries==12&&sc_birds.calls==10&&!sc_birds.misses);
    sc_bird_profile=NULL;
    memset(&sc_birds,0,sizeof(sc_birds));
}

int main(void){
    test_bird_transport();
    test_bird_clearance();
    test_motion_transport();
    test_ground_policy();
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",L"C:\\test\\SDL3.dll"));
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",NULL));
    sc_pad_session_begin_early(NULL);
    assert(!initializations);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",L"1"));
    sc_pad_session_begin_early(NULL);
    sc_pad_session_begin_early(NULL);
    assert(initializations==1);
    expect(0,32767,32767,0);
    assert(!sc_pad_session_select_native(32,NULL));

    /* Holding a button when the game enumerates must never activate it. */
    sample=(ScPadSample){.id=7,.buttons=SP_SOUTH,.lx=32767};
    unsigned before=polls;
    assert(sc_pad_session_select_native(0,NULL));
    assert(polls==before+2);
    assert(!sc_pad_session_select_native(1,NULL));
    expect(1,32767,32767,0);
    foreground=1;
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7};
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7,.buttons=SP_SOUTH|SP_NORTH,.lx=32767,.ly=-32768};
    expect(1,65534,0,1);

    /* Alt-Tab or minimize clears controls; resume requires neutral. */
    foreground=0;
    expect(1,32767,32767,0);
    foreground=1;
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7};
    expect(1,32767,32767,0);
    sample.rt=32767;sample.ly=32767;
    expect(1,32767,65534,2);
    minimized=1;
    expect(1,32767,32767,0);
    minimized=0;
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7};
    expect(1,32767,32767,0);
    sample.buttons=SP_WEST;
    expect(1,32767,32767,0);

    /* Disconnect and replacement never leak the old controller's holds. */
    sample=(ScPadSample){0};
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=8,.buttons=SP_NORTH};
    expect(1,32767,32767,0);
    sample.buttons=0;
    expect(1,32767,32767,0);
    sample.buttons=SP_NORTH;
    expect(1,32767,32767,0);
    sc_pad_session_stop(NULL);
    assert(shutdowns==1);
    expect(0,32767,32767,0);

    /* Failed discovery cannot add a slot after native capability caching. */
    sc_pad_session_begin_early(NULL);
    sample=(ScPadSample){0};
    assert(!sc_pad_session_select_native(0,NULL));
    sample.id=9;
    assert(!sc_pad_session_select_native(0,NULL));
    expect(0,32767,32767,0);
    sc_pad_session_stop(NULL);
    sc_pad_session_begin_early(NULL);
    assert(sc_pad_session_select_native(0,NULL));
    expect(1,32767,32767,0);
    sc_pad_session_stop(NULL);
    assert(initializations==3&&shutdowns==3);
    test_route();
    test_controls_menu_operands();
    test_binding();
    test_intro();
    test_engine_screens();
    test_score_keyboard();
    test_save_carousel();
    test_static_briefing();
    test_menu_focus();
    test_save_arrows();
    test_save_keyboard();
    test_international_keyboard();
    test_save_delete_keys();
    test_save_delete_files();
    test_save_empty_atlas();
    test_controls_hotplug();
    test_keyboard_editor();
    puts("SCORCHED_NATIVE_SESSION_FIXTURE_PASS");
    return 0;
}
