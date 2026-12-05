/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "scorched_pad_session.h"
static unsigned ready,stopped;
static void report(const char *kind,unsigned id,unsigned held,unsigned pressed,unsigned released){
    (void)id;(void)held;(void)pressed;(void)released;
    if(lstrcmpA(kind,"ready")==0)ready++;
    if(lstrcmpA(kind,"stopped")==0)stopped++;
}
int wmain(int argc,wchar_t **argv){
    assert(argc==2);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",argv[1]));
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",NULL));
    sc_pad_session_begin_early(report);
    assert(!ready);
    assert(SetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",L"1"));
    sc_pad_session_begin_early(report);
    assert(ready==1);
    sc_pad_session_begin_early(report);
    assert(ready==1);
    assert(!sc_pad_session_select_native(32,report));
    unsigned x=1,y=2,buttons=3;
    assert(!sc_pad_session_native_snapshot(NULL,&x,&y,&buttons,report));
    assert(x==32767&&y==32767&&!buttons);
    sc_pad_session_stop(report);
    assert(stopped==1);
    puts("SCORCHED_EARLY_SESSION_PASS");
    return 0;
}
