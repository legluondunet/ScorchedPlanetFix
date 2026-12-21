/* SPDX-License-Identifier: GPL-3.0-or-later
 * The two presentation backends retain a centered 4:3 game image. */
#ifndef SCORCHED_POINTER_H
#define SCORCHED_POINTER_H
typedef struct {int x,y,w,h;} ScPointerViewport;
static inline ScPointerViewport sc_pointer_viewport(int w,int h){
    if(w<1||h<1||w>32767||h>32767)return (ScPointerViewport){0};
    int vw=w,vh=w*3/4;
    if(vh>h){vh=h;vw=h*4/3;}
    return (ScPointerViewport){(w-vw)/2,(h-vh)/2,vw,vh};
}
static inline int sc_pointer_clamp(int n,int lo,int hi){
    return n<lo?lo:n>=hi?hi-1:n;
}
/* Clamp to the picture and convert to the original OEM mouse coordinate
 * contract: X normalized by GetClientRect width, Y by fixed 400. */
static inline unsigned sc_pointer_oem_coords(int x,int y,int w,int h){
    ScPointerViewport v=sc_pointer_viewport(w,h);
    if(v.w<2||v.h<2)return ((unsigned)y&0xffffu)<<16|((unsigned)x&0xffffu);
    x=sc_pointer_clamp(x,v.x,v.x+v.w)-v.x;
    y=sc_pointer_clamp(y,v.y,v.y+v.h)-v.y;
    unsigned px=(unsigned)(x*(w-1)/(v.w-1));
    unsigned py=(unsigned)(y*399/(v.h-1));
    return (py<<16)|px;
}
#endif
