# SDL3 gamepad support (development)

Start from the qualified #753 Matrox checkpoint, preserved in PR #75. This stacked branch is independent of further GPU rasterization work; neither that PR nor main is modified. Goal: one installer, shared Xbox/PlayStation semantic controller backend for retail 3dfx and Matrox OEM, native keyboard/mouse preserved, no user-installed dependencies. SDL3 is the sole proposed controller mapping backend (no guessed raw joystick indices).

## Foundation
- A renderer-independent semantic state machine emits held, pressed and released bits, with left stick/D-pad deduplication, opposing direction cancellation, stick/trigger hysteresis, neutral rearming at connect, replacement or focus regain. Thresholds 12000/8000 and 16000/10000 are provisional engineering defaults.
- Win32 x86 adapter loads only a caller-authenticated absolute drive path, resolves SDL3 cdecl functions explicitly, initializes the gamepad subsystem only, manually updates gamepads with events disabled, opens the first mapped controller in SDL enumeration order and keeps it until disconnection. New selection attempts at most every 250ms. No extra thread, SendInput, keyboard messages, game-owned memory access, video/audio subsystem or input delivery yet. The future caller must consume outputs only on successful return and invoke poll/shutdown on the owning game thread.
- Source-only validation workflow tests state transitions and cross-compiles the adapter, with no uploaded artifacts. The adapter is NOT yet linked or initialized by the game. Physical controller compatibility is not claimed.

## Next implementation gates
1. Pin and embed the official Windows x86 SDL3 runtime and its zlib notice in the existing launcher; verify PE32, official archive SHA-256, runtime integrity and safe path. Reuse the proven SpiderMan2k1Fix SDL3 3.4.18 packaging contract (99f2ee6e126d828c5e5b3d20201930f3d16a8c6e147d1de90a59f4ae6df138c9, 994224 bytes); no download at play time. Validate load/init/shutdown with a real runtime and no controller.
2. Connect the same adapter to each renderer's existing game-thread input loop, verify actual foreground ownership, sample and record bounded diagnostic state independent of gameplay. SDL3 initialization failure must leave keyboard/mouse working.
3. Establish actual original action bindings and menu navigation on both editions; no blanket keyboard remapping or globally injected keys. Do not invent native action codes. Verify native controller input is not applied twice. Establish context-specific routing, movement/flight, fire, weapon selection, takeoff/landing, civilian rescue, pause/menu and exit. Protect physical keyboard holds; release controller-owned actions on focus loss/disconnect.
4. Only then enable gamepad gameplay and provide one launcher for combined real-device tests. Test Xbox and DualShock layouts, hotplug and Alt-Tab on native Windows and Wine; first test may combine menu-cursor work. Keep sky quality investigation separate.

No INI, game binaries, renderer, release or published build changes in this foundation commit.

## Pinned runtime staging and lifecycle validation

Reuse the maintainer's SpiderMan2k1Fix packaging implementation at 15f0b0ec, adapted to build-only staging in tools/input. The SDL3 zlib notice is copied unchanged. Verify exact upstream ZIP size and SHA-256, safe ZIP entries, exactly one ordinary PE32 i386 DLL and DLL characteristics; refuse existing staged runtime files. Build CI fetches the pinned asset only from official SDL GitHub releases or official libsdl.org fallback; no runtime network dependency. Synthetic package parser regressions and a real SDL3 x86 Wine lifecycle smoke (two init/poll/quit cycles, reject relative DLL path and duplicate ownership, reject foreign-thread calls) are added. No controller hardware is required for this smoke. SDL3 event settings belong exclusively to the adapter; reject a preloaded SDL3.dll, explicitly quit subsystem and SDL on owner thread before unload, including cleanup on failed SDL initialization. SDL public docs: https://wiki.libsdl.org/SDL3/SDL_Quit and https://wiki.libsdl.org/SDL3/SDL_SetGamepadEventsEnabled. CI-only runtime staging is NOT installer embedding yet; next gate is embedding and renderer hook integration. No uploaded artifacts, no keyboard or renderer changes.

## Launcher embedding and verified provisioning

Foundation workflow #2 succeeded: pinned official SDL3 3.4.18 x86 DLL (2,361,344 bytes) and two real lifecycle cycles under Wine. Windows launcher CI now stages the same authenticated upstream archive and embeds the DLL and unchanged license in the single EXE; release build refuses missing SDL3. Normal verified launches of either edition provision exact bytes into game/SDL3.dll beside the original game executable and graphics DLL, with the upstream notice in docs/SDL3-LICENSE.txt, after the original game audit. Existing contents must match exactly, reparse points/nonregular files refused, exclusive create prevents overwrites, partial files fail closed and leave keyboard/mouse unchanged. No original game file is modified and no runtime download is performed. Unchecked launch, inspect, verify, help, install-only remain unchanged. Unit tests cover exact provisioning/reuse/conflict preservation, incorrect PE architecture and digest, missing game/docs directories, directory collision, actual bundled bytes, and exact layout. state/ is not used for DLLs; an earlier experimental versioned state/ directory, if any, is preserved without loading or deleting it. CI now runs for this stacked branch, with no uploaded launcher unless explicitly labeled. Distributable includes upstream SDL3 license (eight flat files; only one EXE). SDL3 not loaded by either renderer yet. Actual game controls, delivery hooks and menu navigation remain unimplemented; no claim of physical gamepad compatibility. No change to prior Vulkan PR or main.

## Owner layout correction (2026-12-04)

Owner requested the same convention as other fixes: SDL3.dll alongside the original game EXE, glide.dll or msi95.dll. Use game/SDL3.dll only; license under docs/. No additional directory, no change to keyboard or rendering, no launcher artifact requested. Previous build #755 and foundation #3 passed before this layout adjustment; revalidate via CI. Future renderer hooks must accept only the verified absolute path to this DLL, not a PATH search.

## Passive Matrox input hook

Layout correction passed Windows #756 and SDL3 foundation #4. Normal verified launches pass only the authenticated absolute game/SDL3.dll path through SCORCHED_SDL3_RUNTIME; unchecked mode removes this variable for both editions, so inherited values do not activate the hook. Matrox builds link the same x86 SDL3 adapter and passive session wrapper, with pinned source hashes and no CRT dependency. Poll only after the outer preview message pump, outside the original guest callback, when the exact game HWND is foreground and not minimized; focus loss yields neutral state. Lazy SDL initialization, bounded 128 change records, stop on existing clean path on owning thread. No DllMain initialization, no keyboard/mouse injection, no game action delivery, no renderer changes beyond the input hook. GameFrame receives the verified path but is not yet linked to this adapter. Full physical controller qualification remains pending. CI compiles the new wrapper independently and tests launcher environment selection. No launcher archive requested.

## GameFrame passive SDL3 integration

Windows #757 stopped at the SDL3 source checksum: newly added C/H sources lacked explicit LF checkout attributes on Windows. SDL3 foundation #5 passed. Keep the existing source hash pins; force LF for tools/input/*.c and *.h, matching the Matrox sources. The pinned GameFrame patch now builds and links the same C adapter and session wrapper as a private static x86 library (no new Cargo dependencies, no SDL3 import or extra Glide exports). At grBufferSwap, use only the adopted native Scorched HWND, not the fallback window; require its owning thread, keep single-thread ownership, neutralize if the adopted HWND is lost, and stop on grGlideShutdown. Shared C session verifies exact foreground and minimized state, reads the launcher-provided path, and logs bounded changes. No input delivery or cursor changes yet. Both renderers share the same implementation; build and tests must still pass before qualification. No new launcher artifact requested.

## Semantic action policy and documented keyboard defaults

