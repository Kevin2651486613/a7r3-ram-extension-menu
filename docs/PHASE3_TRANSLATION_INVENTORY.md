# Phase 3 UI Translation Inventory (Source-Code Audit)

> **Phase 3 Implementation Status Update (`2026-12-29`):** This inventory started as the pre-implementation source audit at `a2f32b4`. All Phase 3 OSD translations and migrations are now **implemented** on `integration/phase3-localization-baseline` (using `src/core/a7r3_draw_latin4.{c,h}` + `src/core/a7r3_latin4_font.h`, Adobe Source Sans Pro under **SIL Open Font License 1.1**, FreeType `2.13.3`, mode `ss2`, packed 4-bit alpha 2 px/byte, `U+0020`–`U+007E` + `U+00B1`). All 5 OSD module families are migrated — including `a7r3_lut_view.c` runtime EN/ZH switching (`a7r3_lut_view_font_en.h` remains dormant/unwired for reference). English terminology was polished in `05d4b01` and `6e8bfb0`; `tests/test_i18n.c` and `tests/test_draw_latin4.c` (653 checks) passed; all 4 `.so` profiles passed the ELF regression audit against Phase 2 (`docs/i18n_phase3_physical_validation_2026-12-29.md` Section 7). Physical inspection found English rendering acceptable; Chinese characters render as rectangles because this camera firmware lacks Chinese system fonts (recorded as a camera-firmware limitation, not a renderer defect). Entries below are preserved as the historical source-audit record.

## A. Audit Metadata

| Field | Value |
| --- | --- |
| Repository | `HumamKhelili/a7r3-ram-extension-menu` |
| Audited Branch | `docs/i18n-phase3-roadmap-v34` |
| Audited Commit SHA | `a2f32b470acf3fa07e403ebf65b6feb68b39d238` (`docs: record Phase 2 acceptance and Phase 3 handoff`) |
| Audit Date | `2026-12-28` |
| Audit Type | Source-code audit only (no build, no runtime execution, no physical camera validation) |
| Working Tree at Start | Clean (`## docs/i18n-phase3-roadmap-v34...origin/docs/i18n-phase3-roadmap-v34`) |

### Files Inspected

- Display calibration:
  - `src/modules/a7r3_display_cal.c` (1,266 lines)
  - `src/modules/a7r3_display_cal.h` (60 lines)
  - `src/modules/a7r3_display_cal_font.h` (211 lines)
  - `tools/gen_dcal_font.py` (114 lines)
- Focus-bracketing overlay & distinction checks:
  - `src/modules/a7r3_focus_bracket_view.c` (744 lines)
  - `src/modules/a7r3_focus_bracket_view.h` (25 lines)
  - `src/modules/a7r3_focus_bracket_font.h` (233 lines; header & glyph declarations verified)
  - `src/modules/a7r3_focus_bracket.h` (42 lines)
  - `tools/gen_fb_view_font.py` (115 lines)
  - Git history check on `src/modules/a7r3_pb_focus.c` (distinction from playback focus-point reticle)
- Radial menu:
  - `src/modules/a7r3_radial_menu.c` (1,306 lines)
  - `src/modules/a7r3_radial_menu.h` (50 lines)
  - `src/modules/a7r3_radial_menu_font.h` (356 lines; header & glyph declarations verified)
  - `tools/gen_radial_menu_font.py` (115 lines)
- White-balance extension:
  - `src/modules/a7r3_wb_ext.c` (2,553 lines)
  - `src/modules/a7r3_wb_ext.h` (130 lines)
  - `src/modules/a7r3_wb_font.h` (1,174+ lines; header & glyph declarations verified)
  - `tools/gen_wb_font.py` (169 lines)
- Shared renderer & regression references:
  - `src/core/a7r3_draw.c` (284 lines)
  - `src/modules/a7r3_lut_view.c` (lines 1–200 read + full `git diff 4bbe66b..HEAD`)

### Unavailable History / Source Information

- GitHub PR #17 metadata (`https://github.com/Kevin2651486613/a7r3-ram-extension-menu/pull/17`) is not fetched or explicitly referenced by PR number in local Git commit messages, refs, or docs. However, local branch `feat/english-localization` (`14108e6af05f4d2362d2b538cb6fdc114e3b24c3`, also annotated by tag `source-14108e6` — "Exact source for demo_native_tab7_ram_en.so") exists in the local repository and matches the described English localization work (including `a7r3_lut_view_font_en.h` and `a7r3_display_cal_font_en.h`).
- Full body of `src/modules/a7r3_focus_bracket.c` was not needed to enumerate visible strings because `a7r3_focus_bracket_view.c` is the sole visual overlay for focus bracketing (verified via `git grep` for `a7r3_draw_alpha4_s` / `a7r3_draw_text_ascii_s`).
- Physical camera font legibility, clipping, and touch behavior were not validated during this audit.

---

## B. Scope and Exclusions

### Active Targets (4)

1. **Display calibration** — `src/modules/a7r3_display_cal.c` (168×416 live calibration sidebar).
2. **Focus-bracketing overlay** — `src/modules/a7r3_focus_bracket_view.c` (168×260 live sidebar + 112×52 compact shot counter).
3. **Radial menu** — `src/modules/a7r3_radial_menu.c` (216×216 circular quick menu + 640×480 visual 8-slot customizer).
4. **White-balance extension** — `src/modules/a7r3_wb_ext.c` (168×416 2-page sidebar + 74×88 compact HUD pill + 80×100 movable sampling box + framebuffer toasts).

### Explicit Exclusions

- **Live LUT view (`src/modules/a7r3_lut_view.c`) — Regression item only.**
  - Not included as a new translation target. Do not rewrite, regenerate, or modify its existing localization.
  - Diff check `git diff 4bbe66b..HEAD -- src/modules/a7r3_lut_view.c src/modules/a7r3_lut_view_font.h tools/gen_lut_view_font.py` confirms **zero new visible strings** were added to `a7r3_lut_view.c` since `4bbe66b` (the base commit of `feat/english-localization`). The only changes in `a7r3_lut_view.c` are three `a7r3_fb_panel_is_active()` guard checks (lines 521, 826, 937).
  - **Important branch-state finding requiring review (not added to active scope):** On the audited branch `docs/i18n-phase3-roadmap-v34` (`a2f32b470acf3fa07e403ebf65b6feb68b39d238`), the files `src/modules/a7r3_ui_locale.h`, `src/modules/a7r3_lut_view_font_en.h`, and `src/modules/a7r3_display_cal_font_en.h` from local branch `feat/english-localization` (`14108e6`) are **not present**. `a7r3_lut_view.c` (line 2) and `a7r3_display_cal.c` (line 2) currently include only `a7r3_lut_view_font.h` and `a7r3_display_cal_font.h`.
- **Double exposure (`src/modules/a7r3_double_exp.c`) — Excluded.** Mentioned only as a repository-freshness check; not inventoried or translated.
- **Radial menu resizing — Explicitly deferred.** Do not change ring dimensions (`RAD_W=216`, `RAD_H=216`, `RAD_X=212`, `RAD_Y=132`), sector anchor coordinates (`k_slot_lbl_x`, `k_slot_lbl_y`, `k_slot_dot_y`), configurator box geometry, or touch/joystick hit-testing during Phase 3 localization. Note that stale comments in `a7r3_radial_menu.c` (lines 24, 480) still say `176x176` while the compiled constants are `216x216`; preserve the actual compiled geometry.

### Historical Finding: Was the Focus-Bracketing Overlay Already Translated in PR #17?

**Conclusion: Introduced after PR #17 (as represented by local branch `feat/english-localization` / `14108e6`) and therefore not previously translated.**

Evidence from local Git history:

