/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_layout.h"
#include "scorched_pointer.h"
int main(void){
    ScLayoutState s={0};
    ScPadState p={.owner=1,.armed=1,.lx=32767,.ly=-32768,.held=SP_UP|SP_RIGHT};
    ScLegacyJoy value;
    assert(!sc_layout_gameplay(&s,&p,SP_UP|SP_RIGHT,100));
    p.physical=SP_UP|SP_SOUTH;p.held|=SP_SOUTH|SP_RT;p.analog=SP_RT;
    assert(sc_layout_gameplay(&s,&p,SP_SOUTH|SP_RT,101)==SP_UP);
    ScPadState native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value));
    assert(value.x==SC_JOY_MAX&&value.y==SC_JOY_MIN&&value.buttons==3);
    p.ly=0;p.physical=SP_DOWN|SP_SOUTH;
    assert(sc_layout_gameplay(&s,&p,SP_DOWN,102)==SP_DOWN);
    native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value));
    assert(value.y==SC_JOY_CENTER&&value.buttons==3);
    p.physical=SP_UP|SP_DOWN;
    assert(!sc_layout_gameplay(&s,&p,SP_UP,102));
    p.physical=0;p.analog=SP_RT;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==2);
    p.physical=SP_SOUTH;p.analog=0;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==1);
    /* Second R2 press must be visible even during full steering and fire. */
    p.analog=SP_RT;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==3);
    p.analog=0;p.physical=0;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==0&&value.x==SC_JOY_MAX);
    p.lx=8000;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==0);
    p.ly=-8001;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==0&&value.y<SC_JOY_CENTER);
    p.ly=p.lx=0;p.physical=SP_SOUTH;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==1);
    p.physical=SP_UP;native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value)&&value.buttons==0);
    ScPointerViewport v=sc_pointer_viewport(1536,960);
    assert(v.x==128&&v.y==0&&v.w==1280&&v.h==960);
    assert(sc_pointer_oem_coords(128,0,1536,960)==0);
    assert(sc_pointer_oem_coords(1407,959,1536,960)==(399u<<16|1535u));
    assert(sc_pointer_oem_coords(-500,-500,1536,960)==0);
    assert(sc_pointer_oem_coords(9999,9999,1536,960)==(399u<<16|1535u));
    v=sc_pointer_viewport(640,800);
    assert(v.x==0&&v.y==160&&v.w==640&&v.h==480);
    assert(sc_pointer_oem_coords(639,639,640,800)==(399u<<16|639u));
    p.held=0;p.physical=0;
    p.rx=16000;
    assert(sc_layout_gameplay(&s,&p,0,103)==SC_LAYOUT_TARGET);
    p.rx=10000;
    assert(!sc_layout_gameplay(&s,&p,0,104));
    p.rx=9999;
    assert(!sc_layout_gameplay(&s,&p,0,105));
    p.rx=0;p.ry=-16000;
    assert(sc_layout_gameplay(&s,&p,0,106)==SC_LAYOUT_TARGET);
    p.rx=p.ry=0;
    p.physical=SP_LB;p.held=SP_LB|SP_LT;
    assert(!sc_layout_gameplay(&s,&p,SP_LB|SP_LT,200));
    p.physical=0;p.held=0;
    assert(sc_layout_gameplay(&s,&p,0,300)==(SC_LAYOUT_ITEM_NEXT|SC_LAYOUT_WEAPON_NEXT));
    p.physical=SP_LB;p.held=SP_LB|SP_LT;
    assert(!sc_layout_gameplay(&s,&p,SP_LB|SP_LT,400));
    assert(!sc_layout_gameplay(&s,&p,0,849));
    assert(sc_layout_gameplay(&s,&p,0,850)==(SC_LAYOUT_ITEM_PREV|SC_LAYOUT_WEAPON_PREV));
    assert(!sc_layout_gameplay(&s,&p,0,2000));
    p.physical=0;p.held=0;
    assert(!sc_layout_gameplay(&s,&p,0,3000));
    p.held=SP_LT;
    assert(!sc_layout_gameplay(&s,&p,SP_LT,UINT32_MAX-200u));
    p.held=0;
    assert(sc_layout_gameplay(&s,&p,0,300)==SC_LAYOUT_WEAPON_PREV);
    p.held=SP_LT;
    assert(!sc_layout_gameplay(&s,&p,SP_LT,400));
    s=(ScLayoutState){0};p.held=0; /* cancel on context/focus/owner change */
    assert(!sc_layout_gameplay(&s,&p,0,410));
    assert(sc_layout_weapon_index(10,0)==0&&sc_layout_weapon_index(10,1)==9);
    for(unsigned i=0;i<10;i++){
        assert(sc_layout_weapon_index(i,0)==(i+1u)%10u);
        assert(sc_layout_weapon_index(i,1)==(i+9u)%10u);
    }
    puts("SCORCHED_ACTIVE_LAYOUT_PASS");return 0;
}