Windows #758 and SDL3 foundation #6 passed, including the LF checksum correction and private GameFrame static linkage. Implement a shared semantic action mapper (scorched_actions.h), independent of native game delivery. Proposed Xbox / PlayStation assignments: left stick or D-pad direction; LT/L2 acceleration; RT/R2 fire; A/Cross transform; X/Square passenger hatch; Y/Triangle map; B/Circle 180-degree turn; LB/L1 and RB/R1 previous/next camera; Start/Options pause. In menus, directional navigation, A/Cross confirm and B/Circle back are intended semantics, not verified native bindings. Keyboard reference only (source: https://www.abandonware-france.org/ltf_abandon/ltf_jeu.php?id=3183): arrows, Shift, Ctrl, End, Home, Tab and Space respectively; camera selection F1-F9 documented, but camera cycling, pause, weapon selection and menu handling are not verified. Do not invent internal action IDs or use fixed keys to override user remapping. Continuous actions emit held/pressed/released; toggles emit one pulse per press. On owner change, focus loss or context change release previous continuous actions and require a neutral sample before rearming; unknown context emits nothing. Simultaneous opposite direction/camera/confirm-back requests cancel. C tests exercise all transitions and default VK lookup. No renderer or launcher mutation in this commit. Native keyboard/joystick consumer and context detection still need evidence from the original installed game. The mapping is not yet activated and no new launcher archive is requested.

## Native joystick contract from owner-supplied executables (2026-12-04)

Read-only static examination of the two supplied PE32 i386 files (objdump imports/disassembly and strings); neither binary was executed, modified or uploaded to the repository. Both match already-supported **patched** runtime fingerprints, rather than unmodified CD originals: Matrox splanetw.exe, 840704 bytes, SHA-256 8bcded21d84b5d3cb8e4567bb32e6b038d168b632bdf081e4faebfcfdd50b710; retail EN/ES/IT 1.06 spvoodoo.exe, 835584 bytes, SHA-256 66c705a77d290d4bed6abdb4b8b065337aaeb50f9e4480090bbe2dfd5006d35c. Windows #759 and foundation #7 passed before this analysis.

Both directly import WINMM joyGetNumDevs, joyGetDevCapsA, joyGetPosEx, and USER32 GetKeyState, PeekMessageA, DispatchMessageA, ClipCursor and ShowCursor. No static DirectInput import; dynamic loading cannot be ruled out from imports alone. The following native joystick behavior is confirmed by instructions, not just imported names:
- Enumerate WinMM slots and allocate a 404-byte JOYCAPSA record per slot; query capabilities for every slot. Separate connection-mask routine uses JOYINFOEX size 52, flags zero, and successful return status. Calibration/options code explicitly calls this routine and checks slot zero.
- Active poll uses JOYINFOEX size 52, flags 0x83 (X/Y/buttons only). X/Y are normalized using capability min/max: (2*position - max - min)/(max - min). Button DWORD returned unchanged to caller on success. No analog Z/R/U/V or POV request in this routine. Failed poll returns without updating output values; ensure a future adapter supplies a coherent neutral state when disconnecting, not a stale held value.
- Consumer compares previous/current buttons, dispatches press/release transitions of four low bits (0x01, 0x02, 0x04, 0x08; retail fourth mask via EBX), using separate native event handlers for the first two and event identifiers 0x102/0x103 for the third/fourth. This is not a general 16-button gamepad interface. Actual action meanings and behavior in each screen remain to be verified; do not assume button 1 = fire or keyboard defaults from these events alone.
- Both parse and write the original INI joystick= %d %d %lf %d %d %lf and settings= fields; the second settings integer stores the native input-mode value (0..2), and the identified native joystick dispatch branch requires mode 1. Matrox settings has ten integer fields, retail eleven. Do not overwrite calibration, keymap, settings or input mode blindly, particularly across versions.

Engineering consequence: preserve analog SDL3 left-stick samples for a native X/Y joystick path rather than relying solely on the existing digital semantic directions. The original interface cannot directly represent every action in our proposed modern mapping; additional actions and menu navigation need a separately verified game-local delivery route, not a duplicate controller path. Prefer native joystick capability and sampling contract, determine startup availability before selecting any integration technique, maintain one controller owner, neutralize on focus loss/disconnection, and preserve keyboard/mouse settings. Validate no double delivery from existing physical WinMM and SDL3 inputs. The supplied binaries establish two specific fingerprints only; other supported retail profiles need separate validation before claiming identical behavior. No runtime hook or gameplay change in this checkpoint; no launcher archive requested. Next engineering gate: build and test an isolated analog-to-legacy joystick state conversion and establish actual action mapping; then integrate only after confirming timing of original enumeration relative to renderer initialization. No mandatory owner test for this documentation checkpoint.

## Analog joystick conversion foundation

Preserve SDL3 left-stick int16 X/Y and raw physical button bits in the shared neutral-rearmed state. Existing digital edges and action policy remain unchanged. New pure conversion uses a provisional symmetric legacy capability range 0..65534 with exact center 32767, per-axis dead zone 8000, rescaled remaining travel with nearest integer rounding and separate positive/negative SDL endpoints. Physical D-pad overrides the corresponding analog axis at full travel; opposite physical directions center that axis. A four-button map is explicitly supplied by a future consumer; unused slots are zero, duplicate, multi-bit, directional and Guide assignments rejected. Trigger bits use existing hysteresis. No assumption about original four native button meanings; synthetic test mapping only. Missing/unarmed input and focus loss yield center/zero buttons, with connection status separate. All 65,536 int16 axis values tested for monotonicity/range/dead zone plus endpoints, intermediate samples, physical D-pad, triggers, map validation, owner replacement and disconnect. No new WinMM device, API hook, game key injection, INI or renderer activation in this commit. Source pin updated; CI pending. No owner test/archive requested.

## Native WinMM ABI and initialization order

Windows #761 and SDL3 foundation #9 passed, including exhaustive 65,536-value axis test. Reopened the two supplied patched executables and reverified their SHA-256. Matrox joystick capability enumeration routine at 0x477570 is called once at 0x41807B, after the successful preceding initialization call at 0x41801F. EN/ES/IT 1.06 retail enumeration at 0x46A5A0 is called once at 0x434ACA, after the successful preceding initialization call at 0x434A69. Both allocate and cache 404-byte capabilities for each reported slot. This identifies the initialization window, but the preceding indirect device callback must still be traced or observed before asserting SDL renderer initialization always precedes joystick enumeration (other retail profiles unverified). Do not rely on first-frame polling alone for native enumeration.

New local WinMM ABI adapter uses actual Windows SDK JOYCAPSA and JOYINFOEX, compile-time sizes 404/52 and exact game flags 0/0x83. Explicit logical-slot reservation only, stable two-axis/four-button caps with symmetric limits, no automatic replacement of existing WinMM hardware. Discovery reports unplugged when absent; for an already owned slot, gameplay polling returns neutral axes/buttons even on disconnect because original game otherwise retains stale output. Unsupported flags, wrong size/slot rejected without changing caller data. Connection and foreground/armed state kept separate. Wine x86 smoke validates caps, normalized endpoints, button mask, neutral focus loss/disconnection, unchanged unrelated fields, invalid queries and release/re-reserve. No game executable modified, no native call redirection or active joystick delivery yet; actual slot-selection/initialization and game-specific four-button semantics remain open. No user test/archive requested. CI pending.

## Early initialization and shared native session

Windows #762 and SDL3 foundation #10 passed. Reverified both supplied SHA-256 fingerprints and read the complete startup call sites: both call the RenderWare object creation routine (Matrox 0x499660 / retail 0x48E640), which invokes an indirect device callback at +0x2c before returning success; native joystick capability enumeration immediately follows. The callback target is not statically established by these EXEs alone (renderer is loaded by a separate game module), so actual renderer-versus-enumeration order still requires observation. No claim that this alone guarantees early native enumeration.

Shared session now exposes an early begin entry outside DllMain, explicit same-thread native slot selection and neutral-safe snapshot. Real WinMM conversion is connected to the existing SDL session, not a separate SDL instance. Selection enumerates SDL once then clears state so no input can leak before neutral rearm. Face-button order is provisional; it is not the final gameplay binding. Native snapshots use the actual WinMM ABI and preserve focus/disconnect behavior. Matrox calls the early entry after preview creation, GameFrame during grGlideInit. Experimental [Input] NativeGamepadProbe=1 requests early initialization (default absent/0), granted by launcher only after ordinary verified launch for Matrox and retail EN/ES/IT 1.06; unchecked mode clears inherited flag. This is intentionally a probe, not an enabled native hook. No EXE modification, global joystick registration or game action injection. New smoke checks opt-in, idempotent init, invalid reservation, neutral unselected snapshot and shutdown under Wine. Existing renderer code still does not select native slot or call snapshot for gameplay. CI pending. No new launcher archive requested. Next step: actual native game integration with validated entry point and mapping; no manual test before that gate.

