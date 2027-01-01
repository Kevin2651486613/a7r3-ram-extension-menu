# Phase 3 Branch Reconciliation Report

## 1. Audit Metadata

| Field | Value |
| --- | --- |
| Audit Date | `2026-12-28` (updated `2026-12-29` for `main` integration transition) |
| Repository | `HumamKhelili/a7r3-ram-extension-menu` |
| Upstream Remote | `https://github.com/Kevin2651486613/a7r3-ram-extension-menu.git` (`no_push`) |
| Origin Remote | `https://github.com/HumamKhelili/a7r3-ram-extension-menu.git` |
| Starting Branch | `docs/i18n-phase3-roadmap-v34` |
| Starting HEAD SHA | `a2f32b470acf3fa07e403ebf65b6feb68b39d238` (`docs: record Phase 2 acceptance and Phase 3 handoff`) |
| Working Tree at Start | Clean except untracked `docs/PHASE3_TRANSLATION_INVENTORY.md` (preserved and later updated) |
| Remote Fetch Executed | `git fetch --all --tags` (no pruning; `origin/docs/phase2-acceptance-phase3-handoff` updated `5c92b81..9bb2736`) |
| Resulting Branch | `integration/phase3-localization-baseline` (committed and pushed to `origin/integration/phase3-localization-baseline`) |
| Resulting HEAD SHA | `b70fc9a` (builds on `a2f32b4` via `14d1aa4`, `b5604b9`, `05d4b01`, `6e8bfb0`, `3d47aa7`, `b70fc9a`; `docs/i18n-phase3-roadmap-v34` untouched at `a2f32b4`) |

## 2. Branch and Tag Inventory (Post-Fetch)

### Local Branches

| Branch | SHA | Upstream / Tracking | Subject |
| --- | --- | --- | --- |
| `docs/i18n-phase3-roadmap-v34` | `a2f32b4` | `origin/docs/i18n-phase3-roadmap-v34` (in sync) | `docs: record Phase 2 acceptance and Phase 3 handoff` |
| `integration/phase3-localization-baseline` | `b70fc9a` | `origin/integration/phase3-localization-baseline` (in sync) | `docs(i18n): record Phase 3 milestone dispositions, OFL-1.1 license, and reconcile docs` |
| `docs/phase2-acceptance-phase3-handoff` | `5c92b81` | `origin/docs/phase2-acceptance-phase3-handoff` (behind 1; remote at `9bb2736`) | `docs: consolidate Phase 2 acceptance and Phase 3 handoff` |
| `feat/english-localization` | `14108e6` | `origin/feat/english-localization` (in sync) | `i18n(tab7,video): restore full EN labels, shorten overlapping strings, update validation doc` |
| `feat/runtime-i18n-planning` | `64902c8` | (none) | `docs(readme): add USB RAW burst offload feature and tool links` |
| `fix/ci-compile-modules-relative-out-dir` | `063e703` | `origin/fix/ci-compile-modules-relative-out-dir` (behind 1; remote at `61d4d99`) | `docs: clarify ARMv7 diagnostics output path behavior` |
| `main` | `a155242` | `origin/main` (in sync) | `docs: consolidate Phase 2 acceptance and Phase 3 handoff (#4)` |

### Key Remote-Tracking Branches

