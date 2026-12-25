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
static inline void sc_save_arrow_pixels(uint16_t *pixels){
    /* Both RGB565 and ARGB1555 encode these values as opaque reds.
     * Mirror the original direction of the arrowheads. */
    for(unsigned y=0;y<8u;y++){
        unsigned start=(y<4u?3u-y:y-4u)*2u;
        for(unsigned x=start;x<7u;x++){
            uint16_t color=(x==start)?0xf980u:(x==6u?0xb800u:0xf800u);
            pixels[(84u+y)*128u+x]=color;
            pixels[(84u+y)*128u+127u-x]=color;
        }
    }
}
static inline int sc_save_arrow_hit(float x,float y,unsigned w,unsigned h){
    if((w!=320u&&w!=640u)||(h!=200u&&h!=400u&&h!=480u)||
       !(x>=-1.0f&&x<=1.0f&&y>=-1.0f&&y<=1.0f))return 0;
    unsigned scale=w/320u;
    float tx=64.0f+x*(float)w/(2.0f*scale),ty=64.0f+y*(float)h/(2.0f*scale);
    if(ty<82.0f||ty>=94.0f)return 0;
    if(tx>=0.0f&&tx<8.0f)return -1;
    if(tx>=120.0f&&tx<128.0f)return 1;
    return 0;
}
#endif
