/* SPDX-License-Identifier: GPL-3.0-or-later
 * Original fix-owned 5x7 pixel font and menu-version presentation helpers.
 * The game framebuffer is never the destination. */
#ifndef SCORCHED_MENU_VERSION_H
#define SCORCHED_MENU_VERSION_H
#include <stdint.h>
enum { SC_VERSION_MARGIN_X=6, SC_VERSION_Y=389, SC_VERSION_MAX=72 };
#define SC_VERSION_RGB565 0xe670u /* pale gold, RGB 224/204/128 */
typedef struct { char c; unsigned char rows[7]; } ScVersionGlyph;
static const ScVersionGlyph sc_version_glyphs[]={
    {'S',{14,17,16,14,1,17,14}},
    {'P',{30,17,17,30,16,16,16}},
    {'F',{31,16,16,30,16,16,16}},
    {'D',{30,17,17,17,17,17,30}},
    {'X',{17,17,10,4,10,17,17}},
    {'M',{17,27,21,21,17,17,17}},
    {'c',{0,0,14,17,16,17,14}},
    {'o',{0,0,14,17,17,17,14}},
    {'r',{0,0,22,25,16,16,16}},
    {'h',{16,16,30,17,17,17,17}},
    {'e',{0,0,14,17,31,16,14}},
    {'d',{1,1,15,17,17,17,15}},
    {'l',{12,4,4,4,4,4,14}},
    {'a',{0,0,14,1,15,17,15}},
    {'n',{0,0,30,17,17,17,17}},
    {'t',{8,8,28,8,8,9,6}},
    {'i',{4,0,12,4,4,4,14}},
    {'x',{0,0,17,10,4,10,17}},
    {'f',{6,9,8,28,8,8,8}},
    {'b',{16,16,30,17,17,17,30}},
    {'0',{14,17,19,21,25,17,14}},
    {'1',{4,12,4,4,4,4,14}},
    {'2',{14,17,1,2,4,8,31}},
    {'3',{30,1,1,14,1,1,30}},
    {'4',{2,6,10,18,31,2,2}},
    {'5',{31,16,30,1,1,17,14}},
    {'6',{6,8,16,30,17,17,14}},
    {'7',{31,1,2,4,8,8,8}},
    {'8',{14,17,17,14,17,17,14}},
    {'9',{14,17,17,15,1,2,12}},
    {'-',{0,0,0,31,0,0,0}},
    {'.',{0,0,0,0,0,12,12}},
    {' ',{0,0,0,0,0,0,0}},
};
static inline const unsigned char *sc_version_glyph(char c){
    static const unsigned char unknown[7]={31,17,2,4,4,0,4};
    for(unsigned i=0;i<sizeof(sc_version_glyphs)/sizeof(sc_version_glyphs[0]);i++)
        if(sc_version_glyphs[i].c==c)return sc_version_glyphs[i].rows;
    return unknown;
}
typedef struct {unsigned hits,misses,visible;} ScVersionVisibility;
static inline unsigned sc_version_visible(ScVersionVisibility *s,unsigned phase,unsigned icons){
    if(phase!=0u&&phase!=5u){*s=(ScVersionVisibility){0};return 0;}
    if(icons>=(s->visible?1u:2u)){
        if(s->hits<2u)++s->hits;
        s->misses=0;
    }else{
        s->hits=0;
        if(s->misses<4u)++s->misses;
    }
    s->visible=s->visible?s->misses<4u:s->hits>=2u;
    return s->visible;
}
/* Destination is a private 640x400 RGB565 presentation copy. */
static inline void sc_version_paint(uint16_t *pixels,const char *label){
    unsigned len=0;
    while(len<SC_VERSION_MAX&&label[len])++len;
    unsigned left=640u-SC_VERSION_MARGIN_X-len*6u;
    for(unsigned i=0;i<len;i++){
        const unsigned char *rows=sc_version_glyph(label[i]);
        for(unsigned y=0;y<7;y++)for(unsigned x=0;x<5;x++)
            if(rows[y]&(1u<<(4u-x)))
                pixels[(SC_VERSION_Y+y)*640u+left+i*6u+x]=SC_VERSION_RGB565;
    }
}
#endif
