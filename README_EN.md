# Sony α7R III (ILCE-7RM3 v3.10) Native Extension Menu (Pure-RAM)

[简体中文](README.md) | **English**

[![Target](https://img.shields.io/badge/Target-ILCE--7RM3%20v3.10-blue.svg)]()
[![Release](https://img.shields.io/github/v/release/Kevin2651486613/a7r3-ram-extension-menu?label=Release)](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/latest)
[![Mode](https://img.shields.io/badge/Mode-Pure--RAM%20(%2Ftmp__bt)-brightgreen.svg)]()
[![Windows](https://img.shields.io/badge/Windows-One--Click%20Auto%20Driver-0078D6.svg)]()
[![Compliance](https://img.shields.io/badge/Firmware-Zero%20Proprietary%20Assets-blue.svg)]()
[![License](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)

> [!IMPORTANT]
> ### User manuals (start here)
> - **[Full operation manual](docs/OPERATION_MANUAL.md)** — where every extension feature lives, how to open it, what each option means, and how to troubleshoot greyed-out items. (Written in Chinese; menu items are listed by their on-camera Chinese labels.)
> - **[Beginner manual](docs/OPERATION_MANUAL_BEGINNER.md)** — only explains how to open and use each feature, in plain language with no jargon. Start here if this is your first time. (Written in Chinese.)

> [!TIP]
> ### What's new in v3.6.2 (33/33 features, pure-RAM)
> - **Merged PR #36 (`jimtjames`)**: fixes 14-bit Bulb hook entering `-marm` code in Thumb state (`| 1u`), closing #35; rebuilt `FL4.KO` and `a7r3_bulb14.ko`.
> - **Merged PR #37 (`jimtjames`)**: adds astrophotography **RAW correction bypasses** (`PGA / Lim28 / SHD / LGA / MXCM` + Bypass All, 6-item submenu; data-only writes with symmetric restore).
> - **Delete dialog & index grid touch**: prevents playback waveform from swallowing `UP`/`DISP` or showing over the delete dialog, hides AF focus box during delete dialog, and adds safe 9/25-up index grid touch.
> - **Version & diagnostics**: logs `SDK_EXT_VER=v3.6.2` on startup; `tools/a7r3_addon_console.py status` now prints version, plugin MD5, `/etc` & `/tmp_bt` free space, and persistent loader state.
> - **Persistent entry note**: `feat/persistent-entry-flash` now remounts pre-mounted `1 MiB` `/tmp_bt` tmpfs to `16M` and updates `preload_write.py`'s pinned SHA-256 (`c4f95587...`).

> [!TIP]
> ### What's new in v3.6.1 (32/32 features, pure-RAM)
> - **Smartphone-style proportional playback pinch-to-zoom** (`a7r3_pb_focus.c` + `a7r3_gesture.c`): hooks `libObj+0x14bfb8` (18-byte `zoom_scale` record) while preserving Sony's stock `0x102` / `reference` pixel baseline and clip bounds — **frame-0 `1.00×` start**, **1:1 proportional pinch** (`base * span / gap`, aligned to `1.1^index` wheel steps), `14px` snappy entry threshold, clean pinch-in exit at `<= 0.95×`, and **60fps native single-finger drag in all directions**. *(Clean-room architecture inspired by [waisiwei17/sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin).)*
> - **Calibrated menu & playback touch**: live-calibrated bottom-right `MENU ↩` back hitbox (`x=[530..640], y=[430..480]`) and tap-outside-popup return (`x=[66..575], y=[25..411]`); added **single-photo delete confirmation popup** touch (`viewUnified5.so` `ViewDeleteThis4Single`: tap Cancel/outside to cancel safely, tap Delete to confirm).
> - **Includes everything from v3.6.0**: single-binary runtime EN/ZH switch (PR #34), background FTP `2×128KB` double-buffer with boot high-water mark, Visual Auto-Trigger `(beta)` (PR #33), Display Cal v2.1 Gamma LUT + 15-axis + Astro Red (PR #30), LA-EA5 AF boost, 2×2 pixel-binned 10MP RAW, Gyroflow v2.0 `.AGYR`, macOS native App v2.5.0 (PR #28) & USB bridge (PR #19), and 14-bit Bulb / S&Q / scope z-order fixes.

> [!TIP]
> ### Desktop GUI (Beta Preview)
> - **[Desktop UI Preview 0.1.1 (Beta / Pre-release)](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/tag/desktop-preview-0.1.1)** — guided desktop wizard (now with bundled SD pack and folder shortcuts). **Still in Beta testing**; GitHub's homepage Releases card shows only `Latest`, so access it via this link or the Releases list.

A Pure-RAM dynamic extension framework and automated toolchain for the **Sony α7R III (ILCE-7RM3, target firmware v3.10)**. It injects an original, clean-room `.so` into the memory of the running `im.elf` process over USB Service Mode and adds a native **7th top-level category, "Extension Menu" （拓展菜单）, to the camera's stock `MENU` bar** (user-mode hooks strictly modify only `.got` slots and writable vtables; the optional kernel/RTOS enhancement `a7r3_fl4.ko` lives only in runtime memory). The whole process performs **zero Flash/NAND writes**, and the camera returns to 100% stock state after a power cycle.

> [!CAUTION]
> **Bricking and hardware-risk disclaimer (read before use)**: This project interacts directly with the camera over USB Service Mode and with the running camera process. Although the architecture strictly follows pure-RAM, zero-Flash-write design, **operating mistakes, unexpected power loss, firmware mismatch (not v3.10), or unexpected memory state can still permanently brick the camera, damage hardware, lose captured data, or void the official warranty**. All risks are borne entirely by the user; the authors and contributors accept no liability. Before use or secondary development, read **[DISCLAIMER.md](DISCLAIMER.md)** in full, and test only on **ILCE-7RM3 firmware v3.10** in non-critical shooting situations.

> [!NOTE]
> **Maintained mainline and zero-firmware compliance**:
> - **The only actively maintained mainline (`main` / `feat/native-tab7-a1`)**: the native 7th-category extension menu + pure-RAM menu touch control, rendering directly through the stock GPU rasterizer and Sony system fonts.
> - **The archived MD3 route (tag `v1.0-md3` / [`src/legacy/`](src/legacy/))**: **development suspended and kept for archive only**; no longer maintained, and no new MD3 feature PRs are accepted.
> - **Zero-firmware distribution**: this repository contains **no** Sony firmware, proprietary `.so` files, layout binaries, or font data; the Windows one-click driver helper `wdi-simple.exe` is stored independently in [`tools/win_driver/`](tools/win_driver/) under its upstream LGPL-3.0 / GPL-3.0 terms.

---

## Prebuilt binaries included (no LLVM, no manual Zadig, no separate `.so` download for regular users)

> [!IMPORTANT]
> **Regular users do not need to install LLVM, configure Zadig manually, or download/pull the `.so` separately!**
> The original prebuilt artifacts are bundled directly in [`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so) (packaged with the repository). As long as your computer has **Python 3.10+**, download this repository and **double-click [一键注入拓展菜单.bat](一键注入拓展菜单.bat)** to complete injection and driver restoration fully automatically.

| Item | Content |
| --- | --- |
| Current version | [`v3.6.2`](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/tag/v3.6.2) ([all Releases](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/latest); 33/33 features, merging PR #36 Bulb14 ARM hook fix & PR #37 astro RAW bypasses, delete-dialog wave guard, safe 9/25-up index touch, `SDK_EXT_VER` & `status` extras) |
| `v3.6.2` Release plugin | `PLUGIN.SO` / `demo_native_tab7_ram.so` (`1,102,616 bytes`, SHA-256 `e8b78be82b335ada4b6a96521f25b451329e57322f59bc3361045e5d3ab5f2fa`, on the [`v3.6.2` Release](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/tag/v3.6.2)) |
| Bundled `.so` | [`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so) (`1,102,616 bytes`, SHA-256 `e8b78be82b335ada4b6a96521f25b451329e57322f59bc3361045e5d3ab5f2fa`, original code with zero Sony firmware bytes) |
| Bundled LUT `.ko` | [`prebuilt/a7r3_fl4.ko`](prebuilt/a7r3_fl4.ko) (`51,088 bytes`, `9338ea66...65513`) and [`prebuilt/a7r3_lut_probe.ko`](prebuilt/a7r3_lut_probe.ko) (`7,824 bytes`, `e2942722...`) |
| Bundled LUT style packs | [`prebuilt/default-18.bin`](prebuilt/default-18.bin) (`38,832 bytes`, 18 styles ready to use, `10324993...13484f`, MIT) and [`prebuilt/a7r3-log-rec709.zplook`](prebuilt/a7r3-log-rec709.zplook) (`18,256 bytes`, 7 S-Log2/S-Log3/HLG-to-Rec.709 restoration looks, `3a812315...3b9eaa`) |
| Standalone Release mirror | [`demo_native_tab7_ram.so`](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/latest/download/demo_native_tab7_ram.so) (fallback download only when `prebuilt/` is emptied and no local `build/` exists) |

---

## In-camera features and menu overview (v3.6.0 · 4 main pages · 32/32 features)

After injection, pressing `MENU` adds the stock-style **7th top-level category "Extension Menu" （拓展菜单）**. Every page strictly keeps **≤ 6 items**, with **Tab 7 Page 3 row 6 `Language / 语言`** providing single-binary runtime EN/ZH switching:

| Location | Menu item | Type | Description |
| --- | --- | --- | --- |
| Page 1 | **DISP Display** | Submenu | `Level+Histogram` (V2 full-info), `Frame Mask` / `Mask Style`, `Live-View Scopes` (grid-line occlusion fixed) |
| Page 1 | **Shooting Boost** (`6+1`, 2 pages) | Submenu | `Native 4:3`, `Bulb 14-bit RAW` (Scheme A hang fix, verified true 14-bit at `4.000s`), `Ext Long Exp`, `STAPLE Tracking`, `LIRO Flash Sim`, **`LA-EA5 AF+`**, **`Pixel Bin 10MP`** (2×2 phase-centered RAW) |
| Page 1 | **Focus Bracket** | 2-page submenu | Odd counts `5~21`, step `1~10`, direction (Near→Far / Far→Near / Center), group display, return-to-origin, live sidebar |
| Page 1 | **Double Exposure** (`6+1`, 2 pages) | 2-page submenu | Pure-integer JPEG double exposure (~1s MPF ghost, 4-pair FIFO queue, `APP2("DXP1")` instant browser, EVF eye alignment) |
| Page 1 | **AWB Enhance** | 4-page submenu | Sampling mode, lock, damping, white-point assist, zone tuning, strobe bias, SD presets, auto-hiding HUD |
| Page 1 | **Video Enhance** | 2-page submenu | High bitrates, `1080p` oversampling, short GOP, experimental `H.265`, Movie NR, DCV soft, red REC frame, `4:2:2 8/10-bit (pseudo)`, **`Gyroflow v2.0` (`.AGYR`/`.GCSV`)**; S&Q system error fixed |
| Page 2 | **Album Display** | Submenu | `Album Focus Box` + `Album Scopes` (5-mode, `640×320` zoom, sharpness badge `Sxx`) |
| Page 2 | **Custom LUT** | 3-page submenu | `ZPLOOK01` `.zplook` / `ZVLOOK01` `.bin`, 16-pack hot load, tone/PP overlay, quarter-screen live sidebar |
| Page 2 | **Shutter Sound** | Submenu | Mechanical/electronic/both, sound select, volume, preview, SD rescan |
| Page 2 | **Menu Touch** | Toggle | 7-tab jump, popup tap-select, Fn 2×6 touch & swipe dial, album swipe & pinch zoom |
| Page 2 | **EV Dial Shield** | Submenu | Shield physical EV dial + hold-key + dial EV adjustment |
| Page 2 | **5GHz Wi-Fi** | 6-way choice | `Off` / `Auto` / `36` / `44` / `149` / `161` + SDIO TXGLOM aggregation + `1024×680@30fps` live view |
| Page 3 | **Rear-LCD 60fps** | Toggle | 60fps rear LCD live view when Display Quality = High (`rear_lcd60`) |
| Page 3 | **Display Cal v2.1** | 4-page submenu | **VPH 3×33 Gamma LUT + 15-axis calibration** (Page 4 quick-open for `Gamma/Tone` & `Basic Cal`), preserving the **Astro Red** preset |
| Page 3 | **Radial Menu** | Submenu | Hold `0.45s` for `176×176` AA radial quick menu with slot editor & shortcut config |
| Page 3 | **Config Save/Reset** | Submenu | Auto-save, save now, reset all (`A7R3EXT\CONFIG.CFG`) |
| Page 3 | **USB RAW Out** | Toggle | Off by default; loads `A7R3_DMA.KO` on demand for USB 3.0 `bMaxBurst=15` + DMA330 DDR1 42MP cRAW streaming (`395.15 MB/s` / peak `323.31 MB/s`) |
| Page 3 | **Language / 语言** | Toggle | **Single-binary runtime EN/ZH switch** (PR #34, Adobe Source Sans Pro 4-bit Latin atlas, OFL-1.1) |
| Page 4 | **BG FTP & Wi-Fi** (`6+1`, 2 pages) | 2-page submenu | `2×128KB` ping-pong double-buffer (`5.7–6.1 MB/s` sustained over 5 GHz), control-connection reuse, per-drive DCF high-water mark (`Q:0` on boot), per-chunk MMC unlock (no UI lag), manual `Clear Queue`, left HUD pill (`y=122`) auto-hidden in menus/popups; `RAW` / `R+J` / `JPG` |
| Page 4 | **Visual Auto-Trigger** | Submenu | Lightning/fireworks (MF zero-lag) & **motion `(beta)`** (Low/Mid/High sensitivity, full-frame / center 50%, PR #33) |
| Page 4 (current source) | **RAW correction bypass** | Submenu | Intended for deep-sky astrophotography. Adds overrides for five in-camera RAW corrections, one by one or all at once: `133/128 gain (PGA)`, `star eater (Lim28)`, `lens shading (SHD)`, `left/right half gain (LGA)`, `PDAF crosstalk (MXCM)`. Each override changes a data byte in RAM (needs `a7r3_fl4.ko`), is off by default, is never written to `CONFIG.CFG`, and resets to stock at power-off. Lights, flats and darks should all use the same setting for best results, see [RAW correction bypass](docs/RAW_BYPASS_EN.md) (English) or [manual §7.7](docs/OPERATION_MANUAL.md) |
| Page 4 | **Version Info** (pinned last) | Info card | Shows **`v3.6.0`**, build time, author, and pure-RAM note |

### New modules in v3.6.0

- **Background FTP double-buffer sync**: [`src/modules/a7r3_ftp_sync.c`](src/modules/a7r3_ftp_sync.c) / [`a7r3_ftp_sync.h`](src/modules/a7r3_ftp_sync.h) (sample [`sd_card/A7R3EXT/FTP.CFG.SAMPLE`](sd_card/A7R3EXT/FTP.CFG.SAMPLE))
- **Visual Auto-Trigger**: [`src/modules/a7r3_vis_trig.c`](src/modules/a7r3_vis_trig.c) / [`a7r3_vis_trig.h`](src/modules/a7r3_vis_trig.h) / [`a7r3_vtrig_font.h`](src/modules/a7r3_vtrig_font.h)
- **Runtime EN/ZH i18n & Latin4 atlas**: [`src/core/a7r3_i18n.c`](src/core/a7r3_i18n.c) / [`a7r3_i18n.h`](src/core/a7r3_i18n.h) / [`a7r3_draw_latin4.c`](src/core/a7r3_draw_latin4.c) / [`a7r3_latin4_font.h`](src/core/a7r3_latin4_font.h)
- **Display Cal v2.1 Gamma LUT + 15-axis**: [`src/modules/a7r3_display_cal.c`](src/modules/a7r3_display_cal.c) / [`a7r3_display_cal_math.h`](src/modules/a7r3_display_cal_math.h)
- **LA-EA5 / Pixel Bin 10MP / Gyroflow v2.0 / Version Info**: [`a7r3_laea5.c`](src/modules/a7r3_laea5.c) / [`a7r3_pixel_bin.c`](src/modules/a7r3_pixel_bin.c) / [`a7r3_gyro_log.c`](src/modules/a7r3_gyro_log.c) / [`src/core/a7r3_version.h`](src/core/a7r3_version.h)
- **macOS App & USB bridge**: [`macos/`](macos/) (PR #28) / [`tools/macos/`](tools/macos/) (PR #19)

### Module-to-source map

- Entry and thread management: [`src/entries/demo_native_tab7.c`](src/entries/demo_native_tab7.c) (including dual-mode initialization and the `"EXT LOADED"` toast on successful load)
- Native 7th category and settings node tree: [`src/modules/a7r3_native_tab7.c`](src/modules/a7r3_native_tab7.c)
- Custom LUT management and `ZPLOOK01`/`.bin` SD-card multi-pack hot loading: [`src/modules/a7r3_lut.c`](src/modules/a7r3_lut.c) / [`src/modules/a7r3_lut.h`](src/modules/a7r3_lut.h) / offline batch `.cube` conversion and packing [`tools/cube_to_zplook.py`](tools/cube_to_zplook.py)
- Quarter-screen real-time LUT sidebar overlay and shortcut summoning: [`src/modules/a7r3_lut_view.c`](src/modules/a7r3_lut_view.c) / [`src/modules/a7r3_lut_view.h`](src/modules/a7r3_lut_view.h) / [`tools/gen_lut_view_font.py`](tools/gen_lut_view_font.py)
- Rear-LCD calibration (presets + 7-axis manual CCM + real-time overlay): [`src/modules/a7r3_display_cal.c`](src/modules/a7r3_display_cal.c) / [`src/modules/a7r3_display_cal.h`](src/modules/a7r3_display_cal.h) / [`tools/gen_dcal_font.py`](tools/gen_dcal_font.py)
- Extended long-exposure steps (M-mode >30" virtual timed exposure and cross-core UIPC shutter close): [`src/modules/a7r3_long_exp.c`](src/modules/a7r3_long_exp.c) / [`src/modules/a7r3_long_exp.h`](src/modules/a7r3_long_exp.h)
- STAPLE tracking enhancement (photo/video locked-AF engine switching): [`src/modules/a7r3_staple_track.c`](src/modules/a7r3_staple_track.c) / [`src/modules/a7r3_staple_track.h`](src/modules/a7r3_staple_track.h)
- Unified SD-card configuration persistence (`A7R3EXT\CONFIG.CFG`, including debounced auto-save and `DCAL.CFG` migration): [`src/modules/a7r3_config.c`](src/modules/a7r3_config.c) / [`src/modules/a7r3_config.h`](src/modules/a7r3_config.h)
- Focus bracketing and burst-group management: [`src/modules/a7r3_focus_bracket.c`](src/modules/a7r3_focus_bracket.c) / [`src/modules/a7r3_focus_bracket.h`](src/modules/a7r3_focus_bracket.h)
- Video high-bitrate / 1080p oversampling / experimental H.265 muxing: [`src/modules/a7r3_video_mod.c`](src/modules/a7r3_video_mod.c) / [`src/modules/a7r3_hevc_mux.c`](src/modules/a7r3_hevc_mux.c)
- UI 60fps and scrolling-animation acceleration: [`src/modules/a7r3_perf_fix.c`](src/modules/a7r3_perf_fix.c) / [`src/modules/a7r3_perf_fix.h`](src/modules/a7r3_perf_fix.h)
- SD-card kernel-module self-loading (compatible with the SD entry): [`src/modules/a7r3_kmod.c`](src/modules/a7r3_kmod.c) / [`src/modules/a7r3_kmod.h`](src/modules/a7r3_kmod.h)
- Pure-RAM 4-pipeline LUT / Bulb-14bit / native 4:3 / video encode / STAPLE tracking / extended-long-exposure `S2` intercept kernel module and read-only probe: [`src/kmod/`](src/kmod/) (dual-bank ping-pong ABI v2, build script [`tools/build_lut_kmod.py`](tools/build_lut_kmod.py))
- Bulb 14-bit RAW, native 4:3 aspect, pure-RAM 5GHz Wi-Fi hotspot: [`a7r3_bulb14.c`](src/modules/a7r3_bulb14.c), [`a7r3_aspect43.c`](src/modules/a7r3_aspect43.c), [`a7r3_wifi5g.c`](src/modules/a7r3_wifi5g.c)
- RAW correction bypass (star eater, lens shading, gains and PDAF crosstalk): [`src/modules/a7r3_raw_overrides.c`](src/modules/a7r3_raw_overrides.c) / [`src/modules/a7r3_raw_overrides.h`](src/modules/a7r3_raw_overrides.h) / kernel-side address and guard tables [`src/kmod/a7r3_raw_ov_data.h`](src/kmod/a7r3_raw_ov_data.h)
- Pure-RAM menu touch control: [`src/modules/a7r3_menu_touch.c`](src/modules/a7r3_menu_touch.c) (supports `state=1/5/6`, second-level popup dialogs, the white-balance wheel, Fn-menu grid tapping, and bottom-right touch-back)
- Touch gestures and Fn upper-half swipe rear-dial simulation: [`src/modules/a7r3_gesture.c`](src/modules/a7r3_gesture.c)
- Live-view frame mask (GPU compositing) and recording red-frame indicator: [`src/modules/a7r3_frame_mask.c`](src/modules/a7r3_frame_mask.c)
- Level + histogram together: [`src/modules/a7r3_dual_hud.c`](src/modules/a7r3_dual_hud.c) —— prefers the runtime payload at `/tmp_bt/dual_hud_payload.bin`, falls back to SD-card `A7R3EXT\DUALHUD.BIN`, and validates the `DHUD` magic, `2380` length, and FNV-1a-32 checksum before loading, degrading to pass-through on failure; **the compiled `.so` itself contains zero bytes of Sony layout data**
- Playback focus-point display: [`src/modules/a7r3_pb_focus.c`](src/modules/a7r3_pb_focus.c)
- Playback 5-mode scope suite and sharpness score (independent `DISP` page, playback buffer ring reads, native `640×320` plus an independent bottom-right badge overlay layer, tap/double-tap touch interaction; details in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) section 7.1): [`src/modules/a7r3_pb_wave.c`](src/modules/a7r3_pb_wave.c) / [`src/modules/a7r3_pb_wave.h`](src/modules/a7r3_pb_wave.h)
- In-camera Double Exposure and pure-integer ARMv7-A JPEG codec: [`src/modules/a7r3_double_exp.c`](src/modules/a7r3_double_exp.c) / [`src/modules/a7r3_sw_jpeg.c`](src/modules/a7r3_sw_jpeg.c)
- Redesigned `176×176` AA radial quick menu (with Double Exposure slot): [`src/modules/a7r3_radial_menu.c`](src/modules/a7r3_radial_menu.c) / [`tools/gen_radial_menu_font.py`](tools/gen_radial_menu_font.py)
- Manifest-driven modular builds: [`tools/features_manifest.json`](tools/features_manifest.json), [`src/core/a7r3_features.h`](src/core/a7r3_features.h), [`src/modules/a7r3_feature_stubs.c`](src/modules/a7r3_feature_stubs.c) (see [`docs/FEATURE_BUILD.md`](docs/FEATURE_BUILD.md))
- Real-time live-view 5-mode scopes (photo-mode DDR0 6-slot `0x00030700` + video-mode on-chip SRAM `0x80203264` auto-switching with zero-flicker Morton overlay): [`src/modules/a7r3_lv_wave.c`](src/modules/a7r3_lv_wave.c) / [`src/modules/a7r3_lv_wave.h`](src/modules/a7r3_lv_wave.h)
- Electronic-shutter custom sound effects and SD-card read/write channel: [`src/modules/a7r3_shutter_sfx.c`](src/modules/a7r3_shutter_sfx.c)
- Low-level syscalls, framebuffer sampling, Toast/sidebar-overlay compositing, drawing, and input hooks: [`src/core/`](src/core/)
- EV-dial shielding and press-and-hold-key + any-dial EV adjustment: [`src/modules/a7r3_ev_dial.c`](src/modules/a7r3_ev_dial.c) / [`src/modules/a7r3_ev_dial.h`](src/modules/a7r3_ev_dial.h)
- Rear-LCD 60fps live-view unlock: [`src/modules/a7r3_rear_lcd60.c`](src/modules/a7r3_rear_lcd60.c) / [`src/modules/a7r3_rear_lcd60.h`](src/modules/a7r3_rear_lcd60.h)

---

## Quick start

### Method 1: Regular users (Windows fully automatic one-click injection — no LLVM, no manual Zadig, verified on real hardware)

> [!TIP]
> The repository bundles a minimal MIT `pmca` communication layer ([`tools/vendor/pmca/`](tools/vendor/pmca)) and the original prebuilt plugin ([`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so)), and the runtime dual-HUD payload `/tmp_bt/dual_hud_payload.bin` is fully decoupled from the plugin. Regular users need **no LLVM compiler**, **no separate external repository clone**, **no manual Zadig**, and **no separate `.so` download** — double-clicking the one-click script completes the whole flow.

1. **Install Python 3.10+ (first time only)**:
   - **Windows one-line command install** (on Win10/Win11, run in PowerShell; reopen the terminal afterwards or double-click the `.bat` to refresh environment variables):
     ```powershell
     winget install Python.Python.3.12
     ```
   - **Official installer download**: [Python for Windows](https://www.python.org/downloads/windows/) (for other systems see [python.org/downloads](https://www.python.org/downloads/); on Windows be sure to tick **`Add python.exe to PATH`** at the bottom of the installer).
   - *(Python dependencies are installed automatically by the double-clicked script in the next step; to install manually in advance, run `pip install -r requirements.txt`.)*
2. **Set up the camera and connect it**:
   - Set the camera `MENU -> Setup (yellow toolbox) -> USB Connection` to **Mass Storage**, connect it directly to the computer with a data cable, and power it on.
3. **Double-click one-click injection (fully automatic loop)**:
   - Double-click **[一键注入拓展菜单.bat](一键注入拓展菜单.bat)** in the repository root (or run `python tools/a7r3_addon_console.py one-click` as administrator).
   - The script automatically completes the whole loop, verified in a real Windows environment:
     1. requests UAC administrator rights and checks/installs the 3 missing Python dependencies (`keystone-engine`, `pyusb`, `pycryptodomex`);
     2. verifies and selects the bundled [`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so), [`prebuilt/a7r3_fl4.ko`](prebuilt/a7r3_fl4.ko), and [`prebuilt/default-18.bin`](prebuilt/default-18.bin) (a local `build/` takes priority when present; add `--no-lut` to skip the LUT kernel module);
     3. copies the bundled driver helper to a temporary directory (avoiding Low Mandatory Level / Mark-of-the-Web restrictions in download folders/workspaces) and temporarily installs `libusb-win32` for `054C:0BFF`;
     4. enters Service Mode automatically and temporarily binds `054C:0336` / `02A9`;
     5. if the runtime dual-HUD payload is not yet on this machine, read-only extracts `viewStlrec.uxc` from the connected camera, verifies its SHA-256, then generates and uploads `/tmp_bt/dual_hud_payload.bin`;
     6. injects `demo_native_tab7_ram.so` into `im.elf` purely in RAM and verifies all 10 native hooks report `[OK]`;
     7. **on completion, automatically uninstalls all temporary `libusb-win32` driver packages and restores the Windows-native `USBSTOR` via `pnputil` scanning**.
   - Once injection completes and the native driver is restored, you can safely unplug the cable and press `MENU` on the camera to try the 7th category "Extension Menu".

---

### Method 2: Developers / building from source (Windows / macOS / Linux)

1. **Prepare the Python environment**: same as Method 1 step 1 (no separate `Sony-PMCA-RE` clone needed).
2. **Install the LLVM cross-compilation toolchain** (must include `clang`, `ld.lld`, `llvm-readelf`, version ≥ 16):
   - **Windows**: one-line install; the build script auto-detects `C:\Program Files\LLVM\bin` (no manual `.env.local` needed):
     ```powershell
     winget install LLVM.LLVM
     ```
   - **macOS**: `brew install llvm libusb` (do not use Xcode's bundled `/usr/bin/clang`, which lacks `ld.lld`; macOS currently has toolchain adaptation only — the author has not yet tested USB injection on a real Mac).
   - **Linux (Ubuntu/Debian)**: `sudo apt install clang lld llvm libusb-1.0-0` (configure Sony `054c` udev rules or run with `sudo`; Linux has likewise not completed broad real-world regression by the author).
3. **Build and deploy**:
   - **Windows one-click rebuild + inject + driver restore**:
     ```powershell
     .\一键注入拓展菜单.bat --rebuild
     ```
     *(If `firmware/lib/` does not exist locally yet, the script automatically read-only extracts `libc-2.11.2.so`, `libdl-2.11.2.so`, and `libpthread-2.11.2.so` from the connected camera into the gitignored `firmware/lib/`.)*
   - **Common CLI subcommands** (run `python tools/a7r3_addon_console.py <command>` or double-click **[启动拓展菜单工具.bat](启动拓展菜单工具.bat)** to open the interactive menu):

     | Command | Purpose |
     | --- | --- |
     | `one-click` | Auto-`pip` missing packages → prefer `build/` or bundled `prebuilt/.so` → auto driver swap → inject → fully restore drivers |
     | `one-click --rebuild` | Force-rebuild the `.so` from source, then fully automatic injection and driver restoration |
     | `download-so` | Manually pull the latest prebuilt `demo_native_tab7_ram.so` from GitHub Releases and verify its SHA-256 |
     | `init-camera` | Read-only pull the `/lib` trio (MD5-verified) and the runtime dual-HUD payload `.bin` from the connected camera |
     | `check` | Offline check of Python dependencies, toolchain, driver-helper state, runtime payload, and `.so` ELF boundaries |
     | `build` | Cross-compile `build/demo_native_tab7_ram.so` only |
     | `deploy` | Deploy the current `build/demo_native_tab7_ram.so` (and dual-HUD payload) into camera memory |
     | `update` | Build + deploy (no automatic driver swapping; for developers who already configured libusb manually) |
     | `status` | Query the online `im.elf` PID, `/tmp_bt/addon.log` hook summary, and recent log lines |
     | `lut-stat` | Query in-camera LUT kernel hit counters, PP-curve classification, and real-time bypass state |
     | `quit` | Safely uninstall all hooks and exit the plugin thread without rebooting the camera |
     | `restore-driver` | Manually uninstall all Sony temporary `libusb-win32` driver packages on Windows and restore `USBSTOR` |
     | `gen-payload --from-camera` | Generate `build/dual_hud_payload.bin` separately from the connected camera or local firmware |

---

### Method 3: Phone (Android + Termux, no root)

With no computer available, an Android phone can complete the same pure-RAM injection over an OTG cable.
Full documentation: [`mobile/README.md`](mobile/README.md).

**Prerequisites**: Termux (F-Droid build) + the **Termux:API** app + an OTG data cable;
camera `MENU -> Setup (yellow toolbox) -> USB Connection` set to **Mass Storage**.

```bash
pkg install -y git
git clone https://github.com/Kevin2651486613/a7r3-ram-extension-menu
cd a7r3-ram-extension-menu
bash mobile/install.sh      # install dependencies + assembler self-test + register the inject command
inject                      # plug in the camera, then one command completes injection
```

It automatically scans for the device, switches to Service Mode, waits for `054C:0336` re-enumeration, then deploys the plugin;
no root, zero Flash writes throughout. If the camera is already in service mode it skips the switch and deploys directly,
so simply re-running `inject` after a mid-way failure resumes where it left off.

> Native keystone has no usable wheel on aarch64 Termux,
> so [`mobile/termux/keystone.py`](mobile/termux/keystone.py) forwards the same interface to Termux's bundled
> `llvm-mc` + `ld.lld` + `llvm-objcopy`, with byte-identical output to real keystone
> (verifiable with `mobile/termux/selftest.py`).

> Known limits: injection must be repeated after every power-on; a USB authorization dialog appears on first use;
> root-free operation depends on the kernel allowing detach — some models report `BUSY`, in which case use a computer or root instead.

---

## Safety boundaries and fail-closed design

1. **Zero Flash/NAND writes**: all deployed files and runtime logs are strictly confined to `/tmp_bt/`; before deployment the tool forcibly verifies that `/tmp_bt` is a tmpfs mount with sufficient free space, and everything is cleared on power-off reboot.
2. **Zero user-mode `.text` code patching (runtime pure-RAM enhancements)**: the user-mode plugin never rewrites firmware read-only code pages; every feature hook is implemented by atomically replacing `.got` slots or by copying writable C++ vtables and switching instance `vptr`s; the optional pure-RAM kernel/RTOS enhancements (`a7r3_fl4.ko`, 14-bit BULB, native 4:3, STAPLE sleep-resume, etc.) reside only in runtime memory and never write Flash partitions.
3. **Multiple fail-closed checks**:
   - [`deploy_ram.py`](tools/deploy_ram.py): strictly verifies `ELF32 ARM ET_DYN` format, the `/tmp_bt/` whitelist path, `pidof im.elf` uniqueness, core shared-library mappings, the `31`-slot cap, and remote `mmap2` address ranges; aborts immediately when the camera model is not `ILCE-7RM3` or cannot be read (no default bypass).
   - [`gen_dual_hud_payload.py`](tools/gen_dual_hud_payload.py) & [`a7r3_dual_hud.c`](src/modules/a7r3_dual_hud.c): SHA-256 fingerprint verification of source `viewStlrec.uxc` records when building the payload; the in-camera read of `/tmp_bt/dual_hud_payload.bin` re-verifies the `"DHUD"` magic, `2380` length, and FNV-1a-32 checksum.
   - **No forced `dlclose()` unloading**: teardown first restores `.got`/`vptr` slots and notifies worker threads to exit safely, avoiding crashes from threads still unwinding inside hooked functions.
4. **Windows automatic driver rollback**: even if installation or injection is interrupted, re-running `一键注入拓展菜单.bat` or `python tools/a7r3_addon_console.py restore-driver` clears all Sony temporary `libusb-win32` INF packages and restores native `USBSTOR`.

---

## SD-card custom shutter sounds (optional)

Create a `/SHUTTER_SFX/` folder in the root of the camera memory card and place **uncompressed PCM `.wav`** audio in it (recommended: `24 kHz`, mono, `16-bit PCM`, duration `<= 0.65 s`), then select and preview it in the "Shutter sound settings" submenu on menu page 3:

```powershell
ffmpeg -i input.mp3 -c:a pcm_s16le -ar 24000 -ac 1 shutter_custom.wav
```

---

## Pure-RAM custom LUTs (built-in styles + one-click `.cube` packing)

When double-clicking [`一键注入拓展菜单.bat`](一键注入拓展菜单.bat) or running `python tools/a7r3_addon_console.py one-click`, the tool now **deploys `a7r3_fl4.ko` and the built-in 18-look pack [`prebuilt/default-18.bin`](prebuilt/default-18.bin) by default** (the `sd_card/` pack also includes [`prebuilt/a7r3-log-rec709.zplook`](prebuilt/a7r3-log-rec709.zplook), the Log/HLG direct-out Rec.709 restoration pack), applying simultaneously to live view, the EVF, and direct-out JPEGs, **without modifying any Flash partition**:

1. **Convert your own `.cube` files in three foolproof steps (offline batch fitting)**:
   1. **Drop files into the folder**: place `.cube` 3D LUT files into the repository-root [`lut_cubes/`](lut_cubes/) folder (up to 64 per pack):
      - **Automatic input-source recognition**: filenames containing `slog3` / `sl3` → S-Log3, `slog2` / `sl2` → S-Log2, `hlg` → HLG, everything else → creative style (`std`); you can also use `lut_cubes/slog3/`, `lut_cubes/slog2/`, `lut_cubes/hlg/`, `lut_cubes/std/` subfolders to classify by directory (subfolders take priority over filenames).
   2. **Pack in one click**: on Windows, double-click **[打包自定义LUT.bat](打包自定义LUT.bat)** (`numpy` is auto-installed if missing), or run:
      ```powershell
      python tools/cube_to_zplook.py
      ```
      By default this outputs **`build/custom-cubes.zplook`**; if a local `sd_card/LUT/` exists, a copy is also synced to **`sd_card/LUT/custom-cubes.zplook`**.
   3. **Copy to card and apply**: put the generated `custom-cubes.zplook` into the camera memory card's **`/LUT/`** directory (or run `python tools/export_sd_pack.py --clean` to pack into `sd_card/` together), then on camera menu page 2 tap **"Refresh SD-card LUT packs"** and **"Switch LUT pack"** (for S-Log/HLG packs, select **"Full PP+Log direct-out"** under "Tone mode / PP overlay" on page 3).
2. **Read-only probe pre-check (optional, confirms site matching)**:
   ```powershell
   python tools/deploy_ram.py probe-lut
   ```
3. **CLI custom packs or user-mode-only operation**:
   - Use a specific `ZVLOOK01` `.bin` pack: `python tools/a7r3_addon_console.py one-click --lut-bundle <path/to/bundle.bin>` (you can also place `.zplook` / `.bin` packs in the camera card's `/LUT/` or `/ZVC/` directories and hot-load them by tapping **Refresh SD-card LUT packs** on menu page 2; FAT32 and exFAT are supported).
   - Skip the LUT kernel module (deploy only the pure user-mode plugin, fully unloadable via `quit` without reboot): `python tools/a7r3_addon_console.py one-click --no-lut`.
4. **Query in-camera kernel hit and calibration state**:
   ```powershell
   python tools/a7r3_addon_console.py lut-stat
   ```
   - **Tone mode and PP/Log matching**: switch `Classic (creative only)` / `Relative (keeps DRO)` / `Overlay regular PP` / `Full PP+Log direct-out` in "LUT parameters & overlay" on page 3; curve fingerprints distinguish creative styles, Cine1/2, Rec.709, S-Log2, S-Log3, and HLG2 in real time, unknown or unsupported Log/HLG curves are bypassed by default for protection, and the sidebar overlay's top-right corner shows the current curve-state badge live (`CS` / `709` / `CINE` / `SL2` / `SL3` / `HLG`, with `!` when bypassed).
   - **Power-off clearing boundary**: `a7r3_fl4.ko` is marked `[permanent]` to avoid image-thread trampoline stalls during `rmmod`; switching back to "Off" in the menu passes through to stock immediately, and fully clearing the kernel module requires a complete power-off cold reboot (power off and remove the battery).

---

## SD-card deployment via the fixed entry (optional)

Besides USB injection, the same `demo_native_tab7_ram.so` supports SD-card self-loading through the fixed entry (triggered manually by you **after power-on**; it never runs automatically at boot). Run the following commands to generate the card-copy directory `sd_card/` (gitignored) and copy it to the root of the memory card:

```powershell
python tools/build_lut_kmod.py
python tools/build_addon.py            # default full; also supports --list-features / --profile lite|photo|video / --features <csv>
python tools/export_sd_pack.py --clean
```

> **v3.6.0 Persistent-entry note**: the full `v3.6.0` `PLUGIN.SO` is **`1,069,908 B` (~`1.02 MiB`)**, which the legacy 512 KiB loader rejects. Upgrade `/etc/A7R3PRE.SO` to **`a7r3_loader_preload.so` (`13,776 B`, SHA-256 `bdc0cf60...`, `2 MiB` transient `mmap` buffer)**, ensure `/dev/nflasha5` first 64 B are zeroed, and perform a **full cold reboot**.
> See [`docs/FEATURE_BUILD.md`](docs/FEATURE_BUILD.md) for custom slim builds (e.g. `python tools/build_addon.py --profile lite --out build/demo_native_tab7_ram.so`).

| On-card path | Description |
| --- | --- |
| `A7R3EXT/PLUGIN.SO` | Main plugin |
| `A7R3EXT/FL4.KO` / `A7R3EXT/LUT_PRB.KO` | LUT / Bulb / 4:3 / video / STAPLE tracking / extended-long-exposure control kernel module and read-only probe (loaded only after probe verification passes) |
| `A7R3EXT/DUALHUD.BIN` | Level + histogram runtime payload |
| `LUT/default-18.bin` | Default 18-look LUT style pack |
| `LUT/a7r3-log-rec709.zplook` | Built-in 7-look S-Log2/S-Log3/HLG direct-out Rec.709 / film restoration pack |
| `LUT/custom-cubes.zplook` | (if generated locally at `build/custom-cubes.zplook`) user batch-converted custom `.cube` LUT pack |
| `A7R3EXT/CONFIG.CFG` | (generated after running) all extension-menu settings saved in one place (migrates legacy `DCAL.CFG`) |
| `A7R3EXT/DEXP_IDX.TXT` | (generated after running) persistent index for in-camera Double Exposure composites |

---

## Windows desktop one-click installer (A7R3-SD-Installer, community wrapper)

[`sd-installer/`](sd-installer/README.md) is a community-maintained Windows desktop wrapper (GPL-3.0) that turns this repository's SD-card deployment into a visual "pick card → one-click write → backup / verify / roll back" workflow, and bundles the desktop camera tools, LUT workbench and content tools. **It is an independent community project and is not part of the pure-RAM injection path.**

| Item | Details |
| --- | --- |
| Current version | **v0.4.2** (2026-12-31) · [Homepage](sd-installer/README.md) · [Per-version release notes](sd-installer/docs/releases/README.md) · [Changelog](sd-installer/CHANGELOG.md) |
| Download | [Official site](https://a7r3-sd-installer.app.workbuddy.host/) (the ZIP contains only `A7R3-SD-Installer.exe` and `使用说明.md`) |
| Requirements | Windows 10/11 x64 · ILCE-7RM3 firmware v3.10 |
| Highlights | One-click SD-card deployment (transactional write / verify / backup / rollback); persistent camera-entry install / upgrade / one-click rollback; bundled loader v1.2; automatic upstream plugin updates; LUT workbench; shutter-sound / PC Remote / FTP tools |
| Manual | [`sd-installer/docs/使用说明.md`](sd-installer/docs/使用说明.md) (Chinese) |

> [!WARNING]
> The installer's "camera entry → persistent install / rollback" writes to camera flash (replacing `/etc/A7R3PRE.SO` etc.). It is a high-risk operation, supported only on ILCE-7RM3 v3.10, and only runs after the user completes the in-app risk confirmation and types the required confirmation phrase. It reuses loader v1.2 from the `feat/persistent-entry-flash` branch and **is not pure-RAM injection**; read [`sd-installer/README.md`](sd-installer/README.md) before use. Read-only validation on a real camera was performed; real-camera flash writes were not executed, and the write scope was validated on an offline virtual firmware image.

---

## Repository layout

```text
a7r3-ram-extension-menu/
├── README.md                          # Project homepage & user guide, Chinese (default, this file's counterpart)
├── README_EN.md                       # Project homepage & user guide, English (this file)
├── DISCLAIMER.md                      # Bricking disclaimer, stability warnings & compliance notice (must-read)
├── CONTRIBUTING.md                    # Secondary-development, Issue & PR rules (including safety red lines)
├── CREDITS.md                         # Full credits, external dependencies & license list
├── LICENSE                            # GPLv3 license & third-party tool notices
├── requirements.txt                   # Python dependency list
├── .env.example                       # Optional local path override template (copy to .env.local as needed)
├── .gitignore                         # Ignores build/, .env.local, *.local.h, firmware/, experiments/, etc.
├── .github/                           # Issue-form and PR templates
├── 一键注入拓展菜单.bat                # Windows one-click fully automatic entry (auto UAC / driver swap / inject / restore, CRLF)
├── 启动拓展菜单工具.bat                # Windows interactive console entry (CRLF)
├── 打包自定义LUT.bat                  # Windows one-click .cube in lut_cubes/ → custom-cubes.zplook (CRLF)
├── lut_cubes/                         # Your own .cube LUTs (auto-detected by std/slog2/slog3/hlg subfolder or filename; contents gitignored)
├── prebuilt/                          # Bundled original prebuilt .so / .ko / default-18.bin / a7r3-log-rec709.zplook (ready to use, zero proprietary firmware bytes)
├── sd_card/                           # (gitignored, generated by export_sd_pack.py) fixed-entry card-copy directory A7R3EXT/ + LUT/
├── src/
│   ├── core/                          # Core SDK: syscalls, framebuffer reads, drawing, input & key hooks
│   ├── modules/                       # Feature modules: 7th category, LUT & real-time overlay, screen calibration, extended long exposure, STAPLE tracking, config persistence, focus bracketing, video/HEVC, UI 60fps, touch/Fn gestures, masks, dual HUD, sounds
│   ├── kmod/                          # Pure-RAM custom LUT / Bulb-14bit / native 4:3 / video encode / STAPLE / long-exposure control kernel modules & read-only probes (a7r3_fl4.ko / a7r3_lut_probe.ko, etc.)
│   ├── entries/                       # Mainline entries: demo_native_tab7.c and experimental probe entries
│   └── legacy/                        # Archived MD3 / early examples (not built by default)
├── tools/
│   ├── env_config.py                  # Loads optional .env.local environment variables
│   ├── a7r3_addon_console.py          # Unified interactive / CLI console
│   ├── win_usb_driver.py              # Windows temporary libusb-win32 driver swap & full-restore manager
│   ├── win_driver/                    # Bundled standalone CLI helper wdi-simple.exe (pbatard/libwdi v1.5.1, LGPL-3.0)
│   ├── build_addon.py                 # Freestanding .so compilation with strict ELF verification
│   ├── build_lut_kmod.py              # Freestanding .ko compilation (a7r3_fl4.ko / probes) with symbol verification
│   ├── deploy_ram.py                  # Pure-RAM (/tmp_bt) deployer with multiple boundary checks
│   ├── export_sd_pack.py              # One-click generation of the sd_card/ (A7R3EXT/ + LUT/) fixed-entry card pack
│   ├── cube_to_zplook.py              # Offline batch fitting of lut_cubes/*.cube (or --builtin-log-pack) into ZPLOOK01 .zplook packs
│   ├── gen_dual_hud_payload.py        # Extracts and verifies viewStlrec.uxc to generate the runtime dual_hud_payload.bin
│   ├── gen_lut_view_font.py           # Generates the LUT sidebar 4-bit CJK glyph header (only when label text changes)
│   ├── gen_dcal_font.py               # Generates the screen-calibration sidebar 4-bit CJK glyph header
│   ├── gen_md3_assets.py              # (Archived) legacy MD3 use only
│   ├── vendor/pmca/                   # Bundled minimal USB/Senser communication layer (ma1co/Sony-PMCA-RE, MIT)
│   └── ram_loader/                    # Pure-RAM injection helpers (clean-room bundled implementation)
├── mobile/                            # Phone injection (Android + Termux, no root)
│   ├── README.md                      # Mobile principles, installation, usage & troubleshooting
│   ├── install.sh                     # Termux one-click install (dependencies + assembler self-test + inject command)
│   └── termux/                        # inject / mode switch / deploy / LLVM assembler shim
├── sd-installer/                      # Community Windows desktop one-click installer (source / per-version release notes / screenshots; binaries distributed separately)
└── docs/
    ├── OPERATION_MANUAL.md            # Full operation manual: every extension feature & troubleshooting
    ├── OPERATION_MANUAL_BEGINNER.md   # Beginner manual: how to use each feature, plain language
    ├── ARCHITECTURE.md                # Overall architecture, pure-RAM injection & module design notes
    ├── FIRMWARE_OFFSETS_V310.md       # A7R3 v3.10 interoperability offsets & protocol notes
    ├── RAW_BYPASS_EN.md               # RAW correction bypass: motivation, usage and firmware background (English)
    ├── TOOLS_AND_BUILD.md             # Toolchain setup, build constraints, console commands & audio transcoding
    ├── LESSONS_LEARNED.md             # On-device debugging lessons & root-cause notes
    ├── TODO.md                        # Roadmap & known-issue tracker
    └── AGENT_PROMPT.md                # Environment setup & offline self-check prompt for AI agents
```

---

## FAQ and troubleshooting

| Symptom / message | Root cause | Fix |
| --- | --- | --- |
| `No usable plugin found` and no LLVM | `prebuilt/` was emptied and nothing was built locally | Restore [`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so), or (developers) install LLVM and add `--rebuild` |
| `A7R3 v3.10 system libraries not found` | Source build triggered but this machine has no `firmware/lib/` yet | Connect the camera and run `one-click --rebuild` or `init-camera` to read-only extract automatically (not needed when using the prebuilt `.so`) |
| Keeps reporting **MTP mode** | Camera USB mode is set to MTP / PC remote control | Change camera `MENU -> Setup -> USB Connection` to **Mass Storage** |
| Computer can no longer open the memory card after **unplugging mid-injection** | The temporary `libusb-win32` driver has not been uninstalled yet | Run `python tools/a7r3_addon_console.py restore-driver` (or choose `[8]` in the console) to restore native `USBSTOR` automatically |
| `pyusb` / `pycryptodomex` missing | The minimal Python dependencies are not installed yet | Run `pip install -r requirements.txt` in the repository root (`pmca` is bundled; no separate `Sony-PMCA-RE` clone needed) |
| "Level + histogram together" is **greyed out** in the menu | `/tmp_bt/dual_hud_payload.bin` is missing or its fingerprint check failed (v3.10 only) | Confirm camera firmware is **ILCE-7RM3 v3.10**, then re-run `one-click` / `deploy` or `gen-payload --from-camera` |
| Want to restore the stock menu without powering off | The RAM module hooks must be uninstalled online | Connect and run `python tools/a7r3_addon_console.py quit`, or simply power the camera off and on again |

---

## Credits & acknowledgements

This project builds on many open-source tools and prior research from the Sony camera reverse-engineering community; see **[CREDITS.md](CREDITS.md)** for the complete dependency, author, and license list:

- **[ma1co/Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE)** (`ma1co`, MIT): USB Service Mode handshake, Senser terminal, and the underlying file read/write channel;
- **[pbatard/libwdi](https://github.com/pbatard/libwdi)** (LGPL-3.0) & **[mcuee/libusb-win32](https://github.com/mcuee/libusb-win32)** (GPL-3.0 / LGPL-3.0): provide the Windows one-click automatic driver-swap helper `wdi-simple.exe`;
- **`ZV-E10-Custom-LUT`** (`dino2048`, MIT): BIONZ X 4-pipeline custom-LUT architecture, the `ZVLOOK01` (`.bin`) style-pack format, and the bundled default 18-look pack [`prebuilt/default-18.bin`](prebuilt/default-18.bin);
- **[nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin)** (`nolan2628`): `ZPLOOK01` (`.zplook`) 64-look pack specification, and reference ideas for highlight/shadow handling, 10%–200% strength adjustment, and monochrome protection (this repository is a clean-room dual-bank ABI v2 adaptation for A7R3 v3.10);
- **[Bigrabbit057/sony-a7r3-creative-studio](https://github.com/Bigrabbit057/sony-a7r3-creative-studio)** (`Bigrabbit057`): A7R3 dual-HUD and framebuffer-structure research reference (this project uses clean-room rewrites throughout and reuses none of its code);
- **[PCIEARIA/A6400-Extra-Menu](https://github.com/PCIEARIA/A6400-Extra-Menu)** (`PCIEARIA`): same-generation CXD90045 feature-idea reference (VPH 3×3 CCM screen-calibration direction, UI 60fps frame-step and animation-acceleration ideas, real-time LUT overlay interaction comparisons; this repository's A7R3 v3.10 implementation is an independent pure-RAM / pure-GOT clean-room implementation);
- **[ivica00/bionz-x-research](https://github.com/ivica00/bionz-x-research)** (`ivica00`): BIONZ X / CXD90045 video-encode pipeline, `Imola` HEVC/AVC parameters, and front-end 8-bit YC hardware-boundary research reference;
- **[Derek2011cc](https://github.com/Derek2011cc/A7M3-Firmware-QEMU-Boot-Experiment)** (*A7M3-Firmware-QEMU-Boot-Experiment* / *a7m3-QEMU-shell* / *a7m3-connect-shell*) and **[chocotan](https://github.com/chocotan/a7c2-qemu)** (*a7c2-qemu* / *a7m3-qemu* / *zve10-qemu*): QEMU firmware emulation, OSD rendering, and pure-RAM injection methodology references;
- **[robinshie/Sony_A7M3](https://github.com/robinshie/Sony_A7M3)**, **DavidBuchanan314** (*ILCE-7M4-RE*), **Lost-week-1025** (*CXD90045-FPSU*), and **YuuLuo** (*a7c2-service-preload*): prior research on Sony Alpha partitions, symbols, and service mode;
- **[LLVM / Clang + LLD](https://github.com/llvm/llvm-project)** and **[Keystone Engine](https://github.com/keystone-engine/keystone)**: ARMv7-A cross-compilation and remote trampoline assembly toolchains.

---

## Documentation navigation & contributing

- **[Full operation manual (docs/OPERATION_MANUAL.md)](docs/OPERATION_MANUAL.md)**
- **[Beginner operation manual (docs/OPERATION_MANUAL_BEGINNER.md)](docs/OPERATION_MANUAL_BEGINNER.md)**
- **[Bricking disclaimer & compliance notice (DISCLAIMER.md)](DISCLAIMER.md)**
- **[Secondary development, Issue & PR rules (CONTRIBUTING.md)](CONTRIBUTING.md)**
- **[Credits, external dependencies & acknowledgements (CREDITS.md)](CREDITS.md)**
- [Overall architecture & module design notes (docs/ARCHITECTURE.md)](docs/ARCHITECTURE.md)
- [A7R3 v3.10 reverse-engineering offsets & protocol notes (docs/FIRMWARE_OFFSETS_V310.md)](docs/FIRMWARE_OFFSETS_V310.md)
- [Toolchain setup, build constraints & deployment guide (docs/TOOLS_AND_BUILD.md)](docs/TOOLS_AND_BUILD.md)
- [On-device debugging lessons & root-cause notes (docs/LESSONS_LEARNED.md)](docs/LESSONS_LEARNED.md)
- [Roadmap & known issues (docs/TODO.md)](docs/TODO.md)
- [Environment setup & offline self-check prompt for AI agents (docs/AGENT_PROMPT.md)](docs/AGENT_PROMPT.md)
- [Phone injection (Android + Termux, no root) (mobile/README.md)](mobile/README.md)

---

## License

The original code and documentation in this repository are open-sourced under **[GPL-3.0](LICENSE)** from this licensing change onward (previously released versions remain available under MIT and are not retroactively revoked). The bundled `tools/vendor/pmca/` retains its upstream MIT license notice and is distributed in combination under GPL-3.0; `tools/win_driver/wdi-simple.exe` is distributed independently under its upstream LGPL-3.0 terms. See [CREDITS.md](CREDITS.md) for the complete third-party component and license list.

---

## Support the project

If you like this project and it helps you, consider supporting it with a one-time tip (Alipay / WeChat Pay). All proceeds go entirely toward further development of this project and related work — thank you for helping reduce the token bill.

![Support-project QR code](docs/images/support-qr.png)
