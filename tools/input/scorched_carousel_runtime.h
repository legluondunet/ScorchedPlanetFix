/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_CAROUSEL_RUNTIME_H
#define SCORCHED_CAROUSEL_RUNTIME_H
#include "scorched_carousel.h"
#include "scorched_controls_status.h"
#include "scorched_guide_sites.h"
#include "scorched_control_guide.h"
typedef void (WINAPI *ScStatusFont)(const char*,DWORD,int,int,unsigned);
typedef void (WINAPI *ScStatusBlit)(DWORD,DWORD,int,int,int,int,int,int,unsigned);
typedef void (__cdecl *ScGuideInit)(void);
typedef DWORD (WINAPI *ScGuideKey)(DWORD,DWORD,DWORD);
typedef struct {
    ScStatusFont font;
    ScStatusBlit blit;
    ScGuideInit init;
    ScGuideKey key;
    ScSdl3 *pad;
    ScPadReport report;
    const volatile DWORD *texture,*background,*submenu,*mode;
    volatile DWORD *page,*device,*rotation_count,*rotation_delta,*transition_duration,*transition_count;
    const char *volatile *keyboard,*joystick;
    unsigned guide_enabled,guide_active,guide_device,guide_page,old_mode,guide_close_requested;
    unsigned last_root_report,matrox;
    int guide_type;
    char guide_name[SC_CONTROLLER_LABEL_MAX+1];
} ScStatusRuntime;
static ScStatusRuntime sc_status;
static unsigned sc_status_is_root(void){
    return sc_status.submenu&&*sc_status.submenu==2u&&*sc_status.page==0u;
}
static unsigned sc_status_lang(void){return sc_label_language(*sc_status.keyboard);}
static void sc_status_center(const char *text,DWORD texture,unsigned y){
    sc_status.font(text,texture,(int)sc_label_center(text),(int)y,1);
}
static void sc_status_draw_name(DWORD texture,unsigned lang){
    unsigned device=*sc_status.device;
    char label[SC_CONTROLLER_LABEL_MAX+1];
    unsigned attached=sc_sdl3_controller_label(sc_status.pad,label);
    const char *text=attached?label:sc_label_no_pad(lang);
    if(device==0u)text=sc_status.guide_enabled?(lang==SC_LANG_FR?"COMMANDES":"COMMANDS"):"";
    sc_status_center(text,texture,112);
    unsigned event=(device+1u)*100u+(attached?1u+(unsigned)sc_sdl3_controller_type(sc_status.pad):0u);
    if(sc_status.report&&sc_status.last_root_report!=event){
        sc_status.last_root_report=event;
        sc_status.report("controls_status_drawn",device,attached,(unsigned)sc_sdl3_controller_type(sc_status.pad),0);
    }
}
/* The qualified callsite can only draw the selector caption. Texture
 * handle 0 is legal in the native renderer; do not treat it as NULL. */
