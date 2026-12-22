/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental two-item original controls selector. All nine anchors
 * must match exactly once before the runtime changes a single byte.
 * Relocated addresses and call displacements are masked. The two
 * observed Glide stack layouts must match consistently. */
#ifndef SCORCHED_CAROUSEL_H
#define SCORCHED_CAROUSEL_H
#include <stdint.h>
#define SC_POS180 0xfffffffeu
#define SC_NEG180 0xfffffffdu
#define SC_SMALL_SCALE 0x3727c5acu
#define SC_CAROUSEL_SIGS 9u
#define SC_CAROUSEL_EDITS 16u
typedef struct { unsigned offset,length; uint32_t value; } ScCarouselEdit;
typedef struct {
    const char *bytes,*mask;
    unsigned length,device_offset;
    int device_delta;
    unsigned edits;
    ScCarouselEdit edit[3];
} ScCarouselSig;
typedef struct { unsigned offset,length; uint32_t before,after; } ScCarouselPatch;
typedef struct { unsigned count,matched; ScCarouselPatch patch[SC_CAROUSEL_EDITS]; } ScCarouselPlan;
static const ScCarouselSig sc_glide_carousel[] = {
    /* joystick angle */
    {"\x6a\x03\x68\x00\x00\xf0\x42\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x02\x68\xcd\xcc\x4c\x3e\x68\xcd\xcc\x4c\x3e\x68\xcd\xcc\x4c\x3e\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x01\xe8\x00\x00\x00\x00\x50\x8b\x0d\x00\x00\x00\x00\x51\xe8\x00\x00\x00\x00",
     "xxxxxxxxxxxxxxxxx????xx????xxxxxxxxxxxxxxxxxx????xx????xxx????xxx????xx????",75, 65, -12, 1, {
        {3, 4, 0x43340000u},
    }},
    /* mouse model scale */
    {"\x6a\x02\x68\x9a\x99\x99\x3e\x68\x9a\x99\x99\x3e\x68\x9a\x99\x99\x3e\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x01\xe8\x00\x00\x00\x00\x50\x8b\x0d\x00\x00\x00\x00\x51\xe8\x00\x00\x00\x00",
     "xxxxxxxxxxxxxxxxxx????xx????xxx????xxx????xx????",48, 38, -4, 3, {
        {3, 4, SC_SMALL_SCALE},
        {8, 4, SC_SMALL_SCALE},
        {13, 4, SC_SMALL_SCALE},
    }},
    /* initial rotation */
    {"\x8b\x35\x00\x00\x00\x00\x85\xf6\x7e\x31\x6a\x01\x68\x00\x00\xf0\xc2\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x02\xe8\x00\x00\x00\x00\x50\xa1\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x4e\x75\xcf",
     "xx????xxxxxxxxxxxxxxxxxxxxx????xx????xxx????xx????xx????xxx",59, 2, 0, 1, {
        {13, 4, 0xc3340000u},
    }},
    /* mouse hit rejection */
    {"\x8b\x44\x24\x14\x2b\x05\x00\x00\x00\x00\x83\xf8\x01\x1b\xff\x83\xe7\x03\x4f\x85\xff\x0f\x8c\x00\x00\x00\x00",
     "xxxsxx????xxxxxxxxxxxxx????",27, 6, -4, 1, {
        {17, 1, 0},
    }},
    /* mouse click angle */
    {"\xc1\xe6\x03\xa3\x00\x00\x00\x00\x89\x3d\x00\x00\x00\x00\x8d\x0c\x76\x8d\x14\x89\x89\x54\x24\x10",
     "xxxx????xx????xxxxxxxxxs",24, 10, 0, 2, {
        {0, 3, 0x909090u},
        {17, 3, 0x3cd16bu},
    }},
    /* left wrap angle */
    {"\xd9\x05\x00\x00\x00\x00\xa3\x00\x00\x00\x00\xff\x0d\x00\x00\x00\x00\xda\x35\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x79\x0a\xc7\x05\x00\x00\x00\x00\x02\x00\x00\x00",
     "xx????x????xx????xx????xx????xxxx????xxxx",41, 13, 0, 2, {
        {2, 4, SC_POS180},
        {37, 1, 1},
    }},
    /* left wrap skip */
    {"\xff\x0d\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x0f\x89\x00\x00\x00\x00\xc7\x05\x00\x00\x00\x00\x02\x00\x00\x00",
     "xx????xx????xx????xx????xxxx",28, 2, 0, 1, {
        {24, 1, 1},
    }},
    /* right wrap angle */
    {"\xd9\x05\x00\x00\x00\x00\xa3\x00\x00\x00\x00\xff\x05\x00\x00\x00\x00\xda\x35\x00\x00\x00\x00\x83\x3d\x00\x00\x00\x00\x02\xd9\x1d\x00\x00\x00\x00\x7e\x0a\xc7\x05\x00\x00\x00\x00\x00\x00\x00\x00",
     "xx????x????xx????xx????xx????xxx????xxxx????xxxx",48, 13, 0, 2, {
        {2, 4, SC_NEG180},
        {29, 1, 1},
    }},
    /* right wrap skip */
    {"\xff\x05\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x83\x3d\x00\x00\x00\x00\x02\x0f\x8e\x00\x00\x00\x00\xc7\x05\x00\x00\x00\x00\x00\x00\x00\x00",
     "xx????xx????xx????xxx????xx????xxxx",35, 2, 0, 1, {
        {18, 1, 1},
    }},
};
static const ScCarouselSig sc_matrox_carousel[] = {
    /* joystick angle */
    {"\x6a\x03\x68\x00\x00\xf0\x42\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x02\x68\xcd\xcc\x4c\x3e\x68\xcd\xcc\x4c\x3e\x68\xcd\xcc\x4c\x3e\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x01\xe8\x00\x00\x00\x00\x50\x8b\x0d\x00\x00\x00\x00\x51\xe8\x00\x00\x00\x00",
     "xxxxxxxxxxxxxxxxx????xx????xxxxxxxxxxxxxxxxxx????xx????xxx????xxx????xx????",75, 65, -12, 1, {
        {3, 4, 0x43340000u},
    }},
    /* mouse model scale */
    {"\x6a\x02\x68\x9a\x99\x99\x3e\x68\x9a\x99\x99\x3e\x68\x9a\x99\x99\x3e\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x01\xe8\x00\x00\x00\x00\x50\x8b\x0d\x00\x00\x00\x00\x51\xe8\x00\x00\x00\x00",
     "xxxxxxxxxxxxxxxxxx????xx????xxx????xxx????xx????",48, 38, -4, 3, {
        {3, 4, SC_SMALL_SCALE},
        {8, 4, SC_SMALL_SCALE},
        {13, 4, SC_SMALL_SCALE},
    }},
    /* initial rotation */
    {"\x8b\x35\x00\x00\x00\x00\x85\xf6\x7e\x31\x6a\x01\x68\x00\x00\xf0\xc2\x6a\x00\x68\x00\x00\x80\x3f\x6a\x00\xe8\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x6a\x02\xe8\x00\x00\x00\x00\x50\xa1\x00\x00\x00\x00\x50\xe8\x00\x00\x00\x00\x4e\x75\xcf",
     "xx????xxxxxxxxxxxxxxxxxxxxx????xx????xxx????xx????xx????xxx",59, 2, 0, 1, {
        {13, 4, 0xc3340000u},
    }},
    /* mouse hit rejection */
    {"\xa1\x00\x00\x00\x00\x8b\x4c\x24\x14\x2b\xc1\x83\xf8\x01\x1b\xff\x83\xe7\x03\x4f\x85\xff\x0f\x8c\x00\x00\x00\x00",
     "x????xxxxxxxxxxxxxxxxxxx????",28, 1, -4, 1, {
        {18, 1, 0},
    }},
    /* mouse click angle */
    {"\xc1\xe6\x03\xa3\x00\x00\x00\x00\xdb\x05\x00\x00\x00\x00\x8d\x0c\x76\x89\x3d\x00\x00\x00\x00\x8d\x14\x89\x89\x54\x24\x10",
     "xxxx????xx????xxxxx????xxxxxxx",30, 19, 0, 2, {
        {0, 3, 0x909090u},
        {23, 3, 0x3cd16bu},
    }},
    /* left wrap angle */
    {"\xa1\x00\x00\x00\x00\xdb\x05\x00\x00\x00\x00\x48\xa3\x00\x00\x00\x00\xd8\x3d\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x79\x0a\xc7\x05\x00\x00\x00\x00\x02\x00\x00\x00",
     "x????xx????xx????xx????xx????xxxx????xxxx",41, 1, 0, 2, {
        {19, 4, SC_POS180},
        {37, 1, 1},
    }},
    /* left wrap skip */
    {"\xff\x0d\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x0f\x89\x00\x00\x00\x00\xc7\x05\x00\x00\x00\x00\x02\x00\x00\x00",
     "xx????xx????xx????xx????xxxx",28, 2, 0, 1, {
        {24, 1, 1},
    }},
    /* right wrap angle */
    {"\xa1\x00\x00\x00\x00\xdb\x05\x00\x00\x00\x00\x40\xa3\x00\x00\x00\x00\x83\xf8\x02\xd8\x3d\x00\x00\x00\x00\xd9\x1d\x00\x00\x00\x00\x7e\x0a\xc7\x05\x00\x00\x00\x00\x00\x00\x00\x00",
     "x????xx????xx????xxxxx????xx????xxxx????xxxx",44, 1, 0, 2, {
        {19, 1, 1},
        {22, 4, SC_NEG180},
    }},
    /* right wrap skip */
    {"\xa1\x00\x00\x00\x00\x40\xa3\x00\x00\x00\x00\x83\xf8\x02\xd9\x1d\x00\x00\x00\x00\x0f\x8e\x00\x00\x00\x00\xc7\x05\x00\x00\x00\x00\x00\x00\x00\x00",
     "x????xx????xxxxx????xx????xx????xxxx",36, 1, 0, 1, {
        {13, 1, 1},
    }},
};

