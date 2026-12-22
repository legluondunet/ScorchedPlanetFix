/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_CAROUSEL_RUNTIME_H
#define SCORCHED_CAROUSEL_RUNTIME_H
#include "scorched_carousel.h"
#include "scorched_controls_status.h"
typedef void (WINAPI *ScStatusFont)(const char*,DWORD,int,int,unsigned);
typedef void (WINAPI *ScStatusBlit)(DWORD,DWORD,int,int,int,int,int,int,unsigned);
typedef struct {
    ScStatusFont font;
    ScStatusBlit blit;
    ScSdl3 *pad;
    const volatile DWORD *texture,*background,*device,*page,*submenu;
    const char *volatile *keyboard,*joystick;
} ScStatusRuntime;
static ScStatusRuntime sc_status;
static unsigned sc_status_is_root(void){
    return sc_status.submenu&&*sc_status.submenu==2u&&*sc_status.page==0u&&
        *sc_status.texture&&*sc_status.background;
}
static void sc_status_draw_name(DWORD texture,unsigned lang){
    char label[SC_CONTROLLER_LABEL_MAX+1];
    const char *text=sc_sdl3_controller_label(sc_status.pad,label)?label:sc_label_no_pad(lang);
    sc_status.font(text,texture,(int)sc_label_center(text),112,1);
}
/* 3dfx already clears/redraws the selected-device caption each frame. */
static void WINAPI sc_glide_status_font(const char *text,DWORD texture,int x,int y,unsigned style){
    if(sc_status_is_root()&&texture==*sc_status.texture&&y==100&&style==1u&&
       (text==*sc_status.keyboard||text==*sc_status.joystick)){
        unsigned lang=sc_label_language(*sc_status.keyboard);
        const char *caption=text==*sc_status.joystick?sc_label_gamepad(lang):text;
        if(sc_label_length(caption,17u)<=16u)x=(int)sc_label_center(caption);
        sc_status.font(caption,texture,x,y,style);
        sc_status_draw_name(texture,lang);
        return;
    }
    sc_status.font(text,texture,x,y,style);
}
/* Matrox has no corresponding per-frame caption. The original page load
 * is replaced by a no-argument stdcall routine returning that same DWORD.
 * Its caller immediately compares EAX; ECX/EDX are dead before their
 * next writes. Only the controls root uses the two extra native draws. */
static DWORD WINAPI sc_matrox_status_page(void){
    DWORD page=*sc_status.page;
    if(sc_status_is_root()){
        DWORD tex=*sc_status.texture;
        unsigned lang=sc_label_language(*sc_status.keyboard);
        const char *caption=*sc_status.device==1u?sc_label_gamepad(lang):sc_label_keyboard(lang);
        sc_status.blit(*sc_status.background,tex,0,100,0,100,128,20,0);
        sc_status.font(caption,tex,(int)sc_label_center(caption),100,1);
        sc_status_draw_name(tex,lang);
    }
    return page;
}

static unsigned sc_apply_carousel_plan(unsigned char *base,unsigned char *code,DWORD len,ScCarouselPlan *plan){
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

/* Failure to qualify the caption/texture leaves the validated carousel
 * installed, without touching unrelated rendering instructions. */
static unsigned sc_install_controls_status(unsigned char *base,DWORD size,unsigned char *code,DWORD len,
                                           DWORD code_rva,const volatile DWORD *device,
                                           const volatile DWORD *submenu,ScSdl3 *pad,unsigned matrox){
    ScStatusPlan plan;
    uint32_t replacement=matrox?(uint32_t)(uintptr_t)&sc_matrox_status_page:(uint32_t)(uintptr_t)&sc_glide_status_font;
    if(!sc_status_plan(code,len,(uint32_t)(uintptr_t)base,code_rva,(uint32_t)(uintptr_t)device,replacement,&plan))return 0;
    const ScStatusProfile *p=plan.profile;
    if(p->matrox!=matrox)return 0;
    sc_status.texture=sc_game_range(base,size,p->texture,sizeof(DWORD));
    sc_status.background=sc_game_range(base,size,p->texture+16u,sizeof(DWORD));
    sc_status.keyboard=sc_game_range(base,size,p->keyboard,sizeof(DWORD));
    sc_status.joystick=sc_game_range(base,size,p->joystick,sizeof(DWORD));
    sc_status.page=sc_game_range(base,size,p->device+0x1cu,sizeof(DWORD));
    if(!sc_status.texture||!sc_status.background||!sc_status.keyboard||!sc_status.joystick||
       !sc_status.page||!submenu)return 0;
    sc_status.device=device;sc_status.submenu=submenu;sc_status.pad=pad;
    sc_status.font=(ScStatusFont)(uintptr_t)(base+p->font);
    sc_status.blit=(ScStatusBlit)(uintptr_t)(base+p->blit);
    return sc_apply_carousel_plan(base,code,len,&plan.edits);
}

/* The existing verified controls-menu device variable anchors the patch.
 * Only the loaded game's code is touched, on the game thread at the root
 * menu before the original control-model objects have been constructed. */
static unsigned sc_install_controls_carousel(unsigned char *base,const volatile DWORD *device,
                                               const volatile DWORD *submenu,ScSdl3 *pad,ScPadReport report){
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
    unsigned status=sc_apply_carousel_plan(base,code,len,plan);
    if(status==1u||status==3u){
        unsigned label=sc_install_controls_status(base,size,code,len,first->VirtualAddress,
                                                   device,submenu,pad,ma);
        if(report)report(label==1u||label==3u?"controls_status_installed":"controls_status_unavailable",label,ma?2u:1u,0,0);
    }
    return status;
}

#endif