| Remote Branch | SHA | Notes |
| --- | --- | --- |
| `origin/main` | `a155242` | **Fork `main` is on the pre-v3.3 line** (`2d85a96` + merge `3af752f` of `feat/english-localization` + docs PR #4). Does **not** contain v3.4, runtime i18n, focus-bracket overlay, radial menu, or WB ext. |
| `origin/docs/phase2-acceptance-phase3-handoff` | `9bb2736` | Advanced from `5c92b81` during fetch (`docs: correct integration branch in handoff`); based on `40bd979` -> `3af752f` (old fork `main` line). |
| `origin/docs/i18n-phase3-roadmap-v34` | `a2f32b4` | Exact match with local `docs/i18n-phase3-roadmap-v34`. Active v3.4 Phase 2/3 line. |
| `origin/docs/phase2-physical-validation` | `c5a27a4` | Based on `feat/i18n-runtime-v34` line; superseded by `a2f32b4`. |
| `origin/feat/i18n-runtime-v34` | `c5b2e52` | Ancestor of `docs/i18n-phase3-roadmap-v34` (Phase 1 + Phase 2 runtime i18n). |
| `origin/docs/i18n-mobile-plan-v34` | `5a315ae` | Ancestor of `feat/i18n-runtime-v34` (Phase 0 planning). |
| `origin/feat/english-localization` | `14108e6` | Exact PR #17 head commit. |
| `origin/feat/native-tab7-a1` | `4bbe66b` | Merge base of `docs/i18n-phase3-roadmap-v34` and `feat/english-localization`. |
| `origin/fix/ci-compile-modules-relative-out-dir` | `61d4d99` | Separate CI docs/fix branch off `2464047` (fix `537f023` already on `docs/i18n-phase3-roadmap-v34`). |
| `origin/upstream-v34-base` / `upstream/main` | `9db0218` | Upstream `main` (PR #22 LIRO exposure-sim merged). |
| `upstream/feat/native-tab7-a1` | `64902c8` | Matches tag `v3.4`. |

### Relevant Tags

- `source-14108e6` — `"Exact source for demo_native_tab7_ram_en.so"` (points to `14108e6`).
- `v3.4` — `64902c8` (USB 3.0 PC Remote cRAW offload, aspect43 fix, `wb_ext`, menu/config updates).
- `v3.3` — double exposure, radial menu redesign, manifest-driven decoupled builds.

## 3. Branch Ancestry and Divergence Findings

```mermaid
flowchart TD
    B4bbe66b["4bbe66b (origin/feat/native-tab7-a1)<br/>merge-base with PR #17"]
    B2d85a96["2d85a96 (pre-v3.3 mobile fix #18)"]
    B14108e6["14108e6 (feat/english-localization,<br/>tag source-14108e6, upstream PR #17 HEAD)"]
    B3af75f["3af752f (merge PR #17 into fork main)"]
    B40bd979["40bd979 (Phase 2 physical validation docs)"]
    Bmain["a155242 (origin/main)<br/>docs PR #4 — NO v3.4 code!"]
    B9bb2736["9bb2736 (origin/docs/phase2-acceptance-phase3-handoff)"]
    B24aa9a2["24aa9a2 (adds radial menu & focus_bracket_view)"]
    B1709ae7["1709ae7 (PR #22 LIRO exposure-sim)"]
    B9db0218["9db0218 (upstream/main)"]
    B64902c8["64902c8 (tag v3.4, upstream/feat/native-tab7-a1)"]
    Bc5b2e52["c5b2e52 (origin/feat/i18n-runtime-v34)"]
    Ba2f32b4["a2f32b4 (docs/i18n-phase3-roadmap-v34)<br/>integration/phase3-localization-baseline"]

    B4bbe66b --> B14108e6
    B4bbe66b --> B2d85a96
    B2d85a96 --> B3af75f
    B14108e6 --> B3af75f
    B3af75f --> B40bd979
    B40bd979 --> Bmain
    B40bd979 --> B9bb2736

    B4bbe66b --> B24aa9a2
    B24aa9a2 --> B64902c8
    B1709ae7 --> B9db0218
    B1709ae7 --> B64902c8
    B64902c8 --> Bc5b2e52
    Bc5b2e52 --> Ba2f32b4
```

Key merge bases verified with `git merge-base`:

- `docs/i18n-phase3-roadmap-v34` vs `feat/english-localization`: `4bbe66beaac543e783c87aacf88e059051230183`.
- `docs/i18n-phase3-roadmap-v34` vs `origin/main`: `2d85a969e4d80c29781187048cee7b89c67b9c18`.
- `docs/i18n-phase3-roadmap-v34` vs `origin/docs/phase2-acceptance-phase3-handoff`: `2d85a969e4d80c29781187048cee7b89c67b9c18`.
- `docs/i18n-phase3-roadmap-v34` vs `origin/feat/i18n-runtime-v34`: `c5b2e5267ab9394456590e1b708c5375fc96be91`.
- `docs/i18n-phase3-roadmap-v34` vs `upstream/main`: `1709ae76035cebea768e862f8745dee37fcf5da5`.

**Critical finding:** `feat/english-localization` (`14108e6`) was merged into fork `origin/main` via `3af752f`, **not** into `v3.4` (`64902c8`) or `docs/i18n-phase3-roadmap-v34` (`a2f32b4`). Conversely, `origin/main` (`a155242`) is missing all v3.3/v3.4 features and runtime i18n code (166 files differ between `origin/main` and `docs/i18n-phase3-roadmap-v34`). Merging `origin/main` or `feat/english-localization` wholesale into Phase 3 would be unsafe and would reintroduce the obsolete compile-time `A7R3_LOCALE_EN` architecture.

## 4. Upstream PR #17 Verification (via GitHub CLI)

Verified directly against `Kevin2651486613/a7r3-ram-extension-menu` using `gh pr view 17`:

| Field | Value |
| --- | --- |
| PR Number & URL | `#17` — https://github.com/Kevin2651486613/a7r3-ram-extension-menu/pull/17 |
| Title | `Feat/english localization` |
| State | `OPEN` (not merged upstream; `mergedAt: null`, `mergeCommit: null`) |
| Base | `Kevin2651486613/a7r3-ram-extension-menu:main` (`1e1b18d3556dff0d730a133c505e3ec34f4ec63d`) |
| Head | `HumamKhelili/a7r3-ram-extension-menu:feat/english-localization` (`isCrossRepository: true`) |
| Exact Head SHA | `14108e6af05f4d2362d2b538cb6fdc114e3b24c3` |
| Matches Local `feat/english-localization`? | **YES — exact SHA match.** No commits exist after `14108e6` on PR #17. |
| Commits (3) | `734952be3b8f430cbd37919b0f3ef44e0b59f861`, `a8ba7c801e09ffe96fe5d5e1e9873f90f699bcdf`, `14108e6af05f4d2362d2b538cb6fdc114e3b24c3` |
| Changed Files | Exact same 13 files as `git diff --stat 4bbe66b..14108e6` |

## 5. File-by-File Integration Matrix (`14108e6` vs `a2f32b4`)

| File | Old branch version (`14108e6`) | Phase 3 version (`a2f32b4`) | Difference | Required? | Recommended action |
| --- | --- | --- | --- | --- | --- |
| `src/modules/a7r3_ui_locale.h` | Compile-time `A7R3_LOCALE_EN` / `A7R3_UI_TEXT(zh, en)` macro | Absent; replaced by runtime `src/core/a7r3_i18n.h` (`a7r3_tr`, `a7r3_i18n_get_lang`) | Conflicting compile-time vs runtime locale selection | No | **PRESERVE AS REFERENCE** (do not introduce a second locale mechanism) |
| `src/modules/a7r3_lut_view_font_en.h` | Unpacked alpha4 EN bitmaps (`struct lv_glyph`, 11 glyphs, 43,688 bytes) | Absent | Existing Live LUT view English asset; identical `struct lv_glyph` layout to `a7r3_lut_view_font.h` | Yes (regression preservation) | **PORT** (copied byte-exact to integration branch; **not** wired into `a7r3_lut_view.c` yet to avoid compile-time macro conflict or symbol collision with `a7r3_lut_view_font.h`) |
| `src/modules/a7r3_display_cal_font_en.h` | Unpacked alpha4 EN bitmaps (`struct dc_glyph`, 9 glyphs) | Absent | Same `struct dc_glyph` symbol names as `a7r3_display_cal_font.h`; Display Cal now uses shared Latin4 renderer | No (superseded by shared Latin4 atlas) | **DEFER / PRESERVE AS REFERENCE** (remains preserved on `feat/english-localization` / `source-14108e6`) |
| `src/modules/a7r3_display_cal.c` | Adds `#include "a7r3_ui_locale.h"` + `#if A7R3_LOCALE_EN` | Adds `a7r3_fb_panel_is_active()` guards (lines 670, 706, 1087) | Phase 3 is newer; old branch uses conflicting compile-time `#if` | No | **KEEP** |
| `src/modules/a7r3_lut_view.c` | Adds `#include "a7r3_ui_locale.h"` + `#if A7R3_LOCALE_EN` | Adds `a7r3_fb_panel_is_active()` guards (lines 521, 826, 937) | Phase 3 is newer; now uses runtime EN/ZH switching via shared Latin4 atlas | No | **KEEP** (migrated to shared Latin4 renderer) |
| `src/modules/a7r3_lut.c` | Wraps strings in `A7R3_UI_TEXT(...)` | Migrated to runtime `a7r3_i18n.h` / `a7r3_tr(...)` | Runtime i18n supersedes compile-time macro | No | **KEEP** |
| `src/modules/a7r3_native_tab7.c` | Wraps pre-v3.3 Tab 7 strings in `A7R3_UI_TEXT(...)` | v3.4 flattened pages, radial editor, `wb_ext`, `ptp_raw`, `double_exp`, runtime `a7r3_tr(...)` | Phase 3 is far newer and already localized via runtime i18n | No | **KEEP** |
| `src/modules/a7r3_shutter_sfx.c` | Wraps 2 strings in `A7R3_UI_TEXT(...)` | Migrated to runtime `a7r3_i18n.h` / `a7r3_tr(...)` | Runtime i18n supersedes compile-time macro | No | **KEEP** |
| `src/modules/a7r3_video_mod.c` | Wraps labels/descriptions in `A7R3_UI_TEXT(...)` | Migrated to runtime `a7r3_i18n.h` / `a7r3_tr(...)` | Runtime i18n supersedes compile-time macro | No | **KEEP** |
| `tools/build_addon.py` | Adds `--locale zh\|en`, `-DA7R3_LOCALE_EN=1`, `_en.so` output | Single-binary runtime i18n + manifest-driven feature profiles | Obsolete compile-time locale flag | No | **EXCLUDE** |
| `tools/gen_dcal_font.py` | Adds `--locale zh\|en` with hardcoded Windows `msyh.ttc` / `msyhbd.ttc` | Chinese-only Windows `msyh.ttc` generator | Non-portable; superseded by `tools/gen_latin4_atlas.py` | No | **PRESERVE AS REFERENCE** |
| `tools/gen_lut_view_font.py` | Adds `--locale zh\|en` with hardcoded Windows `msyh.ttc` / `msyhbd.ttc` | Chinese-only Windows `msyh.ttc` generator | Non-portable; preserved on `source-14108e6` for reference | No | **PRESERVE AS REFERENCE** |
| `docs/HARDWARE_VALIDATION_EN.md` | Hardware validation log for compile-time `demo_native_tab7_ram_en.so` | Absent (Phase 2 uses `docs/i18n_phase2_physical_validation_2026-12-27.md`) | Historical validation for a different build artifact | No | **PRESERVE AS REFERENCE** |

## 6. Changes Actually Ported

- **`src/modules/a7r3_lut_view_font_en.h`** — copied byte-exact from `14108e6:src/modules/a7r3_lut_view_font_en.h` (43,688 bytes, Git blob hash `53611a7dfda63d69c4b67b812a26220de41ac9ab`). Not yet included by any `.c` file; build scripts do not glob headers.
- **Documentation updates:**
  - Created `docs/PHASE3_BRANCH_RECONCILIATION.md` (this report).
  - Updated `CURRENT_HANDOFF.md` with the current branch/reconciliation state while preserving Phase 2 acceptance decisions and validation history.
- `docs/PHASE3_TRANSLATION_INVENTORY.md` was preserved untouched (no factual corrections required; PR #17 mapping is recorded here).

## 7. Deliberately Not Ported and Why

- `src/modules/a7r3_ui_locale.h` and `tools/build_addon.py` `--locale` flag — would introduce a conflicting second (compile-time) locale mechanism alongside `src/core/a7r3_i18n.h`.
- `src/modules/a7r3_display_cal_font_en.h` — collides with `struct dc_glyph` / `DC_GLYPH_*` in `a7r3_display_cal_font.h`; Display Calibration has been migrated onto the shared Adobe Source Sans Pro Latin4 renderer (`a7r3_draw_latin4.{c,h}` + `a7r3_latin4_font.h`).
- `a7r3_display_cal.c`, `a7r3_lut_view.c`, `a7r3_lut.c`, `a7r3_native_tab7.c`, `a7r3_shutter_sfx.c`, `a7r3_video_mod.c` — Phase 3 versions are strictly newer and must not be overwritten.
- `tools/gen_dcal_font.py` and `tools/gen_lut_view_font.py` `--locale` changes — rely on Windows-only Microsoft YaHei fonts and are superseded by `tools/gen_latin4_atlas.py`.
- `docs/HARDWARE_VALIDATION_EN.md` — historical evidence for `demo_native_tab7_ram_en.so`; kept on `source-14108e6` to avoid confusion with Phase 2/3 runtime validation logs.

## 8. Conflicts and Resolution Status (Updated `2026-12-29`)

1. **Fork `origin/main` divergence (active transition target):** `origin/main` (`a155242`) sits on the pre-v3.3 line while this branch (`integration/phase3-localization-baseline`, `b70fc9a`) contains the full v3.4 base + Phase 1/2 runtime i18n + Phase 3 Latin4 localization. Do **not** blindly merge `origin/main` into this branch; transition `main` onto this v3.4-based development line via `git merge -s ours origin/main` so `main` receives the exact `integration/phase3-localization-baseline` tree without reintroducing obsolete pre-v3.3 / `A7R3_LOCALE_EN` code.
2. **Live LUT view runtime wiring — RESOLVED:** `src/modules/a7r3_lut_view.c` now switches dynamically at runtime via the shared Latin4 renderer/atlas (`a7r3_draw_latin4.{c,h}` + `a7r3_latin4_font.h`), preserving dynamic LUT-name sanitization. `src/modules/a7r3_lut_view_font_en.h` remains dormant/unwired in the repo for reference only.
3. **Display calibration architecture — RESOLVED:** `src/modules/a7r3_display_cal.c` migrated directly onto the shared Adobe Source Sans Pro Latin4 renderer; `a7r3_display_cal_font_en.h` was not ported.
4. **Shared Latin renderer font/encoding decisions — RESOLVED:** Adobe Source Sans Pro (`Regular`, `Semibold`, `Bold`, FreeType `2.13.3`, mode `ss2`) under **SIL Open Font License 1.1** (recorded in `CREDITS.md` and `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` Section 8). Nibble-packed 4-bit alpha (2 px/byte, high nibble first) with UTF-8 decoding covering `U+0020`–`U+007E` + `U+00B1` (`96` glyphs, `16,363 B` estimated `.rodata`).
5. **Focus-bracket overlay, radial menu, and WB ext — RESOLVED:** All three modules migrated onto the shared Latin4 renderer/atlas with English terminology polished (`05d4b01`, `6e8bfb0`). `WB_G_BX_DARK` vs `WB SAMPLE ERR` is also distinguished via `g_ovl_flash_rc` / `MSG_WB_BX_ERR`.

## 9. Validation Commands and Actual Results

### Initial Reconciliation Audit (`2026-12-28`)

| Category | Command / Check | Result |
| --- | --- | --- |
| Source inspection | `git diff --check` | **Passed** (exit 0, no whitespace/conflict issues) |
| Source inspection | `git hash-object src/modules/a7r3_lut_view_font_en.h` vs `git rev-parse 14108e6:src/modules/a7r3_lut_view_font_en.h` | **Passed** — exact match `53611a7dfda63d69c4b67b812a26220de41ac9ab` |
| Source inspection | `git grep -n "A7R3_LOCALE_EN\|a7r3_ui_locale\|A7R3_UI_TEXT" -- src/ tools/` | **Passed** — zero matches (no conflicting locale mechanism) |
| Host-side tests | `python -m unittest discover -s tests -v` | **Passed** — 19/19 tests OK in 0.089s (`test_ci_compile_modules.py`, `test_feature_profiles.py`, `test_gen_i18n.py`) |

### Subsequent Phase 3 Implementation & Audit (`2026-12-29`)

| Category | Command / Check | Result |
| --- | --- | --- |
| Generators | `python tools/gen_i18n.py --check` & `python tools/gen_latin4_atlas.py --check` | **Passed** |
| Host C tests | `tests/test_i18n.c` & `tests/test_draw_latin4.c` (`clang.exe -std=c11 -Wall -Wextra -Werror`) | **Passed** (`653` checks) |
| ARMv7 builds | All 4 buildable flavors (`full_no_ptp_raw`, `photo_no_ptp_raw`, `video`, `lite`) | **Passed** — rebuilt `2026-12-29 14:43–14:45` |
| ELF regression audit | `llvm-readelf` / `llvm-size` vs. Phase 2 baselines (`build/i18n_phase2/`) | **Passed** — see `docs/i18n_phase3_physical_validation_2026-12-29.md` Section 7 |
| Physical camera | ILCE-7RM3 (`37113_08.2019110603`), `full_no_ptp_raw` | **Inspected** — EN accepted; persistent WB card accepted for now; WB+waveform stutter recorded as known resource trade-off; missing Chinese glyphs on this camera recorded as firmware font limitation (not a renderer defect) |

## 10. Resulting Branch State & Integration Readiness (`2026-12-29`)

- Original branch `docs/i18n-phase3-roadmap-v34` remains untouched at `a2f32b470acf3fa07e403ebf65b6feb68b39d238`.
- `integration/phase3-localization-baseline` is committed and pushed to `origin/integration/phase3-localization-baseline` (`b70fc9a` before the `main` integration merge).
- All stale Phase 3 planning assessments (`uncommitted`, `renderer not yet designed`, `C host tests not run`, `ARMv7 build not run`, `ELF audit pending`) are cleared.
- Temporary `tools/i18n/SourceSansPro-*.otf` files remain **untracked** and must **not** be committed (delete after local atlas regeneration is no longer needed).
- **Next step:** Integrate `integration/phase3-localization-baseline` onto `main` so `main` tracks the current v3.4-based runtime i18n + Phase 3 development line (do **not** merge obsolete pre-v3.3 `origin/main` code into this branch).
