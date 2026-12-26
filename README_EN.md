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
| Current version | [`v3.3`](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/tag/v3.3) ([all Releases](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/latest); highlights: **in-camera JPEG Double Exposure** with pure-integer streaming codecs, ~1s MPF ghost, 4-pair FIFO queue, EVF alignment, `DXP_XXXX.JPG`, and instant `APP2("DXP1")` mini browser; **redesigned `176×176` AA radial quick menu** with Double Exposure slot; **manifest-driven modular builds** (`--list-features` / `--profile` / `--features`); **VDF 1:1 live-view scopes with left-bar auto-avoidance**; and **upgraded persistent-entry compatibility** (`2 MiB` mmap loader + `"一键注入"` rename)) |
| `v3.3` Release plugin | `demo_native_tab7_ram.so` (`671,796 bytes`, SHA-256 `429d68701384f88208c130ffb704572a218e6857b31caa01c1899f7c1bb2b0d7`, on the [`v3.3` Release](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/tag/v3.3)) |
| Bundled `.so` | [`prebuilt/demo_native_tab7_ram.so`](prebuilt/demo_native_tab7_ram.so) (`541,720 bytes`, SHA-256 `99f161da868d29569943b519b3bf35dea1d2d871ec1d2988647a2cb461d4078f`, original code with zero Sony firmware bytes) |
| Bundled LUT `.ko` | [`prebuilt/a7r3_fl4.ko`](prebuilt/a7r3_fl4.ko) (`40,800 bytes`, `bbeb3689...2d08cf2`) and [`prebuilt/a7r3_lut_probe.ko`](prebuilt/a7r3_lut_probe.ko) (`6,380 bytes`, `3346b620...c4f147`) |
| Bundled LUT style packs | [`prebuilt/default-18.bin`](prebuilt/default-18.bin) (`38,832 bytes`, 18 styles ready to use, `10324993...13484f`, MIT) and [`prebuilt/a7r3-log-rec709.zplook`](prebuilt/a7r3-log-rec709.zplook) (`18,256 bytes`, 7 S-Log2/S-Log3/HLG-to-Rec.709 restoration looks, `3a812315...3b9eaa`) |
| Standalone Release mirror | [`demo_native_tab7_ram.so`](https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/latest/download/demo_native_tab7_ram.so) (fallback download only when `prebuilt/` is emptied and no local `build/` exists) |

---

## In-camera features and menu overview (4 main pages + 7 native submenus)

After successful injection, pressing `MENU` on the camera shows a stock-style **7th top-level category "Extension Menu" （拓展菜单）** at the right end of the top bar (4 main pages in total: page 1 contains the 2 native submenus "Album display enhancement" and "Exposure-compensation dial", and page 3 contains 5 native `PAS_MenuListCategorizedItem` submenus, including a quarter-screen real-time sidebar overlay and multi-page fine-tuning items):

> Note: on-camera menu labels are rendered in Chinese by the plugin. English names below are translations; the Chinese label is kept alongside so you can match items on the camera screen.

