# Sony α7R III Extension Menu — Runtime i18n Implementation Journal

**Target Firmware:** Sony α7R III / `ILCE-7RM3` (`v3.10` / `CX62001_CN2`, ARMv7-A)  
**Upstream Baseline Commit:** `v3.4` (`64902c8747856ae42a625230e4c238352fc3fff5`, `upstream/feat/native-tab7-a1`)  
**Branch Model:** `docs/i18n-mobile-plan-v34` (docs baseline) → `feat/i18n-runtime-v34` (implementation)  
**Plan Document:** [i18n_mobile_plan.md](i18n_mobile_plan.md)

### Verification-Tier Legend

| Tier | Label | Meaning |
| --- | --- | --- |
| 1 | **Host unit test** | Compiled & executed on Linux host (`clang`/`gcc`) — covers logic, bounds, formatting, codegen validation |
| 2 | **ARMv7 cross-link** | Linked with `clang --target=arm-linux-gnueabi` + `ld.lld` against camera `libc-2.11.2.so` / `libdl-2.11.2.so` / `libpthread-2.11.2.so` with `DT_NEEDED` / no-`DT_RELCOUNT` / `UND` checks |
| 3 | **Physical camera validation** | Tested on live `ILCE-7RM3 v3.10` hardware (LCD/EVF rendering, persistence, live toggle refresh, stability) |

---

## Entry 0 — Baseline (`ca96453`)

- **Date:** 2026-12-26
- **Phase:** Baseline Plan Lock
- **Branch / SHA:** `docs/i18n-mobile-plan-v34` @ `ca96453` (off `v3.4` / `64902c8`)
- **Files Changed:** `docs/i18n_mobile_plan.md` (docs only)
- **Key Decisions:**
  - Locked `zh_CN` (`0`, default) and `en_US` (`1`) for this pass; extensible catalog schema.
  - `ui_lang` (`CFG_TYPE_INT`) persisted in `A7R3EXT\CONFIG.CFG` and preserved across `PROC_ID_EXT_RESET_ALL`.
  - Standardized API: `a7r3_tr`, `a7r3_tr_fmt_u`, `a7r3_tr_plural`, `a7r3_i18n_set_lang`, `a7r3_i18n_get_lang`.
  - Out of scope: `a7r3_fb_toast_show()` calls and `a7r3_double_exp.c` JPEG browser UI.
  - Dual registration of `src/core/a7r3_i18n.c` in `CORE_SRCS` (`tools/build_addon.py`) and `core_sources` (`tools/features_manifest.json`).
  - Retired old `0x7f0105fbu` / `0x7f0105ffu` cap; `v3.4` hook covers `[0x7f010000 .. 0x7f0107ff]` (max used `0x7f010701u`).
- **Size / ELF Checks:** N/A (docs only)
- **Verification Status:**
  - Host unit test: N/A
  - ARMv7 cross-link: N/A
  - Physical camera validation: N/A
- **Open Risks / Next Gate:** Run Phase 0 read-only audit and lock baseline metrics.

---

## Entry 1 — Phase 0 (Baseline & Spec Lock)

