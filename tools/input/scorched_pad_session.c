/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scorched_sdl3.h"
#include "scorched_pad_session.h"
#include "scorched_native_winmm.h"
#include "scorched_winmm_binding.h"
#include "scorched_carousel_runtime.h"
#include "scorched_layout.h"
#include "scorched_pointer.h"
#include "scorched_save_nav.h"
#ifndef SCORCHED_NO_PHYSICS_PROBE
#include <stdio.h>
#include <string.h>
#endif

static ScSdl3 pad;
static unsigned attempted,reported,last_id,last_armed,last_focus;
static unsigned discovery_reported,last_device_count;
static wchar_t runtime_path[1024];
static ScWinmmPort native_port;
static unsigned native_selection_attempted;
static unsigned native_requested,native_route_decided,native_route_active;
static unsigned native_waiting;
static ScWinmmBinding binding;
static ScNativeWinmm binding_original;
/* Static briefing has no render/native joystick polls. The original
 * game's own PeekMessageA loop is still running on the SDL owner thread. */
static ScWinmmBinding briefing_peek;
static BOOL (WINAPI *briefing_peek_original)(LPMSG,HWND,UINT,UINT,UINT);
static unsigned briefing_peek_installed,briefing_peek_busy,briefing_peek_tick_valid;
static DWORD briefing_peek_tick;
static HWND binding_window,escape_window;
static unsigned escape_owner,escape_pending,escape_reports;
static unsigned extra_pending,pointer_reports,native_polls,native_value_reports,native_accel_reports;
typedef struct { LONGLONG tick; int hz; double x,y; } ScPointerMotion;
static ScPointerMotion pointer_motion;
static void pointer_reset(void){pointer_motion=(ScPointerMotion){0};}
static unsigned menu_active,menu_hits,menu_rearm,menu_reports;
/* Startup-only keyboard fallback: never infer a movie from lack of menu
 * evidence after the original game has started polling its joystick. */
static unsigned intro_ended;
static const volatile DWORD *engine_state,*engine_submenu;
static volatile DWORD *engine_control_mode;
static unsigned engine_mode_owned,engine_mode_saved,engine_mode_reports;
static unsigned engine_phase=5u,phase_reports;
/* Presentation-only phase query. Independent of controller authorization,
 * SDL initialization and the optional WinMM hooks. Game thread only. */
unsigned sc_pad_session_visual_phase(void){
    static unsigned searched;
    static const volatile DWORD *state;
    if(!searched){
        searched=1;
        HMODULE exe=GetModuleHandleW(NULL);
        if(exe)state=sc_find_game_phase((unsigned char*)exe);
    }
    DWORD raw=state?*state:5u;
    return raw<=4u?raw:5u;
}

/* Qualify the original carousel/table transitions in both renderers.
 * Independent of SDL input. The trial is enabled in the test build unless
 * explicitly disabled; installation is restricted to the verified root
 * menu before controls-model construction. Report even a disabled trial. */
static void sc_save_menu_bind(const volatile DWORD *submenu,ScPadReport report);
static void controls_menu_probe(ScPadReport report){
    static unsigned searched,active,last_device,last_page,last_row;
    static unsigned trial_requested,trial_attempted,trial_active,trial_wait_reported;
    static const volatile DWORD *submenu;
    static ScControlsMenu menu;
    if(!report)return;
    unsigned phase=sc_pad_session_visual_phase();
    if(phase==0u&&!searched){
        searched=1;
        HMODULE exe=GetModuleHandleW(NULL);
        if(exe){
            unsigned char *base=(unsigned char*)exe;
            submenu=engine_submenu?engine_submenu:sc_find_game_submenu(base);
            const volatile DWORD *mode=engine_control_mode?engine_control_mode:sc_find_game_control_mode(base);
            if(submenu)menu=sc_find_controls_menu(base,mode);
        }
        report(menu.device?"controls_menu_bound":"controls_menu_unavailable",0,0,0,0);
        wchar_t enabled[4]={0};
        DWORD n=GetEnvironmentVariableW(L"SCORCHED_CONTROLS_CAROUSEL",enabled,4);
        trial_requested=n==0u||(n==1u&&enabled[0]==L'1');
        report(trial_requested?"controls_carousel_requested":"controls_carousel_disabled",
               trial_requested,submenu?*submenu:0xfffffffeu,0,0);
    }
    if(phase==0u&&trial_requested&&!trial_attempted){
        if(!submenu||!menu.device){
            trial_attempted=1;
            report("controls_carousel_unavailable",0,0,0,0);
        }else if(*submenu==0xffffffffu){
            trial_attempted=1;
            HMODULE exe=GetModuleHandleW(NULL);
            if(exe)report("controls_carousel_anchor",
                (unsigned)((uintptr_t)menu.device-(uintptr_t)exe),
                (unsigned)((uintptr_t)menu.page-(uintptr_t)exe),
                (unsigned)((uintptr_t)menu.row-(uintptr_t)exe),0);
            unsigned status=exe?sc_install_controls_carousel((unsigned char*)exe,menu.device,submenu,&pad,report):0u;
            trial_active=status==1u||status==3u;
            if(trial_active)sc_save_menu_bind(submenu,report);
            report(trial_active?"controls_carousel_installed":"controls_carousel_unavailable",status,0,0,0);
        }else if(!trial_wait_reported){
            trial_wait_reported=1;
            report("controls_carousel_waiting_root",*submenu,0,0,0);
        }
    }
    if(phase!=0u||!menu.device||!submenu||*submenu!=2u){
        if(active)report("controls_menu_leave",0,0,0,0);
        active=0;return;
    }
    DWORD device=*menu.device,page=*menu.page,row=*menu.row;
    if(trial_active&&device==2u&&page==0u){
        /* An existing save may still select the old mouse mode. The
         * initial -360 degree rotation already faces the keyboard. */
        *(volatile DWORD*)menu.device=0;
        device=0;
        report("controls_carousel_legacy_mouse_normalized",0,0,0,0);
    }
    if(device>2u||page>2u)return;
    if(!active||device!=last_device||page!=last_page||row!=last_row){
        report("controls_menu_state",device,page,row,1u);
        last_device=device;last_page=page;last_row=row;active=1;
    }
}

static unsigned context_menu(void){
    return menu_active&&(!engine_state||engine_phase==0u);
}
/* Root (-1) and the exit transition (7) must never receive Circle/Escape. */
static unsigned context_back(void){
    return engine_state&&engine_submenu&&engine_phase==0u&&*engine_state==0u&&*engine_submenu<=6u;
}
static unsigned context_confirm(void){
    return engine_state?(engine_phase==1u||engine_phase==3u||engine_phase==4u):!intro_ended&&!menu_active;
}
static unsigned context_flight(void){
    return engine_state?engine_phase==2u:!menu_active&&intro_ended;
}
/* All three native keyboard handlers have a save-only left/right branch
 * (submenu 1) that updates the original rotation count, direction and
 * selected slot, with wrap at eight slots. Qualify the name-edit gate and
 * both slot-update branches before reading their state. No executable
 * patches or writes to game globals are required. */
typedef struct { DWORD address; unsigned size; const char *bytes; } ScSaveAnchor;
typedef struct { DWORD submenu,edit,slot; ScSaveAnchor anchor[3]; } ScSaveMenuProfile;
static const ScSaveMenuProfile sc_save_menu_profiles[]={
    {0x4c3548,0x4c2f48,0x4c2f44,{
        {0x42a030,26u,"\x83\x3d\x48\x35\x4c\x00\x01\x0f\x85\x3b\x01\x00\x00\x83\x3d\x48\x2f\x4c\x00\x01\x0f\x85\x2e\x01\x00\x00"},
        {0x42a4e4,29u,"\xa3\x50\x35\x4c\x00\xff\x0d\x44\x2f\x4c\x00\xda\x35\x50\x35\x4c\x00\xd9\x1d\x58\x2d\x4c\x00\x0f\x89\x8f\x14\x00\x00"},
        {0x42a8e2,36u,"\xa3\x50\x35\x4c\x00\xff\x05\x44\x2f\x4c\x00\xda\x35\x50\x35\x4c\x00\x83\x3d\x44\x2f\x4c\x00\x07\xd9\x1d\x58\x2d\x4c\x00\x0f\x8e\x8a\x10\x00\x00"}}},
    {0x4c3578,0x4c2f48,0x4c2f44,{
        {0x42a290,26u,"\x83\x3d\x78\x35\x4c\x00\x01\x0f\x85\x3a\x01\x00\x00\x83\x3d\x48\x2f\x4c\x00\x01\x0f\x85\x2d\x01\x00\x00"},
        {0x42a743,29u,"\xa3\x80\x35\x4c\x00\xff\x0d\x44\x2f\x4c\x00\xda\x35\x80\x35\x4c\x00\xd9\x1d\x48\x2d\x4c\x00\x0f\x89\x8f\x14\x00\x00"},
        {0x42ab41,36u,"\xa3\x80\x35\x4c\x00\xff\x05\x44\x2f\x4c\x00\xda\x35\x80\x35\x4c\x00\x83\x3d\x44\x2f\x4c\x00\x07\xd9\x1d\x48\x2d\x4c\x00\x0f\x8e\x8a\x10\x00\x00"}}},
    {0x4cd784,0x4cd1a4,0x4cd1a0,{
        {0x4479bf,28u,"\xa1\x84\xd7\x4c\x00\x83\xf8\x01\x0f\x85\x34\x01\x00\x00\xa1\xa4\xd1\x4c\x00\x83\xf8\x01\x0f\x85\x26\x01\x00\x00"},
        {0x447e07,34u,"\xa3\x8c\xd7\x4c\x00\xa1\xa0\xd1\x4c\x00\xdb\x05\x8c\xd7\x4c\x00\x48\xa3\xa0\xd1\x4c\x00\xd8\x3d\x7c\x5c\x4b\x00\xd9\x1d\xb8\xcf\x4c\x00"},
        {0x44822b,39u,"\xa3\x8c\xd7\x4c\x00\xa1\xa0\xd1\x4c\x00\xdb\x05\x8c\xd7\x4c\x00\x40\xa3\xa0\xd1\x4c\x00\x83\xf8\x07\xd8\x3d\x8c\x5c\x4b\x00\xd9\x1d\xb8\xcf\x4c\x00\x0f\x8e"}}}
};
static const volatile DWORD *save_edit,*save_slot,*save_rotation,*save_open,*save_close;
static unsigned save_menu_checked,save_menu_active,save_menu_last_slot=8u,save_menu_reports;
static ScSaveNav save_nav,controls_nav;
static ScSaveKeyboard save_vk;
static unsigned save_vk_installed,save_vk_painted,save_vk_last_selection;
static const volatile DWORD *save_vk_language;
static const uint16_t *save_vk_scans;
static int save_vk_last_type;
/* Independent native results editor, never a save-menu context. */
typedef int (WINAPI *ScScoreFont)(const char*,int,int,DWORD,DWORD,unsigned);
static ScSaveKeyboard score_vk;
static ScScoreFont score_font;
static const volatile DWORD *score_stage,*score_slot,*score_width,*score_height;
static unsigned score_vk_installed;
static unsigned sc_score_vk_geometry(void){
    if(!score_width||!score_height)return 0;
    unsigned w=*score_width,h=*score_height;
    return (w==320u&&h==200u)||(w==640u&&(h==400u||h==480u));
}
static unsigned sc_score_vk_context(void){
    return score_vk_installed&&engine_state&&*engine_state==3u&&score_stage&&
        *score_stage==7u&&score_slot&&*score_slot<10u&&save_vk_scans&&save_vk_language&&
        *save_vk_language>=1u&&*save_vk_language<=5u&&sc_score_vk_geometry();
}
static const volatile DWORD *save_submenu;
static ScStatusFont save_name_font;
static unsigned save_arrow_visible;
static ScPadReport save_arrow_report;
static unsigned sc_save_menu_ready(void);

/* Move only the verified selected save to a numbered recovery filename.
 * Dynamic Unicode Win32 calls work with Wine and the minimal Matrox DLL
 * imports. No original save is overwritten, including previous backups. */
