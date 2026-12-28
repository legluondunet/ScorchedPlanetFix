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
typedef DWORD (WINAPI *ScGuideMouse)(float,float,DWORD,DWORD);
typedef int (__cdecl *ScKeyboardSave)(void);
typedef struct {
    ScStatusFont font;
    ScStatusBlit blit;
    ScGuideInit init;
    ScGuideKey key;
    ScGuideMouse mouse;
    unsigned (*save_arrow_mouse)(float,float);
    unsigned (*save_panel_key)(DWORD);
    ScKeyboardSave save_keyboard;
    volatile unsigned char *keymap,*joystick_available;
    const volatile DWORD *menu_width,*menu_height;
    ScSdl3 *pad;
    ScPadReport report;
    const volatile DWORD *texture,*background,*submenu;
    volatile DWORD *mode,*page,*device,*rotation_count,*rotation_delta,*transition_duration,*transition_count;
    const char *volatile *keyboard,*joystick;
    unsigned guide_enabled,guide_active,guide_device,guide_page,old_mode,guide_close_requested;
    unsigned last_root_report,matrox,editor_enabled,edit_action,edit_row,edit_message,edit_block_key;
    int guide_type;
    char guide_name[SC_CONTROLLER_LABEL_MAX+1];
} ScStatusRuntime;
static ScStatusRuntime sc_status;
/* Resolve the host layout APIs dynamically so the minimal Matrox
 * import library and older environments retain their native fallback. */
static HKL (WINAPI *sc_host_keyboard_layout)(DWORD);
static UINT (WINAPI *sc_host_map_key)(UINT,UINT,HKL);
static HKL sc_host_guide_layout;
static void sc_guide_bind_host_layout(void){
    HMODULE user=GetModuleHandleW(L"user32.dll");
    if(!user)return;
    sc_host_keyboard_layout=(HKL (WINAPI *)(DWORD))(uintptr_t)GetProcAddress(user,"GetKeyboardLayout");
    sc_host_map_key=(UINT (WINAPI *)(UINT,UINT,HKL))(uintptr_t)GetProcAddress(user,"MapVirtualKeyExW");
}
/* Use the actual host punctuation label when the native font can render
 * it. For accented/dead or otherwise unrenderable glyphs show a compact
 * Unicode value rather than the incorrect US punctuation label. */
