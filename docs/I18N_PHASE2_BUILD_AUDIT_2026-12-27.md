# Phase 2 i18n build and ELF audit — 2026-12-27

## Scope

This record captures the current Phase 2 runtime-i18n profile build evidence for the Sony ILCE-7RM3 RAM extension menu.

- Working branch reported by the local checkout: `docs/i18n-phase3-roadmap-v34`
- Last known local HEAD: `537f0236ca5adc9ebce3fb2198cd03101005318a`
- Build outputs are local, ignored build artifacts; they are not committed release assets.
- No production source or feature-manifest changes were made for this audit.
- No camera deployment or physical-camera test was performed as part of this work.

`CURRENT_HANDOFF.md` and `DEVELOPMENT_JOURNAL.md` were not found at the repository root on the inspected GitHub branch. The similarly named uploaded `DEVELOPMENT_JOURNAL.md` belongs to the separate SonyILCE Android companion-app repository and is deliberately not modified or treated as the RAM-extension-menu journal.

## 1. Build environment

- LLVM tools: `C:\Program Files\LLVM\bin`
- Firmware library input directory:
  `C:\Users\Abu Dhiyaa ERZR\Videos\SONY FW\extracted_fw_a7iv\firmware.tar_unpacked\0700_part_image\dev\nflasha7_unpacked\lib`
- Extraction directory name: `extracted_fw_a7iv` (a misleading legacy folder name; it does **not** identify the firmware image actually extracted).
- Actual firmware source: `Update_ILCE7RM3V310.exe`, extracted with `fwtool-a7iv`; the resulting firmware contents are ILCE-7RM3 v3.10.
- Original library directory used in the recorded build environment:
  `C:\Users\Abu Dhiyaa ERZR\Videos\SONY FW\extracted_fw_a7iv\firmware.tar_unpacked\0700_part_image\dev\nflasha7_unpacked\lib`
- The extraction also contains a second copy under `nflasha3_unpacked\initrd.img_unpacked\lib`.
- Libraries present:
  - `libc-2.11.2.so`
  - `libdl-2.11.2.so`
  - `libpthread-2.11.2.so`

### Firmware provenance re-verification (2026-12-27)

The user independently rechecked the original extraction and the repository's staged firmware inputs. The extraction contains the ILCE-7RM3 build marker `37113_08.2019110603` in both `nflasha3_unpacked\initrd.img_unpacked\version.txt` and `nflasha7_unpacked\version.txt`.

The following SHA-256 fingerprints were confirmed against the original extracted files:

| File | SHA-256 | Result |
|---|---|---|
| `libc-2.11.2.so` | `BCEB5CFB7769B54BF9C9D178B8A5F4579531C0F60E673CBCAE872A8C7A3508FB` | Match |
| `libdl-2.11.2.so` | `EC86A3438CF7DF1951BE3023B3DDC90D5B6360FA48E60D20CC8B497A6345EF35` | Match |
| `libpthread-2.11.2.so` | `938387093567F5721BDEAFA5BF68275D3A8705C8C6536745358E229AF27FCAB8` | Match |
| `viewStlrec.uxc` | `84F165E009B6C379D0336E9E8508B3C4214DD045FD8D624FE448B1FBD91F427E` | Match |

The three libraries in `nflasha7_unpacked\lib` were also compared with the corresponding files in `nflasha3_unpacked\initrd.img_unpacked\lib`; all three pairs were byte-identical by SHA-256 and file size.

The user then verified that the repository's staged copies under `firmware\lib` have the same three SHA-256 fingerprints. The staged UXC file at `firmware\usr\share\app\viewStlrec.uxc` is 30,560 bytes and has the same SHA-256 as the original `nflasha15_unpacked\share\app\viewStlrec.uxc`.

The build script's resolver prefers an explicit `--fw-lib-dir`, then `A7R3_FW_LIB_DIR`, then an existing `SDK_DIR/firmware/lib` (before its extraction fallback). The recorded build environment above points directly to the original `nflasha7_unpacked\lib` directory; its contents are now fingerprint-verified as A7R III v3.10 libraries. The directory's `a7iv` name is therefore not evidence of A7IV firmware provenance.

