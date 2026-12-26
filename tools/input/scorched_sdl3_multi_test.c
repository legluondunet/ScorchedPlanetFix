/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the production SDL adapter with deterministic mapped pads. */
#include "scorched_sdl3.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static ULONGLONG clock_ms;
static ULONGLONG fixture_clock(void){return clock_ms;}
#define GetTickCount64 fixture_clock
#include "scorched_sdl3.c"
#undef GetTickCount64
static ScPadSample samples[2];
static unsigned attached[2],opens,closes,updates,scans,reads;
static uint32_t ids[2];
static unsigned index_of(void *h){return (unsigned)((uintptr_t)h-1u);}
static void __cdecl update(void){++updates;}
static uint32_t *__cdecl list(int *n){++scans;*n=0;for(unsigned i=0;i<2;i++)if(attached[i])ids[(*n)++]=i+1;return ids;}
static void __cdecl free_ids(void *p){assert(p==ids);}
static void *__cdecl open_pad(uint32_t id){assert(id>=1&&id<=2);++opens;return (void*)(uintptr_t)id;}
static void __cdecl close_fixture(void *h){assert(index_of(h)<2);++closes;}
static bool __cdecl connected(void *h){return attached[index_of(h)]!=0;}
static int __cdecl real_type(void *h){return index_of(h)==0?5:2;}
static const char *__cdecl get_name(void *h){return index_of(h)==0?"Wireless Controller":"Xbox 360 Controller";}
static bool __cdecl button(void *h,int i){++reads;return (samples[index_of(h)].buttons&(1u<<i))!=0;}
static int16_t __cdecl axis(void *h,int i){
    ++reads;ScPadSample *p=&samples[index_of(h)];
    switch(i){case 0:return p->lx;case 1:return p->ly;case 2:return p->rx;case 3:return p->ry;case 4:return p->lt;default:return p->rt;}
}
static ScPadEdges poll(ScSdl3 *s,int foreground){ScPadEdges e;clock_ms+=20;assert(sc_sdl3_poll(s,foreground,&e));return e;}
int main(void){
    ScSdl3 s={0};
    s.module=(HMODULE)(uintptr_t)1;s.thread=GetCurrentThreadId();
    s.update=update;s.list=list;s.free_list=free_ids;s.open=open_pad;s.close=close_fixture;
    s.connected=connected;s.button=button;s.axis=axis;
    s.name=get_name;s.real_type=real_type;
    char label[SC_CONTROLLER_LABEL_MAX+1];
    assert(!sc_sdl3_controller_label(&s,label)&&!label[0]);
    attached[0]=attached[1]=1;
    samples[1].buttons=SP_EAST; /* held at connect: cannot steal */
    assert(!poll(&s,1).held&&s.id==1&&opens==2);
    assert(sc_sdl3_controller_label(&s,label)&&!strcmp(label,"DUALSHOCK 4"));
    assert(!poll(&s,1).held&&s.id==1);
    samples[1].buttons=0;poll(&s,1);
    samples[0].buttons=SP_SOUTH;assert(poll(&s,1).pressed==SP_SOUTH);
    samples[1].lx=9000;assert(poll(&s,1).held==SP_SOUTH&&s.id==1);
    samples[1].lx=0;samples[1].buttons=SP_NORTH;
    ScPadEdges e=poll(&s,1);assert(s.id==2&&e.held==SP_NORTH&&e.pressed==SP_NORTH&&e.released==SP_SOUTH);
    assert(sc_sdl3_controller_label(&s,label)&&!strcmp(label,"XBOX 360"));
    assert(poll(&s,1).held==SP_NORTH&&s.id==2); /* old held input cannot steal */
    samples[0].buttons=0;poll(&s,1);
    samples[0].rx=20000;e=poll(&s,1);assert(s.id==1&&e.released==SP_NORTH&&s.state.rx==20000);
    samples[0].rx=0;poll(&s,1);
    samples[1].buttons=0;poll(&s,1);
    samples[1].buttons=SP_START;assert(poll(&s,1).pressed==SP_START&&s.id==2);
    e=poll(&s,0);assert(e.released==SP_START);
    samples[0].buttons=SP_SOUTH;assert(!poll(&s,1).held&&s.id==2);
    samples[0].buttons=samples[1].buttons=0;poll(&s,1);
    samples[0].buttons=SP_WEST;assert(poll(&s,1).pressed==SP_WEST&&s.id==1);
    attached[0]=0;assert(poll(&s,1).released==SP_WEST&&s.id==0&&closes==1);
    assert(sc_sdl3_controller_label(&s,label)&&!strcmp(label,"XBOX 360"));
    assert(!poll(&s,1).held&&s.id==2);
    samples[1].buttons=SP_EAST;assert(poll(&s,1).pressed==SP_EAST);
    attached[0]=1;samples[0].buttons=SP_WEST;clock_ms+=300;
    assert(poll(&s,1).held==SP_EAST&&s.id==2&&opens==3);
    samples[0].buttons=0;poll(&s,1);
    samples[0].buttons=SP_EAST;e=poll(&s,1);
    assert(s.id==1&&e.pressed==SP_EAST&&e.released==SP_EAST);
    close_pad(&s);assert(closes==3&&!s.id&&!s.pad);
    assert(!sc_sdl3_controller_label(&s,label)&&!label[0]);
    /* Start with no controller; connect while unfocused, then return to
     * the game with a button held. Discovery must not publish that hold. */
    attached[0]=attached[1]=0;
    samples[0]=samples[1]=(ScPadSample){0};
    s.was_foreground=0;s.next_scan=0;
    unsigned before_updates=updates,before_scans=scans,before_reads=reads;
    assert(!poll(&s,0).held&&!s.id&&updates==before_updates+1&&scans==before_scans+1);
    attached[1]=1;samples[1].buttons=SP_SOUTH;
    assert(!poll(&s,0).held&&updates==before_updates+1&&opens==3);
    clock_ms+=250;
    e=poll(&s,0);
    assert(!e.held&&!e.pressed&&!e.released&&!s.id&&opens==4&&reads==before_reads);
    assert(sc_sdl3_controller_label(&s,label)&&!strcmp(label,"XBOX 360"));
    /* Foreground transition forces an immediate refresh even within the
     * 250ms scan period. A held key on the new pad stays neutral. */
    before_scans=scans;
    e=poll(&s,1);assert(scans==before_scans+1&&s.id==2&&!e.held&&!e.pressed);
    samples[1].buttons=0;assert(!poll(&s,1).held&&s.state.armed);
    samples[1].buttons=SP_SOUTH;assert(poll(&s,1).pressed==SP_SOUTH);
    assert(poll(&s,0).released==SP_SOUTH);
    attached[1]=0;clock_ms+=250;
    assert(!poll(&s,0).held&&!s.id&&closes==4&&!sc_sdl3_controller_label(&s,label));
    /* Reconnect again while unfocused, then use an ordinary fresh press. */
    attached[0]=1;samples[0].buttons=0;clock_ms+=250;
    assert(!poll(&s,0).held&&!s.id&&opens==5);
    assert(sc_sdl3_controller_label(&s,label)&&!strcmp(label,"DUALSHOCK 4"));
    assert(!poll(&s,1).held&&s.id==1&&s.state.armed);
    samples[0].buttons=SP_EAST;assert(poll(&s,1).pressed==SP_EAST);
    close_pad(&s);assert(closes==5&&!s.id&&!s.pad);
    puts("SCORCHED_SDL3_BACKGROUND_HOTPLUG_PASS");
    puts("SCORCHED_SDL3_MULTI_PAD_PASS");return 0;
}
