# Phase 4 Development Journal — i18n for v3.6.0–v3.6.2

**Branch:** `i18n-phase-4`  
**Base:** `upstream/main` at `eac81a5` (`v3.6.2` tag merged cleanly via `d564f89`, plus `eac81a5` loader version row applied source-only to `src/modules/a7r3_native_tab7.c`)  
**Plan:** [`docs/i18n_phase4_plan.md`](i18n_phase4_plan.md)  
**Current status:** **Physically validated on ILCE-7RM3 v3.10 — all OK**  
**Date:** 2026-12-30

---

## Status Snapshot

| Batch | Focus | Status |
|---|---|---|
| **4.1** | Audit & policy lock | **Done** |
| **4.2** | Native Tab 7 hardcoded strings | **Done** |
| **4.3** | Visual Auto-Trigger OSD | **Done** |
| **4.4** | Display Calibration v2.1 OSD | **Done** |
| **4.5** | BG FTP & Wi-Fi status strings | **Done** |
| **4.6** | Companion apps (`desktop/`, `macos/`) | **Skipped** (out of scope per user) |
| **4.7** | Build, test & camera validation | **Done — all OK** (physical validation on ILCE-7RM3 v3.10 passed `2026-12-30`) |

**Code commits on `origin/i18n-phase-4`:** `3555c7e` (plan), `162babe` (Batches 4.2–4.5: 7 files, `+217 / -48` lines), `ad90a66` (handoff status).

---

## Completed Work

### Batch 4.1 — Audit & Policy Lock
- Confirmed shared Latin4 atlas (`src/core/a7r3_draw_latin4.h`) already covers all 96 needed glyphs (`U+0020–U+007E` + `U+00B1`). No atlas regeneration required.
- Key finding: `src/modules/a7r3_display_cal.c` in v2.1 no longer had Phase 3 `a7r3_l4_*` / `a7r3_i18n` hooks, while `MSG_DCAL_TITLE..MSG_DCAL_HINT` (9 IDs) were still present in `src/core/a7r3_i18n_table.h`.
- Policy locked:
  - Keep existing inline `A7R3_TR(zh, en)` in `a7r3_ftp_sync.c` and `a7r3_native_tab7.c`.
  - Add the 8 new Display Cal v2.1 Page 2 labels via `tools/i18n/*.json` + `tools/gen_i18n.py`.
  - Keep all `A7R3_LANG_ZH` bitmap rendering paths untouched.

### Batch 4.2 — Native Tab 7 Hardcoded Strings (`src/modules/a7r3_native_tab7.c`)
- Localized Display Cal final preset (`"天文红屏"`) with `A7R3_TR("天文红屏", "Astro Red Screen")` (confirmed literal monochrome red astrophotography night-vision mode in `a7r3_display_cal.c`).
- Added parallel English option arrays for Visual Auto-Trigger switched by `a7r3_i18n_get_lang() == A7R3_LANG_EN`:
  - Mode: `"Off"`, `"Lightning / Fireworks"`, `"Motion (beta)"`
  - Sensitivity: `"Low (Anti-false)"`, `"Medium (Rec.)"`, `"High (Subtle)"`
  - Zone: `"Full Frame"`, `"Center 50% (Edge-safe)"`
- Verified via CJK scan that no unwrapped user-visible Chinese literal remains in `a7r3_native_tab7.c`.

### Batch 4.3 — Visual Auto-Trigger OSD (`src/modules/a7r3_vis_trig.c`)
- Added `pill_draw_l4()` using `g_a7r3_l4_body_13r` (baseline centered in 30 px pill).
- Added `A7R3_LANG_EN` rendering path across all 4 `render_pill()` states while leaving `A7R3_LANG_ZH` bitmaps untouched.
- Measured exact rendered widths against `PILL_MAX_W = 248`:
  - `Captured #99`: 131 px (ZH: 146 px)
  - `Preparing...`: 123 px (ZH: 134 px)
  - `Switch to MF`: 122 px (ZH: 244 px)
  - `Lightning High #99`: 171 px / 193 px with tripod (ZH: 170 / 192 px)
  - `Motion High #99`: 179 px with tripod

### Batch 4.4 — Display Calibration v2.1 OSD (`src/modules/a7r3_display_cal.c`, `tools/i18n/*.json`, `src/core/a7r3_i18n_table.h`)
- Added 8 new Page 2 IDs to `tools/i18n/zh_CN.json` and `tools/i18n/en_US.json` and regenerated `src/core/a7r3_i18n_table.h` via `tools/gen_i18n.py`:
  - `MSG_DCAL_GAMMA` (`Gamma`), `MSG_DCAL_CONTRAST` (`Contrast`), `MSG_DCAL_BRIGHT` (`Brightness`), `MSG_DCAL_BLACK` (`Black`), `MSG_DCAL_WHITE` (`White`), `MSG_DCAL_RGAMMA` (`R Gamma`), `MSG_DCAL_GGAMMA` (`G Gamma`), `MSG_DCAL_BGAMMA` (`B Gamma`).
