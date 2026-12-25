/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_SAVE_NAV_H
#define SCORCHED_SAVE_NAV_H
#include <stdint.h>

typedef struct {
    unsigned armed;
    int direction;
    uint32_t last;
} ScSaveNav;

/* Require neutral on entry/owner/focus changes. Each deflection emits one
 * native key pulse, then held input repeats only after the actual game
 * animation is idle and the wall-clock interval has elapsed. */
static inline int sc_save_nav_step(ScSaveNav *nav,int x,unsigned active,
                                   unsigned ready,uint32_t now){
    if(!active){
        *nav=(ScSaveNav){0};
        return 0;
    }
    if(x>=-8000&&x<=8000){
        nav->armed=1;
        nav->direction=0;
        return 0;
    }
    int direction=x<=-16000?-1:x>=16000?1:0;
    if(!nav->armed||!ready||!direction)return 0;
    if(direction==nav->direction&&(uint32_t)(now-nav->last)<250u)return 0;
    nav->direction=direction;
    nav->last=now;
    return direction;
}
/* The name row is an eight-pixel font on the native 128x128 panel.
 * Leave the outer eight pixels free for the two navigation arrowheads. */
static inline int sc_save_name_x(const char *text){
    unsigned n=0;
    while(n<15u&&text[n])++n;
    return n<=14u?(int)((128u-8u*n)/2u):8;
}
static inline int sc_save_arrow_hit(float x,float y,unsigned w,unsigned h){
    if((w!=320u&&w!=640u)||(h!=200u&&h!=400u&&h!=480u)||
       !(x>=-1.0f&&x<=1.0f&&y>=-1.0f&&y<=1.0f))return 0;
    unsigned scale=w/320u;
    float tx=64.0f+x*(float)w/(2.0f*scale),ty=64.0f+y*(float)h/(2.0f*scale);
    /* Native 3D arrowheads, the same size as the controls arrows,
     * centered near x=11/117 and y=88 in the 128-square panel. */
    if(ty<78.0f||ty>=98.0f)return 0;
    if(tx>=1.0f&&tx<13.0f)return -1;
    if(tx>=115.0f&&tx<127.0f)return 1;
    return 0;
}
#endif