**Evidence boundary:** This verifies the identity of the original extracted files and the matching staged copies. It does not independently reconstruct every historical process environment variable or prove which UXC candidate path was selected when a local generated dual-HUD header was first created. No rebuild was performed for this provenance correction, and the existing artifact hashes recorded below were not changed or regenerated.

## 2. Successful profile builds

Both profiles were built with `tools/build_addon.py` using the recorded A7R III v3.10 firmware library directory.

| Profile | Output | File size | SHA-256 |
|---|---|---:|---|
| `video` | `build\i18n_phase2\video\demo_native_tab7_ram.so` | 634,632 bytes | `DEE3D8409A4BDF070149F753E4CF9AEC050C21FDAA19338173DB056450BAF94C` |
| `lite` | `build\i18n_phase2\lite\demo_native_tab7_ram.so` | 546,116 bytes | `3AF0D7FCB0F7D8407F0701133ACBAE6CB924AA72175CE286560462CCE10FD845` |

### Build-script verification

Both builds reported:

- `DT_NEEDED`: `libc.so.6`, `libdl.so.2`, `libpthread.so.0`
- No unresolved external symbols according to the build script's export-name check.
- `video`: one weak undefined symbol, `pthread_create`.
- `lite`: `memcpy` (global) and `pthread_create` (weak), both accepted by the build script's symbol-export check.

### Manual ELF inspection

Both artifacts were inspected with `llvm-readelf` and `llvm-size`.

Common findings:

- ELF32, little-endian, ARM, shared object (`ET_DYN`).
- Direct dependencies are the expected three libraries.
- Dynamic flags include `SYMBOLIC` and `BIND_NOW` / `NOW`.
- No `DT_RELCOUNT` entry was present.
- `REL`/`RELSZ` relocation tables are present; these are not themselves a failure.
- `R_ARM_RELATIVE` relocations appear in the relocation output. These are normal relative relocations in a position-independent shared object and are distinct from the `DT_RELCOUNT` dynamic tag.

`lite` additional findings:

- `.rel.plt` contains two `R_ARM_JUMP_SLOT` relocations:
  - `memcpy@GLIBC_2.4`
  - `pthread_create@GLIBC_2.4`
- Its version-needs section requests `GLIBC_2.4` from `libc.so.6` and `libpthread.so.0`.
- The supplied A7R III v3.10 `libc-2.11.2.so` and `libpthread-2.11.2.so` both advertise a `GLIBC_2.4` version definition.
- Section-size report: `.text` 333,288 bytes; `.data` 1,552 bytes; `.bss` 9,448,624 bytes; total reported section size 9,875,911 bytes.
- The large `.bss` value is RAM allocation, not on-disk plugin file size.

The `video` dynamic-section output showed no `JMPREL` / `.rel.plt` entries. Its reported file size is 634,632 bytes. The build output reported `.text` 482,883 bytes, `.data` 13,528 bytes, and `.bss` 8,142,300 bytes.

## 3. Official `full` / `photo` profiles and custom PTP-RAW-excluded variants

The official `full` build was initially attempted and stopped at compile time:

```text
src/modules/a7r3_ptp_raw.c:7:10:
fatal error: '../../experiments/phase1c_ptp_raw/a7r3_dma_abi.h' file not found
```

Repository inspection confirmed:

- `src/modules/a7r3_ptp_raw.c` includes `../../experiments/phase1c_ptp_raw/a7r3_dma_abi.h`.
- `.gitignore` intentionally excludes `experiments/`.
- The `.gitignore` comment says the research notes live on a private/research branch hosted on Gitea, not GitHub.
- The local checkout had no local or remote-tracking research branch.
- Configured remotes are:
  - `origin https://github.com/HumamKhelili/a7r3-ram-extension-menu.git`
  - `upstream https://github.com/Kevin2651486613/a7r3-ram-extension-menu.git` (push disabled)
