# ScorchedPlanetFix

> **Development branch (PR #36):** ScorchedPlanetFix 2.1 is migrating
> to the CrimsonSkiesFix-style layout with ONE `game/` directory,
> `ScorchedPlanetFix.ini` and logs beside the launcher, fix-owned
> `state/` and `docs/`, and renderer DLLs alongside the game's EXE.
> [Read the proposed v2.1 layout](docs/unified-layout.md). This is
> experimental and **not yet the published v2.0.2 release**.
>

**Play *Scorched Planet* (1996) on Windows and Linux (Wine / Proton) using an integrated open-source Glide renderer.**

[![Windows CI](https://github.com/legluondunet/ScorchedPlanetFix/actions/workflows/rust-fadelow-patcher.yml/badge.svg)](https://github.com/legluondunet/ScorchedPlanetFix/actions/workflows/rust-fadelow-patcher.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/License-GPL--3.0--or--later-blue.svg)](LICENSE)

ScorchedPlanetFix is a Windows x64 console installer, patcher, verifier and launcher for the original 32-bit game. It installs from your own ISO or CUE/BIN image, applies exact-edition FadeLow and No-CD patches, checks original assets with SHA-256 and launches the game.

## Version 2.0.2 — GameFrame only

**The only supported Glide wrapper is GameFrame Glide → OpenGL.** The Windows x64 launcher embeds a verified Windows x86 `glide.dll` built from pinned, Apache-2.0 [GameFrame source](https://github.com/tanepiper/game-frame), with Scorched-specific fixes.

- **No nGlide support**, no proprietary wrapper detection, download, copying, configuration or fallback.
- One borderless window using the **existing desktop resolution** (no display-mode switching), with 4:3 image centered and not stretched.
- 60 FPS limiter and keyboard/mouse input in the same game window.
- 3DFX ground-vehicle physics correction at 60 FPS (automatic; preserves the native world-update and rendering cadence).
- Automatic ISO/CUE installation, verification, patching and launching; second launches use the existing `splanet/` directory without re-extraction.
- The v2.0.2 release provides `--launch-no-verify` to start `splanet/spvoodoo.exe` directly without checking any installed game or Glide DLL files. This is an explicit diagnostic opt-out, not the default.
- Your original CD image is never modified or redistributed; the installer patches a verified copy of the game executable and preserves the exact original in `.bak`. Save files remain writable for normal gameplay, and immutable game assets are checked by SHA-256.
- Two append-only logs beside the launcher: `ScorchedPlanetFix_installer.log` for installation, verification and launching, and `ScorchedPlanetFix.log` for the GameFrame DLL. Each session has a shared `session_id`.
- v2.0.1 adds a [compact red version-commit signature](docs/main-menu-version-probe.md) at the bottom-right of the game's original root menu. It persists when hovering buttons or opening the Language, Quit and New Game panels; it disappears in videos and gameplay.
- Older, unknown or modified regular `glide.dll` files are **not loaded**. On normal launch, after validating immutable game files, they are replaced with the verified bundled GameFrame DLL using a short-lived rollback file that is deleted after success. **No new permanent `glide.dll.bak` is created**; any existing legacy `.bak` remains untouched. Identical DLLs are left as-is. Symlinks and non-regular paths are rejected.

**Breaking changes:** nGlide and arbitrary third-party Glide DLLs are unsupported. The obsolete `--3dfx-logo` (nGlide-specific) and `--launch` switches are rejected.

> **Release history:** v2.0.2 adds separate installer/GameFrame logs, `--launch-no-verify`, read-only `--inspect` and `--verbose`. v2.0.1 includes the new version signature, automatic Glide DLL migration and safer installation checks. The [v2.0.0 release](https://github.com/legluondunet/ScorchedPlanetFix/releases/tag/v2.0.0) is preserved with its original behavior (external `glide.dll` must be moved aside manually). The [v1.1.0 release](https://github.com/legluondunet/ScorchedPlanetFix/releases/tag/v1.1.0) requires nGlide. GitHub Actions artifacts are temporary development builds; use the [latest published release](https://github.com/legluondunet/ScorchedPlanetFix/releases/latest) for a permanent download.

## Supported disc editions

| Edition | Languages | FadeLow | No-CD |
| --- | --- | :---: | :---: |
| US InstallKey 1.08 | English | ✅ | ✅ |
| Europe InstallKey 1.06 | English, Spanish, Italian | ✅ | ✅ |
| Europe InstallKey 1.06 | French, German | ✅ | ✅ |
| Europe alternate FR/DE ISO InstallKey 1.06 | French, German | ✅ | ✅ |

All executable changes are specific to verified original SHA-256 fingerprints. See [edition support](docs/cd-editions.md). The development build also eliminates the redundant blocking CD drive scan in all four hash-verified retail 3dfx executables. Normal launch automatically upgrades recognized former patches after the complete game-data audit, using an intact original `game/spvoodoo.exe.bak`. An exactly recognized unpatched original can also be patched and backed up automatically. Saves and personal settings are preserved. Gameplay validation is pending for the three newly covered variants.

## Installation and launch

Download the [latest published release](https://github.com/legluondunet/ScorchedPlanetFix/releases/latest). Development builds from [`main` CI](https://github.com/legluondunet/ScorchedPlanetFix/actions/workflows/rust-fadelow-patcher.yml) are for testing. Place `ScorchedPlanetFix.exe` beside a supported ISO or CUE/BIN image, then launch it.

```powershell
.\ScorchedPlanetFix.exe
```

The first launch extracts and patches the image in a private staging directory, installs GameFrame from the EXE, verifies the installation and starts the game. Later starts detect `splanet/`, verify the edition and its immutable data, apply any recognized executable update if needed, then play without a disc image. Unknown or corrupted game installations are refused and never overwritten.

Additional commands:

```powershell
.\ScorchedPlanetFix.exe --install-only
.\ScorchedPlanetFix.exe --launch-no-verify
.\ScorchedPlanetFix.exe --verify
.\ScorchedPlanetFix.exe --inspect image.iso
.\ScorchedPlanetFix.exe --inspect image.cue image.bin
.\ScorchedPlanetFix.exe --inspect image.cue image.img
.\ScorchedPlanetFix.exe --verbose
.\ScorchedPlanetFix.exe --help
.\ScorchedPlanetFix.exe -h
.\ScorchedPlanetFix.exe --version
```

- `--inspect`: read-only unknown ISO/CUE file inventory, optional separate BIN/IMG
  data track. Writes a separate `ScorchedPlanetFix_inspect.log` beside the
  launcher without installing or running the game. Positional CD images
  without `--inspect` are no longer accepted.
- `--verbose`: detailed diagnostics, combinable with other commands.
- `--help` and `-h`: same help.
- `--verify`: **read-only** audit of the game, original backup, patch, INI and exact GameFrame DLL. Does not launch.
- `--launch-no-verify` (**v2.0.2**): launch the expected installed `splanet/spvoodoo.exe` directly, bypassing all game file existence, integrity, and Glide DLL checks. Never installs, repairs, patches, or replaces files; if the executable is missing, the OS reports a launch failure. Use only with trusted local game files and DLLs.
- `--install-only`: install or repair a recognized installation without launching; ordinary launch automatically upgrades recognized previous game executables.
- No nGlide flags, registry changes or external wrapper setup.

### Moving from v1.1.0 / external Glide

An older `game/glide.dll` from another wrapper or GameFrame build is replaced automatically after the game audit, with no permanent backup. The earlier DLL is held in `.glide-gameframe-rollback.tmp` solely until the new DLL is verified, then that temporary file is deleted. Any `glide.dll.bak` already present from an older installation is preserved without alteration (not silently deleted). `--verify` stays strictly read-only; symlinks and non-regular active DLL paths are not replaced.

### Frame rate limit and optional counter (3DFX and Matrox)

```ini
[Graphics]
FPSLimit=60
ShowFPS=0
```

Set `FPSLimit` in `ScorchedPlanetFix.ini` to an integer from 1 to 60.
**60 FPS is the default and maximum** for both renderers, even with
3DFX VSync disabled. On a normal launch, the launcher automatically
replaces old values of `0` or `61` through `240` with `60`.

Set `ShowFPS=1` and restart to display the measured frame rate at the
top-left inside the 4:3 image. The counter updates about once a second,
does not change `FPSLimit`, and does not require logging, a controller,
or an external overlay. Existing INIs receive the missing option with
the default 0 without resetting user settings. Both presentation paths
draw the label without altering game pixels or the diagnostic captures.

### 3DFX vertical synchronization

```ini
[3DFX]
VSync=1
```

Set `VSync=0` to disable vertical synchronization; restart to apply the
option. The 3DFX OpenGL wrapper requests the corresponding swap interval
on its presentation window. If the driver does not support swap control,
the renderer keeps its native presentation behavior. Driver overrides
may also take precedence. This option is separate from the game's
`[Graphics] FPSLimit`, and does not apply to Matrox. Synchronization may
affect the achieved frame rate and input latency. Existing INIs receive
the missing option automatically (default 1).

### Optional 3DFX atmosphere enhancement

In the root `ScorchedPlanetFix.ini`:

```ini
[3DFX]
EnhancedAtmosphere=0
```

Set this option to `1` for a softer distant fog and a less black horizon
in the 3DFX/GameFrame edition; restart the game to apply changes. The
default `0` preserves the original renderer behaviour. This is an
visual preference, not a verified Voodoo accuracy fix.
It is ignored by Matrox and leaves the controller, display aspect ratio,
HUD, menus and videos on their normal paths. Existing INIs receive the
missing option automatically without resetting other values. An earlier
`[Features] Enhanced3DFXAtmosphere` value is migrated to
`[3DFX] EnhancedAtmosphere`; an existing new value takes precedence.
The validated selective far-world mode replaces the earlier broad effect.
The default remains 0; enable it independently of the shadow option below.
Separate developer trials are documented in the GameFrame implementation notes.

### 3DFX dynamic projected shadows

```ini
[3DFX]
DynamicShadows=1
```

The validated AC renderer softens and combines the actual game-projected
shadows, including the mothership's interior seams, without modifying
physics or assets. Enabled by default for supported 3DFX game signatures
(verified EN/ES/IT 1.06); unrecognized origins retain native rendering.
The seam resolve requires the OpenGL 4.5 fast path, with the existing
slower coverage fallback on other supported drivers. Set
`DynamicShadows=0` and restart to restore original shadow rendering.
The setting does not affect Matrox. Missing options are added to existing
INIs without resetting user values. The exact LFB dirty-page optimization
is enabled on normal 3DFX launches with full-scan fallback when unavailable.
Developer trial environment overrides remain available for enabled effects;
clear old trial variables for normal play.

### Platforms

The combined GameFrame build was validated by the maintainer on **Windows 11, Wine-staging and GE-Proton**. The v2.0.0 release candidate was separately exercised on native Windows 11 and Wine-staging 11.17, including installation, launch and verification. CI builds and checks the Windows x64 launcher and integrated x86 Glide DLL.

On Linux, use a Wine/Proton environment with working **32-bit OpenGL graphics drivers**:

```bash
wine ScorchedPlanetFix.exe
```

Windows DPI scaling may make logical desktop dimensions different from physical panel pixels; GameFrame sizes its window to the current logical desktop without changing the display mode or refresh rate.

## License and documentation

ScorchedPlanetFix: **GPL-3.0-or-later** ([LICENSE](LICENSE)). Bundled GameFrame: **Apache-2.0** (license included in the Windows distribution). No original game files or third-party proprietary drivers are shipped. Independent community compatibility project maintained by **legluondunet assisted by ChatGPT (OpenAI)**.

[v2.0.2 release notes](docs/release-notes-v2.0.2.md) · [v2.0.1 historical notes](docs/release-notes-v2.0.1.md) · [Pre-release audit checklist](docs/pre-release-audit-post24.md) · [Menu signature implementation](docs/main-menu-version-probe.md) · [v2.0.0 release notes (historical)](docs/release-notes-v2.0.0.md) · [Windows installer and migration](docs/windows-cli-installer.md) · [GameFrame implementation](docs/gameframe-experiment.md) · [v1.1.0 historical notes](docs/release-notes-v1.1.0.md)

### Development branch — native Matrox configuration (19 November 2026)

The experimental PR #36 now uses the player's tested English/maximum-quality
Matrox native `splanet.ini` defaults. Automatic MSI95 BMP screenshots are
disabled; manual F12 remains available. Root `ScorchedPlanetFix.ini`
now places `FPSLimit=60` in `[Graphics]` and adds a disabled
`[Cheats] UnlimitedFuel=0` placeholder. The native fuel cheat is **not yet
implemented** and an enabled option is rejected, rather than silently
pretending to work.

### Native in-game cheats (PR #36, experimental)

`[Cheats]` now lists `ALIAH=0` (invulnerability) and
`FATAL=0` (all weapons and ammunition), alongside `UnlimitedFuel=0`.
The native codes are typed during gameplay. Automated activation via INI
is not yet proven and enabling either option returns an explicit
unsupported-feature error. Some third-party lists use `ALLAH`
instead of `ALIAH` for invulnerability; the project preserves the
user-requested `ALIAH` spelling until game testing resolves the ambiguity.

### Debug logs and preserved OEM reference binaries (2026-11-20)

A fresh root `ScorchedPlanetFix.ini` now includes human-readable comments
for every option and `[Debug] Log=0`. Use `Log=1` to enable a new
noncumulative runtime log for GameFrame or Matrox. The installer's own
noncumulative `ScorchedPlanetFix_installer.log` remains available in either
mode. Matrox's original executable remains authenticated at
`game/splanetw.exe.bak`, but proprietary DLL backups are no longer
created or required; the original MSI95 is verified against the user's
CD during extraction and discarded.

### First-run diagnostic collection (2026-11-20)

On a clean installation the first verified game launch produces BOTH
`ScorchedPlanetFix_installer.log` and `ScorchedPlanetFix.log`, even with
the default `[Debug] Log=0`. After the first normal game exit the
launcher records the completion in `state/`. Normal subsequent
`Log=0` play keeps the original runtime diagnostic file without
updating it. `Log=1` allows a fresh log per game session.
The root INI never changes its `Log=0` default automatically.

### Multiple Matrox screenshots without overwriting (2026-11-20)

Every separate **F12** keypress on the Matrox edition generates a unique
numbered pair in `game/`: `matrox_capture_0001_frame.bmp` and
`matrox_capture_0001_coverage.bmp`, then `0002`, `0003`, etc.
Existing screenshots are preserved across launches and the files are
opened with the Windows no-overwrite `CREATE_NEW` flag. Release F12
between captures. Attach both files with matching numbers when reporting
the menu transparency and world rendering issues.

### Automatic update of the installer-owned Matrox MSI95 DLL (2026-11-20)

A prior clean-room MSI95.dll may come from any experimental PR #36 build,
and its SHA-256 necessarily differs when the source or compilation changes.
The launcher authenticates **all 66 OEM reference files on the source CD**
before installation. For an existing installation, it authenticates the
**65 preserved original files** (including `game/splanetw.exe.bak`) and
the hash-locked patched executable, *before* automatically replacing a
different/missing `game/msi95.dll` with the DLL
embedded in the new ScorchedPlanetFix.exe. A temporary staging/rollback
transaction protects against errors; no new persistent `.bak` is made for
the launcher-owned DLL. All assets, saves and native INI values are preserved.

A normal launch or `--install-only` updates the driver as needed. The
read-only `--verify` mode still checks without modifying anything, and
`--launch-no-verify` retains its existing unchecked semantics. Runtime
messages explicitly record the old/new DLL hashes when an upgrade occurs.

### Matrox msi95.dll ownership rule (2026-11-20)

`game/msi95.dll` is exclusively an installer-managed rendering DLL.
On every verified Matrox prepare/launch (or `--install-only`), after
authenticating the original OEM game files and the patched EXE, the launcher
compares its SHA-256 with the DLL embedded in the running installer:

- **Identical:** keep the existing file byte-for-byte without rewriting it.
- **Different, whether recognized or not:** replace it automatically with
  the verified embedded DLL. No legacy SHA-256 allowlist and no user action.
- **Missing:** restore the embedded DLL.
- A temporary rollback protects against failed updates; it is removed after
  successful verification. No persistent backup for launcher-supplied DLLs.
- No proprietary DLL backup is created. The original Matrox MSI95 is
  verified from the user-owned CD and omitted from the installed tree.
  An old authenticated `msi95.dll.bak` is cleaned up automatically.
- A symlink or non-regular file is rejected rather than followed for safety.

The explicit read-only `--verify` mode never performs replacements.

### Experimental Matrox crash investigation (2026-11-20)

The OEM Matrox driver replacement is verified, but a user Wine 11.19
session crashed in `splanetw.exe` after a scene transition at frame 498.
Access violation: `0xC0000005`, game EIP `0x00494965`, read address
`0x00000024`. The source of the null pointer is not yet established.
The experimental MSI95 now records instruction bytes near the fault in
`ScorchedPlanetFix.log` when `[Debug] Log=1`; this addition does not
modify the game or intercept fault handling. The launcher accurately
identifies status `0xC0000005` as a crash. Native gameplay testing and
review of the instruction trace are required before merging PR #36.

### Matrox OEM scene-transition NULL guard (2026-11-20)

Two Wine 11.19 sessions demonstrate a deterministic **game-owned** access
violation at `splanetw.exe+0x94965` (read of `0x00000024` when `ESI=0`).
Analysis of the exact original OEM game EXE from the user's CD identifies
the call path `0x0042DB41 → 0x004186A0 → 0x00494960`: a resource cleanup
path checks an unrelated state value, then attempts to dispose of a NULL
resource handle. The game function contains an *existing* NULL-argument
handler at `0x004949E9`, but dereferences the handle **before** reaching
that check.

The installer now applies a targeted, signature-verified 16-byte NULL
guard to this function (no other game binary edits). It inserts a guard
in the verified unused 13-byte INT3 code cave immediately preceding
the function, branches to the *existing* NULL handler on NULL input,
and resumes the original code unchanged for non-NULL input.
No proprietary code or full game EXE is bundled. The executable must
match the exact authenticated OEM original SHA-256.

For existing installations, the exact previous installer-patched
`game/splanetw.exe` (SHA-256 `333de76b...`) is automatically upgraded
in place to the guarded SHA-256 `52b5f604...` using a verified temporary
rollback transaction. No new `.bak` is created; the authentic original
`game/splanetw.exe.bak` is preserved. Unknown/custom executables are
rejected, and the strict read-only `--verify` option performs no migration.

**The patch is experimentally justified by disassembly and crash logs,
but its gameplay impact is not yet verified under Wine/Windows.
PR #36 remains draft and unmerged pending real-world validation.**

### Repeated-click crash in Matrox briefing (experimental guard, 2026-11-20)

Repeated clicking on the mission briefing can lead to an object-list entry
with value `0x00000002` being dereferenced as a pointer at `0x004858CE`.
The exact OEM PE32 disassembly shows a loop that fails to validate entry
alignment. A **16-byte** signature-verified guard now skips DWORD-misaligned
entries, preserving the original iteration and behavior for aligned pointers.
This is defensive: it does not yet explain how the invalid entry enters
the list, and requires gameplay testing. The installer upgrades exact known
prior patched EXEs automatically, preserving `splanetw.exe.bak` and never
creating a DLL backup. A fresh ISO install produces the guarded executable
directly, without bundling game code.

### Matrox briefing crash: removed 256-allocation MSI95 limit (2026-11-20)

In a reproducible rapid-briefing-click Wine 11.19 crash, the experimental
MSI95 DLL exhausted its own arbitrary **256-live-heap tracking table**:
the log shows **41 rejected 4-page texture allocations**, then the game
dereferenced a NULL table at `0x00482DEC`. This is a serious and previously
unrecognized driver limitation. The DLL now tracks allocated texture heaps
in a dynamically growing table, rather than returning NULL once 256 are
live. The previous Matrox EXE guards remain experimental; game and
renderer behavior under Wine is **not yet validated** after this change.

### Matrox mission exit crash: scene-list diagnostics (2026-11-20)

The dynamic MSI95 heap limit fix allowed the game to progress beyond
repeated briefing clicks and into gameplay. However, quitting via
the main menu still produced `0xC0000005` at `splanetw.exe:0x0048302D`
after frame 4152. The game's own list manager has a NULL
item-table pointer while its element count is nonzero; a previous
crash at `0x00482DEC` involved the same type of routine.
No MSI95 heap allocation rejects or OOMs occurred in this run.

This experimental build adds diagnostic-only `AV_SCENE_LIST`
and `AV_HEAP_TRACKER` snapshots when `[Debug] Log=1`.
It intentionally makes **no third speculative game EXE patch**;
shutdown stability remains unverified. Please test quitting from
the main menu and send the new `ScorchedPlanetFix.log` if it crashes.
