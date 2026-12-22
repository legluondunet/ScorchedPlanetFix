/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_CAROUSEL_RUNTIME_H
#define SCORCHED_CAROUSEL_RUNTIME_H
#include "scorched_carousel.h"
/* The existing verified controls-menu device variable anchors the patch.
 * Only the loaded game's code is touched, on the game thread at the root
 * menu before the original control-model objects have been constructed. */
static unsigned sc_install_controls_carousel(unsigned char *base,const volatile DWORD *device,ScPadReport report){
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return 0;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32))return 0;
    DWORD size=nt->OptionalHeader.SizeOfImage,sections=(DWORD)dos->e_lfanew+4u+
        sizeof(IMAGE_FILE_HEADER)+nt->FileHeader.SizeOfOptionalHeader;
    unsigned count=nt->FileHeader.NumberOfSections;
    if(size<4096||size>32u*1024u*1024u||!count||count>32u)return 0;
    IMAGE_SECTION_HEADER *table=sc_game_range(base,4096,sections,count*sizeof(*table));
    if(!table)return 0;
    IMAGE_SECTION_HEADER *first=table,*rd=NULL;
    if(!(first->Characteristics&IMAGE_SCN_CNT_CODE)||!(first->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
       first->VirtualAddress!=nt->OptionalHeader.BaseOfCode)return 0;
    for(unsigned i=0;i<count;i++){
        IMAGE_SECTION_HEADER *h=table+i;
        if(sc_carousel_read(h->Name,4)==0x6164722eu&&sc_carousel_read(h->Name+4,4)==0x00006174u){
            if(rd)return 0;
            rd=h;
        }
    }
    if(!rd||!(rd->Characteristics&IMAGE_SCN_MEM_READ)||
       (rd->Characteristics&(IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_WRITE)))return 0;
    DWORD len=first->Misc.VirtualSize,dn=rd->Misc.VirtualSize;
    if(len<75u||len>0x200000u||dn<4u||dn>0x100000u)return 0;
    unsigned char *code=sc_game_range(base,size,first->VirtualAddress,len);
    const unsigned char *data=sc_game_range(base,size,rd->VirtualAddress,dn);
    if(!code||!data)return 0;
    ScCarouselPlan a,b;
    uint32_t d=(uint32_t)(uintptr_t)device,da=(uint32_t)(uintptr_t)data;
    int ga=sc_carousel_plan(sc_glide_carousel,code,len,d,data,dn,da,&a);
    int ma=sc_carousel_plan(sc_matrox_carousel,code,len,d,data,dn,da,&b);
    if(report)report("controls_carousel_signatures",ga!=ma?(ga?1u:2u):0u,
                     a.matched,b.matched,SC_CAROUSEL_SIGS);
    if(ga==ma)return 0;
    ScCarouselPlan *plan=ga?&a:&b;
    /* Prepare every page first. No modification if any protection fails. */
    uintptr_t pages[SC_CAROUSEL_EDITS*2u];
    DWORD protection[SC_CAROUSEL_EDITS*2u];
    unsigned n=0,prepared=0;
    for(unsigned i=0;i<plan->count;i++){
        ScCarouselPatch *q=&plan->patch[i];
        if(sc_carousel_read(code+q->offset,q->length)!=q->before)return 0;
        uintptr_t start=(uintptr_t)(code+q->offset),end=start+q->length-1u;
        for(uintptr_t p=start&~(uintptr_t)4095u;p<=(end&~(uintptr_t)4095u);p+=4096u){
            unsigned j=0;
            for(;j<n;j++)if(pages[j]==p)break;
            if(j==n)pages[n++]=p;
        }
    }
    for(;prepared<n;prepared++){
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((void*)pages[prepared],&m,sizeof(m))!=sizeof(m)||
           m.AllocationBase!=base||m.State!=MEM_COMMIT||m.Type!=MEM_IMAGE||
           (m.Protect!=PAGE_EXECUTE_READ&&m.Protect!=PAGE_EXECUTE_WRITECOPY&&
            m.Protect!=PAGE_EXECUTE_READWRITE)||
           !VirtualProtect((void*)pages[prepared],4096,PAGE_EXECUTE_READWRITE,&protection[prepared]))break;
    }
    unsigned result=2u;
    if(prepared==n){
        for(unsigned i=0;i<plan->count;i++){
            ScCarouselPatch *q=&plan->patch[i];
            sc_carousel_write(code+q->offset,q->length,q->after);
        }
        if(FlushInstructionCache(GetCurrentProcess(),code,len))result=1u;
        else {
            for(unsigned i=0;i<plan->count;i++){
                ScCarouselPatch *q=&plan->patch[i];
                sc_carousel_write(code+q->offset,q->length,q->before);
            }
            (void)FlushInstructionCache(GetCurrentProcess(),code,len);
        }
    }
    while(prepared){
        DWORD ignored;--prepared;
        if(!VirtualProtect((void*)pages[prepared],4096,protection[prepared],&ignored))
            result=result==1u?3u:4u;
    }
    return result;
}
#endif
