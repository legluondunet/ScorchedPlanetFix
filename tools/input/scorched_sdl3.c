/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scorched_sdl3.h"
#define SC_GAMEPAD_INIT 0x00002000u
/* Keep the adapter linkable in the freestanding Matrox DLL without CRT. */
static void reset_adapter(ScSdl3 *s){
    volatile unsigned char *p=(volatile unsigned char*)s;
    for(unsigned i=0;i<sizeof(*s);i++)p[i]=0;
}
/* No search-path or current-directory fallback. The path must have been
 * authenticated by the launcher before this adapter is initialized. */
static int absolute_drive_path(const wchar_t *p){
    return p&&((p[0]>=L'A'&&p[0]<=L'Z')||(p[0]>=L'a'&&p[0]<=L'z'))&&
        p[1]==L':'&&(p[2]==L'\\'||p[2]==L'/')&&p[3]!=0;
}
#define SC_LOAD(field,symbol,type) do { \
    s->field=(type)GetProcAddress(s->module,symbol);if(!s->field)goto fail; \
} while(0)
int sc_sdl3_init(ScSdl3 *s,const wchar_t *path){
    /* This adapter owns its SDL instance exclusively. Do not alter another
     * SDL user's event policy or shut down its subsystems. */
    if(!s||s->module||!absolute_drive_path(path)||GetModuleHandleW(L"SDL3.dll"))return 0;
    reset_adapter(s);
    s->module=LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!s->module)return 0;
    SC_LOAD(main_ready,"SDL_SetMainReady",void (__cdecl *)(void));
    SC_LOAD(init,"SDL_InitSubSystem",bool (__cdecl *)(uint32_t));
    SC_LOAD(quit,"SDL_QuitSubSystem",void (__cdecl *)(uint32_t));
    SC_LOAD(quit_all,"SDL_Quit",void (__cdecl *)(void));
    SC_LOAD(gamepad_events,"SDL_SetGamepadEventsEnabled",void (__cdecl *)(bool));
    SC_LOAD(joystick_events,"SDL_SetJoystickEventsEnabled",void (__cdecl *)(bool));
    SC_LOAD(update,"SDL_UpdateGamepads",void (__cdecl *)(void));
    SC_LOAD(list,"SDL_GetGamepads",uint32_t *(__cdecl *)(int *));
    SC_LOAD(free_list,"SDL_free",void (__cdecl *)(void *));
    SC_LOAD(open,"SDL_OpenGamepad",void *(__cdecl *)(uint32_t));
    SC_LOAD(close,"SDL_CloseGamepad",void (__cdecl *)(void *));
    SC_LOAD(connected,"SDL_GamepadConnected",bool (__cdecl *)(void *));
    /* Descriptive metadata is optional; never break input over a name. */
    s->name=(const char *(__cdecl *)(void *))GetProcAddress(s->module,"SDL_GetGamepadName");
    s->real_type=(int (__cdecl *)(void *))GetProcAddress(s->module,"SDL_GetRealGamepadType");
    SC_LOAD(button,"SDL_GetGamepadButton",bool (__cdecl *)(void *,int));
    SC_LOAD(axis,"SDL_GetGamepadAxis",int16_t (__cdecl *)(void *,int));
    s->main_ready();
    if(!s->init(SC_GAMEPAD_INIT)){s->quit_all();goto fail;}
    s->gamepad_events(false);s->joystick_events(false);
    s->thread=GetCurrentThreadId();
    return 1;
fail:
    FreeLibrary(s->module);reset_adapter(s);return 0;
}
#undef SC_LOAD
static void close_slot(ScSdl3 *s,ScSdl3Device *d){
    if(d->handle)s->close(d->handle);
    if(s->id==d->id){s->id=0;s->pad=NULL;}
    d->handle=NULL;d->id=d->intent=d->armed=0;
}
static void close_pad(ScSdl3 *s){
    for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++)close_slot(s,&s->devices[i]);
    s->pad=NULL;s->id=0;s->next_scan=0;
}
static ScPadSample read_pad(ScSdl3 *s,ScSdl3Device *d){
    ScPadSample p={0};p.id=d->id;
    for(int i=0;i<15;i++)if(s->button(d->handle,i))p.buttons|=1u<<i;
    p.lx=s->axis(d->handle,0);p.ly=s->axis(d->handle,1);
    p.rx=s->axis(d->handle,2);p.ry=s->axis(d->handle,3);
    p.lt=s->axis(d->handle,4);p.rt=s->axis(d->handle,5);
    return p;
}
/* Intent hysteresis: a newly pressed ordinary button or an axis crossing
 * 16000 after returning below 10000. Guide never claims ownership. */
