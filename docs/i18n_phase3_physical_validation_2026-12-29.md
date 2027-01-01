# Phase 3 Build, Deployment & Physical Validation — 2026-12-29

**Date:** 2026-12-29
**Branch:** `integration/phase3-localization-baseline` (uncommitted working tree on base commit `a2f32b470acf3fa07e403ebf65b6feb68b39d238`)
**Camera:** Sony ILCE-7RM3 (firmware build `37113_08.2019110603`)
**Deployed artifact:** `build/demo_native_tab7_full_no_ptp_raw.so` (`--with-lut`)
**Status:** Phase 3 milestone accepted for integration into `main` (build-validated, ELF regression audit passed, physical camera inspection recorded with accepted trade-offs below).

---

## 1. Pre-Build Generator Checks & Host Tests

- `python tools/gen_i18n.py` and `python tools/gen_i18n.py --check` -> **OK** (includes `MSG_WB_BX_ERR` and 11 new `MSG_LV_*` keys).
- `python tools/gen_latin4_atlas.py --check` -> **OK** (`16,363 B` estimated `.rodata` for 4 faces; `0` items over target budget).
- Host C tests compiled with LLVM `clang.exe -std=c11 -Wall -Wextra -Werror` (via VS `vcvars64.bat`):
  - `tests/test_i18n.c` -> `ALL HOST I18N C TESTS PASSED`
  - `tests/test_draw_latin4.c` -> `ALL LATIN4 HOST TESTS PASSED (653 checks)` (`15000K` in `num_13b` = `43 px` vs old `73 px`)

---

## 2. Built `.so` Artifacts (Latest Post-Gyroflow v2.0 Sync, `2026-12-29 17:24–17:28`)

| Artifact | Size (bytes) | SHA-256 | Notes |
| --- | ---: | --- | --- |
| `build/demo_native_tab7_full_no_ptp_raw.so` | `950,848` | `C9AF667635D1A85C4559665A5B1F09E73B78A37C9CEA1ACD8FBCBAA4D05AA3E9` | Custom profile (with `gyro_log` v2.0 `.AGYR`, without `ptp_raw`) |
| `build/demo_native_tab7_photo_no_ptp_raw.so` | `864,212` | `04CAF059341E9CF84C5306ECBDE4256C193800D2409EF77275A4B7DFC6999064` | Custom profile without `ptp_raw` (`gyro_log` not in `photo`) |
| `build/demo_native_tab7_video.so` | `689,612` | `A32A459E277CD82F54AAE1C8F97131F4F75F468C8FBBF0CB71FA0EF13F8BAD18` | `--profile video` (with `gyro_log` v2.0 `.AGYR`) |
| `build/demo_native_tab7_lite.so` | `598,116` | `3FE30C825B945D4CA837F3E0069A14437FBE55421E9D3EAB5FB66470DE03C78C` | `--profile lite` (with `gyro_log` v2.0 `.AGYR`) |

*(Historical note: the earlier Gyroflow v1.3 build (`16:44–16:46`, `full_no_ptp_raw` `948,740 B` / `347B5CA4...`) was physically verified on camera; Section 7 preserves the pre-`gyro_log` Phase 3 vs. Phase 2 ELF regression comparison from `14:43–14:45` (`full_no_ptp_raw` `924,024 B` / `6896AC60...`); Section 3 used `923,624 B` / `d8286d6d...`.)*

---

## 3. Physical Deployment Log Summary

Command:
```powershell
python tools/deploy_ram.py deploy --so build/demo_native_tab7_full_no_ptp_raw.so --with-lut
```