| Location | Menu item | Type | Description |
| --- | --- | --- | --- |
| Page 1 | **Level + Histogram together** （水平仪与直方图同显） | Toggle | Shows the real-time histogram simultaneously in electronic-level mode (supports the `/tmp_bt` and SD-card `A7R3EXT\DUALHUD.BIN` runtime payloads; automatically greyed out and transparent when no payload is present) |
| Page 1 | **Live-view frame mask** （实时取景画幅遮罩） | 4-way choice | Overlays a `Off` / `4:3` / `1:1` / `2.35:1` framing mask on the live-view image via the native `ACT_IconGridLine` GPU compositing |
| Page 1 | **Mask display style** （遮罩显示样式） | 3-way choice | Sets the framing-mask style: `Semi-transparent` / `Solid black` / `Outline only` |
| Page 1 | **Album display enhancement** （相册显示增强） | Native submenu | Enters a submenu for playback display enhancements, containing the two items below; both are wired into `A7R3EXT\CONFIG.CFG` (keys `pb_focus` / `pb_wave`) and are closed by "Reset all" |
| Page 1 › Album display enhancement | **Album focus position** （相册显示焦点位置） | 3-mode choice | Automatically parses EXIF Sony MakerNote (`0x2027`) during photo playback and draws a pixel-accurate, lossless focus box (`Off` / `Small` / `Large`); compatible with burst groups, `DISP`, magnification, and `MENU` yielding |
| Page 1 › Album display enhancement | **Album scopes** （相册示波器） | 5-way choice: `Off` / `Luma waveform` / `RGB parade` / `Waveform + vectorscope` / `False-color exposure`; mounted as an independent 4th `DISP` step after the playback "no-UI" page (no stock text occlusion). The small window defaults to `256×128` docked at bottom-left; a single tap cycles the scope type, and a double tap switches to native 1:1 **`640×320`** full-width enlarged mode (false color uses `320×240 ×2` aligned exactly to the photo); double-tap again to exit (the focus box hides automatically while enlarged); includes `41%/70%` IRE and `H/L/P` clipping statistics, plus an independent bottom-right focus-sharpness score badge `Sxx` |
| Page 1 | **Menu touch control** （菜单触摸控制） | Toggle | Injects pure-RAM touch control into the native button-driven UI: direct jump to all 7 categories, title-bar page flipping, row tapping, **tap-to-select-and-close for level-1/level-2 popup dialogs**, **touch-back at the bottom-right corner**, white-balance wheel tapping, **swipe up from the bottom of live view to open Fn and swipe down to close Fn**, **2×6 Fn-grid tapping (opens only the translucent upper-half selector belt without changing parameters) and left/right swipes on the upper half continuously simulating the rear dial (natural dragging for carousel items, intuitive direction for exposure/flash compensation)**, plus album swipe paging and two-finger pinch zoom |
| Page 1 | **Exposure-compensation dial** （曝光补偿波轮） | Native submenu | Enters a submenu managing physical EV-dial shielding and press-and-hold-key + dial EV adjustment, containing the two items below; both are wired into `A7R3EXT\CONFIG.CFG` (keys `ev_shield` / `ev_hold_key`) and "Reset all" |
| Page 1 › Exposure-compensation dial | **Shield physical EV dial** （屏蔽物理曝光波轮） | Toggle | Intercepts physical EV-dial events and polled state so accidental touches cannot change exposure |
| Page 1 › Exposure-compensation dial | **Press-and-hold key for EV** （长按按键调曝光补偿） | 9-way choice | `Off` / `Fn` / `MENU` / `C1` / `C2` / `C3` / `C4` / `AEL` / `Movie button` (only available after enabling "Shield physical EV dial"; automatically mutually exclusive with overlay shortcut keys); while held, turning the front dial, rear dial, or screen-side wheel adjusts exposure compensation in `0.3/0.5 EV` steps, releasing restores dial function immediately, and a short press passes through as the original key |
| Page 2 | **Native 4:3 aspect** （原生 4:3 画幅） | Toggle | Unlocks native 4:3 aspect and JPEG sizes purely in RAM (based on `a7r3_fl4.ko` and user-mode node switching, restored on power-off) |
| Page 2 | **Bulb 14-bit RAW** （B门 14-bit RAW） | Toggle | Unlocks 14-bit RAW capture in Bulb mode purely in RAM (automatically falls back to 12-bit when long-exposure NR is on) |
| Page 2 | **5GHz WiFi** （5Ghz WiFi） | 6-way choice | Switches the 5GHz Wi-Fi hotspot and channel without reboot or disk writes (`Off` / `Auto` / `Channel 36` / `Channel 44` / `Channel 149` / `Channel 161`), mounting SDIO TXGLOM/RXCHAIN bidirectional aggregation and `1024×680@30fps` HD wireless live view at the same time (re-open transmission to take effect) |
| Page 2 | **Extended long-exposure steps** （扩展长曝档位） | 4-way choice | Inserts virtual timed long exposures between M-mode `30"` and `BULB` (`Off / Practical 45"~300" / 1/3-stop 40"~120" / Full-stop 60"~480"`); a short shutter press runs a single timed exposure and closes the shutter automatically at the set time (press again to end early), fully preserving the stock `2s/5s/10s` self-timer beeps and red-lamp countdown |
| Page 2 | **UI 60fps boost** （UI 60fps 加速） | Toggle | Removes the menu 30fps lock by pure GOT atomic replacement and shortens transition animation frames and key-repeat delays for a more responsive UI and list scrolling |
| Page 2 | **Rear-LCD 60fps live view** （机背屏 60fps 取景） | Toggle | Unlocks 60fps live view on the rear LCD purely in RAM when "Display quality = High" (the EVF keeps high quality; key `rear_lcd60`) |
| Page 3 | **Custom LUT settings** （自定义 LUT 设置） | Native 3-page submenu | Page 1 chooses the LUT look (supports `ZPLOOK01` `.zplook` packs up to 64 looks and `ZVLOOK01` `.bin`, with PP/Log auto-matching/bypass), switches SD-card `/LUT/`/`/ZVC/` or built-in packs (up to 16 packs), hot-rescans SD packs, sets **"Tone mode / PP overlay"** (`Classic / Relative / Overlay regular PP / Full PP+Log direct-out`) and can summon a **quarter-screen solid-color real-time LUT sidebar overlay** in one action; page 2 adjusts `Strength` (`10%`–`200%`), `Contrast`/`Saturation`/`Highlights`/`Shadows` (`-6` to `+6`) and `Fade` (`0`–`9`); page 3 configures the overlay press-and-hold shortcut (`Off / Fn / MENU / C1 / C2 / C3 / C4`), left/right docking, and half-press-shutter exit |
| Page 3 | **Shutter sound settings** （快门音效设置） | Native submenu | Enters a submenu configuring `Custom shutter sound` (`Off` / `Mechanical` / `Electronic` / `Both`), `Select shutter sound`, `Shutter sound volume` (`Low`/`Medium`/`High`), `Preview current shutter sound`, and `Rescan SD sound list` |
| Page 3 | **Focus-bracket settings** （包围对焦设置） | Native submenu | Sets shot count (`3~99`), focus step (`1~10 steps`), step direction, group display, and return-to-origin; in live view, the shutter triggers an automatic focus-bracketing burst |
| Page 3 | **Video enhancement settings** （视频增强设置） | Native 2-page submenu | Page 1 appends high bitrates (`150M`/`200M`/`250M`), `1080p` oversampling policy (full-frame `4K` / S35 `5.2K`), short GOP intervals and experimental `H.265` to the stock "Recording settings" (supports `4K 30p/25p 60M` and `1080p 60p/50p 50M` encode/mux, playback on a computer required; **to see H.265 files in the in-camera album, also enable "Proxy recording (PX)"**); page 2 provides **movie noise-reduction control** (disables video temporal/spatial NR), **DCV soft demosaic** (mounts a halved `/usr/sabin` sharpening table, effective after re-entering movie mode), **recording red-frame indicator** (a translucent 8 px red frame around the screen edge is GPU-overlaid while recording, can show together with the frame mask, and clears immediately on stop) and **chroma & bit depth** (`4K` and `1080p` including oversampled `1080p` support `H.264 4:2:2 8-bit` and `4:2:2 10-bit (pseudo)`; switch mode or resolution once afterwards to rebuild the encode channel) |
| Page 3 | **Rear-LCD color calibration** （机背屏幕校色） | Native 3-page submenu | Rear-LCD-only calibration via the VPH output-end 3×3 CCM (the EVF is skipped automatically): includes a **quarter-screen real-time calibration overlay** (`Fn` one-press stock comparison, left/right docking, half-press-shutter exit, `Fn/MENU/C1~C4` press-and-hold shortcuts), 6 presets (including `Manual custom`), 7-axis manual fine-tuning (`temperature / tint / saturation / hue / R-G-B gains`, `-10..+10`), all wired into the unified SD-card persistence `A7R3EXT\CONFIG.CFG` (migrates legacy `DCAL.CFG`) |
| Page 3 | **STAPLE tracking enhancement** （STAPLE 追踪增强） | Toggle | Replaces the stock BT locked-AF tracking engine with STAPLE tracking enhancement in both photo and movie modes, purely in RAM (including `.text` patch sleep-resume resistance and video `StapleWork` slot repair) |
| Page 4 | **Live-view scopes** （实时取景示波器） | 5-way choice | Overlays a zero-flicker real-time scope at the bottom-left of live view (pre-blit 8×8 Morton-block writes): `Off` / `Luma waveform` / `RGB parade` / `Vectorscope` / `False-color exposure`; supports **seamless auto-switching between the photo-mode 6-slot DDR0 ring (`0x00030700`) and the video-mode on-chip SRAM (`0x80203264`)**, wired into `A7R3EXT\CONFIG.CFG` (key `lv_wave`) |
| Page 4 | **Radial menu shortcut** （圆盘菜单快捷键） | 7-way choice | Hold the configured shortcut (`Off/Fn/MENU/C1~C4`) for `0.45s` to open the redesigned **`176×176` AA glass radial menu** (`LUT` / `Double Exp` / `Cal` / `Bracket` / `Wave`, dynamic center hub with `ON`/`OFF` state; dial skips empty/disabled slots) |
| Page 4 | **In-camera Double Exposure** （机内双重曝光） | Native submenu | **Pure-integer JPEG double exposure** (single-shot + JPEG gate; RAW preserved): ~1s MPF ghost after shot 1, idle 42MP pre-decode, **4-pair FIFO background queue**, EVF eye-sensor alignment, hold-key hide, collision-free `DXP_XXXX.JPG`, instant **`APP2("DXP1")` `640×426` mini browser** (pauses live view, touch + swipe, half-press shutter to exit), and persistent `A7R3EXT\DEXP_IDX.TXT` |
| Page 4 | **Auto-save settings to card** （自动保存设置到卡） | Toggle | Automatically writes to SD-card `A7R3EXT\CONFIG.CFG` about `1.5 s` after any extension-menu parameter changes (read back automatically after injection at power-on) |
| Page 4 | **Save all settings now** （立即保存全部设置） | Execute | Immediately saves all current extension-menu settings to SD-card `A7R3EXT\CONFIG.CFG` |
| Page 4 | **Reset all settings to defaults** （恢复全部默认设置） | Execute | One action restores every enhancement toggle, masks, 5GHz Wi-Fi, LUT and overlay shortcuts, focus bracketing, video, screen calibration, extended long exposure, and STAPLE tracking in the extension menu to their default states |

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