| Evidence | Details |
| --- | --- |
| Local English-localization branch | `refs/heads/feat/english-localization` -> `14108e6af05f4d2362d2b538cb6fdc114e3b24c3` (committed `2026-12-20 15:35:24 +0100`, tag `source-14108e6`) |
| Merge base with audited branch | `4bbe66beaac543e783c87aacf88e059051230183` (committed `2026-12-15 01:42:16 +0800`) |
| Changed files in `4bbe66b..14108e6` | 13 files total: `docs/HARDWARE_VALIDATION_EN.md`, `src/modules/a7r3_display_cal.c`, `src/modules/a7r3_display_cal_font_en.h`, `src/modules/a7r3_lut.c`, `src/modules/a7r3_lut_view.c`, `src/modules/a7r3_lut_view_font_en.h`, `src/modules/a7r3_native_tab7.c`, `src/modules/a7r3_shutter_sfx.c`, `src/modules/a7r3_ui_locale.h`, `src/modules/a7r3_video_mod.c`, `tools/build_addon.py`, `tools/gen_dcal_font.py`, `tools/gen_lut_view_font.py` |
| Files present at `4bbe66b` | `a7r3_focus_bracket.c` and `a7r3_focus_bracket.h` existed. `a7r3_focus_bracket_view.{c,h}` and `a7r3_focus_bracket_font.h` did **not** exist. |
| Commit introducing focus-bracket overlay | `24aa9a2e9b5e8f4d5391011dae13f8d33965977a` (committed `2026-12-22 19:42:13 +0800`: `"chore(wip): snapshot VDF sync, DISP dual-HUD V2, scopes, audio relocation, radial menu & focus bracket view"`) added `a7r3_focus_bracket_view.c`, `a7r3_focus_bracket_view.h`, `a7r3_focus_bracket_font.h`, and `tools/gen_fb_view_font.py`. |
| Ancestry check | `git merge-base --is-ancestor 4bbe66beaac543e783c87aacf88e059051230183 24aa9a2` returned exit code `0` (`4bbe66b` is an ancestor of `24aa9a2`). |
| Distinction from playback focus-point reticle | `src/modules/a7r3_pb_focus.c` is the separate playback focus-point reticle feature (modified in commits `9b39ac2`, `62aad5c`, `64ef59a`, `4a1b61e`, `434d69e`, all predating `24aa9a2`). It is unrelated to the focus-bracketing sidebar/counter in `a7r3_focus_bracket_view.c`. |
| Caveat on PR number mapping | Local Git metadata does not explicitly contain the string `PR #17` or `pull/17`. If remote PR #17 differs from local branch `feat/english-localization` (`14108e6`), re-verify against the remote PR commit hash. |

---

## C. Target-by-Target Inventory

### Classification Legend

- **Visible static text** — Literal string shown to the user on the camera display.
- **Visible dynamic text** — String containing runtime values, counters, or formatted data.
- **Visible glyph/icon** — Custom bitmap or glyph representing a UI symbol (not prose text).
- **Internal-only text** — Logs, comments, config/file keys, or paths not rendered to the display.
- **Existing English text** — Already readable English rendered to the user; preserve and measure with the future renderer.

---

### C.1 Display Calibration (`src/modules/a7r3_display_cal.c`)

Total inventory entries: **16** (14 visible, 2 internal-only reference entries).

