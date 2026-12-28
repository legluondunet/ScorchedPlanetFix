# European FadeLow static research — two Scorched Planet 3dfx editions

## EN/ES/IT — reproduced NO CD and owner-validated six-byte fix (2026-10-30)

In the owner's newer **CUE/BIN** workflow, EN/ES/IT extraction and `--verify`
both succeeded with the four-byte FadeLow-only executable, but a **CD-required**
message appeared in gameplay. This supersedes the earlier assumption that the
video INI setting alone made EN/ES/IT reliably CD-free in all environments.

We compared the original owner-supplied EN/ES/IT PE32
(SHA-256 `9ab6442553d055a14273ee0e3c5a912986662dc0a3cc8512ac716879b5068e5f`,
835,584 bytes) directly with the same drive/media-probe routine in FR/DE.
The EN/ES/IT routine begins at VA `0x435570`, checks drive/file access,
and returns false at **VA `0x43562B`, raw `0x34A2B`**:
`33 C0` (`xor eax,eax`). As with the previously owner-tested FR/DE fix,
the targeted two-byte change is `B0 01` (`mov al,1`).

The owner-validated EN/ES/IT patch combines:
- FadeLow four-byte change at raw `0x487AD`
- Media-check two-byte change at raw `0x34A2B`

The resulting file retains its exact original size, changes **only six bytes**,
and has independently calculated target SHA-256
`66c705a77d290d4bed6abdb4b8b065337aaeb50f9e4480090bbe2dfd5006d35c`.
The exact original hash, PE32 address mapping, original opcode bytes, target
SHA-256 and backup are enforced by the Rust patcher.

The previous FadeLow-only SHA-256
`dec3977ff83758f3a65bc5fe96a6bafaa064bbf34ef93ee9f35593fb65e173bc`
is recognized **only** for migration from the verified retail `.bak`.
The original `.bak` and saved games remain untouched. **The owner has validated the combined EN/ES/IT patch in a CUE/BIN no-CD gameplay test.**
No commercial executable is committed to GitHub.


Status (2026-10-30): **EN/ES/IT FadeLow prototype user-validated in gameplay**; the owner reports "le patch fonctionne". **FR/DE: FadeLow-only test displayed “PAS DE CD”; the owner subsequently reported “validé!” for the combined FadeLow + two-byte CD-media diagnostic copy (2026-10-30). This validates the combination in the user's game test, not the FR/DE FadeLow-only candidate.** This report does not imply all missions, cinematics, or both wrappers have been tested.

This analysis used the two owner-supplied original executables, without modifying them, and compares the palette-fade mechanism with the previously validated US FadeLow 4-byte patch. No original or patched commercial executable is stored in this repository.

## Verified identities and patch offsets

| Edition | Original EXE SHA-256 | Size (bytes) | Fade routine VA | 4-byte threshold VA | File offset | Exact 4-byte test-copy SHA-256 |
| --- | --- | ---: | --- | --- | --- | --- |
| EN/ES/IT (InstallKey 1.06) | `9ab6442553d055a14273ee0e3c5a912986662dc0a3cc8512ac716879b5068e5f` | 835584 | `0x004493A0` | `0x004493AD` | `0x487AD` | `dec3977ff83758f3a65bc5fe96a6bafaa064bbf34ef93ee9f35593fb65e173bc` |
| FR/DE (InstallKey 1.06) | `eff38cedf2408566060b3c7cf39be59c54d23e67b0a4c7cb0725051aa87e1b72` | 836608 | `0x00449660` | `0x0044966D` | `0x48A6D` | `5373c7b24389556b7466932695e7e2d1076531105f9bb879749e783a64898d90` |
| US (InstallKey 1.08, already gameplay-validated) | `fc1374b82b423a9836a9dda496da9960967fd75c3d98c5a0ef39d9fa8be0f80a` | 836608 | `0x004495C0` | `0x004495CD` | `0x489CD` | `0df67600d095e18d8b45b2714236991695011158f3bf7d424fb5185e5eccae45` |