static const char *sc_guide_host_key_name(unsigned key,unsigned lang,char out[8],HKL layout){
    if(layout&&sc_host_map_key&&((key>=0xbau&&key<=0xc0u)||
       (key>=0xdbu&&key<=0xdeu)||key==0xe2u)){
        unsigned c=sc_host_map_key(key,2u,layout)&0xffffu; /* MAPVK_VK_TO_CHAR */
        if(c>=33u&&c<=126u){out[0]=(char)c;out[1]=0;return out;}
        const char *hex="0123456789ABCDEF";
        if(c){
            out[0]='U';out[1]='+';
            for(unsigned i=0;i<4;i++)out[2+i]=hex[(c>>(12u-4u*i))&15u];
            out[6]=0;
        }else{
            out[0]='K';out[1]='E';out[2]='Y';out[3]=hex[(key>>4)&15u];out[4]=hex[key&15u];out[5]=0;
        }
        return out;
    }
    return sc_guide_key_name(key,lang,out);
}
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
static unsigned sc_guide_page_count(unsigned device){
    return !device&&!sc_status.editor_enabled?5u:sc_guide_count(device);
}
static const ScGuidePage *sc_guide_current_page(void){
    return !sc_status.guide_device&&!sc_status.editor_enabled?
        sc_guide_pages+sc_status.guide_page:sc_guide_get_page(sc_status.guide_device,sc_status.guide_page);
}
enum {SC_EDIT_NONE,SC_EDIT_CONFLICT,SC_EDIT_UNSUPPORTED,SC_EDIT_SAVED,SC_EDIT_SAVE_FAILED,SC_EDIT_CANCELLED};
static void sc_guide_edit_clear(void){sc_status.edit_action=sc_status.edit_message=sc_status.edit_row=0;}
static const char *sc_guide_edit_status(unsigned lang){
    unsigned fr=lang==SC_LANG_FR;
    switch(sc_status.edit_message){
    case SC_EDIT_CONFLICT:return fr?"TOUCHE OCCUPEE":"KEY IN USE";
    case SC_EDIT_UNSUPPORTED:return fr?"TOUCHE INVALIDE":"INVALID KEY";
    case SC_EDIT_SAVED:return fr?"SAUVEGARDE":"SAVED";
    case SC_EDIT_SAVE_FAILED:return fr?"NON SAUVEGARDE":"SAVE FAILED";
    case SC_EDIT_CANCELLED:return fr?"ANNULE":"CANCELLED";
    }
    if(sc_status.edit_action==SC_K_RESET)return fr?"ENTREE=CONF.":"ENTER=CONFIRM";
    if(sc_status.edit_action)return fr?"APPUYEZ TOUCHE":"PRESS A KEY";
    return fr?"CLIC POUR MODIF":"CLICK TO EDIT";
}
static unsigned sc_guide_save_keyboard(void){
    /* Native preference writer also saves control mode. Never persist
     * the temporary mouse mode used in the controls menu. */
    DWORD mode=*sc_status.mode;
    *sc_status.mode=sc_status.old_mode;
    int saved=sc_status.save_keyboard();
    *sc_status.mode=mode;
    if(sc_status.report)sc_status.report("keyboard_preferences_saved",saved!=0,0,0,0);
    return saved?SC_EDIT_SAVED:SC_EDIT_SAVE_FAILED;
}
static void sc_guide_draw(unsigned force){
    if(!sc_status.guide_enabled||*sc_status.page!=1u)return;
    unsigned lang=sc_status_lang(),device=sc_status.guide_device;
    char name[SC_CONTROLLER_LABEL_MAX+1];
    int type=sc_sdl3_controller_type(sc_status.pad);
    if(!device){
        const char *s=sc_status.editor_enabled?(lang==SC_LANG_FR?"CLAVIER":"KEYBOARD"):(lang==SC_LANG_FR?"CLAVIER DEF.":"KEYBOARD DEF");
        unsigned i=0;for(;s[i];i++)name[i]=s[i];name[i]=0;type=0;
    }else if(!sc_sdl3_controller_label(sc_status.pad,name)){
        sc_controller_label(name,2,NULL);type=0;
    }else if(!sc_guide_ps(type)&&type!=2&&type!=3){
        /* Other layouts use SDL's Xbox-style logical button mapping. */
        const char *s="XBOX LAYOUT";unsigned i=0;for(;s[i];i++)name[i]=s[i];name[i]=0;
    }
    unsigned changed=type!=sc_status.guide_type;
    HKL host_layout=!device&&sc_host_keyboard_layout?sc_host_keyboard_layout(0):NULL;
    if(host_layout!=sc_host_guide_layout){sc_host_guide_layout=host_layout;changed=1;}
    for(unsigned i=0;i<=SC_CONTROLLER_LABEL_MAX;i++){
        if(name[i]!=sc_status.guide_name[i])changed=1;
        sc_status.guide_name[i]=name[i];
        if(!name[i])break;
    }
    if(!force&&!changed)return;
    sc_status.guide_type=type;
    unsigned n=sc_guide_page_count(device),page=sc_status.guide_page;
    if(page>=n)page=sc_status.guide_page=0;
    const ScGuidePage *g=sc_guide_current_page();
    unsigned edit=!device&&sc_status.editor_enabled;
    DWORD tex=*sc_status.texture;
    sc_status.blit(*sc_status.background,tex,0,0,0,0,128,128,0);
    unsigned editable_page=0;
    for(unsigned i=0;i<g->count;i++)if(g->rows[i].action)editable_page=1;
    sc_status_center(edit&&editable_page?sc_guide_edit_status(lang):name,tex,12);
    sc_status_center(lang==SC_LANG_FR?g->fr:g->en,tex,24);
    for(unsigned i=0;i<g->count;i++){
        const ScGuideRow *r=g->rows+i;
        const char *action=sc_guide_action(r,lang),*key=sc_guide_button(r,device,type,lang);
        char keyname[8],label[12];
        unsigned selected=edit&&sc_status.edit_action&&sc_status.edit_row==i;
        unsigned can_edit=edit&&r->action;
        if(can_edit&&r->action==SC_K_RESET&&lang==SC_LANG_FR)key="RAZ";
        if(can_edit&&r->action!=SC_K_RESET){
            unsigned vk=sc_key_find(sc_status.keymap,r->action);
            key=sc_guide_host_key_name(vk,lang,keyname,host_layout);
            unsigned k=0;
            /* Shift doubles as turbo; its row follows the same binding.
             * The turret modifier combines with the assigned directions. */
            unsigned suffix=r==sc_keyboard_pilot+5;
            unsigned cap=suffix?5u:7u;
            while(k<cap&&key[k]){label[k]=key[k];k++;}
            if(suffix==1){label[k++]=' ';label[k++]='X';label[k++]='2';}
            label[k]=0;key=label;
        }
        unsigned y=(edit?32u:36u)+i*10u;
        if(can_edit)sc_status.font(selected?"*":">",tex,0,(int)y,1);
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
static unsigned sc_guide_update_available(void){
    if(!sc_status.joystick_available||!sc_status.pad)return 0;
    char label[SC_CONTROLLER_LABEL_MAX+1];
    unsigned attached=sc_sdl3_controller_label(sc_status.pad,label);
    /* Use the original selector's availability byte: its draw, hit and
     * skip logic already know how to handle an unavailable device. */
    *sc_status.joystick_available=(unsigned char)(attached!=0);
    return attached;
}
static void WINAPI sc_guide_select(DWORD device){
    if(!sc_status_is_root()||!sc_guide_can_open(*sc_status.device,device,
       (LONG)*sc_status.rotation_count>0,sc_guide_update_available()))return;
    sc_status.guide_device=device;sc_status.guide_page=0;sc_guide_edit_clear();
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
    if(sc_guide_is_active()){
        sc_guide_edit_clear();
        unsigned n=sc_guide_page_count(sc_status.guide_device),p=sc_status.guide_page;
        sc_status.guide_page=forward?(p+1u==n?0u:p+1u):(p?p-1u:n-1u);
    }
    else if(sc_status_is_root()){
        sc_guide_update_available();
        sc_status.key(forward?VK_RIGHT:VK_LEFT,0,0);
    }
}
static void WINAPI sc_guide_previous(void){sc_guide_turn(0);}
static void WINAPI sc_guide_next(void){sc_guide_turn(1);}
static unsigned sc_guide_close(void){
    if(!sc_guide_is_active())return 0;
    if(sc_status.edit_action){sc_guide_edit_clear();sc_status.edit_message=SC_EDIT_CANCELLED;sc_guide_draw(1);return 1;}
    sc_guide_edit_clear();*sc_status.page=0;sc_guide_rebuild();return 1;
}
static DWORD WINAPI sc_guide_mouse_close(DWORD ticks){
    if(sc_guide_close())return 0;
    /* Preserve the original native close duration for every other menu. */
    if(!ticks)ticks=1;
    *sc_status.transition_duration=ticks;*sc_status.transition_count=ticks;
    return ticks;
}
static void sc_guide_edit_input(unsigned key){
    unsigned action=sc_status.edit_action;
    if(key==VK_ESCAPE){sc_guide_close();sc_status.edit_block_key=key;return;}
    if(action==SC_K_RESET&&key!=VK_RETURN)return;
    unsigned result=action==SC_K_RESET?sc_key_reset(sc_status.keymap):sc_key_rebind(sc_status.keymap,action,key);
    if(sc_status.report)sc_status.report("keyboard_edit_result",action,key,result,0);
    if(result==SC_KEY_OK){
        sc_status.edit_action=0;sc_status.edit_message=sc_guide_save_keyboard();
        sc_status.edit_block_key=key;
    }else sc_status.edit_message=result==SC_KEY_CONFLICT?SC_EDIT_CONFLICT:SC_EDIT_UNSUPPORTED;
    sc_guide_draw(1);
}
static DWORD WINAPI sc_guide_mouse(float x,float y,DWORD arg,DWORD arg2){
    if(sc_status.save_arrow_mouse&&sc_status.save_arrow_mouse(x,y))return 0;
    if(sc_guide_is_active()&&sc_status.editor_enabled&&!sc_status.guide_device&&
       !*sc_status.transition_count&&(LONG)*sc_status.rotation_count<=0){
        const ScGuidePage *g=sc_guide_current_page();
        int row=sc_key_row(x,y,*sc_status.menu_width,*sc_status.menu_height,g->count);
        if(row>=0&&g->rows[row].action){
            sc_status.edit_action=g->rows[row].action;sc_status.edit_row=(unsigned)row;sc_status.edit_message=0;
            if(sc_status.report)sc_status.report("keyboard_edit_begin",sc_status.edit_action,sc_status.guide_page,row,0);
            sc_guide_draw(1);return 0;
        }
    }
    return sc_status.mouse(x,y,arg,arg2);
}
static DWORD WINAPI sc_guide_key(DWORD key,DWORD modifiers,DWORD arg){
    if(sc_status.save_panel_key&&sc_status.save_panel_key(key))return 0;
    if(sc_status.guide_enabled&&(sc_status_is_root()||sc_guide_is_active())){
        sc_guide_update_available();
        /* Only the front mouse hit opens the reference. Capture keys
         * before native hotkeys or page navigation can consume them. */
        if(sc_guide_is_active()&&sc_status.edit_action){sc_guide_edit_input(key);return 0;}
        if(sc_status.edit_block_key==key&&(GetAsyncKeyState((int)key)&0x8000))return 0;
        sc_status.edit_block_key=0;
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
    sc_guide_edit_clear();sc_status.edit_block_key=0;
    unsigned attached=sc_guide_update_available();
    sc_status.guide_device=sc_guide_available_device(mode,attached);
    /* Do not alter the saved game input mode; only choose the available
     * front model. The two-device selector already normalizes mouse. */
    return mode==1u&&!attached?0u:mode;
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
/* The selector renderer is on the game thread after native rotation.
 * Do not change the selected index directly: the native transforms
 * must rotate with it. Wait until opening/closing and rotation finish. */
static void sc_guide_sync_devices(void){
    if(!sc_status.guide_enabled||(!sc_status_is_root()&&!sc_guide_is_active()))return;
    if(sc_guide_update_available())return;
    if(*sc_status.transition_count||(LONG)*sc_status.rotation_count>0)return;
    if(sc_guide_is_active()&&sc_status.guide_device==1u)sc_guide_close();
    if(sc_status_is_root()&&*sc_status.device==1u){
        sc_status.key(VK_RIGHT,0,0);
        if(*sc_status.device==0u&&sc_status.report)
            sc_status.report("controls_joystick_disconnected",0,0,0,0);
    }
}
static DWORD WINAPI sc_glide_status_page(void){
    sc_guide_close_if_requested();
    sc_guide_sync_devices();
    DWORD page=*sc_status.page;
    if(sc_guide_is_active())sc_guide_draw(0);
    return page;
}
static DWORD WINAPI sc_matrox_status_page(void){
    sc_guide_close_if_requested();
    sc_guide_sync_devices();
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
    sc_status.joystick_available=sc_game_range(base,size,p->device+4u,1);
    sc_status.rotation_count=sc_game_range(base,size,sites->rotation_count,sizeof(DWORD));
    sc_status.rotation_delta=sc_game_range(base,size,sites->rotation_delta,sizeof(DWORD));
    sc_status.transition_duration=sc_game_range(base,size,sites->transition_duration,sizeof(DWORD));
    sc_status.transition_count=sc_game_range(base,size,sites->transition_count,sizeof(DWORD));
    unsigned installed=0;
    if(sc_status.mode&&sc_status.joystick_available&&sc_status.rotation_count&&sc_status.rotation_delta&&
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
    if(sc_status.guide_enabled){
        const ScKeyboardSites *k=sc_keyboard_sites+(p-sc_status_profiles);
        ScCarouselPlan editor;
        if(sc_keyboard_plan(p,code,len,(uint32_t)(uintptr_t)base,code_rva,(uint32_t)(uintptr_t)&sc_guide_mouse,&editor)){
            sc_status.keymap=sc_game_range(base,size,k->table,SC_K_SIZE);
            sc_status.menu_width=sc_game_range(base,size,k->width,sizeof(DWORD));
            sc_status.menu_height=sc_game_range(base,size,k->height,sizeof(DWORD));
            MEMORY_BASIC_INFORMATION memory;
            if(sc_status.keymap&&sc_status.menu_width&&sc_status.menu_height&&
               VirtualQuery((const void*)sc_status.keymap,&memory,sizeof(memory))==sizeof(memory)&&
               (memory.Protect==PAGE_READWRITE||memory.Protect==PAGE_WRITECOPY)){
                sc_status.mouse=(ScGuideMouse)(uintptr_t)(base+k->mouse_handler);
                sc_status.save_keyboard=(ScKeyboardSave)(uintptr_t)(base+k->save);
                unsigned edit=sc_apply_carousel_plan(base,code,len,&editor);
                sc_status.editor_enabled=edit==1u||edit==3u;
            }
        }
        if(!sc_status.editor_enabled)sc_status.keymap=NULL;
        if(report)report(sc_status.editor_enabled?"keyboard_editor_installed":"keyboard_editor_unavailable",matrox?2u:1u,0,0,0);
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
