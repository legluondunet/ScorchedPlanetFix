/* SPDX-License-Identifier: GPL-3.0-or-later
 * Explicit game-local WinMM dispatch. The caller supplies the original
 * functions; no system registration or import redirection occurs here.
 * All calls must run on the game's single input thread. */
#ifndef SCORCHED_NATIVE_WINMM_H
#define SCORCHED_NATIVE_WINMM_H
#include "scorched_winmm.h"
#include "scorched_pad_session.h"

typedef struct {
    UINT (WINAPI *count)(void);
    MMRESULT (WINAPI *caps)(UINT_PTR,LPJOYCAPSA,UINT);
    MMRESULT (WINAPI *poll)(UINT,LPJOYINFOEX);
} ScNativeWinmm;

UINT sc_pad_native_count(const ScNativeWinmm *original,ScPadReport report);
MMRESULT sc_pad_native_caps(const ScNativeWinmm *original,UINT_PTR slot,LPJOYCAPSA caps,UINT size);
MMRESULT sc_pad_native_poll(const ScNativeWinmm *original,void *window,UINT slot,LPJOYINFOEX info,ScPadReport report);
#endif