- **Date:** 2026-12-26
- **Phase:** Phase 0 — Baseline & Spec Lock
- **Branch / SHA:** `docs/i18n-mobile-plan-v34` (folded into docs commit after `ca96453`)
- **Files Changed:** `docs/i18n_mobile_plan.md`, `docs/i18n_implementation_journal.md` (tracked); gitignored `build/en_14108e6_pairs.json`, `build/v34_new_cjk.json` (untracked/ignored)
- **Key Findings & Measured Counts:**
  - **`STR_SYN_*` (`a7r3_native_tab7.c`):** `309` `#define`s (`203` in `14108e6`, **`106` new in `v3.4`**), `0` duplicates, max `0x7f010701u` (`STR_SYN_PTP_RAW_G`), `44` range-base markers, `265` unique `switch` cases (`224` static + `41` conditional).
  - **CJK Literals (`a7r3_native_tab7.c`):** `381` unique non-comment CJK literals (**`134` unmatched** vs `14108e6`).
  - **Video Presets (`a7r3_video_mod.c`):** `19` `g_vid_presets[]` rows (`13` ASCII short labels, `6` CJK oversampling labels, `22` CJK guides: `16` single-guide + `3` dual-guide rows `"30p 200M"`, `"24p 200M"`, `"25p 200M"`; `0` unmatched vs `14108e6`).
  - **Static Fallbacks:** `8` in `a7r3_lut.c` (`0` unmatched), `2` in `a7r3_shutter_sfx.c` (`0` unmatched).
  - **`14108e6` Reference Pairs:** `build/en_14108e6_pairs.json` — `332` `A7R3_UI_TEXT` occurrences (`289` unique `ZH→EN` pairs, `0` conflicts); raw `STR_SYN_WIFI5G_T` at line 1690 is `"5 Ghz Wi-Fi"` (outside `A7R3_UI_TEXT`, must normalize to `"5 GHz Wi-Fi"`).
  - **`PROC_ID_EXT_*` Unused Gaps (`10`):** `0x7f20`, `0x7f58`–`0x7f5f`, `0x7f7f`.
  - **Loader Cap (`upstream/feat/persistent-entry-flash:src/loader/a7r3_flash_loader.c` lines 26 & 285):** `PLUGIN_CAP = (2UL * 1024UL * 1024UL)` (`2,097,152 B`) with `if (total >= PLUGIN_CAP) return -7;` → strict max **`2,097,151 B` (`2 MiB - 1`)**, matching `PLUGIN_MAX_BYTES` in `tools/export_sd_pack.py`.
  - **`+22,132 B` Binary Delta:** `prebuilt/demo_native_tab7_ram.so` (`871,264 B`, `d51d6fa`, pre-`ptp_raw`) vs `sd_card/A7R3EXT/PLUGIN.SO` (`893,396 B`, `e2a32b3`/`2352783`, with `ptp_raw`); same `clang 18.1.8` / `LLD 18.1.8`, identical `DT_NEEDED` (`libc.so.6`, `libdl.so.2`, `libpthread.so.0`), no `DT_RELCOUNT`, identical `UND` symbols.
  - **Toolchain Status:** `clang 18.1.3`, `gcc`, `readelf`, `size` present; **`ld.lld`, `llvm-size`, `llvm-readelf`, and camera firmware `/lib` (`A7R3_FW_LIB_DIR` / `libc-2.11.2.so`) missing**.
  - **Generated Artifacts:** `build/en_14108e6_pairs.json` (`40 KB`), `build/v34_new_cjk.json` (`97 KB`) — both gitignored.
- **Size / ELF Checks:** Baseline binaries recorded in `docs/i18n_mobile_plan.md` §1.2.
- **Verification Status:**
  - Host unit test: N/A (read-only audit)
  - ARMv7 cross-link: Blocked (missing `ld.lld` and `A7R3_FW_LIB_DIR`)
  - Physical camera validation: Not run
- **Open Risks / Next Gate:** Branch `feat/i18n-runtime-v34` off `docs/i18n-mobile-plan-v34` and implement Phase 1 (Core Engine & Codegen).

---

## Entry 2 — Phase 1 (Core Engine & Codegen)

- **Date:** 2026-12-26
- **Phase:** Phase 1 — Core i18n Engine & Codegen
- **Branch / SHA:** `feat/i18n-runtime-v34` (committed on top of `5a315ae`)
- **Files Changed:**
  - `src/core/a7r3_i18n.h`, `src/core/a7r3_i18n.c`
  - `src/core/a7r3_i18n_table.h` (generated & committed)
  - `tools/i18n/zh_CN.json`, `tools/i18n/en_US.json` (20-key minimal verified Phase 1 seed catalog)
  - `tools/gen_i18n.py`
  - `src/modules/a7r3_config.c` (`ui_lang` entry clamped to `0 .. A7R3_LANG_COUNT - 1`, `89/128` slots)
  - `tools/build_addon.py` (`CORE_SRCS`), `tools/features_manifest.json` (`core_sources`)
  - `docs/i18n_implementation_journal.md`
