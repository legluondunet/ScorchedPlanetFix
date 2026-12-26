/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_legacy_joy.h"
static void check(const ScPadState *s,const ScLegacyButtonMap *m,uint32_t x,uint32_t y,uint32_t b){
    ScLegacyJoy j={1,2,3};
    assert(sc_legacy_snapshot(s,m,&j));
    assert(j.x==x&&j.y==y&&j.buttons==b);
}
int main(void){
    uint32_t prev=0;
    for(int v=-32768;v<=32767;v++){
        uint32_t q=sc_legacy_axis((int16_t)v);
        assert(q>=prev&&q<=SC_JOY_MAX);
        if(v>=-SC_JOY_DEADZONE&&v<=SC_JOY_DEADZONE)assert(q==SC_JOY_CENTER);
        if(v<-SC_JOY_DEADZONE)assert(q<SC_JOY_CENTER);
        if(v>SC_JOY_DEADZONE)assert(q>SC_JOY_CENTER);
        prev=q;
    }
    assert(sc_legacy_axis(-32768)==SC_JOY_MIN);
    assert(sc_legacy_axis(32767)==SC_JOY_MAX);
    assert(sc_legacy_axis(-20384)==16383u);
    assert(sc_legacy_axis(20383)==49150u);
    /* Artificial button map, not a claim about game action meanings. */
    ScLegacyButtonMap map={{SP_RT,SP_LT,SP_SOUTH,SP_WEST}};
    ScLegacyButtonMap none={{0,0,0,0}};
    ScPadState s={0};
    ScPadSample p={.id=1,.lx=32767,.buttons=SP_SOUTH};
    sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    p=(ScPadSample){.id=1};
    sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    p.lx=16000;p.ly=-20384;p.rt=16000;p.lt=16000;p.buttons=SP_SOUTH|SP_WEST;
    sc_pad_step(&s,1,&p);
    check(&s,&map,sc_legacy_axis(16000),16383,15);
    check(&s,&none,sc_legacy_axis(16000),16383,0);
    p.buttons=SP_LEFT|SP_DOWN;
    sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_MIN,SC_JOY_MAX,3);
    p.buttons=SP_LEFT|SP_RIGHT|SP_UP|SP_DOWN;
    p.rt=10000;p.lt=9999;
    sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,1);
    sc_pad_step(&s,0,&p);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    sc_pad_step(&s,1,&p); /* still held on regain */
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    p=(ScPadSample){.id=1};sc_pad_step(&s,1,&p);
    p.lx=-32768;p.buttons=SP_WEST;sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_MIN,SC_JOY_CENTER,8);
    p.id=2;sc_pad_step(&s,1,&p);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    sc_pad_step(&s,1,NULL);
    check(&s,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    check(NULL,&map,SC_JOY_CENTER,SC_JOY_CENTER,0);
    ScLegacyButtonMap invalid[]={
        {{SP_RT,SP_RT,0,0}},{{SP_SOUTH|SP_EAST,0,0,0}},{{SP_UP,0,0,0}},
        {{SP_GUIDE,0,0,0}},{{1u<<31,0,0,0}}
    };
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
        ScLegacyJoy j={1,2,3};
        assert(!sc_legacy_snapshot(&s,&invalid[i],&j));
        assert(j.x==SC_JOY_CENTER&&j.y==SC_JOY_CENTER&&!j.buttons);
    }
    assert(!sc_legacy_snapshot(&s,NULL,NULL));
    puts("SCORCHED_LEGACY_JOY_PASS axis_cases=65536");
    return 0;
}
