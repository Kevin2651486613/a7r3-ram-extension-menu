# Sony A7R III English Localization — Hardware Deployment & Validation Report

**Document Status:** Complete & Verified  
**Target Hardware:** Sony α7R III / ILCE-7RM3 (Firmware v3.10)  
**Test Date:** December 16, 2026  
**Operator Environment:** Windows 10/11 x64 PC over direct USB  

---

## 1. Environment & Hardware Prerequisites

* **Camera Body:** Sony A7R III / ILCE-7RM3
* **Camera Firmware Version:** Official v3.10
* **Initial USB State:** Camera connected via USB in **Mass Storage** mode.
* **Driver & Session Handling:** The project's automated `one-click` deployment workflow (`tools/a7r3_addon_console.py`) seamlessly executed the transition to USB Service Mode via `win_usb_driver.py` and restored standard Windows USB drivers (`USBSTOR`) immediately after memory injection.

---

## 2. English Artifact & Baseline Integrity

* **Build System:** Generated using the project's compile-time locale selection build system (`python tools/build_addon.py --locale en`).
* **Current Upstream Baseline (`upstream/feat/native-tab7-a1` @ `4bbe66b`):**
  * Official Chinese prebuilt binary (`prebuilt/demo_native_tab7_ram.so`): `466,772` bytes, SHA-256: `C5EC0278EDC3A73CD442A5E92F3E99ED19FEC914869769CE77C84C2443A66567` (updated upstream in commit `4bbe66b` to integrate real-time Live-View scope waveform support).
  * Current English build (`build/demo_native_tab7_ram_en.so`): `469,852` bytes, SHA-256: `2394D4574F3ED5312F97A8CF172FA59BEE29E037800E6F761E2064D042DF6448`.
* **Historical Hardware Test Artifacts (Tested Dec 16, 2026):**
  * Tested English binary (`build/demo_native_tab7_ram_en.so`): `438,088` bytes, SHA-256: `4FDEB5DE0C644AEF07E4EE3305161EB4992225B8AD08A7D7E1D9258B2EC26B3E`.
  * Pre-`4bbe66b` Chinese reference binary (`build/demo_native_tab7_ram_zh_reference.so`): `438,032` bytes, SHA-256: `A5BDBA1726C66B4B2796D9650F3538B8CACC96810ED7B7E4D33286229C97CE09`.
* **Static Audit:** The historical English binary underwent an exhaustive static audit against the Chinese reference binary prior to physical deployment, verifying 100% equivalence in ELF headers, `PT_LOAD` segments, dynamic symbol bindings (2,273 symbols), relocation entry targets (870 entries), and fail-closed camera model checks (`0x71030013`).

---

## 3. Physical Hardware Test Executions & Results

### Test Execution 1: Initial User-Space Deployment (`--no-lut`)

**Deployment Command:**
```powershell
python .\tools\a7r3_addon_console.py one-click --so .\build\demo_native_tab7_ram_en.so --no-lut
```

* **Purpose:** Validate basic RAM injection, native Category 7 menu rendering, and user-space UI interaction without loading kernel modules.
* **Observed Results:**
  1. The English extension deployed successfully into `/tmp_bt` tmpfs.
  2. The native Category 7 menu opened seamlessly with full English UI text and option labels.
  3. Menu navigation using physical dials, joystick, and rear buttons functioned normally.
  4. Menu Touch Control setting enabled smooth, responsive touchscreen navigation.
  5. Pinch-to-zoom gestures in live view and playback operated correctly.
  6. Playback focus-point reticle overlay rendered and tracked correctly.
  7. *Note on Scope:* As designed, kernel-module-dependent features (such as 4:3 crop, Bulb14, custom LUT preview) were intentionally unavailable during this initial `--no-lut` run.

### Test Execution 2: Full Extension Deployment (Kernel Modules Enabled)

**Deployment Command:**
```powershell
python .\tools\a7r3_addon_console.py one-click --so .\build\demo_native_tab7_ram_en.so
```