## Deterministic native-session integration fixture

Add a source-only Wine x86 test exercising the production session and legacy conversion together, with deterministic mock SDL samples and focus/minimize state. It checks early opt-in and one-time reservation, held controls during enumeration, neutral rearm before gameplay, analog endpoints and all four provisional buttons, Alt-Tab/minimize, controller removal/replacement, teardown, and failed startup discovery followed by a fresh session. The fixture intentionally uses the same production C source rather than a second session implementation. The actual SDL3 loader remains independently tested with the pinned real runtime. This does not install a native device or establish original game callback timing, real button meanings, or physical-controller operation; those integration gates remain open. No production source, original game files, release defaults or downloadable artifacts changed. CI pending.

## Native WinMM dispatch and arbitration

Windows #764 and SDL3 foundation #12 passed, including the production session fixture. The common session now exposes the three native joystick ABI operations (count, capabilities, position) through an explicit original-function table. At first opted-in enumeration on the owner thread, preserve native WinMM whenever any reported slot is connected or a probe yields an ambiguous error; only if all slots are absent and SDL has a mapped controller, advertise one logical slot zero. Freeze the choice until teardown; default/passive session always forwards to native WinMM. Owned polling returns neutral on lost focus/disconnect, and preserves the original 404/52-byte contract. Test existing second slot, ambiguous error, no double reservation, stable count/caps, analog and buttons, foreground loss, unplugged discovery, neutral active polling and opt-out. Production entry functions are linked into the shared renderer session, but not yet called by the original EXE: verified game-local call-site integration and real original action meanings still pending. No new runtime DLL or artifact and no default behavior change. CI pending.

## Experimental game-local WinMM binding

Foundation #13 passed. Both renderers now call the shared experimental binding at their existing early initialization point, only with launcher-authorized NativeGamepadProbe=1 and a ready SDL3 session. Find the three exact named WinMM imports in the main PE32 image; require original pointers to match the loaded WinMM exports and all three slots to occupy a single ordinary data page. The binding is process-local, reversible, and leaves original files and system DLLs untouched. Existing native devices remain preferred. Record first count/caps/poll and refuse SDL selection when the first observed call is caps/poll before count. The actual original initialization order is still unverified in a live game. Restore the original slots on shutdown; pin the wrapper module and disable dispatch if restoration fails. The x86 Wine fixture now additionally exercises the actual import binding on its own executable, pass-through and restoration, and late-attach rejection. Both original four-button meanings and real gameplay remain unverified. Default off, no launcher artifact requested; CI pending.

## First real import fixture result and diagnostic correction

Windows #766 passed; foundation #14 passed semantic input, real SDL3 lifecycle, WinMM ABI and early session smoke, but the new real-import fixture failed the combined count/seen assertion after successful installation. The assertion alone does not establish whether the call returned an unexpected result or the in-translation-unit compiler optimized the observation. Move the ordinary imported consumer calls to a separate translation unit with LTO disabled; check all three live IAT values, report independent native return/observation values, and retain every pass-through, late attachment and restoration assertion. No production changes, no weakened assertion, no launcher artifact requested until this integration check passes. CI pending.


## First physical controller test (2026-12-04)

Foundation #15 passed both jobs: actual x86 imported calls reached the wrappers (count 16 -> 16, caps and poll 165 -> 165, seen=1 for all three), and the combined fixture passed, including restoration and late-attach rejection. This proves native pass-through in a controller-free Wine fixture, not SDL-driven gameplay in Scorched Planet. Request exactly one combined launcher archive from PR #77 with the existing launcher-test label. No release tag or merge; current graphics defaults and game files remain unchanged. The label should be removed after the requested build has been scheduled to avoid subsequent unnecessary artifacts.

First physical test, after the Windows build and packaging checks pass:
1. Use a copy of the usual verified installation. Connect one mapped controller before launching (Xbox or PlayStation). Keep the original keyboard/mouse settings and current graphics backend; do not enable Vulkan just for this test.
2. In ScorchedPlanetFix.ini, set NativeGamepadProbe=1 in [Input] and Log=1 in [Debug] (edit existing sections rather than duplicating them). Launch normally, not via --launch-no-verify.
3. At the main menu, inspect whether the original joystick option is available. If available, select it using the original controls; do not rewrite the game's calibration or configuration automatically. Enter a mission, move the left stick in each direction and release it; press the four face buttons separately and record their actual effects, if any. Try Alt-Tab and return with the stick neutral; optionally disconnect/reconnect the pad after a successful initial test.
4. Exit normally and retain the runtime log. Report the edition/backend, controller, whether the joystick option is available, axis effects and each face button's actual effect. The runtime log should show native_binding_installed, native_call_count/caps/poll, native_route_existing or native_route_sdl or a fallback reason, and native_binding_restored if the binding was installed. If native_binding_late occurs, do not claim SDL delivery. If native_route_existing occurs, the original WinMM route owns input; it is not evidence that SDL mapping drives gameplay.
5. For comparison or to recover the prior behavior, set NativeGamepadProbe=0 and restart. Log=0 restores ordinary logging behavior.

The four-button map is provisional (south/east/west/north). Menu navigation, extra actions, trigger mappings and compatibility with other retail editions remain explicitly unqualified. A failure is useful diagnostic evidence; no need to test every controller or both engines in the first session.


## Physical Matrox result and SDL-first experimental routing

Physical log ScorchedPlanetFix(20261204-225121).log: Wine 11.19, Matrox, SDL ready and mapped pad id=1, all three game-local imports installed before native enumeration, native count=16 and slot 0 already exposed by WinMM. The earlier arbitration retained the original route (native_route_existing), so SDL samples were observation only. Observed SDL directional and south/north edges; 4136 frames, normal shutdown and native_binding_restored, SDL stopped. Actual in-game button effects cannot be inferred. No late binding in this session.

NativeGamepadProbe=1 now explicitly prefers a mapped SDL device at the first intercepted enumeration, even when WinMM already exposes it. The verified game sees one logical slot zero through the same three imports; no extra native input route or system-wide device. If no mapped SDL device is found, pass through the original WinMM count/caps/poll untouched. No mid-session switch; late-binding rejection, focus neutralization, teardown and default-off behavior retained. Tests cover coexisting SDL/WinMM, native-only fallback, no late switch, and actual imported calls driving deterministic SDL axes/buttons. Next physical test should report native_route_sdl, then verify stick and the four provisional face buttons in gameplay. Windows #768 and foundation #16 passed for the previous build. This revision is pending CI; PR launcher-test label retained for the next single combined artifact.

## Physical SDL routing confirmed; Start/Options as Escape

Matrox physical log ScorchedPlanetFix(20261204-230843).log confirms native_selected, native_route_sdl, count=1, caps/poll slot 0, all directions, four face buttons, shoulders, triggers, Start and Back edges, 7574 presented frames, native_binding_restored and clean shutdown. Tester confirms main-menu cursor movement with gamepad. Start/Options is mapped to Escape, leaving face buttons and keyboard unchanged. Capture a single armed Start edge from either native polling or outer tick; dispatch one queued WM_KEYDOWN/WM_KEYUP pair to the exact foreground game window only at the outer renderer boundary, not synchronously inside a guest call. Cancel pending edge on focus loss, device/window change, or teardown. No global keyboard injection, no repeat while held, no action in fallback/default-off mode. Fixture verifies one pair per edge, preservation of native four-button mask, focus loss and neutral rearm. Both renderer adapters use the shared outer tick. CI and actual return-to-menu still pending; one launcher archive requested on PR #77.

## Physical test #3: independent pointer and supplementary commands

