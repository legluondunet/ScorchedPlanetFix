/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_SAVE_NAV_H
#define SCORCHED_SAVE_NAV_H
#include <stdint.h>
#include "scorched_pad.h"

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
/* Six rows of alphanumerics, then four editing commands. Native save
 * input is still responsible for length, character filtering and IO. */
enum { SC_VK_SPACE=36, SC_VK_DELETE, SC_VK_OK, SC_VK_CANCEL, SC_VK_COUNT };
typedef struct {
    unsigned active,armed,selected;
    int direction;
    uint32_t last;
} ScSaveKeyboard;
static inline unsigned sc_save_vk_key(unsigned i){
    if(i<26u)return 'A'+i;
    if(i<36u)return '0'+i-26u;
    switch(i){
    case SC_VK_SPACE:return 32u;
    case SC_VK_DELETE:return 8u;
    case SC_VK_OK:return 13u;
    case SC_VK_CANCEL:return 27u;
    default:return 0;
    }
}
/* The native name editor receives US set-1 physical scan codes. The
 * virtual keyboard selects literal characters, not physical keys on the
 * user's current OS layout. Never translate these with MapVirtualKey. */
static inline unsigned sc_save_vk_scan(unsigned key){
    static const unsigned char letters[26]={
        0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,
        0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c
    };
    if(key>='A'&&key<='Z')return letters[key-'A'];
    if(key>='0'&&key<='9')return key=='0'?0x0bu:key-'0'+1u;
    switch(key){
    case 32u:return 0x39u;
    case 8u:return 0x0eu;
    case 13u:return 0x1cu;
    case 27u:return 0x01u;
    default:return 0;
    }
}
static inline void sc_save_vk_move(ScSaveKeyboard *k,int d){
    unsigned row=k->selected<36u?k->selected/6u:6u;
    unsigned col=k->selected<36u?k->selected%6u:k->selected-36u;
    if(d==1||d==-1){
        unsigned n=row==6u?4u:6u;
        col=(col+n+(d>0?1u:n-1u))%n;
    }else{
        row=(row+(d>0?1u:6u))%7u;
        if(row==6u&&col>3u)col=3u;
    }
    k->selected=row*6u+col;
}
static inline unsigned sc_save_vk_step(ScSaveKeyboard *k,int rx,int ry,
                                      uint32_t physical,uint32_t pressed,
                                      unsigned escape,uint32_t now){
    if(!k->active)return 0;
    int neutral=rx>=-8000&&rx<=8000&&ry>=-8000&&ry<=8000;
    if(!k->armed){
        if(neutral&&!physical&&!pressed&&!escape)k->armed=1;
        return 0;
    }
    if(escape||(pressed&SP_EAST))return 27u;
    if(pressed&SP_NORTH)return 13u;
    if(pressed&SP_WEST)return 8u;
    if(pressed&SP_LB)return 32u;
    if(pressed&SP_SOUTH)return sc_save_vk_key(k->selected);
    unsigned dirs=physical&(SP_LEFT|SP_RIGHT|SP_UP|SP_DOWN);
    int d=0;
    if(dirs){
        if(dirs==SP_LEFT)d=-1;
        else if(dirs==SP_RIGHT)d=1;
        else if(dirs==SP_UP)d=-2;
        else if(dirs==SP_DOWN)d=2;
    }else if(rx>=16000||rx<=-16000||ry>=16000||ry<=-16000){
        int ax=rx<0?-rx:rx,ay=ry<0?-ry:ry;
        d=ax>=ay?(rx<0?-1:1):(ry<0?-2:2);
    }
    if(!d){
        if(neutral&&!dirs)k->direction=0;
        return 0;
    }
    if(d==k->direction&&(uint32_t)(now-k->last)<220u)return 0;
    k->direction=d;k->last=now;
    sc_save_vk_move(k,d);
    return 0;
}
static inline int sc_save_vk_hit(float x,float y,unsigned w,unsigned h){
    if((w!=320u&&w!=640u)||(h!=200u&&h!=400u&&h!=480u)||
       !(x>=-1.0f&&x<=1.0f&&y>=-1.0f&&y<=1.0f))return -1;
    unsigned scale=w/320u;
    float tx=64.0f+x*(float)w/(2.0f*scale),ty=64.0f+y*(float)h/(2.0f*scale);
    if(tx>=0.0f&&tx<20.0f&&ty>=0.0f&&ty<14.0f)return SC_VK_CANCEL;
    if(tx>=16.0f&&tx<112.0f&&ty>=16.0f&&ty<82.0f)
        return (int)((ty-16.0f)/11.0f)*6+(int)((tx-16.0f)/16.0f);
    if(tx>=0.0f&&tx<128.0f&&ty>=92.0f&&ty<104.0f)
        return SC_VK_SPACE+(int)(tx/32.0f);
    return -1;
}
#endif