- **Key Decisions & Scope Note:**
  - Minimal verified Phase 1 seed catalog (`20` keys): endonyms (`中文` / `English`), language selector title/guide, normalized `"5 GHz Wi-Fi"`, verified `14108e6` LUT/SFX static fallbacks, and `%u` scan templates (with singular/plural EN forms). The `134` unmatched `v3.4` `a7r3_native_tab7.c` CJK literals (including `+28` non-`STR_SYN_*` literals) are intentionally deferred to Phase 2 without unreviewed translations.
  - Only static `.bss` in `a7r3_i18n.c` is the 4-byte atomic `g_ui_lang` (`__ATOMIC_ACQUIRE`/`__ATOMIC_RELEASE`).
  - `a7r3_tr_fmt_u()` uses subtraction-based decimal conversion (zero `snprintf`, zero `__aeabi_idiv`, always NUL-terminated when `cap > 0`).
  - Verified read-only that `PROC_ID_EXT_RESET_ALL` (`src/modules/a7r3_native_tab7.c:3608-3641`) does not touch `ui_lang` or `a7r3_i18n`.
  - Fixed `-Werror,-Wcomment` triggered by `tools/i18n/*.json` in generated header block comment.
- **Size / ELF Checks:**
  - Host `.o` (`clang 18.1.3 -Wall -Wextra -Werror -ffreestanding -fno-builtin -O2`): `.text=640 B`, `.bss=4 B`, `.rodata.str1.1=584 B`, `.data.rel.ro=320 B`, `.rodata=40 B`, **`0` UND symbols**.
  - ARMv7 compile-only `.o` (`--target=arm-linux-gnueabi -march=armv7-a -mfloat-abi=soft -fPIC -O2 -ffreestanding -fno-builtin ... -Werror`): `.text=768 B`, `.bss=4 B`, `.rodata.str1.1=584 B`, `.data.rel.ro=160 B`, `.rodata=40 B`, **`0` UND symbols** (no `__aeabi_idiv`, no external `__atomic_*`, no `snprintf`).
- **Verification Status:**
  - Host unit test: **PASS** (`ALL HOST I18N C TESTS PASSED` + all 5 `gen_i18n.py` negative checks + `--check` reproducibility).
  - ARMv7 cross-link: **Blocked / pending** (compile-only `.o` passed with 0 `UND`; final `.so` link against camera `libc-2.11.2.so` requires `ld.lld` and `A7R3_FW_LIB_DIR`).
  - Physical camera validation: **Not run**.
- **Open Risks / Next Gate:** Run ARMv7 cross-link when `ld.lld` + firmware `/lib` are available, then proceed to Phase 2 (`TextSprite` migration + `134` unmatched `v3.4` strings + Language selector in `g_grp_cfg_page`).

---

## Entry Template (Copy for Future Phases)

```markdown
## Entry N — Phase X (<Title>)

- **Date:** YYYY-MM-DD
- **Phase:**
- **Branch / SHA:**
- **Files Changed:**
- **Key Decisions:**
- **Size / ELF Checks:**
- **Verification Status:**
  - Host unit test:
  - ARMv7 cross-link:
  - Physical camera validation:
- **Open Risks / Next Gate:**
```


---

## Entry 3 — Phase 2 (Full Catalog & Runtime Text Migration)

