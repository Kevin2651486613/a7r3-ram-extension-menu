# Phase 3 Roadmap — Localized Custom OSD Panels

**Project:** Sony ILCE-7RM3 / A7R III Extension Menu  
**Target firmware:** v3.10 / CX62001_CN2 / ARMv7-A  
**Roadmap branch:** docs/i18n-phase3-roadmap-v34  
**Starting implementation checkpoint:** feat/i18n-runtime-v34 at c5b2e5267ab9394456590e1b708c5375fc96be91  
**Status:** Phase 2 was accepted by the maintainer on 2026-12-27.
The shared Latin atlas/renderer and English localization migration
of the five custom OSD module families have not started. The existing
OSD modules, Chinese bitmap assets and module-specific font generators
predate Phase 3.
## 1. Purpose and entry criteria

Phase 3 completes the Chinese/English localization of the five custom OSD module families that still use CJK bitmap labels. It adds a shared Latin text renderer and atlas while preserving the current Chinese bitmap rendering path.

This is a design and execution roadmap, not evidence that Phase 3 code exists or has been tested.

Phase 2 source migration is implemented and was accepted by the
maintainer on 2026-12-27. Its recorded evidence includes pre-camera
CI, host i18n tests, ARMv7 translation-unit compilation diagnostics,
four custom-profile build artifacts and ELF audits, plus physical-camera
validation of the custom `full_no_ptp_raw` artifact.

The acceptance decision was based on the successful intended build,
smooth physical deployment, expected language switch and correct
extension-menu rendering. It does not mean every originally identified
LCD/EVF, persistence, Reset All or other follow-up check was independently
completed. Those limitations remain documented and must not be presented
as completed tests.
The audited full_no_ptp_raw and photo_no_ptp_raw artifacts are custom
feature configurations, not substitutes for the official full and
photo profiles, which still require the private PTP RAW ABI header.

## 2. Source audit findings that refine the earlier plan

The current source was reviewed on the Phase 2 checkpoint. These findings supersede any assumptions in the abbreviated Phase 3 row of the earlier migration plan.

### 2.1 The current “4-bit alpha” arrays are not byte-packed

The existing generators quantize each pixel to a value from 0 to 15, but emit one uint8_t element per pixel. For example, the generated headers declare arrays sized width multiplied by height, and their renderers pass those arrays to a7r3_draw_alpha4_s().

Therefore, the existing assets are **4-bit alpha values stored unpacked in bytes**. They are not a packed two-pixels-per-byte atlas. The new atlas must have a separately defined packed format and a renderer that understands it. Do not pass packed data to a7r3_draw_alpha4_s().

The original roadmap's memory-saving estimate must not be treated as guaranteed. Chinese bitmap assets remain required for zh_CN. Phase 3 adds English assets and may remove some existing per-module ASCII assets, but the net .rodata change can only be established by measuring the Phase 2 and Phase 3 binaries built with the same toolchain and profile.

### 2.2 The initial character repertoire should be explicit, not described as all of Latin-1

The current en_US catalog has 423 message IDs. Its non-ASCII characters are the Chinese endonyms in the native language selector and U+00B1 PLUS-MINUS SIGN in two existing menu strings. The Chinese endonyms remain on the native TextSprite path; they are not required in the custom OSD atlas.

The current white-balance font generator separately defines 19 anti-aliased ASCII glyphs for dynamic values: 0123456789+-KRB%/:.

For the first OSD atlas, use an explicit audited repertoire: printable ASCII U+0020–U+007E plus U+00B1. Re-audit after adding Phase 3 catalog strings. Add a character only when a Phase 3 string or supported dynamic value needs it. Do not claim support for every Latin-1 character or for Cyrillic, Greek, Turkish, Vietnamese, or other scripts in this phase.

If the project later wants broader Western-language support, treat that as a separately measured repertoire expansion with corresponding font coverage and layout tests.

### 2.3 White balance contains three visible text surfaces, not just one panel

The WB module uses its glyph header in:
- The two-page white-balance settings panel (wb_panel_render()).
- The compact live-view status HUD (wb_hud_render()).
- The white-point sampling overlay header (wb_ovl_render()), including hold, move, success and dark-scene states.

All three surfaces must be considered. The original list of 40 CJK/UI glyphs includes the overlay labels. The 19 per-character ASCII glyphs are used for dynamic values and should be evaluated for replacement by the shared atlas.

The two WB toast call sites remain excluded, as required by the locked plan.

### 2.4 The other modules have different layout and rendering needs