Log ScorchedPlanetFix(20261205-041618).log confirms native_route_sdl, directional and face/shoulder/trigger edges, six Start/Escape queued pairs delivered to the OEM callback, focus loss/regain and clean restoration after 7405 frames. Tester reports menu cursor no longer moves and some actions unavailable. Initial menu entry was via Return rather than pad as in the previous session; a changed native control mode is a hypothesis, not a diagnosis. Add bounded native active-poll samples (id=poll number, held=X, pressed=Y, released=button mask) and total at shutdown. Independent right-stick cursor fallback uses actual foreground client coordinates, dead zone, bounded movement and 16ms pacing; R3 click at pointer position, leaving left-stick/D-pad native axes untouched. Scope to selected SDL route; no automatic menu-context inference. L1/LB -> default Home (hatch), R1/RB -> default End (transform), Share/Back -> default Tab (map), via game-window queued key pairs using documented defaults https://www.abandonware-france.org/ltf_abandon/ltf_jeu.php?id=3183; no changes to original keyboard configuration. Custom key mappings, actual action behavior in joystick mode, physical cursor visibility and remaining commands (triggers, cameras, item selection) still require verification. These experimental assignments are provisional. Tests cover retained right stick, one R3 click/shoulder/map edge, no repeats, existing Escape focus/rearm and native four-button behavior. No release/default change; CI pending.

## Automatic last-used controller ownership

Track up to eight mapped SDL3 devices, rescan every 250ms even with an active owner. A connected inactive pad must first be neutral; fresh button (except Guide) or deliberate left/right-stick or trigger input takes ownership, with 16000/10000 intent hysteresis. Existing held inputs cannot steal control. Simultaneous new activity favors the current owner, otherwise stable slot order. All previous owner's held actions release on takeover; new owner's deliberate edge is retained. Focus loss disarms every device; disconnect publishes neutral before selecting the next available pad, and all open handles close at teardown. Exactly one WinMM slot remains visible, no global registration or changed keyboard settings. Existing native-only fallback if SDL was absent at startup remains unchanged. This means switching and hot-plug work within an already selected SDL route; first connection after startup with no SDL pad is not yet qualified. Deterministic two-pad fixture tests drift, held-at-connect, replacement, focus loss, right stick, reconnect and identical button transfer. Windows #771 succeeded; foundation #19 failed pointer endpoint assertion (positive max moved 13 vs intended 14), corrected symmetric endpoint arithmetic in this revision. CI and physical two-controller test pending.

## First mapped pad connected after launch

Windows #772 and foundation #20 passed, including deterministic multi-pad ownership and pointer endpoint correction. Owner accepted the previous checkpoint. When the experimental SDL mode is requested, but no mapped pad is present during enumeration, query original native discovery status. If every slot is explicitly absent (or count zero), reserve one neutral logical slot with stable capability range; discovery reports unplugged until SDL connects. Active polls remain neutral, and first physical input requires neutral rearming. Preserve native-only or ambiguous hardware unchanged. A late SDL connection logs native_hotplug_ready; SDL mode and slot count are fixed at initial enumeration. Existing original game control-mode settings are not changed. Physical validation must establish whether the game rechecks discovery or requires selecting joystick in options after connection; this change does not guarantee automatic switching from native keyboard mode. Tests cover no-device start, discovery, late connection, held-at-connect suppression, capability stability, fallback and teardown. No additional launcher beyond the requested combined build.

## Contextual menu navigation checkpoint

Maintainer accepted shared controls for 3dfx and Matrox: left stick pointer, South (Cross/A) confirm, East (Circle/B) back, Start/Options return. Preserve left stick and native face buttons for missions. Introduce a common fresh-evidence gate: two positive observations enter menu, any missing evidence leaves immediately; discard pending actions and require neutral on transition. While recognized, publish neutral legacy axes/buttons, drive pointer from left stick, route South to one click, suppress other supplementary actions. Retain the proven right-stick/R3 fallback only for unrecognized screens pending physical qualification. GameFrame reuses existing root-menu visual recognition (separate fresh signal, not overlay dropout hysteresis); Matrox samples the same normalized regions in the 640x400 RGB565 framebuffer and logs scores. Matrox calibration is unverified; the root fingerprint does not prove the identity of every submenu or popup. East/B logs menu_back_unverified rather than sending unsafe Escape to the root; safe cancel still requires evidence of the original popup behavior. CI fixture exercises both context transitions, no duplicate native button, pointer and one-click behavior, no B-triggered quit, no rearm leakage. Native keyboard remains unchanged. CI and physical tests pending. No new release.

## Popup context retention (physical test 2026-12-05)

Matrox log ScorchedPlanetFix(20261205-055051).log: root menu color anchors title=30/30, globe=0/30, New Game=30/30, Quit=30/30. Opening New Game leaves title=30, New Game=0, Quit=30; opening Quit leaves title=30, New Game=30, Quit=0. Both trigger menu_context_leave and therefore the right-stick/R3 fallback, as reported by the maintainer. Correct the common evidence contract to require two consecutive title+two-icon observations for entry, title+one icon for retention only, and immediate exit if title or all icons disappear. Matrox and GameFrame now pass actual icon counts, not a boolean; original GameFrame overlay hysteresis remains independent. Regression fixture exercises indefinite weak evidence in an established menu, no entry from weak evidence, interruption of strong entry, and genuine loss. Left-stick/A routing and neutral native joystick remain active through the two observed popup patterns. No speculative B/Escape mapping; back action still unverified. Automated and physical testing pending.

## Ergonomic flight and fire trigger aliases

Maintainer reports difficulty flying and firing simultaneously (ScorchedPlanetFix(20261205-104812).log). Log confirms SDL native route, combined East and direction samples, five queued pointer clicks, menu exit/reentry, and restored binding; actual native action semantics cannot be inferred. Add held L2/LT alias to native South/button 1 and R2/RT alias to native East/button 2 as a conservative first trial. Intended layout: LT acceleration, RT fire, left stick steer; if native action order differs, swap aliases after physical evidence. Existing face buttons, shoulders, menu commands and original keyboard unchanged. Independent triggers and axes coexist in every native poll, with no synthetic key events. Native mask cleared in menu, focus loss, disconnect and neutral rearm. Fixture covers independent and simultaneous triggers, continued steering with both held, release independence, face alias overlap, menu suppression and focus rearm. Both renderers use common session. Windows #775 and foundation #23 passed for popup retention. This revision awaits CI and physical action verification.

## Maintainer-approved shared controller layout

The physical tester confirmed the original SDL South/Cross/A fires and East/Circle/B accelerates. Replace the untested trigger aliases with the approved layout: left stick/D-pad steer; South/Cross/A fire (also native intro advance and menu confirm); LB/L1 acceleration (native button 2); West/Square/X turn 180 degrees (Space); North/Triangle/Y passenger hatch/civilians (Home); RB/R1 transform (End); Share/Back map (Tab); Start/Options Escape; LT/L2 previous camera, RT/R2 next camera (F1-F9). The native mask exposes only the two confirmed actions, not the previously unqualified third/fourth slots, so West/North cannot produce duplicate native and keyboard actions. Held fire and acceleration are independent while steering. Supplemental actions use existing game-local queued key pairs. Camera cycle wraps, uses one edge per press, cancels opposite simultaneous triggers, starts at F1 (next) or F9 (previous) after reset; it tracks the last successfully queued controller camera, not an authoritative engine camera index. Keyboard camera changes may desynchronize this provisional cycle. Menu evidence and rearm suppress flight actions and camera pulses; Circle/B menu cancel remains unqualified and is not activated. No original keyboard configuration change. Regression tests exercise simultaneous steering/fire/acceleration, separate release, key actions, camera wrap/hold/opposite/menu gates, focus rearm and removal of old unverified native bits. Existing provisional semantic proposal in scorched_actions.h is not the active session map. CI and physical verification pending.

## Revised shared layout (2026-12-18)

The maintainer's new form supersedes the earlier camera-cycle layout. Both renderers use the same active `scorched_layout.h` / `scorched_pad_session.c` policy; the old semantic proposal is historical only. The original keyboard/mouse bindings and NativeGamepadProbe opt-in remain unchanged.