- **Date:** 2026-12-26
- **Branch / base:** `feat/i18n-runtime-v34` at `fba4d986c3d03d3f244c4017b87f7473df7e6053`
- **Changed files:** `src/modules/a7r3_native_tab7.c`, `src/modules/a7r3_video_mod.c`, `src/modules/a7r3_lut.c`, `src/modules/a7r3_shutter_sfx.c`, both locale catalogs, generated `src/core/a7r3_i18n_table.h`, `tools/gen_i18n.py`, and this journal.
- **Baseline reproduction:** `A7R3_UI_TEXT` reference contains 332 occurrences and 289 unique Chinese→English pairs with no conflicts. Current CJK string inventory: Tab 7 381 unique (430 occurrences), video 28, LUT 5 unique (8 occurrences), shutter SFX 2. Tab 7 has 134 unique strings missing from the previous English reference; all were supplied by an explicit translation dictionary.
- **Catalog:** 423 message IDs; Phase 1's first 20 keys and their order/values are preserved. UTF-8 byte budgets pass; maximum English entry is 78 bytes. Static UI labels may contain literal `%`; only the four scan-template suffix families are placeholder-validated, and every one must contain exactly one matching `%u`.
- **Native Tab 7 migration:** 29 CJK-bearing static option arrays now use immutable literal/message-ID records resolved at lookup time; 306 other CJK literals route through `a7r3_tr()`. Dynamic SFX/LUT scan rows and popups use complete translated `%u` templates. Wi-Fi title uses the existing `MSG_WIFI5G_TITLE`.
- **Language selector:** Added under Settings & Reset using synthetic IDs `0x7f010702`–`0x7f010705` and process ID `0x7f58`; selection updates the runtime language and calls `a7r3_config_mark_dirty_force()`. Existing `ui_lang` configuration entry in `a7r3_config.c` supplies boot-time persistence/reload. The existing Reset All block was compared byte-for-byte and is unchanged.
- **Video/LUT/SFX:** All 19 video preset rows use translation IDs for CJK titles/guides while ASCII titles remain literal fallbacks. LUT module replaces 8 CJK occurrences; shutter-SFX module replaces 2.
- **Source checks performed:** Reproduced diagnostic counts; confirmed every source `MSG_*` token is in the catalogs; checked no CJK string literals remain in the four migrated source files; checked 29 static arrays and 19 video rows were transformed; checked translation byte budgets and format placeholders; checked Reset All body unchanged. A brace-depth scan found no CJK literals at file scope before migration. Review of path/log-related call sites found translated CJK strings are menu labels/help text, not filesystem path operands or log payloads.
- **Validation status:** The catalog generator, its negative-test script, host C compile/unit tests, ARMv7 compile/link and physical-camera checks were **not executed in this workspace** because the connected GitHub workspace provides repository read/write APIs but no shell checkout or build runner. These are not reported as passing. Existing Phase 1 journal's historical host/ARM compile notes have not been re-run.
- **Open gates:** On a local clone, run `python3 tools/gen_i18n.py`, `python3 tools/gen_i18n.py --check`, the generator negative tests, and the documented host/ARMv7 build checks. Then physically verify selector redraw/cache behavior, persistence after power-cycle, Reset All preservation, LCD/EVF glyph rendering and label fit. No camera deployment was attempted.


---

## Planning Note — Phase 3 Roadmap & Pre-Camera CI (2026-12-26)

- **Branch:** `docs/i18n-phase3-roadmap-v34`, based on Phase 2 checkpoint `c5b2e5267ab9394456590e1b708c5375fc96be91`.
- **Roadmap:** Added `docs/i18n_phase3_roadmap.md`, a source-audited implementation plan for the shared packed-alpha Latin atlas and five custom OSD module families.
- **Review corrections:** Existing CJK glyph arrays contain unpacked byte-per-pixel alpha values; the WB module has three visible surfaces (settings panel, live HUD, sampling overlay); the first atlas character set is deliberately limited to audited printable ASCII plus U+00B1; the radial slot editor already includes English action tags; existing CJK generators depend on Windows font paths. No binary-size saving is assumed.
- **CI preparation:** Added a GitHub Actions pre-camera workflow, host i18n tests, catalog-generator negative tests, and feature-manifest/profile source checks. The workflow is intended to run automatically on pushes to i18n feature/documentation branches.
- **Validation boundary:** CI can validate catalog generation, host logic, feature-profile resolution and compile the i18n core to an ARMv7 object. It cannot link the complete add-on without the matching camera firmware runtime libraries, and cannot validate LCD/EVF rendering or camera runtime behavior.
- **Phase 2 status:** Phase 2 remains implemented but not accepted; its existing build and physical-camera gates remain open. Phase 3 production code must not begin until Phase 2 is accepted.
- **Production changes:** None in this planning commit. This is a roadmap, test harness and CI preparation only. No camera deployment was attempted.


### Pre-camera CI Result — Verified GitHub Actions Run 2