- Display calibration: the 9 existing glyphs cover the title, seven parameter labels and the footer hint. Numeric slider values and the right-side status badge are already drawn separately.
- Live LUT view: the 11 glyphs cover the title, static labels and footer hint. LUT names are dynamic; the current sanitizer deliberately removes non-ASCII bytes and falls back to “LUT #N” when no printable ASCII remains. Preserve this behavior in Phase 3.
- Focus bracket view: the 10 glyphs are used by the sidebar. Its compact view is numeric-only and currently uses the simple ASCII renderer; do not accidentally change its sizing or count display when migrating the sidebar.
- Radial menu: its 17 glyphs are used in the ring and the full-screen slot-configuration editor. The editor already includes short English action tags alongside Chinese bitmap labels. The English rendering should use a single deliberate label, not display a tag and a duplicate translated label. Ring labels have tight geometry and need concise English labels validated against each sector.

### 2.5 The existing font generators are not CI-portable

The current CJK generators use hard-coded Windows Microsoft YaHei paths such as C:\Windows\Fonts\msyh.ttc. They produce the already-committed Chinese bitmap headers and are not a suitable dependency for a clean Ubuntu GitHub Actions runner.

Phase 3 must not make ordinary builds regenerate those CJK headers. Keep their committed output intact. The new Latin atlas generator needs a documented, redistributable font source with license review and a pinned version or hash. It must not silently depend on whatever font happens to be installed on the developer's machine.

## 3. Scope

| Module family | Source and visible surfaces | Migration target |
|---|---|---|
| Display calibration | a7r3_display_cal.c; 9 CJK/UI glyphs | Localize title, parameter labels and footer hint; fit English text within the existing 168×416 panel |
| Live LUT view | a7r3_lut_view.c; 11 CJK/UI glyphs | Localize static labels and hint; preserve dynamic LUT-name sanitization and value rendering |
| Focus bracket view | a7r3_focus_bracket_view.c; 10 CJK/UI glyphs | Localize sidebar title, action/state labels, row labels, direction values and hint; preserve the numeric-only compact view |
| Radial menu | a7r3_radial_menu.c; 17 CJK/UI glyphs | Localize ring labels, center title/state, slot-configuration title, Done label and help hint; fit every short label inside its geometry |
| White-balance extension | a7r3_wb_ext.c; 40 CJK/UI glyphs plus 19 custom ASCII glyphs | Localize the settings panel, live HUD and sampling overlay; unify dynamic ASCII values with the shared renderer where practical |

**Explicit exclusions:** all a7r3_fb_toast_show() calls, the a7r3_double_exp.c JPEG browser, the Phase 2 native TextSprite migration, camera firmware, kernel modules, loader/persistent-entry code, filesystem writes and unrelated OSD modules.

## 4. Intended architecture

### 4.1 One locale source of truth

Use the existing runtime i18n engine and language index. Add Phase 3 message IDs to both tools/i18n/zh_CN.json and tools/i18n/en_US.json, then regenerate src/core/a7r3_i18n_table.h with tools/gen_i18n.py.

Reuse an existing message ID only when its meaning and wording are genuinely the same. Otherwise add a new, panel-scoped ID. Every visible static panel label must have an explicit translation in both catalogs. Do not rely on the engine's English-to-Chinese fallback for required English panel labels, because that could produce a mixed-language UI.

Keep dynamic values (numbers, Kelvin values, percentages, profile names and user LUT names) dynamic. Do not turn dynamic data into catalog strings.

### 4.2 Preserve Chinese bitmaps

The zh_CN path should continue to use the existing Chinese glyph assets and current placement unless a separately reviewed defect requires a change. This avoids changing the established Chinese appearance while introducing the English path.

For en_US, draw the translated text with the shared atlas. Keep existing custom CJK font headers available for the Chinese branch. Remove a per-module ASCII bitmap only after every use has been migrated and its replacement has passed visual and host testing.

### 4.3 Packed atlas format

The new atlas should store two 4-bit alpha pixels per byte. Specify the nibble order once in the header and generator; recommended convention: even pixel index in the high nibble, odd pixel index in the low nibble. Use dimensions and metadata to prevent row-padding ambiguity.

Each glyph record should carry at least:
- Unicode code point.
- Width and height.
- X/Y bearing or an equivalent baseline offset.
- Advance width.
- Offset and packed byte length in the atlas.

Do not infer glyph advance from bitmap width. Spaces, punctuation, narrow letters and baseline alignment need proper metrics.

The atlas may contain size/style variants. The existing panels use several approximate text sizes (including 9–16 px labels and hints), so one raster size scaled arbitrarily is not automatically acceptable. Audit the actual target sizes and choose a small set of rasterized size/style classes that preserve readability. Avoid generating every possible font size without a measured need.

### 4.4 Renderer API and runtime constraints

Prototype and host-test the planned shared functions:
- a7r3_draw_text_latin4_s()
- a7r3_measure_text_latin4()

Finalize exact signatures during implementation, but keep them stride-aware and usable with arbitrary off-screen panel buffers. Drawing and measurement must use the same glyph metrics and fallback behavior.