| ID | Source file | Line(s) | UI surface/state | Current visible text | Type | Current rendering method | Existing English support | Localization action | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| DCAL-001 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 515 (font line 13–31; gen line 23) | Sidebar header title | `屏幕校色` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_TITLE` (68×20) via `draw_glyph` -> `a7r3_draw_alpha4_s` | On `feat/english-localization` (`14108e6`) via `a7r3_display_cal_font_en.h`, **not** on current branch | TRANSLATION REVIEW REQUIRED | Header fits title + right-aligned badge (`ORIG`/`CUSTOM`/`STOCK`/`PRESET`) in 168px width. |
| DCAL-002 | `src/modules/a7r3_display_cal.c` | 518, 530 | Header badge (compare stock active) | `ORIG` | Existing English text | 5×7 ASCII via `draw_right_ascii` -> `a7r3_draw_text_ascii_s` (scale 1) | Already English | Preserve / measure | Shown when `g_compare_stock != 0`. |
| DCAL-003 | `src/modules/a7r3_display_cal.c` | 521, 530 | Header badge (custom preset) | `CUSTOM` | Existing English text | 5×7 ASCII via `draw_right_ascii` (scale 1) | Already English | Preserve / measure | Shown when `g_preset == A7R3_DCAL_PRESET_CUSTOM`. |
| DCAL-004 | `src/modules/a7r3_display_cal.c` | 524, 530 | Header badge (stock preset) | `STOCK` | Existing English text | 5×7 ASCII via `draw_right_ascii` (scale 1) | Already English | Preserve / measure | Shown when `g_preset == A7R3_DCAL_PRESET_STOCK`. |
| DCAL-005 | `src/modules/a7r3_display_cal.c` | 527, 530 | Header badge (built-in preset 1..4) | `PRESET` | Existing English text | 5×7 ASCII via `draw_right_ascii` (scale 1) | Already English | Preserve / measure | Shown for presets `DEGREEN`, `WARM`, `COOL`, `VIVID`. |
| DCAL-006 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 462, 561 (font line 33–51; gen line 24) | Row 0 label (`A7R3_DCAL_PARAM_TEMP`) | `色温` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_TEMP` (30×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value (`-10`..`+10`). |
| DCAL-007 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 463, 561 (font line 53–71; gen line 25) | Row 1 label (`A7R3_DCAL_PARAM_TINT`) | `色调` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_TINT` (30×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-008 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 464, 561 (font line 73–91; gen line 26) | Row 2 label (`A7R3_DCAL_PARAM_SAT`) | `饱和度` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_SAT` (43×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-009 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 465, 561 (font line 93–111; gen line 27) | Row 3 label (`A7R3_DCAL_PARAM_HUE`) | `色相` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_HUE` (30×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-010 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 466, 561 (font line 113–131; gen line 28) | Row 4 label (`A7R3_DCAL_PARAM_RGAIN`) | `红增益` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_RGAIN` (43×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-011 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 467, 561 (font line 133–151; gen line 29) | Row 5 label (`A7R3_DCAL_PARAM_GGAIN`) | `绿增益` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_GGAIN` (43×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-012 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 468, 561 (font line 153–171; gen line 30) | Row 6 label (`A7R3_DCAL_PARAM_BGAIN`) | `蓝增益` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_BGAIN` (43×17) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Shares row with right-aligned scale-2 value. |
| DCAL-013 | `src/modules/a7r3_display_cal.c` | 471–475, 562 | Row 0–6 slider values | `"-10"` .. `"-1"`, `"0"`, `"+1"` .. `"+10"` | Visible dynamic text | 5×7 ASCII via `draw_right_ascii` (scale 2) from `k_lvl21_labels[val + 10]` | Already ASCII/numeric | Preserve / measure | Right-aligned at `x = DC_PANEL_W - 10` (158). |
| DCAL-014 | `src/modules/a7r3_display_cal.c` (`a7r3_display_cal_font.h`, `tools/gen_dcal_font.py`) | 585 (font line 173–188; gen line 31) | Footer control hint | `OK确认 Fn对比 MENU取消` | Visible static text | Alpha4 bitmap glyph `DC_GLYPH_HINT` (127×14) via `draw_glyph` | On `feat/english-localization` only; not on current branch | TRANSLATION REVIEW REQUIRED | Centered inside 168px footer (`y=396`). |
| DCAL-015 | `src/modules/a7r3_display_cal.c` | 53–60 | Preset comments only (`g_rel_ccm`) | `轻度去绿`, `暖白偏移`, `冷白偏移`, `轻度增艳` | Internal-only text | Source comments only (not rendered) | N/A | Do not translate as UI | Not drawn to the display. |
| DCAL-016 | `src/modules/a7r3_display_cal.c` | 369–371, 697, 740, 888, 896, 904, 910, 912, 962, 1003, 1005, 1029, 1054, 1068, 1081, 1117, 1138, 1168, 1217 | Debug log tags | `SDK_DCAL_*` | Internal-only text | `a7r3_log_hex` / `a7r3_log_str` | N/A | Do not translate | Logging only. |

---

### C.2 Focus-Bracketing Overlay (`src/modules/a7r3_focus_bracket_view.c`)

Total inventory entries: **14** (13 visible, 1 internal-only log group).

| ID | Source file | Line(s) | UI surface/state | Current visible text | Type | Current rendering method | Existing English support | Localization action | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| FBV-001 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 142–144 (font line 13, 36; gen line 23) | Sidebar header title | `包围对焦` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_TITLE` (68×20) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Centered in 168×34 header. |
| FBV-002 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 156–159 (font line 38, 57; gen line 24) | Row 0 action button (idle) | `开始` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_START` (30×16) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Shown when `running == 0`. |
| FBV-003 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 156–159 (font line 59, 79; gen line 25) | Row 0 action button (running) | `停止` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_STOP` (30×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Shown when `running != 0`. |
| FBV-004 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 163–165 (font line 81, 101; gen line 26) | Row 1 label | `张数` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_SHOTS` (30×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Left-aligned at `FBV_LABEL_X` (18). |
| FBV-005 | `src/modules/a7r3_focus_bracket_view.c` | 166–171 | Row 1 dynamic value | `<shots>` (3..99 via `append_uint_small`) | Visible dynamic text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 2) | Already numeric | Preserve / measure | Right-aligned at `FBV_VALUE_RIGHT - n * 12`. |
| FBV-006 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 174–176 (font line 103, 123; gen line 27) | Row 2 label | `步幅` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_STEP` (30×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Left-aligned at `FBV_LABEL_X` (18). |
| FBV-007 | `src/modules/a7r3_focus_bracket_view.c` | 177–182 | Row 2 dynamic value | `<step_idx + 1>` (1..10 via `append_uint_small`) | Visible dynamic text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 2) | Already numeric | Preserve / measure | Right-aligned at `FBV_VALUE_RIGHT - n * 12`. |
| FBV-008 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 191–193 (font line 125, 145; gen line 28) | Row 3 label | `方向` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_DIR` (30×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Left-aligned at `FBV_LABEL_X` (18). |
| FBV-009 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 190, 194–195 (font line 147, 167; gen line 29) | Row 3 value (`A7R3_FB_DIR_NEAR_FAR`) | `近到远` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_NEAR2FAR` (43×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Right-aligned at `FBV_VALUE_RIGHT` (154). |
| FBV-010 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 187, 194–195 (font line 169, 189; gen line 30) | Row 3 value (`A7R3_FB_DIR_FAR_NEAR`) | `远到近` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_FAR2NEAR` (43×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Right-aligned at `FBV_VALUE_RIGHT` (154). |
| FBV-011 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 189, 194–195 (font line 191, 211; gen line 31) | Row 3 value (`A7R3_FB_DIR_AROUND`) | `围绕焦点` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_AROUND` (56×17) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Right-aligned at `FBV_VALUE_RIGHT` (154). |
| FBV-012 | `src/modules/a7r3_focus_bracket_view.c` (`a7r3_focus_bracket_font.h`, `tools/gen_fb_view_font.py`) | 204–205 (font line 213, 231; gen line 32) | Sidebar footer hint | `OK开始 MENU关闭` | Visible static text | Alpha4 bitmap glyph `FBV_GLYPH_HINT` (101×15) via `draw_glyph_wh` | None | TRANSLATION REVIEW REQUIRED | Centered at `y = FBV_FOOTER_LINE_Y + 5` (241). |
| FBV-013 | `src/modules/a7r3_focus_bracket_view.c` | 227–239 | Compact progress counter (112×52) | `<done>/<total>` | Visible dynamic text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 3) | Already numeric | Preserve / measure | Centered inside 112×52 compact window. `total` clamped to `>= done`; `done` clamped to `>= 0`. |
| FBV-014 | `src/modules/a7r3_focus_bracket_view.c` | 271, 294, 315, 513, 515, 520, 550, 588 | Debug log tags | `SDK_FBVIEW_*` | Internal-only text | `a7r3_log_hex` / `a7r3_log_str` | N/A | Do not translate | Logging only. |

---

### C.3 Radial Menu (`src/modules/a7r3_radial_menu.c`)

Total inventory entries: **31** (30 visible, 1 internal-only log group).
**Reminder:** Existing geometry (216×216 ring, anchor coordinates, 640×480 configurator box positions) and hit-testing **must remain unchanged**.

| ID | Source file | Line(s) | UI surface/state | Current visible text | Type | Current rendering method | Existing English support | Localization action | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| RAD-001 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 180, 396, 409, 413, 581 (font line 13, 30; gen line 23) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_NONE`) | `空` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_NONE` (16×14) via `radial_draw_glyph_to` | None | TRANSLATION REVIEW REQUIRED | Hidden on ring when `show_empty_lbl == 0`; shown in configurator and hub when selected. |
| RAD-002 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 170 (font line 32, 47; gen line 24) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_LUT`) | `LUT` | Existing English text | Alpha4 bitmap glyph `RAD_GLYPH_LUT` (26×12) | Already English | Preserve / measure | Shared across ring, hub, and configurator. |
| RAD-003 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 171 (font line 49, 68; gen line 25) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_DEXP`) | `重曝` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_DEXP` (28×16) | None | TRANSLATION REVIEW REQUIRED | Label for double exposure action (not translating double-exp module itself). |
| RAD-004 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 172 (font line 70, 89; gen line 26) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_CAL`) | `校色` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_CAL` (28×16) | None | TRANSLATION REVIEW REQUIRED | Compact sector label must fit unchanged ring geometry. |
| RAD-005 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 173 (font line 91, 110; gen line 27) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_FB`) | `包围` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_FB` (28×16) | None | TRANSLATION REVIEW REQUIRED | Focus bracketing action label. |
| RAD-006 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 174 (font line 112, 131; gen line 28) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_WAVE`) | `波形` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_WAVE` (28×16) | None | TRANSLATION REVIEW REQUIRED | Waveform action label. |
| RAD-007 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 175 (font line 133, 151; gen line 29) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_WB`) | `白平衡` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_WB` (34×15) | None | TRANSLATION REVIEW REQUIRED | White balance action label. |
| RAD-008 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 176 (font line 153, 169; gen line 30) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_A43`) | `4:3` | Existing English text | Alpha4 bitmap glyph `RAD_GLYPH_A43` (21×13) | Already numeric/ratio | Preserve / measure | Shared across ring, hub, and configurator. |
| RAD-009 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 177 (font line 171, 187; gen line 31) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_B14`) | `B14` | Existing English text | Alpha4 bitmap glyph `RAD_GLYPH_B14` (25×13) | Already English/abbr | Preserve / measure | Shared across ring, hub, and configurator. |
| RAD-010 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 178 (font line 189, 207; gen line 32) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_MASK`) | `参考` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_MASK` (26×15) | None | TRANSLATION REVIEW REQUIRED | Frame mask / guide line action label. |
| RAD-011 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 179 (font line 209, 228; gen line 33) | Ring sector / hub / configurator box (`A7R3_RAD_ACT_LEXP`) | `长曝` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_LEXP` (28×16) | None | TRANSLATION REVIEW REQUIRED | Extended long exposure action label. |
| RAD-012 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 416 (font line 230, 250; gen line 34) | Ring center hub (no sector selected) | `快捷` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_TITLE` (28×17) | None | TRANSLATION REVIEW REQUIRED | Shown when `has_sel == 0`. |
| RAD-013 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 410 (font line 252, 267; gen line 35) | Ring center hub (selected toggleable action ON) | `开` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_ON` (13×12) | None | TRANSLATION REVIEW REQUIRED | Shown below action glyph when `st > 0`. |
| RAD-014 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 410 (font line 269, 285; gen line 36) | Ring center hub (selected toggleable action OFF) | `关` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_OFF` (13×13) | None | TRANSLATION REVIEW REQUIRED | Shown below action glyph when `st == 0`. |
| RAD-015 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 473–475 (font line 287, 311; gen line 37) | Configurator header title | `圆环菜单自定义` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_CFG_TITLE` (116×21) | None | TRANSLATION REVIEW REQUIRED | Full-screen 640×480 configurator header (`x=20, y=26` center). |
| RAD-016 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 478 (font line 313, 334; gen line 38) | Configurator top-right Done button | `完成` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_CFG_DONE` (30×18) | None | TRANSLATION REVIEW REQUIRED | Inside 74×28 button at `x=548..622`. |
| RAD-017 | `src/modules/a7r3_radial_menu.c` (`a7r3_radial_menu_font.h`, `tools/gen_radial_menu_font.py`) | 589 (font line 336, 355; gen line 39) | Configurator footer hint bar | `方向键选槽位  拨轮/确认/点击切换功能  MENU退出` | Visible static text | Alpha4 bitmap glyph `RAD_GLYPH_CFG_HINT` (258×16) | None | TRANSLATION REVIEW REQUIRED | Note double spaces in original literal; centered at `W/2, H-19`. |
| RAD-018 | `src/modules/a7r3_radial_menu.c` | 184–187, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_LUT`) | `LIVE LUT` | Existing English text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 1) | Already English | Preserve / measure | Left-aligned at `bx + 12, by + 33` in 152×54 box. |
| RAD-019 | `src/modules/a7r3_radial_menu.c` | 188, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_DEXP`) | `DOUBLE EXP` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-020 | `src/modules/a7r3_radial_menu.c` | 189, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_CAL`) | `DISPLAY CAL` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-021 | `src/modules/a7r3_radial_menu.c` | 190, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_FB`) | `FOCUS BRK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-022 | `src/modules/a7r3_radial_menu.c` | 191, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_WAVE`) | `WAVEFORM` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-023 | `src/modules/a7r3_radial_menu.c` | 192, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_WB`) | `AWB EXT` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-024 | `src/modules/a7r3_radial_menu.c` | 193, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_A43`) | `4:3 CROP` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-025 | `src/modules/a7r3_radial_menu.c` | 194, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_B14`) | `14B BULB` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-026 | `src/modules/a7r3_radial_menu.c` | 195, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_MASK`) | `FRAME MASK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-027 | `src/modules/a7r3_radial_menu.c` | 196, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_LEXP`) | `EXT SHUTTER` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-028 | `src/modules/a7r3_radial_menu.c` | 197, 557, 577 | Configurator box English tag (`A7R3_RAD_ACT_NONE`) | `EMPTY` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| RAD-029 | `src/modules/a7r3_radial_menu.c` | 570–574 | Configurator box slot badge | `S<1..8>` | Visible dynamic text | 5×7 ASCII (scale 1) | Already ASCII/numeric | Preserve / measure | `snum[0]='S'; snum[1]='1'+slot; snum[2]='\0'`. |
| RAD-030 | `src/modules/a7r3_radial_menu.c` | 400–404 | Ring sector state indicator dot | Colored 2px-radius circle | Visible glyph/icon | `radial_draw_dot_to` (cyan/amber/off) | Non-text | Preserve unchanged | Shown for actions with `act_on_state(act) >= 0`. |
| RAD-031 | `src/modules/a7r3_radial_menu.c` | 599, 761, 1110, 1140, 1219, 1277 | Debug log tags | `SDK_RADIAL_*` | Internal-only text | `a7r3_log_hex` / `a7r3_log_str` | N/A | Do not translate | Logging only. |

