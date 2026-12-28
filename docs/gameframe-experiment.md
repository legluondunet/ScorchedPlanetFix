# ScorchedPlanetFix v2 — GameFrame Glide

This documents the original GameFrame experiment, now adopted as the **only Glide implementation supported by ScorchedPlanetFix v2**. It includes the improvements introduced in v2.0.1 after the historical v2.0.0 release.

The x64 launcher embeds a Windows x86 GameFrame Glide-to-OpenGL DLL compiled from pinned Apache-2.0 [source](https://github.com/tanepiper/game-frame) at `f195a074a63cc150673c38becdec696163b0b3d1`, with Scorched-specific patches. The original 32-bit game loads the verified DLL as `splanet/glide.dll`.

**Display:** 640×480 original game framebuffer, centered 4:3 scaling in a desktop-sized borderless game window, no display-mode/refresh change, one keyboard/mouse/3D window and 60 FPS cap. On a 1920×1080 logical desktop the rendered image occupies 1440×1080 with two 240-pixel side bars. On Windows, high-DPI scaling can make logical desktop sizes differ from the physical monitor resolution.

**4:3 screen normalization:** The original 3dfx 640×480 framebuffer can contain
a centered 640×400 picture (40 black lines above and below), notably the
OPTIONS menu. Present that picture across the entire centered 4:3 viewport
when the verified game phase is menu, briefing, results or video and the
expected black borders and inner picture are confirmed. Keep the whole
framebuffer for flight, unknown phases and frames without this evidence.
The calibrated menu signature is sampled before the correction, and the
existing cursor mapping, game buffers and gamma behavior are retained.
Matrox already scales its native 640×400 image to 4:3. With runtime logging
enabled, `SCORCHED_ASPECT` records 3dfx padding transitions. Validate the
menus, videos, mission briefing/results and cursor with a real game run.

**No nGlide compatibility:** external Glide implementations are never loaded, copied from an outside location, or used as fallback. In v2.0.1, if `splanet/glide.dll` differs from the embedded GameFrame, the launcher **moves the existing regular file** to the single fixed `glide.dll.bak` (replacing a previous regular backup), installs its verified DLL, and logs both hashes and backup replacement. This prevents backup proliferation; earlier `.bak` contents are intentionally overwritten. Symlinks/non-regular files are rejected. The published v2.0.0 release instead required manual removal of an unknown DLL. `--verify` always stays read-only.

**Validation history:** GameFrame integration was maintainer-tested on Wine-staging, GE-Proton and native Windows 11 (installation, second launch, Alt+Tab, videos and gameplay). The v2.0.0 release candidate was separately exercised on Windows 11 and Wine-staging 11.17; CI checks the native x86 Glide ABI, launcher tests and distribution packaging.

**Logging (v2.0.2 and later):** the launcher appends installation, file-validation, hardware and process diagnostics to `ScorchedPlanetFix_installer.log`. The GameFrame DLL appends Glide/OpenGL diagnostics, menu telemetry and initialization errors to `ScorchedPlanetFix.log`. Both files are beside the launcher. A unique `session_id` is written into both logs for each game launch, even if the DLL fails before rendering. Existing unified `ScorchedPlanetFix.log` contents are not discarded; newer DLL sessions are marked with `SCORCHED_SESSION`. The historical v2.0.1 binary used the earlier unified logging scheme.

**Licenses:** ScorchedPlanetFix GPL-3.0-or-later, bundled GameFrame Apache-2.0. Original commercial game files and proprietary drivers are never included.


## Native Windows 3dfx startup foreground (2026-11-20)

During a successful full FR/DE retail 3dfx GameFrame Windows 11 run, the
maintainer confirmed graphics, sound, controls, Alt-Tab and game behavior
but observed that the game window **initially appeared behind other windows**.
This is not intentional. The shim builds a temporary fallback OpenGL window
before the original `Scorched Planet` HWND exists, then hides that fallback
and adopts the game's HWND on its first available frame.

The Scorched-only pinned GameFrame patch now requests
`SetForegroundWindow(game_hwnd)` **once immediately after fallback hiding**
and emits `SCORCHED_WINDOW: initial foreground request accepted=true|false`
when runtime logging is enabled. The Win32 API can refuse activation under
foreground-lock rules; it is **not forced** and is never retried every frame.
This retains manual focus changes and Alt-Tab behavior, and does not touch
Matrox MSI95 or the game's executable.

Manual regression: launch from a foreground PowerShell/Explorer window and
check that the 3dfx game automatically appears above it; then Alt-Tab away
and confirm it stays in the background until explicitly selected. Check
keyboard/mouse inputs, menu/cinematics, restart, and clean exit.
A successful compilation does not establish that Windows accepted the
activation request, so inspect the new log and visually verify it.


## New Game menu lag: collect phase-specific frame gaps (2026-11-20)

The owner reports that opening the menu to start a new game can take
several seconds, reminiscent of the original fast-CPU fade bug. Two newly
uploaded logs, named `ScorchedPlanetFix(20261120-205441).log` and
`ScorchedPlanetFix(20261120-205522).log`, have **identical SHA-256**
`f3785d742d29ae4defc080abe0d1a9b950102e08a8bc046bf9516ed4dbf19243`;
both actually contain the **earlier #518-era session**
`1795207287255940900-18632`, version `2.0.2-ca502847`.
They cannot be treated as two independent post-#519 runs.

That baseline log contains a menu-probe interval of `9212ms` for
`114` frames just as the main-menu `new` visual score changes,
followed by normal ~59 FPS. This is **consistent with** a delayed menu
transition, but log sampling does not yet reveal whether the stall is
inside the game or in GameFrame. The installed retail FR/DE 1.06 patch
already has the owner-validated **FadeLow four-byte threshold change
(0.0001 → 0.00001)** plus its separate two-byte No-CD gate fix.
Do not blindly patch the same threshold again or loosen the FPS cap
without evidence.

The Scorched-specific GameFrame patch now logs, only with `[Debug] Log=1`,
up to 32 frame delays of >=80 ms, separating:
- `SCORCHED_GAME_FRAME_GAP frame=... outside_wrapper_ms=...`: time since
  the previous `grBufferSwap` returned until the game next called it;
  can include original-game CPU work, movie state, scheduling and waits
- `SCORCHED_GLIDE_FRAME_DELAY frame=... inside_wrapper_ms=...`: time
  spent inside GameFrame `grBufferSwap`, including OpenGL flush,
  configured frame cap, and movie pump

No pacing, timing thresholds, resource loading, original game executable,
FadeLow/no-CD bytes, or Matrox behavior are modified by this telemetry.

**Manual two-run comparison:** with the newest CI build and `Log=1`,
reproduce main menu → New Game at `FPSLimit=60`, capture the real new
session ID and log; next optionally repeat with `FPSLimit=30`, keeping
all other settings identical. Compare actual visual delay, both timing
markers and `SCORCHED_MENU_PROBE` intervals. If the 30 FPS cap changes
the delay, this implicates frame-rate-sensitive sequencing but does not
alone prove the old fade loop is the cause.


## Reproduced 2.72-second New Game block: source isolated (2026-11-20)

The Windows 11 owner reports the New Game submenu takes approximately
three seconds to appear. Unlike earlier duplicate runtime uploads, two
**new, distinct** GameFrame #521 logs identify the precise blocked phase:
- `ScorchedPlanetFix(20261120-210459).log`: session
  `1795208671783303900-8056`, `SCORCHED_GAME_FRAME_GAP frame=171
  outside_wrapper_ms=2721`
- `ScorchedPlanetFix(20261120-210531).log`: session
  `1795208704667705400-24124`, `SCORCHED_GAME_FRAME_GAP frame=153
  outside_wrapper_ms=2727`

**The game does not call `grBufferSwap` during the 2.72s freeze.**
There are no matching `SCORCHED_GLIDE_FRAME_DELAY` reports during this
interval; the only >80ms Glide frame cost in either run is startup
OpenGL setup (258–259ms at frame 2). The change in `new` menu score
follows the gap. A 6ms variation across two runs suggests a repeatable
in-game timed transition; there is no evidence that reducing GameFrame
`FPSLimit=60` or repeating the existing FadeLow patch would help.
The same logs also show the startup focus fix succeeded on Windows:
`SCORCHED_WINDOW: initial foreground request accepted=true` in both.
This confirms the Win32 API accepted the request, while human visual
foreground/Alt-Tab behavior still requires explicit confirmation.

The next optional diagnostic adds `game_thread_cpu_ms=Some(N)` to the
existing `SCORCHED_GAME_FRAME_GAP` line, using the Win32
`GetThreadTimes(GetCurrentThread())` API for the *same game thread*
between consecutive `grBufferSwap` calls. This is passive and enabled
only with `[Debug] Log=1`. Approximately 2.7 seconds of thread CPU
would implicate a busy-loop or CPU-bound game function; near-zero CPU
would suggest `Sleep`, a blocking object wait, I/O, or another thread.
Do **not** conclude which exact instruction is at fault without further
binary-level evidence. `GetThreadTimes` does not stop game threads
or modify any executable instructions.

## Issue #26: opt-in 3dfx fog isolation

The dark-horizon report does not yet isolate the cause. The supplied December
22 log (14:09:29) is from Matrox MSI95, not the Glide session; the screenshot
alone cannot distinguish fog from depth, vertex lighting or the source art.

Use the same 3dfx mission, camera, position and graphics settings for both
passes, with `[Debug] Log=1` in the fix INI. From the 3dfx installation root:

```bash
SCORCHED_GLIDE_FOG_TRIAL=observe WINEDEBUG=-all wine ScorchedPlanetFix.exe
SCORCHED_GLIDE_FOG_TRIAL=off WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

Save the runtime log and screenshot separately each time. The launcher
inherits the temporary environment variable. The GameFrame shader keeps
normal fog in `observe` and bypasses fog alone in `off`. The requested Glide
mode, effective shader mode, color and table range are reported once per
encountered shader mode as `SCORCHED_FOG_TRIAL`. No state, gamma, depth,
combiner, game file or Matrox change. Unset the variable to restore normal
operation. If the dark area is unchanged, inspect depth/clip or iterated
vertex lighting next; if it changes, investigate fog semantics against a
reference instead of leaving fog disabled. This is diagnostic only.

### Follow-up: classify the residual black horizon (December 23)

The A/B screenshots show that disabling fog reveals more terrain and
buildings, but a solid-black distant band remains. The off-mode 3dfx log
`ScorchedPlanetFix(20261222-142303).log` confirms requested table fog
(raw mode 2), an effective mode of 0, black fog colour and table values
7..255. This proves fog contributes to the darkness, not that GameFrame's
fog is incorrect. The Matrox reference also has dark distant scenery, so
do not assume that removing black terrain is an authentic correction.

To isolate the remaining dark fragments, start the **3dfx** installation
with `[Debug] Log=1` and the diagnostic below. It keeps normal fog and the
original geometry, depth, alpha and chroma operations. The game framebuffer
is deliberately false-coloured, including any black elements in menus/HUD;
this is not a proposed appearance or a replacement for the reference art.

```bash
SCORCHED_GLIDE_HORIZON_TRIAL=classify SCORCHED_GLIDE_FOG_TRIAL=observe WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

- **Green:** nearly black RGB after fog, but brighter before fog.
- **Yellow:** nearly black RGB before fog, with a dark sampled texture
  selected as the colour combiner's other source.
- **Magenta:** nearly black RGB before fog from another source (for example
  iterated/constant colour, its modulation by a texture, or a combiner).
- **Cyan:** marks an otherwise black game buffer clear, so a region of cyan
  may indicate that no opaque scene fragment covered that cleared region.
- **Remaining black:** not classified; possible blend, LFB/presentation,
  previously retained buffer data, or other output. The classification is
  performed before blending; it is not an authoritative pixel provenance map.

If cyan or unexplained dark regions remain, a second diagnostic compares
against the previous fog-off pass, with depth comparison forced to ALWAYS
only where depth testing was requested by the game. It intentionally breaks
occlusion; use only for diagnosis, never as a correction:

```bash
SCORCHED_GLIDE_HORIZON_TRIAL=depth-always SCORCHED_GLIDE_FOG_TRIAL=off WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

Capture the same starting position before driving. The log contains one
`SCORCHED_HORIZON_TRIAL` heading and at most 48 distinct fog/depth-related
state samples (combiner, depth, texture and blend). This instrumentation
does not alter Matrox, default fog, default depth test, gamma, saves/settings,
controller layout or the normal 4:3 presentation. Unset the two variables
(or relaunch normally) to restore the normal renderer. Validate the visual
result against the reference before considering any production change.

Local verification against the pinned upstream source: both patch stages
apply exactly; the modified scene GLSL compiles and links in Mesa OpenGL
4.5 using GLSL 1.30 and 1.50. Offscreen fragment tests confirmed unchanged
normal bright pixels, green fogged black, yellow texture black, magenta
other-source black, unchanged alpha and chroma/alpha-test discards.
Full Windows build and physical game comparison remain pending.

### Test C result and source isolation (December 23)

Maintainer test `ScorchedPlanetFix(20261223-045625).log` and screenshot
`image(20261223-045621).webp` from Windows build #803 show green terrain and
buildings with a large magenta band behind the terrain. There is no cyan in
that band. Fog therefore accounts for some dark terrain, but the band is
produced by already-dark fragments, not simply the black buffer clear.
The log contains three distinct fog/depth-related states: all have
depth_mode=0, depth_func=7, depth_write=false; table fog is requested and
black. They include a flat local-constant combiner (cc=[1,0,1,2,0],
texture_used=false, constant=0xFF080808), textured iterated modulation,
and textured constant modulation. These samples do not associate a specific
draw with the magenta area. Do not spend a test on forcing depth comparison
for these depth-disabled draws.

The new source marker is a refinement of the same shader diagnostic:

```bash
SCORCHED_GLIDE_HORIZON_TRIAL=source SCORCHED_GLIDE_FOG_TRIAL=observe WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

Green, yellow, cyan and residual magenta retain their previous meanings.
For near-black before-fog pixels, **blue** now identifies FUNC_LOCAL with
LOCAL_CONSTANT and no inversion (the RGB is directly supplied by the
game, not a texture/vertex-light calculation). Orange identifies a
texture modulated by a near-black constant, red a texture modulated by
a near-black interpolated vertex colour. Bounded state telemetry includes
distinct dark flat RGB values and logs SCORCHED_HORIZON_FLAT. The proposed
mode only identifies the source; it does not change ordinary rendering.
The earlier classify mode is retained. The shader compiled and linked on
Mesa in both GLSL 1.30 and 1.50; local offscreen tests exercise all added
colours, including flat RGB(8,8,8) with/without fog, unchanged ordinary
RGB and alpha, and unchanged alpha/chroma discard. A physical screenshot
is still needed. If blue confirms a native dark constant, a reference
renderer comparison (or a deliberately optional enhancement, clearly not
a compatibility fix) is preferable to silently changing the game's colours.


### Test D result and optional atmosphere enhancement (December 23)

Maintainer test `ScorchedPlanetFix(20261223-051200).log` and screenshot
`image(20261223-051139).webp` from build #804 show the distant band in
blue, confirming a native flat dark RGB source (rather than a black clear
or missing geometry in that band). The fog-enabled state matches the
flat constant RGB(8,8,8) and the two textured modulation states from
test C. A Voodoo reference has not been established, so this is not
evidence that the original renderer should render a brighter horizon.

An explicitly optional aesthetic enhancement is now controlled by the
root INI:

```ini
[Features]
; Experimental 3DFX-only distant fog and horizon enhancement
Enhanced3DFXAtmosphere=0
```

Set to 1 and restart for the A/B comparison. Use the ordinary launcher
without either diagnostic variable (false-colour horizon diagnostics
take precedence over the enhancement). Existing INIs gain the missing
key on a normal verified launch and preserve existing settings. Both
editions expose the key, but only the GameFrame launcher passes it on.

The first experimental preset uses a restrained, slightly warm neutral
haze (RGB 48,35,30) and a squared native table-fog factor. Only matching
black table-fog world states are affected; fog curves remain monotonic,
and fully fogged textured surfaces converge to the same colour as the
matched flat distant band. No gamma, depth, blending, alpha, chroma,
HUD or LFB presentation changes. The target colour is fixed, chosen for
the observed starting mission; it is not sampled dynamically from sky
textures, and other planets need visual validation. Default off.

With `[Debug] Log=1`, the renderer logs `SCORCHED_ATMOSPHERE enabled=1`
and a bounded first match for `flat_horizon` and `textured_world`. Local
Mesa OpenGL 4.5 / GLSL 1.30 and 1.50 checks passed, including original
pixels, full and intermediate fog, flat horizon, non-fog draw, missing
texture, chroma and alpha-test cases. Rust configuration and world-state
unit tests are included for Windows CI; physical game testing is pending.


### Follow-up: isolate the two enhancements (December 23)

Build #805, signature `83f18ea8`: the first enabled screenshot
(`image(20261223-053741).webp`) showed a much more natural distant
horizon. The maintainer subsequently reported vehicle movement blocking
and animation trails. Logs `ScorchedPlanetFix(20261223-053704).log` and
`ScorchedPlanetFix(20261223-054629).log` confirmed both matching states,
with continued game frames and controller sampling and no reported GL
error. The reference run `ScorchedPlanetFix(20261223-055346).log`
confirmed `enabled=0`; the maintainer reported neither symptom in that
run. The association warrants isolation, not a proven shader cause for
the movement problem.

This build moves the option to its own renderer namespace:

```ini
[3DFX]
EnhancedAtmosphere=0
```

The previous `[Features] Enhanced3DFXAtmosphere` is read and migrated
without changing the value; a canonical `[3DFX] EnhancedAtmosphere`
takes precedence. Unrelated features/settings stay untouched.

For both diagnostic launches, set `EnhancedAtmosphere=1` and
`[Debug] Log=1`. The two flags select **one** unchanged treatment each
with the same state predicates, fog curve, haze colour and per-draw
uniform update as build #805. Neither flag bypasses the INI switch.
Unset earlier fog/source diagnostic variables:

```bash
env -u SCORCHED_GLIDE_FOG_TRIAL -u SCORCHED_GLIDE_HORIZON_TRIAL SCORCHED_GLIDE_ATMOSPHERE_TRIAL=horizon-only WINEDEBUG=-all wine ScorchedPlanetFix.exe
env -u SCORCHED_GLIDE_FOG_TRIAL -u SCORCHED_GLIDE_HORIZON_TRIAL SCORCHED_GLIDE_ATMOSPHERE_TRIAL=fog-only WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

With the first, the flat dark horizon receives the haze tint but native
terrain fog is unchanged. With the second, only textured-world fog is
modified and the native flat horizon remains dark. The resulting mixed
appearance is intentional for diagnosis. Log mode must be
`HorizonOnly` or `FogOnly`, respectively; only the corresponding
state should match. Check each for vehicle blocking and animation trails
in the same scene under the same controller settings. Without an explicit
trial, the old combined behaviour remains selectable but unvalidated;
keep `EnhancedAtmosphere=0` for normal play. The 3DFX and Matrox
renderers, input bindings, and 4:3 presentation are otherwise unchanged.

### Test H: isolate stale colour-buffer contents (December 23)

Test F (horizon-only) was rejected: the maintainer reported blocked movement
and grey bird/building shadows, so the flat-colour predicate is too broad.
Test G (fog-only, signature `bf11c546`) was also rejected: the supplied
23-second recording shows persistent explosion rings and debris, frozen
patches of scene, metallic tile patterns and black gaps. The cockpit still
updates. Its accompanying log confirms `FogOnly` and the textured-world
match, no reported GL error, and `clear:0` throughout the sampled mission
intervals. A native no-clear frame can be legitimate if geometry covers
it completely; the log alone does not establish a renderer bug or
a causal connection to the RGB-only atmosphere change.

Test H repeats G with exactly one additional, explicit diagnostic:
clear the **back colour buffer only** to black before the first drawing
command per swap while the verified game phase is 2. A native clear
or earlier drawing command consumes the opportunity; do not erase
the front buffer, change the depth buffer or alter the shader treatment.
Use the same INI values as G (`[3DFX] EnhancedAtmosphere=1`,
`[Debug] Log=1`):

```bash
env -u SCORCHED_GLIDE_FOG_TRIAL -u SCORCHED_GLIDE_HORIZON_TRIAL SCORCHED_GLIDE_ATMOSPHERE_TRIAL=fog-only SCORCHED_GLIDE_FRAME_CLEAR_TRIAL=color WINEDEBUG=-all wine ScorchedPlanetFix.exe
```

Look for `SCORCHED_FRAME_CLEAR_TRIAL color_clears=...` in the session log
and repeat the same mission through the late combat scene. If trails
become black gaps, old colour pixels were involved but new geometry
still fails to cover the screen. If trails remain, investigate the
draw stream/textures instead. If the scene is entirely correct, repeat
the comparison before treating a forced clear as a fix. Keep atmosphere
disabled for normal play; clearing without the environment variable
remains exactly as the game requested. Do not infer a movement/physics
fix from this visual test. No Matrox or control changes.

## Gameplay performance budget (2026-12-25)

The owner's 3dfx session `1798188664352107300-26728` (launcher
signature `2.0.2-617ea85f`) confirms New Game no longer has the
multi-second wait. The original AMD OpenGL presentation is 640x480 to
1280x960. EnhancedAtmosphere is off. Main menu returns to 58.8 FPS,
while mission samples (frames 600 through 4400, 100-frame intervals)
range from 19.7 to 42.6 FPS; the time-weighted rate is about 28.0 FPS.
The first 19 intervals average 35.4 FPS and the last 20 average 23.4 FPS.
The asynchronous render thread reports only 6–16% busy time during
these mission intervals; this is not GPU utilization and does not
exclude synchronous Glide calls or waiting on the renderer. The two
outside-swap stalls at frames 2508/2509 also show game-thread CPU time
near the elapsed wall time. These observations motivate measurement,
not another speculative timing or physics patch.

With `[Debug] Log=1`, the existing swap timers now additionally
report `SCORCHED_FRAME_BUDGET` every ~2 seconds (or 240 frames).
Each interval includes matched completed game-thread swap cycles,
excluding the first swap without a prior timestamp:
- `outside_swap_ms`: time between returning from a swap and entering
  the next; includes game code, other Glide API calls and waits.
- `inside_swap_ms`: measured swap body, partitioned into `pad_ms`
  (input tick), `queue_flush_ms` (push/flush), `limiter_ms` (frame cap)
  and `other_inside_ms` (remaining work, including LFB and movie pump).
- `game_thread_outside_cpu_ms` / `game_thread_inside_cpu_ms`: CPU
  time of the calling game thread, measured with the existing Windows
  thread counters. Report None if any CPU sample is unavailable;
  CPU counter granularity means small per-frame values are approximate.
- `frames`, `elapsed_ms`, `fps`: matched interval totals.

No new INI key: this is diagnostic-only under the existing Log setting.
There are no changes to frame pacing, joystick handling, rendering,
game executable, or Matrox. Reproduce the same mission for ~2–3 minutes
with FPSLimit=60 / ShowFPS=1 / Log=1 and send the new renderer log.
A separate Log=0 repeat with the on-screen FPS can later quantify logging
overhead if needed. Low render-thread occupancy alone must not be used
to infer the specific game function causing the regression.

## Gameplay CPU localization: synchronous Glide API sampling (2026-12-25)

The owner's follow-up 3dfx session `1798189415561691800-35204`
(signature `2.0.2-5e47b11e`) contains 76 complete mission budget
intervals, 5297 frames in 153.161 seconds (34.6 FPS; range 25.0–44.2).
Approximately 99.5% of wall time is outside the swap body and the
calling thread accounts for approximately 99.6% of elapsed CPU time
(one logical core, subject to Windows thread-counter granularity).
Average per frame: 28.78ms outside swap, 0.13ms inside swap, 0.083ms
input tick, 0.006ms measured queue flush and zero measured pacing.
This establishes a CPU-bound game thread, not a blocking swap or FPS
cap. It does NOT distinguish native game computation from synchronous
Glide API work on that same thread.

One specific candidate: the render-thread probe records roughly 60
LFB images per mission frame. The pinned GameFrame early LFB write
pointer capture searches the entire logical framebuffer for modified
marker pixels and clears the staging buffer for each outstanding
write. If many of these images use this path rather than direct
rectangle writes, the repeated full-buffer scans may dominate.
Measure before optimizing; don't change the marker/texture/alpha/
depth semantics or the original executable.

Under existing `[Debug] Log=1`, the new `SCORCHED_API_BUDGET` line
samples one complete inter-swap interval in four, on the same thread.
The other three are retained as an overhead/reference check. A
guard around each exact pinned exported Glide API (except
grBufferSwap) measures its outermost inclusive wall time. Nested
exported calls are not double-counted. The categories are draw, LFB,
readback, texture, state, query, other. On the sampled intervals only,
`lfb_capture_us` and `lfb_capture_calls` record actual outstanding
LFB buffer captures, including marker scan/conversion/clear and queuing;
`lfb_scan_pixels` counts the logical pixels examined in these captures.
The capture total is an overlapping subset of `api_us`, not another
additive API category. Compare sampled and unsampled average outside
time; compare API time against sampled outside time. No timers run in
the exported calls when logging is disabled. No debugger, thread
suspension, executable modification, new user setting, rendering or
input behavior change. Repeat a 2–3 minute 3dfx mission with Log=1
and the existing FPS settings.

## Exact SIMD early-LFB marker scan (2026-12-25)

Session `1798190207597976800-4152` (signature `2.0.2-aa0ac95e`):
133 complete mission intervals, 1848 sampled frames and 5543 unsampled.
Average sampled outside-swap time 36.52 ms, unsampled 36.26 ms.
Synchronous APIs 35.35 ms/frame; LFB captures alone 34.92 ms/frame
(95.6% of sampled outside-swap time), 74.35 captures and 22.84 million
logical pixels per frame. Draw, texture and state API time is negligible
in comparison. Mission average 27.42 FPS; this is not a controlled
comparison with the prior mission.

Use AVX2 or SSE2 (runtime CPU/OS detection) for locating the exact
unswizzled LFB marker bounds, with the original scalar path on unsupported
CPUs, swizzled writes or invalid dimensions. 16-bit compares the whole
word; 32-bit ignores the upper 8 bits exactly as before. Stride padding,
unaligned data and partial vector tails are handled explicitly. The
existing RGBA conversion, unwritten-pixel alpha, lower-left origin,
buffer reset, queue, frame limit and game EXE are unchanged. Matrox
does not use this wrapper. Unit tests compare exact exclusive bounds
against the scalar calculation on sparse, dense, empty, edge, padded,
unaligned, alpha-only and deterministic randomized inputs.

Diagnostic `SCORCHED_LFB_SCAN backend=Avx2|Sse2|Reference` identifies the
chosen backend. To compare the original scan path within the same build:
set PowerShell's `$env:SCORCHED_GLIDE_LFB_SCAN = "reference"` before
launch; remove it with `Remove-Item Env:SCORCHED_GLIDE_LFB_SCAN` for the
default automatic path. No new INI option. Compare the same mission with
Log=1, ShowFPS=1, FPSLimit=60, and unchanged other settings. Check the
HUD/radar, effects, and menus; compare sampled capture time and actual FPS.
This change does not yet optimize RGBA conversion or buffer clearing.

## Read-only 1.06 ground-motion trace (2026-12-25)

The optimized LFB path restores CPU headroom, but the same build reports
ground steering/motion and HUD regressions at higher actual frame rates.
The 50 FPS trial averaged about 49 FPS. Do not equate render throughput
with simulation correctness or alter the global clock yet.

The two examined 3dfx 1.06 layouts use a shared normalized elapsed-time
float (approximately 12 times elapsed seconds), a 0x160-byte entity table
and a distinct player index. The native joystick command handler gates
axis updates on player state and two other fields. An opt-in read-only
trace checks the original timer, entity loop, current-player access,
command gate and command store anchors, and refuses unknown/relocated
layouts. The original executable and all simulation/rendering paths
remain unchanged. Matrox is not supported by these anchors.

With [Debug] Log=1 and PowerShell
`$env:SCORCHED_PHYSICS_PROBE = "1"`, the existing outer game-thread
boundary records at most one sample per 100 ms of mission gameplay.
The line includes elapsed wall time, native joystick poll counter and
last delivered axes/buttons, input mode, player index, normalized time
step, callback RVA, raw player state/command/gate fields and position/
orientation components. Floats are reported as lossless IEEE-754 hex;
raw field offsets are intentionally not given speculative semantics.
The report's id is the sample sequence; held is the pad ID, pressed
is the SDL held mask and released is the most recently observed focus
flag. A matrix=0 marks an unavailable position/orientation read.

Use the same 3dfx 1.06 installation, controller, terrain/slope and
settings (EnhancedAtmosphere=0, automatic LFB scan) at FPSLimit=30 and
60. Keep acceleration and one steering direction held for several
seconds on approach to the slope and during any block, then attempt
the opposite direction and take off. Include the logs of both sessions,
noting HUD anomalies. If possible compare keyboard separately after the
controller trial. End the diagnostic by removing the environment
variable; no persistent INI setting is introduced.

Local harness checks confirmed both examined language layouts and the
alternate EN/ES/IT executable, rejection of Matrox and mutated command
anchors, sample rate limiting and opt-in behavior. Actual Windows/Wine
runtime behavior is still to be verified.

## Short world-update cadence trial (2026-12-25)

Same build A/B, 1.06, no atmosphere correction. Full level 1 at 30 FPS
(29.73 measured) passes even on slopes; the 60 FPS run (58.68 measured)
is abandoned because ground movement, birds and bonus positions are
abnormal. Normalized ground delta medians 0.4028 vs 0.2039. The bottom
quartile of observed horizontal speed under held acceleration with fresh
native polls is 0.473 vs 0.0745 game units/second; native control gates
remain clear. This is observational (different driving routes).
The ground integration loop truncates delta * 8.333333 to an integer,
so at these medians it uses three vs one integration passes. That
could explain a ground-specific discontinuity, but is not enough to
explain the other entities or prove the cause.

Trial: opt in with `SCORCHED_PHYSICS_CADENCE=1`. The two verified 3dfx
layouts have a phase-2 native world dispatch after elapsed-time
calculation and absolute clock advancement. Coalesce only normalized
positive steps below 0.25 (approximately 20.83 ms); run the original
world update once the accumulated step reaches that threshold. At a
steady 60 FPS this results in approximately 30 world updates per
second using the original total elapsed time, not a doubled clock or
a 30 FPS rendering cap. At 30 or 45 FPS ordinarily no coalescing.
Restore the original frame delta when returning. Do not change the
native timer, absolute time, menu/video path, existing FPS cap, Glide
state, atmosphere, input mapping, or disk executable. Bypass replay/
recording, pause and non-mission paths; discard pending fractional time
on detected clock reset or phase transition. The patch checks the
existing physics anchors, exact dispatcher and case-2 table entry,
callee prologue and native pause guard before changing only the CALL
displacement in the loaded image. Matrox is excluded. Logging records
`physics_cadence_installed` and per-second calls, skipped, merged,
bypassed and max normalized step in IEEE-754 hex. Also keep
`SCORCHED_PHYSICS_PROBE=1` for direct comparison.

With FPSLimit=60, EnhancedAtmosphere=0 and unchanged native gamepad and
automatic LFB scan, test 1–2 minutes of the same first mission: ground
slopes, steering, takeoff/landing, birds, falling bonus objects, HUD
and mission timer. Stop immediately on regressions. Use
`Remove-Item Env:SCORCHED_PHYSICS_CADENCE -ErrorAction SilentlyContinue`
before launching to revert to ordinary simulation. This is a
diagnostic isolation of simulation cadence, not a final fix: object
motion may still update at about 30Hz with 60Hz display, and short
input transitions and HUD behavior must be checked.

### Save-thumbnail correction (3dfx only)

Four user-provided V2 saves contained 4096 identical RGB565 pixels (0x0821)
in their 64x64 thumbnail at offset 21. The result was also observed at
30 FPS, with the simulation trial disabled. Both known 1.06 executable
families are qualified by exact native thumbnail resize callsites and the
original scaler prologue. The original resize runs first; only the
observed uniform 0x0821 result in the native 64x64 RGB565 thumbnail buffer
is eligible for recovery. On the game thread, read the preceding mission
front buffer using GameFrame's existing synchronous RGB565 readback and
sample it at 64x64. Reject empty, uniform, non-mission or unexpected
readbacks. No per-frame readbacks, save format changes, or Matrox
rendering changes. No rewriting of existing save files.
The logs report `save_thumbnail_installed`, `save_thumbnail_recovered`,
or the reason for retaining native output.

Two subsequent V2 saves contained complete RGB565 mission thumbnails. A
software reinterpretation as ARGB1555 reproduced the observed green and
transparent image. The unsuccessful render-side texture matching trial was
removed. The replacement qualifies both 3dfx 1.06 executable families'
native menu preview-load callers, 16-bit loader branch and save-preview
blit caller. Convert only the relevant 64x64 tile in the 128x128 16-bit
menu atlas from RGB565 to opaque ARGB1555. When saving, use the unmodified
RGB565 source pixelmap to update only the display tile; the original save
serializer continues to read the source. When loading from disk, the native
loader writes the unconverted RGB565 words into the tile before conversion.
Refuse unexpected pointers, dimensions, pitch or non-writable memory; leave
uniform legacy thumbnails unchanged. Log `save_preview_installed`,
`save_preview_loaded_1555` or `save_preview_created_1555`, with slot and
pre/post FNV-1a hashes. No per-frame GPU readbacks or file reads are introduced.
Matrox does not compile these 3dfx-only hooks.

Validated on Windows with build 1e48b17b (2026-12-25): the two previous
test saves displayed complete thumbnails, a new save produced its own
complete thumbnail and the log confirmed matching creation/reload hashes.
The original uniform thumbnails remain unrecoverable without resaving
from gameplay. Enable the correction by default; no environment variable
is required. For diagnostics only, set `SCORCHED_SAVE_THUMBNAIL=0` to
disable both hooks, or remove that override to restore the default.
The alternate FR/DE binary was statically qualified; in-game testing of
that variant and Wine remains outstanding.

## Ground-only substep correction (2026-12-26)

Test N at FPSLimit=60 with EnhancedAtmosphere=0 and the short world-update
cadence trial passed the ground movement test, but presented approximately
48 FPS. The frame budget showed almost all elapsed time outside swap,
with almost no limiter wait. The coalescer was skipping tens of thousands
of dispatch calls per second, so it is not a suitable permanent solution.

Test O isolates the native ground integrator. Its positive substep count
is calculated by truncating the normalized delta multiplied by 8.333333.
Typical observed counts are 3 at 30 FPS, 2 at 48 FPS and 1 at 60 FPS.
When the count is exactly one, the hook returns two instead, only
in an ordinary phase-2 mission outside pause/demo/recording. The existing
native integrator divides the delta by the count and restores it after
the loop; the world update, clock, render cadence, and other callers of
the original x87 conversion helper are untouched. Counts of zero, two
or greater, and negative values are untouched. Both 1.06 language
layouts and the factor, conversion target, count store, divide/restore
sequences and original converter ABI must qualify before the Call
displacement is changed in memory. Unknown layouts fail closed. Matrox
does not compile the hook.

Validated on Windows by the user with build beb42f26 (test O, 2026-12-26):
the first continuous mission ran for 465.8 seconds and entered the native
end-of-mission phase. Across 259 mission frame-budget intervals, the
median was 58.7 FPS, compared with 48.0 for test N. The lower quartile
of horizontal ground speed with acceleration held and fresh native
input polls was 0.4604 game units/s, close to the 30 FPS reference
(0.4730) and substantially better than the uncorrected 60 FPS run
(0.0744). Routes are not identical; this is observational. The user
validated vehicle mobility, bird speed and graphics. The native
elapsed-time calculation and exact qualified callsite are unchanged.

Enable this correction by default on the two recognized 3dfx 1.06
families. No user setting or diagnostic logging is required.
For diagnosis, `SCORCHED_GROUND_SUBSTEPS=0` disables the correction.
The older `SCORCHED_PHYSICS_CADENCE=1` remains an explicit diagnostic
and suppresses the default correction to avoid stacking the hooks.
Remove both overrides for normal play. The fog/horizon correction is
independent and remains disabled by default. Matrox is unchanged.
The FR/DE layout was statically qualified; in-game FR/DE and Wine
validation remains outstanding. The default 60 FPS path is validated,
not an assertion that all simulation is independent of every FPS cap.

### Tests I/J: distinguish flat horizon geometry from local shadows

The controller/save work and the later timing corrections have been validated
independently. Do not mix those changes with another aesthetic atmosphere
trial. The previous flat RGB(8,8,8) state predicate also matched shadows, so
changing its constant colour is not safe. The Glide 2.4 reference (grFogTable
and guFogTableIndexToW) agrees with GameFrame's table-index knot positions and
fog blend; this does not establish hardware-exact interpolation or prove a
compatibility fault. Reference:
https://www.bitsavers.org/components/3dfx/Glide_Reference_Manual_2.4_199707.pdf

With the normal 60 FPS settings, `[3DFX] EnhancedAtmosphere=0` and
`[Debug] Log=1`, test from the 3DFX installation in PowerShell:

```powershell
Remove-Item Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL, Env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_HORIZON_TRIAL = "flat-fog"
.\ScorchedPlanetFix.exe
```

Save one screenshot at the opening of mission 1 and one near a clearly
visible bird/building shadow. If useful, repeat from the same positions with
`$env:SCORCHED_GLIDE_HORIZON_TRIAL = "flat-w"`. The first test labels the
actual fog-table opacity; the second labels the eye-space W derived from
the same reciprocal-W input used by the GameFrame shader.

| Debug colour | Flat-fog (0–255) | Flat-w |
| --- | --- | --- |
| Red | <64 | <16 |
| Orange | 64–<128 | 16–<64 |
| Yellow | 128–<192 | 64–<256 |
| Green | 192–<230 | 256–<1024 |
| Cyan | 230–<250 | 1024–<4096 |
| Blue | 250–<254.5 | 4096–<16384 |
| Magenta | >=254.5 | >=16384 |

Only the exact previously matched flat black-table-fog constant state
receives a marker. Restoring the uniform to zero for every other state
prevents it leaking into textured terrain, other effects or UI. Neither
mode changes clears, alpha/chroma tests, depth state, geometry, movement,
timing or the ordinary/default atmosphere. The colours are diagnostics,
not a proposed appearance or a proof of geometric provenance. Some
shadows may use other state, so an uncoloured shadow is not a measurement.
The log contains `SCORCHED_HORIZON_TRIAL mode=FlatFog` / `FlatW` and up to
four distinct `SCORCHED_HORIZON_DISTANCE` native fog tables.

Restore ordinary output:
```powershell
Remove-Item Env:SCORCHED_GLIDE_HORIZON_TRIAL -ErrorAction SilentlyContinue
```

If the horizon and shadows occupy distinct fog/distance ranges, an
optional selective enhancement can subsequently be tested at the measured
boundary. If they overlap, use native draw provenance or a reference
capture instead of tuning an arbitrary colour/depth cutoff. No production
change should be enabled from this test alone.

Local verification on the exact pinned GameFrame files: all four relevant
patch stages applied, Python syntax passed, actual scene shaders compiled
and linked on Mesa with GLSL 1.30 and 1.50; 17 synthetic fragment
checks passed (both seven-band palettes, two default-output samples and
the previous source marker). Windows CI and physical screenshots are
needed to validate the complete integration.

### Test I result / tests K and L: selective far-fog enhancement

December 26 Windows playtest (`ScorchedPlanetFix(20261226-113031).log`,
FlatFog, EnhancedAtmosphere=0): the horizon band was cyan (fog 230..<250),
while visible nearby building shadows and some bird fragments were red
(fog <64). The native table was the same black fog profile, starting at
7 and saturating at 255. The screenshots establish separation for those
particular positions, not all distant shadows or other levels. Typical
in-game telemetry stayed near 59 FPS; no timing changes are involved.

Retain the original fog opacity and blend towards the previous warm
haze RGB(48,35,30) only for high-opacity fog: exact original colour up to
192/255, smooth transition from 192 to 230/255, full haze fog colour
at 230/255 and above. This is a proposed optional visual enhancement,
not a demonstrated Glide accuracy fix. It preserves the native texture
contribution and does not change alpha, depth, clears, geometry, gamma,
input, or game timing. Nearby flat shadows in the measured red band
are untouched; distant shadows may blend into the same haze naturally.
The same previously observed three world-state predicates constrain the
correction; other draws stay native. No default setting changes.

For the coherent far-horizon + textured-world comparison (test K),
with `[3DFX] EnhancedAtmosphere=1` and `[Debug] Log=1`:

```powershell
Remove-Item Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
.\ScorchedPlanetFix.exe
```

Look for mode=FarWorld and matched=far_flat / far_textured.
Check the starting horizon, approach a building (including its shadow),
watch birds, and drive and fire for several minutes. Compare against
EnhancedAtmosphere=0. If the combination appears problematic, test L
uses the same ramp on flat geometry alone, with
`$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-horizon"`.
This isolates far flat geometry while keeping textured-world fog native;
a visible seam is possible. It is not expected to improve all dark hills.
The earlier modes are retained for diagnostic comparison, not validated
as defaults. Restore EnhancedAtmosphere=0 when done.

Local verification: exact pinned source patch anchors, Python syntax, scene
shader compile/link in GLSL 1.30 and 1.50, the prior 17 synthetic fragment
checks and 53 additional selective fog checks (bit-identical nearby output,
transition and endpoint colours, texture contribution, alpha/chroma,
fog-free and texture-disabled paths). Physical K result: the horizon was lighter and the nearby shadows were
not recoloured uniformly, but the vehicle still exhibited the known
ground-motion fault. A subsequent run with EnhancedAtmosphere=0
reproduced that fault; test O then corrected it independently at 60 FPS.
The remaining visual result needs independent validation on that baseline.

### Test P: repeat the selective horizon on the validated physics baseline

Merge the 60 FPS ground-substep correction (#80) into this branch without
altering the previously built far-world shader/matching predicates.
This isolates the outstanding atmosphere validation rather than introducing
another change to the fog ramp, render depth, or engine timing.
Use FPSLimit=60, EnhancedAtmosphere=1, Log=1 in their existing INI sections.
In PowerShell:

```powershell
Remove-Item Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
Remove-Item Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

The runtime must report `ground_substeps_installed` and
`SCORCHED_ATMOSPHERE enabled=1 mode=FarWorld`. Start mission 1 at the
usual viewpoint, compare the horizon and nearby shadows, then test steep
slopes, flight, birds, moving effects, and save preview. Maintain a few
minutes of gameplay and report the FPS. Normal play, no diagnostic
colouring, no depth/clear experiments. The optional enhancement still
defaults to off and no source/geometry shadow redesign is included.
If a visual defect appears again, separate a far-horizon-only trial from
the far-world trial on this same physics baseline. Shadow softness and
additional levels are separate future work.

### Test Q: isolate and attenuate candidate native shadow projections

Test P (Windows, 2.0.2-048308c4, December 26 log 230833) logged both
far-world atmosphere paths and the default ground-substep correction.
Over 182.8 seconds of phase 2 the weighted FPS was 58.7, median 58.8;
after the entry interval all 90 intervals were 58.3–59.1 FPS. Visual
acceptance of the horizon is still separate from this experiment.

Unlike SpiderMan2k2Fix's animated-mesh coverage mask, Glide already receives
projected triangles in screen coordinates. First check whether native
near-flat primitives are usable as shadow geometry before intercepting
caster meshes or generating a new mask. The Test I flat-state/fog
classification is **not** known to be exclusive to shadows: visible
bird fragments also used it.

Add two explicitly opt-in modes in one build, on the Test P branch. No
production DynamicShadows INI setting yet. Only mission phase 2, triangle
batches targeting the back buffer, the exact previously observed flat
RGB(8,8,8) state, native black table fog and untextured shader output.
Do not affect diagnostic false colours. The per-batch uniform is reset
to zero on ineligible batches, including primitive/phase switches.
The native source-alpha blend is retained. The hide mode discards
only surviving fragments with native table fog <64; attenuation scales
the already-tested native alpha by 96/255 up to fog 64, smoothly restoring
native alpha over fog 64..128. Far fragments (>=128) are bit-identical;
no geometry, extra pass, depth/clear or engine timing changes. This is
not a soft-edge mask yet. Native framebuffer alpha can differ on affected
fragments, and overlapping projected triangles can still accumulate
opacity. If birds or anything other than shadows disappear/become
translucent, reject the predicate and establish native draw provenance.

Use FPSLimit=60, EnhancedAtmosphere=1, Log=1 in their existing INI sections.
Keep the baseline and all other settings identical between launches:

```powershell
Remove-Item Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
Remove-Item Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "hide-near"
.\ScorchedPlanetFix.exe
```

Check a building and its shadow up close, a flying bird and its moving
ground shadow, the horizon and vehicle manoeuvrability. Then quit and
repeat using:

```powershell
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "alpha-near"
.\ScorchedPlanetFix.exe
```

The log records mode and first matching **candidate state**, not a
guarantee that a fragment was changed or that a native caster was identified.
Restore native shadows with
`Remove-Item Env:SCORCHED_GLIDE_SHADOW_TRIAL -ErrorAction SilentlyContinue`.
No default behaviour changes. The horizon trial must stay explicit;
the prior legacy INI default mode remains pending independent approval.

Local verification: five exact patch anchors applied to previously
verified GameFrame render files, Python syntax, actual scene shaders
compiled and linked in Mesa GLSL 1.30 and 1.50, 60 synthetic blended-pixel
assertions (hide/attenuate, smooth restoration, native distant values,
texture/fog guards and alpha test). Windows CI and runtime screenshots
must confirm the integrated build; no new native shadow implementation
is claimed.

### Test R: denser, feathered native projection coverage

Test Q2 showed lighter shadows but visible polygon edges and overlaps.
Test R keeps the Q predicate and the exact native geometry, and adds a
third opt-in mode, `soft-near`. A separate native-resolution coverage
texture receives the eligible fragments with MAX blending: overlapping
triangles **within the same contiguous batch** cannot darken one another.
The center opacity is capped at 153/255 (60%, versus Q2's native-alpha
multiplier of 96/255), never more than native alpha, with the original
fog 64..128 transition. A nine-tap bilinear tent filter softens the mask
over approximately 2–3 native pixels. The blurred alpha is composited
once over the world at the original batch's draw position, using dark
neutral RGB(6,6,6), without writing framebuffer alpha. Far fragments
(fog >=128) retain the original pass; the far horizon remains on Test P.
Only the small affected region and a filter guard are cleared on the
mask FBO, not the game's buffers. No readback. The optional program and
FBO have a native fallback, and a per-frame budget (64 batches or three
native screen areas) limits overhead. Logs report mask draws and budget
fallbacks. No physics, input, depth, timing, production defaults, or menu
changes. This is native projected geometry, not a new world-space shadow
system; separate batches may still overlap, and the Q candidate was not
proven exclusive to shadows. Reject visual regressions in birds, world
objects, horizon, or UI; compare performance and ground motion.

With FPSLimit=60, EnhancedAtmosphere=1, Log=1, in PowerShell:

```powershell
Remove-Item Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
Remove-Item Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "soft-near"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Check moving bird shadows, building silhouettes, cross-triangle seams,
steep hills, and FPS. Return to Q2 with `alpha-near` or remove the shadow
environment variable to use native shadows. Do not merge before the
runtime test.

### Test S: native shadow provenance (read-only)

Reject R after the user reported flashing between dense and almost transparent
shadows, distinct hard edges and rotating birds. In R's nine-minute log, at
least 749,000 batches exhausted the coverage-mask per-frame budget; fallback
could therefore alternate with filtered passes. No causal link to bird
rotation is established. S disables all Q/R shadow experiments whenever
`SCORCHED_GLIDE_SHADOW_TRACE=1`, even if a stale trial variable is set.
It retains the existing far-world atmosphere trial and ground substep fix.

At game-thread submission, record the outermost native x86 stdcall return
address for triangle-producing Glide exports, before the compiler prologue.
The ABI, original arguments, and original draw routine are preserved.
Correlate the previously observed flat dark state with native module-relative
callsite, triangle count, draw sequence, bounding rectangle, vertex reciprocal
W and alpha range; one frame per 60 swaps, up to 24 sites/state combinations
per sampled frame. Verify the module before reporting game RVA. No framebuffer
readback, extra renderer draw, shader colour changes, physics or timing changes.
The diagnostic may still add CPU overhead and its x86 thunks need runtime
verification. A caller in shared dispatch is not itself proof of a shadow
caster. Use the logged native RVAs to distinguish horizon, models and projected
shadows before developing a new filter. Do not merge this diagnostic branch.

With FPSLimit=60, EnhancedAtmosphere=1, Log=1:
```powershell
Remove-Item Env:SCORCHED_GLIDE_SHADOW_TRIAL, Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL, Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRACE = "1"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Play briefly near buildings and birds, compare native shadow stability and
bird behaviour, then send the log. This is intentionally not a new shadow fix.

### Test T: resolve the caller above the RenderWare flat-polygon routine

S captured 25,010 candidate triangles over 253 sampled mission frames, all
at the same return address 0x10003C6F. The maintainer's previously supplied
RWDLVOOD.DLL has the exact verified retail hash. Static inspection shows
that address is the return from a shared flat-polygon submission routine
(RVA 0x3A10), not a dedicated shadow function. T passes the original entry
stack pointer as a second diagnostic argument and checks the loaded module's
exact prologue/call bytes before reading the known stack-frame layout.
ReadProcessMemory safely reads the parent at entry ESP+44 and, only for the
specific verified forwarding routine, the outer parent at ESP+56.
Record the polygon's native material identity and two fields already used
by its flat-color combiner. Group by caller/parent/material, not by vertex
alpha; alpha in S was zero because this path uses constant alpha. Additional
bounded main-image stack addresses are explicitly unproven hints, not an
unwind. No read is used to change rendering, geometry, gameplay or timing.
Maximum 64 groups per sampled frame. Native shadows remain selected during
the trace; use the same commands as test S. Do not merge an experiment
without runtime validation. There is still no new shadow effect in T.

### Test U: RGB-only markers from exact native material provenance

T sampled 239 mission frames (15,784 candidate triangles; zero overflow).
The DLL signature matched. The observed EN/ES/IT game return sites grouped
as follows: 0x7F5F8 (6,177), 0x9F3FC (9,408), 0xA1A3A (199). All use
the same flat RenderWare routine. Material fields (255,0) account for
6,954 triangles across the first two sites; this is consistent with the
same black material going through normal or clipped geometry. It is not
yet visual proof of shadow identity. U checks the verified DLL and the
three game-call signatures, then emits a distinct tagged primitive:

- Red: fields (255,0), parent 0x7F5F8 or 0x9F3FC.
- Cyan: fields (49419263,0), parent 0x9F3FC.
- Yellow: fields (255,1052688), parent 0xA1A3A.
- Any unknown site/field combination: native output.

Tags are captured only in mission on the game thread, then carried by the
triangle command. Only RGB after normal fog/alpha/chroma tests changes.
The render thread retains native blend/depth/geometry/order and flushes
only when necessary for the new batch tag. The old Q/R trials are disabled.
All other editions fail closed on mismatched signatures. No game memory
writes or physics changes. Safe provenance reads on all candidate draws
can add CPU cost; keep performance telemetry active. Not a production
shadow fix; do not merge. With Log=1, FPSLimit=60, EnhancedAtmosphere=1:

```powershell
Remove-Item Env:SCORCHED_GLIDE_SHADOW_TRIAL, Env:SCORCHED_GLIDE_SHADOW_TRACE, Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL, Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_ORIGINS = "1"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Capture the horizon, building shadows and birds in a short session, and
share screenshots and log. If red also marks unrelated geometry, continue
isolating the caller rather than shipping a global material filter.

### Test V: soften only verified projected shadow silhouettes

U confirmed red projected shadows beneath birds, civilians, buildings and
rocks. Yellow marked parts of grey bird meshes, not their shadows. U logged
1,057,803 red and 28,045 yellow triangles; no cyan in this session (the
far-world atmosphere path stayed visually intact). Mission-window FPS
averaged 58.65. V accepts red provenance only, with the additionally checked
constant-alpha combiner [2,0,1,2,0]; yellow and any unverified geometry use
the normal path. The diagnostic RGB mode remains separately available.

V draws consecutive certified projections into a private, cleared coverage
mask at output resolution. White opaque coverage unions overlapping
triangles before darkening the scene once, using fixed 72% peak opacity
and a 9-tap tent filter with 1.5 native-pixel sample spacing. It does not
blur the terrain, models, cockpit, or atmosphere. Native framebuffer
operations (including normal geometry, LFB, presentation and readback)
are barriers, and incompatible clip/alpha-write states split runs. The
original alpha-buffer write is reproduced from the unfiltered mask when
requested. There is no per-frame budget fallback, fog threshold or
gameplay/timing patch. Shader/FBO setup failure selects native shadows.
The effect is still experimental: short interleaved runs can increase GPU
cost and shadows in separate runs can overlap. It is not a shadow-map
replacement and the existing native projections determine the silhouettes.

With Log=1, FPSLimit=60, EnhancedAtmosphere=1:

```powershell
Remove-Item Env:SCORCHED_GLIDE_SHADOW_ORIGINS, Env:SCORCHED_GLIDE_SHADOW_TRACE, Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL, Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-soft"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Check density, softened outer contours, movement, flicker, overlapping
shadows, horizon and FPS. No other editions are enabled until their native
call signatures are separately verified. Do not merge before runtime validation.


### Test W: retain V projected shadows, request vertical synchronization

V confirmed the desired shadow appearance with 58.66 mission-window FPS
(58.65 for U). Retain the same provenance, mask, opacity and penumbra
unchanged. Test W adds only the INI setting `[3DFX] VSync=1` (default,
automatically migrated; set 0 to disable). The launcher passes it to the
Glide wrapper, which requests WGL swap interval 1 or 0 after creating
the current context and when moving it onto the game's window. Missing
extension or a rejected request is non-fatal. The log records requested
interval, setter result and reported interval if available. Driver
overrides may take precedence. No changes to the game-thread limiter,
physics, atmosphere, shadow shaders or Matrox path. Wait for in-game
validation before merging.

Repeat V's PowerShell environment, with Log=1, FPSLimit=60,
EnhancedAtmosphere=1, ShowFPS=1 and VSync=1. Compare tearing, frame
rate, controller response, navigation of slopes, bird behavior
and shadow flicker with V. If needed, repeat at VSync=0 after a restart.


### Test X: cap projected-shadow density across interleaved runs

Test W reported dark straight seams inside large terrain shadows. W log
confirms the VSync request was accepted and reported interval 1; measured
mission-window frame rate was approximately 58.73 FPS. The colour and
penumbra were otherwise preferred. The likely cause is that overlapping
projected runs (separated by native draw barriers) were darkened by
successive alpha blends, although each individual run unions triangles.

X adds opt-in `origin-cap`, using the exact same certified geometry,
colour (6/255), peak opacity (0.72) and 1.5-native-pixel filter as V/W.
It caps accumulated filtered coverage at 1 per pixel rather than
multiplying transmittance for each run. A second private RGBA8 target
records the previous RGB result and coverage; a separate result FBO
samples the actual current draw-buffer RGB and resolves only the new
opacity delta. Native draw order, alpha buffer writes, depth and frame
limiter are preserved. RGB comparison invalidates history when a native
draw changes a pixel; same-colour overwrites cannot be distinguished,
and overlapping penumbrae may become slightly denser than their true
geometric union. History resets at frame/clear/drawable boundaries.
There are extra GPU passes and allocation; compare performance.
Unavailable history FBOs use the W per-run path for that resolution.
The old `origin-soft` remains available for an A/B comparison.

With W's INI (VSync=1, EnhancedAtmosphere=1, FPSLimit=60, ShowFPS=1,
Log=1), use:

```powershell
Remove-Item Env:SCORCHED_GLIDE_SHADOW_ORIGINS, Env:SCORCHED_GLIDE_SHADOW_TRACE, Env:SCORCHED_GLIDE_HORIZON_TRIAL, Env:SCORCHED_GLIDE_FOG_TRIAL, Env:SCORCHED_GLIDE_FRAME_CLEAR_TRIAL, Env:SCORCHED_PHYSICS_CADENCE, Env:SCORCHED_GROUND_SUBSTEPS -ErrorAction SilentlyContinue
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-cap"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Check seam interiors up close, shadow edges and overlapping actors,
occlusion by opaque geometry, movement/animation, HUD, FPS and tearing.
Do not merge until validated.

### Test Y: faster capped shadows, same rendering targets

X measured 57.85 FPS in mission (minimum two-second window 44.2),
versus W 58.73 FPS (minimum 50.3). The aim is sustained 60 FPS without
altering simulation, limiter, resolution, VSync, or the shadow style.

Opt-in `origin-fast` keeps the exact X geometry, 72% opacity,
1.5-native-pixel penumbra, per-pixel coverage cap and native draw order.
On OpenGL 4.5+ with valid entry points, it uses an independent
two-colour-attachment framebuffer and glTextureBarrier. The composite
reads each output pixel from the native colour and coverage history
exactly once and writes both outputs in the same fragment, preserving
the alpha buffer. This replaces X's separate resolve, history blit,
native RGB and alpha passes. A separate framebuffer avoids changing
the native buffer's attachment/draw-buffer settings. GL 4.5, shader
and FBO checks select X's portable cap when unavailable; no new
mandatory GL entry points. The existing RGB-history ambiguity for
same-colour overwrites remains unchanged. Log first use as
`fast-path=gl45-texture-barrier mrt=2` and count `fast_runs`.

The local Mesa GL 4.5 synthetic test verified cap saturation, half-mask
joining, alpha preservation/write and replacement of a previously
shadowed pixel by native geometry. This is not a GPU performance
benchmark. Real Windows and Wine testing is required.

Keep X's INI and change only the shadow trial:
```powershell
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-fast"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Compare mission-window FPS (especially near broad overlapping shadows),
shadow seams, occlusion, vehicle climbing/turning and birds. No
automatic change in quality or FPS limit. Do not merge until validated.

### Test Z: exact dirty-page LFB acceleration

Y's single-pass GL 4.5 compositing was active for all logged shadow
runs, but mission average was 56.98 FPS (minimum two-second window
43.8, seven windows below 50). X measured 57.85 FPS (minimum 44.2).
These are separate runs, not controlled identical scenery. In Y's
3,738 sampled mission frames the synchronous Glide APIs averaged
11.61 ms/frame, of which early-LFB captures alone averaged 8.55 ms
(101.5 captures/frame, about 31.18 million logical pixel positions).
The slow windows also show additional draw-side CPU time, not
limiter waiting. Prior AVX2 scanning was already active.

Z adds an opt-in Windows MEM_WRITE_WATCH staging allocation. The
game has the same stable writable pointer, size, stride and marker.
GetWriteWatch locates the actual written pages; only the affected
rows in unswizzled captures are passed through the exact existing
SIMD marker scan. The existing pixel decoding, alpha, origin,
image construction, command order, and capture boundaries are
unchanged. Only touched pages within the original clear prefix
need resetting to the marker. Pages outside the prefix are retained
for later resolution or mode changes. Swizzled/reference scans
retain the old full-scan path; invalid tracking or API failure
disables tracking and falls back to the full scan/reset. No
address-dependent guess about where the HUD is drawn.

Windows tests exercise the actual write-watch allocation, query,
reset, out-of-prefix retention, 16/32-bit bounds and plain fallback.
The `SCORCHED_LFB_WRITEWATCH` counters report the actual dirty-page
extent; `lfb_scan_pixels` is the old logical full-frame accounting,
not the number of pixel positions actually scanned in this mode.
Windows and Wine performance/compatibility remain to be verified
on real gameplay; no automatic reduction in render resolution or
shadow quality, and no FPS limiter, VSync or physics change.

Use Y's INI and same shadow configuration for comparison:
```powershell
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-fast"
$env:SCORCHED_GLIDE_LFB_WRITEWATCH = "1"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```
For the matching baseline, remove SCORCHED_GLIDE_LFB_WRITEWATCH
and restart without changing other settings. Check the HUD, radar,
effects, save thumbnails and the same large-shadow gameplay area.
Do not merge until validated.

### Test AA: narrow bright seams in the mothership's shadow

Z measured 58.84 FPS in mission (58.90 excluding the initial transition
window, minimum 58.4 thereafter). LFB capture time averaged 2.29 ms
versus 8.55 ms in Y. The tester reports only the remaining fine lines in
the large mothership shadow; the screenshot shows light interior seams.
The precise cause is not yet proven: narrow gaps in the projected mask
are a plausible explanation, distinct from X's excessive overlap.

Opt-in `origin-seam` retains origin-fast's verified silhouettes, caps,
72% opacity, 1.5-native-pixel penumbra, draw order, and raw native-alpha
writes. The same nine mask samples already used for filtered coverage
also estimate directional enclosure. Three of four opposite pairs
must have strong coverage before the filter lifts under-coverage;
continuous support avoids distance/size thresholds. At a covered crack
shoulder, conditionally sample beyond deficient tent taps to avoid
leaving a second line beside the original seam. The GL 4.5 fast and
portable cap shaders share this test. No additional GPU passes; fully
covered and entirely empty pixels need no extra samples. The cost of
conditional seam/edge confirmation reads must be measured in game.
No change to LFB, VSync or simulation.
This is a local approximation, not reconstruction of geometry:
wider openings, seams between separate runs, and lines caused by the
terrain itself are not guaranteed to be repaired. Small real enclosed
gaps may be softened as well.

Local synthetic EGL/Mesa checks compiled and linked both baseline and
seam versions of both shaders. The portable composite filled one-output-
pixel horizontal, vertical and diagonal gaps in a 2x-scale mask;
straight axial boundaries, wide gaps, entirely clear and entirely
covered masks matched the old shader. The actual GL 4.5 MRT shader
also resolved the narrow seam and its shoulder to the interior colour
with unchanged native alpha and exterior colour in a synthetic
separate-input test. Real Windows/Wine FPS and mothership rendering
still require validation. Rust unit tests also
cover the directional support rule.

Keep Z settings:
```powershell
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-seam"
$env:SCORCHED_GLIDE_LFB_WRITEWATCH = "1"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```
For A/B, use origin-fast (Z) with all other settings unchanged and
restart. Check the mothership's shadow at multiple viewpoints, small
bird/building shadows, slope behaviour, FPS. Do not merge before
validation.

### Test AB: F12 shadow provenance capture (no rendering tweak)

AA was confirmed active (`origin-seam`, GL 4.5 fast path, write-watch
and VSync enabled). Its post-transition mission windows averaged
58.87 FPS, minimum 58.3; AA did not remove the remaining mothership
lines. Instead of making the per-run filter wider, AB collects evidence
from the actual frame. Use Z's `origin-fast` baseline, without AA's
extra heuristic, and enable the independent diagnostics.

Press F12 briefly while the 3DFX game is focused and the large shadow
is on-screen (preferably stationary). The next frame is captured before
swap and history reset. Only that frame records tagged projected
geometry, with a bounded allocation, and replays its exact union into
the existing private mask. No native drawing or shadow blending is
changed. The BMP in the launcher log folder
(`ScorchedShadow-<timestamp>-<frame>.bmp`) contains four lossless
output-resolution panels:

- top-left: final native scene before presentation gamma/overlay;
- top-right: raw projected coverage union (white = projected polygon,
  black = no polygon), ignoring later native occlusion;
- bottom-left: accumulated filtered coverage in grayscale, magenta
  where a later draw changed the recorded shadow RGB;
- bottom-right: approximate pre-shadow scene, inverted only for pixels
  whose recorded RGB still matches the final RGB.

The history comparison cannot identify a same-colour overwrite, nor
reconstruct original RGB exactly after quantization. This is diagnostic
evidence rather than an automatic line removal. Only the requested
capture frame incurs extra readbacks, replay and file IO. A hitch is
possible; outside a capture the existing shadow and timing paths
remain unchanged.

```powershell
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-fast"
$env:SCORCHED_GLIDE_LFB_WRITEWATCH = "1"
$env:SCORCHED_GLIDE_SHADOW_DUMP = "1"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```
Keep Log=1. Send the original BMP (not a resized screenshot) and log.
Do not merge until the source of the residual seam is established.

### Test AC: resolve the accumulated raw union interior

AB captured both frames 7995 and 8237 at 1280x960 output. In each,
the fine lines are absent from the raw geometry union but are present
in filtered history with unchanged final RGB. In the fully covered
7x7 interior, 2260 and 1947 pixels respectively have positive coverage
below 255; most have exactly 191 (12/16 tent weight). The exact nine
tap union footprint admits 2264 and 1952 pixels. This indicates missing
coverage after individual runs, not a geometric hole in the projected
union. The captures do not identify which interleaved draw or run
boundary causes the partial coverage.

AC is separately opt-in (GL 4.5 fast path only). Keep the existing
per-run R-channel coverage and accumulate the raw union in the
otherwise unused mask alpha channel: clear alpha once per history
epoch, then clear RGB only in each run's guard. Overlapping polygons
write opaque alpha idempotently. Before swap, one bounded MRT resolve
reads the existing scene/history at the same pixel and samples the
raw union (a detached texture). Only a partially shadowed pixel whose
current RGB still matches history, and whose entire original nine-tap
footprint is covered by the union, is topped up to full coverage.
This excludes silhouette edges, zero-coverage pixels, and later RGB
overwrites. Preserve native alpha, the original opacity of 0.72, draw
order and simulation. The history RGB test cannot detect a same-colour
overwrite or distinguish all geometric occlusions. No extra geometry
replay or readback in normal play; one additional bounded GPU pass and
a mask clear per frame. If GL4.5 or shader/FBO support is unavailable,
retain the existing cap/fast path. F12 remains optional and includes
the resolved result in its history panel.

The actual GLSL was compiled and exercised locally with Mesa GL4.5
on synthetic RGBA8 feedback textures (MRT, texture barrier, preserved
alpha and overwritten/zero/full/edge pixels); channel-selective clear
was also tested. Windows live performance and visuals remain to be
verified. AB's active windows (frame ends 6072..8370 excluding the
two capture windows) averaged 57.38 FPS, so do not claim a locked 60.

```powershell
$env:SCORCHED_GLIDE_ATMOSPHERE_TRIAL = "far-world"
$env:SCORCHED_GLIDE_SHADOW_TRIAL = "origin-union"
$env:SCORCHED_GLIDE_LFB_WRITEWATCH = "1"
$env:SCORCHED_GLIDE_SHADOW_DUMP = "0"
$env:SCORCHED_PHYSICS_PROBE = "1"
.\ScorchedPlanetFix.exe
```

Keep Log=1; inspect the mothership shadow and the FPS during the
wave, with ordinary gameplay and no capture. If lines remain, enable
the optional dump for the next run. Do not merge before validation.


### AC validation and consolidation (2026-12-28)

The maintainer approved AC after observing the mothership shadow without
the earlier lines. The Windows test used GL 4.5 MRT, VSync interval 1,
far-world atmosphere and write-watch; 24 complete mission windows
(48.188 seconds) averaged 58.44 FPS, minimum 57.1 and maximum 58.9.
This is not a locked 60 FPS guarantee.

Normal launcher configuration now enables AC through
`[3DFX] DynamicShadows=1` (default), and selects the validated far-world
path when `EnhancedAtmosphere=1` (default remains 0). VSync remains on
by default. Write-watch is normally enabled, with exact full-scan fallback;
the explicit environment override is still supported. Disable either
visual feature in the INI to restore its original path. No new diagnostic
capture or physics probe is enabled by default. Previous experiment
commands are retained above for historical reproduction; remove
trial overrides for the normal configuration. Supported game signatures
and GL fallback remain unchanged. Other editions and Wine still require
live confirmation of the consolidated settings.


### Test AD: isolate limiter wake-up overshoot without accelerating the game

AC's 24 complete mission windows (frames 1122..3937, 2816 frames)
took 48.188 seconds: 58.438 FPS, 17.112 ms/frame versus the 16.667 ms
target. On average 8.306 ms/frame were spent in the game-thread limiter.
21 windows still spent at least 5 ms/frame in the limiter; the three
most CPU-intensive windows spent only 1.13–1.62 ms/frame there.
The limiter previously slept until the intended deadline and then
scheduled the next deadline from its actual wake-up, so scheduler
overshoot could accumulate even when the frame was otherwise cheap.
This is a plausible contributor, not proof that all slow frames are
sleep-related.

AD initially was opt-in. After live validation, precise pacing is the
normal default; only the explicit `SCORCHED_GLIDE_PACING_TRIAL=legacy`
diagnostic override restores the former limiter. The precise mode
sleeps until 800 us before the deadline, then uses a short bounded
spin to reach the original deadline. A frame that is already late does
not wait or catch up. The next deadline is still actual completion plus
the exact same period (ceil(1e9/FPSLimit) ns). No global timer resolution,
thread priority, VSync, render queue, game update, native shadow or
physics changes. A small additional CPU cost is expected; a slow frame
is not made faster by this change. Log windows distinguish scheduler
wake-up lateness from frames already late on entry to the limiter.

Use FPSLimit=60, ShowFPS=1, DynamicShadows=1, EnhancedAtmosphere=1,
VSync=1 and Log=1 in their existing INI sections. Clear previous visual
and physics diagnostic overrides from the PowerShell session. Compare
the same level/start and route, preferably one full mission including
a mothership attack, slopes and flight. Use the same display resolution
and controller. Restart for each mode.

```powershell
# Clear only the old experiment overrides; INI and controller are untouched.
$oldTrials = @(
    'SCORCHED_GLIDE_ATMOSPHERE_TRIAL', 'SCORCHED_GLIDE_SHADOW_TRIAL',
    'SCORCHED_GLIDE_SHADOW_DUMP', 'SCORCHED_GLIDE_SHADOW_TRACE',
    'SCORCHED_GLIDE_SHADOW_ORIGINS', 'SCORCHED_GLIDE_HORIZON_TRIAL',
    'SCORCHED_GLIDE_FOG_TRIAL', 'SCORCHED_GLIDE_FRAME_CLEAR_TRIAL',
    'SCORCHED_GLIDE_LFB_WRITEWATCH', 'SCORCHED_PHYSICS_PROBE',
    'SCORCHED_PHYSICS_CADENCE', 'SCORCHED_GROUND_SUBSTEPS'
)
$oldTrials | ForEach-Object { Remove-Item "Env:$_" -ErrorAction SilentlyContinue }
$env:SCORCHED_GLIDE_PACING_TRIAL = "legacy"
.\ScorchedPlanetFix.exe
# Quit the game, preserve the first log, then:
$env:SCORCHED_GLIDE_PACING_TRIAL = "precise"
.\ScorchedPlanetFix.exe
```

Look at actual FPS and frame stability, controls and bird motion;
retain both logs. SCORCHED_PACING_WINDOW records the summed/max wake-up
overshoot on waited frames separately from work arriving after a deadline,
as well as total final-spin wall time. Compare complete mission windows
from SCORCHED_FRAME_BUDGET rather than transitions, videos or menus.

### AD validation and promotion (2026-12-28)

Windows live tests, same build 2.0.2-934ab8cb with 60 FPS cap,
VSync, selective atmosphere and origin-union shadows active. Excluding
the first pacing window after each mission entry:

| Mode | Mission frames | Time (s) | Measured FPS | Mean wake lateness |
| --- | ---: | ---: | ---: | ---: |
| legacy | 10440 | 177.654 | 58.766 | 348.33 us |
| precise | 29640 | 494.273 | 59.967 | 0.57 us |

244 of 247 complete precise-mode windows reached at least 59.9 FPS.
Two windows dipped to 55.653 and 57.526 FPS; waiting cannot fix workload
overruns. The final spin averaged 0.494 ms per frame. The user approved
merging the validated mode. Default precise pacing uses the same
configured FPS limit, and zero still disables the limiter. No new INI
setting is needed; clear the diagnostic environment override to use
the normal default. The old mode remains available for A/B diagnosis.
Linux/Wine scheduler behavior and other frame caps still need live
confirmation; heavyweight rendering remains a separate optimization.
