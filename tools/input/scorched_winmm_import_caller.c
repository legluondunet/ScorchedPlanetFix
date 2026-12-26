/* SPDX-License-Identifier: GPL-3.0-or-later
 * Separate game-like consumer translation unit. These ordinary imported
 * WinMM calls must not be inlined into the code that owns the test binding.
 * Build without LTO, with the same x86 calling convention as the game. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
UINT fixture_import_count(void){return joyGetNumDevs();}
MMRESULT fixture_import_caps(UINT_PTR slot,LPJOYCAPSA caps,UINT size){
    return joyGetDevCapsA(slot,caps,size);
}
MMRESULT fixture_import_poll(UINT slot,LPJOYINFOEX info){
    return joyGetPosEx(slot,info);
}

BOOL fixture_import_peek(LPMSG msg,HWND window,UINT min,UINT max,UINT flags){
    return PeekMessageA(msg,window,min,max,flags);
}