- First attempt aborted safely with `RuntimeError: MD5 mismatch for /tmp_bt/a7r3_fl4.ko` (transient USB transfer error).
- Second attempt succeeded cleanly:
  - Camera detected: `ILCE-7RM3 (build 37113_08.2019110603)`
  - `/tmp_bt/a7r3_looks.bin` uploaded (`38,832 bytes`)
  - `/tmp_bt/a7r3_fl4.ko` inserted (`46,304 bytes`) — 4-pipeline hooks installed
  - `dlopen(/tmp_bt/addon_ram.so) -> handle=0x2214ae38`
  - Ready signals printed from `/tmp_bt/addon.log`: `SDK_STAPLE_READY`, `LIRO_MENU_MODE`, `SDK_WIFI5G_READY`, `SDK_FB_READY`, `SDK_VID_READY`, `SDK_DCAL_READY`, `SDK_PF_INSTALL`, `SDK_RLCD60_READY`, `SDK_LUTVIEW_READY`, `SDK_FBVIEW_READY`, `SDK_LEXP_READY`, `SDK_EVDIAL_READY`, `SDK_DEXP_INSTALLED`.

---

## 4. Physical-Camera Observations & Milestone Disposition

1. **Persistent WB status card:** The small white-balance card (showing current WB and opening the WB side menu on tap) remains persistent on screen with no way to close/dismiss it.
   - **Disposition (`2026-12-29`):** **Accepted for now.** Not a blocker for this development milestone / `main` integration.
2. **UI glitches / stutter with live-view waveforms + WB menu:** Enabling both live-view waveforms and the WB menu together caused UI glitches and brief stalls/freezes when pressing `MENU` to return to live view. Disabling live-view luma + waveform made the camera noticeably smoother, though still not as smooth as stock firmware.
   - **Disposition (`2026-12-29`):** **Known resource trade-off.** Not a Phase 3 acceptance blocker, particularly with separate build flavors (`full_no_ptp_raw`, `photo_no_ptp_raw`, `video`, `lite`) available.
3. **English terminology & localization check:**
   - Everything else looked normal on the physical camera inspection; no remaining Chinese strings were spotted on the English path.
   - Awkwardly shortened English labels noted during the initial smoke test (e.g. `DISP Enh.`) were **corrected** in commits `05d4b01` and `6e8bfb0`.
4. **EN/ZH LCD & EVF inspection:**
   - Maintainer physical inspection provides evidence for English rendering on the camera.
   - **Camera firmware font limitation:** This camera does **not** include Chinese fonts, so Chinese characters render as **rectangles** when the Chinese UI is selected. This is an **expected camera-firmware font limitation**, not a new Phase 3 renderer defect.
5. **Font licensing & provenance:**
   - Shared Latin4 rasterized bitmaps in `src/core/a7r3_latin4_font.h` are generated from **Adobe Source Sans Pro** (`Regular`, `Semibold`, `Bold`, FreeType `2.13.3`) under the **SIL Open Font License 1.1 (OFL-1.1)**. Attribution and license terms are recorded in `CREDITS.md` and `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` Section 8.

---

## 5. Validation Boundaries

- **Chinese font rendering:** This camera lacks system Chinese fonts, so `zh_CN` characters appear as rectangles on hardware; this is recorded accurately as a camera-firmware limitation rather than a new renderer defect.
- **Unperformed dedicated checks:** `A7R3EXT\CONFIG.CFG` language persistence and Reset All behavior were not separately re-verified in this Phase 3 session.
- **Profile classification:** `full_no_ptp_raw` and `photo_no_ptp_raw` are custom feature builds without `ptp_raw`, not official `full`/`photo` profile builds (which require the private `a7r3_dma_abi.h` header).

---

## 6. Post-Smoke-Test Updates (Unbuilt)

### Menu Layout Update
- In `src/modules/a7r3_native_tab7.c`, moved `Language / 语言` (`PROC_ID_EXT_UI_LANG`, `g_p4_ui_lang_props`) from inside `Save & Reset` (`g_grp_cfg_nodes[3]`) to **Tab 7 Page 3, row 6** (`g_p3_nodes[5]`, directly below `USB RAW Out`).
- Updated `g_p3_nodes`/`g_p3_ptrs`/`g_page_nodes[2]` count from `5` to `6`, and `g_grp_cfg_nodes`/`g_grp_cfg_ptrs`/`g_grp_cfg_page` count from `4` to `3`.
- Not yet rebuilt into `.so` payloads or re-validated on-camera.

### English Wording Updates (`tools/i18n/en_US.json` & `src/core/a7r3_i18n_table.h`)