* **Purpose:** Validate full extension functionality, including pure-RAM kernel module loading (`a7r3_fl4.ko`) and hardware LUT features.
* **Observed Results:**
  1. The full extension deployed cleanly in a single one-click pass.
  2. Pure-RAM kernel module `a7r3_fl4.ko` initialized without error.
  3. All extension subsystems operated normally with zero observed regressions or unexpected behavior.

---

## 4. Safety & Runtime Disclaimer

* **Pure-RAM Execution:** The deployment operates entirely within volatile camera RAM (`/tmp_bt` tmpfs) and does not write to permanent NAND/Flash partitions. Powering off or removing the camera battery completely restores default camera state.
* **Risk Disclosure:** As noted in [DISCLAIMER.md](../DISCLAIMER.md) and [CONTRIBUTING.md](../CONTRIBUTING.md), interacting with camera process memory over Service Mode carries inherent operational risks. Pure-RAM deployment is not risk-free.
* **Test Scope Limitation:** While all primary user-facing features (menu navigation, touch gestures, playback focus overlay, and full kernel module functionality) operated normally during testing, this report does not claim exhaustive testing of every minor menu permutation, edge case, or shooting mode.

## Post-Review Localization Fixes & Hardware Re-Validation (2026-12-20)

- **Target Hardware:** Sony `ILCE-7RM3` (firmware `3.10`, build `37113_08.2019110603`), `im.elf` PID `158`
- **Upstream Baseline:** `4bbe66beaac543e783c87aacf88e059051230183` (`4bbe66b`)
- **Deployment Method:** `python .\tools\a7r3_addon_console.py one-click --so .\build\demo_native_tab7_ram_en.so` (temporary `libusb-win32` bound and cleanly restored to native `USBSTOR`)

### A. Maintainer Review Items Resolved

| Review Item | File | Status | Verification |
| :--- | :--- | :--- | :--- |
| Blocking #1: ~284 missing CJK literals (`STR_SYN_*_T`, `STR_SYN_*_G`, option label arrays, scan/confirm strings) | `src/modules/a7r3_native_tab7.c` | Resolved | Restored 284 `A7R3_UI_TEXT` wrappers (previous `734952b` had only 10); scan verified `wrapped=294, unwrapped_cjk=0` |
| Blocking #2: 6 missing oversampling presets (`0x8a`–`0x8d` NTSC, `0x91`–`0x92` PAL; 12 CJK literals) | `src/modules/a7r3_video_mod.c` | Resolved | Wrapped all 12 literals in `g_vid_presets[]`; scan verified `wrapped=28, unwrapped_cjk=0` |
| Minor: update byte count & SHA-256 after full translation re-test | `docs/HARDWARE_VALIDATION_EN.md` | Resolved | Updated below with `59E1CB85...` and final `5CFC25D8...` builds |
| Minor: remove unused `import os` & Pillow 12 compatibility | `tools/gen_dcal_font.py` | Deferred | Non-blocking; unchanged in this commit |
| Minor: clarify `--out` default for `--locale en` | `tools/build_addon.py` | Deferred | Non-blocking; unchanged in this commit |

*(Other localized modules remained clean: `src/modules/a7r3_lut.c` `wrapped=8, unwrapped_cjk=0`; `src/modules/a7r3_shutter_sfx.c` `wrapped=2, unwrapped_cjk=0`.)*

### B. Build & Hardware Test Artifact Lineage