static uint32_t intent_axis(int v,uint32_t prev,uint32_t neg,uint32_t pos){
    if(v<=-((prev&neg)?10000:16000))return neg;
    if(v>=((prev&pos)?10000:16000))return pos;
    return 0;
}
static uint32_t intent_bits(const ScPadSample *p,uint32_t prev){
    return (p->buttons&SP_BUTTONS&~SP_GUIDE)|
        intent_axis(p->lx,prev,1u<<15,1u<<16)|
        intent_axis(p->ly,prev,1u<<17,1u<<18)|
        intent_axis(p->rx,prev,1u<<19,1u<<20)|
        intent_axis(p->ry,prev,1u<<21,1u<<22)|
        (p->lt>=((prev&(1u<<23))?10000:16000)?1u<<23:0)|
        (p->rt>=((prev&(1u<<24))?10000:16000)?1u<<24:0);
}
static void scan_pads(ScSdl3 *s){
    int n=0;uint32_t *ids=s->list(&n);
    if(!ids)return;
    for(int i=0;i<n;i++){
        if(!ids[i])continue;
        ScSdl3Device *empty=NULL;unsigned found=0;
        for(unsigned j=0;j<SC_SDL3_MAX_PADS;j++){
            ScSdl3Device *d=&s->devices[j];
            if(d->id==ids[i]){found=1;break;}
            if(!d->handle&&!empty)empty=d;
        }
        if(found||!empty)continue;
        void *h=s->open(ids[i]);
        if(h){empty->handle=h;empty->id=ids[i];empty->intent=empty->armed=0;}
    }
    s->free_list(ids);
}
int sc_sdl3_poll(ScSdl3 *s,int foreground,ScPadEdges *out){
    if(!out)return 0;
    *out=(ScPadEdges){0};
    if(!s||!s->module||s->thread!=GetCurrentThreadId())return 0;
    ULONGLONG now=GetTickCount64();
    unsigned scan_due=now>=s->next_scan||(foreground&&!s->was_foreground);
    s->was_foreground=foreground!=0;
    unsigned lost=0;
    /* Device discovery is independent of permission to deliver input.
     * Keep SDL's hotplug state current while the game loses focus (e.g.
     * while pairing a wireless controller). Background updates are
     * rate-limited to the normal enumeration interval; focus regain
     * immediately refreshes the list. Never sample buttons/axes there. */
    if(foreground||scan_due){
        s->update();
        for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++){
            ScSdl3Device *d=&s->devices[i];
            if(d->handle&&!s->connected(d->handle)){
                if(d->id==s->id)lost=1;
                close_slot(s,d);
            }
        }
        if(scan_due||lost){s->next_scan=now+250u;scan_pads(s);}
    }
    if(!foreground){
        for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++)
            s->devices[i].armed=s->devices[i].intent=0;
        *out=sc_pad_step(&s->state,0,NULL);
        return 1;
    }
    ScSdl3Device *first=NULL,*owner=NULL,*candidate=NULL;
    ScPadSample first_sample={0},owner_sample={0},candidate_sample={0};
    unsigned owner_edge=0;
    for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++){
        ScSdl3Device *d=&s->devices[i];
        if(!d->handle)continue;
        ScPadSample p=read_pad(s,d);
        if(!s->connected(d->handle)){
            if(s->id==d->id)lost=1;
            close_slot(s,d);continue;
        }
        uint32_t next=intent_bits(&p,d->intent);
        unsigned edge=d->armed&&(next&~d->intent)!=0;
        if(!d->armed&&sc_pad_neutral(&p))d->armed=1;
        d->intent=next;
        if(!first){first=d;first_sample=p;}
        if(d->id==s->id){owner=d;owner_sample=p;owner_edge=edge;}
        else if(edge&&!candidate){candidate=d;candidate_sample=p;}
    }
    if(lost){
        /* Always publish a neutral sample on owner removal. A connected
         * fallback remains eligible on the very next poll. */
        *out=sc_pad_step(&s->state,1,NULL);return 1;
    }
    if(candidate&&!owner_edge){
        uint32_t previous=s->state.held;
        s->id=candidate->id;s->pad=candidate->handle;
        s->state=(ScPadState){0};s->state.owner=s->id;s->state.armed=1;
        *out=sc_pad_step(&s->state,1,&candidate_sample);
        /* Distinct physical owners: old release and new press remain
         * distinct even when both hold the same semantic button. */
        out->released|=previous;
        return 1;
    }
    if(!owner&&first){
        owner=first;owner_sample=first_sample;
        s->id=owner->id;s->pad=owner->handle;
    }
    if(!owner){*out=sc_pad_step(&s->state,1,NULL);return 1;}
    *out=sc_pad_step(&s->state,1,&owner_sample);
    return 1;
}
static void *sc_sdl3_active_handle(ScSdl3 *s){
    if(!s||!s->module||s->thread!=GetCurrentThreadId())return NULL;
    void *h=s->pad;
    if(h&&s->connected(h))return h;
    for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++){
        void *candidate=s->devices[i].handle;
        if(candidate&&s->connected(candidate))return candidate;
    }
    return NULL;
}
int sc_sdl3_controller_type(ScSdl3 *s){
    void *h=sc_sdl3_active_handle(s);
    return h&&s->real_type?s->real_type(h):0;
}
unsigned sc_sdl3_controller_label(ScSdl3 *s,char out[SC_CONTROLLER_LABEL_MAX+1]){
    out[0]=0;
    void *h=sc_sdl3_active_handle(s);
    if(!h)return 0;
    sc_controller_label(out,s->real_type?s->real_type(h):0,s->name?s->name(h):NULL);
    return 1;
}
int sc_sdl3_shutdown(ScSdl3 *s,ScPadEdges *out){
    if(!out)return 0;
    *out=(ScPadEdges){0};
    if(!s||!s->module||s->thread!=GetCurrentThreadId())return 0;
    *out=sc_pad_step(&s->state,0,NULL);
    close_pad(s);s->quit(SC_GAMEPAD_INIT);s->quit_all();
    FreeLibrary(s->module);reset_adapter(s);
    return 1;
}