Updated and synced 11 English strings across `src/core/a7r3_i18n_table.h` and `tools/i18n/en_US.json`:

| Key | Previous EN | Updated EN |
| --- | --- | --- |
| `MSG_T7_062` | `Rel. + DRO` | `Relative + DRO` |
| `MSG_T7_099` | `Rel. Key` | `Key Release` |
| `MSG_T7_100` | `Rel. Stick` | `Release Stick` |
| `MSG_T7_309` | `DISP Enh.` | `Display Enhancements` |
| `MSG_T7_311` | `Shooting Enh.` | `Shooting Enhancements` |
| `MSG_T7_319` | `Flash Exp. Sim` | `Flash Exposure Simulation` |
| `MSG_T7_321` | `AWB Enh.` | `AWB Enhancements` |
| `MSG_T7_334` | `Mid G/M` | `Mixed G/M` |
| `MSG_T7_348` | `Cap. Ref Gain` | `Capture Ref Gain` |
| `MSG_T7_353` | `Flash R Bias` | `Flash Red Bias` |
| `MSG_T7_355` | `Flash B Bias` | `Flash Blue Bias` |

> **Follow-up note:** `MSG_WB_MID_GM` (WB sidebar) is still `Mid G/M`. Check `Flash Exposure Simulation`, `Display Enhancements`, and `Shooting Enhancements` for LCD clipping on-camera.

---

## 7. ELF Regression Comparison vs. Accepted Phase 2 Baseline (2026-12-29)

Compared the rebuilt Phase 3 `.so` artifacts (`build/demo_native_tab7_*.so`, built `2026-12-29 14:43–14:45` after commits `05d4b01` and `6e8bfb0`) against the accepted Phase 2 baselines (`build/i18n_phase2/*/demo_native_tab7_ram.so`) using `llvm-readelf`, `llvm-size`, and the staged ILCE-7RM3 v3.10 libraries in `firmware/lib` (`libc-2.11.2.so`, `libdl-2.11.2.so`, `libpthread-2.11.2.so`).

*(Note: These rebuilt artifacts are the same files listed in Section 2 above — ~400–416 B larger with new SHA-256 hashes than the earlier pre-`05d4b01`/`6e8bfb0` smoke-test build.)*

### 7.1 Section & Total Binary-Size Differences

| Flavor | Metric | Phase 2 Baseline | Phase 3 Current | Delta | % |
| --- | --- | ---: | ---: | ---: | ---: |
| `full_no_ptp_raw` | `.text` | 552,308 B | 559,800 B | +7,492 B | +1.36% |
| | `.rodata` | 130,928 B | 148,696 B | +17,768 B | +13.57% |
| | `.data` | 1,720 B | 1,720 B | 0 B | 0.00% |
| | `.bss` | 11,284,556 B | 11,284,556 B | 0 B | 0.00% |
| | **Total `.so`** | **894,868 B** | **924,024 B** | **+29,156 B** | **+3.26%** |
| `photo_no_ptp_raw` | `.text` | 506,560 B | 514,052 B | +7,492 B | +1.48% |
| | `.rodata` | 128,168 B | 145,936 B | +17,768 B | +13.86% |
| | `.data` | 1,712 B | 1,712 B | 0 B | 0.00% |
| | `.bss` | 11,018,572 B | 11,018,572 B | 0 B | 0.00% |
| | **Total `.so`** | **833,616 B** | **862,784 B** | **+29,168 B** | **+3.50%** |
| `video` | `.text` | 350,660 B | 357,156 B | +6,496 B | +1.85% |
| | `.rodata` | 114,604 B | 132,376 B | +17,772 B | +15.51% |
| | `.data` | 1,616 B | 1,616 B | 0 B | 0.00% |
| | `.bss` | 8,141,820 B | 8,141,820 B | 0 B | 0.00% |
| | **Total `.so`** | **634,632 B** | **662,812 B** | **+28,180 B** | **+4.44%** |
| `lite` | `.text` | 333,288 B | 337,684 B | +4,396 B | +1.32% |
| | `.rodata` | 65,064 B | 82,712 B | +17,648 B | +27.12% |
| | `.data` | 1,552 B | 1,552 B | 0 B | 0.00% |
| | `.bss` | 9,448,624 B | 9,448,624 B | 0 B | 0.00% |
| | **Total `.so`** | **546,116 B** | **571,300 B** | **+25,184 B** | **+4.61%** |