| Physical control (PlayStation / Xbox) | Mission | Recognized menu |
| --- | --- | --- |
| Left stick | Analog steering (only) | Mouse pointer |
| R2 / RT | Native held acceleration; double pulls forward two native acceleration presses | — |
| Cross / A | Native held fire (also existing native intro advance path) | Single left click |
| R1 / RB | Takeoff / land (End) | — |
| R3 / RS | Turn 180° (Space) | — |
| Square / X | Lock target (L) | — |
| Right stick | Select target (T), one pulse per deflection then return to center | — |
| Triangle / Y | Call civilians / open hatch (Home) | — |
| L2 / LT | Short press: next weapon; 450 ms hold: previous weapon (0–9) | — |
| L1 / LB | Short press: next item (]); 450 ms hold: previous item ([) | — |
| D-pad Up | Map (Tab) | — |
| D-pad Down | Drop item (Enter) | — |
| Options / Start | Escape | Escape |
| Circle / B | — | Reserved for Back; awaiting safe cancel evidence |
| Other controller buttons | Unassigned | Unassigned |

Conflict resolution for the duplicate L1/L2 bindings is provisional pending the maintainer's choice of short versus long press. Drop item is provisionally moved to free D-pad Down to avoid triggering Enter whenever firing. The right stick/R3 mouse fallback is removed to avoid target-selection/turn conflicts; an unrecognized menu may still need a real mouse. The D-pad no longer overrides native analog steering; Up and Down are read from physical buttons, not digitized left-stick directions. Camera keys and remaining uncommon actions stay keyboard-only. No synthetic keyboard accelerator/fire is sent; two R2 pulls are represented as two independent native acceleration presses, but the original engine's turbo behavior must be verified (no claim that two native events necessarily activate keyboard turbo). A's existing native intro path is preserved, not replaced with unconditional Enter in gameplay. Circle/B is deliberately not allowed to send an unqualified Escape that could quit the root menu. Weapon numbers wrap from 0 to 9, starting at 0/9 for next/previous after a menu reset; the index is the last successfully queued controller number, not an engine state and can desynchronize if the keyboard changes weapon. Inventory bracket defaults and numeric keys need real-game verification, including French keyboard layout. No physical input is injected outside the foreground game window; gestures cancel on focus, owner, or recognized context transitions. CI tests exercise production layout gestures and the existing WinMM fixture; physical verification of both editions remains necessary.

### Startup video skip (2026-12-19)

Physical native-Windows Matrox log `ScorchedPlanetFix(20261219-142145).log` confirms SDL routing, Cross received without a native joystick poll during startup, then Square queued the keyboard L event and advanced the videos; the first native poll occurs only at the subsequent menu transition. Route Cross to one queued Enter pair during the startup interval after successful SDL route selection and before the first native joystick poll or recognized menu, whichever arrives first. Ignore unrelated gameplay button pulses in this interval; Start retains its existing Escape action. Close this gate permanently for the session on the first joystick poll or menu, clear pending startup actions and require neutral before ordinary controls. Cross remains a native held fire button after this gate and a single click in recognized menus, never an unconditional Enter. This uses the shared session in both renderers, not a general video detector; a retail build that polls earlier or later in-game videos may need separate evidence and routing. Add deterministic WinMM fixture cases for startup, held Cross, Square suppression, focus-loss cancellation, both gate-closing events and no Enter on native fire/menu confirm. Physical validation pending.


### Repeated videos and mission screens (2026-12-20)

The Matrox log `ScorchedPlanetFix(20261220-000454).log` confirms the first two startup movies skip via Cross, but the startup gate closes before New Game; Square (keyboard L) then inadvertently skips later movies and Cross cannot advance the briefing. Static read-only analysis of patched Matrox (SHA-256 documented above) and the original retail FR/DE 1.06 executable (SHA-256 `eff38cedf2408566060b3c7cf39be59c54d23e67b0a4c7cb0725051aa87e1b72`) identifies the same three five-way dispatchers and writable engine phase variable (Matrox RVA 0x255750, FR/DE RVA 0x137eb0). State 0 is menu, 1 briefing/static transition, 2 active mission, 3 results, and 4 movie. The briefing handler returns state 2; movie skip is handled by the state-4 keyboard callback. The shared session locates the state through three matching switch/jump-table structures with one validated writable image address, never writing that address. No user executable is included or modified. If the signature cannot be located, retain the previous startup-only fallback; unexpected phase values on a successfully located address are neutral. Other retail editions still need physical validation.

Cross queues Enter only in phases 1/3/4; native controls and all supplemental mission actions are neutral there. Menus retain the validated visual cursor/click behavior, and phase 2 retains independent native steering, acceleration and fire with no additional Enter. Any phase change cancels pending edges and requires neutral to prevent a held skip from firing, a held shot from skipping, or Square from accidentally advancing a video. Logs include the binding RVA and phase transitions. Tests cover two startup and two New Game movies, briefing, held Cross across transitions, flight with simultaneous R2 and Cross, results, unknown phases, and canceled stale commands. Physical test on both renderers and compilation under CI pending.


### Static briefing input (2026-12-21)

Owner Matrox test `ScorchedPlanetFix(20261221-042624).log` confirms all four videos and New Game accept Cross. After the final video keydown, the renderer presents nested loading frames (deferred input pump at frame 896, depth 1) and the phase-1 static briefing never reaches an outer renderer sample; the next phase sample is 2 after a physical Esc keydown at frame 920/921. Static analysis confirms the phase-1 frame-update switch returns without rendering, and the original game main loop continues to call its own USER32 PeekMessageA import. Both inspected executable editions import that function and share the static-screen state. Thus another renderer-only mapping cannot solve this wait, and re-enabling nested message dispatch risks the previously observed Matrox reentrancy crash.

Use a separately verified game-local IAT entry for PeekMessageA, only after the engine phase address was successfully found and the WinMM binding installed. During phase 1 only, on the SDL owner thread, before an unfiltered PM_REMOVE call, sample and queue the normal contextual Cross/Enter at most every 8 ms; the original PeekMessageA and game dispatch still handle messages. Do not dispatch within the hook, touch other DLL imports, pump recursively, or change any other engine phase. The regular render/native polling path remains unchanged. Restore the single import on shutdown with the same protection/rollback and inactive pass-through safety as WinMM. The native session fixture now exercises actual imported peeks without renderer ticks, held Cross across transitions, filters/rate limit/focus, native fire+acceleration, repeated briefing, and restoration. Physical testing remains pending.


## Flight acceleration and menu pointer correction (2026-12-21)

The Matrox log `ScorchedPlanetFix(20261221-044519).log` confirms phase 1
briefing confirmation, entry to phase 2, SDL R2 and directional samples,
but no active WinMM poll (only discovery). Read-only analysis identifies the
same control-mode gate in both observed executables: Matrox RVA 0x24b43c,
retail FR/DE RVA 0x12db9c. The original options code saves the old mode and
temporarily sets mouse mode 2; native joystick polling is conditional on
mode 1. Bind the mode only when the options-save and active joystick-poll
signatures uniquely agree with a writable image DWORD. The selected SDL
route now selects mode 1 temporarily on deliberate armed flight input
(stick, fire or R2), after native discovery; restore the previous mode on
leaving phase 2, on teardown, or once the native caller has received a
neutral disconnected sample. No original configuration file is rewritten
by the fix. Unrecognized executables and original native-only paths keep
their existing behavior. Log the bound mode and any temporary change.

Outside the existing analog dead zone, any left-stick movement holds the
native acceleration button while preserving analog steering; Cross remains
an independent held fire button. R2 still holds acceleration when the stick
is centered. It cannot generate a new native acceleration edge while the
stick already holds acceleration; turbo behavior needs physical testing.
Menu phases, focus loss and neutral rearm suppress all native flight input.

Both backends constrain controller pointer movement and clicks to the
centered 4:3 image; movement speed scales with image height and a pointer
outside it is recovered immediately. The verified OEM callback uses the
client width for X but always normalizes the vertical coordinate around
200 with multiplier 1/200. The 1536x960 physical window presents a
1280x960 viewport offset by 128 horizontally. Its unscaled mouse Y
previously left the logical image. Matrox now converts mouse moves and
button coordinates to this mixed original coordinate convention using
the same physical viewport as its GDI presentation. Original framebuffers
and game files remain unchanged. Unit tests cover the viewport, edges,
out-of-bounds inputs, automatic acceleration, centered manual R2, fire
independence and context gating. Actual Windows/Wine and physical
controller validation is pending.


## Independent steering and R2 acceleration (2026-12-21)

Owner confirms the corrected menu cursor no longer disappears. The Matrox
log `ScorchedPlanetFix(20261221-050144).log` confirms the mode binding,
temporary switch from control mode 0 to 1, and 913 active joystick polls.
Keep the validated cursor and temporary joystick selection unchanged.

The maintainer supersedes automatic stick acceleration: left stick now
steers only, R2/RT controls held native acceleration and Cross/A controls
held native fire, independently. A second R2 press after release produces
a new native button-2 down edge even while steering or firing. Preserve the
game's original boost/acceleration logic rather than inventing a turbo
timer: both inspected engines clear the accumulated acceleration on release
and select the stronger acceleration on the next press when the vehicle's
speed exceeds its original threshold. The actual in-game second-press
boost remains to be physically qualified. Report the native acceleration
press/release edges separately from the capped axis-value samples so the
next log can distinguish two presses. Tests verify independent full-axis
steering, fire, R2 press/release/repress, centered R2, context gating and
unchanged viewport behavior. No menu, keyboard or rendering changes.

## Submenu return (2026-12-21)

Circle/B sends one normal Escape key pair in verified engine phase 0 and
submenu indices 0–6, regardless of the visual menu anchors. Both inspected
editions expose the same submenu reset and seven-way dispatch structure
(Matrox RVA 0xcd784, retail FR/DE RVA 0xc3578). Root (-1), quit transition
(7), unknown states and unrecognized executables do not receive Circle
Escape. Check the index again at delivery to suppress stale queued edges.
Start retains its separate existing Escape action; no cursor or flight
mapping changes. Fixture covers root suppression, fresh back, held back,
missing visual anchors and stale submenu exit. Physical validation pending.

## Maintainer-approved simplified controller layout (2026-12-21)

Supersedes the previous long/short-press layout. Both renderers share the
following controller policy:

| Control (PlayStation / Xbox) | Mission | Menus and non-flight screens |
| --- | --- | --- |
| Left stick | Steering only | Mouse pointer in recognized menus |
| R2 / RT | Acceleration, second pull for original boost logic | — |
| Cross / A | Fire | Menu click; Enter in movies, briefing, results |
| Triangle / Y | Turn 180° (Space) | — |
| R1 / RB | Takeoff / land (End) | — |
| L1 / LB | Call civilians / open hatch (Home) | — |
| Square / X | Drop item (Enter) | — |
| Right stick | Select target (T), one edge per deflection | — |
| R3 / RS | Lock target (L) | — |
| D-pad Left | Next weapon (0–9 wrap) | — |
| D-pad Right | Next item (]) | — |
| D-pad Up | Map (Tab) | — |
| Options / Start | Escape | Escape |
| Circle / B | — | Back in verified submenus only |
| L2 / LT, L3 / LS, D-pad Down, Share / Back | Unassigned | Unassigned |