- Neither configured remote is the private Gitea research remote.
- The public GitHub path for the missing header was not available.

The feature manifest confirms that the official `full` and `photo` profiles include `ptp_raw`; `video` and `lite` do not. The missing header is part of ignored/private research material and was not available in the public checkout.

Rather than changing the manifest or inventing the missing ABI header, the user chose the build script's custom `--features` selection to produce two additional variants with `ptp_raw` excluded. This preserves the official profile definitions and does not modify production source or the feature manifest. These outputs must be described as `full_no_ptp_raw` and `photo_no_ptp_raw`, not as the official complete `full` and `photo` profiles.

### Custom variant build results

Both commands completed successfully using the same original extracted library directory documented in Section 1; its A7R III v3.10 provenance is now fingerprint-verified.

| Variant | Output | File size | Text | Data | BSS | SHA-256 |
|---|---|---:|---:|---:|---:|---|
| `full_no_ptp_raw` | `build\i18n_phase2\full_no_ptp_raw\demo_native_tab7_ram.so` | 894,868 bytes | 701,240 | 13,840 | 11,287,636 | `CBEB880FEBFBD84D33C083B9C7360FE92AE383FCD09C3173F30B81B2971EC8F8` |
| `photo_no_ptp_raw` | `build\i18n_phase2\photo_no_ptp_raw\demo_native_tab7_ram.so` | 833,616 bytes | 652,252 | 13,108 | 11,022,216 | `0D19609B91BD458CDB70568184ABB1622CAAFC46B0250E8EEAEF6991CD57E719` |

The build script reported for both variants:

- `DT_NEEDED`: `libc.so.6`, `libdl.so.2`, `libpthread.so.0`.
- Undefined dynamic symbols: global `memcpy` and weak `pthread_create`.
- Both symbols were found in the supplied candidate library export sets.
- Build-script ELF verification passed with zero unresolved external symbols.

### Manual ELF inspection of custom variants

Both variants were inspected with `llvm-readelf`. The supplied output establishes:

- ELF32, little-endian, ARM, `ET_DYN` shared objects.
- ELF flags: `0x5000200` for both.
- Direct dependencies are exactly `libc.so.6`, `libdl.so.2`, and `libpthread.so.0`.
- Dynamic flags include `SYMBOLIC BIND_NOW` and `FLAGS_1 NOW`.
- No `DT_RELCOUNT` entry appeared in the filtered dynamic-section output.
- `.rel.dyn`: 2,186 entries for `full_no_ptp_raw`; 2,126 for `photo_no_ptp_raw`. These include ordinary `R_ARM_RELATIVE` relocations.
- `.rel.plt`: two `R_ARM_JUMP_SLOT` entries in each variant: `memcpy@GLIBC_2.4` and `pthread_create@GLIBC_2.4`.
- The dynamic symbol table contains only those two undefined external symbols (plus the null symbol-table entry); `memcpy` is GLOBAL and `pthread_create` is WEAK.
- Version-needs output supplied for the custom variant inspection requests `GLIBC_2.4` from `libc.so.6` and `libpthread.so.0`. The fingerprint-verified A7R III v3.10 libraries were previously observed to advertise that version.

The relocation counts are not by themselves a failure. The presence of many `R_ARM_RELATIVE` relocations is expected for this style of position-independent shared object; the relevant dynamic-tag check is that `DT_RELCOUNT` is absent.

### Firmware-library qualification and provenance conclusion

The earlier description of these inputs as “A7IV-derived” was incorrect. The extraction folder was named `extracted_fw_a7iv`, but the source update package was `Update_ILCE7RM3V310.exe`, both firmware version markers identify `37113_08.2019110603`, and the original libraries match the known A7R III v3.10 fingerprints listed in Section 1. The staged repository copies match those same fingerprints. The library provenance concern is therefore resolved for these three inputs.