Other notable section changes (`full_no_ptp_raw`): `.data.rel.ro` (`+728 B`) and `.got` (`+16 B`) account for the `llvm-size` `data` column change (`13,840 -> 14,584 B`); `.rel.dyn` (`+1,424 B`, `+178` `R_ARM_RELATIVE` entries); `.symtab` (`+944 B`); `.strtab` (`+794 B`); `.relro_padding` (`-2,840 B`). Raw `.data` and `.bss` are unchanged across all four flavors.

### 7.2 Dynamic Metadata, Relocations & Undefined Symbols

All four Phase 3 artifacts are `ELF32`, `ET_DYN`, `ARM`, flags `0x5000200`, dynamic flags `SYMBOLIC BIND_NOW` and `FLAGS_1 NOW`, version need `GLIBC_2.4`.

| Flavor | `DT_NEEDED` | `DT_RELCOUNT` / `DT_RELACOUNT` | `.rel.dyn` (P2 -> P3) | `.rel.plt` (P2 -> P3) | Undefined Dynamic Symbols | Status |
| --- | --- | --- | --- | --- | --- | --- |
| `full_no_ptp_raw` | `libc.so.6`, `libdl.so.2`, `libpthread.so.0` | Absent / Absent | 2,186 -> 2,364 | 2 -> 2 | `memcpy@GLIBC_2.4` (GLOBAL), `pthread_create@GLIBC_2.4` (WEAK) | **Pass** |
| `photo_no_ptp_raw` | `libc.so.6`, `libdl.so.2`, `libpthread.so.0` | Absent / Absent | 2,126 -> 2,304 | 2 -> 2 | `memcpy@GLIBC_2.4` (GLOBAL), `pthread_create@GLIBC_2.4` (WEAK) | **Pass** |
| `video` | `libc.so.6`, `libdl.so.2`, `libpthread.so.0` | Absent / Absent | 2,155 -> 2,333 | 0 -> 0 | `pthread_create@GLIBC_2.4` (WEAK) | **Pass** |
| `lite` | `libc.so.6`, `libdl.so.2`, `libpthread.so.0` | Absent / Absent | 1,944 -> 2,121 | 2 -> 2 | `memcpy@GLIBC_2.4` (GLOBAL), `pthread_create@GLIBC_2.4` (WEAK) | **Pass** |

All undefined dynamic symbols resolve cleanly in `firmware/lib`. No new undefined symbols, no `DT_NEEDED` changes, and `DT_RELCOUNT` remains absent on all four flavors.

### 7.3 Loader Limit Compatibility

- **Upgraded `/etc/A7R3PRE.SO` (2 MiB loader):** strict max `2,097,151 B` (`2 MiB - 1`, per `tools/export_sd_pack.py`).
- **Legacy 512 KiB loader:** `< 524,288 B`.
- **RAM loader (`tools/deploy_ram.py`):** max `4,194,304 B` (`4 MiB`).

| Flavor | Phase 3 Size | vs. 2 MiB-1 (`2,097,151 B`) | Headroom | vs. Legacy 512 KiB (`524,288 B`) |
| --- | ---: | --- | ---: | --- |
| `full_no_ptp_raw` | 924,024 B | **PASS** | 1,173,127 B | Exceeds (+399,736 B) |
| `photo_no_ptp_raw` | 862,784 B | **PASS** | 1,234,367 B | Exceeds (+338,496 B) |
| `video` | 662,812 B | **PASS** | 1,434,339 B | Exceeds (+138,524 B) |
| `lite` | 571,300 B | **PASS** | 1,525,851 B | Exceeds (+47,012 B) |

### 7.4 SHA-256 Fingerprints (Current Rebuilt Artifacts)

