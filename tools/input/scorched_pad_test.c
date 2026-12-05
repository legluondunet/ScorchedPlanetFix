/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_pad.h"
static void expect(ScPadState *s,int focus,const ScPadSample *p,uint32_t held,uint32_t pressed,uint32_t released){
    ScPadEdges a=sc_pad_step(s,focus,p);
    assert(a.held==held&&a.pressed==pressed&&a.released==released);
}
int main(void){
    ScPadState s={0};
    ScPadSample p={.id=7,.buttons=SP_START};
    expect(&s,1,&p,0,0,0); /* held at connect: not armed */
    p.buttons=0;expect(&s,1,&p,0,0,0);
    p.buttons=SP_SOUTH;expect(&s,1,&p,SP_SOUTH,SP_SOUTH,0);
    expect(&s,1,&p,SP_SOUTH,0,0);
    p.buttons=0;expect(&s,1,&p,0,0,SP_SOUTH);
    p.lx=-11999;expect(&s,1,&p,0,0,0);
    p.lx=-12000;expect(&s,1,&p,SP_LEFT,SP_LEFT,0);
    p.lx=-8000;p.buttons=SP_LEFT;expect(&s,1,&p,SP_LEFT,0,0);
    p.buttons=0;expect(&s,1,&p,SP_LEFT,0,0);
    p.buttons=SP_RIGHT;expect(&s,1,&p,0,0,SP_LEFT);
    p.buttons=0;expect(&s,1,&p,SP_LEFT,SP_LEFT,0);
    p.lx=-7999;expect(&s,1,&p,0,0,SP_LEFT);
    p.lx=32767;p.ly=-32768;p.rt=16000;
    expect(&s,1,&p,SP_RIGHT|SP_UP|SP_RT,SP_RIGHT|SP_UP|SP_RT,0);
    p.rt=10000;expect(&s,1,&p,SP_RIGHT|SP_UP|SP_RT,0,0);
    expect(&s,0,&p,0,0,SP_RIGHT|SP_UP|SP_RT);
    expect(&s,0,&p,0,0,0);
    expect(&s,1,&p,0,0,0); /* alt-tab: no stale held inputs */
    p=(ScPadSample){.id=7,.rx=9000};expect(&s,1,&p,0,0,0);
    p.rx=0;expect(&s,1,&p,0,0,0);
    p.rx=32767;p.ry=-32768;expect(&s,1,&p,0,0,0);
    assert(s.rx==32767&&s.ry==-32768);
    p.rx=p.ry=0;
    p.lt=16000;expect(&s,1,&p,SP_LT,SP_LT,0);
    p.lt=9999;expect(&s,1,&p,0,0,SP_LT);
    p.buttons=SP_EAST;expect(&s,1,&p,SP_EAST,SP_EAST,0);
    expect(&s,1,NULL,0,0,SP_EAST);
    p.id=8;expect(&s,1,&p,0,0,0); /* replacement must neutralize */
    p.buttons=0;expect(&s,1,&p,0,0,0);
    p.buttons=SP_START|SP_LB;expect(&s,1,&p,SP_START|SP_LB,SP_START|SP_LB,0);
    p.id=9;expect(&s,1,&p,0,0,SP_START|SP_LB);
    p.id=0;expect(&s,1,&p,0,0,0);
    puts("SCORCHED_PAD_STATE_PASS");return 0;
}