typedef struct {
    DWORD (WINAPI *module_name)(HMODULE,LPWSTR,DWORD);
    DWORD (WINAPI *attributes)(LPCWSTR);
    HANDLE (WINAPI *open)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
    BOOL (WINAPI *read)(HANDLE,LPVOID,DWORD,LPDWORD,LPOVERLAPPED);
    BOOL (WINAPI *move)(LPCWSTR,LPCWSTR);
} ScSaveFileApi;
static ScSaveFileApi save_file;
static unsigned save_delete_enabled,save_delete_slot=8u,save_delete_valid,save_delete_pending,save_delete_failed;
static ScSaveDeletePress save_delete_press;
static unsigned save_delete_success;
static DWORD save_delete_feedback_tick,save_delete_decision_key;
static unsigned save_delete_matrox;
static unsigned char *save_empty_flags;
static char *save_native_names;
static const char *volatile *save_empty_name;
static const volatile DWORD *save_empty_atlases;
static unsigned char save_empty_tiles[8][8192];
static unsigned save_empty_bpp[2];
static DWORD (WINAPI *save_empty_lock)(DWORD);
static DWORD (WINAPI *save_empty_unlock)(DWORD,DWORD);
static const volatile unsigned char *save_delete_sound_enabled;
static DWORD save_delete_sound_data;
static DWORD (WINAPI *save_delete_sound_prepare)(DWORD,DWORD,DWORD,DWORD);
static DWORD (WINAPI *save_delete_sound_play)(DWORD,DWORD,DWORD);
typedef struct { DWORD map,data,bpp,pitch; } ScSaveTile;
static unsigned sc_save_memory(DWORD address,SIZE_T length,unsigned write){
    MEMORY_BASIC_INFORMATION m;
    if(!address||!length||VirtualQuery((void*)(uintptr_t)address,&m,sizeof(m))!=sizeof(m)||
       m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return 0;
    DWORD protection=m.Protect&0xffu;
    if(write?(protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY):
             (protection!=PAGE_READONLY&&protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY))return 0;
    uintptr_t offset=(uintptr_t)address-(uintptr_t)m.BaseAddress;
    return offset<=m.RegionSize&&length<=m.RegionSize-offset;
}
static unsigned sc_save_tile(unsigned atlas,ScSaveTile *t){
    if(!save_empty_atlases||atlas>=2u)return 0;
    DWORD tex=save_empty_atlases[atlas];
    if(!sc_save_memory(tex,24u,0))return 0;
    DWORD map=*(const DWORD*)(uintptr_t)(tex+0x14u);
    if(!sc_save_memory(map,44u,1))return 0;
    const DWORD *h=(const DWORD*)(uintptr_t)map;
    if(h[1]!=128u||h[2]!=128u||(h[3]!=8u&&h[3]!=16u)||h[4]!=128u*(h[3]/8u)||
       !sc_save_memory(h[0],128u*h[4],1))return 0;
    *t=(ScSaveTile){map,h[0],h[3],h[4]};
    return 1;
}
/* The title menu loads both original EMPTY atlases before any slot
 * previews are read. Keep their exact unmodified pixels in memory.
 * All eight quadrants are retained (including native palette indices).
 * No recreation of the stock image and no saved-file conversion. */
static unsigned sc_save_capture_empty(void){
    ScSaveTile t[2];
    if(!sc_save_tile(0,&t[0])||!sc_save_tile(1,&t[1]))return 0;
    for(unsigned i=0;i<8;i++){
        ScSaveTile *a=&t[i/4u];
        sc_save_tile_copy((unsigned char*)(uintptr_t)a->data,save_empty_tiles[i],i,a->bpp,a->pitch,0);
        unsigned varied=0;
        for(unsigned n=1;n<4096u*(a->bpp/8u);n++)
            if(save_empty_tiles[i][n]!=save_empty_tiles[i][0]){varied=1;break;}
        if(!varied)return 0;
    }
    save_empty_bpp[0]=t[0].bpp;save_empty_bpp[1]=t[1].bpp;
    return 1;
}
static unsigned sc_save_empty_target(unsigned slot,ScSaveTile *t,char name[16]){
    if(slot>=8u||!save_empty_flags||!save_native_names||!save_empty_name||!save_empty_lock||
       !save_empty_unlock||!save_empty_bpp[slot/4u]||save_empty_flags[slot]||
       !sc_save_tile(slot/4u,t)||t->bpp!=save_empty_bpp[slot/4u])return 0;
    const char *src=*save_empty_name;
    DWORD address=(DWORD)(uintptr_t)src;
    if(!sc_save_memory(address,16u,0))return 0;
    unsigned n=0;
    while(n<16u&&src[n]){name[n]=src[n];++n;}
    if(!n||n==16u)return 0;
    while(n<16u)name[n++]=0;
    return 1;
}
static void sc_save_restore_empty(unsigned slot,const ScSaveTile *t,const char name[16]){
    /* The native pixelmap lock sets its renderer dirty flag. Merely
     * copying pixels without it can leave an obsolete cached texture. */
    DWORD pixels=save_empty_lock(t->map);
    sc_save_tile_copy((unsigned char*)(uintptr_t)pixels,save_empty_tiles[slot],slot,t->bpp,t->pitch,1);
    save_empty_unlock(t->map,pixels);
    for(unsigned i=0;i<16u;i++)save_native_names[slot*16u+i]=name[i];
    save_empty_flags[slot]=1u; /* native GO/load gate */
    if(save_arrow_report)save_arrow_report("save_delete_empty_restored",slot,t->bpp,t->pitch,0);
}
static void sc_save_click_sound(void){
    if(save_delete_sound_enabled&&*save_delete_sound_enabled){
        save_delete_sound_prepare(5,7,save_delete_sound_data,0);
        save_delete_sound_play(7,1,32);
    }
}
static char save_delete_label[16];
static void sc_save_delete_reset(void){
    save_delete_slot=8u;save_delete_valid=save_delete_pending=save_delete_failed=save_delete_success=0;
    save_delete_press=(ScSaveDeletePress){0};
}
static unsigned sc_save_delete_api(void){
    if(save_file.move&&save_file.module_name&&save_file.attributes&&save_file.open&&save_file.read)return 1;
    HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    if(!kernel)return 0;
    save_file.module_name=(DWORD (WINAPI *)(HMODULE,LPWSTR,DWORD))(uintptr_t)GetProcAddress(kernel,"GetModuleFileNameW");
    save_file.attributes=(DWORD (WINAPI *)(LPCWSTR))(uintptr_t)GetProcAddress(kernel,"GetFileAttributesW");
    save_file.open=(HANDLE (WINAPI *)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE))(uintptr_t)GetProcAddress(kernel,"CreateFileW");
    save_file.read=(BOOL (WINAPI *)(HANDLE,LPVOID,DWORD,LPDWORD,LPOVERLAPPED))(uintptr_t)GetProcAddress(kernel,"ReadFile");
    save_file.move=(BOOL (WINAPI *)(LPCWSTR,LPCWSTR))(uintptr_t)GetProcAddress(kernel,"MoveFileW");
    return save_file.move&&save_file.module_name&&save_file.attributes&&save_file.open&&save_file.read;
}
static unsigned sc_save_delete_path(unsigned slot,wchar_t path[MAX_PATH]){
    if(slot>=8u||!sc_save_delete_api())return 0;
    DWORD n=save_file.module_name(NULL,path,MAX_PATH);
    if(!n||n>=MAX_PATH)return 0;
    while(n&&path[n-1]!=L'\\'&&path[n-1]!=L'/')--n;
    if(!n||n+8u+14u>=MAX_PATH)return 0;
    const wchar_t suffix[]=L"sp00.sav";
    for(unsigned i=0;i<9u;i++)path[n+i]=suffix[i];
    path[n+3u]=(wchar_t)(L'0'+slot);
    return 1;
}
static unsigned sc_save_delete_check(const wchar_t *path,const char label[16]){
    DWORD attrs=save_file.attributes(path);
    if(attrs==INVALID_FILE_ATTRIBUTES||(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return 0;
    HANDLE file=save_file.open(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return 0;
    unsigned char header[21];
    DWORD read=0;
    unsigned ok=save_file.read(file,header,sizeof(header),&read,NULL)&&read==sizeof(header)&&
                (save_delete_matrox?sc_save_delete_header_matrox(header,label):sc_save_delete_header(header,label));
    CloseHandle(file);
    return ok;
}
static unsigned sc_save_delete_move(const wchar_t *path,const char label[16]){
    if(!sc_save_delete_check(path,label))return 0;
    wchar_t backup[MAX_PATH];
    unsigned n=0;
    while(n<MAX_PATH-1u&&path[n]){backup[n]=path[n];++n;}
    if(n+14u>=MAX_PATH)return 0;
    const wchar_t suffix[]=L".deleted-0000";
    for(unsigned i=0;i<14u;i++)backup[n+i]=suffix[i];
    for(unsigned k=1u;k<=9999u;k++){
        unsigned v=k;
        for(unsigned j=0;j<4u;j++){backup[n+12u-j]=(wchar_t)(L'0'+v%10u);v/=10u;}
        if(save_file.move(path,backup))return 1;
        DWORD error=GetLastError();
        if(error!=ERROR_ALREADY_EXISTS&&error!=ERROR_FILE_EXISTS)return 0;
    }
    return 0;
}
static unsigned sc_save_delete_context(void){
    return save_delete_enabled&&save_submenu&&*save_submenu==1u&&save_edit&&!*save_edit&&
           save_slot&&save_rotation&&save_open&&save_close&&sc_save_menu_ready();
}
static void sc_save_delete_observe(const char *text){
    if(!sc_save_delete_context()){sc_save_delete_reset();return;}
    char name[16]={0};
    unsigned slot=*save_slot;
    if(!sc_save_delete_name(slot,text,name)){sc_save_delete_reset();return;}
    unsigned same=slot==save_delete_slot;
    for(unsigned i=0;i<16u&&same;i++)if(name[i]!=save_delete_label[i])same=0;
    if(same)return;
    unsigned success=slot==save_delete_slot?save_delete_success:0;
    DWORD feedback=save_delete_feedback_tick;
    sc_save_delete_reset();save_delete_slot=slot;
    save_delete_success=success;save_delete_feedback_tick=feedback;
    for(unsigned i=0;i<16u;i++)save_delete_label[i]=name[i];
    wchar_t path[MAX_PATH];
    save_delete_valid=(!save_empty_flags||!save_empty_flags[slot])&&
        sc_save_delete_path(slot,path)&&sc_save_delete_check(path,name);
}
static unsigned sc_save_delete_request(void){
    if(!sc_save_delete_context()||!save_delete_valid||save_delete_slot!=*save_slot)return 0;
    if(save_delete_pending)return 1;
    save_delete_pending=1;save_delete_failed=save_delete_success=0;
    save_delete_press=(ScSaveDeletePress){0};
    sc_save_click_sound();
    if(save_arrow_report)save_arrow_report("save_delete_requested",save_delete_slot,0,0,0);
    return 1;
}
static void sc_save_delete_finish(unsigned confirm){
    if(!save_delete_pending)return;
    if(sc_save_delete_press(&save_delete_press,confirm,GetTickCount()))sc_save_click_sound();
}
static unsigned sc_save_delete_commit(unsigned decision){
    unsigned slot=save_delete_slot;
    save_delete_pending=0;save_delete_press=(ScSaveDeletePress){0};
    if(decision==SC_DELETE_NO){
        if(save_arrow_report)save_arrow_report("save_delete_cancelled",slot,0,0,0);
        return 0;
    }
    wchar_t path[MAX_PATH];
    ScSaveTile tile;
    char empty[16];
    /* Do not move the file unless the same native slot and its original
     * empty texture are still ready for an in-place refresh. */
    if(!sc_save_delete_context()||slot!=*save_slot||
       !sc_save_empty_target(slot,&tile,empty)||!sc_save_delete_path(slot,path)||
       !sc_save_delete_move(path,save_delete_label)){
        save_delete_failed=1;save_delete_feedback_tick=GetTickCount();
        if(save_arrow_report)save_arrow_report("save_delete_failed",slot,GetLastError(),0,0);
        return 0;
    }
    sc_save_restore_empty(slot,&tile,empty);
    if(save_arrow_report)save_arrow_report("save_delete_recoverable",slot,0,0,0);
    save_delete_valid=0;save_delete_success=1;save_delete_feedback_tick=GetTickCount();
    return 1;
}
static unsigned sc_save_delete_key(DWORD key){
    if(!save_delete_enabled||!save_submenu||*save_submenu!=1u||!save_edit||*save_edit)return 0;
    if(save_delete_pending){
        if(key==VK_RETURN)sc_save_delete_finish(1);
        else if(key==VK_ESCAPE)sc_save_delete_finish(0);
        return 1;
    }
    if(key==VK_DELETE){(void)sc_save_delete_request();return 1;}
    return 0;
}
/* The legacy scan table does not assign VK_DELETE at all, so consume
 * that logical Windows key in the original message pump before decoding.
 * Only PM_REMOVE can trigger the request; ignore auto-repeat and release.
 * Enter/Escape still follow the native menu keyboard callback. */
static void sc_save_delete_message(MSG *msg,UINT flags){
    if(!msg||!(flags&PM_REMOVE)||(msg->message!=WM_KEYDOWN&&msg->message!=WM_KEYUP))return;
    if(msg->message==WM_KEYUP&&msg->wParam==save_delete_decision_key)save_delete_decision_key=0;
    if(!save_delete_enabled||!save_submenu||*save_submenu!=1u||!save_edit||*save_edit)return;
    if(msg->wParam==VK_RETURN||msg->wParam==VK_ESCAPE){
        if(msg->message!=WM_KEYDOWN)return;
        if(!((DWORD)msg->lParam&0x40000000u)){
            save_delete_decision_key=save_delete_pending?(DWORD)msg->wParam:0;
            return;
        }
        /* Never let the held confirmation key close/activate the native
         * carousel after the animation has finished. */
        if(!save_delete_pending&&msg->wParam!=save_delete_decision_key)return;
    }else if(msg->wParam==VK_DELETE){
        if(msg->message==WM_KEYDOWN&&!((DWORD)msg->lParam&0x40000000u)&&!save_delete_pending)
            (void)sc_save_delete_request();
    }else return;
    msg->message=WM_NULL;msg->wParam=0;msg->lParam=0;
}
static int sc_save_delete_hover(void){
    HWND hwnd=GetForegroundWindow();POINT p;RECT r;
    if(!hwnd||!GetCursorPos(&p)||!ScreenToClient(hwnd,&p)||!GetClientRect(hwnd,&r))return 0;
    ScPointerViewport v=sc_pointer_viewport(r.right-r.left,r.bottom-r.top);
    if(v.w<2||v.h<2||p.x<v.x||p.y<v.y||p.x>=v.x+v.w||p.y>=v.y+v.h)return 0;
    float x=2.0f*(float)(p.x-v.x)/(float)v.w-1.0f;
    float y=2.0f*(float)(p.y-v.y)/(float)v.h-1.0f;
    return sc_save_delete_hit(x,y,*sc_status.menu_width,*sc_status.menu_height,save_delete_pending);
}
static unsigned sc_save_delete_draw(const char *text,DWORD texture){
    if(!save_delete_enabled||!sc_status.blit||!sc_status.background||!sc_status.font||!sc_status.keyboard)return 0;
    sc_save_delete_observe(text);
    DWORD now=GetTickCount();
    unsigned changed=0,decision=sc_save_delete_due(&save_delete_press,now);
    if(save_delete_pending&&decision){changed=sc_save_delete_commit(decision);now=GetTickCount();}
    /* Clear only the unused central strip, not GO, save or the preview. */
    sc_status.blit(*sc_status.background,texture,32,112,32,112,64,16,0);
    unsigned fr=sc_status_lang()==SC_LANG_FR;
    if(save_delete_success){
        if((DWORD)(now-save_delete_feedback_tick)<1500u||changed){
            sc_status_center(fr?"PARTIE":"SAVE",texture,112);
            sc_status_center(fr?"EFFACEE":"DELETED",texture,120);
            return changed;
        }
        save_delete_success=0;
    }
    if(!save_delete_valid)return changed;
    if(save_delete_pending){
        sc_status_center(fr?"EFFACER?":"DELETE?",texture,112);
        int hit=sc_save_delete_hover();
        unsigned yes=save_delete_press.decision==SC_DELETE_YES;
        unsigned no=save_delete_press.decision==SC_DELETE_NO;
        /* One-pixel displacement plus an adjacent selection marker;
         * the full animation fits inside the original 128-pixel panel. */
        if(yes||(!save_delete_press.decision&&hit>0))save_name_font(">",texture,32,119,1);
        if(no||(!save_delete_press.decision&&hit<0))save_name_font(">",texture,64,119,1);
        save_name_font(fr?"OUI":"YES",texture,40+(int)yes,119+(int)yes,1);
        save_name_font(fr?"NON":"NO",texture,72+(int)no,119+(int)no,1);
    }else if(save_delete_failed&&(DWORD)(now-save_delete_feedback_tick)<1500u){
        sc_status_center(fr?"ECHEC":"FAILED",texture,116);
    }else{
        save_delete_failed=0;
        sc_status_center(fr?"EFFACER":"DELETE",texture,116);
    }
    return changed;
}
/* The controls screen loads its two original arrow clumps from the
 * installed title geometry archive. Reuse those same assets, not a font
 * glyph or a new texture. Keep lifetime local to the save panel. */
typedef struct {
    DWORD (WINAPI *open)(DWORD,DWORD,const char*);
    DWORD (WINAPI *close)(DWORD,DWORD);
    DWORD (WINAPI *find)(DWORD,DWORD);
    DWORD (WINAPI *read32)(DWORD);
    DWORD (WINAPI *load)(DWORD,DWORD,DWORD*,DWORD);
    DWORD (WINAPI *attach)(DWORD,DWORD);
    DWORD (WINAPI *release)(DWORD);
    DWORD (WINAPI *translate)(void*,float,float,float,DWORD);
    DWORD (WINAPI *scale)(void*,float,float,float,DWORD);
    DWORD (WINAPI *transform)(DWORD,void*,DWORD);
    DWORD (WINAPI *draw)(DWORD);
    const char *archive;
    const volatile DWORD *parent,*loaded;
} ScSaveModels;
static ScSaveModels save_models;
static DWORD save_arrow_models[2];
static unsigned save_arrow_draw_reported;

static unsigned sc_save_vk_active(void){
    return save_vk_installed&&save_vk.active&&save_submenu&&*save_submenu==1u&&
        save_edit&&*save_edit==1u;
}
static void sc_save_vk_reset(void){
    save_vk=(ScSaveKeyboard){0};
    save_vk_painted=0;
}
static void sc_save_vk_clear(DWORD texture){
    /* Do not touch the native name row or its blinking cursor. */
    sc_status.blit(*sc_status.background,texture,0,0,0,0,128,84,0);
    sc_status.blit(*sc_status.background,texture,0,92,0,92,128,36,0);
}
static void sc_save_vk_paint(DWORD texture){
    if(!save_vk_installed)return;
    if(!sc_save_vk_active()){
        if(save_vk_painted)sc_save_vk_clear(texture);
        save_vk_painted=0;
        return;
    }
    int type=sc_sdl3_controller_type(&pad);
    if(save_vk_painted&&save_vk_last_selection==save_vk.selected&&save_vk_last_type==type)return;
    sc_save_vk_clear(texture);
    unsigned fr=sc_status_lang()==SC_LANG_FR,ps=sc_guide_ps(type);
    sc_status_center(fr?"NOM SAUVEGARDE":"SAVE NAME",texture,4);
    for(unsigned i=0;i<36u;i++){
        int x=16+(int)(i%6u)*16,y=16+(int)(i/6u)*11;
        char key[2]={(char)sc_save_vk_key(i),0};
        if(save_vk.selected==i)save_name_font(">",texture,x,y,1);
        save_name_font(key,texture,x+8,y,1);
    }
    const char *names[]={fr?"ESP":"SPC",fr?"EFF":"DEL","OK",fr?"ANN":"ESC"};
    for(unsigned i=0;i<4u;i++){
        int x=(int)i*32;
        if(save_vk.selected==SC_VK_SPACE+i)save_name_font(">",texture,x,94,1);
        save_name_font(names[i],texture,x+8,94,1);
    }
    sc_status_center(ps?(fr?"X=AJOUT TRI=OK":"X=ADD TRI=OK"):
                         (fr?"A=AJOUT Y=OK":"A=ADD Y=OK"),texture,116);
    save_vk_last_selection=save_vk.selected;save_vk_last_type=type;save_vk_painted=1;
}
static DWORD WINAPI sc_save_vk_clump(DWORD clump){
    return sc_save_vk_active()?clump:save_models.draw(clump);
}
static void WINAPI sc_save_vk_count(const char *text,DWORD texture,int x,int y,unsigned style){
    if(!sc_save_vk_active())save_name_font(text,texture,x,y,style);
}
static void WINAPI sc_save_vk_icon(DWORD source,DWORD dest,int a,int b,int c,int d,int w,int h,unsigned style){
    if(!sc_save_vk_active())sc_status.blit(source,dest,a,b,c,d,w,h,style);
}
/* The native root menu also destroys the attached children when a save
 * resumes the mission directly, bypassing the normal panel-close hook.
 * In that case the handles are no longer ours to release. Never carry
 * them across menu generations: the allocator can reuse them for cards. */
static void sc_save_forget_models(void){
    if((save_arrow_models[0]||save_arrow_models[1])&&save_arrow_report)
        save_arrow_report("save_native_arrows_invalidated",0,0,0,0);
    save_arrow_models[0]=save_arrow_models[1]=0;
    save_arrow_visible=save_arrow_draw_reported=0;
    sc_save_vk_reset();sc_save_delete_reset();
}
static void sc_save_release_models(void){
    save_arrow_visible=0;
    save_arrow_draw_reported=0;
    for(unsigned i=0;i<2u;i++){
        DWORD clump=save_arrow_models[i];
        save_arrow_models[i]=0;
        if(clump)save_models.release(clump);
    }
}
static unsigned sc_save_position_models(unsigned visible){
    if(!save_arrow_models[0]||!save_arrow_models[1])return 0;
    /* Native matrices contain sixteen floats plus four flag bytes. Use
     * the same replace-translation and pre-scale modes as controls; a
     * private matrix avoids changing the game's current matrix stack. */
    for(unsigned i=0;i<2u;i++){
        DWORD matrix[17]={0};
        if(!save_models.translate(matrix,i?0.33f:-0.33f,visible?0.15f:4.0f,-0.1f,1)||
           !save_models.scale(matrix,0.5f,0.5f,0.5f,2)||
           !save_models.transform(save_arrow_models[i],matrix,1))return 0;
    }
    save_arrow_visible=visible;
    return 1;
}
static void sc_save_load_models(void){
    if(!save_models.parent||!*save_models.parent||save_arrow_models[0]||save_arrow_models[1])return;
    const DWORD clum=0x434c554du;
    DWORD stream=save_models.open(2,1,save_models.archive);
    unsigned ok=0,loaded_count=0,attached_count=0;
    DWORD devices[3]={0};
    if(stream){
        /* Follow the actual controls loader. A CLUM may contain nested
         * resources; skipping its length is not equivalent to loading it.
         * Keep the preceding device clumps alive until both arrows have
         * been read and attached, then release them without displaying them. */
        if(save_models.find(stream,0x5a5a5ac0u)){
            (void)save_models.read32(stream);
            ok=1;
            for(unsigned i=0;i<5u&&ok;i++){
                DWORD result[4]={0};
                ok=save_models.find(stream,clum)&&save_models.load(stream,clum,result,0)&&result[0];
                if(result[0]){
                    ++loaded_count;
                    if(i<3u)devices[i]=result[0];
                    else save_arrow_models[4u-i]=result[0];
                }
            }
        }
        save_models.close(stream,0);
    }
    if(ok){
        for(unsigned i=0;i<2u&&ok;i++){
            ok=save_models.attach(*save_models.parent,save_arrow_models[i])!=0;
            if(ok)++attached_count;
        }
        if(ok)ok=sc_save_position_models(1);
    }
    for(unsigned i=0;i<3u;i++)if(devices[i])save_models.release(devices[i]);
    if(!ok)sc_save_release_models();
    if(save_arrow_report)save_arrow_report(ok?"save_native_arrows_loaded":"save_native_arrows_unavailable",
                                           loaded_count,attached_count,save_arrow_visible,0);
}
/* Called at the native common end of panel construction, after the
 * save panel parent exists. Do not retain or replace the game's stream. */
static DWORD WINAPI sc_save_panel_stream_close(DWORD stream,DWORD arg){
    DWORD result=save_models.close(stream,arg);
    if(save_submenu&&*save_submenu==1u&&save_models.loaded&&*save_models.loaded==1u){
        /* This call is the common completion of a fresh native panel
         * construction, not a per-frame callback. Even if the parent
         * address is reused, the old child handles must never be used. */
        sc_save_forget_models();
        sc_save_load_models();
    }
    return result;
}
static DWORD WINAPI sc_save_panel_release(DWORD clump){
    sc_save_vk_reset();sc_save_delete_reset();
    sc_save_release_models();
    return save_models.release(clump);
}
/* The native menu explicitly renders each save card and button; attaching
 * a clump only establishes its transform hierarchy, not a draw traversal.
 * Extend the save-only first button call, preserving its original result.
 * Use the same native renderer as the controls arrows, in the same pass. */
static DWORD WINAPI sc_save_draw_models(DWORD button){
    if(sc_save_vk_active())return button;
    DWORD result=save_models.draw(button);
    if(save_submenu&&*save_submenu==1u&&save_edit&&!*save_edit&&
       save_arrow_visible&&save_arrow_models[0]&&save_arrow_models[1]){
        save_models.draw(save_arrow_models[0]);
        save_models.draw(save_arrow_models[1]);
        if(!save_arrow_draw_reported){
            save_arrow_draw_reported=1;
            if(save_arrow_report)save_arrow_report("save_native_arrows_submitted",2,0,0,0);
        }
    }
    return result;
}
/* This callsite exclusively redraws the save name after clearing its
 * native row. Do not shift the native blinking cursor in name-edit mode. */
static void WINAPI sc_save_name_draw(const char *text,DWORD texture,int x,int y,unsigned style){
    if(save_submenu&&*save_submenu==1u&&save_edit&&x==8&&y==84&&style==1u){
        sc_save_vk_paint(texture);
        unsigned visible=!*save_edit;
        char refreshed[18];
        if(visible){
            if(sc_save_delete_draw(text,texture)&&save_native_names&&save_slot&&*save_slot<8u){
                unsigned slot=*save_slot;refreshed[0]=(char)('1'+slot);refreshed[1]=':';
                for(unsigned n=0;n<16u;n++)refreshed[n+2u]=save_native_names[16u*slot+n];
                text=refreshed;
            }
            x=sc_save_name_x(text);
            /* refreshed is local to this block; draw before leaving it. */
            save_name_font(text,texture,x,y,style);
        }
        else sc_save_delete_reset();
        if(visible!=save_arrow_visible&&save_arrow_models[0]&&save_arrow_models[1]){
            if(!sc_save_position_models(visible))sc_save_release_models();
        }
        if(visible)return;
    }
    save_name_font(text,texture,x,y,style);
}
static unsigned sc_save_arrow_mouse(float x,float y){
    if(save_delete_pending){
        int hit=sc_save_delete_hit(x,y,*sc_status.menu_width,*sc_status.menu_height,1);
        if(hit)sc_save_delete_finish(hit>0);
        return 1;
    }
    if(sc_save_delete_context()&&save_delete_valid&&
       sc_save_delete_hit(x,y,*sc_status.menu_width,*sc_status.menu_height,0)){
        (void)sc_save_delete_request();return 1;
    }
    if(sc_save_vk_active()){
        int selection=sc_save_vk_hit(x,y,*sc_status.menu_width,*sc_status.menu_height);
        if(selection>=0){
            save_vk.selected=(unsigned)selection;
            sc_status.key(sc_save_vk_key((unsigned)selection),0,0);
        }
        /* Never let clicks trigger background save-slot controls while
         * the virtual keyboard is replacing the visible carousel. */
        return 1;
    }
    if(!save_submenu||*save_submenu!=1u||!save_arrow_visible||!save_edit||*save_edit)return 0;
    int direction=sc_save_arrow_hit(x,y,*sc_status.menu_width,*sc_status.menu_height);
    if(!direction)return 0;
    /* Native mouse handler must not see the arrow click as a name edit.
     * Busy arrows consume the click without changing the selected slot. */
    if(sc_save_menu_ready()){
        sc_status.key(direction<0?VK_LEFT:VK_RIGHT,0,0);
        if(save_arrow_report)save_arrow_report(direction<0?"save_arrow_mouse_left":"save_arrow_mouse_right",
                                              *save_slot,0,0,0);
    }
    return 1;
}
/* Optional second transaction: suppress only the native save cards,
 * save/load buttons and auxiliary counter during name editing. All
 * original draws pass unchanged outside that mode. */
typedef struct { ScSaveAnchor draw[9],font[2],blit[2]; } ScSaveVkSite;
static const ScSaveVkSite save_vk_sites[]={
    {
        {
            {0x42e9c7,5u,"\xe8\x34\x19\x05\x00"},
            {0x42e9ea,5u,"\xe8\x11\x19\x05\x00"},
            {0x42ea0d,5u,"\xe8\xee\x18\x05\x00"},
            {0x42ea30,5u,"\xe8\xcb\x18\x05\x00"},
            {0x42ea53,5u,"\xe8\xa8\x18\x05\x00"},
            {0x42ea76,5u,"\xe8\x85\x18\x05\x00"},
            {0x42ea9f,5u,"\xe8\x5c\x18\x05\x00"},
            {0x42eabb,5u,"\xe8\x40\x18\x05\x00"},
            {0x42ef72,5u,"\xe8\x89\x13\x05\x00"}
        },
        {
            {0x42f6a8,5u,"\xe8\x83\x17\x00\x00"},
            {0}
        },
        {
            {0x42f7a9,5u,"\xe8\x22\x18\x00\x00"},
            {0x42f830,5u,"\xe8\x9b\x17\x00\x00"}
        }
    },
    {
        {
            {0x42ebcd,5u,"\xe8\xde\x19\x05\x00"},
            {0x42ebe9,5u,"\xe8\xc2\x19\x05\x00"},
            {0x42ec04,5u,"\xe8\xa7\x19\x05\x00"},
            {0x42ec20,5u,"\xe8\x8b\x19\x05\x00"},
            {0x42ec3c,5u,"\xe8\x6f\x19\x05\x00"},
            {0x42ec58,5u,"\xe8\x53\x19\x05\x00"},
            {0x42ec7a,5u,"\xe8\x31\x19\x05\x00"},
            {0x42ec8f,5u,"\xe8\x1c\x19\x05\x00"},
            {0x42f0d9,5u,"\xe8\xd2\x14\x05\x00"}
        },
        {
            {0x42f801,5u,"\xe8\xea\x17\x00\x00"},
            {0x42f867,5u,"\xe8\x84\x17\x00\x00"}
        },
        {
            {0x42f967,5u,"\xe8\x24\x18\x00\x00"},
            {0x42f9f7,5u,"\xe8\x94\x17\x00\x00"}
        }
    },
    {
        {
            {0x44c0b4,5u,"\xe8\x37\x56\x03\x00"},
            {0x44c0da,5u,"\xe8\x11\x56\x03\x00"},
            {0x44c100,5u,"\xe8\xeb\x55\x03\x00"},
            {0x44c125,5u,"\xe8\xc6\x55\x03\x00"},
            {0x44c14b,5u,"\xe8\xa0\x55\x03\x00"},
            {0x44c171,5u,"\xe8\x7a\x55\x03\x00"},
            {0x44c19d,5u,"\xe8\x4e\x55\x03\x00"},
            {0x44c1bc,5u,"\xe8\x2f\x55\x03\x00"},
            {0x44c6a5,5u,"\xe8\x46\x50\x03\x00"}
        },
        {
            {0x44cdf5,5u,"\xe8\x96\x14\x00\x00"},
            {0}
        },
        {
            {0x44cef9,5u,"\xe8\x82\x14\x00\x00"},
            {0x44cf77,5u,"\xe8\x04\x14\x00\x00"}
        }
    }
};
/* Validate the exact native scan-to-key lookup in all three supported
 * executables. It indexes six 256-word rows (language 1..5 active).
 * Read the selected row when queuing a key, not at installation time. */
static unsigned sc_save_vk_bind_scans(unsigned char *base,DWORD size,unsigned i){
    static const struct { ScSaveAnchor lookup; DWORD language,table; } sites[]={
        {{0x479390,26u,"\x8b\x0d\xb0\x3e\x51\x00\x8b\x44\x24\x04\xc1\xe1\x08\x03\xc8\x66\x8b\x04\x4d\xe8\x9b\x4b\x00\xc2\x04\x00"},0x513eb0,0x4b9be8},
        {{0x479640,26u,"\x8b\x0d\xe0\x3e\x51\x00\x8b\x44\x24\x04\xc1\xe1\x08\x03\xc8\x66\x8b\x04\x4d\xe0\x9b\x4b\x00\xc2\x04\x00"},0x513ee0,0x4b9be0},
        {{0x47a180,26u,"\x8b\x0d\xa8\x4c\x51\x00\x8b\x44\x24\x04\xc1\xe1\x08\x03\xc8\x66\x8b\x04\x4d\xb8\xab\x4b\x00\xc2\x04\x00"},0x514ca8,0x4babb8}
    };
    if(i>=sizeof(sites)/sizeof(sites[0]))return 0;
    const ScSaveAnchor *a=&sites[i].lookup;
    const unsigned char *p=sc_game_range(base,size,a->address-0x400000u,a->size);
    if(!p)return 0;
    for(unsigned j=0;j<a->size;j++)if(p[j]!=(unsigned char)a->bytes[j])return 0;
    const volatile DWORD *language=sc_game_range(base,size,sites[i].language-0x400000u,4);
    const uint16_t *table=sc_game_range(base,size,sites[i].table-0x400000u,6u*256u*sizeof(uint16_t));
    if(!language||!table)return 0;
    for(unsigned row=1;row<=5;row++)
        for(unsigned key=0;key<SC_VK_COUNT;key++)
            if(!sc_save_vk_scan(table+256u*row,sc_save_vk_key(key)))return 0;
    save_vk_language=language;save_vk_scans=table;
    return 1;
}
/* Normalize queued keyboard messages before the original decoder sees
 * them. The qualified game table converts a Windows logical VK back to
 * the scan that the game's selected language expects. Both WndProc and
 * the native filtered PeekMessage loop consume these same messages.
 * Keep extended, keypad, modifier and navigation scans intact. */
static unsigned sc_native_key_installed,sc_native_key_retry,sc_native_key_observed;
static ScPadReport sc_native_input_report;
static unsigned sc_native_message_key(unsigned key){
    return (key>='A'&&key<='Z')||(key>='0'&&key<='9')||
           (key>=0xbau&&key<=0xc0u)||(key>=0xdbu&&key<=0xdeu)||key==0xe2u;
}
static unsigned sc_native_scan_for(unsigned key){
    unsigned language=save_vk_language?*save_vk_language:0;
    if(!save_vk_scans||language<1u||language>5u||!sc_native_message_key(key))return 0;
    const uint16_t *row=save_vk_scans+language*256u;
    /* Do not convert a main keyboard key into a keypad/extended scan. */
    for(unsigned scan=1;scan<128u;scan++)
        if(row[scan]==key)return scan;
    return 0;
}
static void sc_native_normalize_message(MSG *msg){
    if(!msg||(msg->message!=WM_KEYDOWN&&msg->message!=WM_KEYUP&&
       msg->message!=WM_SYSKEYDOWN&&msg->message!=WM_SYSKEYUP))return;
    DWORD lp=(DWORD)msg->lParam;
    if(lp&0x01000000u)return;
    unsigned scan=sc_native_scan_for((unsigned)msg->wParam);
    if(scan){
        msg->lParam=(LPARAM)((lp&~0x00ff0000u)|(scan<<16));
        if((DWORD)msg->lParam!=lp&&!sc_native_key_observed&&sc_native_input_report){
            sc_native_key_observed=1;
            sc_native_input_report("keyboard_host_message_normalized",0,0,0,0);
        }
    }
}
/* Draw through the original 2D results-screen font, in its own pixel
 * coordinates. The original title, rows, blinking caret and scoring are
 * untouched. Never draw when the native editor is not waiting for a name. */
static int WINAPI sc_score_title(const char *title,int x,int y,DWORD font,DWORD dest,unsigned style){
    int result=score_font(title,x,y,font,dest,style);
    if(!sc_score_vk_context()||!score_vk.active||!pad.id||!font||
       !score_width||!score_height||style!=1u)return result;
    unsigned w=*score_width,h=*score_height;
    if(!((w==320u&&h==200u)||(w==640u&&(h==400u||h==480u))))return result;
    int scale=(int)(w/320u),glyph=8*scale;
    int ox=x-120*scale,oy=y-10*scale;
    if(ox<0||oy<0||ox+320*scale>(int)w||oy+200*scale>(int)h)return result;
    int type=sc_sdl3_controller_type(&pad);
    const char *hint=sc_guide_ps(type)?"X=ADD SQ=DEL L1=SPACE TRI=OK":"A=ADD X=DEL LB=SPACE Y=OK";
    int hint_width=score_font(hint,0,0,font,dest,2u);
    if(hint_width>0&&hint_width<=(int)w)
        score_font(hint,ox+((int)w-hint_width)/2,oy,font,dest,1u);
    for(unsigned i=0;i<36u;i++){
        char key[3]={' ',(char)sc_save_vk_key(i),0};
        /* Draw the selection marker only in the selected cell. */
        int px=ox+16*scale+(int)(i%18u)*2*glyph;
        int py=oy+(184+(int)(i/18u)*8)*scale;
        if(i==score_vk.selected){key[0]='>';score_font(key,px,py,font,dest,1u);}
        else score_font(key+1,px+glyph,py,font,dest,1u);
    }
    return result;
}
static void sc_score_vk_install(unsigned char *base,DWORD size,unsigned i,ScPadReport report){
    if(score_vk_installed||i!=0u||!briefing_peek_installed)return;
    /* EN/ES/IT 1.06: qualify the native editor, score insertion,
     * font entry and this single title-draw call. Other editions retain
     * their original results handling until their own sites are verified. */
    static const ScSaveAnchor anchors[]={
        {0x456edc,18u,"\x83\x3d\xec\xd6\x4c\x00\x07\x0f\x85\xc7\x00\x00\x00\xa1\xe8\xd6\x4c\x00"},
        {0x456f96,5u,"\x83\xf9\x10\x7d\x07"},
        {0x457475,10u,"\xc7\x05\xec\xd6\x4c\x00\x07\x00\x00\x00"},
        {0x40d870,13u,"\x83\xec\x2c\xa1\xfc\x8e\x52\x00\x2d\xc8\x00\x00\x00"},
        {0x4575b4,5u,"\xe8\xb7\x62\xfb\xff"}
    };
    for(unsigned k=0;k<sizeof(anchors)/sizeof(anchors[0]);k++){
        const ScSaveAnchor *a=anchors+k;
        const unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
        if(!b)return;
        for(unsigned j=0;j<a->size;j++)if(b[j]!=(unsigned char)a->bytes[j])return;
    }
    const volatile DWORD *stage=sc_game_range(base,size,0xcd6ecu,4);
    const volatile DWORD *slot=sc_game_range(base,size,0xcd6e8u,4);
    const volatile DWORD *width=sc_game_range(base,size,0x1746a4u,4);
    const volatile DWORD *height=sc_game_range(base,size,0x128efcu,4);
    if(!stage||!slot||!width||!height)return;
    unsigned char *call=sc_game_range(base,size,0x575b4u,5);
    if(!call)return;
    ScCarouselPlan plan={0};
    plan.patch[plan.count++]=(ScCarouselPatch){
        1u,4u,sc_carousel_read(call+1,4),(DWORD)(uintptr_t)sc_score_title-(DWORD)(uintptr_t)(call+5)};
    score_font=(ScScoreFont)(uintptr_t)0x40d870u;
    unsigned installed=sc_apply_carousel_plan(base,call,5u,&plan);
    score_vk_installed=installed==1u||installed==3u;
    if(score_vk_installed){score_stage=stage;score_slot=slot;score_width=width;score_height=height;}
    if(report)report(score_vk_installed?"score_keyboard_installed":"score_keyboard_unavailable",i,installed,0,0);
}
static void sc_bind_briefing_peek(unsigned char *exe,ScPadReport report);
static void sc_native_key_install(ScPadReport report){
    if(sc_native_key_installed)return;
    /* Init can occur before the executable's data pages are ready.
     * Retry at the first positively identified root menu, not every frame. */
    if(sc_native_key_retry&&sc_pad_session_visual_phase()!=0u)return;
    if(sc_native_key_retry>=2u)return;
    ++sc_native_key_retry;
    unsigned char *base=(unsigned char*)GetModuleHandleW(NULL);
    if((uintptr_t)base!=0x400000u)return;
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)return;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    if(size<4096||size>32u*1024u*1024u)return;
    for(unsigned i=0;i<3u;i++)if(sc_save_vk_bind_scans(base,size,i)){
        sc_bind_briefing_peek(base,report);
        if(briefing_peek_installed){
            sc_native_key_installed=1;sc_native_input_report=report;
            sc_guide_bind_host_layout();
            sc_score_vk_install(base,size,i,report);
            if(report)report("keyboard_host_message_installed",i,sc_native_key_retry,0,0);
            return;
        }
        break;
    }
    if(report)report("keyboard_host_message_waiting",sc_native_key_retry,0,0,0);
}
static void sc_save_vk_install(unsigned char *base,DWORD size,unsigned i,ScPadReport report){
    if(i>=sizeof(save_vk_sites)/sizeof(save_vk_sites[0])||!sc_status.blit||
       !sc_status.background||!sc_status.font||!sc_status.key||!sc_status.keyboard)return;
    if(!sc_save_vk_bind_scans(base,size,i)){
        if(report)report("save_keyboard_layout_unavailable",i,0,0,0);
        return;
    }
    if(!sc_native_key_installed){
        sc_bind_briefing_peek(base,report);
        if(briefing_peek_installed){
            sc_native_key_installed=1;sc_native_input_report=report;sc_guide_bind_host_layout();
            if(report)report("keyboard_host_message_installed",i,3,0,0);
        }
    }
    sc_score_vk_install(base,size,i,report);
    const ScSaveVkSite *s=save_vk_sites+i;
    const ScSaveAnchor *groups[]={s->draw,s->font,s->blit};
    const unsigned counts[]={9,2,2};
    const uintptr_t targets[]={(uintptr_t)save_models.draw,(uintptr_t)sc_status.font,(uintptr_t)sc_status.blit};
    const uintptr_t hooks[]={(uintptr_t)&sc_save_vk_clump,(uintptr_t)&sc_save_vk_count,(uintptr_t)&sc_save_vk_icon};
    ScCarouselPlan plan={0};
    for(unsigned g=0;g<3u;g++)for(unsigned k=0;k<counts[g];k++){
        const ScSaveAnchor *a=groups[g]+k;
        if(!a->size)continue;
        unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
        if(!b)return;
        for(unsigned j=0;j<a->size;j++)if(b[j]!=(unsigned char)a->bytes[j])return;
        uint32_t before=sc_carousel_read(b+1,4);
        if((DWORD)(uintptr_t)(b+5)+before!=(DWORD)targets[g])return;
        plan.patch[plan.count++]=(ScCarouselPatch){
            (unsigned)(b+1-base),4u,before,(DWORD)hooks[g]-(DWORD)(uintptr_t)(b+5)};
    }
    unsigned installed=sc_apply_carousel_plan(base,base,size,&plan);
    save_vk_installed=installed==1u||installed==3u;
    if(report)report(save_vk_installed?"save_keyboard_installed":"save_keyboard_unavailable",i,installed,0,0);
}
typedef struct {
    ScSaveAnchor name,finish,release,draw,controls;
    DWORD parent,loaded,archive,open,close,find,read32,load,attach,free,translate,scale,transform,render;
} ScSaveModelSite;
/* Qualify native name/empty-state and atlas accesses independently
 * of the arrow hooks, including French/German's different name table.
 * The lock/unlock entrypoints are the exact native pixelmap functions
 * reached by the original save-preview loader. */
static unsigned sc_save_refresh_bind(unsigned char *base,DWORD size,unsigned i){
    static const struct {
        DWORD names,flags,empty,atlases,lock,unlock,sound_flag,sound_data,sound_prepare,sound_play;
        ScSaveAnchor name,flag,atlas,sound;
    } p[]={
        {0x4c2ea8,0x4c2f28,0x515650,0x4c2f34,0x48fda0,0x48fdd0,
         0x52b26d,0x4c3370,0x45e190,0x45df60,
         {0x42f634,11,"\x81\xc1\xa8\x2e\x4c\x00\x51\x50\x68\xd4\x8e"},
         {0x42c3ec,18,"\x8b\x3d\x50\x56\x51\x00\xb9\xff\xff\xff\xff\xc6\x83\x28\x2f\x4c\x00\x01"},
         {0x4311b1,13,"\x8b\x04\x85\x34\x2f\x4c\x00\x50\xe8\x92\x7b\x05\x00"},
         {0x42b664,36,"\x80\x3d\x6d\xb2\x52\x00\x00\x74\x1b\x6a\x00\x68\x70\x33\x4c\x00\x6a\x07\x6a\x05\xe8\x13\x2b\x03\x00\x6a\x20\x6a\x01\x6a\x07\xe8\xd8\x28\x03\x00"}},
        {0x4c2ea0,0x4c2f28,0x515680,0x4c2f34,0x490050,0x490080,
         0x52b29d,0x4c3390,0x45e440,0x45e210,
         {0x42f78e,10,"\x05\xa0\x2e\x4c\x00\x50\x51\x68\xcc\x8e"},
         {0x42c647,18,"\x8b\x3d\x80\x56\x51\x00\xb9\xff\xff\xff\xff\xc6\x85\x28\x2f\x4c\x00\x01"},
         {0x431387,13,"\x8b\x04\x85\x34\x2f\x4c\x00\x50\xe8\x6c\x7c\x05\x00"},
         {0x42b7d3,36,"\x80\x3d\x9d\xb2\x52\x00\x00\x74\x1b\x6a\x00\x68\x90\x33\x4c\x00\x6a\x07\x6a\x05\xe8\x54\x2c\x03\x00\x6a\x20\x6a\x01\x6a\x07\xe8\x19\x2a\x03\x00"}},
        {0x4cd104,0x4cd184,0x516460,0x4cd190,0x495dc0,0x495df0,
         0x648b51,0x4cd5b8,0x43bbf0,0x43b9b0,
         {0x44cd7d,11,"\x81\xc1\x04\xd1\x4c\x00\x51\x50\x68\xc8\xa5"},
         {0x444ec4,27,"\xba\x04\xd1\x4c\x00\xb8\x84\xd1\x4c\x00\xc7\x05\xa4\xd1\x4c\x00\x00\x00\x00\x00\xc7\x00\x01\x01\x01\x01\xc7"},
         {0x44e4e8,13,"\x8b\x04\x85\x90\xd1\x4c\x00\x50\xe8\xdb\x80\x04\x00"},
         {0x446478,36,"\xa0\x51\x8b\x64\x00\x84\xc0\x74\x1b\x6a\x00\x68\xb8\xd5\x4c\x00\x6a\x07\x6a\x05\xe8\x5f\x57\xff\xff\x6a\x20\x6a\x01\x6a\x07\xe8\x14\x55\xff\xff"}}
    };
    if(i>=sizeof(p)/sizeof(p[0]))return 0;
    const ScSaveAnchor lock={p[i].lock,22,"\x8b\x44\x24\x04\x85\xc0\x74\x0e\x8b\x48\x28\x83\xc9\x01\x89\x48\x28\x8b\x00\xc2\x04\x00"};
    const ScSaveAnchor unlock={p[i].unlock,7,"\x8b\x44\x24\x04\xc2\x08\x00"};
    const ScSaveAnchor *anchors[]={&p[i].name,&p[i].flag,&p[i].atlas,&lock,&unlock};
    for(unsigned j=0;j<sizeof(anchors)/sizeof(anchors[0]);j++){
        const ScSaveAnchor *a=anchors[j];
        const unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
        if(!b)return 0;
        for(unsigned k=0;k<a->size;k++)if(b[k]!=(unsigned char)a->bytes[k])return 0;
    }
    save_native_names=sc_game_range(base,size,p[i].names-0x400000u,128);
    save_empty_flags=sc_game_range(base,size,p[i].flags-0x400000u,8);
    save_empty_name=sc_game_range(base,size,p[i].empty-0x400000u,4);
    save_empty_atlases=sc_game_range(base,size,p[i].atlases-0x400000u,8);
    if(!save_native_names||!save_empty_flags||!save_empty_name||!save_empty_atlases||
       !sc_save_memory(p[i].names,128,1)||!sc_save_memory(p[i].flags,8,1))return 0;
    save_empty_lock=(void*)(uintptr_t)p[i].lock;
    save_empty_unlock=(void*)(uintptr_t)p[i].unlock;
    save_delete_matrox=i==2u;
    save_empty_bpp[0]=save_empty_bpp[1]=0;
    if(!sc_save_capture_empty()){
        if(save_arrow_report)save_arrow_report("save_delete_empty_cache_failed",i,0,0,0);
        return 0;
    }
    const ScSaveAnchor *a=&p[i].sound;
    const unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
    unsigned match=b!=NULL;
    for(unsigned k=0;k<a->size&&match;k++)if(b[k]!=(unsigned char)a->bytes[k])match=0;
    if(match&&sc_game_range(base,size,p[i].sound_data-0x400000u,4)){
        save_delete_sound_enabled=sc_game_range(base,size,p[i].sound_flag-0x400000u,1);
        save_delete_sound_data=p[i].sound_data;
        save_delete_sound_prepare=(void*)(uintptr_t)p[i].sound_prepare;
        save_delete_sound_play=(void*)(uintptr_t)p[i].sound_play;
    }
    if(save_arrow_report)save_arrow_report("save_delete_empty_cached",i,save_empty_bpp[0],save_empty_bpp[1],0);
    return 1;
}
static void sc_save_install_arrows(unsigned char *base,DWORD size,unsigned i,ScPadReport report){
    static const ScSaveModelSite sites[]={
        {
            {0x42f64e,19u,"\x8b\x0d\x20\x35\x4c\x00\x6a\x01\x6a\x54\x6a\x08\x51\x52\xe8\xcf\x17\x00\x00"},
            {0x42e471,5u,"\xe8\x6a\x1b\x06\x00"},
            {0x42f2c3,11u,"\xa1\x84\x2e\x4c\x00\x50\xe8\xc2\xd4\x04\x00"},
            {0x42eacc,13u,"\x8b\x0c\xc5\x44\x2e\x4c\x00\x51\xe8\x27\x18\x05\x00"},
            {0x42c476,14u,"\x68\x4c\x8e\x4b\x00\x6a\x01\x6a\x02\xe8\x1c\x3a\x06\x00"},
            0x4c2e5c,0x4c2e58,0x4b8e4c,0x48fea0,0x48ffe0,0x484bf0,0x488420,0x484ce0,0x47ca50,0x47c790,0x48bb40,0x48bb80,0x47dc20,0x480300
        },{
            {0x42f7a7,19u,"\x8b\x0d\x50\x35\x4c\x00\x6a\x01\x6a\x54\x6a\x08\x51\x52\xe8\x36\x18\x00\x00"},
            {0x42e6cc,5u,"\xe8\xbf\x1b\x06\x00"},
            {0x42f41a,11u,"\xa1\x7c\x2e\x4c\x00\x50\xe8\x1b\xd6\x04\x00"},
            {0x42ec9c,12u,"\x8b\x88\x3c\x2e\x4c\x00\x51\xe8\x08\x19\x05\x00"},
            {0x42c6d1,14u,"\x68\x44\x8e\x4b\x00\x6a\x01\x6a\x02\xe8\x71\x3a\x06\x00"},
            0x4c2e54,0x4c2e50,0x4b8e44,0x490150,0x490290,0x484ea0,0x4886d0,0x484f90,0x47cd00,0x47ca40,0x48bdf0,0x48be30,0x47ded0,0x4805b0
        },{
            {0x44cd97,20u,"\x8b\x0d\x60\xd7\x4c\x00\x90\x6a\x01\x6a\x54\x6a\x08\x51\x52\xe8\xe5\x14\x00\x00"},
            {0x44bb48,5u,"\xe8\xa3\xdf\x04\x00"},
            {0x44c9fc,11u,"\xa1\xe0\xd0\x4c\x00\x50\xe8\x79\x11\x03\x00"},
            {0x44c1d1,13u,"\x8b\x8c\x0b\xa4\xd0\x4c\x00\x51\xe8\x12\x55\x03\x00"},
            {0x449baf,14u,"\x68\x4c\xa5\x4b\x00\x6a\x01\x6a\x02\xe8\xf3\xfd\x04\x00"},
            0x4cd0b8,0x4cd0b4,0x4ba54c,0x4999b0,0x499af0,0x486030,0x489860,0x486120,0x47de40,0x47db80,0x48b210,0x48b250,0x47f010,0x4816f0
        }
    };
    if(i>=sizeof(sites)/sizeof(sites[0])||!sc_status.editor_enabled||!sc_status.key||
       !sc_status.menu_width||!sc_status.menu_height)return;
    const ScSaveModelSite *s=sites+i;
    const ScSaveAnchor *anchors[]={&s->name,&s->finish,&s->release,&s->draw,&s->controls};
    const DWORD targets[]={(DWORD)(uintptr_t)sc_status.font,s->close,s->free,s->render,s->open};
    const uintptr_t replacements[]={(uintptr_t)&sc_save_name_draw,
        (uintptr_t)&sc_save_panel_stream_close,(uintptr_t)&sc_save_panel_release,(uintptr_t)&sc_save_draw_models};
    ScCarouselPlan plan={0};
    for(unsigned k=0;k<5u;k++){
        const ScSaveAnchor *a=anchors[k];
        unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
        if(!b)return;
        for(unsigned j=0;j<a->size;j++)if(b[j]!=(unsigned char)a->bytes[j])return;
        unsigned char *call=b+a->size-5u;
        uint32_t before=sc_carousel_read(call+1,4);
        if((DWORD)(uintptr_t)(call+5)+before!=targets[k])return;
        if(k<4u)plan.patch[plan.count++]=(ScCarouselPatch){
            (unsigned)(call+1-base),4u,before,(DWORD)replacements[k]-(DWORD)(uintptr_t)(call+5)};
    }
    const DWORD functions[]={s->open,s->close,s->find,s->read32,s->load,s->attach,
        s->free,s->translate,s->scale,s->transform,s->render};
    for(unsigned k=0;k<sizeof(functions)/sizeof(functions[0]);k++)
        if(!sc_game_range(base,size,functions[k]-0x400000u,1))return;
    const char *archive=sc_game_range(base,size,s->archive-0x400000u,13);
    const volatile DWORD *parent=sc_game_range(base,size,s->parent-0x400000u,4);
    const volatile DWORD *loaded=sc_game_range(base,size,s->loaded-0x400000u,4);
    if(!archive||!parent||!loaded)return;
    const char *expected=i==2u?"TITLEGEM.RWB":"TITLEGEO.RWB";
    for(unsigned k=0;k<13u;k++)if(archive[k]!=expected[k])return;
    save_models=(ScSaveModels){
        (void*)(uintptr_t)s->open,(void*)(uintptr_t)s->close,(void*)(uintptr_t)s->find,
        (void*)(uintptr_t)s->read32,(void*)(uintptr_t)s->load,
        (void*)(uintptr_t)s->attach,(void*)(uintptr_t)s->free,(void*)(uintptr_t)s->translate,
        (void*)(uintptr_t)s->scale,(void*)(uintptr_t)s->transform,(void*)(uintptr_t)s->render,archive,parent,loaded
    };
    save_name_font=sc_status.font;save_arrow_report=report;
    unsigned installed=sc_apply_carousel_plan(base,base,size,&plan);
    if(installed==1u||installed==3u){
        sc_status.save_arrow_mouse=sc_save_arrow_mouse;
        if(sc_status.guide_enabled&&sc_status.menu_width&&sc_status.menu_height&&sc_status.mouse&&sc_save_delete_api()&&
           sc_save_refresh_bind(base,size,i)){
            sc_status.save_panel_key=sc_save_delete_key;
            save_delete_enabled=1;
        }
        if(report)report(save_delete_enabled?"save_delete_installed":"save_delete_unavailable",i,0,0,0);
        if(report)report("save_native_arrows_installed",i,installed,0,0);
        sc_save_vk_install(base,size,i,report);
    }
}
static void sc_save_menu_bind(const volatile DWORD *submenu,ScPadReport report){
    if(save_menu_checked||!submenu)return;
    save_menu_checked=1;
    unsigned char *base=(unsigned char*)GetModuleHandleW(NULL);
    if((uintptr_t)base!=0x400000u)return;
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)return;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    if(size<4096||size>32u*1024u*1024u)return;
    wchar_t override[4]={0};
    if(GetEnvironmentVariableW(L"SCORCHED_SAVE_CAROUSEL",override,4)==1u&&override[0]==L'0')return;
    for(unsigned i=0;i<sizeof(sc_save_menu_profiles)/sizeof(sc_save_menu_profiles[0]);i++){
        const ScSaveMenuProfile *p=sc_save_menu_profiles+i;
        if((uintptr_t)submenu!=p->submenu)continue;
        unsigned matched=1;
        for(unsigned j=0;j<3u;j++){
            const ScSaveAnchor *a=p->anchor+j;
            const unsigned char *b=sc_game_range(base,size,a->address-0x400000u,a->size);
            if(!b){matched=0;break;}
            for(unsigned k=0;k<a->size;k++)if(b[k]!=(unsigned char)a->bytes[k]){
                matched=0;break;
            }
        }
        if(!matched)continue;
        const volatile DWORD *e=sc_game_range(base,size,p->edit-0x400000u,4);
        const volatile DWORD *s=sc_game_range(base,size,p->slot-0x400000u,4);
        const volatile DWORD *r=sc_game_range(base,size,p->submenu+8u-0x400000u,4);
        const volatile DWORD *o=sc_game_range(base,size,p->submenu-12u-0x400000u,4);
        const volatile DWORD *c=sc_game_range(base,size,p->submenu-4u-0x400000u,4);
        if(!e||!s||!r||!o||!c)continue;
        save_edit=e;save_slot=s;save_rotation=r;save_open=o;save_close=c;save_submenu=submenu;
        sc_save_install_arrows(base,size,i,report);
        if(report)report("save_carousel_bound",i,0,0,0);
        return;
    }
    if(report)report("save_carousel_unavailable",0,0,0,0);
}
static unsigned sc_save_menu_context(ScPadReport report){
    unsigned active=context_menu()&&engine_state&&engine_submenu&&
        *engine_state==0u&&*engine_submenu==1u;
    if(active)sc_save_menu_bind(engine_submenu,report);
    active=active&&save_edit&&save_slot&&save_rotation&&save_open&&save_close;
    if(active!=save_menu_active){
        save_menu_active=active;
        save_nav=(ScSaveNav){0};
        save_menu_last_slot=8u;
        if(report)report(active?"save_carousel_enter":"save_carousel_leave",0,0,0,0);
    }
    if(active&&*save_slot<8u&&*save_slot!=save_menu_last_slot){
        save_menu_last_slot=*save_slot;
        if(report&&save_menu_reports<128u){
            ++save_menu_reports;
            report("save_carousel_slot",save_menu_last_slot,*save_rotation,0,0);
        }
    }
    return active;
}
static unsigned sc_save_menu_ready(void){
    /* Native keyboard handler refuses transitions, ongoing animation and
     * name entry. Its signed countdown can continue below zero when idle,
     * so the same signed <= 0 condition is required here. */
    return *save_edit==0u&&*save_slot<8u&&(int32_t)*save_rotation<=0&&
        *save_open<=0x7fffffffu&&*save_close==0u;
}

static ScLayoutState layout;
static HWND layout_window;
static unsigned layout_owner,weapon_index=SC_LAYOUT_WEAPON_COUNT;
static ScLegacyJoy last_native_value;
static ScPadReport binding_report;
static unsigned binding_attempted,binding_installed,binding_live,binding_seen_count,binding_late,binding_seen_caps,binding_seen_poll;
static void note(ScPadReport report,const char *kind,unsigned id,ScPadEdges e){
    if(report)report(kind,id,e.held,e.pressed,e.released);
}
#ifndef SCORCHED_NO_PHYSICS_PROBE
/* Opt-in 3dfx 1.06 physics trace. Read only; no native timer, engine,
 * rendering or input patches. The three independent code anchors identify
 * the delta, player table and current player before any game data is read.
 * A fourth anchor confirms the input gate and per-player command fields.
 * Unknown/relocated layouts fail closed. */
typedef struct {
    DWORD delta,count,index,table,mode,gate;
    DWORD timer_site,loop_site,player_site,input_site,write_site;
} ScPhysicsProfile;
static const ScPhysicsProfile sc_phys_profiles[]={
    {0x1562e8,0x17bc18,0x17bc6c,0x12dc40,0x12db6c,0x13bc70,
     0x329aa,0x10b63,0xfa57,0xdc90,0xdd0a},
    {0x156314,0x17bc48,0x17bc9c,0x12dc70,0x12db9c,0x13bca0,
     0x32c2a,0x10cb6,0xfb87,0xddb0,0xde2a}
};
static const ScPhysicsProfile *sc_phys_profile;
static unsigned sc_phys_checked,sc_phys_enabled,sc_phys_active,sc_phys_sequence;
static DWORD sc_phys_last,sc_phys_start;
static int sc_phys_read(DWORD address,void *out,SIZE_T length){
    SIZE_T got=0;
    return address&&ReadProcessMemory(GetCurrentProcess(),(const void*)(uintptr_t)address,
                                      out,length,&got)&&got==length;
}
static const ScPhysicsProfile *sc_phys_bind(void){
    if((uintptr_t)GetModuleHandleW(NULL)!=0x400000u)return NULL;
    const DWORD image=0x400000u;
    /* Read anchor bytes through the checked self-process API, including on
     * an unknown executable. Never dereference a guessed game address. */
    for(unsigned i=0;i<sizeof(sc_phys_profiles)/sizeof(sc_phys_profiles[0]);i++){
        const ScPhysicsProfile *p=&sc_phys_profiles[i];
        unsigned char timer[30],loop[40],player[48],input[57],write[20];
        if(!sc_phys_read(image+p->timer_site,timer,sizeof(timer))||
           !sc_phys_read(image+p->loop_site,loop,sizeof(loop))||
           !sc_phys_read(image+p->player_site,player,sizeof(player))||
           !sc_phys_read(image+p->input_site,input,sizeof(input))||
           !sc_phys_read(image+p->write_site,write,sizeof(write)))continue;
        if(memcmp(timer,"\xd8\x35",2)||memcmp(timer+6,"\xd9\x1d",2)||
           memcmp(timer+12,"\xb8\x00\x00\x00\x41\x39\x05",7)||
           memcmp(timer+23,"\x7e\x05\xa3",3)||
           sc_game_u32(timer+8)!=image+p->delta||
           sc_game_u32(timer+19)!=image+p->delta||
           sc_game_u32(timer+26)!=image+p->delta)continue;
        if(memcmp(loop,"\x33\xf6\x39\x35",4)||memcmp(loop+8,"\x7e\x1e\xbf",3)||
           memcmp(loop+15,"\x8d\x47\x9c\x81\xc7\x60\x01\x00\x00\x50\x46\xff\x97\xa0\xfe\xff\xff\x3b\x35",19)||
           memcmp(loop+38,"\x7c\xe7",2)||
           sc_game_u32(loop+4)!=image+p->count||
           sc_game_u32(loop+11)!=image+p->table+0x64||
           sc_game_u32(loop+34)!=image+p->count)continue;
        if(player[0]!=0xa1||memcmp(player+5,"\x89\x1d",2)||
           memcmp(player+11,"\x8d\x14\x80\x8d\x04\x50\xc1\xe0\x05\x05",10)||
           memcmp(player+37,"\xbe\x62\x00\x00\x00\x8b\x68\x18\xd9\x45\x38",11)||
           sc_game_u32(player+1)!=image+p->index||
           sc_game_u32(player+21)!=image+p->table)continue;
        if(memcmp(input,"\x56\x57\x8b\x74\x24\x14\x8d\x3c\xb6\x8d\x3c\x7e\xc1\xe7\x05\x8b\x87",17)||
           sc_game_u32(input+17)!=image+p->table+0x7c||
           memcmp(input+38,"\x83\xbf",2)||sc_game_u32(input+40)!=image+p->table+0x104||
           memcmp(input+47,"\x80\x3d",2)||sc_game_u32(input+49)!=image+p->gate||
           memcmp(write,"\x8b\x44\x24\x0c\x8b\x4c\x24\x10\x89\x87",10)||
           sc_game_u32(write+10)!=image+p->table+0x94||
           memcmp(write+14,"\x89\x8f",2)||sc_game_u32(write+16)!=image+p->table+0x8c)continue;
        return p;
    }
    return NULL;
}
static void sc_physics_probe(ScPadReport report){
    if(!report)return;
    if(!sc_phys_checked){
        wchar_t trial[4]={0},log[4]={0};
        sc_phys_checked=1;
        sc_phys_enabled=GetEnvironmentVariableW(L"SCORCHED_PHYSICS_PROBE",trial,4)==1u&&trial[0]==L'1'&&
                        GetEnvironmentVariableW(L"SCORCHED_FIX_LOG",log,4)==1u&&log[0]==L'1';
        if(sc_phys_enabled){
            sc_phys_profile=sc_phys_bind();
            report(sc_phys_profile?"physics_probe_bound":"physics_probe_unsupported",0,
                   sc_phys_profile?sc_phys_profile->delta:0,0,0);
        }
    }
    if(!sc_phys_enabled||!sc_phys_profile)return;
    if(sc_pad_session_visual_phase()!=2u){
        if(sc_phys_active)report("physics_probe_mission_end",sc_phys_sequence,0,0,0);
        sc_phys_active=0;return;
    }
    DWORD now=GetTickCount();
    if(sc_phys_active&&(DWORD)(now-sc_phys_last)<100u)return;
    if(!sc_phys_active){
        sc_phys_active=1;sc_phys_start=now;
        report("physics_probe_mission_begin",sc_phys_sequence,0,0,0);
    }
    sc_phys_last=now;
    const ScPhysicsProfile *p=sc_phys_profile;
    const DWORD image=0x400000u;
    DWORD count=0,index=0,delta=0,mode=0;
    unsigned char gate=0;
    if(!sc_phys_read(image+p->count,&count,4)||!sc_phys_read(image+p->index,&index,4)||
       !sc_phys_read(image+p->delta,&delta,4)||!sc_phys_read(image+p->mode,&mode,4)||
       !sc_phys_read(image+p->gate,&gate,1)||count==0||count>32u||index>=count){
        report("physics_probe_no_player",++sc_phys_sequence,count,index,0);return;
    }
    DWORD record[0x108/4]={0},matrix[0x3c/4]={0};
    if(!sc_phys_read(image+p->table+index*0x160u,record,sizeof(record))){
        report("physics_probe_record_unreadable",++sc_phys_sequence,index,0,0);return;
    }
    unsigned matrix_ok=sc_phys_read(record[0x18/4],matrix,sizeof(matrix));
    DWORD callback=record[0x64/4];
    /* Floats are losslessly reported as IEEE-754 hex, not rounded.
     * Raw native fields remain offset-labelled until their semantics are
     * established experimentally. One log line per 100ms at most. */
    char kind[768];
    int written=snprintf(kind,sizeof(kind),
        "physics_sample ms=%u poll=%u joy=%u,%u,%08x mode=%u index=%u "
        "dt=%08x callback=%08x state7c=%u state80=%u gate104=%u global_gate=%u "
        "r70=%08x r84=%08x r88=%08x r8c=%08x r90=%08x r94=%08x r98=%08x "
        "matrix=%u pos=%08x,%08x,%08x basis=%08x,%08x,%08x,%08x,%08x,%08x",
        (unsigned)(now-sc_phys_start),native_polls,last_native_value.x,last_native_value.y,last_native_value.buttons,
        (unsigned)mode,(unsigned)index,(unsigned)delta,
        (unsigned)(callback>=image?callback-image:callback),
        (unsigned)record[0x7c/4],(unsigned)record[0x80/4],
        (unsigned)record[0x104/4],(unsigned)gate,
        (unsigned)record[0x70/4],(unsigned)record[0x84/4],(unsigned)record[0x88/4],
        (unsigned)record[0x8c/4],(unsigned)record[0x90/4],(unsigned)record[0x94/4],
        (unsigned)record[0x98/4],matrix_ok,
        (unsigned)matrix[0x30/4],(unsigned)matrix[0x34/4],(unsigned)matrix[0x38/4],
        (unsigned)matrix[0],(unsigned)matrix[1],(unsigned)matrix[2],
        (unsigned)matrix[8],(unsigned)matrix[9],(unsigned)matrix[10]);
    if(written>0&&(unsigned)written<sizeof(kind))
        report(kind,++sc_phys_sequence,pad.id,pad.state.held,last_focus);
}

/* Opt-in cadence experiment for the *normal* mission update dispatch.
 * The native timer and absolute game clock still run each render iteration.
 * Only the phase-2 call to the world updater is coalesced. The previous
 * elapsed time is included in the next update, and the renderer sees the
 * real per-frame delta again afterwards. No global clock rewrite. */
typedef struct {
    DWORD dispatch,callee,pause_site,pause,clock,phase,demo,record;
} ScCadenceProfile;
static const ScCadenceProfile sc_cadence_profiles[]={
    {0x35f71,0xfa00,0xfc52,0x13bc70,0x17bc30,0x137e80,0x128d34,0x13bc90},
    {0x36201,0xfb30,0xfd82,0x13bca0,0x17bc60,0x137eb0,0x128d64,0x13bcc0}
};
typedef void (WINAPI *ScWorldUpdate)(DWORD);
static ScWorldUpdate sc_cadence_original;
static const ScCadenceProfile *sc_cadence_profile;
static volatile float *sc_cadence_delta;
static unsigned sc_cadence_checked,sc_cadence_installed;
static unsigned sc_cadence_calls,sc_cadence_skips,sc_cadence_merges,sc_cadence_bypasses;
static float sc_cadence_pending,sc_cadence_max;
static double sc_cadence_previous_clock;
static unsigned sc_cadence_clock_valid;
static DWORD sc_cadence_last_report;
/* Keep the verified ~45 FPS native path unchanged. At 60 FPS the two
 * successive ~0.20 normalized ticks yield one ~0.40 world update.
 * No tick-rate target is enforced on slow systems; only short steps are
 * combined. Returns zero to defer, one to run, two to bypass. */
static unsigned sc_cadence_step(float delta,int eligible,float *pending,float *step){
    *step=delta;
    if(!eligible||!(delta>0.0f&&delta<=8.0f)){
        *pending=0.0f;return 2;
    }
    float total=delta+*pending;
    if(total<0.25f){*pending=total;return 0;}
    *pending=0.0f;
    if(total>8.0f)return 2;
    *step=total;return 1;
}
static void WINAPI sc_cadence_update(DWORD arg){
    const DWORD image=0x400000u;
    const ScCadenceProfile *p=sc_cadence_profile;
    volatile double *clock=(volatile double*)(uintptr_t)(image+p->clock);
    float delta=*sc_cadence_delta,step;
    double now=*clock;
    int eligible=arg==1u&&*(const volatile DWORD*)(uintptr_t)(image+p->phase)==2u&&
        !*(const volatile unsigned char*)(uintptr_t)(image+p->pause)&&
        !*(const volatile DWORD*)(uintptr_t)(image+p->demo)&&
        !*(const volatile DWORD*)(uintptr_t)(image+p->record);
    /* Detect clock rewinds, level resets, and unobserved native updates.
     * A pending fraction is never carried across an unrelated world. */
    if(sc_cadence_clock_valid){
        double jump=now-sc_cadence_previous_clock-(double)delta;
        if(!(jump>=-0.01&&jump<=0.01))sc_cadence_pending=0.0f;
    }
    sc_cadence_calls++;
    unsigned action=sc_cadence_step(delta,eligible,&sc_cadence_pending,&step);
    if(!action)sc_cadence_skips++;
    else if(action==2u){
        sc_cadence_bypasses++;
        sc_cadence_original(arg);
    }else{
        if(step!=delta){
            sc_cadence_merges++;
            *sc_cadence_delta=step;
            sc_cadence_original(arg);
            *sc_cadence_delta=delta;
        }else sc_cadence_original(arg);
        if(step>sc_cadence_max)sc_cadence_max=step;
    }
    sc_cadence_previous_clock=*clock;
    sc_cadence_clock_valid=eligible;
}
static int sc_cadence_qualify(const ScPhysicsProfile *phys){
    if(!phys)return 0;
    const DWORD image=0x400000u;
    unsigned idx=(unsigned)(phys-sc_phys_profiles);
    if(idx>=sizeof(sc_cadence_profiles)/sizeof(sc_cadence_profiles[0]))return 0;
    const ScCadenceProfile *p=&sc_cadence_profiles[idx];
    unsigned char dispatch[55],callee[12],pause[8],table[4];
    /* The complete dispatch sequence proves that the native clock has
     * already advanced, case 2 selects this exact call, and it is stdcall. */
    if(!sc_phys_read(image+p->dispatch-42,dispatch,sizeof(dispatch))||
       !sc_phys_read(image+p->callee,callee,sizeof(callee))||
       !sc_phys_read(image+p->pause_site,pause,sizeof(pause)))return 0;
    if(memcmp(dispatch,"\xd9\x05",2)||sc_game_u32(dispatch+2)!=image+phys->delta||
       memcmp(dispatch+6,"\xdc\x05",2)||sc_game_u32(dispatch+8)!=image+p->clock||
       dispatch[12]!=0xa1||sc_game_u32(dispatch+13)!=image+p->phase||
       memcmp(dispatch+17,"\x83\xf8\x04\x77\x24\xdd\x1d",7)||
       sc_game_u32(dispatch+24)!=image+p->clock||
       memcmp(dispatch+28,"\xff\x24\x85",3)||
       !sc_phys_read(sc_game_u32(dispatch+31)+8u,table,sizeof(table))||
       sc_game_u32(table)!=image+p->dispatch-2u||
       memcmp(dispatch+40,"\x6a\x01\xe8",3)||
       sc_game_u32(dispatch+43)!=(DWORD)(p->callee-p->dispatch-5u)||
       dispatch[47]!=0xc3||
       memcmp(callee,"\x81\xec\x0c\x04\x00\x00\x53\x56\x57\x33\xdb\x55",12)||
       memcmp(pause,"\x38\x1d",2)||sc_game_u32(pause+2)!=image+p->pause||
       memcmp(pause+6,"\x0f\x84",2))return 0;
    return 1;
}
static unsigned sc_cadence_install(const ScPhysicsProfile *phys){
    if(!sc_cadence_qualify(phys))return 0;
    const DWORD image=0x400000u;
    const ScCadenceProfile *p=&sc_cadence_profiles[phys-sc_phys_profiles];
    /* Reuse the game's verified-image code-edit transaction: replace only
     * the 4-byte displacement of the CALL, not its opcode or callee. */
    unsigned char *site=(unsigned char*)(uintptr_t)(image+p->dispatch+1u);
    ScCarouselPlan plan={0};
    plan.count=1;
    plan.patch[0].length=4;
    plan.patch[0].before=p->callee-p->dispatch-5u;
    plan.patch[0].after=(DWORD)((uintptr_t)sc_cadence_update-(image+p->dispatch+5u));
    sc_cadence_profile=p;
    sc_cadence_delta=(volatile float*)(uintptr_t)(image+phys->delta);
    sc_cadence_original=(ScWorldUpdate)(uintptr_t)(image+p->callee);
    return sc_apply_carousel_plan((unsigned char*)(uintptr_t)image,site,4,&plan);
}
static void sc_cadence_outer(ScPadReport report){
    if(!sc_cadence_checked){
        wchar_t trial[4]={0};
        sc_cadence_checked=1;
        if(GetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",trial,4)==1u&&trial[0]==L'1'){
            unsigned result=sc_cadence_install(sc_phys_bind());
            sc_cadence_installed=result==1u||result==3u;
            if(report)report(sc_cadence_installed?"physics_cadence_installed":"physics_cadence_unsupported",
                             result,0,0,0);
        }
    }
    if(!sc_cadence_installed)return;
    if(sc_pad_session_visual_phase()!=2u){
        sc_cadence_pending=0.0f;sc_cadence_clock_valid=0;
    }
    DWORD now=GetTickCount();
    if(report&&sc_cadence_calls&&(DWORD)(now-sc_cadence_last_report)>=1000u){
        char kind[192];
        DWORD maxbits;
        memcpy(&maxbits,&sc_cadence_max,4);
        int n=snprintf(kind,sizeof(kind),"physics_cadence calls=%u skipped=%u merged=%u bypassed=%u max_dt=%08x",
                       sc_cadence_calls,sc_cadence_skips,sc_cadence_merges,sc_cadence_bypasses,(unsigned)maxbits);
        if(n>0&&(unsigned)n<sizeof(kind))report(kind,0,0,0,0);
        sc_cadence_calls=sc_cadence_skips=sc_cadence_merges=sc_cadence_bypasses=0;
        sc_cadence_max=0.0f;sc_cadence_last_report=now;
    }
}


static volatile unsigned sc_motion_zero_steps __asm__("sc_motion_zero_steps") __attribute__((used));
#include "scorched_motion_runtime.h"

/* The validated ground fix promotes one substep to two. Short positive
 * deltas can also truncate to zero, skipping the whole integration loop.
 * The motion trial includes those frames. Compare binary32 bits as
 * unsigned integers to accept only positive normal deltas below 0.12
 * without disturbing the native x87 state. The original loop divides
 * and restores its own delta. All other converter calls stay unchanged. */
#define SC_GROUND_SHORT(delta) \
    "je 2f\n\t" \
    "ja 1f\n\t" \
    "cmpl $0x00800000, " delta "\n\t" \
    "jb 1f\n\t" \
    "cmpl $0x3df5c28f, " delta "\n\t" \
    "ja 1f\n\t" \
    "2: "
#define SC_GROUND_COUNT_ZERO \
    "testl %eax, %eax\n\t" \
    "jne 3f\n\t" \
    "incl sc_motion_zero_steps\n\t" \
    "3: "
#define SC_GROUND_THUNK(name,converter,phase,pause,demo,record,check,count) \
    __attribute__((naked,noinline)) static void name(void){ \
        __asm__ volatile( \
            "movl $" converter ", %eax\n\t" \
            "call *%eax\n\t" \
            "testl %edx, %edx\n\t" \
            "jne 1f\n\t" \
            "cmpl $1, %eax\n\t" \
            check \
            "cmpl $2, " phase "\n\t" \
            "jne 1f\n\t" \
            "cmpb $0, " pause "\n\t" \
            "jne 1f\n\t" \
            "cmpl $0, " demo "\n\t" \
            "jne 1f\n\t" \
            "cmpl $0, " record "\n\t" \
            "jne 1f\n\t" \
            count \
            "movl $2, %eax\n\t" \
            "1: ret\n\t"); \
    }
#define SC_GROUND_VARIANTS(lang,converter,phase,pause,demo,record,delta) \
    SC_GROUND_THUNK(sc_ground_steps_##lang,converter,phase,pause,demo,record,"jne 1f\n\t","") \
    SC_GROUND_THUNK(sc_ground_short_##lang,converter,phase,pause,demo,record,SC_GROUND_SHORT(delta),SC_GROUND_COUNT_ZERO)
SC_GROUND_VARIANTS(en,"0x4a4408","0x537e80","0x53bc70","0x528d34","0x53bc90","0x5562e8")
SC_GROUND_VARIANTS(fr,"0x4a46b8","0x537eb0","0x53bca0","0x528d64","0x53bcc0","0x556314")
#undef SC_GROUND_VARIANTS
#undef SC_GROUND_THUNK
#undef SC_GROUND_COUNT_ZERO
#undef SC_GROUND_SHORT

typedef struct {
    DWORD call,restore,converter;
    void (*thunk)(void),(*short_thunk)(void);
} ScGroundProfile;
static const ScGroundProfile sc_ground_profiles[]={
    {0x44e161,0x44ee22,0x4a4408,sc_ground_steps_en,sc_ground_short_en},
    {0x44e421,0x44f0e2,0x4a46b8,sc_ground_steps_fr,sc_ground_short_fr}
};
static unsigned sc_ground_install(const ScPhysicsProfile *phys){
    if(!phys)return 0;
    unsigned idx=(unsigned)(phys-sc_phys_profiles);
    if(idx>=sizeof(sc_ground_profiles)/sizeof(sc_ground_profiles[0]))return 0;
    const ScGroundProfile *p=&sc_ground_profiles[idx];
    const ScCadenceProfile *c=&sc_cadence_profiles[idx];
    const DWORD image=0x400000u,delta=image+phys->delta;
    unsigned char enter[63],leave[23],helper[39],constant[4],phase[8],pause[8];
    DWORD flag;
    if(!sc_phys_read(p->call-34u,enter,sizeof(enter))||
       !sc_phys_read(p->restore,leave,sizeof(leave))||
       !sc_phys_read(p->converter,helper,sizeof(helper))||
       !sc_phys_read(0x4b4ed4u,constant,sizeof(constant))||
       !sc_phys_read(image+c->dispatch-30u,phase,sizeof(phase))||
       !sc_phys_read(image+c->pause_site,pause,sizeof(pause))||
       !sc_phys_read(image+c->demo,&flag,sizeof(flag))||
       !sc_phys_read(image+c->record,&flag,sizeof(flag)))return 0;
    /* Confirm the input delta, factor, conversion target, count store,
     * divide and restore, native converter ABI, phase and pause guards. */
    if(memcmp(enter,"\xd9\x05",2)||sc_game_u32(enter+2)!=delta||
       memcmp(enter+6,"\xd8\x0d",2)||sc_game_u32(enter+8)!=0x4b4ed4u||
       sc_game_u32(constant)!=0x41055555u||
       memcmp(enter+12,"\x89\x5a\x04\x33\xdb\x8b\x49\x08\x89\x5c\x24\x5c\x89\x4a\x08\x89\x9c\x24\x90\x00\x00\x00\xe8",23)||
       sc_game_u32(enter+35)!=(DWORD)(p->converter-p->call-5u)||
       memcmp(enter+39,"\x89\x44\x24\x40\x3b\xc3\x7e\x10\xd9\x05",10)||
       sc_game_u32(enter+49)!=delta||
       memcmp(enter+53,"\xda\x74\x24\x40\xd9\x1d",6)||sc_game_u32(enter+59)!=delta||
       memcmp(leave,"\x83\x7c\x24\x40\x00\x7e\x10\xdb\x44\x24\x40\xd8\x0d",13)||
       sc_game_u32(leave+13)!=delta||memcmp(leave+17,"\xd9\x1d",2)||sc_game_u32(leave+19)!=delta||
       memcmp(helper,"\x55\x8b\xec\x83\xc4\xf4\x9b\xd9\x7d\xfe\x9b\x66\x8b\x45\xfe\x80\xcc\x0c\x66\x89\x45\xfc\xd9\x6d\xfc\xdf\x7d\xf4\xd9\x6d\xfe\x8b\x45\xf4\x8b\x55\xf8\xc9\xc3",39)||
       phase[0]!=0xa1||sc_game_u32(phase+1)!=image+c->phase||memcmp(phase+5,"\x83\xf8\x04",3)||
       memcmp(pause,"\x38\x1d",2)||sc_game_u32(pause+2)!=image+c->pause||
       memcmp(pause+6,"\x0f\x84",2))return 0;
    ScCarouselPlan plan={0};
    plan.count=1;
    plan.patch[0].length=4;
    plan.patch[0].before=sc_game_u32(enter+35);
    void (*thunk)(void)=sc_motion_trial?p->short_thunk:p->thunk;
    plan.patch[0].after=(DWORD)((uintptr_t)thunk-(p->call+5u));
    return sc_apply_carousel_plan((unsigned char*)(uintptr_t)image,
        (unsigned char*)(uintptr_t)(p->call+1u),4,&plan);
}
/* Keep the old world-dispatch coalescer available only as an explicit
 * diagnostic. Never combine it with the validated default substep fix. */
typedef enum {SC_GROUND_DISABLED,SC_GROUND_DEFAULT,SC_GROUND_CADENCE} ScGroundPolicy;
static ScGroundPolicy sc_ground_policy(void){
    wchar_t trial[4]={0},cadence[4]={0};
    if(GetEnvironmentVariableW(L"SCORCHED_GROUND_SUBSTEPS",trial,4)==1u&&trial[0]==L'0')
        return SC_GROUND_DISABLED;
    if(GetEnvironmentVariableW(L"SCORCHED_PHYSICS_CADENCE",cadence,4)==1u&&cadence[0]==L'1')
        return SC_GROUND_CADENCE;
    return SC_GROUND_DEFAULT;
}
static unsigned sc_ground_checked;
static void sc_ground_outer(ScPadReport report){
    if(sc_ground_checked)return;
    sc_ground_checked=1;
    ScGroundPolicy policy=sc_ground_policy();
    if(policy==SC_GROUND_DISABLED){
        if(report)report("ground_substeps_disabled",0,0,0,0);
        return;
    }
    if(policy==SC_GROUND_CADENCE){
        if(report)report("ground_substeps_conflict",0,0,0,0);
        return;
    }
    unsigned result=sc_ground_install(sc_phys_bind());
    if(report)report(result==1u||result==3u?"ground_substeps_installed":"ground_substeps_unsupported",
                     result,0,0,0);
}


/* Only the two native save-thumbnail resize callers, never the generic
 * scaler or save serializer. Qualify both complete callsites first. */
typedef DWORD (WINAPI *ScThumbnailResize)(DWORD,DWORD);
typedef int (__cdecl *ScThumbnailCapture)(uint16_t*);
typedef struct {
    DWORD menu,direct,resize,screen;
    const char *menu_sig,*direct_sig,*resize_sig;
} ScThumbnailProfile;
static const ScThumbnailProfile sc_thumbnail_profiles[]={
    {0x426f60,0x4325d6,0x430ae0,0x52c158,
     "\x85\xc0\x74\x0d\x8b\x0d\x30\x2f\x4c\x00\x51\x50\xe8\x7b\x9b\x00\x00\xe8\xc6\x36\x04\x00\xc6\x05\x90",
     "\x2f\x4c\x00\x33\xdb\x50\x55\xbd\xa8\x2e\x4c\x00\xe8\x05\xe5\xff\xff\x6a\x01\x53\xe8\xdd\xea\xff\xff",
     "\x83\xec\x30\x83\x7c\x24\x34\x00\x53\x56\x57\x55\x0f\x84\x24\x03\x00\x00\x83\x7c\x24\x48\x00\x0f\x84\x19\x03\x00\x00\x8b\x44\x24"},
    {0x4270b0,0x432856,0x430cb0,0x52c188,
     "\x85\xc0\x74\x0d\x8b\x0d\x30\x2f\x4c\x00\x51\x50\xe8\xfb\x9b\x00\x00\xe8\x26\x38\x04\x00\xc6\x05\x90",
     "\x2f\x4c\x00\x33\xdb\x50\x55\xbd\xa0\x2e\x4c\x00\xe8\x55\xe4\xff\xff\x6a\x01\x53\xe8\x1d\xea\xff\xff",
     "\x83\xec\x30\x83\x7c\x24\x34\x00\x53\x56\x57\x55\x0f\x84\x1a\x03\x00\x00\x83\x7c\x24\x48\x00\x0f\x84\x0f\x03\x00\x00\x8b\x44\x24"}
};
static ScThumbnailResize sc_thumbnail_original;
static ScThumbnailCapture sc_thumbnail_capture;
static ScPadReport sc_thumbnail_report;
static DWORD sc_thumbnail_screen;
static void sc_thumbnail_note(const char *event,DWORD a,DWORD b,DWORD c){
    if(sc_thumbnail_report)sc_thumbnail_report(event,a,b,c,0);
}
static DWORD WINAPI sc_thumbnail_resize(DWORD src,DWORD dst){
    DWORD result=sc_thumbnail_original(src,dst);
    DWORD source=0,expected=0,hdr[5];
    if(result!=1u||!sc_phys_read(sc_thumbnail_screen,&source,4)||source!=src||
       !sc_phys_read(0x4c2f30u,&expected,4)||expected!=dst||
       !sc_phys_read(dst,hdr,sizeof(hdr))||hdr[1]!=64u||hdr[2]!=64u||
       hdr[3]!=16u||hdr[4]!=128u){
        sc_thumbnail_note("save_thumbnail_unqualified",result,src==source,dst==expected);
        return result;
    }
    uint16_t pixels[4096];
    if(!sc_phys_read(hdr[0],pixels,sizeof(pixels))){
        sc_thumbnail_note("save_thumbnail_read_failed",0,0,0);
        return result;
    }
    for(unsigned i=0;i<4096;i++)if(pixels[i]!=0x0821u){
        sc_thumbnail_note("save_thumbnail_native_preserved",pixels[0],pixels[i],i);
        return result;
    }
    if(!sc_thumbnail_capture(pixels)){
        sc_thumbnail_note("save_thumbnail_unavailable",0,0,0);
        return result;
    }
    /* No change to native allocation, pitch, or save format. A readback
     * is attempted only for the specific uniform thumbnail observed. */
    MEMORY_BASIC_INFORMATION m;
    uintptr_t address=(uintptr_t)hdr[0];
    if(VirtualQuery((void*)address,&m,sizeof(m))!=sizeof(m)||m.State!=MEM_COMMIT||
       (m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY)||
       address-(uintptr_t)m.BaseAddress>m.RegionSize||
       m.RegionSize-(address-(uintptr_t)m.BaseAddress)<sizeof(pixels)){
        sc_thumbnail_note("save_thumbnail_write_unqualified",0,0,0);
        return result;
    }
    memcpy((void*)address,pixels,sizeof(pixels));
    sc_thumbnail_note("save_thumbnail_recovered",64,64,16);
    return result;
}
/* The native 16-bit V2 loader writes RGB565 words directly into the
 * menu atlas (TEXU->pixelmap) used with ARGB1555 in Glide. Qualify the
 * caller, loader, raw 16-bit branch, and blit for both 1.06 variants.
 * Only convert the display copy, never the serialized 64x64 image. */
typedef DWORD (WINAPI *ScPreviewLoad)(int,int);
typedef void (WINAPI *ScPreviewBlit)(DWORD,DWORD,int,int,int,int,int,int,int);
typedef struct {
    DWORD load,blit,raw_branch,sites[4];
    const char *load_sig,*blit_sig,*raw_sig,*site_sig[4];
} ScPreviewProfile;
static const ScPreviewProfile sc_preview_profiles[]={
    {0x4310c0,0x430fd0,0x431303,{0x42a07f,0x42c3d9,0x4325de,0x431c4b},
     "\x8b\x44\x24\x04\x83\xec\x64\x83\x7c\x24\x68\x00\x53\x56\x57\x55\x7d\x0a\xf7\xd8\x50\x68\xec\x8e",
     "\x83\xec\x20\x56\x57\x8b\x74\x24\x2c\x85\xf6\x0f\x84\xce\x00\x00\x00\x8b\x7c\x24\x30\x85\xff\x0f",
     "\xe8\x58\x3a\x00\x00\x89\x44\x24\x24\x8d\x46\x40\x3b\xf0\x7d\x60\x8b\x44\x24\x2c\x8b\x4c\x24\x24",
     {"\x6a\x01\x56\xe8\x3c\x70\x00\x00\x83\xf8\x01\x0f\x84\x03\x19\x00\x00\x8b",
      "\x6a\x01\x53\xe8\xe2\x4c\x00\x00\x83\xf8\x01\x75\x09\xc6\x83\x28\x2f\x4c",
      "\x6a\x01\x53\xe8\xdd\xea\xff\xff\x83\xf8\x01\x75\x09\xc6\x83\x28\x2f\x4c",
      "\xe8\x0c\x71\x05\x00\x50\xa1\x30\x2f\x4c\x00\x50\xe8\x80\xf3\xff\xff\x83\xbc\x24\x64\x04\x00\x00\x00"}},
    {0x431280,0x431190,0x431574,{0x42a2df,0x42c634,0x43285e,0x431ecb},
     "\x8b\x44\x24\x04\x81\xec\x80\x04\x00\x00\x83\xbc\x24\x84\x04\x00\x00\x00\x53\x56\x57\x55\x7d\x0a",
     "\x83\xec\x20\x56\x57\x8b\x74\x24\x2c\x85\xf6\x0f\x84\xce\x00\x00\x00\x8b\x7c\x24\x30\x85\xff\x0f",
     "\xe8\x77\x3a\x00\x00\x89\x44\x24\x18\x8d\x46\x40\x3b\xf0\x7d\x66\x8b\x44\x24\x44\x8b\x4c\x24\x18",
     {"\x6a\x01\x55\xe8\x9c\x6f\x00\x00\x83\xf8\x01\x0f\x84\x02\x19\x00\x00\x8b",
      "\x6a\x01\x55\xe8\x47\x4c\x00\x00\x83\xf8\x01\x75\x09\xc6\x85\x28\x2f\x4c",
      "\x6a\x01\x53\xe8\x1d\xea\xff\xff\x83\xf8\x01\x75\x09\xc6\x83\x28\x2f\x4c",
      "\xe8\x3c\x71\x05\x00\x50\xa1\x30\x2f\x4c\x00\x50\xe8\xc0\xf2\xff\xff\x83\xbc\x24\x64\x04\x00\x00\x00"}}
};
static ScPreviewLoad sc_preview_original_load;
static ScPreviewBlit sc_preview_original_blit;

static uint16_t sc_preview_565_to_1555(uint16_t pixel){
    return (uint16_t)(0x8000u|((pixel&0xffc0u)>>1)|(pixel&0x001fu));
}
static uint32_t sc_preview_hash(const uint16_t *pixels){
    uint32_t h=0x811c9dc5u;
    for(unsigned i=0;i<4096u;i++){
        h=(h^(pixels[i]&255u))*0x01000193u;
        h=(h^(pixels[i]>>8))*0x01000193u;
    }
    return h;
}
/* Pixelmap header: data pointer, width, height, bpp, byte pitch. */
static DWORD sc_preview_atlas_map(unsigned atlas){
    DWORD texture=0,pixelmap=0;
    if(atlas>=2u||!sc_phys_read(0x4c2f34u+4u*atlas,&texture,4)||
       !texture||texture>0xffffffebu||!sc_phys_read(texture+0x14u,&pixelmap,4))return 0;
    return pixelmap;
}
static int sc_preview_atlas_pixels(DWORD pixelmap,DWORD *hdr){
    if(!pixelmap||!sc_phys_read(pixelmap,hdr,5u*sizeof(DWORD))||
       !hdr[0]||hdr[0]>0xffff7fffu||hdr[1]!=128u||hdr[2]!=128u||
       hdr[3]!=16u||hdr[4]!=256u)return 0;
    MEMORY_BASIC_INFORMATION m;
    uintptr_t address=(uintptr_t)hdr[0];
    return VirtualQuery((void*)address,&m,sizeof(m))==sizeof(m)&&
        m.State==MEM_COMMIT&&(m.Protect==PAGE_READWRITE||m.Protect==PAGE_WRITECOPY)&&
        address>=(uintptr_t)m.BaseAddress&&address-(uintptr_t)m.BaseAddress<=m.RegionSize&&
        m.RegionSize-(address-(uintptr_t)m.BaseAddress)>=32768u;
}
static void sc_preview_convert_tile(DWORD pixelmap,unsigned slot,const uint16_t *source,const char *event){
    DWORD hdr[5]={0};
    if(!sc_preview_atlas_pixels(pixelmap,hdr)){
        sc_thumbnail_note("save_preview_atlas_unqualified",slot,pixelmap,0);
        sc_thumbnail_note("save_preview_layout",slot,(hdr[1]<<16)|(hdr[2]&0xffffu),
                          (hdr[3]<<16)|(hdr[4]&0xffffu));
        return;
    }
    unsigned offset=(slot&1u)*128u+((slot&2u)?64u*256u:0u);
    uint16_t pixels[4096];
    if(source)memcpy(pixels,source,sizeof(pixels));
    else for(unsigned y=0;y<64u;y++){
        if(!sc_phys_read(hdr[0]+offset+y*256u,pixels+y*64u,128u)){
            sc_thumbnail_note("save_preview_atlas_read_failed",slot,y,0);
            return;
        }
    }
    /* Legacy monochrome placeholder saves cannot be reconstructed. */
    unsigned varied=0;
    for(unsigned i=1;i<4096u;i++)if(pixels[i]!=pixels[0]){varied=1;break;}
    if(!varied){
        sc_thumbnail_note("save_preview_uniform",slot,pixels[0],0);
        return;
    }
    uint32_t original_hash=sc_preview_hash(pixels);
    for(unsigned i=0;i<4096u;i++)pixels[i]=sc_preview_565_to_1555(pixels[i]);
    uint32_t converted_hash=sc_preview_hash(pixels);
    for(unsigned y=0;y<64u;y++)
        memcpy((void*)(uintptr_t)(hdr[0]+offset+y*256u),pixels+y*64u,128u);
    sc_thumbnail_note(event,slot,original_hash,converted_hash);
}
static DWORD WINAPI sc_preview_load(int slot,int preview){
    DWORD result=sc_preview_original_load(slot,preview);
    if(result==1u&&preview==1&&slot>=0&&slot<8&&
       sc_preview_atlas_map(0)&&sc_preview_atlas_map(1))
        sc_preview_convert_tile(sc_preview_atlas_map((unsigned)slot/4u),(unsigned)slot,NULL,
                                "save_preview_loaded_1555");
    return result;
}
static void WINAPI sc_preview_blit(DWORD source,DWORD dest,int sx,int sy,int dx,int dy,
                                  int w,int h,int flags){
    sc_preview_original_blit(source,dest,sx,sy,dx,dy,w,h,flags);
    DWORD expected=0,hdr[5];
    if(!source||source==dest||sx!=0||sy!=0||w!=64||h!=64||flags!=0||
       (dx!=0&&dx!=64)||(dy!=0&&dy!=64)||
       !sc_phys_read(0x4c2f30u,&expected,4)||expected!=source||
       !sc_phys_read(source,hdr,sizeof(hdr))||hdr[1]!=64u||hdr[2]!=64u||
       hdr[3]!=16u||hdr[4]!=128u)return;
    for(unsigned atlas=0;atlas<2u;atlas++){
        if(!dest||dest!=sc_preview_atlas_map(atlas))continue;
        uint16_t raw[4096];
        if(!sc_phys_read(hdr[0],raw,sizeof(raw))){
            sc_thumbnail_note("save_preview_source_read_failed",atlas,0,0);
            return;
        }
        unsigned slot=atlas*4u+(dx==64?1u:0u)+(dy==64?2u:0u);
        sc_preview_convert_tile(dest,slot,raw,"save_preview_created_1555");
        return;
    }
}
static int sc_preview_anchor(DWORD address,const char *sig,unsigned n){
    unsigned char bytes[32];
    return n<=sizeof(bytes)&&sc_phys_read(address,bytes,n)&&!memcmp(bytes,sig,n);
}
static void sc_preview_install(unsigned variant){
    if(variant>=sizeof(sc_preview_profiles)/sizeof(sc_preview_profiles[0]))return;
    const ScPreviewProfile *p=&sc_preview_profiles[variant];
    if(!sc_preview_anchor(p->load,p->load_sig,24)||
       !sc_preview_anchor(p->blit,p->blit_sig,24)||
       !sc_preview_anchor(p->raw_branch,p->raw_sig,24)){
        sc_thumbnail_note("save_preview_unsupported",variant,1,0);return;
    }
    ScCarouselPlan plan={0};
    plan.count=4;
    DWORD low=p->sites[0],high=p->sites[0];
    for(unsigned j=0;j<4;j++){
        DWORD site=p->sites[j];
        unsigned pre=j==3u?12u:3u;
        if(!sc_preview_anchor(site-pre,p->site_sig[j],j==3u?25u:18u)){
            sc_thumbnail_note("save_preview_unsupported",variant,2,j);return;
        }
        if(site<low)low=site;
        if(site>high)high=site;
    }
    sc_preview_original_load=(ScPreviewLoad)(uintptr_t)p->load;
    sc_preview_original_blit=(ScPreviewBlit)(uintptr_t)p->blit;
    for(unsigned j=0;j<4;j++){
        DWORD site=p->sites[j];
        ScCarouselPatch *q=&plan.patch[j];
        q->offset=site-low;
        q->length=4;
        q->before=(DWORD)((j==3u?p->blit:p->load)-site-5u);
        q->after=(DWORD)((j==3u?(uintptr_t)sc_preview_blit:(uintptr_t)sc_preview_load)-site-5u);
    }
    unsigned result=sc_apply_carousel_plan((unsigned char*)(uintptr_t)0x400000u,
        (unsigned char*)(uintptr_t)(low+1u),high-low+4u,&plan);
    sc_thumbnail_note(result==1u||result==3u?"save_preview_installed":"save_preview_unsupported",
                      variant,result,0);
}

void sc_save_thumbnail_install(ScThumbnailCapture capture,ScPadReport report){
    /* Enabled by default for qualified 3dfx executables. Keep an explicit
     * diagnostic opt-out without introducing another user setting. */
    wchar_t override[4]={0};
    if(GetEnvironmentVariableW(L"SCORCHED_SAVE_THUMBNAIL",override,4)==1u&&override[0]==L'0')return;
    if((uintptr_t)GetModuleHandleW(NULL)!=0x400000u||!capture)return;
    for(unsigned i=0;i<sizeof(sc_thumbnail_profiles)/sizeof(sc_thumbnail_profiles[0]);i++){
        const ScThumbnailProfile *p=&sc_thumbnail_profiles[i];
        unsigned char menu[25],direct[25],resize[32];
        if(!sc_phys_read(p->menu-12u,menu,sizeof(menu))||
           !sc_phys_read(p->direct-12u,direct,sizeof(direct))||
           !sc_phys_read(p->resize,resize,sizeof(resize))||
           memcmp(menu,p->menu_sig,sizeof(menu))||
           memcmp(direct,p->direct_sig,sizeof(direct))||
           memcmp(resize,p->resize_sig,sizeof(resize)))continue;
        ScCarouselPlan plan={0};
        plan.count=2;
        const DWORD sites[]={p->menu,p->direct};
        for(unsigned j=0;j<2;j++){
            ScCarouselPatch *q=&plan.patch[j];
            q->offset=sites[j]-sites[0];
            q->length=4;
            q->before=(DWORD)(p->resize-sites[j]-5u);
            q->after=(DWORD)((uintptr_t)sc_thumbnail_resize-sites[j]-5u);
        }
        sc_thumbnail_original=(ScThumbnailResize)(uintptr_t)p->resize;
        sc_thumbnail_screen=p->screen;
        sc_thumbnail_capture=capture;
        sc_thumbnail_report=report;
        unsigned r=sc_apply_carousel_plan((unsigned char*)(uintptr_t)0x400000u,
            (unsigned char*)(uintptr_t)(p->menu+1u),p->direct-p->menu+4u,&plan);
        sc_thumbnail_note(r==1u||r==3u?"save_thumbnail_installed":"save_thumbnail_unsupported",r,i,0);
        if(r==1u||r==3u)sc_preview_install(i);
        return;
    }
    if(report)report("save_thumbnail_unsupported",0,0,0,0);
}

#include "scorched_bird_runtime.h"
#endif /* SCORCHED_NO_PHYSICS_PROBE */

void sc_pad_session_begin(ScPadReport report){
    if(attempted)return;
    ScPadEdges edges={0};
    attempted=1;
        DWORD n=GetEnvironmentVariableW(L"SCORCHED_SDL3_RUNTIME",runtime_path,
            (DWORD)(sizeof(runtime_path)/sizeof(runtime_path[0])));
        if(!n||n>=sizeof(runtime_path)/sizeof(runtime_path[0])){
            note(report,"unavailable",0,edges);return;
        }
        if(!sc_sdl3_init(&pad,runtime_path)){
            note(report,"init_failed",0,edges);return;
        }
        note(report,"layout_r2_accel_cross_fire",0,edges);
        note(report,"ready",0,edges);
}
void sc_pad_session_begin_early(ScPadReport report){
    sc_native_key_install(report);
    wchar_t enabled[4]={0};
    DWORD n=GetEnvironmentVariableW(L"SCORCHED_SDL3_NATIVE",enabled,4);
    if(n==1u&&enabled[0]==L'1'){
        native_requested=1;
        sc_pad_session_begin(report);
    }
}
/* Require two strong samples for entry. A verified engine phase keeps
 * the menu active across obscured frames and Alt-Tab. Without that
 * binding, continue requiring the title and at least one icon. */
void sc_pad_session_menu_evidence(unsigned evidence,ScPadReport report){
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    if(engine_state){
        if(*engine_state!=0u)evidence=0;
        else if(menu_active)return;
    }
    if(evidence>=2u){if(menu_hits<2)++menu_hits;}
    else if(evidence==1u&&menu_active)menu_hits=2;
    else menu_hits=0;
    unsigned next=menu_hits>=2;
    if(next==menu_active)return;
    menu_active=next;menu_rearm=1;pointer_reset();
    layout=(ScLayoutState){0};
    if(next){intro_ended=1;weapon_index=SC_LAYOUT_WEAPON_COUNT;}
    escape_pending=extra_pending=0;
    if(menu_reports<64u){++menu_reports;note(report,next?"menu_context_enter":"menu_context_leave",pad.id,(ScPadEdges){0});}
}
/* Switch only on actual flight input from the selected, armed SDL pad.
 * Do not change menu controls or the on-disk settings. Restore the
 * previous mode on mission exit; respect a mode the game itself changed. */
static void restore_control_mode(ScPadReport report){
    if(!engine_mode_owned)return;
    if(engine_control_mode&&*engine_control_mode==1u){
        *engine_control_mode=engine_mode_saved;
        note(report,"flight_mode_restored",engine_mode_saved,(ScPadEdges){0});
    }
    engine_mode_owned=0;
}
static void select_control_mode(unsigned usable,ScPadReport report){
    if(!engine_control_mode||!engine_state)return;
    if(!context_flight()){restore_control_mode(report);return;}
    DWORD mode=*engine_control_mode;
    if(engine_mode_owned&&mode!=1u)engine_mode_owned=0;
    if(!usable||menu_rearm||!binding_seen_caps||!binding_seen_poll)return;
    if(!sc_layout_stick_active(&pad.state)&&!(pad.state.held&(SP_SOUTH|SP_RT)))return;
    if(mode==1u)return;
    if(mode!=0u&&mode!=2u)return;
    engine_mode_saved=mode;
    *engine_control_mode=1u;
    engine_mode_owned=1;
    if(engine_mode_reports<32u){
        ++engine_mode_reports;note(report,"flight_mode_joystick",mode,(ScPadEdges){0});
    }
}
static void refresh_engine_phase(ScPadReport report){
    if(!engine_state)return;
    DWORD raw=*engine_state;
    unsigned next=raw<=4u?raw:5u;
    if(next==engine_phase)return;
    engine_phase=next;
    /* A native poll may see the phase change before the next presentation. */
    if(next!=0u&&(menu_active||menu_hits))sc_pad_session_menu_evidence(0,report);
    if(next!=2u)restore_control_mode(report);
    menu_rearm=1;pointer_reset();extra_pending=escape_pending=0;
    layout=(ScLayoutState){0};
    if(phase_reports<64u){++phase_reports;note(report,"engine_phase",next,(ScPadEdges){0});}
}
static unsigned context_neutral(void){
    return !pad.state.held&&!pad.state.physical&&pad.state.lx>-8000&&pad.state.lx<8000&&
        pad.state.ly>-8000&&pad.state.ly<8000&&pad.state.rx>-8000&&pad.state.rx<8000&&
        pad.state.ry>-8000&&pad.state.ry<8000;
}
void sc_pad_session_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    if(binding_live)binding_window=hwnd;
    unsigned foreground=hwnd&&GetForegroundWindow()==hwnd&&!IsIconic(hwnd);
    ScPadEdges edges={0};
    if(!attempted&&foreground)sc_pad_session_begin(report);
    if(!pad.module)return;
    refresh_engine_phase(report);
    if(!sc_sdl3_poll(&pad,foreground,&edges)){
        pointer_reset();
        escape_pending=extra_pending=0;layout=(ScLayoutState){0};score_vk.armed=0;score_vk.direction=0;
        if(native_port.reserved)sc_winmm_update(&native_port,0,NULL,&sc_layout_native_map);
        return;
    }
    unsigned device_count=0;
    for(unsigned i=0;i<SC_SDL3_MAX_PADS;i++)if(pad.devices[i].handle)++device_count;
    if(!discovery_reported||device_count!=last_device_count||foreground!=last_focus){
        discovery_reported=1;last_device_count=device_count;
        note(report,foreground?"gamepad_discovery_foreground":"gamepad_discovery_background",
             device_count,(ScPadEdges){pad.id,pad.state.armed,0});
    }
    unsigned usable=foreground&&pad.state.armed&&native_route_active&&binding_live;
    if(foreground&&!last_focus)pointer_reports=0;
    if(!usable||layout_owner!=pad.id||layout_window!=hwnd){
        pointer_reset();
        escape_pending=extra_pending=0;layout=(ScLayoutState){0};
        save_nav=controls_nav=(ScSaveNav){0};
        save_vk.armed=0;save_vk.direction=0;score_vk.armed=0;score_vk.direction=0;
        layout_owner=pad.id;layout_window=hwnd;
    }
    if(menu_rearm&&foreground&&pad.state.armed&&context_neutral())menu_rearm=0;
    if(usable&&!menu_rearm){
        unsigned actions=context_menu()?edges.pressed&SP_SOUTH:
            context_confirm()?edges.pressed&SP_SOUTH:
            context_flight()?sc_layout_gameplay(&layout,&pad.state,edges.pressed):0;
        if(sc_score_vk_context())actions=edges.pressed&(SP_SOUTH|SP_WEST|SP_NORTH|SP_LB|SP_EAST);
        if(context_back())actions|=edges.pressed&SP_EAST;
        if(sc_save_vk_active()&&context_menu())actions|=edges.pressed&(SP_WEST|SP_NORTH|SP_LB);
        else if(context_menu()&&sc_save_delete_context())actions|=edges.pressed&SP_WEST;
        if((edges.pressed&SP_START)||actions){
            if(edges.pressed&SP_START)escape_pending=1;
            extra_pending|=actions;
            escape_owner=pad.id;escape_window=hwnd;
        }
    }
    if(native_port.reserved){
        ScPadState native=sc_layout_native(&pad.state);
        sc_winmm_update(&native_port,pad.id!=0,menu_rearm||(engine_state?!context_flight():menu_active)?NULL:&native,&sc_layout_native_map);
        if(native_waiting&&pad.id){
            native_waiting=0;
            note(report,"native_hotplug_ready",pad.id,(ScPadEdges){0});
        }
    }
    if((pad.id!=last_id||pad.state.armed!=last_armed||foreground!=last_focus||
        edges.pressed||edges.released)&&reported<128u){
        ++reported;note(report,"sample",pad.id,edges);
    }
    last_id=pad.id;last_armed=pad.state.armed;last_focus=foreground;
}
/* Only recognized menus own the cursor. Consistent left-stick pointer
 * routing includes the save/load panel. */
static double pointer_seconds(void){
    static int frequency;
    LARGE_INTEGER q;
    if(!frequency){
        frequency=QueryPerformanceFrequency(&q)&&q.QuadPart>0&&q.QuadPart<=0x7fffffff?
                  (int)q.QuadPart:-1;
    }
    int hz=frequency;
    if(hz<0||!QueryPerformanceCounter(&q)){
        hz=1000;q.QuadPart=(LONGLONG)GetTickCount64();
    }
    LONGLONG delta=q.QuadPart-pointer_motion.tick;
    int first=pointer_motion.hz!=hz;
    pointer_motion.tick=q.QuadPart;pointer_motion.hz=hz;
    /* Respond on the first frame and never catch up a pause or long stall.
     * Bound before narrowing so Matrox needs no 64-bit division helper. */
    if(first||delta<0||delta>hz/4)return 1.0/60.0;
    double seconds=(int)delta/(double)hz;
    return seconds>0.050?0.050:seconds;
}
static int pointer_position(HWND hwnd,POINT *point,RECT *rect){
    return GetCursorPos(point)&&ScreenToClient(hwnd,point)&&
           GetClientRect(hwnd,rect)&&rect->right>rect->left&&rect->bottom>rect->top&&
           rect->right<=32767&&rect->bottom<=32767;
}
static LONG pointer_clamp(LONG x,LONG lo,LONG hi){return x<lo?lo:x>=hi?hi-1:x;}
static void pointer_move(HWND hwnd,ScPadReport report,int x,int y){
    if(x>=-8000&&x<=8000&&y>=-8000&&y<=8000){pointer_reset();return;}
    double seconds=pointer_seconds();
    POINT p;RECT r;
    if(!pointer_position(hwnd,&p,&r)){pointer_reset();return;}
    ScPointerViewport v=sc_pointer_viewport(r.right-r.left,r.bottom-r.top);
    if(v.w<2||v.h<2){pointer_reset();return;}
    r.left+=v.x;r.top+=v.y;r.right=r.left+v.w;r.bottom=r.top+v.h;
    int dx=sc_pointer_axis(x,v.h,seconds,&pointer_motion.x);
    int dy=sc_pointer_axis(y,v.h,seconds,&pointer_motion.y);
    if(!dx&&!dy&&p.x>=r.left&&p.x<r.right&&p.y>=r.top&&p.y<r.bottom)return;
    p.x=pointer_clamp(pointer_clamp(p.x,r.left,r.right)+dx,r.left,r.right);
    p.y=pointer_clamp(pointer_clamp(p.y,r.top,r.bottom)+dy,r.top,r.bottom);
    if(!ClientToScreen(hwnd,&p)||GetForegroundWindow()!=hwnd||IsIconic(hwnd)){pointer_reset();return;}
    if(!SetCursorPos(p.x,p.y)){
        pointer_reset();
        if(pointer_reports<16u){++pointer_reports;note(report,"pointer_move_failed",pad.id,(ScPadEdges){0});}
    }else if(pointer_reports<16u){
        ++pointer_reports;note(report,"pointer_move",pad.id,(ScPadEdges){0});
    }
}
static void pointer_click(HWND hwnd,ScPadReport report){
    POINT p;RECT r;
    if(!pointer_position(hwnd,&p,&r)||(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
        note(report,"pointer_click_unavailable",pad.id,(ScPadEdges){0});return;
    }
    ScPointerViewport v=sc_pointer_viewport(r.right-r.left,r.bottom-r.top);
    if(v.w<2||v.h<2||p.x<r.left+v.x||p.x>=r.left+v.x+v.w||
       p.y<r.top+v.y||p.y>=r.top+v.y+v.h){
        note(report,"pointer_click_outside",pad.id,(ScPadEdges){0});return;
    }
    if(GetForegroundWindow()!=hwnd||IsIconic(hwnd))return;
    LPARAM coords=(LPARAM)(((DWORD)p.y<<16)|((DWORD)p.x&0xffffu));
    BOOL down=PostMessageA(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,coords);
    BOOL up=down?PostMessageA(hwnd,WM_LBUTTONUP,0,coords):FALSE;
    note(report,down&&up?"pointer_click_queued":"pointer_click_failed",pad.id,(ScPadEdges){0});
}
static BOOL queue_key(HWND hwnd,UINT key,DWORD scan,const char *event,ScPadReport report){
    if(GetAsyncKeyState((int)key)&0x8000)return FALSE;
    BOOL down=PostMessageA(hwnd,WM_KEYDOWN,key,(LPARAM)(scan|1u));
    BOOL up=down?PostMessageA(hwnd,WM_KEYUP,key,(LPARAM)(scan|0xC0000001u)):FALSE;
    if(escape_reports<64u){
        ++escape_reports;note(report,down&&up?event:"action_queue_failed",pad.id,(ScPadEdges){0});
    }
    return down&&up;
}
/* Preserve native asynchronous menu dispatch, but use the game's
 * current language table instead of the host keyboard's layout. */
static BOOL queue_name_key(HWND hwnd,unsigned key,const char *event,ScPadReport report){
    unsigned language=save_vk_language?*save_vk_language:0;
    if(!save_vk_scans||language<1u||language>5u)return FALSE;
    unsigned scan=sc_save_vk_scan(save_vk_scans+language*256u,key);
    return scan?queue_key(hwnd,key,scan<<16,event,report):FALSE;
}
static BOOL queue_save_key(HWND hwnd,unsigned key,ScPadReport report){
    return queue_name_key(hwnd,key,"save_keyboard_key_queued",report);
}
/* Resolve supplemental actions through the live native key table. The
 * WinMM steering, fire and acceleration bindings remain independent. */
static BOOL queue_action(HWND hwnd,unsigned action,UINT key,DWORD scan,const char *event,ScPadReport report){
    if(sc_status.keymap){
        unsigned mapped=sc_key_find(sc_status.keymap,action);
        if(!mapped){note(report,"action_key_unbound",action,(ScPadEdges){0});return FALSE;}
        if(mapped!=key){
            unsigned native_scan=sc_native_key_installed?sc_native_scan_for(mapped):0;
            if(native_scan){
                scan=native_scan<<16;
            }else{
                UINT sc=MapVirtualKeyA(mapped,4u); /* MAPVK_VK_TO_VSC_EX */
                if(!sc)return FALSE;
                scan=((sc&0xffu)<<16)|((sc&0xff00u)==0xe000u?0x01000000u:0);
            }
            key=mapped;
        }
    }
    return queue_key(hwnd,key,scan,event,report);
}
static void weapon_step(HWND hwnd,unsigned extra,ScPadReport report){
    if(!(extra&SP_LEFT))return;
    unsigned next=sc_layout_weapon_index(weapon_index);
    DWORD scan=(next?next+1u:0x0Bu)<<16;
    if(queue_key(hwnd,'0'+next,scan,"weapon_next_queued",report)){
        weapon_index=next;
        note(report,"weapon_requested",next,(ScPadEdges){0});
    }
}
/* Consume queued edges only at the outer renderer boundary, never within
 * the original game's joystick call. Default keyboard bindings are
 * supplemental only; native steering, acceleration and fire remain
 * independent. */
void sc_pad_session_outer_tick(void *window,ScPadReport report){
    HWND hwnd=(HWND)window;
    if(pad.module&&pad.thread!=GetCurrentThreadId())return;
    sc_native_key_install(report);
    controls_menu_probe(report);
    sc_pad_session_tick(window,report);
    /* A direct save/load or return to the mission can bypass the
     * per-panel close path. The native menu owns the attached clumps;
     * discard our cached handles without freeing possibly reused objects. */
    if(save_arrow_models[0]||save_arrow_models[1]||save_vk_painted){
        unsigned phase=sc_pad_session_visual_phase();
        if(phase>0u&&phase<5u)sc_save_forget_models();
    }
    #ifndef SCORCHED_NO_PHYSICS_PROBE
    sc_motion_outer(report);
    sc_ground_outer(report);
    sc_cadence_outer(report);
    sc_physics_probe(report);
    sc_bird_outer(report);
    #endif
    /* Let the native caller see the neutral release before restoring the
     * previous input mode on controller disconnection. */
    if(engine_mode_owned&&!pad.id&&native_polls&&last_native_value.x==SC_JOY_CENTER&&
       last_native_value.y==SC_JOY_CENTER&&!last_native_value.buttons)restore_control_mode(report);
    unsigned escape=escape_pending,extra=extra_pending;
    escape_pending=extra_pending=0;
    unsigned score_context=sc_score_vk_context()&&pad.id&&native_route_active&&binding_live;
    if(score_context!=score_vk.active){
        if(report)report(score_context?"score_keyboard_enter":"score_keyboard_leave",pad.id,0,0,0);
        score_vk=(ScSaveKeyboard){0};score_vk.active=score_context;
        escape=extra=0;menu_rearm=1;
    }
    unsigned save_panel=sc_save_menu_context(report);
    if(!save_submenu||*save_submenu!=1u||!save_edit||*save_edit!=0u)sc_save_delete_reset();
    if(!save_panel||!save_edit||*save_edit!=1u){
        if(save_vk.active&&report)report("save_keyboard_leave",0,0,0,0);
        save_vk=(ScSaveKeyboard){0};
    }else if(save_vk_installed&&!save_vk.active&&pad.id&&native_route_active&&binding_live){
        save_vk=(ScSaveKeyboard){0};save_vk.active=1;
        if(report)report("save_keyboard_enter",pad.id,0,0,0);
    }
    if(!native_route_active||!binding_live||!pad.state.armed||!hwnd||
       GetForegroundWindow()!=hwnd||IsIconic(hwnd)){
        pointer_reset();save_nav=controls_nav=(ScSaveNav){0};save_vk.armed=0;save_vk.direction=0;score_vk.armed=0;score_vk.direction=0;return;
    }
    if(menu_rearm){save_nav=controls_nav=(ScSaveNav){0};save_vk.armed=0;save_vk.direction=0;score_vk.armed=0;score_vk.direction=0;return;}
    select_control_mode(1,report);
    if(score_vk.active&&sc_score_vk_context()){
        unsigned owns_edges=hwnd==escape_window&&pad.id==escape_owner;
        unsigned key=sc_score_vk_step(&score_vk,pad.state.rx,pad.state.ry,pad.state.physical,
            owns_edges?extra:0u,owns_edges?escape:0u,GetTickCount());
        if(key)queue_name_key(hwnd,key,"score_keyboard_key_queued",report);
        return;
    }
    if(context_menu()){
        pointer_move(hwnd,report,pad.state.lx,pad.state.ly);
        if(sc_save_vk_active()){
            save_nav=controls_nav=(ScSaveNav){0};
            unsigned owns_edges=hwnd==escape_window&&pad.id==escape_owner;
            unsigned key=sc_save_vk_step(&save_vk,pad.state.rx,pad.state.ry,pad.state.physical,
                                         owns_edges?extra:0u,owns_edges?escape:0u,GetTickCount());
            if(key)queue_save_key(hwnd,key,report);
            return;
        }
        if(save_panel&&save_delete_pending){
            save_nav=controls_nav=(ScSaveNav){0};
            if(hwnd==escape_window&&pad.id==escape_owner){
                if(escape||(extra&SP_EAST))sc_save_delete_finish(0);
                else if(extra&SP_SOUTH)sc_save_delete_finish(sc_save_delete_hover()>=0);
            }
            return;
        }
        if(save_panel&&(extra&SP_WEST)&&!escape&&hwnd==escape_window&&pad.id==escape_owner){
            (void)sc_save_delete_request();return;
        }
        if(save_panel){
            /* Keep the left stick exclusively on the mouse pointer. */
            unsigned ready=sc_save_menu_ready()&&!escape&&!extra&&
                !(GetAsyncKeyState(VK_LEFT)&0x8000)&&!(GetAsyncKeyState(VK_RIGHT)&0x8000);
            int direction=sc_save_nav_step(&save_nav,pad.state.rx,*save_edit==0u,
                                           ready,GetTickCount());
            if(direction)queue_key(hwnd,direction<0?VK_LEFT:VK_RIGHT,
                direction<0?0x014B0000u:0x014D0000u,
                direction<0?"save_carousel_left":"save_carousel_right",report);
        }else save_nav=(ScSaveNav){0};
        unsigned controls=sc_status.guide_enabled&&(sc_status_is_root()||sc_guide_is_active())&&
                          !sc_status.edit_action;
        unsigned ready=controls&&!*sc_status.transition_count&&(LONG)*sc_status.rotation_count<=0&&
            !escape&&!extra&&!(GetAsyncKeyState(VK_LEFT)&0x8000)&&!(GetAsyncKeyState(VK_RIGHT)&0x8000);
        int turn=sc_save_nav_step(&controls_nav,pad.state.rx,controls,ready,GetTickCount());
        if(turn)queue_key(hwnd,turn<0?VK_LEFT:VK_RIGHT,turn<0?0x014B0000u:0x014D0000u,
                          turn<0?"controls_carousel_stick_left":"controls_carousel_stick_right",report);
    }else save_nav=controls_nav=(ScSaveNav){0};
    if(hwnd!=escape_window||pad.id!=escape_owner)return;
    if(escape)queue_key(hwnd,VK_ESCAPE,0x00010000u,"escape_queued",report);
    if(extra&SP_EAST){
        if(!escape&&sc_guide_is_active()){sc_status.guide_close_requested=1;}
        else if(!escape&&context_back())queue_key(hwnd,VK_ESCAPE,0x00010000u,"menu_back_queued",report);
        return;
    }
    if(context_menu()){
        if(!escape&&(extra&SP_SOUTH))pointer_click(hwnd,report);
        return;
    }
    /* The engine may return to movies/briefings after any mission or
     * menu. Enter is only a fresh Cross edge in these proven phases.
     * An unrecognized executable keeps the original startup-only gate. */
    if(context_confirm()){
        if(!escape&&(extra&SP_SOUTH))
            queue_key(hwnd,VK_RETURN,0x001C0000u,
                engine_state&&engine_phase!=4u?"mission_screen_queued":"intro_skip_queued",report);
        return;
    }
    if(!context_flight())return;
    /* Start wins over supplemental gameplay pulses in the same frame. */
    if(escape)return;
    if(extra&SP_LB)queue_action(hwnd,SC_K_CALL,VK_HOME,0x01470000u,"hatch_queued",report);
    if(extra&SP_NORTH)queue_action(hwnd,SC_K_TURN,VK_SPACE,0x00390000u,"turn_queued",report);
    if(extra&SP_RSTICK)queue_action(hwnd,SC_K_LOCK,'L',0x00260000u,"lock_queued",report);
    if(extra&SP_RB)queue_action(hwnd,SC_K_TRANSFORM,VK_END,0x014F0000u,"transform_queued",report);
    if(extra&SP_UP)queue_action(hwnd,SC_K_MAP,VK_TAB,0x000F0000u,"map_queued",report);
    if(extra&SP_WEST)queue_action(hwnd,SC_K_DROP,VK_RETURN,0x001C0000u,"drop_queued",report);
    if(extra&SC_LAYOUT_TARGET)queue_action(hwnd,SC_K_TARGET,'T',0x00140000u,"target_queued",report);
    weapon_step(hwnd,extra,report);
    if(extra&SP_RIGHT)
        queue_action(hwnd,SC_K_ITEM_NEXT,VK_OEM_6,0x001B0000u,"item_next_queued",report);
}
int sc_pad_session_select_native(unsigned slot,ScPadReport report){
    if(native_selection_attempted)return 0;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot>=32u)return 0;
    native_selection_attempted=1;
    ScPadEdges edges={0};
    /* Enumerate once before capabilities are cached, even if the native
     * window has not become foreground yet. Never publish this first sample
     * as gameplay: immediately clear and require neutral rearming. */
    if(!sc_sdl3_poll(&pad,1,&edges))return 0;
    unsigned connected=pad.id!=0;
    if(!sc_sdl3_poll(&pad,0,&edges)||!connected)return 0;
    if(!sc_winmm_reserve(&native_port,slot))return 0;
    sc_winmm_update(&native_port,connected,&pad.state,&sc_layout_native_map);
    note(report,"native_selected",pad.id,(ScPadEdges){0});
    return 1;
}
int sc_pad_session_native_snapshot(void *window,unsigned *x,unsigned *y,unsigned *buttons,ScPadReport report){
    if(!x||!y||!buttons)return 0;
    *x=*y=SC_JOY_CENTER;*buttons=0;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||!native_port.reserved)return 0;
    sc_pad_session_tick(window,report);
    JOYINFOEX info;
    info.dwSize=sizeof(info);info.dwFlags=0x83;
    if(sc_winmm_poll(&native_port,native_port.slot,&info)!=JOYERR_NOERROR)return 0;
    *x=info.dwXpos;*y=info.dwYpos;*buttons=info.dwButtons;
    return 1;
}

/* The verified opt-in selects SDL3 even if its first enumeration is
 * empty. On Windows WinMM can expose the same physical controller before
 * SDL discovers it. Reserve the stable logical slot before the game caches
 * capabilities; never switch or expose two routes in mid-session.
 * Disabled/unavailable SDL and late binding retain the original WinMM. */
UINT sc_pad_native_count(const ScNativeWinmm *original,ScPadReport report){
    if(!original||!original->count||!original->caps||!original->poll)return 0;
    if(!native_requested||!pad.module||pad.thread!=GetCurrentThreadId())
        return original->count();
    if(native_route_decided)return native_route_active?1u:original->count();
    native_route_decided=1;
    if(sc_pad_session_select_native(0,report)){
        native_route_active=1;
        note(report,"native_route_sdl",0,(ScPadEdges){0});
        return 1;
    }
    if(sc_winmm_reserve(&native_port,0)){
        native_route_active=native_waiting=1;
        note(report,"native_route_waiting",0,(ScPadEdges){0});
        return 1;
    }
    note(report,"native_route_reservation_failed",0,(ScPadEdges){0});
    return original->count();
}
MMRESULT sc_pad_native_caps(const ScNativeWinmm *original,UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    if(!native_route_active)return original&&original->caps?original->caps(slot,caps,size):MMSYSERR_NODRIVER;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot!=0)return JOYERR_PARMS;
    return sc_winmm_caps(&native_port,0,caps,size);
}
MMRESULT sc_pad_native_poll(const ScNativeWinmm *original,void *window,UINT slot,LPJOYINFOEX info,ScPadReport report){
    if(!native_route_active)return original&&original->poll?original->poll(slot,info):MMSYSERR_NODRIVER;
    if(!pad.module||pad.thread!=GetCurrentThreadId()||slot!=0||!info||info->dwSize!=sizeof(*info))
        return JOYERR_PARMS;
    if(info->dwFlags!=0&&info->dwFlags!=0x83)return JOYERR_PARMS;
    sc_pad_session_tick(window,report);
    MMRESULT result=sc_winmm_poll(&native_port,slot,info);
    if(result==JOYERR_NOERROR&&info->dwFlags==0x83){
        ++native_polls;
        ScLegacyJoy value={info->dwXpos,info->dwYpos,info->dwButtons};
        if(native_value_reports<64u&&(native_polls==1||
           value.x!=last_native_value.x||value.y!=last_native_value.y||
           value.buttons!=last_native_value.buttons)){
            ++native_value_reports;
            note(report,"native_poll_values",native_polls,(ScPadEdges){value.x,value.y,value.buttons});
        }
        /* Steering changes can exhaust the general sample budget before
         * a double tap. Log delivered acceleration edges separately. */
        if(native_accel_reports<64u&&((last_native_value.buttons^value.buttons)&2u)){
            ++native_accel_reports;
            note(report,(value.buttons&2u)?"native_acceleration_pressed":"native_acceleration_released",
                 native_polls,(ScPadEdges){value.buttons,0,0});
        }
        last_native_value=value;
    }
    return result;
}