This correction does not expand the scope of the ELF audit: the build-script and manual inspection findings remain those recorded for each artifact, and they do not establish physical validation of every profile. The UXC original and staged copy are also fingerprint-matched, but the exact UXC path selected during any historical local-header generation is not independently established by the evidence currently available.

The missing private PTP RAW dependency remains unresolved. If a future test requires the official `full` or `photo` profile with PTP RAW enabled, obtain the authorized, version-matched research dependency; do not fabricate the header or alter the manifest to conceal the dependency.

## 4. Acceptance status

| Phase 2 item | Status |
|---|---|
| `video` build | Built; build-script symbol-export checks passed; preliminary manual ELF inspection completed |
| `lite` build | Built; build-script symbol-export checks passed; preliminary manual ELF inspection completed |
| `full_no_ptp_raw` custom variant | Built; build-script checks passed; supplied manual ELF header/dynamic/relocation/symbol checks passed |
| `photo_no_ptp_raw` custom variant | Built; build-script checks passed; supplied manual ELF header/dynamic/relocation/symbol checks passed |
| Official `full` profile with PTP RAW | Blocked by unavailable private research header `a7r3_dma_abi.h` |
| Official `photo` profile with PTP RAW | Not built; expected to require the same unavailable PTP RAW dependency |
| Four-artifact preliminary build/ELF matrix | Four artifacts built (two official profiles plus two explicitly PTP-RAW-excluded custom variants); manual audit depth is not identical for all four |
| Firmware library provenance | Original extracted libraries and staged `firmware\lib` copies match verified ILCE-7RM3 v3.10 fingerprints |
| UXC provenance | Original extraction and staged `firmware\usr\share\app\viewStlrec.uxc` match by SHA-256 |
| Physical A7R III runtime language toggle and redraw | Pending user-performed validation |
| Language persistence across power cycles | Pending user-performed validation |
| Reset All language-preservation behavior | Pending user-performed validation |
| LCD/EVF glyph rendering | Pending user-performed validation |
| Final Phase 2 acceptance | Not yet established; depends on physical validation and the project's acceptance criteria |

**Hash capture update:** The user subsequently captured SHA-256 hashes for the two custom variants. The first hash is assigned to `full_no_ptp_raw` and the second to `photo_no_ptp_raw`, following the order of the PowerShell command and the two output rows. The user noted that the displayed paths were truncated in the copied terminal output; the assignments therefore rely on the command order.

**Conclusion:** Four build artifacts are now available: `video`, `lite`, `full_no_ptp_raw`, and `photo_no_ptp_raw`. The two custom variants passed the supplied build-script checks and manual ELF inspection. The custom variants are not substitutes for the official PTP-RAW-enabled `full` and `photo` profiles. The earlier A7IV provenance label has been corrected: the original library inputs and staged copies are fingerprint-verified as ILCE-7RM3 v3.10. This provenance correction did not require or trigger a rebuild; the existing artifact hashes remain the recorded identities. Phase 2 is not marked accepted until the physical runtime-i18n checks are actually performed and their results recorded.

## 5. Safety and scope

- No camera deployment was performed as part of this audit.
- No firmware, flash, filesystem, or persistent-entry operation was performed.
- No production source or feature manifest was changed; custom variants were selected through the build tool only.
- Do not label any of the four artifacts physically validated until the corresponding physical tests have actually been completed.
- SHA-256 hashes are now recorded for both new custom variants. Verify them again after any copy or transfer before physical testing; a changed hash means the tested artifact is not byte-identical to the audited build.

## 6. Physical A7R III validation — first runtime deployment (2026-12-27)

### Tested artifact and camera identification

The user deployed the previously audited `full_no_ptp_raw` artifact using the repository deployment console with `--no-lut`:

```powershell
python tools\a7r3_addon_console.py deploy --so $so --no-lut
```

Artifact identity recorded before deployment:

- Variant: `full_no_ptp_raw` (custom profile; PTP RAW feature excluded)
- File size: 894,868 bytes
- SHA-256: `CBEB880FEBFBD84D33C083B9C7360FE92AE383FCD09C3173F30B81B2971EC8F8`
- Camera model reported by deployment tool: `ILCE-7RM3`
- Camera build reported from `/version.txt` build map: `37113_08.2019110603`
- Deployment mode reported by tool: `/tmp_bt` (tmpfs) and RAM; tool stated zero NAND Flash writes.

The tool detected an existing instance, sent `/tmp_bt/addon_quit`, and reported a safe unload with restoration flags set for the listed native hooks (`SDK_WIFI5G_RESTORED`, `SDK_ASPECT43_RESTORED`, `SDK_BULB14_RESTORED`, `SDK_MTOUCH_RESTORED`, `SDK_SFX_RESTORED`, `SDK_PB_RESTORED`, `SDK_DUAL_RESTORED`, `SDK_OSAL_RESTORED`, and `SDK_IOCTL_RESTORED`). It then loaded `/tmp_bt/addon_ram_2.so` successfully (`dlopen` returned handle `0x22151180`).

### Runtime status reported by deployment console

The console reported the extension as running, with the background worker alive and the following runtime checks passing:

- `SDK_TAB7_ALIVE`
- Native TextSprite UTF-8 rendering hook: `SDK_TAB7_TEXT_HOOK=0x1`
- `CmnViewProcessDataMgr` in-memory vtable hook: `SDK_TAB7_MGR_HOOK=0x1`
- `PAS_MenuListTab` seventh-category layout hook: `SDK_TAB7_MLT_HOOK=0x1`
- Native seventh-category settings-tree mount: `SDK_TAB7_INSTALLED=0x1`
- Exposure-compensation dial suppression hook: `SDK_EV_HOOKS=0x1`
- Dual level-gauge/histogram module: `SDK_DUAL_HOOKS=0x1`
- Playback focus-position hook: `SDK_PB_HOOKS=0x1`
- Custom electronic-shutter sound installation: `SDK_SFX_INSTALL_OK`
- Native menu touch-control hook: `SDK_MTOUCH_HOOKS=0x1`
- Live-view aspect-mask installation: `SDK_MASK_INSTALLED=0x1`
- LUT pipeline/style-package status: `SDK_LUT_READY=0x1`
- 14-bit Bulb RAW in-memory control: `SDK_BULB14_READY=0x1`
- Native 4:3 aspect-ratio in-memory control: `SDK_ASPECT43_READY=0x10000`
- 5 GHz hotspot control: `SDK_WIFI5G_READY=0x10000`

Other readiness values in the raw log included `SDK_STAPLE_READY=0x10000`, `SDK_FB_READY=0x1`, `SDK_VID_READY=0x110100`, `SDK_DCAL_READY=0x1`, `SDK_RLCD60_READY=0x1`, `SDK_LUTVIEW_READY=0x1`, `SDK_FBVIEW_READY=0x1`, `SDK_LEXP_READY=0x1`, and `SDK_EVDIAL_READY=0x1`. These are recorded as console-reported status values, not as independent tests of every corresponding feature.

### User-observed camera behavior

The following observations were made directly on the physical camera after deployment:

1. **Initial glyph rendering:** The extension menu initially displayed rectangles instead of Chinese glyphs. The camera's system language was English. The user had to navigate the language row without readable text, identify the row whose value included `/english`, and select English.
2. **Runtime language switch:** After selecting English, the extension menu's main menu text changed to English immediately, without requiring a reboot. This is direct physical evidence that the runtime language selection and visible menu redraw worked in this test.
3. **Incomplete translation coverage:** Most of the radial-menu strings remained in Chinese. The user considers these translations unfinished and intends to review and document them.
4. **Abbreviated labels:** Some English labels appear unnecessarily shortened despite available menu width; `DISP Enh.` was given as an example. This is a UI copy/layout issue to review, not a deployment failure.
5. **Disabled items:** `USB RAW Out` appeared greyed out. `AWB Enh.` also appeared greyed out, which the user found unexpected. The reason for either disabled state was not established in this test.
6. **Radial menu:** The user opened and operated the radial menu and reported that it worked well.
7. **Double exposure:** The user tried the double-exposure function and reported that it worked correctly. The final JPEG preview quality appeared poor to the user. No image sample or controlled comparison was recorded, so the cause and whether this is preview-only or final-output quality remain undetermined.
8. **Power-off/on observation:** The user switched the camera off for approximately one minute, powered it on again, and reported that the extension menu was still present.