| Flavor | Phase 2 SHA-256 | Phase 3 SHA-256 (current on disk) |
| --- | --- | --- |
| `full_no_ptp_raw` | `CBEB880FEBFBD84D33C083B9C7360FE92AE383FCD09C3173F30B81B2971EC8F8` | `6896AC6035E5B479557EFDE172DD4B8401CA570FE254CF57C0C8666F12ED6C7C` |
| `photo_no_ptp_raw` | `0D19609B91BD458CDB70568184ABB1622CAAFC46B0250E8EEAEF6991CD57E719` | `FB5D55DF0B5DABE0576BA0D32726408AABC0E46BC7D05257B2A7E9A6A8FCD6D1` |
| `video` | `DEE3D8409A4BDF070149F753E4CF9AEC050C21FDAA19338173DB056450BAF94C` | `FC2E591A17641DF768EDAB341047A541D910EC0A94233B05991AB95FCC0F90DD` |
| `lite` | `3AF0D7FCB0F7D8407F0701133ACBAE6CB924AA72175CE286560462CCE10FD845` | `017C89982633A456B23710CB4B64DA7E4039B109F0CFFB2E046264954007C74E` |

---

## 8. Upstream `gyro_log` Sync & Physical Validation (`2026-12-29`)

Synced `upstream/main` (`a990445`, including `gyro-log` #31 and desktop updates) into PR branch `pr/i18n-runtime-phase3-upstream-sync` (`29543fd`), resolving all 9 merge conflicts cleanly:

- **Tab 7 placement & IDs:** Wired `gyro_log` into **Tab 7 → Video submenu, Page 2, row 5** (`g_sub_vid_p2_nodes[4]`) with collision-free IDs `PROC_ID_EXT_GYRO_LOG = 0x7f7f` and `STR_SYN_GYRO_LOG_T/G = 0x7f010710u/0x7f010711u`.
- **i18n catalog entries:** Added `MSG_GYRO_LOG_T` and `MSG_GYRO_LOG_G` to `tools/i18n/en_US.json` and `tools/i18n/zh_CN.json`, regenerated `src/core/a7r3_i18n_table.h` (`gen_i18n.py --check` passing; `19/19` Python unit tests passing).
- **ELF checks (post-sync rebuilds in Section 2):** All four flavors (`full_no_ptp_raw` `948,740 B`, `photo_no_ptp_raw` `864,228 B`, `video` `687,504 B`, `lite` `596,008 B`) retain `DT_NEEDED` = `{libc.so.6, libdl.so.2, libpthread.so.0}`, absent `DT_RELCOUNT`, zero unresolved external symbols (`memcpy@GLIBC_2.4` GLOBAL, `pthread_create@GLIBC_2.4` WEAK; `video` only has `pthread_create@GLIBC_2.4` WEAK), and fit comfortably under the `2,097,151 B` (`2 MiB - 1`) upgraded loader limit (`1,148,411 B` to `1,501,143 B` headroom).
- **Physical-camera check (ILCE-7RM3 `37113_08.2019110603`):** The Gyroflow v1.3 `full_no_ptp_raw` build (`347B5CA4...`) deployed cleanly; maintainer confirmed the UI rendered properly on-camera (including the new English `gyro_log` entry) and captured screen photos to attach to the upstream PR. *(Note: actual `.GCSV`/`.AGYR` movie recording output was not separately runtime-tested in this pass.)*
- **Gyroflow v2.0 follow-up sync (`0586279`, #32):** Merged upstream `0586279` (`.AGYR` lossless telemetry + `pread64`), kept `a7r3_tr(...)` in `a7r3_native_tab7.c`, updated `MSG_GYRO_LOG_G` in both `en_US.json` and `zh_CN.json` to include `.AGYR` (zoom/IBIS hall) + `.GCSV` + `.gyroflow`, and regenerated `src/core/a7r3_i18n_table.h` (`gen_i18n.py --check` passing; `19/19` Python tests passing). All four post-sync `.so` artifacts (`17:24–17:28`, listed in Section 2) passed `DT_NEEDED`, absent `DT_RELCOUNT`, zero unresolved symbols, and `2 MiB - 1` loader headroom checks (`1,146,303 B` to `1,499,035 B`).
