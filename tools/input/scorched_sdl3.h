/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_SDL3_H
#define SCORCHED_SDL3_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include "scorched_pad.h"
#include "scorched_controller_label.h"
/* SDL3 public cdecl ABI subset. One instance, one game thread.
 * A future caller supplies the launcher's absolute, authenticated DLL path.
 * Track mapped devices, with one active owner at a time. */
#define SC_SDL3_MAX_PADS 8u
typedef struct {void *handle;uint32_t id,intent;unsigned armed;} ScSdl3Device;
typedef struct {
    HMODULE module;
    DWORD thread;
    void *pad; /* alias of the selected slot, never separately closed */
    uint32_t id;
    ScSdl3Device devices[SC_SDL3_MAX_PADS];
    ULONGLONG next_scan;
    unsigned was_foreground;
    ScPadState state;
    void (__cdecl *main_ready)(void);
    bool (__cdecl *init)(uint32_t);
    void (__cdecl *quit)(uint32_t);
    void (__cdecl *quit_all)(void);
    void (__cdecl *gamepad_events)(bool);
    void (__cdecl *joystick_events)(bool);
    void (__cdecl *update)(void);
    uint32_t *(__cdecl *list)(int *);
    void (__cdecl *free_list)(void *);
    void *(__cdecl *open)(uint32_t);
    void (__cdecl *close)(void *);
    bool (__cdecl *connected)(void *);
    const char *(__cdecl *name)(void *);
    int (__cdecl *real_type)(void *);
    bool (__cdecl *button)(void *,int);
    int16_t (__cdecl *axis)(void *,int);
} ScSdl3;
int sc_sdl3_init(ScSdl3 *s,const wchar_t *verified_absolute_path);
int sc_sdl3_poll(ScSdl3 *s,int foreground,ScPadEdges *out);
int sc_sdl3_controller_type(ScSdl3 *s);
unsigned sc_sdl3_controller_label(ScSdl3 *s,char out[SC_CONTROLLER_LABEL_MAX+1]);
int sc_sdl3_shutdown(ScSdl3 *s,ScPadEdges *out);
#endif
