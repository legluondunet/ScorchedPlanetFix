/* SPDX-License-Identifier: GPL-3.0-or-later
 * Real SDL3 x86 lifecycle smoke. No game data and no physical pad required. */
#include <assert.h>
#include <stdio.h>
#include "scorched_sdl3.h"
static DWORD WINAPI foreign_poll(void *arg){
    ScSdl3 *s=(ScSdl3*)arg;
    ScPadEdges out={1,1,1};
    assert(!sc_sdl3_poll(s,1,&out)&&!out.held&&!out.pressed&&!out.released);
    assert(!sc_sdl3_shutdown(s,&out)&&!out.held&&!out.pressed&&!out.released);
    return 0;
}
int wmain(int argc,wchar_t **argv){
    if(argc!=2){fputs("expected verified absolute SDL3 DLL path\n",stderr);return 2;}
    for(unsigned cycle=0;cycle<2;cycle++){
        ScSdl3 s={0},second={0};ScPadEdges out={0};
        assert(!sc_sdl3_init(&s,L"SDL3.dll"));
        if(!sc_sdl3_init(&s,argv[1])){
            fprintf(stderr,"SDL3 init failed cycle=%u error=%lu\n",cycle,(unsigned long)GetLastError());return 1;
        }
        assert(!sc_sdl3_init(&second,argv[1]));
        assert(sc_sdl3_poll(&s,0,&out)&&!out.held&&!out.pressed&&!out.released);
        assert(sc_sdl3_poll(&s,1,&out)&&!out.pressed); /* first observation only arms */
        HANDLE thread=CreateThread(NULL,0,foreign_poll,&s,0,NULL);
        assert(thread&&WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);
        DWORD code=1;assert(GetExitCodeThread(thread,&code)&&code==0);CloseHandle(thread);
        Sleep(260);
        assert(sc_sdl3_poll(&s,1,&out));
        assert(sc_sdl3_poll(&s,0,&out)&&!out.held&&!out.pressed);
        assert(sc_sdl3_shutdown(&s,&out)&&!out.held&&!out.pressed&&!out.released);
        assert(!s.module&&!s.pad&&!s.thread&&!GetModuleHandleW(L"SDL3.dll"));
        assert(!sc_sdl3_poll(&s,1,&out));
    }
    puts("SCORCHED_SDL3_LIFECYCLE_PASS cycles=2");
    return 0;
}