static void WINAPI sc_glide_status_font(const char *text,DWORD texture,int x,int y,unsigned style){
    sc_status.font(text,texture,x,y,style);
    sc_status_draw_name(texture,sc_status_lang());
}
static unsigned sc_guide_is_active(void){
    return sc_status.guide_enabled&&sc_status.guide_active&&sc_status.submenu&&
        *sc_status.submenu==2u&&*sc_status.page==1u;
}
static void sc_guide_draw(unsigned force){
    if(!sc_status.guide_enabled||*sc_status.page!=1u)return;
    unsigned lang=sc_status_lang(),device=sc_status.guide_device;
    char name[SC_CONTROLLER_LABEL_MAX+1];
    int type=sc_sdl3_controller_type(sc_status.pad);
    if(!device){
        const char *s=lang==SC_LANG_FR?"CLAVIER DEF.":"KEYBOARD DEF";
        unsigned i=0;for(;s[i];i++)name[i]=s[i];name[i]=0;type=0;
    }else if(!sc_sdl3_controller_label(sc_status.pad,name)){
        sc_controller_label(name,2,NULL);type=0;
    }else if(!sc_guide_ps(type)&&type!=2&&type!=3){
        /* Other layouts use SDL's Xbox-style logical button mapping. */
        const char *s="XBOX LAYOUT";unsigned i=0;for(;s[i];i++)name[i]=s[i];name[i]=0;
    }
    unsigned changed=type!=sc_status.guide_type;
    for(unsigned i=0;i<=SC_CONTROLLER_LABEL_MAX;i++){
        if(name[i]!=sc_status.guide_name[i])changed=1;
        sc_status.guide_name[i]=name[i];
        if(!name[i])break;
    }
    if(!force&&!changed)return;
    sc_status.guide_type=type;
    unsigned n=sc_guide_count(device),page=sc_status.guide_page;
    if(page>=n)page=sc_status.guide_page=0;
    const ScGuidePage *g=sc_guide_pages+page;
    DWORD tex=*sc_status.texture;
    sc_status.blit(*sc_status.background,tex,0,0,0,0,128,128,0);
    sc_status_center(name,tex,12);
    sc_status_center(lang==SC_LANG_FR?g->fr:g->en,tex,24);
    for(unsigned i=0;i<g->count;i++){
        const ScGuideRow *r=g->rows+i;
        const char *action=sc_guide_action(r,lang),*key=sc_guide_button(r,device,type,lang);
        unsigned y=36u+i*10u;
        sc_status.font(action,tex,8,(int)y,1);
        sc_status.font(key,tex,(int)(120u-8u*sc_label_length(key,16)),(int)y,1);
    }
    char footer[14];const char *left=lang==SC_LANG_FR?"PREC":"PREV";
    const char *right=lang==SC_LANG_FR?"SUIT":"NEXT";
    for(unsigned i=0;i<4;i++){footer[i]=left[i];footer[9+i]=right[i];}
    footer[4]=footer[8]=' ';footer[5]=(char)('1'+page);footer[6]='/';footer[7]=(char)('0'+n);footer[13]=0;
    sc_status_center(footer,tex,112);
    if(sc_status.report)sc_status.report("controls_guide_drawn",device,page,n,(unsigned)type);
}
static void __cdecl sc_guide_rebuild(void);
static void WINAPI sc_guide_select(DWORD device){
    if(!sc_status_is_root()||!sc_guide_can_open(*sc_status.device,device,(LONG)*sc_status.rotation_count>0))return;
    sc_status.guide_device=device;sc_status.guide_page=0;
    *sc_status.page=1u;
    sc_guide_rebuild();
}
static void __cdecl sc_guide_rebuild(void){
    sc_status.init();
    if(*sc_status.page==1u){
        sc_status.guide_active=1;
        sc_guide_draw(1);
    }else {
        sc_status.guide_active=sc_status.guide_close_requested=0;
        if(*sc_status.page==0u){
            if(sc_status.matrox){
                DWORD tex=*sc_status.texture;
                sc_status.blit(*sc_status.background,tex,0,100,0,100,128,20,0);
                sc_status_center(*sc_status.device==1u?"JOYSTICK":sc_label_keyboard(sc_status_lang()),tex,100);
            }
            sc_status_draw_name(*sc_status.texture,sc_status_lang());
        }
    }
}
static void sc_guide_turn(unsigned forward){
    if(sc_guide_is_active())
        sc_status.guide_page=sc_guide_cycle(sc_status.guide_device,sc_status.guide_page,forward);
    else if(sc_status_is_root())
        sc_status.key(forward?VK_RIGHT:VK_LEFT,0,0);
}
static void WINAPI sc_guide_previous(void){sc_guide_turn(0);}
static void WINAPI sc_guide_next(void){sc_guide_turn(1);}
static unsigned sc_guide_close(void){
    if(!sc_guide_is_active())return 0;
    *sc_status.page=0;sc_guide_rebuild();return 1;
}
static DWORD WINAPI sc_guide_mouse_close(DWORD ticks){
    if(sc_guide_close())return 0;
    /* Preserve the original native close duration for every other menu. */
    if(!ticks)ticks=1;
    *sc_status.transition_duration=ticks;*sc_status.transition_count=ticks;
    return ticks;
}
static DWORD WINAPI sc_guide_key(DWORD key,DWORD modifiers,DWORD arg){
    if(sc_status.guide_enabled&&(sc_status_is_root()||sc_guide_is_active())){
        /* Only the front mouse hit opens the read-only reference. */
        if(key=='C')return 0;
        if(sc_guide_is_active()){
            if(key==VK_ESCAPE){
                sc_guide_close();return 0;
            }
            if(key==VK_LEFT||key==VK_RIGHT){
                sc_guide_turn(key==VK_RIGHT);sc_guide_rebuild();return 0;
            }
        }
    }
    return sc_status.key(key,modifiers,arg);
}
static void WINAPI sc_guide_no_op(void){}
static DWORD WINAPI sc_guide_capture_mode(void){
    DWORD mode=*sc_status.mode;
    sc_status.old_mode=mode<=1u?mode:0;
    sc_status.guide_active=sc_status.guide_page=sc_status.guide_close_requested=0;
    sc_status.guide_device=sc_status.old_mode==1u;
    return mode;
}
static DWORD WINAPI sc_guide_save_mode(void){return sc_status.old_mode;}
/* Return requests from the outer input loop are deferred to the native
 * menu renderer, where the normal page initializer is safe to invoke. */
