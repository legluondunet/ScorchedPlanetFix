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
static void close_pad(ScSdl3 *s){
    if(s->pad)s->close(s->pad);
    s->pad=NULL;s->id=0;s->next_scan=0;
}
int sc_sdl3_poll(ScSdl3 *s,int foreground,ScPadEdges *out){
    if(!out)return 0;
    *out=(ScPadEdges){0};
    if(!s||!s->module||s->thread!=GetCurrentThreadId())return 0;
    if(!foreground){
        *out=sc_pad_step(&s->state,0,NULL);
        return 1;
    }
    s->update();
    if(s->pad&&!s->connected(s->pad)){
        close_pad(s);
        /* Publish old releases before selecting a replacement. */
        *out=sc_pad_step(&s->state,1,NULL);
        return 1;
    }
    ULONGLONG now=GetTickCount64();
    if(!s->pad&&now>=s->next_scan){
        s->next_scan=now+250u;
        int n=0;uint32_t *ids=s->list(&n);
        if(ids){
            /* Keep an existing owner; otherwise try mapped pads in SDL
             * enumeration order. Unknown raw joysticks are not guessed. */
            for(int i=0;i<n&&!s->pad;i++)if(ids[i]){
                s->pad=s->open(ids[i]);if(s->pad)s->id=ids[i];
            }
            s->free_list(ids);
        }
    }
    if(!s->pad){*out=sc_pad_step(&s->state,1,NULL);return 1;}
    ScPadSample p={0};p.id=s->id;
    for(int i=0;i<15;i++)if(s->button(s->pad,i))p.buttons|=1u<<i;
    p.lx=s->axis(s->pad,0);p.ly=s->axis(s->pad,1);
    p.rx=s->axis(s->pad,2);p.ry=s->axis(s->pad,3);
    p.lt=s->axis(s->pad,4);p.rt=s->axis(s->pad,5);
    if(!s->connected(s->pad)){
        close_pad(s);*out=sc_pad_step(&s->state,1,NULL);return 1;
    }
    *out=sc_pad_step(&s->state,1,&p);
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
