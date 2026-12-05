/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "scorched_actions.h"
static void check(ScActionState *s,ScActionContext ctx,uint32_t id,unsigned ready,uint32_t b,
                  uint32_t h,uint32_t p,uint32_t r,uint32_t pulses){
    ScActions a=sc_actions_step(s,ctx,id,ready,b);
    assert(a.held==h&&a.pressed==p&&a.released==r&&a.pulses==pulses);
}
int main(void){
    ScActionState s={0};
    const ScActionContext g=SC_CONTEXT_GAMEPLAY,m=SC_CONTEXT_MENU;
    check(&s,SC_CONTEXT_UNKNOWN,1,1,SP_SOUTH,0,0,0,0);
    check(&s,g,1,1,SP_SOUTH,0,0,0,0);
    check(&s,g,1,1,0,0,0,0,0);
    check(&s,g,1,1,SP_UP|SP_LT|SP_RT,SC_ACT_UP|SC_ACT_ACCELERATE|SC_ACT_FIRE,SC_ACT_UP|SC_ACT_ACCELERATE|SC_ACT_FIRE,0,0);
    check(&s,g,1,1,SP_UP|SP_LT|SP_RT|SP_SOUTH,SC_ACT_UP|SC_ACT_ACCELERATE|SC_ACT_FIRE,0,0,SC_ACT_TRANSFORM);
    check(&s,g,1,1,SP_UP|SP_LT|SP_RT|SP_SOUTH,SC_ACT_UP|SC_ACT_ACCELERATE|SC_ACT_FIRE,0,0,0);
    check(&s,g,1,1,SP_WEST|SP_NORTH|SP_EAST,0,0,SC_ACT_UP|SC_ACT_ACCELERATE|SC_ACT_FIRE,SC_ACT_HATCH|SC_ACT_MAP|SC_ACT_TURN);
    check(&s,g,1,1,SP_LB|SP_RB,0,0,0,0);
    check(&s,g,1,1,0,0,0,0,0);
    check(&s,g,1,1,SP_RB|SP_START,0,0,0,SC_ACT_CAMERA_NEXT|SC_ACT_PAUSE);
    check(&s,g,1,1,SP_LEFT|SP_RIGHT|SP_UP|SP_DOWN,0,0,0,0);
    check(&s,g,1,1,SP_LEFT|SP_RT,SC_ACT_LEFT|SC_ACT_FIRE,SC_ACT_LEFT|SC_ACT_FIRE,0,0);
    check(&s,m,1,1,SP_LEFT|SP_RT|SP_SOUTH,0,0,SC_ACT_LEFT|SC_ACT_FIRE,0);
    check(&s,m,1,1,SP_SOUTH,0,0,0,0); /* no transform -> confirm bleed */
    check(&s,m,1,1,0,0,0,0,0);
    check(&s,m,1,1,SP_DOWN|SP_SOUTH,SC_ACT_DOWN,SC_ACT_DOWN,0,SC_ACT_CONFIRM);
    check(&s,m,1,1,SP_DOWN|SP_SOUTH,SC_ACT_DOWN,0,0,0);
    check(&s,m,1,1,SP_EAST|SP_LT|SP_RT,0,0,SC_ACT_DOWN,SC_ACT_BACK);
    check(&s,m,1,1,0,0,0,0,0);
    check(&s,m,1,1,SP_SOUTH|SP_EAST,0,0,0,0);
    check(&s,m,1,0,SP_UP,0,0,0,0);
    check(&s,m,1,1,SP_UP,0,0,0,0);
    check(&s,m,1,1,0,0,0,0,0);
    check(&s,m,1,1,SP_UP,SC_ACT_UP,SC_ACT_UP,0,0);
    check(&s,m,2,1,SP_UP,0,0,SC_ACT_UP,0);
    check(&s,m,2,1,0,0,0,0,0);
    check(&s,m,2,1,SP_UP,SC_ACT_UP,SC_ACT_UP,0,0);
    check(&s,SC_CONTEXT_UNKNOWN,2,1,SP_UP,0,0,SC_ACT_UP,0);
    check(&s,g,2,1,0,0,0,0,0);
    check(&s,g,2,1,SP_RT,SC_ACT_FIRE,SC_ACT_FIRE,0,0);
    check(&s,g,0,1,SP_RT,0,0,SC_ACT_FIRE,0);
    assert(sc_action_default_vk(SC_ACT_UP)==0x26);
    assert(sc_action_default_vk(SC_ACT_DOWN)==0x28);
    assert(sc_action_default_vk(SC_ACT_LEFT)==0x25);
    assert(sc_action_default_vk(SC_ACT_RIGHT)==0x27);
    assert(sc_action_default_vk(SC_ACT_ACCELERATE)==0x10);
    assert(sc_action_default_vk(SC_ACT_FIRE)==0x11);
    assert(sc_action_default_vk(SC_ACT_TRANSFORM)==0x23);
    assert(sc_action_default_vk(SC_ACT_HATCH)==0x24);
    assert(sc_action_default_vk(SC_ACT_MAP)==0x09);
    assert(sc_action_default_vk(SC_ACT_TURN)==0x20);
    assert(!sc_action_default_vk(SC_ACT_CONFIRM)&&!sc_action_default_vk(SC_ACT_BACK));
    assert(!sc_action_default_vk(SC_ACT_PAUSE)&&!sc_action_default_vk(SC_ACT_CAMERA_NEXT));
    puts("SCORCHED_ACTION_POLICY_PASS");return 0;
}