The renderer must:
- Decode UTF-8 safely for the explicitly supported repertoire.
- Reject malformed, overlong, surrogate and out-of-range sequences without reading beyond the string.
- Use a deterministic fallback glyph for unsupported input; measurement must agree with rendering.
- Clip every pixel to canvas bounds and handle negative origins safely.
- Check integer arithmetic and buffer-size calculations for overflow.
- Use no heap allocation, locks, blocking calls or mutable global scratch buffers.
- Keep all atlas and metadata data immutable in .rodata.
- Respect alpha blending and the camera's RGBA4444 framebuffer representation.
- Keep the existing renderer behavior for callers outside Phase 3 unchanged.

A single packed font atlas should be shared by all five module families. Avoid defining a private copy in each module.

### 4.5 Font source and generator reproducibility

Add a new generator dedicated to the shared Latin atlas (proposed name: tools/gen_latin4_atlas.py). It should:
- Consume an explicitly supplied, license-reviewed font file.
- Record the font identity, license and SHA-256 in documentation.
- Emit stable C header output with deterministic ordering and newline behavior.
- Validate supported code points, glyph dimensions, metadata bounds and packed data length.
- Provide a --check mode that fails when committed output is stale.
- Never rewrite the Chinese font headers.

Do not commit an unreviewed proprietary system font or assume the CI runner has a Windows font. Decide the redistributable font asset and license before generating the atlas.

## 5. Catalog and layout work

Before migrating source files, create a reviewed inventory mapping each existing Chinese glyph to:
1. Its visible English phrase.
2. A catalog message ID.
3. The intended size/style class.
4. The panel bounds and available horizontal width.
5. Any concise abbreviation needed for the radial ring.

The inventory should include:
- Display-calibration title, seven parameter names and footer controls.
- LUT title, enable/style/strength/contrast/saturation/highlight/shadow/fade labels, closed state and footer controls.
- Focus-bracket title, start/stop, shot count, step, direction, near-to-far, far-to-near, around-focus and footer controls.
- Radial actions (LUT, double exposure, display calibration, focus bracket, waveform, WB, 4:3, B14, frame mask, extended shutter), empty state, On/Off state, ring title, slot editor title, Done and editor instructions.
- WB settings-page headings, parameter labels, mode/lock/damping/value states, page markers, footer hint, live HUD mode/status text, and sampling-overlay hold/move/success/dark states.

English text should be natural and concise, not a literal translation that breaks the panel geometry. Any abbreviation must remain understandable and consistent with the extension menu terminology.

For each panel, compute the maximum rendered width before drawing. If a phrase does not fit, revise the wording or choose an explicitly approved smaller size. Do not silently clip, truncate or shrink text on-device.

The language setter is shared with Phase 2. Review each module's open/render path to ensure it renders using the current language after a switch. A panel must not retain an old-language cached bitmap after it is reopened. The WB HUD refresh cycle and radial-menu redraw path must be considered explicitly. Do not add an unsafe cross-thread redraw call merely to force an immediate refresh.

## 6. Implementation sequence

### Step 0 — Phase 2 acceptance handoff (completed)

The maintainer accepted Phase 2 on 2026-12-27. The decision and its evidence are recorded in the implementation
journal and CURRENT_HANDOFF.md. The original physical validation
record remains a historical record of the tests and observations.

The accepted physical deployment used the custom `full_no_ptp_raw`
artifact on the identified ILCE-7RM3. Do not describe this artifact,
or `photo_no_ptp_raw`, as an official `full` or `photo` profile build.
Those official profiles still require the private PTP RAW ABI header.

The original validation record contains additional open observations.
Preserve them as limitations and follow-up work; they do not reverse
the maintainer's Phase 2 acceptance decision. Do not claim that
unperformed LCD/EVF, language-persistence, Reset All or other checks
passed.

### Step 1 — Font decision and text inventory

Choose the font asset and license; pin its identity/hash. Audit panel text size classes and available widths. Add and review both locale catalog entries. Keep the existing CJK font headers unchanged.

### Step 2 — Renderer prototype

Implement the packed glyph format, generator, renderer and measure function in the core drawing layer. Keep it separate from the old unpacked alpha4 API. Test the packed-nibble decoder, blending, advances, UTF-8 decoder, fallback, clipping and overflow behavior on the host.

### Step 3 — Incremental panel migration

Migrate in this order, validating each panel before moving on:
1. Display calibration.
2. Live LUT view.
3. Focus-bracket sidebar.
4. Radial ring and slot-configuration editor.
5. White-balance settings panel, live HUD and sampling overlay.

After each module, remove only the now-unused ASCII/CJK bitmap arrays that are proven redundant. Preserve all Chinese glyph assets needed by zh_CN. Do not combine the five migrations into one blind replacement script.