Both supplied European files are PE32 i386, ImageBase `0x00400000`, Windows GUI subsystem. Their complete SHA-256 hashes agree with the previously uploaded edition inventories under `data/cd-inventories/`. The InstallKey version labels are from the CD `autorun.inf`, not proven game EXE version resources.

## Static verification

1. In both European files, x86 instruction `cmp dword ptr [esp+0x404], 0x38D1B717` is found at the matching fade-routine prologue. Its immediate `17 B7 D1 38` encodes IEEE754 float32 approximately 0.0001, same as US.
2. The instruction neighborhood around the immediate is identical between both European editions: `81 BC 24 04 04 00 00 | 17 B7 D1 38 | 53 56 57 0F 8E 1A 01 00 00`. In each binary, this exact 20-byte sequence occurs once.
3. The same fade path contains the palette data update, countdown subtraction and return-state check, whose terminal threshold is `0x3A83126F`.
4. Disassembly with `objdump -d -M intel` finds **35 direct calls** to the respective fade routine and **12 busy-wait backedges** (`jne -22`) that re-call both the edition-specific timer routine and fade routine. Example European timers are `0x00435F10` (EN/ES/IT) and `0x004361A0` (FR/DE).
5. Creating user-only test copies by replacing **only four bytes** of the threshold literal with `AC C5 27 37` (float32 approximately 0.00001, matching the US FadeLow candidate) preserves the full file size and all other bytes. Generated output hashes are recorded above. After copy-generation, each output hash and its four altered byte positions were checked independently.

**Inference, not gameplay proof:** this is very strong static evidence that the same subthreshold-time loss mechanism can affect European fades. Whether it creates the observed real-world Go freeze on a particular Windows/Wine setup remains unverified without a game run.

## Release gate and testing

- The Windows x64 Rust CLI now supports exactly three hash-locked combinations: **US FadeLow + media gate (owner-validated after NO CD on an earlier FadeLow-only install)**, **EN/ES/IT FadeLow + CD-media gate (six bytes; owner-validated)**, and **FR/DE FadeLow + its own media gate (owner-tested)**. Each uses exact original hashes, known raw offsets, expected opcodes, known target SHA-256 and a verified original backup for safe replacement. The US and FR/DE gate offsets differ.
- Trial binaries are separate private output files, supplied only to the original owner via this conversation. **Do not add original or modified commercial EXEs to GitHub, CI, or a public release**.
- Test using an isolated copy of each installed edition, keeping its original `SPVOODOO.EXE` untouched. Launch the alternate-name trial EXE via Lutris/Wine or Windows, repeat the previous Go/mission fade scenario and verify menu, mission transitions, playback, input and audio. Revert simply by selecting the original EXE again.
- Owner validation received for EN/ES/IT on 2026-10-30: the privately supplied four-byte test copy works in the game. The owner then confirmed the **combined** FR/DE six-byte test copy works. Both editions are eligible for their exact tested Rust patch/restore combinations; the new Rust CLI installer and launch commands still require separate end-to-end tests.

No modification to `main`; research and proposed changes are kept in draft PR #5.

legluondunet assisted by ChatGPT (OpenAI).

## Configuration learned from successful EN/ES/IT test (2026-10-30)

The owner extracted the CD, copied `VOODOO` game files into `SPLANET` while excluding `glide.dll`, and created `splanet.ini`. Required configuration in the tested environment:

- `[scorch]` `video=<absolute path to local splanet\\video>`
- `language=4` (**Italian**) in the owner's example
- `HighQualityVideo=1`

We independently inspected the original European PE32 language-resource pointer table and x86 lookup indexed from `base + 4 * language`: `1=english.rez`, `2=french.rez`, `3=german.rez`, `4=italian.rez`, `5=spanish.rez`; index zero is null. For EN/ES/IT, only 1, 4 and 5 are actually present on the CD. For FR/DE, only 2 and 3 are present. Do not configure resource languages missing from the detected edition.

The owner-supplied INI also contains `keymap`, `gamma`, `joystick`, `settings`, and `name`. Whether all these are required for first launch is **not established**. The installer supplies the already established fallback `settings` and generic player name when absent; when they exist, it leaves them untouched. `keymap`, `gamma`, and `joystick` are not fabricated or reset. The user-specific absolute path, name and keymap are deliberately not copied into this public repository.