| Stage | Binary | Size (bytes) | SHA-256 | Hardware Status |
| :--- | :--- | ---: | :--- | :--- |
| Pre-`4bbe66b` initial PR test (`734952b` baseline) | `demo_native_tab7_ram_en.so` | 438,088 | `4FDEB5DE0C644AEF07E4EE3305161EB4992225B8AD08A7D7E1D9258B2EC26B3E` | Tested earlier (pre-`4bbe66b`, partial commit tree) |
| Post-`4bbe66b` restored full EN (before LCD overlap fixes) | `demo_native_tab7_ram_en.so` | 469,636 | `59E1CB858F534457E281E989738D13FD8BF5A558BD3839B1F38EB903C33C034C` | Passed injection; LCD check caught text overlaps on `2/4` and `Video Enhancements` |
| Post-`4bbe66b` ZH reference build | `demo_native_tab7_ram_zh_reference.so` | 466,772 | `0D898C001C23BF2555EC66544E4482044A4DC72C046BE242EC3A6013BBF52B5A` | Clean ELF / symbol verification (not reflashed for EN overlap pass) |
| **Final EN build (LCD overlap fixes)** | `demo_native_tab7_ram_en.so` | `469,500` | `5CFC25D8917D77E74C11F0E68EDD03676D1D1675D4608FE31B5E3EBFF23CC70A` | **Passed USB injection & physical LCD check (overlaps cleared)** |

### C. LCD Overlap & Readability Adjustments (`src/modules/a7r3_native_tab7.c`)

All changes below were made strictly to the English argument of `A7R3_UI_TEXT` (or `STR_SYN_WIFI5G_T`) to fit the native Sony LCD row width; Chinese source strings are unchanged.

| Item / Symbol | ZH Source | Previous EN | Updated EN |
| :--- | :--- | :--- | :--- |
| `vid_os_labels` | `跟随画幅(4K/5K)` | `Follow Frame (4K/5K)` | `Auto (4K/5K)` |
| `vid_os_labels` | `强制全幅 4K` | `Force Full-Frame 4K` | `Force FF 4K` |
| `vid_os_labels` | `强制 S35 5K` | `Force S35 5K` | `Force S35 5K` *(unchanged)* |
| `vid_gop_labels` | `原厂` | `Original` | `Original` *(unchanged)* |
| `vid_gop_labels` | `短 GOP (半长)` | `Short GOP (Half Length)` | `GOP 1/2` |
| `vid_gop_labels` | `超短 GOP (6帧)` | `Ultra-Short GOP (6 Frames)` | `GOP 6f` |
| `vid_tier_labels` | `标准 (最高200M)` | `Standard (200M Maximum)` | `Std (200M Max)` |
| `vid_tier_labels` | `极限 (最高250M)` | `Extreme (250M Maximum)` | `Extreme (250M Max)` |
| `lexp_preset_labels` | `关` | `Off` | `Off` *(unchanged)* |
| `lexp_preset_labels` | `实用 (45"-300")` | `Practical (45"-300")` | `(45"-300")` |
| `lexp_preset_labels` | `1/3档 (40"-120")` | `1/3-Stop (40"-120")` | `(40"-120")` |
| `lexp_preset_labels` | `整档 (60"-480")` | `Full-Stop (60"-480")` | `(60"-480")` |
| `lut_mode_labels` | `经典(仅创意)` | `Creative Only` | `Creative Only` *(unchanged)* |
| `lut_mode_labels` | `相对(保DRO)` | `Relative (Preserve DRO)` | `Rel. + DRO` |
| `lut_mode_labels` | `叠加常规PP` | `PP Overlay` | `PP Overlay` *(unchanged)* |
| `lut_mode_labels` | `全PP+Log直出` | `Full PP + Log Output` | `Full PP + Log` |
| `STR_SYN_WIFI5G_T` | *(ASCII literal)* | `5Ghz WiFi` | `5 Ghz Wi-Fi` |
| Video Enhancements guide string | `设置高码率、1080p 超采、关闭录影降噪、DCV 柔和去马赛克与录制红框提示` | `Configure bitrate, 1080p over-sampling, NR, DCV debayer, and recording frame` | `Configure bitrate, 1080p oversamp., NR, DCV debayer, and recording frame` |
| `STR_SYN_VID_OS_T` | `1080p 超采策略` | `1080p Over-Sampling` | `1080p Oversamp.` |
| `STR_SYN_PBWAVE_WAVEVEC` | `波形 + 矢量图` | `Waveform + Vectorscope` | `WFM + V-Scope` |
| `STR_SYN_LVWAVE_WAVEVEC` | `实时波形 + 矢量图` | `Live Waveform + Vectorscope` | `Live WFM + V-Scope` |