### Interpretation and evidence boundaries

- This is the first recorded physical A7R III deployment and user-facing runtime test of this exact `full_no_ptp_raw` artifact. The build/ELF checks are now supplemented by a successful `dlopen`, positive runtime status output, and direct menu/function observations.
- The immediate English redraw is evidence for runtime language switching in this tested path. It does not establish that every screen or every radial-menu string has been translated.
- The initial rectangle glyphs are a confirmed rendering problem in the initial language state. The cause (font coverage, resource selection, encoding, or another rendering issue) has not been isolated.
- The `USB RAW Out` and `AWB Enh.` disabled states are observations only. Their gating conditions, hardware/firmware prerequisites, and intended availability have not yet been investigated.
- Double exposure operation was observed, but the perceived poor JPEG preview quality has not been diagnosed. Do not record it as a confirmed image-quality defect in the saved output until a full-resolution file is inspected.
- The reported one-minute power-off/on behavior is an observation, not proof of persistent installation. The deployment console explicitly reported writes limited to `/tmp_bt` tmpfs and RAM and stated zero NAND Flash writes. The mechanism by which the menu was present after power-on is not established by the available log. This test did not report battery removal, and must not be described as a battery-removal recovery test.
- No explicit LCD-versus-EVF glyph comparison was reported. No `Reset All` test was reported. Those acceptance checks remain open.
- The `--no-lut` option was used. The console nevertheless printed several LUT-related readiness flags; these are preserved verbatim and should not be interpreted as proof that the separate LUT kernel-module loading path was exercised.

### Updated Phase 2 physical validation status

| Acceptance item | Status after this test |
|---|---|
| Physical A7R III deployment of `full_no_ptp_raw` | **Passed for this session**; exact artifact hash recorded above |
| Runtime English selection and immediate main-menu redraw | **Observed working** |
| Initial non-English glyph rendering | **Issue observed**: rectangles instead of glyphs |
| Translation coverage, including radial menu | **Incomplete**: many radial-menu strings remain Chinese |
| Label wording/available-width review | **Issues observed**: unnecessary abbreviations such as `DISP Enh.` |
| `USB RAW Out` availability | **Blocked/greyed out**; cause unknown |
| `AWB Enh.` availability | **Blocked/greyed out**; cause unknown |
| Radial menu interaction | **Observed working** |
| Double exposure operation | **Observed working** |
| Double exposure JPEG preview quality | **Concern reported**; requires file-level inspection |
| Menu present after one-minute power-off/on | **Observed**, persistence mechanism unknown; not evidence of NAND installation |
| Runtime language persistence after power cycle | **Not separately verified**; only menu presence was reported |
| `Reset All` language behavior | **Not tested** |
| LCD and EVF glyph rendering comparison | **Not tested** |
| Battery-removal recovery | **Not tested in this session** |

**Milestone conclusion:** The `full_no_ptp_raw` artifact is now physically deployed and has demonstrated working extension-menu access, immediate English switching, radial-menu interaction, and double exposure operation on the user's ILCE-7RM3 build `37113_08.2019110603`. The first runtime test also exposed localization/rendering and UI-copy issues, plus two disabled menu entries and a double-exposure preview-quality concern. Phase 2 is not fully accepted: `Reset All`, LCD/EVF glyph coverage, language persistence, the disabled-feature conditions, and the power-cycle behavior's mechanism still require investigation.