All supplemental actions now use fresh presses rather than holds. D-pad
actions use physical edges, not digitized stick direction; the D-pad never
affects steering. No previous weapon/item action remains on the controller.
Weapon selection still advances the controller's last queued numeric slot,
not a verified engine weapon index, and can desynchronize if the keyboard
changes it. The original boost response still requires physical validation.
Menu/briefing/cinematic, focus, controller ownership and keyboard behavior
are unchanged. Tests cover each new action, no hold repeat, physical
D-pad separation, simultaneous native fire and acceleration, focus loss,
and context transitions. Physical validation pending.

## 3dfx launch authorization (2026-12-22)

Matrox Wine gameplay was approved by the maintainer. The subsequent
3dfx log (ScorchedPlanetFix(20261222-100020).log) reports launcher
signature bff907c4, an earlier PR merge revision, and no SDL3 entries.
The current retail launcher also still authorized the native path solely
for EN/ES/IT 1.06, although the standard FR/DE 1.06 binary was subsequently
examined for WinMM, engine phase, control mode and submenu signatures.
Extend the same opt-in to that exact verified FR/DE profile; do not extend
authorization to US or alternate FR/DE binaries without qualification.
Keep NativeGamepadProbe=1 and verified SDL3 runtime requirements.
Log the reason for an inactive native route in the launcher, and explicit
native_not_authorized in the GameFrame log. No binding changes to Matrox
or the approved layout. Real 3dfx validation remains pending.

### US 1.08 qualification (2026-12-24)

The maintainer's Windows installer log reports a verified SDL3 runtime
but `native input disabled: edition not qualified (US 1.08)`. The original
owner-supplied US executable has the exact authenticated SHA-256
`fc1374b82b423a9836a9dda496da9960967fd75c3d98c5a0ef39d9fa8be0f80a`.
The actual shared PE32 scanner was run offline on a mapped, non-executed
image of that file, with memory queries simulated from PE sections:

- All three WinMM imports are unique, aligned and in one IAT page
  (RVAs 0x17f4c4, 0x17f4c0, 0x17f4c8); PeekMessageA at 0x17f474.
- The engine-phase, input-mode and submenu scanners resolve to writable
  RVAs 0x137eb0, 0x12db9c and 0xc3578, respectively.
- Controls-menu device/page/row resolve to 0xc2f8c, 0xc2fa8, 0xc2fac.
- The selector status plan matches, but the guide patch plan rejects
  the US command-menu code. Leave its existing fail-closed behavior
  unchanged; the modern guide/editor require separate qualification.

These anchors are outside the existing authenticated retail patch sites.
Authorize the US 1.08 profile for the same opt-in native input path;
retain the SDL3 verification, runtime import-pointer/protection checks,
and `NativeGamepadProbe=1` requirement. Alternate FR/DE remains excluded.
No layout, renderer, or other executable modifications. Actual Windows
gamepad gameplay, menus and phase transitions still require owner testing.

### Deferred SDL discovery on Windows (2026-12-24)

The US 1.08 runtime log `ScorchedPlanetFix(20261224-155421).log`
(build 808, 08bae1de) confirms the three native hooks, briefing pump,
engine phase/control mode and submenu bindings. Nevertheless the
first enumeration chooses `native_route_no_sdl id=16`. Later during
the startup movies SDL reports mapped pad id 2 and real button edges.
The original decision is permanent, so those samples never reach
the game's actions. WinMM's slot count/discovery cannot distinguish
a legacy-only device from an Xbox controller that SDL discovers later.

Change the explicitly opted-in mode: once the verified SDL3 runtime
and early binding are ready, reserve one logical slot at first count
even if SDL has no mapped device yet, independent of WinMM's reported
slots. Expose stable caps and neutral gameplay until discovery; log
`native_route_waiting` followed by `native_hotplug_ready`. Maintain
neutral rearming, one SDL owner, focus handling and the existing
layout. No startup sleep or late change to cached capabilities.
This supersedes the earlier native-only/ambiguous fallback **when
SDL3 has explicitly been enabled**: use NativeGamepadProbe=0 for
unmapped legacy WinMM-only devices. Disabled or unavailable SDL3
and late binding still pass through. Both renderers share this policy.
Tests include the observed 16-slot/late SDL case, held-button
suppression, opt-out/unavailable runtime, actual imported count/caps
and movie confirmation after delayed discovery. Physical confirmation
is still required; no guide, rendering, FPS or keyboard changes.

### Native controls-menu qualification

Both renderer builds share a read-only probe of the original options submenu.
It independently verifies the game input-mode variable and submenu dispatcher,
then recognizes the options-entry initialization of the selected device,
controls view and row. It does not write game memory, change controller mapping,
hide any model, or alter the original menu yet. With logging enabled, look for:

- `controls_menu_bound` (or `controls_menu_unavailable` on unrecognized games).
- `controls_menu_state`: `id` = device (0 keyboard, 1 joystick, 2 mouse),
  `held` = original view (0 selector, 1 table, 2 rebind),
  `pressed` = original row/index, `released` = 1 (in controls).
- `controls_menu_leave` on returning to another screen.

Qualification: enter Controls, select keyboard and joystick, enter their
command pages, navigate both pages and return to the device selector; repeat
in both renderers. The existing controls and mouse navigation remain unchanged.

### Experimental two-device controls selector

The selector trial is now enabled by default in the test branch in both
3dfx and Matrox. Set `SCORCHED_CONTROLS_CAROUSEL=0` to disable it for
comparison. The previous opt-in test log contained neither an installation
nor a refusal event, so it did not establish that the patch was attempted. The original keyboard
and joystick models rotate at 180-degree intervals. The old mouse model
remains allocated (tiny nonzero scale, hit selection disabled); a legacy
selected mouse mode is normalized to keyboard when entering the selector.
The physical mouse still navigates the menus. The native joystick availability
check is retained for now, so test with a recognized controller connected.
No actual controller bindings, language selector, existing command tables,
or on-disk executable are changed. The selector remains experimental.

Nine unique instruction signatures anchored to the verified controls-device
variable must all match before any writes. FPU operands are redirected to
existing read-only +/-180-degree constants, rather than overwriting shared
constants used by other menus. All affected code pages are made writable
before edits and their permissions are restored; cache synchronization
failure rolls the edits back. The log event `controls_carousel_installed`
with id=1 indicates successful installation (id=3 indicates a protection
restoration failure); `controls_carousel_unavailable` means unsupported
(id=0) or protection/cache error (id=2 or 4). Existing probe state events
remain available. The requested/disabled event is always emitted on first
menu detection; waiting_root records a non-root submenu. The signatures
event reports the selected renderer (1 Glide, 2 Matrox, 0 no unique plan),
the number of fully qualified anchors for Glide and Matrox, and the total
required count. On the English/Spanish/Italian Glide executable, two
mouse-selection anchors use stack displacements four bytes smaller than
the French/German executable. Accept the two observed layouts consistently,
without masking arbitrary stack offsets or changing those operands.
The 20261222-160333 journal showed the previous patch failing after three
Glide anchors. All nine anchors now qualify on the supplied Glide language
variants and the Matrox executable in offline PE tests. Synthetic tests
also reject mixed, unknown and duplicated signatures. Native visual
behavior requires physical validation.

The optional Cross acceleration / R2 fire trial was rejected by the
maintainer after the physical 3dfx test (20261222-153457). The journal
confirmed that the experimental mapping was selected and native acceleration
edges reached the game. Remove the alternative completely and restore the
approved shared map: R2 acceleration (including release/repress for boost),
Cross fire. All other controls and menu actions stay unchanged.

### Active controller and read-only control guides

Keep the original keyboard and JOYSTICK models and captions. Replace the
legacy RESET / CONFIG footer with the active SDL3 controller's name. If no recognized controller is connected, the
native prohibition mark is visible on the joystick model and the selector
skips it, returning to the keyboard.
The native font fits a compact twelve-character status line. The selector's graphical arrows and the keyboard left/right keys rotate
the original two models in either direction. Only a click on the model
currently facing the player opens its read-only reference, starting at page 1.
The joystick reference has three pages (pilot/fire, actions, menus); the
keyboard and mouse default-controls reference has five pages, including
the additional keys and graphics controls. In the reference, both graphical
arrows and left/right keys navigate the pages, wrapping from first to last
and vice versa without exiting. The red X, Escape or Circle/B closes the reference
and restores the same selected model. The selector’s own close action still
returns to the main menu. The Glide renderer’s old RESET prohibition icon
is suppressed because both selector arrows are available. The obsolete C shortcut is disabled.
The active controller type determines PlayStation or Xbox
button names. Other logical
controllers use Xbox-style names. Reference text uses English or French
according to the native menu language (English fallback elsewhere).
The validated shared layout is unchanged. The native legacy RESET and
key rebind actions in this reference are disabled; the default keyboard
reference is not an editor and does not display user-customized keys.
Preserve the pre-menu game control mode across selector exits. A controller
removed while the joystick guide is open returns to the selector, then the
native rotation restores keyboard. Reconnecting re-enables the joystick. Additional instruction
and call-target checks must pass before applying the guide patch.
Diagnostic events: controls_status_installed, controls_status_drawn,
controls_guide_installed, controls_guide_drawn; unavailable if unsupported.
All six supplied executable variants qualified offline. Real rendering,
click navigation and live controller identity still need physical testing.


### Keyboard customization in the controls guide

The validated controller layout and two-device carousel remain unchanged.
On supported executable profiles, the keyboard panel has six pages:
pilot, combat, inventory, menus, other keys and defaults. The fifteen native
editable keyboard actions are marked with an arrow. Click the key in the
right column, then press a new key; Escape cancels. Acceleration and turbo
share the same key. Conflicting or unsupported keys are rejected without
changing the map. The defaults page restores only the fifteen editable
keyboard mappings after Enter confirmation. Mouse/joystick assignments,
fixed shortcuts, and other native actions remain intact. The game’s own
preference writer persists successful edits while temporarily restoring
the pre-menu input mode; failures are reported. Labels use compact native
Windows key names (OEM punctuation retains the original labels). Fixed
shortcuts are informational. Supplemental controller pulses resolve the
live native action key; native held fire, acceleration and steering and
fixed menu/video actions remain separate. Existing legacy configurations
with a completely unbound action cannot dispatch that supplemental pulse
until the action receives a key. Independently validate the native reset,
preference writer, table and mouse-dispatch hook against each executable
profile; fall back to the previous read-only guide if qualification fails.
Offline checks pass for all six supplied binaries. Real game clicks,
keyboard capture, persistence across restart, and French keyboard
punctuation require physical testing.


## Save/load carousel controller navigation (2026-12-25)

The three inspected 1.06 executable layouts (3dfx EN/ES/IT, 3dfx FR/DE
and Matrox OEM) all dispatch the native left/right keyboard commands
through submenu 1 to an eight-slot carousel with native rotation
animation and wraparound. Bind the read-only edit/slot/animation/transition
state only when the independently discovered submenu address and three
exact instruction anchors agree. Do not write the slot index or implement another carousel animation.
The later label hook is separate from the native rotation handler.

In the save/load panel the horizontal right stick emits native left/right
key pulses, with 8000/16000 neutral/activation thresholds and a 250ms
repeat interval. The same stick navigates the controls-device carousel
and reference pages. The original signed idle animation gate is retained;
entering either panel, editing, losing focus or changing controller
requires neutral rearming. Left stick always moves the pointer, Cross/A
clicks, and Circle/B keeps the existing back action. The physical D-pad
no longer turns the carousels; gameplay mapping is unchanged.

The verified save-name font call in all three executable layouts centers
the name between the same native 3D red arrowheads used by the controls
panel. They are loaded from the installed title geometry archive at save
panel construction (not bundled with the fix), following the native
controls loader through all five clumps rather than skipping the three
preceding device clumps by byte length. The temporary device clumps are
released after the arrows are attached. The save-only first button draw call explicitly submits both arrow clumps on each frame (the game does not traverse attached children automatically). The original button draw and its return value are preserved. The arrows retain the native
horizontal spacing and scale, are positioned beside the name row, and
are released when the panel closes. The load event records clump count,
attached arrow count and visibility state (not proof of rasterization). The qualified menu mouse
dispatch handles arrow hit regions and invokes the original native key
handler, never changes the selected slot directly. The original left-aligned
text and blinking cursor are retained during name entry, when the arrow
models are moved out of view and carousel input is disabled. If native
arrow loading fails, there are no custom arrows or active arrow hit regions. No save file, thumbnail,
aspect ratio or gameplay data change. `SCORCHED_SAVE_CAROUSEL=0`
remains a diagnostic opt-out for save carousel enhancements.

