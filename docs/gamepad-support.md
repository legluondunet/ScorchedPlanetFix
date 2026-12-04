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