/* The exact legacy import contract is observed, not inferred from SDL
 * events. A first capability/position call before count is evidence of
 * late attachment; do not switch routes for that session. */
static UINT WINAPI sc_bound_count(void){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.count();
    unsigned first=!binding_seen_count;
    binding_seen_count=1;
    UINT result=binding_late?binding_original.count():sc_pad_native_count(&binding_original,binding_report);
    if(first)note(binding_report,"native_call_count",result,(ScPadEdges){0});
    return result;
}
static MMRESULT WINAPI sc_bound_caps(UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.caps(slot,caps,size);
    if(!binding_seen_count&&!binding_late){
        binding_late=1;note(binding_report,"native_binding_late",0,(ScPadEdges){0});
    }
    if(!binding_seen_caps){binding_seen_caps=1;note(binding_report,"native_call_caps",(unsigned)slot,(ScPadEdges){0});}
    return sc_pad_native_caps(&binding_original,slot,caps,size);
}
static MMRESULT WINAPI sc_bound_poll(UINT slot,LPJOYINFOEX info){
    if(!binding_live||pad.thread!=GetCurrentThreadId())return binding_original.poll(slot,info);
    if(!binding_seen_count&&!binding_late){
        binding_late=1;note(binding_report,"native_binding_late",0,(ScPadEdges){0});
    }
    if(!binding_seen_poll){
        binding_seen_poll=1;
        if(!intro_ended){
            intro_ended=1;
            if(!engine_state){
                extra_pending=escape_pending=0;
                menu_rearm=1;layout=(ScLayoutState){0};
            }
        }
        note(binding_report,"native_call_poll",slot,(ScPadEdges){0});
    }
    return sc_pad_native_poll(&binding_original,binding_window,slot,info,binding_report);
}
/* Poll only during the proven phase-1 static screen, immediately before
 * the original game's unfiltered PM_REMOVE peek. Never dispatch or pump
 * messages ourselves, and never inject while a movie/mission is loading.
 * SDL's own Win32 imports are untouched. Rate-limit the busy-wait loop. */