static uint32_t sc_carousel_read(const unsigned char *p,unsigned n){
    uint32_t v=0;
    for(unsigned i=0;i<n;i++)v|=(uint32_t)p[i]<<(8u*i);
    return v;
}
static void sc_carousel_write(unsigned char *p,unsigned n,uint32_t v){
    for(unsigned i=0;i<n;i++)p[i]=(unsigned char)(v>>(8u*i));
}
static int sc_carousel_plan(const ScCarouselSig *s,const unsigned char *code,unsigned len,
                            uint32_t device,const unsigned char *data,unsigned dn,
                            uint32_t data_address,ScCarouselPlan *plan){
    plan->count=plan->matched=0;
    if(!code||!data||!device||dn<4u||data_address>UINT32_MAX-dn)return 0;
    unsigned stack_variant=0;
    for(unsigned a=0;a<SC_CAROUSEL_SIGS;a++){
        const ScCarouselSig *sig=s+a;
        if(sig->length>len||sig->length<4u||sig->device_offset>sig->length-4u)return 0;
        unsigned hit=0,matches=0;
        for(unsigned i=0;i<=len-sig->length;i++){
            const unsigned char *p=code+i;
            if(p[0]!=(unsigned char)sig->bytes[0]||
               sc_carousel_read(p+sig->device_offset,4)!=device+(uint32_t)sig->device_delta)continue;
            unsigned j=0;
            while(j<sig->length){
                unsigned char expected=(unsigned char)sig->bytes[j];
                if(sig->mask[j]!='?'&&p[j]!=expected&&
                   !(sig->mask[j]=='s'&&p[j]+4u==expected))break;
                ++j;
            }
            if(j==sig->length){if(matches++)return 0;hit=i;}
        }
        if(matches!=1u)return 0;
        /* 's' denotes one of two known stack displacements, never a wildcard.
         * Both Glide anchors must agree on the executable's stack layout. */
        for(unsigned j=0;j<sig->length;j++)if(sig->mask[j]=='s'){
            unsigned variant=code[hit+j]==(unsigned char)sig->bytes[j]?1u:2u;
            if(stack_variant&&stack_variant!=variant)return 0;
            stack_variant=variant;
        }
        for(unsigned k=0;k<sig->edits;k++){
            const ScCarouselEdit *e=&sig->edit[k];
            if(!e->length||e->length>4u||e->offset>sig->length-e->length||
               plan->count>=SC_CAROUSEL_EDITS)return 0;
            unsigned off=hit+e->offset;
            uint32_t before=sc_carousel_read(code+off,e->length),after=e->value;
            if(after==SC_POS180||after==SC_NEG180){
                uint32_t old=after==SC_POS180?0x42f00000u:0xc2f00000u;
                uint32_t target=after==SC_POS180?0x43340000u:0xc3340000u;
                if(e->length!=4u||before<data_address||before-data_address>dn-4u||
                   sc_carousel_read(data+(before-data_address),4)!=old)return 0;
                unsigned j=0;
                for(;j<=dn-4u;j+=4u)if(sc_carousel_read(data+j,4)==target)break;
                if(j>dn-4u)return 0;
                after=data_address+j;
            }else{
                for(unsigned j=0;j<e->length;j++)if(sig->mask[e->offset+j]!='x')return 0;
            }
            for(unsigned j=0;j<plan->count;j++){
                const ScCarouselPatch *q=&plan->patch[j];
                if(off<q->offset+q->length&&q->offset<off+e->length)return 0;
            }
            ScCarouselPatch *q=&plan->patch[plan->count++];
            q->offset=off;q->length=e->length;q->before=before;q->after=after;
        }
        ++plan->matched;
    }
    return 1;
}
#endif
