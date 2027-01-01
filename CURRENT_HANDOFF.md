# Current Project Handoff

**Date:** 2026-12-30
**Repository:** HumamKhelili/a7r3-ram-extension-menu
**Branch:** `i18n-phase-4` (synced with `upstream/main` at `eac81a5`, incl. `v3.6.2` / PR #37 RAW overrides; `main` remains at `2cb102a`)
**Last verified commit:** `2c47a5f` (`feat(version,i18n): apply eac81a5 loader version row and record Phase 4 physical validation`)

## Current Git State

Active branch: `i18n-phase-4` (Phase 4 v3.6.0–v3.6.2 localization + upstream sync branch, physically validated on ILCE-7RM3 v3.10).

Recent commits on this branch:
- `d564f89` — `Merge tag 'v3.6.2' into i18n-phase-4` (incl. PR #37 RAW overrides, PR #36, `91da6e2`)
- `d524457` — `docs(i18n): update journal with v3.6.2 merge status`
- `6012a56` — `style(i18n): trim RAW bypass safety error guide string to fit 64-byte OSD limit`
- `2c47a5f` — `feat(version,i18n): apply eac81a5 loader version row and record Phase 4 physical validation`
- `162babe` — `feat(i18n): complete Phase 4 v3.6.0 camera localization (Batches 4.2-4.5)`

Latest rebuilt & physically validated Phase 4 payloads (`2026-12-30 16:08–16:12`, excluding `ptp_raw`):
- `full_no_ptp_raw`: `1,089,820 B` (`376C4560E526AE4FE474EEE7E93A8817C31B18240F78FA7C93D3D1C334EC2734`) — **physically validated on ILCE-7RM3 v3.10: all OK**
- `photo_no_ptp_raw`: `969,324 B` (`5AC66B79F1CD9D6E6FE01998B335C51175083A82476341BC87E4B7BC7648F1E5`)
- `video`: `755,508 B` (`7112EA1055CF49A5B7E75E6BAE1A6347FC5583EEBC7978A73406116198209F7B`)
- `lite`: `674,992 B` (`732E2E97E800453761467423BEBB5105B921B28CDD30F71D8048ED571E10380B`)

Historical post-Gyroflow v2.0 (`0586279`) builds (`2026-12-29 17:24–17:28`, excluding `ptp_raw`):
- `full_no_ptp_raw`: `950,848 B` (`C9AF667635D1A85C4559665A5B1F09E73B78A37C9CEA1ACD8FBCBAA4D05AA3E9`)
- `photo_no_ptp_raw`: `864,212 B` (`04CAF059341E9CF84C5306ECBDE4256C193800D2409EF77275A4B7DFC6999064`)
- `video`: `689,612 B` (`A32A459E277CD82F54AAE1C8F97131F4F75F468C8FBBF0CB71FA0EF13F8BAD18`)
- `lite`: `598,116 B` (`3FE30C825B945D4CA837F3E0069A14437FBE55421E9D3EAB5FB66470DE03C78C`)

Base commit (`docs/i18n-phase3-roadmap-v34`, untouched):
`a2f32b470acf3fa07e403ebf65b6feb68b39d238` (`docs: record Phase 2 acceptance and Phase 3 handoff`)

Committed Phase 3 commits promoted to `main`:
- `14d1aa4` — `feat(i18n): implement Phase 3 Latin4 renderer, OSD migrations, and smoke-test record`
- `b5604b9` — `docs(i18n): remove false missing language switch note from Phase 3 validation`
- `05d4b01` — `feat(i18n): move language switch to Tab 7 Page 3 and polish 11 EN strings`
- `6e8bfb0` — `chore(i18n): expand MSG_T7_288 to Double Exposure`
- `3d47aa7` — `docs(i18n): record Phase 3 ELF regression audit and update handoff`
- `b70fc9a` — `docs(i18n): record Phase 3 milestone dispositions, OFL-1.1 license, and reconcile docs`
- `ce84c8d` — `docs(i18n): finalize handoff SHA, clear stale Section 7 wording, update rebuilt hashes`
- `ee39cc1` — `merge: promote v3.4 runtime i18n and Phase 3 localization baseline to main`

Tracked Phase 3 components:
- **Shared Latin4 renderer & atlas:**
  - `src/core/a7r3_draw_latin4.h`
  - `src/core/a7r3_draw_latin4.c`
  - `src/core/a7r3_latin4_font.h`
  - `tools/gen_latin4_atlas.py`
  - `tests/test_draw_latin4.c`
  - Registered in `tools/build_addon.py` and `tools/features_manifest.json`
- **i18n catalogs & table:**
  - `tools/i18n/en_US.json` and `tools/i18n/zh_CN.json` (updated with Phase 3 keys, including `MSG_WB_BX_ERR`, 11 `MSG_LV_*` keys, and English polish)
  - `src/core/a7r3_i18n_table.h` (regenerated; `gen_i18n.py --check` passing)
- **All 5 OSD modules migrated:**
  - `src/modules/a7r3_display_cal.c`
  - `src/modules/a7r3_lut_view.c` (runtime EN/ZH switching via shared Latin4 atlas, preserving dynamic LUT-name sanitization; `a7r3_lut_view_font_en.h` remains dormant/unwired)
  - `src/modules/a7r3_focus_bracket_view.c`
  - `src/modules/a7r3_radial_menu.c`
  - `src/modules/a7r3_wb_ext.c` (sidebar panel, live HUD, sampling box overlay, `WB-043` `15000K` HUD fix, and `g_ovl_flash_rc` / `MSG_WB_BX_ERR` distinction)
- **Phase 3 docs:**
  - `docs/PHASE3_TRANSLATION_INVENTORY.md`
  - `docs/PHASE3_BRANCH_RECONCILIATION.md`
  - `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` (provisionally approved `2026-12-28`)
  - `docs/i18n_phase3_physical_validation_2026-12-29.md` (Phase 3 build, deployment, smoke test & ELF regression audit)
  - `docs/i18n_implementation_journal.md` (Entry 6 records the Phase 3 ELF regression audit)
  - `CURRENT_HANDOFF.md`
- **TEMPORARY (UNTRACKED — DO NOT COMMIT / MUST DELETE LATER):** `tools/i18n/SourceSansPro-*.otf` (12 local Adobe Source Sans Pro font files staged for atlas generation)

Historical branch divergence note: the previous pre-v3.3 `origin/main` (`a155242`,
with `feat/english-localization` merged at `3af752f` and docs PR #4) has been
superseded by `ee39cc1` and is preserved only as the second parent in history.
See `docs/PHASE3_BRANCH_RECONCILIATION.md`.

The authoritative Phase 2 build audit is:
`docs/I18N_PHASE2_BUILD_AUDIT_2026-12-27.md`

The authoritative physical validation record is:
`docs/i18n_phase2_physical_validation_2026-12-27.md`

The two older audit drafts were superseded and removed.

## Phase Status

- Phase 0: baseline and source classification recorded.
- Phase 1: runtime i18n engine and catalogs implemented;
  recorded CI and ARMv7 object checks passed.
- Phase 2: native TextSprite localization implemented and
  ACCEPTED by the maintainer on 2026-12-27. The build, physical
  deployment, language switch and menu rendering met the project's
  acceptance objective. Remaining localization polish is deferred
  to Phase 3.
- Phase 3: built, deployed (`full_no_ptp_raw` with `--with-lut`), and smoke-tested
  on physical ILCE-7RM3 (`37113_08.2019110603`) on `2026-12-29`.
  - Generator checks (`gen_i18n.py --check`, `gen_latin4_atlas.py --check`) and
    host C tests (`test_i18n.c`, `test_draw_latin4.c` — 653 checks) all passed.
  - All 4 buildable `.so` variants rebuilt cleanly (`2026-12-29 14:43–14:45`, after `05d4b01` and `6e8bfb0`):
    `full_no_ptp_raw` (`924,024 B`), `photo_no_ptp_raw` (`862,784 B`),
    `video` (`662,812 B`), `lite` (`571,300 B`).
  - **ELF regression audit vs. Phase 2 baseline completed (`PASS`):**
    - Total deltas: `+29,156 B` (`full_no_ptp_raw`), `+29,168 B` (`photo_no_ptp_raw`),
      `+28,180 B` (`video`), `+25,184 B` (`lite`). Raw `.data` and `.bss` unchanged on all four.
    - `DT_NEEDED` unchanged (`libc.so.6`, `libdl.so.2`, `libpthread.so.0`),
      `DT_RELCOUNT` absent, zero new undefined symbols (all resolved in `firmware/lib`).
    - All four fit under the upgraded 2 MiB-1 (`2,097,151 B`) loader limit
      (`1.17–1.53 MB` headroom); all four exceed the legacy 512 KiB cutoff (same as Phase 2).
    - Full table and SHA-256 fingerprints in
      `docs/i18n_phase3_physical_validation_2026-12-29.md` Section 7.
  - All 5 OSD module families are migrated in the repository.
  - **Milestone dispositions recorded (`2026-12-29`):**
    1. **Persistent WB status card:** Accepted for now. Not a blocker for this development milestone or `main` integration.
    2. **WB + live-view waveform stuttering:** Known resource trade-off. Not a Phase 3 acceptance blocker, particularly with separate build flavors available (`full_no_ptp_raw`, `photo_no_ptp_raw`, `video`, `lite`).
    3. **English terminology:** Corrected and polished (`05d4b01`, `6e8bfb0`).
    4. **EN/ZH LCD & EVF inspection:** Maintainer physical inspection provides evidence for English rendering. This camera does **not** have Chinese fonts, so Chinese characters appear as rectangles — recorded as a **camera-firmware font limitation**, not a new renderer defect.
    5. **Font licensing & provenance:** Adobe Source Sans Pro (`Regular`, `Semibold`, `Bold`, FreeType `2.13.3`) under **SIL Open Font License 1.1 (OFL-1.1)** recorded in `CREDITS.md` and `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` Section 8. Source `.otf` files remain untracked and are not redistributed.
    6. **Docs reconciled:** `docs/PHASE3_BRANCH_RECONCILIATION.md` and `docs/PHASE3_TRANSLATION_INVENTORY.md` updated to clear all stale pre-implementation assessments.
  - **Promoted to `main` (`ee39cc1`):** `main` now tracks the complete v3.4-based runtime i18n + Phase 3 development line.
- Phase 4: **COMPLETE — physically validated on ILCE-7RM3 v3.10 (all OK, `2026-12-30`).** Includes v3.6.0 camera localization (Batches 4.2–4.5), `v3.6.2` merge (`d564f89`, PR #37 RAW overrides & PR #36), 64-byte OSD trim (`6012a56`), and `eac81a5` persistent loader version row. See `docs/i18n_phase4_journal.md`.

## Authoritative Phase 2 Evidence

- docs/I18N_PHASE2_BUILD_AUDIT_2026-12-27.md
- docs/i18n_phase2_physical_validation_2026-12-27.md
- docs/i18n_implementation_journal.md

The custom full_no_ptp_raw artifact was physically deployed on
ILCE-7RM3 firmware build 37113_08.2019110603.

Battery removal cleared the RAM extension. The ordinary power-off/on
observation must not be interpreted as proof of persistent installation.

## Phase 2 Maintainer Acceptance — 2026-12-27

**Decision: ACCEPTED.**

The maintainer accepts Phase 2 based on the following demonstrated
results:

- The intended build completed successfully.
- The custom `full_no_ptp_raw` artifact deployed smoothly to the
  physical ILCE-7RM3.
- The language switch worked as expected.
- The extension menus rendered correctly.
- Battery removal cleared the RAM-resident extension as expected.

Remaining Chinese bitmap strings, rendering polish and abbreviated
English labels are non-blocking follow-up work assigned to Phase 3.

This acceptance does not reclassify custom `full_no_ptp_raw` or
`photo_no_ptp_raw` artifacts as official `full` or `photo` builds.
It also does not claim that every LCD/EVF edge case or every
persistence/reset scenario was independently tested.
## Phase 3 Technical Direction

Implement one shared packed-alpha Latin renderer and atlas.

Preserve existing Chinese bitmap rendering.

The five target module families are:

1. Display calibration
2. Live LUT view
3. Focus bracket sidebar
4. Radial menu
5. White-balance extension, including its panel, live HUD and sampling overlay

Existing module-specific CJK font generators are not the shared renderer.

The first atlas repertoire should remain the audited printable ASCII
range (`U+0020`–`U+007E`) plus `U+00B1` (`±`).

### Phase 3 Decisions Recorded — 2026-12-28

1. **English wording:** Use the recommended wording from
   `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` as the initial baseline.
   After implementation, the maintainer will review the full English UI and create
   a consolidated list of necessary fixes.
2. **Latin font source:** Use **Adobe Source Sans Pro** locally from this Windows
   laptop. The 12 `SourceSansPro-*.otf` files are temporarily staged in:
   `tools/i18n/`
   Primary candidate SHA-256 hashes (`Regular`, `Semibold`, `Bold`) are recorded in
   `docs/PHASE3_ENGLISH_TERMINOLOGY_AND_LAYOUT_SPEC.md` Section 8.
3. **Mandatory cleanup reminder:** Do **NOT** commit any `tools/i18n/SourceSansPro-*.otf`
   files. They are temporary and **must be deleted** from `tools/i18n/` once the
   shared Latin atlas header has been generated and verified.

## Immediate Next Steps

1. **Delete temporary `tools/i18n/SourceSansPro-*.otf` files** once local atlas
   regeneration is no longer needed (do NOT commit them).
2. Optional post-integration polish (non-blocking): close/toggle option for the
   persistent WB status card, WB + waveform resource optimization, and verifying
   `A7R3EXT\CONFIG.CFG` language persistence / Reset All on hardware.

## Safety and Validation Boundaries

No firmware modifications, persistent loader installation, experimental
camera filesystem writes or kernel-module writes are authorized by
this handoff.

Do not claim physical-camera validation without direct hardware evidence.
Do not treat host tests, ARMv7 compile diagnostics or ELF audits as
physical-camera validation.