---

### C.4 White-Balance Extension (`src/modules/a7r3_wb_ext.c`)

Total inventory entries: **62** (60 visible across 4 rendering surfaces, 2 internal-only groups).

| ID | Source file | Line(s) | UI surface/state | Current visible text | Type | Current rendering method | Existing English support | Localization action | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| WB-001 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1372 (font line 13, 36; gen line 22) | Sidebar header title | `白平衡增强` | Visible static text | Alpha4 bitmap glyph `WB_G_TITLE` (83×20) via `wb_draw_glyph_p` | None | TRANSLATION REVIEW REQUIRED | Shares 168×34 header with status dot + page pill. |
| WB-002 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1492 (font line 38, 56; gen line 23) | Sidebar footer hint | `左右调节 MENU关` | Visible static text | Alpha4 bitmap glyph `WB_G_HINT` (96×15) via `wb_draw_glyph_p` | None | TRANSLATION REVIEW REQUIRED | Centered at `y = H - 17` (399). |
| WB-003 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1362, 1376 (font line 58, 76; gen line 24) | Sidebar header page pill (page 1) | `1/2` | Existing English text | Alpha4 bitmap glyph `WB_G_P1` (23×15) | Already numeric | Preserve / measure | Inside 36×20 pill at `x = W - 44`. |
| WB-004 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1362, 1376 (font line 78, 96; gen line 25) | Sidebar header page pill (page 2) | `2/2` | Existing English text | Alpha4 bitmap glyph `WB_G_P2` (23×15) | Already numeric | Preserve / measure | Inside 36×20 pill at `x = W - 44`. |
| WB-005 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 98, 119; gen line 28) | Sidebar P1 Row 0 label (`WBR_MODE`) | `模式` | Visible static text | Alpha4 bitmap glyph `WB_G_MODE` (32×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-006 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 121, 142; gen line 29) | Sidebar P1 Row 1 label (`WBR_KELVIN`) | `拓展色温` | Visible static text | Alpha4 bitmap glyph `WB_G_KELVIN` (60×18) | None | TRANSLATION REVIEW REQUIRED | Label shifted up 4px to make room for slider bar. |
| WB-007 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 144, 165; gen line 30) | Sidebar P1 Row 2 label (`WBR_TINT`) | `色调微调` | Visible static text | Alpha4 bitmap glyph `WB_G_TINT` (60×18) | None | TRANSLATION REVIEW REQUIRED | Label shifted up 4px to make room for slider bar. |
| WB-008 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 167, 188; gen line 31) | Sidebar P1 Row 3 label (`WBR_LOCK`) | `AWB锁定` | Visible static text | Alpha4 bitmap glyph `WB_G_LOCK` (65×18) | None | TRANSLATION REVIEW REQUIRED | Mixed ASCII + CJK. |
| WB-009 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 190, 210; gen line 32) | Sidebar P1 Row 4 label (`WBR_DAMP`) | `AWB阻尼` | Visible static text | Alpha4 bitmap glyph `WB_G_DAMP` (65×17) | None | TRANSLATION REVIEW REQUIRED | Mixed ASCII + CJK. |
| WB-010 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1338, 1397 (font line 212, 233; gen line 33) | Sidebar P1 Row 5 label (`WBR_BOX`) | `采白浮窗` | Visible static text | Alpha4 bitmap glyph `WB_G_BOX` (60×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-011 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 235, 255; gen line 36) | Sidebar P2 Row 0 label (`WBR2_WP`) | `白点辅助` | Visible static text | Alpha4 bitmap glyph `WB_G_WP` (59×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-012 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 257, 278; gen line 37) | Sidebar P2 Row 1 label (`WBR2_WARM`) | `暖光偏置` | Visible static text | Alpha4 bitmap glyph `WB_G_WARM` (60×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-013 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 280, 300; gen line 38) | Sidebar P2 Row 2 label (`WBR2_MID_GM`) | `混合G/M` | Visible static text | Alpha4 bitmap glyph `WB_G_MIDGM` (62×17) | None | TRANSLATION REVIEW REQUIRED | Mixed CJK + ASCII. |
| WB-014 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 302, 323; gen line 39) | Sidebar P2 Row 3 label (`WBR2_COOL`) | `冷光偏置` | Visible static text | Alpha4 bitmap glyph `WB_G_COOL` (60×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-015 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 325, 346; gen line 40) | Sidebar P2 Row 4 label (`WBR2_CLAMP`) | `防跑飞` | Visible static text | Alpha4 bitmap glyph `WB_G_CLAMP` (46×18) | None | TRANSLATION REVIEW REQUIRED | Anti-runaway AWB soft clamp. |
| WB-016 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1341, 1397 (font line 348, 370; gen line 41) | Sidebar P2 Row 5 label (`WBR2_SAMPLE`) | `立即采白` | Visible static text | Alpha4 bitmap glyph `WB_G_SAMPLE` (59×19) | None | TRANSLATION REVIEW REQUIRED | Action button. |
| WB-017 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1344, 1402 (font line 372, 391; gen line 44) | Mode value (`A7R3_WB_EXT_OFF`) | `原厂` | Visible static text | Alpha4 bitmap glyph `WB_G_M_OFF` (32×16) | None | TRANSLATION REVIEW REQUIRED | |
| WB-018 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1344, 1402, 1562–1563 (font line 393, 414; gen line 45) | Mode value (`A7R3_WB_EXT_MONITOR`) & HUD header | `监测` | Visible static text | Alpha4 bitmap glyph `WB_G_M_MON` (32×18) | None | TRANSLATION REVIEW REQUIRED | Shared by sidebar and 74×88 HUD pill. |
| WB-019 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1344, 1402, 1559 (font line 416, 437; gen line 46) | Mode value (`A7R3_WB_EXT_KELVIN`) & HUD header | `色温` | Visible static text | Alpha4 bitmap glyph `WB_G_M_KLVN` (32×18) | None | TRANSLATION REVIEW REQUIRED | Shared by sidebar and 74×88 HUD pill. |
| WB-020 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1344, 1402, 1561 (font line 439, 459; gen line 47) | Mode value (`A7R3_WB_EXT_RAW_GAIN`) & HUD header | `增益` | Visible static text | Alpha4 bitmap glyph `WB_G_M_RAW` (32×17) | None | TRANSLATION REVIEW REQUIRED | Shared by sidebar and 74×88 HUD pill. |
| WB-021 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1344, 1402, 1560 (font line 461, 481; gen line 48) | Mode value (`A7R3_WB_EXT_BIAS_ONLY`) & HUD header | `偏置` | Visible static text | Alpha4 bitmap glyph `WB_G_M_BIAS` (32×17) | None | TRANSLATION REVIEW REQUIRED | Shared by sidebar and 74×88 HUD pill. |
| WB-022 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1347, 1405 (font line 483, 503; gen line 51) | Lock value (`A7R3_WBL_OFF`) | `关` | Visible static text | Alpha4 bitmap glyph `WB_G_L_OFF` (18×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-023 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1347, 1405 (font line 505, 526; gen line 52) | Lock value (`A7R3_WBL_S1`) | `半按` | Visible static text | Alpha4 bitmap glyph `WB_G_L_S1` (32×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-024 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1347, 1405 (font line 528, 549; gen line 53) | Lock value (`A7R3_WBL_S2_BURST`) | `连拍` | Visible static text | Alpha4 bitmap glyph `WB_G_L_S2` (32×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-025 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1347, 1405 (font line 551, 571; gen line 54) | Lock value (`A7R3_WBL_REC`) | `录像` | Visible static text | Alpha4 bitmap glyph `WB_G_L_REC` (32×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-026 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1347, 1405, 1563 (font line 573, 594; gen line 55) | Lock value (`A7R3_WBL_MANUAL`) & HUD fallback | `常锁` | Visible static text | Alpha4 bitmap glyph `WB_G_L_ON` (32×18) | None | TRANSLATION REVIEW REQUIRED | Shared by sidebar and 74×88 HUD pill. |
| WB-027 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1350, 1406 (font line 596, 615; gen line 58) | Damping value (`A7R3_WB_DAMP_STOCK`) | `原厂` | Visible static text | Alpha4 bitmap glyph `WB_G_D_STK` (32×16) | None | TRANSLATION REVIEW REQUIRED | Duplicate bitmap of `WB_G_M_OFF`. |
| WB-028 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1350, 1406 (font line 617, 637; gen line 59) | Damping value (`A7R3_WB_DAMP_FAST`) | `快` | Visible static text | Alpha4 bitmap glyph `WB_G_D_FST` (18×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-029 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1350, 1406 (font line 639, 659; gen line 60) | Damping value (`A7R3_WB_DAMP_SLOW`) | `慢` | Visible static text | Alpha4 bitmap glyph `WB_G_D_SLW` (18×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-030 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1350, 1406 (font line 661, 681; gen line 61) | Damping value (`A7R3_WB_DAMP_VERY_SLOW`) | `极慢` | Visible static text | Alpha4 bitmap glyph `WB_G_D_VSL` (32×17) | None | TRANSLATION REVIEW REQUIRED | |
| WB-031 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1350, 1406 (font line 683, 704; gen line 62) | Damping value (`A7R3_WB_DAMP_FREEZE`) | `冻结` | Visible static text | Alpha4 bitmap glyph `WB_G_D_FRZ` (32×18) | None | TRANSLATION REVIEW REQUIRED | |
| WB-032 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1407 (font line 706, 725; gen line 65) | Simple state ON (`WBR_BOX`) | `开` | Visible static text | Alpha4 bitmap glyph `WB_G_ON` (18×16) | None | TRANSLATION REVIEW REQUIRED | |
| WB-033 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1407, 1413, 1419 (font line 727, 747; gen line 66) | Simple state OFF (`WBR_BOX`, `WBR2_WP`, `WBR2_CLAMP`) | `关` | Visible static text | Alpha4 bitmap glyph `WB_G_OFF` (18×17) | None | TRANSLATION REVIEW REQUIRED | Duplicate bitmap of `WB_G_L_OFF`. |
| WB-034 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1419 (font line 749, 767; gen line 67) | Clamp level 1 (`WBR2_CLAMP`) | `中` | Visible static text | Alpha4 bitmap glyph `WB_G_MID` (18×15) | None | TRANSLATION REVIEW REQUIRED | ±50% soft clamp. |
| WB-035 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1419 (font line 769, 788; gen line 68) | Clamp level 2 (`WBR2_CLAMP`) | `强` | Visible static text | Alpha4 bitmap glyph `WB_G_HIGH` (18×16) | None | TRANSLATION REVIEW REQUIRED | ±35% soft clamp. |
| WB-036 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1420 (font line 790, 811; gen line 69) | Sample action value (`WBR2_SAMPLE`) | `执行` | Visible static text | Alpha4 bitmap glyph `WB_G_EXEC` (32×18) | None | TRANSLATION REVIEW REQUIRED | Action button label. |
| WB-037 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1114, 1134 (font line 813, 833; gen line 72) | Sampling box header (idle / holding) | `长按采白` | Visible static text | Alpha4 bitmap glyph `WB_G_BX_HOLD` (52×17) via `wb_draw_glyph_box` | None | TRANSLATION REVIEW REQUIRED | Must fit 80px-wide overlay header! |
| WB-038 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1125 (font line 835, 855; gen line 73) | Sampling box header (dragging) | `拖动移位` | Visible static text | Alpha4 bitmap glyph `WB_G_BX_MOVE` (52×17) | None | TRANSLATION REVIEW REQUIRED | Must fit 80px-wide overlay header! |
| WB-039 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1122 (font line 857, 877; gen line 74) | Sampling box header (sample succeeded) | `采白成功` | Visible static text | Alpha4 bitmap glyph `WB_G_BX_OK` (52×17) | None | TRANSLATION REVIEW REQUIRED | Must fit 80px-wide overlay header! |
| WB-040 | `src/modules/a7r3_wb_ext.c` (`a7r3_wb_font.h`, `tools/gen_wb_font.py`) | 1122 (font line 879, 898; gen line 75) | Sampling box header (sample failed/dark) | `画面过暗` | Visible static text | Alpha4 bitmap glyph `WB_G_BX_DARK` (52×16) | None | TRANSLATION REVIEW REQUIRED | Must fit 80px-wide overlay header! |
| WB-041 | `src/modules/a7r3_wb_ext.c` | 1403, 1404, 1414–1418 | Sidebar dynamic numeric values | `<kelvin>K`, `[+]<tint>`, `"20%"`, `"40%"`, `[+]<warm>%`, `[+]<mid_gm>`, `[+]<cool>%` | Visible dynamic text | Custom proportional 13px alpha4 ASCII glyphs `g_wb_asc_glyphs` (`0123456789+-KRB%/:.`) via `wb_draw_asc_p` | Already numeric/ASCII | Preserve / measure | Note `R`, `B`, `/`, `:`, `.` are in `g_wb_asc_chars` though not all are currently used in panel. |
| WB-042 | `src/modules/a7r3_wb_ext.c` | 1472–1488 | Sidebar footer telemetry line | `<est_k>K  M+<est_t>` / `<est_k>K  G<est_t>` / `<est_k>K  G0` | Visible dynamic text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 1) | Already numeric/ASCII | Preserve / measure | Centered at `y = H - 35`. |
| WB-043 | `src/modules/a7r3_wb_ext.c` | 1588–1615 | HUD pill Row 2 Kelvin value | `<est_k>K` (e.g. `5500K` / `15000K`) | Visible dynamic text | Custom proportional 13px alpha4 ASCII glyphs `g_wb_asc_glyphs` via `a7r3_draw_alpha4_s` | Already numeric/ASCII | Preserve / measure | Centered in 74px-wide HUD pill. |
| WB-044 | `src/modules/a7r3_wb_ext.c` | 1620–1632 | HUD pill Row 3 tint value | `M+<est_t>` / `G<est_t>` / `G0` | Visible dynamic text | 5×7 ASCII via `a7r3_draw_text_ascii_s` (scale 1) | Already numeric/ASCII | Preserve / measure | Centered at `y = 54`. |
| WB-045 | `src/modules/a7r3_wb_ext.c` | 1638 | HUD pill Row 4 micro status | `LOCK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | Centered in 74px pill (`y=71`). |
| WB-046 | `src/modules/a7r3_wb_ext.c` | 1639 | HUD pill Row 4 micro status | `S1 LCK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-047 | `src/modules/a7r3_wb_ext.c` | 1640 | HUD pill Row 4 micro status | `S2 LCK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-048 | `src/modules/a7r3_wb_ext.c` | 1641 | HUD pill Row 4 micro status | `REC LCK` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-049 | `src/modules/a7r3_wb_ext.c` | 1642 | HUD pill Row 4 micro status | `WP 40%` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-050 | `src/modules/a7r3_wb_ext.c` | 1643 | HUD pill Row 4 micro status | `WP 20%` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-051 | `src/modules/a7r3_wb_ext.c` | 1644 | HUD pill Row 4 micro status | `FAST` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-052 | `src/modules/a7r3_wb_ext.c` | 1645 | HUD pill Row 4 micro status | `SLOW` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-053 | `src/modules/a7r3_wb_ext.c` | 1646 | HUD pill Row 4 micro status | `VSLOW` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-054 | `src/modules/a7r3_wb_ext.c` | 1647 | HUD pill Row 4 micro status | `FREEZE` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-055 | `src/modules/a7r3_wb_ext.c` | 1648 | HUD pill Row 4 micro status | `CLAMP` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-056 | `src/modules/a7r3_wb_ext.c` | 1649 | HUD pill Row 4 micro status | `CUSTOM` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-057 | `src/modules/a7r3_wb_ext.c` | 1650 | HUD pill Row 4 micro status | `EXT WB` | Existing English text | 5×7 ASCII (scale 1) | Already English | Preserve / measure | |
| WB-058 | `src/modules/a7r3_wb_ext.c` | 2096 | Toast notification (sample OK) | `WB SAMPLED OK` | Existing English text | `a7r3_fb_toast_show(..., 1100u)` | Already English | Preserve / measure | Shown for 1.1 s after sampling. |
| WB-059 | `src/modules/a7r3_wb_ext.c` | 2096 | Toast notification (too dark) | `WB TOO DARK` | Existing English text | `a7r3_fb_toast_show(..., 1100u)` | Already English | Preserve / measure | Shown when `a7r3_wb_ext_sample_box_apply` returns `-2`. |
| WB-060 | `src/modules/a7r3_wb_ext.c` | 2096 | Toast notification (other error) | `WB SAMPLE ERR` | Existing English text | `a7r3_fb_toast_show(..., 1100u)` | Already English | Preserve / measure | Shown for any non-0, non-(-2) return code. |
| WB-061 | `src/modules/a7r3_wb_ext.c` | 2274 | Toast notification (box enabled) | `WB BOX: HOLD TO SAMPLE` | Existing English text | `a7r3_fb_toast_show(..., 1200u)` | Already English | Preserve / measure | Shown when `a7r3_wb_ext_set_box_overlay(1)` is called. |
| WB-062 | `src/modules/a7r3_wb_ext.c` | 19–21, 767–817, 845–936, 2457–2500 | File paths, KV keys, logs | `/tmp_bt/wb_cmd`, `/tmp_bt/wb_stat.txt`, `A7R3EXT\WB\WB_NNNN.WBP`, `SDK_WB_*` | Internal-only text | File I/O / `a7r3_log_hex` | N/A | Do not translate | Not displayed on screen. |

---

## D. State and Interaction Coverage

### D.1 Display Calibration (`a7r3_display_cal.c`)

- **Main sidebar panel** (168×416, `g_side` left `x=0` or right `x=472`, `y=32`): title + badge + 7 parameter rows (`TEMP`, `TINT`, `SAT`, `HUE`, `RGAIN`, `GGAIN`, `BGAIN`) + footer hint.
- **Preset/status badges**: `ORIG` (when `g_compare_stock != 0`), `CUSTOM`, `STOCK`, `PRESET`.
- **Selected vs unselected row state**: focused row (`g_view_focus`) renders with `COL_ROW_SEL`, amber outline, left accent bar, and `COL_ACCENT` text; unselected rows use `COL_ROW_BG` and `COL_TEXT`.
- **Comparison / original-value state**: toggled by `A7R3_KEY_FN` (`g_compare_stock`). Temporarily applies stock CCM and swaps header badge to `ORIG`.
- **Bipolar slider fill states**: negative (`val < 0`), zero (`val == 0`), positive (`val > 0`) with `-10`..`+10` labels.
- **Controls / exit states**: Up/Down focus, Left/Right adjust (with auto-repeat), `FN` compare toggle, `ENTER` commit & close, `MENU` cancel & restore snapshot, S1/shutter yield (if `g_s1_exit != 0`).
- **Alternate calibration screens**: None exist in `a7r3_display_cal.c` (single sidebar page only).

### D.2 Focus-Bracketing Overlay (`a7r3_focus_bracket_view.c`)

- **Full sidebar** (168×260, `x=0, y=32`): title + 4 rows (`START/STOP`, `SHOTS`, `STEP`, `DIRECTION`) + footer hint.
- **Start / Stop state**: Row 0 toggles between `FBV_GLYPH_START` (`开始`) and `FBV_GLYPH_STOP` (`停止`) based on `a7r3_focus_bracket_is_running()`.
- **Shot count and step settings**: dynamic numeric values (`3..99` and `1..10`) rendered right-aligned with `a7r3_draw_text_ascii_s` scale 2.
- **Direction choices**: `A7R3_FB_DIR_NEAR_FAR` (`近到远`), `A7R3_FB_DIR_FAR_NEAR` (`远到近`), `A7R3_FB_DIR_AROUND` (`围绕焦点`).
- **Active shooting compact counter** (112×52, `x=28, y=32`): displays `<done>/<total>` at scale 3.
- **Completed / final counter**: when `g_auto_compact != 0` and `a7r3_focus_bracket_get_hud_sticky() != 0`, the compact window remains open showing the final `<done>/<total>` until dismissed by a key press (`g_req_close = 1` on any key down) or shortcut long press.
- **Auto-show behavior**: when a sequence starts while closed and `fb.hud` sticky is enabled (and not `g_user_hidden`, and native menu is closed), `open_compact_auto()` opens the compact counter even if started from the native menu.
- **Manually opened / closed behavior**: shortcut long press opens the full sidebar (setting `g_manual_sidebar = 1` if already running so it does not auto-shrink); shortcut long press on any open window closes it and sets `g_user_hidden = 1` if a sequence is running. When opened from Tab 7 menu, `a7r3_menu_exit_sm` transitions to full sidebar.
- **Error / interruption states**: No visual error message or warning banner exists in `a7r3_focus_bracket_view.c`. Opening is silently suppressed if another panel/menu is active, and an open overlay closes if the native menu opens (`a7r3_menu_touch_menu_open()`).

### D.3 Radial Menu (`a7r3_radial_menu.c`)

- **Main ring labels** (216×216, `x=212, y=132`): 8 sectors (`0` top clockwise .. `7` top-left) showing action glyphs (`LUT`, `重曝`, `校色`, `包围`, `波形`, `白平衡`, `4:3`, `B14`, `参考`, `长曝`). Empty slots are hidden on the live ring (`show_empty_lbl == 0`).
- **Center / hub labels**: idle shows `RAD_GLYPH_TITLE` (`快捷`). When a sector is selected (`src != 0 && sel >= 0`), hub shows the selected action glyph, and for toggleable actions (`act_on_state(act) >= 0`), a second line shows `RAD_GLYPH_ON` (`开`) or `RAD_GLYPH_OFF` (`关`).
- **Selected and unselected states**: selected sector uses amber highlight (`COL_SEL`, `COL_SEL_HI`, `COL_SEL_FILL_*`); unselected ready slots use `COL_TEXT`; unavailable slots (`!act_ready(act)`) use dimmed fill `COL_DIS_FILL` and `COL_TEXT_DIM`.
- **Configurator / editor labels** (640×480 full screen): header title (`圆环菜单自定义`), top-right Done button (`完成`), 8 side boxes (`S1`..`S8` + English short tag + Chinese glyph), center ring preview (`show_empty_lbl == 1`, showing `空`), and footer hint bar.
- **Empty slots and unavailable actions**: empty slots display `EMPTY` + `空` in configurator and hub; unavailable actions are dimmed on the ring and skipped when cycling via wheel (`radial_raw_cb`).
- **Dynamic module names**: None exist; all 11 action names are fixed enum cases (`A7R3_RAD_ACT_NONE`..`A7R3_RAD_ACT_LEXP`).
- **Geometry constraint**: ring dimensions, sector label/dot anchors, leader lines, box geometry, and touch/joystick hit-testing **must remain unchanged**.

### D.4 White-Balance Extension (`a7r3_wb_ext.c`)

- **Main sidebar panel** (168×416, `x=0, y=32`, 2 pages × 6 rows):
  - Header: title (`白平衡增强`), live status dot (green when `g_ready && hooks_state == 1 && aim_hits > 0`, amber otherwise), clickable page pill (`1/2` / `2/2`).
  - Page 1: `模式`, `拓展色温` (+ slider), `色调微调` (+ slider), `AWB锁定`, `AWB阻尼`, `采白浮窗`.
  - Page 2: `白点辅助`, `暖光偏置`, `混合G/M`, `冷光偏置`, `防跑飞`, `立即采白`.
  - Footer: estimated Kelvin & G/M line (`<est_k>K  M+<est_t>` / `G<est_t>` / `G0`) + hint (`左右调节 MENU关`).
  - Selected vs unselected row colors, touch left/right stepping, action tap on `WBR_BOX` / `WBR2_SAMPLE`.
- **Live HUD pill** (74×88, `x=562, y=136`): shown automatically when `want_hooks_enabled()` and sidebar is closed. Shows mode/lock glyph, anti-aliased Kelvin value, G/M tint line, and Row 4 micro status (`LOCK`, `S1 LCK`, `S2 LCK`, `REC LCK`, `WP 40%`, `WP 20%`, `FAST`, `SLOW`, `VSLOW`, `FREEZE`, `CLAMP`, `CUSTOM`, `EXT WB`). Tapping the pill opens the full sidebar.
- **Sampling overlay** (80×100 floating box: 19px header + 1px gap + 80×80 reticle):
  - Idle / hold state: `长按采白` (with progress bar while holding `WB_HOLD_START_MS`..`WB_HOLD_FIRE_MS`).
  - Dragging state: `拖动移位` (cyan frame).
  - Success flash (950ms): `采白成功` (green frame).
  - Failure/dark flash (950ms): `画面过暗` (red frame). Note: the box header uses `WB_G_BX_DARK` for any `!g_ovl_flash_ok` failure, whereas the toast distinguishes `-2` (`WB TOO DARK`) vs other errors (`WB SAMPLE ERR`).
- **Toast notifications** (`a7r3_fb_toast_show`): `WB SAMPLED OK`, `WB TOO DARK`, `WB SAMPLE ERR`, `WB BOX: HOLD TO SAMPLE`.
- **Alternate display / compact state**: The HUD pill (74×88) and sampling box (80×100) are the only compact states; there is no separate RGB readout screen rendered on the LCD (RGB/raw gains are only in `/tmp_bt/wb_stat.txt`).

---

## E. Glyph and Font Requirements

### Current Generated Font Assets & Generator Scripts

| Module | Generated Header | Generator Script | Hard-coded Font Paths | Dependencies | License Info in Repo |
| --- | --- | --- | --- | --- | --- |
| Display calibration | `src/modules/a7r3_display_cal_font.h` | `tools/gen_dcal_font.py` | `C:\Windows\Fonts\msyhbd.ttc`, `C:\Windows\Fonts\msyh.ttc` | Python 3, Pillow (`PIL`) | None verified in generator/header |
| Focus-bracketing overlay | `src/modules/a7r3_focus_bracket_font.h` | `tools/gen_fb_view_font.py` | `C:\Windows\Fonts\msyhbd.ttc`, `C:\Windows\Fonts\msyh.ttc` | Python 3, Pillow (`PIL`) | None verified in generator/header |
| Radial menu | `src/modules/a7r3_radial_menu_font.h` | `tools/gen_radial_menu_font.py` | `C:\Windows\Fonts\msyhbd.ttc`, `C:\Windows\Fonts\msyh.ttc` | Python 3, Pillow (`PIL`) | None verified in generator/header |
| White-balance extension | `src/modules/a7r3_wb_font.h` | `tools/gen_wb_font.py` | `C:\Windows\Fonts\msyhbd.ttc`, `C:\Windows\Fonts\msyh.ttc` | Python 3, Pillow (`PIL`) | None verified in generator/header |

**Portability note:** None of the four generator scripts are portable as-is outside Windows with Microsoft YaHei (`msyh.ttc` / `msyhbd.ttc`) installed. No Adobe Source Sans font file or version is currently present or referenced in these four generators (Adobe Source Sans is a project direction only).

### Glyph Repertoire Needed for Active Targets

1. **Static Latin/ASCII text characters (for existing English strings & badges):**
   - Uppercase: `A`–`Z` (specifically used: `A B C D E F G H I K L M N O P R S T U V W X Y` plus full `A–Z` for translated English strings).
   - Lowercase: `a`–`z` (needed once English translations are finalized; currently only `n` in `Fn` in `DC_GLYPH_HINT`).
   - Space: `' '`.
2. **Dynamic characters (numbers & formatted values):**
   - Digits: `0 1 2 3 4 5 6 7 8 9`.
   - Signs/units/separators: `+`, `-`, `%`, `/`, `:`, `.`, `K`, `M`, `G`, `S`.
3. **Symbols and punctuation:**
   - Currently used in visible UI: `/`, `:`, `+`, `-`, `%`, `.` (if needed).
4. **UI icons / custom bitmap glyphs:**
   - Radial menu sector status dot (`radial_draw_dot_to`, procedural circle — no font glyph).
   - WB panel header status dot and sampling reticle crosshair (procedural rects/pixels — no font glyph).
5. **Existing Chinese glyphs to preserve untouched:**
   - `a7r3_display_cal_font.h`: 9 bitmaps (`DC_GLYPH_TITLE`, `DC_GLYPH_TEMP`, `DC_GLYPH_TINT`, `DC_GLYPH_SAT`, `DC_GLYPH_HUE`, `DC_GLYPH_RGAIN`, `DC_GLYPH_GGAIN`, `DC_GLYPH_BGAIN`, `DC_GLYPH_HINT`).
   - `a7r3_focus_bracket_font.h`: 10 bitmaps (`FBV_GLYPH_TITLE`, `FBV_GLYPH_START`, `FBV_GLYPH_STOP`, `FBV_GLYPH_SHOTS`, `FBV_GLYPH_STEP`, `FBV_GLYPH_DIR`, `FBV_GLYPH_NEAR2FAR`, `FBV_GLYPH_FAR2NEAR`, `FBV_GLYPH_AROUND`, `FBV_GLYPH_HINT`).
   - `a7r3_radial_menu_font.h`: 17 bitmaps (`RAD_GLYPH_NONE`, `LUT`, `DEXP`, `CAL`, `FB`, `WAVE`, `WB`, `A43`, `B14`, `MASK`, `LEXP`, `TITLE`, `ON`, `OFF`, `CFG_TITLE`, `CFG_DONE`, `CFG_HINT`).
   - `a7r3_wb_font.h`: 40 word/phrase bitmaps (`WB_G_*`) + 19 ASCII 13px bitmaps (`g_wb_asc_glyphs`).

---

## F. Shared Renderer Implications

Based directly on `src/core/a7r3_draw.c` and the four target modules:

1. **Framebuffer pixel format**: 16-bit `RGBA4444` (`uint16_t`), packed as `(r << 12) | (g << 8) | (b << 4) | a`.
2. **Existing alpha blending (`a7r3_draw_alpha4_s`, `src/core/a7r3_draw.c:110-144`)**:
   - Reads **unpacked** 1-byte-per-pixel arrays (`alpha4[y * w + x] & 0xfu`), NOT nibble-packed 2-pixels-per-byte data.
   - Outputs opaque alpha (`0x000fu`) for blended pixels (`(fr * a + br * (15-a) + 7) / 15`). Note: this assumes an opaque backing buffer; rendering onto a transparent buffer (like the 216×216 radial ring or 80×100 WB sampling box) will overwrite background alpha with `0xf` on glyph pixels, which is acceptable on solid backgrounds (`COL_HUB`, `hdr_bg`) but is an important constraint if glyphs ever cross transparent regions.
   - Performs per-pixel bounds clipping against `(0, 0, cw, ch)` using `stride`.
3. **Existing ASCII text renderer (`a7r3_draw_text_ascii_s`, `src/core/a7r3_draw.c:252-277`)**:
   - Fixed-width 5×7 monochrome bitmap font (`g_font5x7[95][5]`), printable ASCII `0x20..0x7E` only.
   - Any byte `< 0x20` or `> 0x7E` is silently replaced with `'?'` (no UTF-8 decoding).
   - Fixed advance `6 * scale`, no baseline offset, no bearings, no kerning, no clipping-free measurement helper.
4. **Module-specific width/measurement patterns**:
   - `a7r3_display_cal.c` computes `px_w = len * 6 * scale - scale` (lines 495–496).
   - `a7r3_focus_bracket_view.c` computes `n * 12` (scale 2) and `n * (6 * scale)` (scale 3) (lines 170, 181, 237).
   - `a7r3_radial_menu.c` uses `radial_draw_glyph_to` centered at `(cx - w/2, cy - h/2)` for bitmaps and fixed left-aligned `a7r3_draw_text_ascii_s` for `S1..S8` and `act_tag`.
   - `a7r3_wb_ext.c` already implements its own ad-hoc proportional ASCII renderer (`wb_asc_find`, `wb_asc_width`, `wb_draw_asc_p`, lines 1192–1236) with hardcoded `1px` inter-glyph gap and `4px` space width, plus a duplicated inline loop in `wb_hud_render()` (lines 1592–1615).
5. **Variable-width, bearings, baseline alignment**:
   - Current crop-to-alpha-bbox generation (`img.crop(alpha_bbox)`) discards baseline and vertical bearing metadata. A shared Latin renderer using Adobe Source Sans must supply per-glyph `advance`, `bearing_x`/`bearing_y` (or top offset), and a common `ascent`/`line_height` so mixed-height words (e.g. `g`, `y`, `t`, `K`, `0`) align cleanly on one baseline.
6. **Packed 4-bit alpha asset requirements**:
   - Existing `a7r3_draw_alpha4_s` expects 1 byte per pixel (`uint8_t`). If the future shared Latin renderer uses nibble-packed 4-bit alpha to save RAM/rodata, it needs either a separate unpack/blit helper or a new blit function so existing Chinese bitmap callers remain untouched.
7. **Offscreen staging & clipping**:
   - Every target renders into a static offscreen `uint16_t` buffer (`g_stage`, `g_img`, `g_cfg_img`, `g_panel_img`, `g_hud_img`, `g_wb_img`) with zero heap allocation, then presents via `a7r3_fb_panel_set`, `a7r3_fb_wb_hud_set`, `a7r3_fb_wb_box_set`, or `a7r3_fb_pack_frame` + `a7r3_fb_present_full`.
8. **Compatibility with existing Chinese rendering**:
   - All four modules can keep their existing `*_font.h` Chinese bitmaps and `a7r3_draw_alpha4_s` calls completely untouched when the runtime language is Chinese.
9. **Unresolved design decisions**:
   - Whether to pack 4-bit alpha (2 px/byte) or keep 1 byte/px.
   - Whether to target strict ASCII-only strings or full UTF-8 decoding (for symbols like `°`, `±`, `→`).
   - Exact pixel sizes and weights for Adobe Source Sans (e.g. title, row label, HUD pill, 80px WB box header, 216×216 radial sectors).

---

## G. Regression and Acceptance Checklist

### Host-Side Checks (Not Run in This Audit)

- [ ] Verify all Latin characters used in finalized English translations and dynamic formatters exist in the shared font table (zero missing/`?` substituted glyphs).
- [ ] Verify text measurement helper reports exact widths that fit within every container budget:
  - Display cal: 168px header (title + right badge), 148px row (label + scale-2 value), 168px footer hint.
  - Focus bracket view: 168px header, 152px row (label + right value), 168px footer hint, 112×52 compact counter (`99/99`).
  - Radial menu: 216×216 sector labels & hub (`act` + `ON`/`OFF`), 640×480 configurator header, 74×28 `DONE` button, 152×54 boxes, 640px footer hint.
  - WB ext: 168px header (title + dot + `1/2` pill), 152px rows (P1 & P2), 168px footer telemetry + hint, 74×88 HUD pill, 80×19 sampling box header.
- [ ] Confirm no heap allocations, blocking calls, or unsafe shared mutable state are introduced in the shared renderer.
- [ ] Confirm existing Chinese bitmap headers (`*_font.h`) are unmodified when rendering in Chinese locale.

### Build Checks (Not Run in This Audit)

- [ ] ARMv7 compilation succeeds across repository build profiles with no new warnings or unexpected `.bss` growth.
- [ ] Radial menu geometry constants (`RAD_W`, `RAD_H`, `RAD_X`, `RAD_Y`, `k_slot_lbl_*`, `k_slot_dot_y`, `CFG_*`) and hit-testing functions remain byte-for-byte unchanged.
- [ ] Live LUT view (`a7r3_lut_view.c`) compiles cleanly and its existing localization is unaffected by shared renderer additions.

### Physical Camera Validation (Not Run in This Audit)

- [ ] Display calibration: main panel (left/right side), `ORIG` compare toggle, `CUSTOM`/`STOCK`/`PRESET` badges, all 7 sliders at `-10`, `0`, `+10`, footer hint.
- [ ] Focus-bracketing overlay: full sidebar (`START`/`STOP`, `SHOTS`, `STEP`, all 3 directions), auto-shown compact counter while running, sticky final count after completion, manual open/close while running.
- [ ] Radial menu: live 216×216 ring (idle hub, selected hub with `ON`/`OFF`, unavailable dimmed slot, empty slot), 640×480 configurator (all 8 boxes, tap hit areas, `Done` button, footer hint).
- [ ] White-balance extension: sidebar page 1 & 2, header status dot & page toggle pill, live 74×88 HUD pill (all 13 Row 4 status labels + Kelvin/tint), 80×100 sampling box (hold/drag/OK/dark states), all 4 toast messages.
- [ ] Chinese locale regression check across all 4 modules plus Live LUT view.

---

## H. Open Questions and Resolution Status (Updated `2026-12-29`)

1. **Missing `feat/english-localization` (`14108e6`) files — RESOLVED:** `src/modules/a7r3_lut_view_font_en.h` was preserved byte-exact (dormant/unwired). All 5 OSD module families (including `a7r3_lut_view.c` runtime EN/ZH switching) now use the shared Latin4 renderer/atlas (`a7r3_draw_latin4.{c,h}` + `a7r3_latin4_font.h`). `a7r3_ui_locale.h` and `a7r3_display_cal_font_en.h` were intentionally not ported.
2. **PR #17 URL vs local Git metadata — RESOLVED:** Verified via `gh pr view 17` that upstream PR #17 HEAD matches `14108e6af05f4d2362d2b538cb6fdc114e3b24c3` (see `docs/PHASE3_BRANCH_RECONCILIATION.md` Section 4).
3. **Final English wording review — RESOLVED:** Provisionally approved `2026-12-28`, implemented across all 5 OSD families, and polished in commits `05d4b01` (11 strings) and `6e8bfb0` (`MSG_T7_288` -> `Double Exposure`).
4. **Radial menu stale comments — NOTED (non-blocking):** `a7r3_radial_menu.c` comments mention `176x176`, whereas compiled `RAD_W`/`RAD_H` remain `216x216`. Geometry was preserved unchanged.
5. **WB sampling box failure header wording — RESOLVED:** `a7r3_wb_ext.c` now distinguishes `-2` (too dark) from general sampling errors via `g_ovl_flash_rc` / `MSG_WB_BX_ERR`.
6. **Shared renderer font asset source & licensing — RESOLVED:** Adobe Source Sans Pro (`Regular`, `Semibold`, `Bold`; SHA-256 recorded in `src/core/a7r3_latin4_font.h` and `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` Section 8), licensed under **SIL Open Font License 1.1 (OFL-1.1)** with attribution recorded in `CREDITS.md`. Source `.otf` files remain untracked and are not redistributed in the repository.
7. **Font encoding/packing format — RESOLVED:** Row-major nibble-packed 4-bit alpha (2 px/byte, high nibble first) with UTF-8 decoder covering `U+0020`–`U+007E` + `U+00B1` (`96` glyphs).