static BOOL WINAPI sc_bound_peek(LPMSG msg,HWND window,UINT min,UINT max,UINT flags){
    if(binding_live&&briefing_peek_installed&&pad.thread==GetCurrentThreadId()&&
       !briefing_peek_busy&&engine_state){
        if(*engine_state!=2u)restore_control_mode(binding_report);
        if(*engine_state!=1u)briefing_peek_tick_valid=0;
        else if(native_route_active&&binding_window&&msg&&!window&&!min&&!max&&flags==PM_REMOVE){
            DWORD now=GetTickCount();
            if(!briefing_peek_tick_valid||now-briefing_peek_tick>=8u){
                if(!briefing_peek_tick_valid)
                    note(binding_report,"briefing_pump_active",pad.id,(ScPadEdges){0});
                briefing_peek_tick_valid=1;briefing_peek_tick=now;
                briefing_peek_busy=1;
                sc_pad_session_outer_tick(binding_window,binding_report);
                briefing_peek_busy=0;
            }
        }
    }
    BOOL found=briefing_peek_original(msg,window,min,max,flags);
    if(found){
        sc_save_delete_message(msg,flags);
        if(sc_native_key_installed)sc_native_normalize_message(msg);
    }
    return found;
}
static void sc_bind_briefing_peek(unsigned char *exe,ScPadReport report){
    static const char *const names[1]={"PeekMessageA"};
    HMODULE user=GetModuleHandleW(L"user32.dll");
    if(briefing_peek_installed)return;
    if(!user||!sc_find_game_imports(exe,"user32.dll",names,1,briefing_peek.slot)){
        note(report,"briefing_pump_unavailable",0,(ScPadEdges){0});return;
    }
    briefing_peek.original[0]=(DWORD)(uintptr_t)GetProcAddress(user,names[0]);
    if(!briefing_peek.original[0]||*briefing_peek.slot[0]!=briefing_peek.original[0]){
        note(report,"briefing_pump_original_mismatch",0,(ScPadEdges){0});return;
    }
    briefing_peek_original=(BOOL (WINAPI *)(LPMSG,HWND,UINT,UINT,UINT))(uintptr_t)briefing_peek.original[0];
    briefing_peek.replacement[0]=(DWORD)(uintptr_t)sc_bound_peek;
    HMODULE self=NULL;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        (LPCWSTR)(uintptr_t)sc_bound_peek,&self)||!sc_change_game_slots(&briefing_peek,1,1)){
        note(report,"briefing_pump_install_failed",0,(ScPadEdges){0});return;
    }
    briefing_peek_installed=1;
    note(report,"briefing_pump_installed",1,(ScPadEdges){0});
}
void sc_pad_session_begin_game(void *window,ScPadReport report){
    sc_pad_session_begin_early(report);
    if(!native_requested||!pad.module||pad.thread!=GetCurrentThreadId()||binding_attempted)return;
    binding_attempted=1;
    binding_report=report;
    binding_window=(HWND)window;
    HMODULE exe=GetModuleHandleW(NULL),winmm=GetModuleHandleW(L"winmm.dll"),self=NULL;
    if(!winmm||!sc_find_game_winmm((unsigned char*)exe,&binding)){
        note(report,"native_binding_imports_unavailable",0,(ScPadEdges){0});return;
    }
    static const char *const names[3]={"joyGetNumDevs","joyGetDevCapsA","joyGetPosEx"};
    for(unsigned i=0;i<3;i++){
        binding.original[i]=(DWORD)(uintptr_t)GetProcAddress(winmm,names[i]);
        if(!binding.original[i]||*binding.slot[i]!=binding.original[i]){
            note(report,"native_binding_original_mismatch",i,(ScPadEdges){0});return;
        }
    }
    binding_original.count=(UINT (WINAPI *)(void))(uintptr_t)binding.original[0];
    binding_original.caps=(MMRESULT (WINAPI *)(UINT_PTR,LPJOYCAPSA,UINT))(uintptr_t)binding.original[1];
    binding_original.poll=(MMRESULT (WINAPI *)(UINT,LPJOYINFOEX))(uintptr_t)binding.original[2];
    binding.replacement[0]=(DWORD)(uintptr_t)sc_bound_count;
    binding.replacement[1]=(DWORD)(uintptr_t)sc_bound_caps;
    binding.replacement[2]=(DWORD)(uintptr_t)sc_bound_poll;
    /* Keep wrapper code resident even if teardown cannot restore an IAT
     * slot. No hook remains active after the session is stopped. */
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                         (LPCWSTR)(uintptr_t)sc_bound_count,&self)||
       !sc_change_game_winmm(&binding,1)){
        note(report,"native_binding_install_failed",0,(ScPadEdges){0});return;
    }
    binding_installed=binding_live=1;
    engine_state=sc_find_game_phase((unsigned char*)exe);
    note(report,engine_state?"engine_phase_bound":"engine_phase_unavailable",
         engine_state?(unsigned)((uintptr_t)engine_state-(uintptr_t)exe):0,(ScPadEdges){0});
    if(engine_state){
        engine_control_mode=sc_find_game_control_mode((unsigned char*)exe);
        engine_submenu=sc_find_game_submenu((unsigned char*)exe);
    }
    note(report,engine_submenu?"engine_submenu_bound":"engine_submenu_unavailable",
         engine_submenu?(unsigned)((uintptr_t)engine_submenu-(uintptr_t)exe):0,(ScPadEdges){0});
    note(report,engine_control_mode?"engine_control_mode_bound":"engine_control_mode_unavailable",
         engine_control_mode?(unsigned)((uintptr_t)engine_control_mode-(uintptr_t)exe):0,(ScPadEdges){0});
    note(report,"native_binding_installed",3,(ScPadEdges){0});
    if(engine_state){
        sc_bind_briefing_peek((unsigned char*)exe,report);
        if(briefing_peek_installed)note(report,"briefing_pump_ready",1,(ScPadEdges){0});
    }
}
static void sc_stop_game_binding(ScPadReport report){
    binding_live=0;
    binding_window=NULL;
    unsigned restore_failed=0;
    if(briefing_peek_installed){
        if(sc_change_game_slots(&briefing_peek,1,0)){
            briefing_peek_installed=0;sc_native_key_installed=0;
            note(report,"briefing_pump_restored",1,(ScPadEdges){0});
        }else{
            restore_failed=1;
            note(report,"briefing_pump_restore_failed_passthrough",0,(ScPadEdges){0});
        }
    }
    briefing_peek_busy=briefing_peek_tick_valid=0;
    briefing_peek_tick=0;
    if(binding_installed){
        if(!sc_change_game_winmm(&binding,0)){
            note(report,"native_binding_restore_failed_passthrough",0,(ScPadEdges){0});
            return;
        }
        binding_installed=0;
        note(report,"native_binding_restored",3,(ScPadEdges){0});
    }
    if(!restore_failed)binding_attempted=0;
    binding_seen_count=binding_late=binding_seen_caps=binding_seen_poll=0;
    binding_report=NULL;
}