### Step 4 — Regression and binary audit

Run generator checks, host tests and all four build profiles. Record per-profile .text, .rodata, .data and .bss, total .so byte size, SHA-256, DT_NEEDED, DT_RELCOUNT and undefined-symbol results. Compare Phase 3 with the accepted Phase 2 build produced using the same compiler, linker, profile and flags.

The Phase 0 loader audit found a strict 2,097,151-byte maximum for the upgraded 2 MiB loader and a legacy 512 KiB cutoff in the export tooling. Verify the actual loader version/hash present on the user's camera before choosing a deployment path. Do not infer that a camera has the upgraded loader from the repository's build configuration alone.

### Step 5 — Physical-camera acceptance

Only after static, host, build and ELF checks pass, validate all five module families on the actual ILCE-7RM3 v3.10 camera in zh_CN and en_US. Check LCD and EVF readability, text baselines, every panel edge, radial-sector alignment, numeric values at minimum/maximum ranges, WB page changes, HUD and sampling-overlay states, and reopen behavior after switching languages.

Do not perform a persistent loader installation, firmware change, kernel-module write or unrelated filesystem operation as part of Phase 3. This is an OSD localization change.

## 7. Automated test requirements

### Renderer host tests

Add deterministic tests before panel migration for:
- Packed nibble extraction at even/odd pixels and odd/even glyph widths.
- Transparent, fully opaque and intermediate alpha blending.
- Glyph bearings, baseline, advance and spaces.
- Exact measurement/render-width agreement.
- UTF-8 ASCII and U+00B1 decoding.
- Invalid continuation, overlong, truncated, surrogate and unsupported code points.
- Negative origin, all four clipping edges, zero dimensions, narrow canvases and non-default stride.
- Integer/size overflow guards and buffer canaries.
- Deterministic generated atlas output and metadata bounds.

Add golden pixel tests for a few representative glyphs and complete English labels. The expected pixel output should be generated from the pinned font asset and committed or otherwise deterministically reproduced.

### Repository/build tests

- Both catalogs have identical IDs and pass tools/gen_i18n.py --check.
- The Latin atlas generator passes --check.
- All five modules resolve their static labels through the shared runtime catalog/renderer on the English path.
- The Chinese bitmap path remains intact.
- Dynamic LUT-name sanitization and WB dynamic value formatting remain correct.
- All four feature profiles resolve and build.
- ARMv7 shared-library linking passes the existing ELF invariants.
- Measured full-profile output fits the loader actually used by the camera.

CI cannot establish LCD/EVF rendering, Sony font behavior, panel placement or runtime stability. Those remain physical-camera tests.

## 8. Acceptance criteria

Phase 3 is complete only when all of these are true:

1. The shared atlas is generated reproducibly from the pinned, license-reviewed font.
2. The renderer's host tests pass, including UTF-8, clipping, metrics and packed-data tests.
3. All five module families use the shared renderer for the English static labels in scope.
4. The existing Chinese appearance and all excluded features remain unchanged.
5. There are no stale Chinese labels in the English versions of the migrated surfaces.
6. English dynamic values and user LUT-name behavior are preserved.
7. All four build profiles compile and link cleanly under the established toolchain.
8. The binary/ELF regression report is complete and the actual loader size constraint is satisfied.
9. All five module families render correctly on the physical camera in both languages, with no clipping or overlap on LCD/EVF.

Until the physical-camera gate passes, describe the phase as source-implemented or build-validated as appropriate, never as camera-validated.

## 9. Risks and explicit non-goals

- A packed renderer can be correct on the host but still be too slow in the camera's repeated HUD/radial redraw paths; profile its bounded workload.
- Reusing one raster size can make labels blurry or too large; test the chosen size classes.
- Unsupported code points can create empty or misleading labels; audit every catalog and dynamic input.
- The shared atlas increases binary .rodata unless redundant existing glyph arrays are removed; measure rather than assume a saving.
- The slot editor and radial ring have narrow fixed geometry; English labels need deliberate abbreviations.
- WB has three separate rendering surfaces. Testing only wb_panel_render() is insufficient.
- The current CJK generators are host-specific. Keep them out of normal CI and do not regenerate their outputs during this phase.
- This phase does not add new locales, external SD-card language packs, toasts, DEXP browser localization, firmware changes, kernel changes or persistent installation work.

## 10. Phase 3 evidence record

The implementation journal should receive a Phase 3 planning note now, and a separate execution entry only when implementation begins. The execution entry must list files changed, font license/hash, generator and atlas format, catalog IDs, modules migrated, measured binary-size changes, exact test results, remaining risks and physical-camera evidence.

**Current status:** roadmap reviewed and recorded; no production source code or camera artifact has been changed by this Phase 3 planning work.
