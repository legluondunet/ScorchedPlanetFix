/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the production session using a deterministic SDL transport and
 * window focus fixture. Real Windows ABI, no physical pad or game assets.
 * The actual SDL loader remains covered by the separate lifecycle smoke. */
#include "scorched_sdl3.h"
#include <assert.h>
#include <stdio.h>
static ScPadSample sample;
static unsigned foreground, minimized, polls, initializations, shutdowns;
static HWND fixture_window(void){return (HWND)(uintptr_t)1;}
static HWND fixture_foreground(void){return foreground?fixture_window():NULL;}
static BOOL fixture_iconic(HWND h){assert(h==fixture_window());return (BOOL)minimized;}
#define GetForegroundWindow fixture_foreground
#define IsIconic fixture_iconic
#include "scorched_pad_session.c"
#undef GetForegroundWindow
#undef IsIconic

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
int main(void){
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
    expect(1,65534,0,9);

    /* Alt-Tab or minimize clears controls; resume requires neutral. */
    foreground=0;
    expect(1,32767,32767,0);
    foreground=1;
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7};
    expect(1,32767,32767,0);
    sample.buttons=SP_EAST;sample.ly=32767;
    expect(1,32767,65534,2);
    minimized=1;
    expect(1,32767,32767,0);
    minimized=0;
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=7};
    expect(1,32767,32767,0);
    sample.buttons=SP_WEST;
    expect(1,32767,32767,4);

    /* Disconnect and replacement never leak the old controller's holds. */
    sample=(ScPadSample){0};
    expect(1,32767,32767,0);
    sample=(ScPadSample){.id=8,.buttons=SP_NORTH};
    expect(1,32767,32767,0);
    sample.buttons=0;
    expect(1,32767,32767,0);
    sample.buttons=SP_NORTH;
    expect(1,32767,32767,8);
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
    puts("SCORCHED_NATIVE_SESSION_FIXTURE_PASS");
    return 0;
}
