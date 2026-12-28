/* SPDX-License-Identifier: GPL-3.0-or-later
 * Verified native selector-status sites for the supplied x86 executables.
 * Only extend the root label's background restoration and redirect the
 * associated native font call. Never replace global language resources. */
#ifndef SCORCHED_CONTROLS_STATUS_H
#define SCORCHED_CONTROLS_STATUS_H
#include "scorched_carousel.h"
#include <stddef.h>
typedef struct {
    uint32_t device,clear,call,font,blit,texture,keyboard,joystick;
    unsigned matrox;
} ScStatusProfile;
/* RVAs, not absolute in-process addresses. */
static const ScStatusProfile sc_status_profiles[]={
    {0xc2f8c,0x2fa52,0x2fb3d,0x30ff0,0x31190,0xc3550,0x11580c,0x115810,0},
    {0xc2f8c,0x2f88b,0x2f976,0x30e30,0x30fd0,0xc3520,0x1157dc,0x1157e0,0},
    {0xcd1e4,0x45170,0x4cfca,0x4e290,0x4e380,0xcd760,0x1165b0,0x1165ac,1},
};
typedef struct {const ScStatusProfile *profile;ScCarouselPlan edits;} ScStatusPlan;
static int sc_status_bytes(const unsigned char *p,const char *pattern,const char *mask,unsigned n){
    for(unsigned i=0;i<n;i++)if(mask[i]!='?'&&p[i]!=(unsigned char)pattern[i])return 0;
    return 1;
}
static uint32_t sc_status_target(const unsigned char *p,uint32_t address){
    return address+5u+sc_carousel_read(p+1,4);
}
static const unsigned char *sc_status_code(const unsigned char *code,unsigned len,
                                           uint32_t code_rva,uint32_t rva,unsigned n){
    if(rva<code_rva||n>len||rva-code_rva>len-n)return NULL;
    return code+(rva-code_rva);
}
static int sc_status_match(const ScStatusProfile *p,const unsigned char *code,unsigned len,
                           uint32_t base,uint32_t code_rva,uint32_t device){
    if(device!=base+p->device)return 0;
    const unsigned char *c=sc_status_code(code,len,code_rva,p->clear-13u,p->matrox?80u:186u);
    const unsigned char *f=sc_status_code(code,len,code_rva,p->font,10);
    const unsigned char *call=sc_status_code(code,len,code_rva,p->call-11u,27u);
    if(!c||!f||!call)return 0;
    if(!sc_status_bytes(f,"\x83\xec\x24\x53\x56\x57\x33\xdb\x55\xa1","xxxxxxxxxx",10))return 0;
    /* Both native text routines are stdcall with five stack arguments. */
    const unsigned char *end=sc_status_code(code,len,code_rva,p->font+(p->matrox?0xe4u:0xe1u),3);
    if(!end||!sc_status_bytes(end,"\xc2\x14\x00","xxx",3))return 0;
    c+=13;call+=11;
    const uint32_t tex=base+p->texture,k=base+p->keyboard,j=base+p->joystick;
    if(!p->matrox){
        if(!sc_status_bytes(c,"\x6a\x00\x6a\x08\x68\x80\x00\x00\x00\xa1\x00\x00\x00\x00\x6a\x64\x8b\x0d\x00\x00\x00\x00\x6a\x00\x6a\x64\x6a\x00\x50\x51\xe8","xxxxxxxxxx????xxxx????xxxxxxxxx",31)||
           sc_carousel_read(c+10,4)!=tex||sc_carousel_read(c+18,4)!=tex+16u||
           sc_status_target(c+30,base+p->clear+30u)!=base+p->blit||
           call[0]!=0xe8||sc_status_target(call,base+p->call)!=base+p->font)return 0;
        if(!sc_status_bytes(c-13,"\x83\x3d\x00\x00\x00\x00\x00\x0f\x85","xx????xxx",9)||
           sc_carousel_read(c-11,4)!=device+0x1cu||
           !sc_status_bytes(call-7,"\xa1\x00\x00\x00\x00\x50\x51\xe8","x????xxx",8)||
           sc_carousel_read(call-6,4)!=tex||call[5]!=0x80||call[6]!=0x3d||
           sc_carousel_read(call+7,4)!=device+4u||call[11]!=0)return 0;
        for(unsigned i=0;i<2;i++){
            const unsigned char *b=c+35u+69u*i;
            uint32_t ptr=i?j:k;
            if(!sc_status_bytes(b,"\x83\x3d\x00\x00\x00\x00\x00\x75\x00\x6a\x01\xba\x10\x00\x00\x00\x6a\x64\x8b\x3d","xx?????x?xxxxxxxxxxx",20)||
               sc_carousel_read(b+2,4)!=device||b[6]!=i||sc_carousel_read(b+20,4)!=ptr||
               b[45]!=0x8b||b[46]!=0x0d||sc_carousel_read(b+47,4)!=ptr||
               b[58]!=0xa1||sc_carousel_read(b+59,4)!=tex||b[63]!=0x50)return 0;
            uint32_t at=base+p->clear+35u+69u*i+64u;
            if(!i){if(b[64]!=0xe9||sc_status_target(b+64,at)!=base+p->call-1u)return 0;}
            else if(b[64]!=0xeb||at+2u+(uint32_t)(int32_t)(int8_t)b[65]!=base+p->call-1u)return 0;
        }
    }else{
        /* Matrox does not redraw a keyboard/joystick caption each frame.
         * Verify the controls texture initializer (RESET and CONFIG), and
         * intercept the page read in that selector's own render branch.
         * The original MOV is reproduced by the callback's EAX result. */
        if(!sc_status_bytes(c,"\x6a\x01\x8b\x0d\x00\x00\x00\x00\x6a\x70\x8b\x15\x00\x00\x00\x00\x6a\x10\x51\x52\xe8",
                            "xxxx????xxxx????xxxxx",21)||
           sc_carousel_read(c+4,4)!=tex||sc_carousel_read(c+12,4)!=k||
           c[-5]!=0xe8||sc_status_target(c-5,base+p->clear-5u)!=base+p->blit||
           sc_status_target(c+20,base+p->clear+20u)!=base+p->font||
           !sc_status_bytes(c+25,"\x8b\x0d\x00\x00\x00\x00\x85\xc9\x75\x1d","xx????xxxx",10)||
           sc_carousel_read(c+27,4)!=device+0x1cu||
           !sc_status_bytes(c+35,"\x6a\x01\xa1\x00\x00\x00\x00\x6a\x70\x8b\x0d\x00\x00\x00\x00\x6a\x40\x50\x51\xe8",
                            "xxx????xxxx????xxxxx",20)||
           sc_carousel_read(c+46,4)!=j||sc_carousel_read(c+38,4)!=tex||
           sc_status_target(c+54,base+p->clear+54u)!=base+p->font||
           !sc_status_bytes(call-11,"\xa1\x00\x00\x00\x00\x50\xe8","x????xx",7)||
           sc_carousel_read(call-10,4)!=device-16u||
           !sc_status_bytes(call,"\xa1\x00\x00\x00\x00\x83\xf8\x02\x0f\x85","x????xxxxx",10)||
           sc_carousel_read(call+1,4)!=device+0x1cu)return 0;
        const unsigned char *blit_end=sc_status_code(code,len,code_rva,p->blit+0xebu,3);
        if(!blit_end||!sc_status_bytes(blit_end,"\xc2\x24\x00","xxx",3))return 0;
    }
    return 1;
}
static int sc_status_plan(const unsigned char *code,unsigned len,uint32_t base,uint32_t code_rva,
                          uint32_t device,uint32_t replacement,ScStatusPlan *out){
    out->profile=NULL;out->edits.count=out->edits.matched=0;
    if(!code||!replacement)return 0;
    for(unsigned i=0;i<sizeof(sc_status_profiles)/sizeof(sc_status_profiles[0]);i++){
        const ScStatusProfile *p=sc_status_profiles+i;
        if(!sc_status_match(p,code,len,base,code_rva,device))continue;
        if(out->profile)return 0;
        out->profile=p;
    }
    if(!out->profile)return 0;
    const ScStatusProfile *p=out->profile;
    /* Copy the underlying background through row 119 every frame, then
     * replace both old root labels by one freshly drawn controller name. */
    if(p->matrox){
        out->edits.patch[0]=(ScCarouselPatch){p->call-code_rva,1,0xa1,0xe8};
    }else{
        out->edits.patch[0]=(ScCarouselPatch){p->clear-code_rva+3u,1,8u,20u};
    }
    out->edits.patch[1]=(ScCarouselPatch){p->call-code_rva+1u,4,
        sc_carousel_read(code+p->call-code_rva+1u,4),replacement-(base+p->call+5u)};
    out->edits.count=2;out->edits.matched=1;
    return 1;
}
#endif
