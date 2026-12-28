/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scorched_carousel.h"
static void fixture(const ScCarouselSig *s,unsigned stack_variant){
    unsigned char code[2048],data[16];
    const uint32_t device=0x512340u,da=0x490000u;
    memset(code,0xcc,sizeof(code));
    sc_carousel_write(data,4,0x42f00000u);
    sc_carousel_write(data+4,4,0xc2f00000u);
    sc_carousel_write(data+8,4,0x43340000u);
    sc_carousel_write(data+12,4,0xc3340000u);
    for(unsigned i=0;i<SC_CAROUSEL_SIGS;i++){
        const ScCarouselSig *q=s+i;
        unsigned char *p=code+128*i;
        assert(strlen(q->mask)==q->length);
        memcpy(p,q->bytes,q->length);
        for(unsigned j=0;j<q->length;j++)if(q->mask[j]=='s'&&stack_variant)p[j]-=4u;
        sc_carousel_write(p+q->device_offset,4,device+(uint32_t)q->device_delta);
        for(unsigned j=0;j<q->edits;j++){
            ScCarouselEdit e=q->edit[j];
            if(e.value==SC_POS180||e.value==SC_NEG180)
                sc_carousel_write(p+e.offset,4,da+(e.value==SC_NEG180?4u:0u));
        }
    }
    ScCarouselPlan plan;
    assert(sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
    assert(plan.count==14u&&plan.matched==SC_CAROUSEL_SIGS);
    unsigned positive=0,negative=0;
    for(unsigned i=0;i<plan.count;i++){
        ScCarouselPatch p=plan.patch[i];
        assert(sc_carousel_read(code+p.offset,p.length)==p.before);
        if(p.after==da+8u)positive++;
        if(p.after==da+12u)negative++;
    }
    assert(positive==1u&&negative==1u);
    /* Both known Glide stack forms are accepted, but unknown/mixed forms
     * are rejected. The stack bytes themselves are never patched. */
    if(s==sc_glide_carousel){
        unsigned offsets[2],n=0;
        for(unsigned a=0;a<SC_CAROUSEL_SIGS;a++)for(unsigned j=0;j<s[a].length;j++)
            if(s[a].mask[j]=='s'){assert(n<2u);offsets[n++]=128*a+j;}
        assert(n==2u);
        for(unsigned i=0;i<plan.count;i++)for(unsigned j=0;j<n;j++)
            assert(offsets[j]<plan.patch[i].offset||offsets[j]>=plan.patch[i].offset+plan.patch[i].length);
        unsigned char original=code[offsets[0]];
        code[offsets[0]]=original+1u;
        assert(!sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
        code[offsets[0]]=stack_variant?original+4u:original-4u;
        assert(!sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
        code[offsets[0]]=original;
    }
    /* Altered executable and duplicated signature both fail closed. */
    unsigned char first=code[0];code[0]^=1u;
    assert(!sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
    assert(plan.matched==0u);
    code[0]=first;
    memcpy(code+128*10,code,s[0].length);
    assert(!sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
    memset(code+128*10,0xcc,s[0].length);
    assert(!sc_carousel_plan(s,code,sizeof(code),device+4,data,sizeof(data),da,&plan));
    data[8]=1;
    assert(!sc_carousel_plan(s,code,sizeof(code),device,data,sizeof(data),da,&plan));
}
/* Optional verification against locally supplied PE section dumps. No
 * proprietary bytes are stored in the repository or used by CI. */
int main(int argc,char **argv){
    fixture(sc_glide_carousel,0);fixture(sc_glide_carousel,1);fixture(sc_matrox_carousel,0);
    if(argc==6){
        static unsigned char code[0x200000],data[0x100000];
        unsigned d,da;
        assert(sscanf(argv[3],"%x",&d)==1&&sscanf(argv[4],"%x",&da)==1);
        FILE *f=fopen(argv[1],"rb");assert(f);
        unsigned len=(unsigned)fread(code,1,sizeof(code),f);fclose(f);
        f=fopen(argv[2],"rb");assert(f);
        unsigned dn=(unsigned)fread(data,1,sizeof(data),f);fclose(f);
        ScCarouselPlan p;
        int g=sc_carousel_plan(sc_glide_carousel,code,len,d,data,dn,da,&p);
        int m=sc_carousel_plan(sc_matrox_carousel,code,len,d,data,dn,da,&p);
        assert(g==(!strcmp(argv[5],"glide"))&&m==(!strcmp(argv[5],"matrox")));
    }
    puts("SCORCHED_CAROUSEL_PASS");
    return 0;
}
