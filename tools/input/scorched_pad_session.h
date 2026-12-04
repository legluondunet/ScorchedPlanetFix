/* SPDX-License-Identifier: GPL-3.0-or-later
 * Renderer-neutral passive SDL3 hook. No Windows header dependency here.
 * Call only on the owning game's outer input/render thread, never DllMain.
 * report(kind,id,held,pressed,released) receives bounded diagnostic events. */
#ifndef SCORCHED_PAD_SESSION_H
#define SCORCHED_PAD_SESSION_H
typedef void (*ScPadReport)(const char*,unsigned,unsigned,unsigned,unsigned);
void sc_pad_session_tick(void *window,ScPadReport report);
void sc_pad_session_stop(ScPadReport report);
#endif
