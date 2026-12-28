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
/* The native panel displays 1-based labels, but files are numbered 0..7.
 * The save header starts with 0x56, a four-byte field and a 16-byte name.
 * Require an exact displayed-name match before offering disk deletion. */
static inline unsigned sc_save_delete_name(unsigned slot,const char *label,char name[16]){
    if(slot>=8u||!label||label[0]!=(char)('1'+slot)||label[1]!=':')return 0;
    unsigned n=0;
    while(n<16u&&label[n+2u]){name[n]=label[n+2u];++n;}
    if(!n||n>=16u)return 0;
    while(n<16u)name[n++]=0;
    return 1;
}
static inline unsigned sc_save_delete_header(const unsigned char header[21],const char name[16]){
    if(header[0]!=0x56u||!name[0])return 0;
    for(unsigned n=0;n<16u;n++){
        if(header[n+5u]!=(unsigned char)name[n])return 0;
        if(!name[n])return 1;
    }
    return 0;
}
/* Matrox's original save format begins with the name, without the
 * 3dfx V2 marker/version. The caller must qualify the native format. */
static inline unsigned sc_save_delete_header_matrox(const unsigned char header[21],const char name[16]){
    if(!name[0])return 0;
    for(unsigned n=0;n<16u;n++){
        if(header[n]!=(unsigned char)name[n])return 0;
        if(!name[n])return 1;
    }
    return 0;
}
/* Cache/restore a single original 64x64 atlas quadrant. Never modify
 * adjacent slots; the renderer supplies its native format and pitch. */
static inline unsigned sc_save_tile_offset(unsigned slot,unsigned bpp,unsigned pitch){
    return (slot&1u)*64u*(bpp/8u)+((slot&2u)?64u*pitch:0u);
}
static inline void sc_save_tile_copy(unsigned char *atlas,unsigned char *tile,
                                     unsigned slot,unsigned bpp,unsigned pitch,unsigned restore){
    unsigned row=64u*(bpp/8u),offset=sc_save_tile_offset(slot,bpp,pitch);
    for(unsigned y=0;y<64u;y++)
        for(unsigned x=0;x<row;x++){
            unsigned a=offset+y*pitch+x,t=y*row+x;
            if(restore)atlas[a]=tile[t];else tile[t]=atlas[a];
        }
}
enum { SC_DELETE_NO_DECISION, SC_DELETE_YES, SC_DELETE_NO };
typedef struct { unsigned decision,painted; uint32_t since; } ScSaveDeletePress;
static inline unsigned sc_save_delete_press(ScSaveDeletePress *p,unsigned confirm,uint32_t now){
    if(p->decision)return 0;
    p->decision=confirm?SC_DELETE_YES:SC_DELETE_NO;p->painted=0;p->since=now;
    return 1;
}
static inline unsigned sc_save_delete_due(ScSaveDeletePress *p,uint32_t now){
    if(!p->decision)return 0;
    /* Hold the selected control visibly for at least 150 ms, even if a
     * slow/blocked frame delayed its first paint after input. */
    if(!p->painted){p->painted=1;p->since=now;return 0;}
    return (uint32_t)(now-p->since)>=150u?p->decision:0u;
}
/* Hit test the central, otherwise unused strip beneath the name/GO row.
 * During confirmation, YES and NO have separate targets. */
static inline int sc_save_delete_hit(float x,float y,unsigned w,unsigned h,unsigned pending){
    if((w!=320u&&w!=640u)||(h!=200u&&h!=400u&&h!=480u)||
       !(x>=-1.0f&&x<=1.0f&&y>=-1.0f&&y<=1.0f))return 0;
    unsigned scale=w/320u;
    float tx=64.0f+x*(float)w/(2.0f*scale),ty=64.0f+y*(float)h/(2.0f*scale);
    if(pending&&tx>=0.0f&&tx<20.0f&&ty>=0.0f&&ty<14.0f)return -1;
    if(ty<(pending?119.0f:113.0f)||ty>=128.0f||tx<32.0f||tx>=96.0f)return 0;
    if(!pending)return 1;
    return tx<64.0f?1:-1;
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
/* Reverse the live native language's physical scan-code table.
 * Virtual keyboard keys denote literal characters independent of both
 * the host keyboard and the current game language. Only ordinary set-1
 * scans are needed for the name editor's alphanumerics and commands. */
static inline unsigned sc_save_vk_scan(const uint16_t *table,unsigned key){
    if(!table||!((key>='A'&&key<='Z')||(key>='0'&&key<='9')||
                 key==32u||key==8u||key==13u||key==27u))return 0;
    for(unsigned scan=1;scan<128u;scan++)
        if(table[scan]==key)return scan;
    return 0;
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
static inline unsigned sc_name_vk_step(ScSaveKeyboard *k,int rx,int ry,
                                      uint32_t physical,uint32_t pressed,
                                      unsigned escape,uint32_t now,unsigned score){
    if(!k->active)return 0;
    int neutral=rx>=-8000&&rx<=8000&&ry>=-8000&&ry<=8000;
    if(!k->armed){
        if(neutral&&!physical&&!pressed&&!escape)k->armed=1;
        return 0;
    }
    if(escape||(pressed&SP_EAST))return score?0u:27u;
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
    if(score){
        /* The results screen has room for two rows of eighteen keys. */
        unsigned row=k->selected/18u,col=k->selected%18u;
        if(d==1||d==-1)col=(col+(d>0?1u:17u))%18u;
        else row=1u-row;
        k->selected=row*18u+col;
    }else sc_save_vk_move(k,d);
    return 0;
}
static inline unsigned sc_save_vk_step(ScSaveKeyboard *k,int rx,int ry,
                                      uint32_t physical,uint32_t pressed,
                                      unsigned escape,uint32_t now){
    return sc_name_vk_step(k,rx,ry,physical,pressed,escape,now,0);
}
static inline unsigned sc_score_vk_step(ScSaveKeyboard *k,int rx,int ry,
                                       uint32_t physical,uint32_t pressed,
                                       unsigned escape,uint32_t now){
    return sc_name_vk_step(k,rx,ry,physical,pressed,escape,now,1);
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