The installation workflow explicitly omits obsolete original 3dfx hardware drivers `glide.dll`, `sst1init.dll`, and `fxmemmap.vxd`, rather than shipping or installing historic drivers. An external modern Glide implementation remains necessary.

**Confidence boundary:** the owner's original EN/ES/IT installation was tested in-game. The fully automated CLI installer, language-default configuration and patch/restore integration remain subject to CI and owner tests.

## Negative FR/DE gameplay result (2026-10-30)

The owner reports: **« l'executable patché ne fonctionne pas pour le FR-DE »**. This is a negative result for the privately supplied FR/DE four-byte FadeLow prototype, not evidence that the original unmodified FR/DE executable or manual installation also fails. The precise symptom (launch failure, crash, black screen, Go freeze, missing videos, etc.) has not yet been supplied.

Reinspection of the locally supplied original and generated candidate confirms:
- Original SHA-256: `eff38cedf2408566060b3c7cf39be59c54d23e67b0a4c7cb0725051aa87e1b72`.
- Candidate SHA-256: `5373c7b24389556b7466932695e7e2d1076531105f9bb879749e783a64898d90`.
- Four changed bytes only, offset `0x48A6D..0x48A70`: `17 B7 D1 38` to `AC C5 27 37`; file size is unchanged, 836608 bytes.
- Both original European fade functions have comparable machine-code structure, but that does not guarantee equivalent game/runtime behavior.
- FR/DE CD resources include `SPLANET/FRENCH.REZ` and `SPLANET/GERMAN.REZ`, while EN/ES/IT includes `ENGLISH.REZ`, `ITALIAN.REZ`, `SPANISH.REZ`. The corresponding `language` configuration must select only files present in the edition.

**Disposition:** maintain the FR/DE safety gate; do not ship or enable the FR/DE patch. Determine whether the *unmodified* original FR/DE EXE runs in the same test installation, then record the failure stage and any error text before proposing a new binary change. Neither the cause nor a fix is established yet.

## FR/DE “PAS DE CD” reproduction and read-only media-gate investigation (2026-10-30)

The owner provided a screenshot at the game's main menu showing **“PAS DE CD”**, as well as
the original FR/DE `spvoodoo(2).exe`, the corresponding four-byte FadeLow copy,
`rwdlvood(2).dll`, and an INI. Binary SHA-256 verification matches our original
edition inventory, prior FadeLow candidate and shared RenderWare DLL:

- Original: `eff38cedf2408566060b3c7cf39be59c54d23e67b0a4c7cb0725051aa87e1b72`.
- FadeLow: `5373c7b24389556b7466932695e7e2d1076531105f9bb879749e783a64898d90`.
- DLL: `1bd95e0dfeaaa47c53d5e2d4206027968790b928949321efd1eb2bb70f9201de`.
- The INI uses `video= c:\\DE-FR\\splanet\\video`, `language=3` (German),
  `HighQualityVideo=1`; other settings match the user's working EN/ES/IT INI.
  Filesystem presence at that path has not been independently verified.

Read-only disassembly of original FR/DE:
- `0x435800`: enumerate drive letters, call imported `GetDiskFreeSpaceA`,
  construct `%ssplanet\\geometry.rwb`, attempt a read open and then a
  write open. The routine returns true if the read works and the write fails.
- Failure path `0x4358BB`: `33 C0` (`xor eax,eax`) returns 0.
- Success path `0x4358C7`: `B8 01 00 00 00` (`mov eax,1`).
- The three observed direct call sites `0x42E70C`, `0x42E75A`, `0x42E7E4`
  store the returned value into global `0x52B284`; menu logic uses this flag.
- The same underlying drive-probe logic exists in EN/ES/IT at `0x435570`,
  but FR/DE and EN/ES/IT do not necessarily take the same menu paths.
- The screenshot is strong evidence of a missing-media state, not proof that
  the FR/DE FadeLow patch corrupts the executable or breaks fading.