- **Workflow:** `i18n pre-camera validation`
- **Run:** [#2](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52008803541)
- **Commit:** `1d4a724e64e245170dc1d44ca5056acab330500e` on `docs/i18n-phase3-roadmap-v34`
- **Result:** **SUCCESS** (completed 2026-12-26)
- **Python regression suite:** 13 tests passed.
- **Translation generation:** `python tools/gen_i18n.py --check` passed.
- **Feature manifest:** `python tools/build_addon.py --list-features` passed; the profile test resolved `full`, `photo`, `video` and `lite` and checked source references.
- **Host C tests:** `ALL HOST I18N C TESTS PASSED`.
- **ARMv7 compile-only:** `src/core/a7r3_i18n.c` compiled for `arm-linux-gnueabi` / ARMv7-A with `-Wall -Wextra -Werror`.
- **ARM object checks:** zero named undefined symbols; `.bss = 4 B`. Measured sections: `.text = 780 B`, `.ARM.exidx = 40 B`, `.rodata.str1.1 = 27,152 B`, `.rodata = 40 B`, `.ARM.attributes = 58 B`.
- **Artifact:** [i18n-armv7-object-diagnostics](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52008803541/artifacts/17935796360).
- **Limitations:** This did not link the full add-on for any of the four profiles, did not run a full Phase 2 module compilation against camera firmware libraries, and did not test the camera. Phase 2 acceptance gates remain open.
- **Runner warning:** GitHub reported that the pinned major versions of `actions/checkout`, `actions/setup-python` and `actions/upload-artifact` are being forced onto Node.js 24 because Node.js 20 is deprecated. The run still completed successfully; review action version updates separately.

This run validates the pre-camera checks that are currently self-contained in the repository. It must not be described as a full firmware link or physical-camera validation.



### ARMv7 migrated-module compile diagnostics — completed

- **Date:** 2026-12-26
- **Branch / final validation commit:** `docs/i18n-phase3-roadmap-v34` @ `b47d3bcc0455fcecefa12125fef99e63f3243e17`.
- **Implementation commits:** `aeca19583e9746648a145685704c1bda3ffaf43a` (diagnostic harness), `cfff5d65885a17d88afd967d8908a5f047d35b2e` (collect every compile result), `b47d3bcc0455fcecefa12125fef99e63f3243e17` (remove unused helper).
- **Files added/changed:** `tools/ci_compile_modules.py`, `tests/test_ci_compile_modules.py`, `.github/workflows/i18n-precamera-validation.yml`, `docs/PRE_CAMERA_VALIDATION.md`, `src/modules/a7r3_native_tab7.c` (unused static helper removal), and this journal.
- **Source of truth:** The helper imports `tools/build_addon.py`, calls its `load_manifest()` and `resolve_features()`, and derives enabled/disabled feature macros plus translation-unit inclusion from the actual manifest. It does not duplicate profile definitions in YAML.
- **Compile matrix:** 17/17 ARMv7-A translation-unit cases passed. i18n core, native Tab 7 and shutter SFX in all four profiles; LUT in full/photo/video; video module in full/video.
- **Diagnostics:** Per-object compiler command/output, `llvm-readelf -SW`, `-sW`, `-rW`, and `llvm-size -A` reports. All relocation sections are retained. Undefined symbols are reported rather than treated as individual-object link failures. The compiler-helper watchlist was empty for all 17 cases.
- **Initial issue found:** The first matrix run failed on `append_uint()` in `a7r3_native_tab7.c:1924`, flagged as `-Wunused-function` under `-Werror`. A source-wide identifier search found only the static definition and no call sites. The dead helper was removed; active scan formatting continues through `a7r3_tr_fmt_u()`. The follow-up complete-matrix run passed.
- **Verified GitHub Actions run:** [Run #6 — SUCCESS](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52013169760), commit `b47d3bcc0455fcecefa12125fef99e63f3243e17`.
- **Other checks in the same run:** 18 Python tests passed; generated translation table check passed; feature profile validation passed; host i18n C tests passed; core ARMv7 object passed with zero named UND symbols and 4-byte `.bss`.
- **Object UND counts:** i18n core 0; native Tab 7 242; video module 15; LUT 12; shutter SFX 18. These counts are expected to include cross-object and external runtime references. They are not final ELF unresolved-symbol results.
- **Artifact:** [i18n-armv7-object-diagnostics](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52013169760/artifacts/17937337234) (106 files; includes objects, compile logs, section/symbol/relocation dumps and size reports).
- **Validation boundary:** Compile-only. No full .so link, camera firmware symbol resolution, final ELF checks, camera runtime test or physical-camera validation. Phase 2 acceptance gates remain open.
- **Runner warning:** Node.js 20 deprecation warning remains non-blocking and intentionally separate from this task.

---

## Entry 4 — Phase 2 Physical Camera Validation

- **Date:** 2026-12-27
- **Branch / validation context:** `docs/i18n-phase3-roadmap-v34`; physical test performed by the repository maintainer on a Sony ILCE-7RM3.
- **Camera build:** `37113_08.2019110603` (identified by the deployment tool from `/version.txt`).
- **Artifact:** custom `full_no_ptp_raw` build; 894,868 bytes; SHA-256 `CBEB880FEBFBD84D33C083B9C7360FE92AE383FCD09C3173F30B81B2971EC8F8`.
- **Deployment command:** `python tools\\a7r3_addon_console.py deploy --so $so --no-lut`.
- **Deployment result:** successful. The console reported a RAM/tmpfs-only deployment to `/tmp_bt` and RAM, with zero NAND Flash writes. It identified the camera as ILCE-7RM3, unloaded an existing instance with native-hook restoration flags reported, loaded `/tmp_bt/addon_ram_2.so` successfully via `dlopen`, and reported the extension running.
- **Runtime checks:** the console reported the background worker, TextSprite UTF-8 hook, menu manager hook, Tab 7 menu installation, EV dial, dual-HUD, playback-focus, sound-effect, touch, frame-mask, LUT, 14-bit bulb, 4:3 and 5 GHz Wi-Fi feature readiness checks as successful. These are deployment-console status reports, not independent validation of every feature's full behavior.
- **User-observed interactions:** radial menu operated; double exposure operated. The final JPEG preview appeared poor, but no saved-file inspection or controlled comparison has been performed.
- **Localization observations:** initial Chinese glyphs appeared as rectangles despite the camera system language being English. The language selector was navigated without readable labels; after selecting the row whose value contained `/english`, the main menu changed to English immediately. Most radial-menu strings remained Chinese. Some English labels appear unnecessarily abbreviated (for example, `DISP Enh.`) and need wording/layout review.
- **Unavailable features:** `USB RAW Out` and `AWB Enh.` appeared greyed out. Their gating conditions/reasons have not yet been established.
- **Power behavior:** after switching the camera off for approximately one minute and powering it on again, the extension menu was still present. In a separate test, the battery was removed and reinserted; after that full power interruption, the extension menu was no longer present, as expected for a RAM-only deployment. The reason the menu remained available after the ordinary switch-off/on cycle has not been established. Neither observation overrides the deployment log's explicit report of zero NAND Flash writes.
- **Evidence report:** [Phase 2 physical validation record](i18n_phase2_physical_validation_2026-12-27.md).

### Verification status after physical testing

- **Physical deployment:** PASS — exact custom `full_no_ptp_raw` artifact loaded on the identified ILCE-7RM3.
- **Runtime menu / hooks:** PASS at the deployment-console status-check level.
- **Main-menu language switch:** PASS — immediate visible change to English after selection.
- **Radial menu interaction:** PASS — user-observed.
- **Double exposure operation:** PASS — user-observed; output quality remains under investigation.
- **Battery-removal behavior:** PASS for volatile-addon clearing — menu absent after battery removal/reinsertion. Normal camera operation after this test was not separately documented.
- **Phase 2 acceptance:** **PARTIALLY PASSED; overall acceptance remains OPEN.**

### Open issues and next gates

1. Diagnose initial rectangle glyph rendering and verify glyph coverage on both LCD and EVF.
2. Complete radial-menu translations and review English label wording/fit, including `DISP Enh.`.
3. Establish why `USB RAW Out` and `AWB Enh.` are disabled under the tested camera/configuration.
4. Inspect the saved full-resolution double-exposure JPEG; distinguish preview quality from output-file quality.
5. Test language persistence and Reset All behavior separately.
6. Investigate why the menu remained present after ordinary switch-off/on, without assuming persistent storage.
7. Complete the remaining Phase 2 acceptance matrix using the exact documented artifact and firmware environment.

- **Phase 3 follow-up:** Translate the remaining radial-menu bitmap
   labels and review their wording and geometry. Radial-menu interaction
   was physically exercised during Phase 2; the remaining Chinese
   strings belong to Phase 3 and do not independently block Phase 2
   acceptance.
---

## Entry 5 — Phase 2 Maintainer Acceptance

- **Date:** 2026-12-27.
- **Decision:** Phase 2 accepted by the repository maintainer.
- **Basis:** The intended build completed successfully; the custom
  `full_no_ptp_raw` artifact deployed smoothly to the physical
  ILCE-7RM3; the language switch worked as expected; and the extension
  menus rendered correctly.
- **Power/removal evidence:** Battery removal and reinsertion cleared
  the RAM-resident extension as expected. The ordinary power-off/on
  observation remains unexplained and is not evidence of persistent
  installation.
- **Artifact classification:** The tested `full_no_ptp_raw` artifact
  remains a custom feature configuration, not an official `full`
  profile build. The same distinction applies to `photo_no_ptp_raw`
  versus the official `photo` profile.
- **Remaining limitations:** The original physical-validation entry
  remains unchanged. LCD/EVF glyph coverage, initial Chinese glyph
  rendering, language persistence, Reset All behavior, disabled
  `USB RAW Out` / `AWB Enh.`, double-exposure output quality and the
  ordinary power-cycle observation were not all independently resolved.
- **Phase 3 follow-up:** Remaining Chinese bitmap strings, radial-menu
  wording and layout polish move into Phase 3. The shared Latin
  renderer and atlas have not yet been implemented.
- **Historical-record clarification:** Earlier entries describing
  Phase 2 acceptance as OPEN record the status at the time they were
  written. This maintainer decision supersedes those interim status
  statements; it does not rewrite the historical test results.
- **Production changes:** None in this documentation update.

---

## Entry 6 — Phase 3 ELF Regression Audit (vs. Accepted Phase 2 Baseline)

- **Date:** 2026-12-29
- **Branch / Context:** `integration/phase3-localization-baseline` (after `05d4b01` and `6e8bfb0`).
- **Artifacts Compared:** Rebuilt `build/demo_native_tab7_*.so` (`2026-12-29 14:43–14:45`) vs. accepted Phase 2 baselines in `build/i18n_phase2/*/demo_native_tab7_ram.so`.
- **Binary Size Deltas (Total `.so` / `.text` / `.rodata` / `.data` / `.bss`):**
  - `full_no_ptp_raw`: `924,024 B` (`+29,156 B`, `+3.26%`) | `.text +7,492 B` | `.rodata +17,768 B` | `.data 0 B` | `.bss 0 B`
  - `photo_no_ptp_raw`: `862,784 B` (`+29,168 B`, `+3.50%`) | `.text +7,492 B` | `.rodata +17,768 B` | `.data 0 B` | `.bss 0 B`
  - `video`: `662,812 B` (`+28,180 B`, `+4.44%`) | `.text +6,496 B` | `.rodata +17,772 B` | `.data 0 B` | `.bss 0 B`
  - `lite`: `571,300 B` (`+25,184 B`, `+4.61%`) | `.text +4,396 B` | `.rodata +17,648 B` | `.data 0 B` | `.bss 0 B`
- **ELF Invariants:** All four flavors are `ELF32`/`ET_DYN`/`ARM` (`0x5000200`), `SYMBOLIC BIND_NOW` / `FLAGS_1 NOW`, `GLIBC_2.4`, `DT_NEEDED` = `{libc.so.6, libdl.so.2, libpthread.so.0}`, `DT_RELCOUNT` and `DT_RELACOUNT` absent. Undefined dynamic symbols match Phase 2 exactly (`memcpy@GLIBC_2.4` GLOBAL + `pthread_create@GLIBC_2.4` WEAK; `video` has only `pthread_create@GLIBC_2.4` WEAK), all resolved in staged `firmware/lib`.
- **Loader Limits:** All four pass the upgraded 2 MiB-1 (`2,097,151 B`) loader limit with `1.17–1.53 MB` headroom and the 4 MiB RAM deploy limit. All four exceed the legacy 512 KiB (`524,288 B`) loader cutoff, unchanged from Phase 2.
- **Full Tables & Hashes:** Recorded in [i18n_phase3_physical_validation_2026-12-29.md](i18n_phase3_physical_validation_2026-12-29.md) Section 7.
- **Artifact Classification:** `full_no_ptp_raw` and `photo_no_ptp_raw` remain custom variants excluding `ptp_raw`, not official `full`/`photo` builds.
- **Production changes:** None in this audit/documentation update.
