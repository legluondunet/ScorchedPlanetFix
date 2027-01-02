/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_layout.h"
#include "scorched_pointer.h"
static void test_pointer_speed(void){
    for(int fps=30;fps<=120;fps*=2){
        double x=0,y=0,fine=0;
        int right=0,up=0,slow=0;
        for(int i=0;i<fps;i++){
            right+=sc_pointer_axis(32767,480,1.0/fps,&x);
            up+=sc_pointer_axis(-32768,960,1.0/fps,&y);
            slow+=sc_pointer_axis(8200,480,1.0/fps,&fine);
        }
        assert(right==1200&&up==-2400&&slow==9);
        assert(fine>0&&fine<1);
        assert(!sc_pointer_axis(8000,480,1.0/fps,&fine)&&fine==0);
    }
    double rem=0;
    assert(sc_pointer_axis(32767,480,0.015,&rem)==18);
    assert(sc_pointer_axis(32767,480,0.008,&rem)==9);
    assert(sc_pointer_axis(-32768,480,0.008,&rem)==-9);
    assert(!sc_pointer_axis(-8000,480,0.05,&rem)&&rem==0);
}
int main(void){
    test_pointer_speed();
    ScLayoutState s={0};
    ScPadState p={.owner=1,.armed=1,.lx=32767,.ly=-32768,.held=SP_UP|SP_RIGHT};
    ScLegacyJoy value;
    assert(!sc_layout_gameplay(&s,&p,SP_UP|SP_RIGHT));
    p.physical=SP_UP|SP_SOUTH;p.held|=SP_SOUTH|SP_RT;p.analog=SP_RT;
    assert(sc_layout_gameplay(&s,&p,SP_SOUTH|SP_RT)==SP_UP);
    ScPadState native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value));
    assert(value.x==SC_JOY_MAX&&value.y==SC_JOY_MIN&&value.buttons==3);
    p.ly=0;p.physical=SP_DOWN|SP_SOUTH;
    assert(sc_layout_gameplay(&s,&p,SP_DOWN)==0);
    native=sc_layout_native(&p);
    assert(sc_legacy_snapshot(&native,&sc_layout_native_map,&value));
    assert(value.y==SC_JOY_CENTER&&value.buttons==3);
    p.physical=SP_UP|SP_DOWN;
    assert(sc_layout_gameplay(&s,&p,SP_UP)==SP_UP);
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
    assert(sc_layout_gameplay(&s,&p,0)==SC_LAYOUT_TARGET);
    p.rx=10000;
    assert(!sc_layout_gameplay(&s,&p,0));
    p.rx=9999;
    assert(!sc_layout_gameplay(&s,&p,0));
    p.rx=0;p.ry=-16000;
    assert(sc_layout_gameplay(&s,&p,0)==SC_LAYOUT_TARGET);
    p.rx=p.ry=0;
    p.physical=SP_LB;p.held=SP_LB|SP_LT;
    assert(sc_layout_gameplay(&s,&p,SP_LB|SP_LT)==SP_LB);
    assert(!sc_layout_gameplay(&s,&p,0));
    p.physical=SP_LEFT|SP_RIGHT;p.held=SP_LEFT|SP_RIGHT;
    assert(sc_layout_gameplay(&s,&p,SP_LEFT|SP_RIGHT)==(SP_LEFT|SP_RIGHT));
    assert(!sc_layout_gameplay(&s,&p,0));
    p.physical=0;p.held=0;
    assert(!sc_layout_gameplay(&s,&p,0));
    p.physical=SP_LEFT;
    assert(sc_layout_gameplay(&s,&p,SP_LEFT)==SP_LEFT);
    p.physical=SP_DOWN|SP_LSTICK;p.held=SP_DOWN|SP_LSTICK|SP_LT;
    assert(!sc_layout_gameplay(&s,&p,p.held));
    p.physical=SP_NORTH|SP_RSTICK|SP_WEST|SP_RB;
    assert(sc_layout_gameplay(&s,&p,p.physical)==p.physical);
    assert(sc_layout_weapon_index(10)==0);
    for(unsigned i=0;i<10;i++)assert(sc_layout_weapon_index(i)==(i+1u)%10u);
    puts("SCORCHED_ACTIVE_LAYOUT_PASS");return 0;
}
