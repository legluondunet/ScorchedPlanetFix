# Version-commit overlay on the original root menu (PR #24)

This feature was merged in [PR #24](https://github.com/legluondunet/ScorchedPlanetFix/pull/24) and refined in [PR #25](https://github.com/legluondunet/ScorchedPlanetFix/pull/25). It ships in **v2.0.1**, not the historical v2.0.0 release.

## Shared presentation update (2026-12-22)

Both renderer paths display the actual launcher version and commit in the
**lower-right of the centered 4:3 image**, not in a black bar. The fix-owned
5×7 pixel font is shared between the Rust GameFrame patch and the Matrox
renderer. The lettering is pale gold to remain legible on the original red
menu, with no background panel. Placement uses a 640×400 logical canvas
(6 pixels right and 4 pixels bottom margin), scaled with the image.
The suffix `- 3DFX` or `- Matrox` identifies the selected edition.
The lower-left return-to-game instruction is deliberately left free. Matrox uses a private RGB565 copy only
on recognized root-menu frames (GDI and Vulkan), so the native buffer,
rasterizer, capture diagnostics and controller input are unchanged.
Both use the existing title/icon evidence, independent of SDL authorization;
known non-menu phases suppress the label. Physical Matrox validation and
updated 3dfx visual validation are pending.

The following describes the original v2.0.1 implementation for historical
reference; the shared presentation above supersedes its full-window
placement and red lettering.

## How it works

- The x64 launcher passes `ScorchedPlanetFix <version>-<commit>` to its embedded
  x86 GameFrame Glide renderer. The text is generated with built-in 5x7 glyphs,
  not an external font or copyrighted game assets.
- After GameFrame presents a frame, a conservative **menu-title and corner-icon visual
  recognizer** checks the gold OPTIONS heading plus the globe, New Game and Quit
  icons in the original *root menu*. The heading stays visible when hovering
  buttons or opening in-menu popup panels; individual corner icons may be
  covered or dimmed. Entering the menu requires the title and two of those
  icons, while staying there requires the title and at least one. A maximum
  three-frame detection dropout prevents flicker during hover transitions.
  The sampling coordinates are normalized to the centered original picture,
  so the resolution can vary.
- When the stable heading and sufficient corner-icon evidence are recognized, it draws **original menu red (#980808, RGB 152/8/8)** text at the
  **bottom right of the presentation surface, without a frame**, into the final
  OpenGL buffer. The built-in 5x7 pixel glyphs are preserved, but the on-screen
  signature is scaled to **two-thirds** of its previous dimensions (14 px -> 9 px
  high) using nearest-neighbor filtering, keeping the same bottom-right margins.
- While the original root menu is visible, the signature remains visible
  above its **Language, Quit confirmation and New Game popup panels**, and when
  hovering Quit. When leaving for a video or mission, recognition fails and
  the overlay disappears after at most four consecutive frames without menu
  evidence. Unknown scenes intentionally fail closed. It never changes the
  game's actual Glide framebuffer or original assets.
- `SCORCHED_MENU_PROBE` and `SCORCHED_MENU_OVERLAY` records go to the DLL's
  `ScorchedPlanetFix.log`. Starting with v2.0.2, installer and launch
  events go to `ScorchedPlanetFix_installer.log` instead; correlate both via
  `session_id`. The published v2.0.1 binary used one unified log.

## Important limitations

This is deliberately **not** a universal engine-state hook. The screenshot
provides visual evidence for the original root menu of the tested
EN/ES/IT edition, but does not establish that the colors and positions are
identical for every supported ISO or every video rendering path. Recognition
may require further adjustment when the final release candidate is tested on
Wine, Windows and other editions. The existing logic intentionally hides the
signature when recognition is inconclusive.

The title in the supplied screenshot reads `OPTIONS`, but that screen also
contains New Game, Load Game and Quit buttons: this is the targeted root menu.

## Focused regression test (one run)

Use v2.0.1 or a CI artifact built from its release preparation branch. The historical v2.0.0 release does not contain this overlay.

1. Launch the game normally. After a successful immutable-file audit, any
   existing regular `glide.dll` differing from the bundled GameFrame is
   moved to `glide.dll.bak`, replacing any existing regular backup, before
   installing the embedded DLL. This includes unrecognized external wrappers
   and older experimental builds. No new suffixed backups are created;
   symlinks and non-regular paths are rejected. Check the `GAMEFRAME:` entries in the log.
2. Stay at the original 8-button root menu (the screen titled OPTIONS)
   for at least 8 seconds. Expect `ScorchedPlanetFix <version>-<commit>` in the
   lower-right of the 4:3 image in pale gold, without background or frame (current development build).
3. Hover the Quit button and open the Language, Quit and New Game popup
   panels, each for at least five seconds. Expect the label to **remain
   visible** in all four states, without blinking.
4. Start a mission for at least 8 seconds; verify the label **disappears**
   and does not remain visible in gameplay or any videos.
5. Alt+Tab and return, verify display/focus stability, then quit and
   share both `ScorchedPlanetFix_installer.log` and `ScorchedPlanetFix.log`
   plus a root-menu screenshot when testing a new development build.

If the label does not appear or disappears in a popup, look for
`SCORCHED_MENU_OVERLAY:` score and transition records. A label that persists
outside the root menu blocks publication
of the next release. The original PR #24 was merged after visual maintainer
approval; see the [release-readiness checklist](pre-release-audit-post24.md) for
remaining platform/edition regression requirements.