Portable tests exercise repeat/neutral gating, hit bounds, symmetry
and centered name. Native session fixtures exercise independent
pointer/stick routing, controls selector and reference navigation,
and exclusion during remapping. Physical verification on both
renderers remains necessary. Controller-only naming remains separate.


## Controller save-name keyboard

When a recognized controller is active and the original save-name field
enters edit mode, a virtual keyboard temporarily replaces the carousel
cards, not the native save dialog or file format. Select a save slot with
the right stick, move the left-stick pointer over the native save button,
and press Cross/A. Physical keyboard input continues using the original
key handler, including its 12-character upper-case alphanumeric/space
limit. Without a controller, the original editor is unchanged.

- Right stick or physical D-pad: select a letter, digit or editing operation.
- Cross/A: enter the highlighted key.
- Square/X: backspace.
- L1/LB: space.
- Triangle/Y: confirm the name and save (native Enter).
- Circle/B or Options/Start: cancel (native Escape).
- Mouse: click any virtual key or the cancel operation.

Input must return to neutral after opening, focus loss or controller
change, so the click that opens the editor cannot insert a letter.
Virtual controller keys reverse the game's live language-specific scan
table, not the physical layout of the host keyboard. Selecting Z, W, A,
Q, M or any other displayed character inserts that character regardless
of both the game's language and the host keyboard's layout. The table
lookup is signature-checked for all three supported executable layouts
before enabling the virtual editor. The international keyboard correction below also accepts the logical key of posted messages.
The native save/restore function handles all file IO and thumbnails.
The virtual keyboard hooks are installed only after exact callsite and
target verification for the EN/ES/IT and FR/DE Glide and Matrox layouts.
No gameplay bindings change. Physical testing is required on both renderers.


## Controller hotplug while the game is unfocused (2026-12-26)

A physical 3dfx session started with a reserved neutral logical WinMM
slot and no SDL controller. It first reported native_hotplug_ready on
regaining foreground, and later received pointer movement and clicks.
Previously the SDL polling adapter returned before updating or scanning
any devices when the game lost focus. Separate enumeration from input:
update/scan at the existing 250 ms cadence in the background, and
immediately refresh at foreground entry. Do not read buttons or axes in
the background or allow ownership/command injection there; focus loss
still releases all held input and returning requires neutral rearming.
The shared adapter applies to 3dfx and Matrox. New discovery foreground/
background log events record open device count (id), selected owner
(held) and neutral-armed flag (pressed) on count/focus changes.
The deterministic multi-pad test connects without focus, checks the
background scan throttle, releases and reconnects, and verifies that a
held button cannot become a game action when focus returns. This does
not measure real Windows/Bluetooth discovery latency.


### Save carousel lifetime after naming a save

A direct save/load can resume the mission without the normal native panel
close call. The attached arrow clumps are owned by the native menu root;
clear the cached handles when leaving the menu and at fresh panel construction.
Never release an old handle after the root has been destroyed: it can have
been reused by a save card. Normal panel close still releases the patch's
live arrow clumps explicitly. The virtual keyboard overlay state is also
reset between menu generations. The 20261226-081841 journal confirms matching
created and loaded thumbnail hashes for slot 4; the capture/1555 fix is unchanged.


## International physical keyboard layouts

Scorched Planet originally translates keyboard scan codes through the
selected game language, independently of the Windows/Wine keyboard layout.
The initial callsite patch was refused on the maintainer's 1.06 build
(log 20261226-092659); the virtual keyboard was already validated.
Instead normalize queued key messages at the game's existing PeekMessageA
import, using the qualified native language table in reverse. This covers
letters, digits and punctuation represented by the native table, regardless
of the host keyboard's physical layout (including AZERTY/QWERTY/QWERTZ).
Preserve the extended bit, modifiers, navigation, function keys, keypad,
repeat/release flags and native fallback for keys not represented in that
table. Install independently of SDL/controller discovery; retry at the
root menu and after the save-keyboard table has been qualified. The existing
briefing pump shares the hook and still only polls SDL in phase 1.
No machine-wide keyboard hook, game-language change, or new setting.
The virtual save keyboard retains its tested native scan lookup. The
original save-name character set is unchanged (not Unicode/IME input).

Diagnostic: `keyboard_host_message_installed` (profile, attempt),
`keyboard_host_message_waiting` (qualification not yet successful).
Test W/Z, A/Q and Y/Z via physical and virtual keyboards, both with and
without a connected pad; test gameplay keys and keyboard re-binding.
Real AZERTY/QWERTY/QWERTZ confirmation is still required.

## Recoverable save deletion

In a recognized idle save/load carousel, a saved slot displays DELETE
(French EFFACER). Click it, press Delete on the physical keyboard, or
Square/X on the controller. A confirmation replaces the delete label;
YES/NO are clickable, Cross/A or Enter confirms, Circle/B or Escape cancels.
Opening confirmation cannot change slots, load a game or overwrite a save.
The selected button shows a marker and a pressed position for at least
150 ms of visible feedback, with the original menu click sound when
qualified and enabled. A held key or repeated press cannot change the
pending decision. A successful deletion or failure is reported for 1.5 s.

The name must match the selected slot's native file header (3DFX V2:
0x56, then a four-byte field and 16-byte name; Matrox: 16-byte name
at offset zero). The file is moved to
`spNN.sav.deleted-0001` (incrementing the number on collision) alongside
the game executable. No other slot or existing recovery file is changed.
Missing, invalid or mismatched files cannot be deleted. Deletion also
requires the verified original empty atlas pixels cached before the
native save loader can replace them. After success the panel remains open
on the same slot; its original empty thumbnail is restored through the
native dirty-marking pixelmap lock, its localized name and native empty
flag are updated, and loading/deleting the empty slot is disabled.
Other tiles remain unchanged. If validation or the move fails, the
existing save is left untouched. To recover a save, quit the game, move
any new save from that slot somewhere safe first, and rename the recovery
file back to `spNN.sav`. This is a recoverable deletion, not permanent
erasure. No existing save format or installer changes.

Diagnostics: `save_delete_installed`, `save_delete_empty_cached`,
`save_delete_empty_cache_failed`, `save_delete_requested`,
`save_delete_cancelled`, `save_delete_empty_restored`,
`save_delete_recoverable`, `save_delete_failed`.
Verify on both renderers, including empty slots, cancel, repeated
deletion, reopening, restoration and other saved thumbnails.

### High-score name-entry trial (3dfx EN/ES/IT 1.06)

The native results screen keeps the original scores, ranking, name field
and persistence. When the verified native editor is accepting a new
record name and a controller is connected, a compact two-row virtual
keyboard appears. Right stick or D-pad navigates; A/Cross enters the
selected character, X/Square deletes the last character, LB/L1 enters a
space, and Y/Triangle confirms the native name. The original 16-character
limit and physical keyboard input remain in effect. The native editor
does not cancel with Escape, so Start/B are consumed while editing.
A fresh press is required when entering/leaving the editor. No changes
to game timing, rendering during play or save-file handling.
Other retail editions retain the original behavior until their own
results-screen addresses are qualified.

Manual acceptance: earn a new high score, enter a name containing Z, W
and digits, correct a character, confirm, restart and verify the name
and score persisted. Check the subsequent results/continue screen,
disconnect/reconnect while editing, and ensure the physical keyboard
still works. Test build only; native rendering/interaction requires
in-game validation.

### Menu focus and left-stick cursor trial

Two strong visual samples establish the menu. On supported builds, it
stays active while the native engine reports menu phase 0, even when
Alt-Tab or a popup hides the icons. A phase change clears the menu.
The game accepts no controller commands in the background. After
returning, release the buttons and center the sticks to resume input.
Builds without a verified engine phase still require visual evidence.

The left stick now moves the pointer according to elapsed time. Full
deflection moves it by 2.5 visible image heights per second on each
axis. Small movements accumulate fractional pixels. Releasing the
stick or changing focus clears residual motion.

The input tests cover 30 and 60 FPS, shorter intervals under synthetic
load and repeated focus changes with a held button. In game, check slow and
fast movement, switch away and back twice, then verify that each fresh
Cross/A press makes one click. Check that entering a mission restores
steering. Physical controller validation is pending.