void sc_pad_session_stop(ScPadReport report){
    if(pad.module&&pad.thread!=GetCurrentThreadId()){
        note(report,"foreign_thread_stop_ignored",pad.id,(ScPadEdges){0});return;
    }
    #ifndef SCORCHED_NO_PHYSICS_PROBE
    if(sc_birds.active)sc_bird_end(report,GetTickCount());
    if(sc_motion_active)sc_motion_finish(report,GetTickCount());
    #endif
    if(native_polls)note(report,"native_poll_total",native_polls,(ScPadEdges){0});
    restore_control_mode(report);
    sc_stop_game_binding(report);
    if(pad.module){
        ScPadEdges edges={0};
        unsigned old_id=pad.id;
        if(!sc_sdl3_shutdown(&pad,&edges)){
            note(report,"foreign_thread_stop_ignored",old_id,edges);return;
        }
        note(report,"stopped",old_id,edges);
    }
    sc_winmm_release(&native_port);
    native_selection_attempted=0;
    native_requested=native_route_decided=native_route_active=native_waiting=0;
    escape_pending=escape_owner=escape_reports=extra_pending=pointer_reports=0;escape_window=NULL;
    pointer_reset();native_polls=native_value_reports=native_accel_reports=0;last_native_value=(ScLegacyJoy){0};
    menu_active=menu_hits=menu_rearm=menu_reports=intro_ended=0;
    engine_state=engine_submenu=NULL;engine_phase=5u;phase_reports=0;
    save_edit=save_slot=save_rotation=save_open=save_close=NULL;
    save_menu_checked=save_menu_active=save_menu_reports=0;save_menu_last_slot=8u;save_nav=controls_nav=(ScSaveNav){0};
    save_submenu=NULL;save_arrow_visible=0;
    sc_save_vk_reset();save_vk_installed=0;save_vk_language=NULL;save_vk_scans=NULL;
    score_vk=(ScSaveKeyboard){0};
    sc_save_delete_reset();save_delete_enabled=0;sc_status.save_panel_key=NULL;
    sc_native_key_retry=sc_native_key_installed=sc_native_key_observed=0;sc_native_input_report=NULL;
    engine_control_mode=NULL;engine_mode_owned=engine_mode_saved=engine_mode_reports=0;
    layout=(ScLayoutState){0};layout_owner=0;layout_window=NULL;
    weapon_index=SC_LAYOUT_WEAPON_COUNT;
    attempted=reported=last_id=last_armed=last_focus=0;
    discovery_reported=last_device_count=0;
}
