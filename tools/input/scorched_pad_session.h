/* SPDX-License-Identifier: GPL-3.0-or-later
 * Renderer-neutral SDL3 session. No Windows header dependency here.
 * Call only on the owning game's outer input/render thread, never DllMain.
 * report(kind,id,held,pressed,released) receives bounded diagnostic events. */
#ifndef SCORCHED_PAD_SESSION_H
#define SCORCHED_PAD_SESSION_H
typedef void (*ScPadReport)(const char*,unsigned,unsigned,unsigned,unsigned);
void sc_pad_session_begin(ScPadReport report);
/* Read-only engine phase, including when controller support is disabled. */
unsigned sc_pad_session_visual_phase(void);
void sc_pad_session_begin_early(ScPadReport report);
/* Experimental verified-game entry: opt-in, game-local WinMM only. */
void sc_pad_session_begin_game(void *window,ScPadReport report);
void sc_pad_session_tick(void *window,ScPadReport report);
/* Fresh root-menu evidence: 0=absent, 1=title and one icon (maintain
 * only), 2 or 3=title and multiple icons (eligible for entry). */
void sc_pad_session_menu_evidence(unsigned evidence,ScPadReport report);
/* Outer safe render/input boundary: consume queued menu and gameplay edges. */
void sc_pad_session_outer_tick(void *window,ScPadReport report);
/* Native bridge API: same-thread only. Explicit selection before the game's
 * capability cache is created; no global or OS joystick registration. */
int sc_pad_session_select_native(unsigned slot,ScPadReport report);
int sc_pad_session_native_snapshot(void *window,unsigned *x,unsigned *y,unsigned *buttons,ScPadReport report);
void sc_pad_session_stop(ScPadReport report);
#endif