A **private, copy-only**, opt-in combined FadeLow + experimental CD-gate
candidate was prepared for the owner as a controlled diagnostic, NOT for
the GitHub repository or a public release. It changes exactly two more bytes
in addition to the verified FadeLow four-byte patch:

| Site | Original | Experimental | Byte offset |
| --- | --- | --- | --- |
| FadeLow | `17 B7 D1 38` | `AC C5 27 37` | `0x48A6D` (4 bytes) |
| Failed-media-search result | `33 C0` | `B0 01` | `0x34CBB` (2 bytes) |

Resulting experimental EXE SHA-256:
`426882f108348f3e1112597fcbb37af16ef425de5346ecc85425c22c24dc781c`;
PE size remains 836608 bytes. `mov al,1` guarantees only a nonzero low
byte; it does not guarantee EAX equals exactly one. The global is observed
to be consumed as a Boolean in known uses; unknown consumers and effects
have not been exhaustively audited.

**The owner confirmed the combined binary works in the reported game test; this does NOT demonstrate complete CD-free gameplay or eliminate all asset dependencies.** It cannot
supply any missing data files and must not be integrated into the installer.
A non-binary control is to mount the original CD ISO as a read-only CD-ROM
drive in Wine's *Drives* settings, ensuring `splanet/geometry.rwb` exists
under that mapped drive letter. Compare the original unpatched executable
and FadeLow copy in the same installation and INI, then the experimental
combined copy only if desired.

Owner result (2026-10-30): **“validé!”** after testing the combined
FadeLow + media-gate trial. The precise breadth of tested missions,
cinematics, video and audio playback has not been documented.
The combined six-byte candidate (and only that candidate) was promoted
to the Rust edition-specific profile with exact SHA-256 checks, backup
and restore. The CLI installer remains awaiting independent testing
with a real FR/DE ISO. There is **no unverified general-purpose NoCD patch**
for US, EN/ES/IT, or unknown versions.


## Windows retail FR/DE: New Game lag traced to original CD enumeration (2026-11-20)

The owner reports a variable **2.7–7.3 second delay** when opening the
New Game submenu in the verified FR/DE 1.06 retail 3dfx edition.
Our opt-in GameFrame instrumentation showed the original game's thread
spending **2726 ms without any CPU use** between two Glide buffer swaps.
An independently sampled native Windows x86 stack during this wait
contained candidate original-game return address **0x00435855**. The same
original CD-derived FR/DE EXE SHA-256
`eff38cedf2408566060b3c7cf39be59c54d23e67b0a4c7cb0725051aa87e1b72`
was read-only disassembled and independently confirmed:

- At **0x00435800** the game's media check enters its 26-letter drive loop.
- At **0x00435853**, the code does `call esi`. The import address initially
  loaded into `esi` is **0x0057F368**, explicitly named
  **GetDiskFreeSpaceA** in the executable's import directory.
- **0x00435855** is the instruction directly following this Windows API call
  (`test eax,eax`): the stack snapshot's matching candidate.
- The previous six-byte FadeLow+NoCD patch only made the final *failed*
  drive-search path return true at **0x004358BB**. The slow and variable
  drive search was still performed **before** that modified return value.
  This explains why an installed CD-free game can still pause before
  New Game. This is strongly supported by the return address, import table,
  zero-CPU wait and actual observed behavior, although the full unwind
  did not independently symbolicate the kernel EIP.

### Edition-locked short-circuit candidate

For this **one authenticated FR/DE profile only**, replace the six bytes
at its function entry VA **0x00435800**, raw **0x00034C00**:

| Function entry | Machine code | x86 meaning |
| --- | --- | --- |
| Original | `81 EC 18 01 00 00` | `sub esp, 0x118`, start full media search |
| New | `B8 01 00 00 00 C3` | `mov eax,1; ret`, immediate success |