> [!TIP]
> **macOS (Apple Silicon) users**: this is a GUI one-click injection tool for Apple Silicon (arm64) Macs — **pure-RAM injection, non-persistent edition** (it does not write to the camera's Flash / NAND). Run `macos/build_app.sh` to produce a native **`A7R3 一键注入.app`** (AppKit UI; no LLVM or pip install needed — a system Python 3.10+ is required). Verified on real hardware by Hxxx: Apple Silicon / macOS 15.8.4 + ILCE-7RM3 v3.10. A single administrator prompt performs Mass Storage → Service Mode; pure-RAM deployment then runs as the normal user. See [docs/MACOS_INJECTOR.md](docs/MACOS_INJECTOR.md) (Chinese) for usage, permissions/SIP notes and build details.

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
   - **macOS**: see [docs/MACOS_INJECTOR.md](docs/MACOS_INJECTOR.md) (Chinese) for the native app — `macos/build_app.sh` produces **`A7R3 一键注入.app`**, verified on a real Apple Silicon / macOS 15.8.4 + ILCE-7RM3 v3.10 setup by **Hxxx** (the test machine had SIP disabled; the implementation does not require disabling SIP, but SIP-enabled setups are not yet tested). Rebuilding the `.so` from source additionally requires `brew install llvm libusb` (do not use Xcode's bundled `/usr/bin/clang`, which lacks `ld.lld`).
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

> **v3.3 Persistent-entry note**: the full `v3.3` `PLUGIN.SO` is **`671,796 B` (≥ 512 KiB)**, which the legacy 512 KiB loader rejects. Upgrade `/etc/A7R3PRE.SO` using `feat/persistent-entry-flash`'s `一键固化入口.bat` / `tools/install_persistent_entry.py` to **`a7r3_loader_preload.so` (`13,776 B`, SHA-256 `bdc0cf60...`, `2 MiB` transient `mmap` buffer + `"一键注入"` rename, attached to the `v3.3` Release)**, ensure `/dev/nflasha5` first 64 B are zeroed, and perform a **full cold reboot**.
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
├── macos/                             # Native macOS AppKit UI (A7R3 一键注入.app): sources, icon, Info.plist, build_app.sh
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
│   ├── macos/switch_senser.c          # macOS user-space IOKit helper: switches 054c:0bff from Mass Storage to Service Mode
│   ├── vendor/pmca/                   # Bundled minimal USB/Senser communication layer (ma1co/Sony-PMCA-RE, MIT)
│   └── ram_loader/                    # Pure-RAM injection helpers (clean-room bundled implementation)
├── mobile/                            # Phone injection (Android + Termux, no root)
│   ├── README.md                      # Mobile principles, installation, usage & troubleshooting
│   ├── install.sh                     # Termux one-click install (dependencies + assembler self-test + inject command)
│   └── termux/                        # inject / mode switch / deploy / LLVM assembler shim
└── docs/
    ├── OPERATION_MANUAL.md            # Full operation manual: every extension feature & troubleshooting
    ├── OPERATION_MANUAL_BEGINNER.md   # Beginner manual: how to use each feature, plain language
    ├── ARCHITECTURE.md                # Overall architecture, pure-RAM injection & module design notes
    ├── FIRMWARE_OFFSETS_V310.md       # A7R3 v3.10 interoperability offsets & protocol notes
    ├── TOOLS_AND_BUILD.md             # Toolchain setup, build constraints, console commands & audio transcoding
    ├── LESSONS_LEARNED.md             # On-device debugging lessons & root-cause notes
    ├── TODO.md                        # Roadmap & known-issue tracker
    ├── MACOS_INJECTOR.md              # macOS native app: usage, permissions, verification and build notes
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
- **[macOS one-click injection app (usage, permissions, verification, build) (docs/MACOS_INJECTOR.md)](docs/MACOS_INJECTOR.md)**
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