- Wired `a7r3_l4_*` EN rendering in `render_and_present()` for:
  - Header title (`g_a7r3_l4_title_15b`, `"Display Cal"` = 74 px)
  - All 15 row labels via `k_row_msg_ids[]` (`g_a7r3_l4_body_13r`, widest `"Color Temp"` = 63 px vs 110 px available)
  - Centered footer hint (`g_a7r3_l4_ui_11s`, `"OK Set  Fn Orig  MENU Exit"` = 122 px in 168 px)

### Batch 4.5 — Background FTP & Wi-Fi Strings (`src/modules/a7r3_ftp_sync.c`)
- Audited all 38 `A7R3_TR(zh, en)` sites. Wording is consistent and concise (longest EN string: `"Idle (new only)"`, 15 chars).
- **Fixed runtime language-switch bug:** lines 1433–1434 and 1450 previously compared `g_ftp_state` against `A7R3_TR(...)` via `f_streq()`. If the user toggled language while in `"失败待重试"` / `"Wi-Fi未就绪"` (or EN equivalents), `is_err` silently turned false and cleared the red status dot. Replaced with a language-independent check matching both ZH and EN error strings and reused `is_err` for the status dot.

---

## Verification Results (2026-12-29)

All automated host and ARMv7 compile-only checks passed with zero errors and zero warnings:

- `python3 tools/gen_i18n.py --check` — **OK**
- `python3 -m unittest discover -s tests -v` — **19 / 19 OK**
- `python3 tools/build_addon.py --list-features` — **OK**
- `tests/test_i18n.c` (`clang -std=c11 -Wall -Wextra -Werror`) — **ALL HOST I18N C TESTS PASSED**
- `tests/test_draw_latin4.c` (`clang -std=c11 -Wall -Wextra -Werror`) — **ALL LATIN4 HOST TESTS PASSED (653 checks)**
- ARMv7 compile-only (`clang --target=arm-linux-gnueabi -march=armv7-a -mfloat-abi=soft -fPIC -O2 -ffreestanding -fno-builtin -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden -Wall -Wextra`):
  - `src/core/a7r3_i18n.c` — **OK**
  - `src/modules/a7r3_display_cal.c` — **OK**
  - `src/modules/a7r3_vis_trig.c` — **OK**
  - `src/modules/a7r3_ftp_sync.c` — **OK**
  - `src/modules/a7r3_native_tab7.c` — **OK**

- `a7r3_i18n.arm.o` ELF check (`llvm-readelf` + `llvm-size`) — **PASS** (`0` undefined symbols, `.bss = 4` bytes)
- `python3 tools/ci_compile_modules.py` — **17 / 17 PASS** across `full`, `photo`, `video`, and `lite` profiles (**zero watchlist hits**)

---

## Physical Validation Record — 2026-12-30

**Target hardware:** Sony ILCE-7RM3 (v3.10)  
**Deployed payload:** `build/demo_native_tab7_full_no_ptp_raw.so`  
**Build time:** `2026-12-30 16:08:23`  
**Size:** `1,089,820 B`  
**SHA-256:** `376C4560E526AE4FE474EEE7E93A8817C31B18240F78FA7C93D3D1C334EC2734`  
**Result:** **All OK** (maintainer physical camera validation passed, including `v3.6.2` PR #37 RAW overrides and the `eac81a5` persistent loader version row alongside the Phase 4 EN/ZH localization).

All 4 rebuilt `.so` flavors (`2026-12-30 16:08–16:12`, excluding `ptp_raw`):

| Flavor | Size | SHA-256 |
|---|---:|---|
| `demo_native_tab7_full_no_ptp_raw.so` | `1,089,820 B` | `376C4560E526AE4FE474EEE7E93A8817C31B18240F78FA7C93D3D1C334EC2734` |
| `demo_native_tab7_photo_no_ptp_raw.so` | `969,324 B` | `5AC66B79F1CD9D6E6FE01998B335C51175083A82476341BC87E4B7BC7648F1E5` |
| `demo_native_tab7_video.so` | `755,508 B` | `7112EA1055CF49A5B7E75E6BAE1A6347FC5583EEBC7978A73406116198209F7B` |
| `demo_native_tab7_lite.so` | `674,992 B` | `732E2E97E800453761467423BEBB5105B921B28CDD30F71D8048ED571E10380B` |

---

## Handoff — Ready for Upstream PR

1. **Upstream sync complete:**
   - Merged `v3.6.2` (`89a99d3`, incl. PR #37 RAW overrides & PR #36) via `d564f89` with 100% localization preserved.
   - Trimmed RAW bypass safety error guide string to fit 64-byte OSD limit (`6012a56`).
   - Applied `eac81a5` (`feat(version): show persistent loader version (v1.0/v1.1/v1.2+) on version page`) source-only to `src/modules/a7r3_native_tab7.c` (prebuilts untouched).
2. **Physical validation complete:** `full_no_ptp_raw` (`1,089,820 B`, SHA-256 `376C4560E526AE4FE474EEE7E93A8817C31B18240F78FA7C93D3D1C334EC2734`) validated on ILCE-7RM3 v3.10 — **all OK**.
3. **Next step:** Open the PR from `i18n-phase-4` to upstream `main`.

> Batch 4.6 (`desktop/` Preview 0.1.8 and `macos/` Swift app) is intentionally skipped / out of scope.