Its original exits at VA `0x4358C6` and `0x4358D5` both use a
**plain `ret`** (no callee-popped arguments), and three call sites were
previously identified at `0x42E70C`, `0x42E75A`, `0x42E7E4`.
Thus returning the same Boolean `1` from the entry point avoids
enumerating Windows drives, without changing caller stack alignment.
Keep FadeLow's original four-byte threshold patch and the existing
two-byte gate return patch; the new change is the six-byte *entry* edit.

Locally generated and independently SHA-256 verified, using the owner's
authenticated original EXE **only for research** (not added to the
repository), the final patch is 836,608 bytes and has SHA-256:
`2a6051d3d48707ccda5368b7eda579fa6b4a118f9ede26831934c08c232c525e`.
The installer applies this only after original-file hash checks, PE section
and opcode checks, with a verified original `.bak`. It recognizes the
previous six-byte build hash
`426882f108348f3e1112597fcbb37af16ef425de5346ecc85425c22c24dc781c`
for safe migration (now automatic on normal launch after the full immutable-file audit).
An absent/altered original backup is a hard failure. No commercial
EXE is bundled, hosted or committed; only the replacement *instructions*
and verified hashes reside in GPL source code.

**Status:** compiled patch still needs maintainer's real Windows gameplay
test, especially **instant New Game menu opening**, transition to play,
videos, sound, input, return from Alt-Tab and clean exit. A build/CI
success does not imply gameplay is validated. Other editions retain
their existing patch paths until independent evidence warrants changing them.

## December 25: extend the existing New Game drive-scan correction to all retail 3dfx editions

The owner reproduced the profile-selector freeze using the EN/ES/IT 1.06
installation (the December 24 installer audit identifies its previously
supported six-byte EXE). December 25 runtime sessions show 8126 ms / 15 ms
thread CPU and 2717 ms / 0 ms thread CPU outside Glide buffer swaps. These
are consistent with the previously diagnosed Windows drive-enumeration
stall, not proof of an identical call stack for the new sessions.

The same scan routine was independently read-only disassembled in all
four exact owner-supplied original PE32 files. The alternate FR/DE source
was extracted from the owner's original ISO after independently verifying
the ISO and EXE SHA-256, not inferred from the coincident EN/ES/IT offsets.
Each function uses the same GetDiskFreeSpaceA import and the same loop and
plain-return exits; each original prologue and PE .text mapping was
validated. Extend the existing FR/DE search short-circuit to the other
three known profiles, preserving the prior FadeLow and media-gate edits.
The FR/DE retail target remains byte-identical to its prior corrected
version. SHA-256 and changed-byte counts were independently computed
in memory against all four originals.

| Edition | Scan entry VA | Raw offset | Final SHA-256 |
| --- | --- | --- | --- |
| US 1.08 | 0x435760 | 0x34B60 | `6c4613bd1c725eceb1e2200e9aea6d88320cd631f14e7693a3c52db76a5dc88b` |
| EN/ES/IT 1.06 | 0x435570 | 0x34970 | `9154b85fc483a4cf2e9db92c2841c8b2ac080b293bf23e224434026d4fe51cf1` |
| FR/DE 1.06 | 0x435800 | 0x34C00 | `2a6051d3d48707ccda5368b7eda579fa6b4a118f9ede26831934c08c232c525e` |
| Alternate FR/DE 1.06 | 0x435570 | 0x34970 | `aae6172cf68d8ab1ce4a28855ff0b4c0bb37a904bba0f3b851f25cd739e557da` |

All four results preserve file size and change exactly eleven byte values
across the three verified sites. The previous known six-byte hashes and
already accepted FadeLow-only hashes stay eligible for automatic upgrade
or explicit restoration ONLY with a matching original backup. Normal
launch audits the entire installation before the recognized EXE upgrade;
`--verify` remains read-only. An exact stock original is also a valid
upgrade source and can supply its own backup. No reinstall, original
media insertion or save migration is needed for an intact existing installation. Unknown or altered binaries stay
rejected. Matrox, renderer pacing, gamepad configuration and the FPS
overlay are unchanged.

Validation pending: physical Windows test (open New Game repeatedly,
start the first mission and confirm normal audio/video and input), then
Wine and the other editions as available. Do not equate static similarity
or a successful CI build with a confirmed gameplay fix.