static void sc_guide_close_if_requested(void){
    if(sc_status.guide_close_requested){
        sc_status.guide_close_requested=0;
        sc_guide_close();
    }
}
static DWORD WINAPI sc_glide_status_page(void){
    sc_guide_close_if_requested();
    DWORD page=*sc_status.page;
    if(sc_guide_is_active())sc_guide_draw(0);
    return page;
}
static DWORD WINAPI sc_matrox_status_page(void){
    sc_guide_close_if_requested();
    DWORD page=*sc_status.page;
    if(sc_status_is_root()){
        DWORD tex=*sc_status.texture;
        unsigned lang=sc_status_lang();
        sc_status.blit(*sc_status.background,tex,0,100,0,100,128,20,0);
        sc_status_center(*sc_status.device==1u?"JOYSTICK":sc_label_keyboard(lang),tex,100);
        sc_status_draw_name(tex,lang);
    }else if(sc_guide_is_active())sc_guide_draw(0);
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
                                           const volatile DWORD *submenu,ScSdl3 *pad,unsigned matrox,ScPadReport report){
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
    sc_status.device=(volatile DWORD*)device;sc_status.submenu=submenu;sc_status.pad=pad;sc_status.report=report;sc_status.matrox=matrox;
    sc_status.font=(ScStatusFont)(uintptr_t)(base+p->font);
    sc_status.blit=(ScStatusBlit)(uintptr_t)(base+p->blit);
    unsigned result=sc_apply_carousel_plan(base,code,len,&plan.edits);
    if(result!=1u&&result!=3u)return result;
    ScCarouselPlan guide;
    const ScGuideSites *sites=sc_guide_sites+(p-sc_status_profiles);
    sc_status.init=(ScGuideInit)(uintptr_t)(base+sites->init);
    sc_status.key=(ScGuideKey)(uintptr_t)(base+sites->key_handler);
    sc_status.mode=sc_game_range(base,size,sites->mode,sizeof(DWORD));
    sc_status.rotation_count=sc_game_range(base,size,sites->rotation_count,sizeof(DWORD));
    sc_status.rotation_delta=sc_game_range(base,size,sites->rotation_delta,sizeof(DWORD));
    sc_status.transition_duration=sc_game_range(base,size,sites->transition_duration,sizeof(DWORD));
    sc_status.transition_count=sc_game_range(base,size,sites->transition_count,sizeof(DWORD));
    unsigned installed=0;
    if(sc_status.mode&&sc_status.rotation_count&&sc_status.rotation_delta&&
       sc_status.transition_duration&&sc_status.transition_count&&sc_guide_patch_plan(p,code,len,(uint32_t)(uintptr_t)base,code_rva,
            (uint32_t)(uintptr_t)&sc_guide_select,(uint32_t)(uintptr_t)&sc_guide_rebuild,
            (uint32_t)(uintptr_t)&sc_guide_previous,(uint32_t)(uintptr_t)&sc_guide_next,
            (uint32_t)(uintptr_t)&sc_guide_no_op,(uint32_t)(uintptr_t)&sc_guide_capture_mode,
            (uint32_t)(uintptr_t)&sc_guide_save_mode,(uint32_t)(uintptr_t)&sc_guide_key,(uint32_t)(uintptr_t)&sc_guide_mouse_close,&guide)){
        /* Glide's verified page-zero branch is the additional per-frame
         * page-1 refresh hook. The comparison and jump remain equivalent. */
        if(!matrox){
            uint32_t at=p->clear-13u;
            const unsigned char *old=sc_status_code(code,len,code_rva,at,13);
            if(!old||old[0]!=0x83||old[1]!=0x3d||old[6]!=0||old[7]!=0x0f||old[8]!=0x85)return result;
            unsigned char b[7];
            b[0]=0xe8;sc_carousel_write(b+1,4,(uint32_t)(uintptr_t)&sc_glide_status_page-((uint32_t)(uintptr_t)base+at+5u));
            b[5]=0x85;b[6]=0xc0;
            if(!sc_guide_add(&guide,code,len,code_rva,at,b,7))return result;
        }
        installed=sc_apply_carousel_plan(base,code,len,&guide);
        sc_status.guide_enabled=installed==1u||installed==3u;
    }
    if(report)report(sc_status.guide_enabled?"controls_guide_installed":"controls_guide_unavailable",installed,matrox?2u:1u,0,0);
    return result;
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
                                                   device,submenu,pad,ma,report);
        if(report)report(label==1u||label==3u?"controls_status_installed":"controls_status_unavailable",label,ma?2u:1u,0,0);
    }
    return status;
}

#endif
