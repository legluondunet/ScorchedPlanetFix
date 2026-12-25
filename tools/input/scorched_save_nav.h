/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_SAVE_NAV_H
#define SCORCHED_SAVE_NAV_H
#include "scorched_pad.h"

typedef struct {
    unsigned armed;
    int direction;
    uint32_t last;
} ScSaveNav;

/* Require neutral on entry/owner/focus changes. Each physical D-pad press emits one
 * native key pulse, then held input repeats only after the actual game
 * animation is idle and the wall-clock interval has elapsed. */
static inline int sc_save_nav_step(ScSaveNav *nav,uint32_t physical,unsigned active,
                                   unsigned ready,uint32_t now){
    if(!active){
        *nav=(ScSaveNav){0};
        return 0;
    }
    uint32_t buttons=physical&(SP_LEFT|SP_RIGHT);
    if(!buttons){
        nav->armed=1;
        nav->direction=0;
        return 0;
    }
    int direction=buttons==SP_LEFT?-1:buttons==SP_RIGHT?1:0;
    if(!nav->armed||!ready||!direction)return 0;
    if(direction==nav->direction&&(uint32_t)(now-nav->last)<250u)return 0;
    nav->direction=direction;
    nav->last=now;
    return direction;
}
#endif
