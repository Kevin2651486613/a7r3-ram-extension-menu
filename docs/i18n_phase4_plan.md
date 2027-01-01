# Phase 4 Plan — i18n for v3.6.0 & New Features

**Branch:** `i18n-phase-4`  
**Base:** `upstream/main` at `93e65c8` (`v3.6.0` + `desktop-preview-0.1.8` docs/prebuilt sync)  
**Scope:** Localize new and newly expanded camera features introduced since Phase 3 (PR #34), plus track companion-app (`desktop/`, `macos/`) localization as separate batches.

> [!NOTE]
> Phase 3 runtime i18n (`a7r3_i18n.h` / `a7r3_i18n_table.h` and `A7R3_TR(zh, en)`) is already merged upstream. Default language remains `A7R3_LANG_ZH` (0). All changes must preserve Chinese behavior verbatim.

---

## Batch Overview

| Batch | Focus | Primary Files | Est. Scope |
|---|---|---|---|
| **4.1** | Audit & baseline | `src/modules/a7r3_native_tab7.c`, `src/core/a7r3_i18n_table.h` | Verify missed hardcoded CJK strings & confirm catalog policy |
| **4.2** | Native Tab 7 menu fixes | `src/modules/a7r3_native_tab7.c` | Replace remaining raw Chinese literals with `A7R3_TR(...)` or catalog IDs |
| **4.3** | Visual Auto-Trigger OSD | `src/modules/a7r3_vis_trig.c`, `src/modules/a7r3_vtrig_font.h` | Add EN rendering path using shared Latin OSD renderer |
| **4.4** | Display Calibration v2.1 OSD | `src/modules/a7r3_display_cal.c`, `src/modules/a7r3_display_cal_font.h` | Add EN labels for Page 2 (gamma/tone) and verify Page 1/footer |
| **4.5** | BG FTP & Wi-Fi status strings | `src/modules/a7r3_ftp_sync.c` | Audit EN string widths/consistency (38 `A7R3_TR` sites) |
| **4.6** | Companion apps (optional split PRs) | `desktop/src/App.tsx`, `desktop/src/api.ts`, `desktop/backend/sidecar.py`, `macos/*.swift` | Add/plan EN localization for v3.6.0 desktop & new macOS app |
| **4.7** | Build, test & camera validation | Host tests, ARMv7 build, physical camera | Verify no regressions, clean layout, and ZH/EN toggle behavior |

---

## Detailed Task Batches

### Batch 4.1 — Audit & Policy Lock
- Confirm whether new inline `A7R3_TR(zh, en)` strings in `a7r3_native_tab7.c` and `a7r3_ftp_sync.c` stay inline for Phase 4 or get promoted into `src/core/a7r3_i18n_table.h`.
- Confirm Latin OSD character repertoire (`U+0020–U+007E` + `U+00B1`) covers all planned EN labels for Visual Auto-Trigger and Display Calibration v2.1.
- **Done when:** Policy is noted and exact string list for Batches 4.2–4.5 is locked.

### Batch 4.2 — Native Tab 7 Hardcoded Strings
Target: `src/modules/a7r3_native_tab7.c`
- Localize remaining raw Chinese literals not yet wrapped in `A7R3_TR(...)`:
  - Line ~2279: Display Cal preset name (`"天文红屏"` -> astro red screen)
  - Lines ~2391–2397: Visual Auto-Trigger option arrays (`关`, `雷电 / 烟花`, `运动物体 (beta)`, `低敏 (抗误触)`, `中敏 (推荐)`, `高敏 (微弱变化)`, `全屏检测`, `中心 50% (抗边缘误触)`)
- Review existing `A7R3_TR(...)` strings (lines ~2755–3026) for LAEA5 AF+, Pixel Bin 10MP, Version card, BG FTP & Wi-Fi, Display Cal v2.1, and Visual Auto-Trigger for clarity and menu-row width fit.
- **Done when:** No user-visible raw Chinese literal remains in `a7r3_native_tab7.c` when `A7R3_LANG_EN` is active.

### Batch 4.3 — Visual Auto-Trigger OSD
Target: `src/modules/a7r3_vis_trig.c`, `src/modules/a7r3_vtrig_font.h`
- Preserve the existing 21-glyph CJK bitmap path for `A7R3_LANG_ZH`.
- Add an `A7R3_LANG_EN` rendering path via the shared Latin OSD renderer for all live overlay states (e.g., lightning/motion mode, captured badge, Low/Mid/High sensitivity, ready/MF warning).
- Keep label widths within the overlay box bounds.
- **Done when:** Both ZH and EN overlays render cleanly with no clipping or overlap.

### Batch 4.4 — Display Calibration v2.1 OSD
Target: `src/modules/a7r3_display_cal.c`, `src/modules/a7r3_display_cal_font.h`
- Preserve existing CJK bitmap labels for `A7R3_LANG_ZH`.
- Ensure `A7R3_LANG_EN` covers all 17 bitmap labels:
  - Title & footer: panel title, `OK` / `Fn` / `MENU` hint
  - Page 1 (basic): Temp, Tint, Sat, Hue, R/G/B Gain
  - Page 2 (v2.1 gamma/tone): Gamma, Contrast, Brightness, Black, White, R/G/B Gamma
- Verify preset names match Batch 4.2.
- **Done when:** Both Page 1 and Page 2 render aligned labels in ZH and EN.

### Batch 4.5 — Background FTP & Wi-Fi Strings
Target: `src/modules/a7r3_ftp_sync.c`
- Audit the 38 existing `A7R3_TR(zh, en)` state/error strings for:
  - Consistent terminology (e.g., `No Wi-Fi`, `Retry`, `TMO` / `Err`)
  - Exact matching where `f_streq(...)` compares against `A7R3_TR(...)` (avoid mismatches between producer and error-color check)
  - Fit inside the FTP status bar/panel width
- **Done when:** Every status/error string is concise, consistent, and safe against width overflow.

### Batch 4.6 — Companion Apps (Out-of-Camera Track)
Separate from the camera binary so firmware PRs stay small and reviewable:
- **4.6a Desktop (`desktop/`):** Audit new `0.1.8` UI/sidecar strings in `desktop/src/App.tsx`, `desktop/src/api.ts`, and `desktop/backend/sidecar.py` (bundled plugin version, receive stats, FTP credentials, folder buttons, failure messages).
- **4.6b macOS (`macos/`):** Inventory the ~280 CJK lines across `RootView.swift`, `AppModel.swift`, `FeatureCatalog.swift`, `AboutView.swift`, `Components.swift`, `main.swift`, and `SelfTest.swift` for a follow-up localization PR.
- **Done when:** Tracked as separate PRs or explicitly deferred from the camera-binary PR.

### Batch 4.7 — Verification & Sign-Off
- Run host i18n unit tests (if applicable) and verify no unused/broken message references.
- Build the plugin binary with the project toolchain and confirm zero new warnings and acceptable `.rodata` delta.
- Physical camera check (A7R III v3.10):
  - Toggle ZH ↔ EN and check Tab 7 entries for LAEA5, Pixel Bin, Version, FTP, Display Cal v2.1, and Visual Auto-Trigger.
  - Open Visual Auto-Trigger overlay and Display Cal Pages 1 & 2 in both languages.
- **Done when:** Build passes and physical checks are recorded in a brief validation note under `docs/`.

---

## Out of Scope for This Phase
- Pre-existing untranslated OSD panels not introduced in v3.6.0 (e.g., playback waveform `a7r3_pb_wave.c` / `a7r3_pb_wave.h`) unless explicitly requested.
- Languages beyond `zh_CN` and `en_US`.
- Regenerating Windows-font CJK bitmap headers on CI.
