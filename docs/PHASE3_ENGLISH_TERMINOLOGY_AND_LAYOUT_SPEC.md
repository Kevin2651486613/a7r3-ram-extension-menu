# Phase 3 — English Terminology & Layout Approval Specification

## 1. Repository Baseline & Audit Scope

| Field | Value |
| --- | --- |
| Document Date | `2026-12-28` |
| Repository | `HumamKhelili/a7r3-ram-extension-menu` |
| Branch | `integration/phase3-localization-baseline` (branched from `docs/i18n-phase3-roadmap-v34`, untouched) |
| HEAD Commit SHA | `a2f32b470acf3fa07e403ebf65b6feb68b39d238` (`docs: record Phase 2 acceptance and Phase 3 handoff`) |
| Working Tree (pre-existing) | `M CURRENT_HANDOFF.md`, `?? docs/PHASE3_BRANCH_RECONCILIATION.md`, `?? docs/PHASE3_TRANSLATION_INVENTORY.md`, `?? src/modules/a7r3_lut_view_font_en.h` |
| Authoritative Inventory | `docs/PHASE3_TRANSLATION_INVENTORY.md` (123 total IDs; 71 `TRANSLATION REVIEW REQUIRED`) |
| Document Type | Terminology & layout approval specification (no production code changes, no font generation, no geometry edits) |
| Approval Status (`2026-12-28`) | **Provisionally approved** — maintainer approved recommended wording for initial Phase 3 implementation (full English UI review & fix list to follow post-implementation) and selected **Adobe Source Sans Pro** (temporary local files in `tools/i18n/` — **must delete later, do not commit**) |

### Active Phase 3 Targets (4)

1. **Display calibration** — `src/modules/a7r3_display_cal.c` (`DCAL-001`..`DCAL-016`, 16 IDs: 9 CJK glyphs requiring translation review, 5 existing English/numeric, 2 internal-only).
2. **Focus-bracketing overlay** — `src/modules/a7r3_focus_bracket_view.c` (`FBV-001`..`FBV-014`, 14 IDs: 10 CJK glyphs requiring translation review, 3 dynamic numeric, 1 internal-only).
3. **Radial menu** — `src/modules/a7r3_radial_menu.c` (`RAD-001`..`RAD-031`, 31 IDs: 14 CJK glyphs requiring translation review, 3 existing English/numeric glyphs `LUT`/`4:3`/`B14`, 11 existing English `act_tag` labels, 1 dynamic slot badge `S1..S8`, 1 procedural icon, 1 internal-only group).
4. **White-balance extension** — `src/modules/a7r3_wb_ext.c` (`WB-001`..`WB-062`, 62 IDs: 38 CJK glyphs requiring translation review, 2 existing numeric pills `1/2`/`2/2`, 4 dynamic numeric formats, 13 existing English HUD statuses, 4 existing English toasts, 1 internal-only group).

### Explicit Scope Boundaries & Distinctions

- **Native focus-bracketing menu (`src/modules/a7r3_native_tab7.c`, `PROC_ID_EXT_FB_*` / `STR_SYN_FB_*`) is NOT in this Phase 3 OSD scope.** Those native TextSprite strings (`tools/i18n/en_US.json:198-201`) were already migrated in Phase 2 runtime i18n and accepted on `2026-12-27`. Any further wording polish for the native menu requires a separate Phase 2 catalog review, not this custom-OSD spec.
- **Playback focus-point reticle (`src/modules/a7r3_pb_focus.c`)** is unrelated to focus bracketing and is excluded.
- **Live LUT view (`src/modules/a7r3_lut_view.c`)** is a regression/reference target only. The dormant `src/modules/a7r3_lut_view_font_en.h` asset (ported byte-exact from PR #17 `14108e6`) is **not** wired into runtime localization and must not be treated as proof that Live LUT runtime localization is implemented.
- **Double exposure (`src/modules/a7r3_double_exp.c`)** is excluded from Phase 3. Only its radial-menu slot label (`RAD-003`) is covered here.

---

## 2. Terminology Glossary (By Module)

> **Status tags:** `Proposed` = natural camera-UI recommendation ready for sign-off; `Review` = ambiguity or tight budget requiring explicit maintainer approval; `Keep` = already English/numeric in source; `Internal` = do not translate.

### 2.1 Display Calibration (`src/modules/a7r3_display_cal.c`)

Reference alignment with Phase 2 catalog (`tools/i18n/en_US.json:252-265`): `"Tint (Green-Magenta)"`, `"Screen Saturation"`, `"Screen Hue"`.

| ID | Source Text / Identifier | Proposed English | Short Alternative | Context & Meaning | Capitalization | Category | Status / Uncertainty |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `DCAL-001` | `屏幕校色` (`DC_GLYPH_TITLE`) | `Display Cal` | `Disp. Cal` | Sidebar header title; shares 168px header with right badge | Title Case | Technical term | Proposed (matches `RAD-020` `"DISPLAY CAL"` & PR #17) |
| `DCAL-002` | `ORIG` | `ORIG` | — | Header badge when `g_compare_stock != 0` | ALL CAPS | Status | Keep (existing English) |
| `DCAL-003` | `CUSTOM` | `CUSTOM` | — | Header badge when `g_preset == A7R3_DCAL_PRESET_CUSTOM` | ALL CAPS | Status | Keep (existing English) |
| `DCAL-004` | `STOCK` | `STOCK` | — | Header badge when `g_preset == A7R3_DCAL_PRESET_STOCK` | ALL CAPS | Status | Keep (existing English) |
| `DCAL-005` | `PRESET` | `PRESET` | — | Header badge for presets 1..4 (`DEGREEN`, `WARM`, `COOL`, `VIVID`) | ALL CAPS | Status | Keep (existing English) |
| `DCAL-006` | `色温` (`DC_GLYPH_TEMP`) | `Color Temp` | `Temp` | Row 0 (`A7R3_DCAL_PARAM_TEMP`) | Title Case | Technical term | Proposed (verify fit vs `+10` scale-2 value) |
| `DCAL-007` | `色调` (`DC_GLYPH_TINT`) | `Tint` | — | Row 1 (`A7R3_DCAL_PARAM_TINT`); green–magenta balance | Title Case | Technical term | Proposed (matches `en_US.json:260` & PR #17) |
| `DCAL-008` | `饱和度` (`DC_GLYPH_SAT`) | `Saturation` | `Sat` | Row 2 (`A7R3_DCAL_PARAM_SAT`) | Title Case | Technical term | Proposed |
| `DCAL-009` | `色相` (`DC_GLYPH_HUE`) | `Hue` | — | Row 3 (`A7R3_DCAL_PARAM_HUE`) | Title Case | Technical term | Proposed |
| `DCAL-010` | `红增益` (`DC_GLYPH_RGAIN`) | `R Gain` | `Red Gain` | Row 4 (`A7R3_DCAL_PARAM_RGAIN`) | Title Case | Technical term | Proposed (`R Gain` matches Sony RGB gain style & PR #17) |
| `DCAL-011` | `绿增益` (`DC_GLYPH_GGAIN`) | `G Gain` | `Grn Gain` | Row 5 (`A7R3_DCAL_PARAM_GGAIN`) | Title Case | Technical term | Proposed |
| `DCAL-012` | `蓝增益` (`DC_GLYPH_BGAIN`) | `B Gain` | `Blu Gain` | Row 6 (`A7R3_DCAL_PARAM_BGAIN`) | Title Case | Technical term | Proposed |
| `DCAL-013` | `"-10"`..`"+10"` (`k_lvl21_labels`) | `"-10"`..`"+10"` | — | Dynamic slider readout (scale 2, 5×7 ASCII) | Numeric | Value | Keep |
| `DCAL-014` | `OK确认 Fn对比 MENU取消` (`DC_GLYPH_HINT`) | `OK Set · Fn Orig · MENU Exit` | `OK Set  Fn Orig  MENU Back` | Footer control hint (`y=396`, 168px max) | Mixed (keycaps CAPS) | Action hint | **Review:** `·` (U+00B7) is outside initial ASCII+`±` repertoire! Use ASCII separator (`/` or `  `) unless repertoire is expanded. Also confirm `Confirm`/`Cancel` vs `Set`/`Exit` (shorter). |
| `DCAL-015` | Preset comments (`轻度去绿`, `暖白偏移`, `冷白偏移`, `轻度增艳`) | N/A | — | Source comments only (`g_rel_ccm`, lines 53–60) | — | Internal | Internal — do not translate as UI |
| `DCAL-016` | `SDK_DCAL_*` | N/A | — | Debug log tags | — | Internal | Internal — do not translate |

### 2.2 Focus-Bracketing Overlay (`src/modules/a7r3_focus_bracket_view.c`)

Reference alignment with Phase 2 catalog (`tools/i18n/en_US.json:198-201`): `"Focus Bracketing"`, `"Start Focus Bracketing"`, `"Stop Focus Bracketing"`.

| ID | Source Text / Identifier | Proposed English | Short Alternative | Context & Meaning | Capitalization | Category | Status / Uncertainty |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `FBV-001` | `包围对焦` (`FBV_GLYPH_TITLE`) | `Focus Bracket` | `Focus Brk` | Sidebar header title (168×34) | Title Case | Technical term | **Review:** Full `"Focus Bracketing"` may be tight in 168px header; confirm `"Focus Bracket"` vs `"Focus Brk"`. |
| `FBV-002` | `开始` (`FBV_GLYPH_START`) | `Start` | — | Row 0 action when `running == 0` | Title Case | Action | Proposed |
| `FBV-003` | `停止` (`FBV_GLYPH_STOP`) | `Stop` | — | Row 0 action when `running != 0` | Title Case | Action | Proposed |
| `FBV-004` | `张数` (`FBV_GLYPH_SHOTS`) | `Shots` | — | Row 1 label (total frames in sequence, 3..99) | Title Case | Technical term | Proposed |
| `FBV-005` | `<shots>` | `<shots>` | — | Row 1 dynamic integer (3..99) | Numeric | Value | Keep |
| `FBV-006` | `步幅` (`FBV_GLYPH_STEP`) | `Step` | — | Row 2 label (focus step increment, 1..10) | Title Case | Technical term | Proposed |
| `FBV-007` | `<step_idx + 1>` | `<step_idx + 1>` | — | Row 2 dynamic integer (1..10) | Numeric | Value | Keep |
| `FBV-008` | `方向` (`FBV_GLYPH_DIR`) | `Direction` | `Dir.` | Row 3 label (shares 136px inner row width with direction value!) | Title Case | Technical term | **Review:** `"Dir."` saves ~30px if paired with `"Near to Far"`; decide together with `FBV-009`..`FBV-011`. |
| `FBV-009` | `近到远` (`FBV_GLYPH_NEAR2FAR`) | `Near-Far` | `N>F` / `Near→Far` | Row 3 value (`A7R3_FB_DIR_NEAR_FAR`) | Title Case | Option | **Review:** `→` (U+2192) is outside ASCII+`±` repertoire. Recommend `Near-Far` (or `Near/Far`?). |
| `FBV-010` | `远到近` (`FBV_GLYPH_FAR2NEAR`) | `Far-Near` | `F>N` / `Far→Near` | Row 3 value (`A7R3_FB_DIR_FAR_NEAR`) | Title Case | Option | **Review:** same repertoire/width note as `FBV-009`. |
| `FBV-011` | `围绕焦点` (`FBV_GLYPH_AROUND`) | `Around` | `Center` / `Both` | Row 3 value (`A7R3_FB_DIR_AROUND`, brackets near & far around current focus) | Title Case | Option | **Review:** `"Around"` matches Sony/Nikon `"Centered"`/`"Around"`; confirm preference (`Around` vs `Center`). |
| `FBV-012` | `OK开始 MENU关闭` (`FBV_GLYPH_HINT`) | `OK Start  MENU Close` | `OK:Start  MENU:Exit` | Sidebar footer hint (`y=241`, 168px max) | Mixed (keycaps CAPS) | Action hint | Proposed |
| `FBV-013` | `<done>/<total>` | `<done>/<total>` | — | Compact 112×52 progress counter (scale 3 ASCII) | Numeric | Status | Keep |
| `FBV-014` | `SDK_FBVIEW_*` | N/A | — | Debug log tags | — | Internal | Internal — do not translate |

### 2.3 Radial Menu (`src/modules/a7r3_radial_menu.c`)

**Hard constraint:** Ring geometry (`216×216`, `RAD_HUB2` radius `28px` = `56px` diameter), sector anchors (`k_slot_lbl_x`/`y`), configurator box sizes (`152×54`), and hit-testing **must remain unchanged**.

| ID | Source Text / Identifier | Proposed English | Short Alternative | Context & Meaning | Capitalization | Category | Status / Uncertainty |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `RAD-001` | `空` (`RAD_GLYPH_NONE`) | `Empty` | `—` | Empty slot in configurator/hub (hidden on live ring when `show_empty_lbl == 0`) | Title Case | Status | Proposed (matches `RAD-028` `"EMPTY"`) |
| `RAD-002` | `LUT` (`RAD_GLYPH_LUT`) | `LUT` | — | Sector / hub / configurator (`A7R3_RAD_ACT_LUT`) | ALL CAPS | Abbreviation | Keep |
| `RAD-003` | `重曝` (`RAD_GLYPH_DEXP`) | `D-Exp` | `2xExp` | Sector / hub / configurator (`A7R3_RAD_ACT_DEXP`) | Title Case | Abbreviation | **Review:** Double Exposure label must fit small ring sector; confirm `D-Exp` vs `DExp` vs `2x`. |
| `RAD-004` | `校色` (`RAD_GLYPH_CAL`) | `Cal` | `D-Cal` | Sector / hub / configurator (`A7R3_RAD_ACT_CAL`) | Title Case | Abbreviation | Proposed |
| `RAD-005` | `包围` (`RAD_GLYPH_FB`) | `FB` | `Brk` | Sector / hub / configurator (`A7R3_RAD_ACT_FB`) | ALL CAPS / Title | Abbreviation | **Review:** `FB` is ambiguous in photography (Flash? Focus Bracket?). `Brk` matches `RAD-021` `"FOCUS BRK"`. |
| `RAD-006` | `波形` (`RAD_GLYPH_WAVE`) | `Wave` | `WFM` | Sector / hub / configurator (`A7R3_RAD_ACT_WAVE`) | Title Case | Abbreviation | Proposed |
| `RAD-007` | `白平衡` (`RAD_GLYPH_WB`) | `WB` | `AWB` | Sector / hub / configurator (`A7R3_RAD_ACT_WB`) | ALL CAPS | Abbreviation | Proposed (`WB` preferred; confirm vs `AWB` since `RAD-023` says `AWB EXT`) |
| `RAD-008` | `4:3` (`RAD_GLYPH_A43`) | `4:3` | — | Sector / hub / configurator (`A7R3_RAD_ACT_A43`) | Numeric | Ratio | Keep |
| `RAD-009` | `B14` (`RAD_GLYPH_B14`) | `B14` | — | Sector / hub / configurator (`A7R3_RAD_ACT_B14`, 14-bit Bulb) | ALL CAPS | Abbreviation | Keep |
| `RAD-010` | `参考` (`RAD_GLYPH_MASK`) | `Mask` | `Grid` | Sector / hub / configurator (`A7R3_RAD_ACT_MASK`, frame mask / guide lines) | Title Case | Technical term | Proposed (`Mask` aligns with `RAD-026` `"FRAME MASK"`) |
| `RAD-011` | `长曝` (`RAD_GLYPH_LEXP`) | `L-Exp` | `LExp` | Sector / hub / configurator (`A7R3_RAD_ACT_LEXP`, extended shutter) | Title Case | Abbreviation | **Review:** confirm `L-Exp` vs `ExtS` (`RAD-027` says `EXT SHUTTER`). |
| `RAD-012` | `快捷` (`RAD_GLYPH_TITLE`) | `Quick` | `Menu` | Center hub when no sector selected (56px hub diameter!) | Title Case | Status | Proposed |
| `RAD-013` | `开` (`RAD_GLYPH_ON`) | `ON` | — | Center hub line 2 when selected toggle is active | ALL CAPS | Status | Proposed |
| `RAD-014` | `关` (`RAD_GLYPH_OFF`) | `OFF` | — | Center hub line 2 when selected toggle is inactive | ALL CAPS | Status | Proposed |
| `RAD-015` | `圆环菜单自定义` (`RAD_GLYPH_CFG_TITLE`) | `Radial Menu Setup` | `Radial Customizer` | Full-screen 640×480 configurator header | Title Case | Title | Proposed |
| `RAD-016` | `完成` (`RAD_GLYPH_CFG_DONE`) | `Done` | `OK` | Top-right 74×28 button (`x=548..622`) | Title Case | Action | Proposed |
| `RAD-017` | `方向键选槽位  拨轮/确认/点击切换功能  MENU退出` (`RAD_GLYPH_CFG_HINT`) | `Arrows: Slot  Dial/OK/Tap: Action  MENU: Exit` | — | Footer hint bar centered on 640px width | Mixed (keycaps CAPS) | Action hint | Proposed |
| `RAD-018`–`RAD-028` | `LIVE LUT`, `DOUBLE EXP`, `DISPLAY CAL`, `FOCUS BRK`, `WAVEFORM`, `AWB EXT`, `4:3 CROP`, `14B BULB`, `FRAME MASK`, `EXT SHUTTER`, `EMPTY` | Keep exact strings | — | Configurator box left sub-labels (`a7r3_radial_menu.c:184-197`) | ALL CAPS | Tag | Keep (already English; verify whether right-side glyph becomes redundant in EN locale!) |
| `RAD-029` | `S1`..`S8` | `S1`..`S8` | — | Configurator box slot badge | ALL CAPS | Dynamic ID | Keep |
| `RAD-030` | Colored 2px-radius dot | N/A | — | Procedural state dot (`radial_draw_dot_to`) | — | Icon | Preserve unchanged |
| `RAD-031` | `SDK_RADIAL_*` | N/A | — | Debug log tags | — | Internal | Internal — do not translate |

### 2.4 White-Balance Extension (`src/modules/a7r3_wb_ext.c`)

Reference alignment with Phase 2 catalog (`tools/i18n/en_US.json:353-375`): `"AWB Clamp"`, `"AWB Damping"`, `"Sample Box"`, `"Ext. Temp"`.

| ID | Source Text / Identifier | Proposed English | Short Alternative | Surface / Context | Capitalization | Category | Status / Uncertainty |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `WB-001` | `白平衡增强` (`WB_G_TITLE`) | `WB Ext` | `AWB Ext` | Sidebar header (shares 168px with 8px dot + 36px page pill!) | ALL CAPS / Title | Title | **Review:** very tight header (~96px max!). Confirm `WB Ext` vs `AWB Ext`. |
| `WB-002` | `左右调节 MENU关` (`WB_G_HINT`) | `L/R Adjust  MENU Exit` | `L/R Set  MENU Close` | Sidebar footer hint (`y=399`, 168px max) | Mixed | Action hint | Proposed |
| `WB-003` | `1/2` (`WB_G_P1`) | `1/2` | — | Header page pill (page 1) | Numeric | Status | Keep |
| `WB-004` | `2/2` (`WB_G_P2`) | `2/2` | — | Header page pill (page 2) | Numeric | Status | Keep |
| `WB-005` | `模式` (`WB_G_MODE`) | `Mode` | — | P1 Row 0 label (`WBR_MODE`) | Title Case | Technical term | Proposed |
| `WB-006` | `拓展色温` (`WB_G_KELVIN`) | `Ext. Temp` | `Kelvin` | P1 Row 1 label (`WBR_KELVIN`, 1500..15000K) | Title Case | Technical term | Proposed (`Ext. Temp` matches `en_US.json:375`) |
| `WB-007` | `色调微调` (`WB_G_TINT`) | `Tint` | `G/M Tint` | P1 Row 2 label (`WBR_TINT`, -10..+10) | Title Case | Technical term | Proposed |
| `WB-008` | `AWB锁定` (`WB_G_LOCK`) | `AWB Lock` | `Lock` | P1 Row 3 label (`WBR_LOCK`) | Title Case (abbr CAPS) | Technical term | Proposed |
| `WB-009` | `AWB阻尼` (`WB_G_DAMP`) | `Damping` | `AWB Damp` | P1 Row 4 label (`WBR_DAMP`) | Title Case | Technical term | Proposed |
| `WB-010` | `采白浮窗` (`WB_G_BOX`) | `Sample Box` | `WB Box` | P1 Row 5 label (`WBR_BOX`, matches `en_US.json:367`) | Title Case | Feature name | Proposed |
| `WB-011` | `白点辅助` (`WB_G_WP`) | `WP Assist` | `White Pt` | P2 Row 0 label (`WBR2_WP`, White-Patch highlight assist) | Title Case (abbr CAPS) | Technical term | Proposed |
| `WB-012` | `暖光偏置` (`WB_G_WARM`) | `Warm Bias` | `Warm` | P2 Row 1 label (`WBR2_WARM`, <3500K clean-white pull) | Title Case | Technical term | **Review:** verify `% clean-white pull` vs `"warm shift"` meaning (`a7r3_wb_ext.c:89`). |
| `WB-013` | `混合G/M` (`WB_G_MIDGM`) | `Mid G/M` | `Mix G/M` | P2 Row 2 label (`WBR2_MID_GM`, LED/fluorescent G/M in 3500..5500K) | Title Case | Technical term | **Review:** confirm `Mid G/M` (mid-range Kelvin) vs `Mix G/M` (mixed lighting). |
| `WB-014` | `冷光偏置` (`WB_G_COOL`) | `Cool Bias` | `Cool` | P2 Row 3 label (`WBR2_COOL`, >6500K warm-up) | Title Case | Technical term | Proposed |
| `WB-015` | `防跑飞` (`WB_G_CLAMP`) | `AWB Clamp` | `Clamp` | P2 Row 4 label (`WBR2_CLAMP`, matches `en_US.json:353`) | Title Case (abbr CAPS) | Technical term | Proposed |
| `WB-016` | `立即采白` (`WB_G_SAMPLE`) | `Sample Now` | `Sample` | P2 Row 5 label (`WBR2_SAMPLE`, action button) | Title Case | Action | Proposed |
| `WB-017` | `原厂` (`WB_G_M_OFF`) | `Stock` | `Off` | Mode value (`A7R3_WB_EXT_OFF`) | Title Case | Option | Proposed (consistent with `DCAL-004` `STOCK`) |
| `WB-018` | `监测` (`WB_G_M_MON`) | `Monitor` | `Mon` | Mode value (`A7R3_WB_EXT_MONITOR`) & 74px HUD header | Title Case | Status / Option | Proposed (use `Mon` if needed in 74px HUD) |
| `WB-019` | `色温` (`WB_G_M_KLVN`) | `Kelvin` | `Temp` | Mode value (`A7R3_WB_EXT_KELVIN`) & 74px HUD header | Title Case | Status / Option | Proposed |
| `WB-020` | `增益` (`WB_G_M_RAW`) | `Raw Gain` | `Gain` | Mode value (`A7R3_WB_EXT_RAW_GAIN`) & 74px HUD header | Title Case | Status / Option | Proposed (`Gain` fits 74px HUD cleanly) |
| `WB-021` | `偏置` (`WB_G_M_BIAS`) | `Bias` | — | Mode value (`A7R3_WB_EXT_BIAS_ONLY`) & 74px HUD header | Title Case | Status / Option | Proposed |
| `WB-022` | `关` (`WB_G_L_OFF`) | `Off` | — | Lock value (`A7R3_WBL_OFF`) | Title Case | Option | Proposed |
| `WB-023` | `半按` (`WB_G_L_S1`) | `S1 Hold` | `S1` | Lock value (`A7R3_WBL_S1`) | Title Case | Option | Proposed |
| `WB-024` | `连拍` (`WB_G_L_S2`) | `Burst` | `S2` | Lock value (`A7R3_WBL_S2_BURST`) | Title Case | Option | **Review:** HUD Row 4 (`WB-047`) uses `S2 LCK`; align wording (`S2 Burst` / `S2` vs `Burst`). |
| `WB-025` | `录像` (`WB_G_L_REC`) | `REC` | `Rec` | Lock value (`A7R3_WBL_REC`) | ALL CAPS | Option | Proposed (matches `WB-048` `REC LCK`) |
| `WB-026` | `常锁` (`WB_G_L_ON`) | `Locked` | `Hold` | Lock value (`A7R3_WBL_MANUAL`) & HUD fallback | Title Case | Status / Option | Proposed (or `Always` in sidebar / `LOCK` in HUD) |
| `WB-027` | `原厂` (`WB_G_D_STK`) | `Stock` | `Std` | Damping (`A7R3_WB_DAMP_STOCK`) | Title Case | Option | Proposed (duplicate ZH bitmap of `WB-017`) |
| `WB-028` | `快` (`WB_G_D_FST`) | `Fast` | — | Damping (`A7R3_WB_DAMP_FAST`) | Title Case | Option | Proposed (matches `WB-051` `FAST`) |
| `WB-029` | `慢` (`WB_G_D_SLW`) | `Slow` | — | Damping (`A7R3_WB_DAMP_SLOW`) | Title Case | Option | Proposed (matches `WB-052` `SLOW`) |
| `WB-030` | `极慢` (`WB_G_D_VSL`) | `Very Slow` | `V.Slow` | Damping (`A7R3_WB_DAMP_VERY_SLOW`) | Title Case | Option | Proposed (matches `WB-053` `VSLOW`) |
| `WB-031` | `冻结` (`WB_G_D_FRZ`) | `Freeze` | — | Damping (`A7R3_WB_DAMP_FREEZE`) | Title Case | Option | Proposed (matches `WB-054` `FREEZE`) |
| `WB-032` | `开` (`WB_G_ON`) | `On` | — | `WBR_BOX` ON | Title Case | Status | Proposed |
| `WB-033` | `关` (`WB_G_OFF`) | `Off` | — | `WBR_BOX` / `WBR2_WP` / `WBR2_CLAMP` OFF | Title Case | Status | Proposed (duplicate ZH bitmap of `WB-022`) |
| `WB-034` | `中` (`WB_G_MID`) | `Mid` | — | `WBR2_CLAMP` level 1 (±50%) | Title Case | Option | Proposed |
| `WB-035` | `强` (`WB_G_HIGH`) | `High` | `Str` | `WBR2_CLAMP` level 2 (±35%) | Title Case | Option | Proposed (`High` matches `a7r3_wb_ext.h:109` comment `2=High`) |
| `WB-036` | `执行` (`WB_G_EXEC`) | `Run` | `Go` | `WBR2_SAMPLE` button value | Title Case | Action | Proposed (paired with `Sample Now` or `Sample` -> `Run`) |
| `WB-037` | `长按采白` (`WB_G_BX_HOLD`) | `Hold WB` | `Hold` | **80px** sampling box header (idle / holding) | Title Case | Action hint | **Review:** very tight 80px header; `Hold to Sample` will NOT fit! |
| `WB-038` | `拖动移位` (`WB_G_BX_MOVE`) | `Moving` | `Drag` | **80px** sampling box header (dragging) | Title Case | Status | Proposed |
| `WB-039` | `采白成功` (`WB_G_BX_OK`) | `WB OK` | `OK!` | **80px** sampling box header (sample OK flash) | ALL CAPS | Status | Proposed (matches `WB-058` `WB SAMPLED OK`) |
| `WB-040` | `画面过暗` (`WB_G_BX_DARK`) | `Too Dark` | `Dark` | **80px** sampling box header (failure flash) | Title Case | Status | **Review:** `a7r3_wb_ext.c:1122` uses `WB_G_BX_DARK` for **all** `!g_ovl_flash_ok` errors, while toast (`line 2096`) distinguishes `-2` (`WB TOO DARK`) vs other (`WB SAMPLE ERR`). Decide whether to keep unified wording (`Failed` / `Error`) or split into two glyphs. |
| `WB-041` | `<kelvin>K`, `[+]<tint>`, `20%`, `40%`, `[+]<warm>%`, `[+]<mid_gm>`, `[+]<cool>%` | Keep formats | — | Sidebar dynamic values (`g_wb_asc_glyphs`) | Numeric | Value | Keep |
| `WB-042` | `<est_k>K  M+<est_t>` / `G<est_t>` / `G0` | Keep format | — | Sidebar footer telemetry (5×7 ASCII) | Numeric | Telemetry | Keep |
| `WB-043` | `<est_k>K` | Keep format | — | 74px HUD pill Row 2 (`g_wb_asc_glyphs`) | Numeric | Telemetry | **CRITICAL FIT ISSUE:** see Section 4 (`15000K` = 73px in 74px pill!) |
| `WB-044` | `M+<est_t>` / `G<est_t>` / `G0` | Keep format | — | 74px HUD pill Row 3 (5×7 ASCII) | Numeric | Telemetry | Keep |
| `WB-045`–`WB-057` | `LOCK`, `S1 LCK`, `S2 LCK`, `REC LCK`, `WP 40%`, `WP 20%`, `FAST`, `SLOW`, `VSLOW`, `FREEZE`, `CLAMP`, `CUSTOM`, `EXT WB` | Keep exact strings | — | 74px HUD pill Row 4 micro status (5×7 ASCII, `a7r3_wb_ext.c:1638-1650`) | ALL CAPS | Status | Keep (review `CUSTOM` -> `BIAS` for parity with `WB-021`?) |
| `WB-058`–`WB-061` | `WB SAMPLED OK`, `WB TOO DARK`, `WB SAMPLE ERR`, `WB BOX: HOLD TO SAMPLE` | Keep exact strings | — | Framebuffer toasts (`a7r3_wb_ext.c:2096, 2274`) | ALL CAPS | Toast | Keep |
| `WB-062` | `/tmp_bt/wb_cmd`, `/tmp_bt/wb_stat.txt`, `A7R3EXT\WB\WB_NNNN.WBP`, `SDK_WB_*` | N/A | — | Paths, KV keys, debug logs | — | Internal | Internal — do not translate |

---

## 3. Cross-Module Terminology Consistency Table

| Concept | Display Cal | Focus Bracket | Radial Menu | WB Ext (Sidebar) | WB Ext (HUD / Toast) | Recommended Standard |
| --- | --- | --- | --- | --- | --- | --- |
| Color temperature | `Color Temp` (`DCAL-006`) | — | — | `Ext. Temp` (`WB-006`) / `Kelvin` (`WB-019`) | `Kelvin` (`WB-019`) / `EXT WB` (`WB-057`) | Use `Color Temp` / `Ext. Temp` for parameters, `Kelvin` for mode |
| Tint / G-M | `Tint` (`DCAL-007`) | — | — | `Tint` (`WB-007`), `Mid G/M` (`WB-013`) | `G0` / `M+n` / `G-n` (`WB-044`) | `Tint` everywhere; `G/M` for green–magenta notation |
| Warm / Cool bias | — | — | — | `Warm Bias` / `Cool Bias` (`WB-012`, `WB-014`) | — | `Warm Bias` / `Cool Bias` |
| Hue / Saturation | `Hue`, `Saturation` (`DCAL-008`, `DCAL-009`) | — | — | — | — | `Hue`, `Saturation` (matches `en_US.json:239,241`) |
| Bracket shots/step/dir | — | `Shots`, `Step`, `Direction` (`FBV-004`, `006`, `008`) | `Brk` (`RAD-005`) / `FOCUS BRK` (`RAD-021`) | — | — | `Shots`, `Step`, `Direction` / `Dir.` |
| Progress / completion | — | `<done>/<total>` (`FBV-013`) | `Done` (`RAD-016`) | — | — | `<done>/<total>`; `Done` for editor close button |
| On / Off / Enable | — | `Start` / `Stop` (`FBV-002`, `003`) | `ON` / `OFF` (`RAD-013`, `014`) | `On` / `Off` (`WB-032`, `033`) | — | `On`/`Off` (Title Case in rows; ALL CAPS in micro hub/HUD) |
| Stock / Original / Custom | `STOCK`, `ORIG`, `CUSTOM`, `PRESET` | — | — | `Stock` (`WB-017`, `027`) | `CUSTOM` (`WB-056`) | `Stock` = factory default, `Custom` = user-edited, `Orig` = temp compare |
| Sample / Measure | — | — | — | `Sample Box`, `Sample Now`, `Run` | `Hold WB`, `WB OK`, `WB SAMPLED OK` | `Sample` for WB grey-world measurement |

---

## 4. Layout and Text-Width Budgets

> **Important:** Exact rendered pixel widths for the **future Adobe Source Sans Latin renderer** cannot be calculated yet because the font file, metrics, and rasterizer do not exist. Where an existing renderer (`5×7` ASCII at `6*scale` advance or `g_wb_asc_glyphs`) is used, exact measured widths are shown. All other widths are **available pixel budgets** derived directly from C source constants.

### 4.1 Display Calibration (`168×416` sidebar, `a7r3_display_cal.c:25-28, 507-598`)

| Surface / Element | Total Box (W×H) | Padding / Reserved | Max Text Budget (W) | Current Renderer | Measured / Status |
| --- | --- | --- | --- | --- | --- |
| Header title (`DCAL-001`) | 168×30 | Left `x=10`, right badge `CUSTOM` = `35px` (`6*6-1`), min gap `10px` | **≤103px** | Alpha4 bitmap (`DC_GLYPH_TITLE`) | Cannot yet measure in Source Sans; PR #17 yahei `Display Cal` = `90px` (fits) |
| Header badge (`DCAL-002`..`005`) | 168×30 | Right-aligned `x=158` | **≤45px** | 5×7 ASCII scale 1 | **Fits:** `CUSTOM` = `35px`, `PRESET` = `35px`, `STOCK` = `29px`, `ORIG` = `23px` |
| Row labels (`DCAL-006`..`012`) | 156×46 (`rx=6`) | Label `x=10`, value `-10`/`+10` = `34px` (`3*12-2`), min gap `8px` | **≤106px** | Alpha4 bitmap | Cannot yet measure in Source Sans; PR #17 `Color Temp` = `77px`, `Saturation` = `68px` (both fit easily) |
| Row values (`DCAL-013`) | Right-aligned `x=158` | 3 chars max (`-10` / `+10`) | **≤34px** | 5×7 ASCII scale 2 | **Fits:** `3*12-2 = 34px` |
| Footer hint (`DCAL-014`) | 168×26 (`y=389..415`) | 4px each side | **≤160px** | Alpha4 bitmap (`DC_GLYPH_HINT`) | **Tight:** PR #17 `OK:Confirm Fn:Compare MENU:Cancel` needed 8px font to hit `153px`. Recommend shorter `OK Set  Fn Orig  MENU Exit`. |

### 4.2 Focus-Bracketing Overlay (`168×260` sidebar + `112×52` compact, `a7r3_focus_bracket_view.c:21-40, 129-242`)

| Surface / Element | Total Box (W×H) | Padding / Reserved | Max Text Budget (W) | Current Renderer | Measured / Status |
| --- | --- | --- | --- | --- | --- |
| Header title (`FBV-001`) | 168×34 | 8px each side | **≤152px** | Alpha4 bitmap | Cannot yet measure in Source Sans; target `Focus Bracket` ≤140px |
| Row 0 button (`FBV-002`, `003`) | 152×42 | Centered | **≤136px** | Alpha4 bitmap | **Fits easily** (`Start`/`Stop` are short) |
| Row 1–2 labels (`FBV-004`, `006`) | 152×42 | `FBV_LABEL_X=18`, `FBV_VALUE_RIGHT=154`, 2-digit value `24px` (`2*12`), gap `8px` | **≤104px** | Alpha4 bitmap | **Fits easily** (`Shots`, `Step`) |
| Row 3 label + dir (`FBV-008`..`011`) | 152×42 | `x=18..154` = **136px shared** (8px min gap -> **128px combined**) | **Label ≤58px + Val ≤70px** | Alpha4 bitmap | **Tight:** `Direction` + `Near-Far` may crowd `128px`. Keep short option `Dir.` + `Near-Far` if needed. |
| Footer hint (`FBV-012`) | 168×24 (`y=236..260`) | 4px each side | **≤160px** | Alpha4 bitmap | Cannot yet measure in Source Sans; target `OK Start  MENU Close` ≤150px |
| Compact counter (`FBV-013`) | 112×52 | 2px border + accent bar | **≤104px** | 5×7 ASCII scale 3 (`18px/char`) | **Fits:** `99/99` = `5*18 = 90px` (14px margin; note `tx` formula uses `n*18`, not `n*18-3`) |

### 4.3 Radial Menu (`216×216` ring + `640×480` configurator, `a7r3_radial_menu.c:30-103, 378-595`)

| Surface / Element | Total Box (W×H) | Anchor / Reserved | Max Text Budget (W) | Current Renderer | Measured / Status |
| --- | --- | --- | --- | --- | --- |
| Live ring sector labels (`RAD-001`..`011`) | `R_in=36..R_out=106` (mid `R=70`) | Centered at `k_slot_lbl_x/y`, 45° sector arc ≈ **55px chord** at `R=70` | **≤40px** (safely clear of 3px inter-sector gap) | Alpha4 bitmap | **Tight!** Must stay compact (`LUT`, `D-Exp`, `Cal`, `Brk`, `Wave`, `WB`, `4:3`, `B14`, `Mask`, `L-Exp`, `Empty`). Do **not** resize ring. |
| Center hub (`RAD-012`..`014` & selected act) | `R=28` (**56px diameter**) | Line 1 `y=102`, line 2 `y=117` (chord narrows off-center!) | **≤44px** line 1; **≤32px** line 2 | Alpha4 bitmap | **Tight:** `ON`/`OFF` fit comfortably at `y=117`; action labels must stay ≤40px. |
| Configurator header (`RAD-015`) | 640×52 | `x=20`, Done button at `x=548` | **≤500px** | Alpha4 bitmap | **Fits easily** |
| Configurator Done (`RAD-016`) | 74×28 | Centered at `x=585` | **≤62px** | Alpha4 bitmap | **Fits easily** (`Done`) |
| Configurator box tag (`RAD-018`..`028`) | 152×54 | `bx+12, by+33`; right glyph center `bx+116` | **≤72px** (to avoid colliding with right glyph) | 5×7 ASCII scale 1 | **Fits:** longest `DISPLAY CAL` / `EXT SHUTTER` = `11*6 = 66px` |
| Configurator footer (`RAD-017`) | 640×38 | Centered at `x=320` | **≤616px** | Alpha4 bitmap | **Fits easily** |

### 4.4 White-Balance Extension (`168×416` sidebar + `74×88` HUD + `80×100` box, `a7r3_wb_ext.c:33-38, 102-112, 164-167, 1110-1672`)

| Surface / Element | Total Box (W×H) | Padding / Reserved | Max Text Budget (W) | Current Renderer | Measured / Status |
| --- | --- | --- | --- | --- | --- |
| Sidebar header (`WB-001`) | 168×34 | `x=12`, dot `x=110..118`, page pill `x=124..160` | **≤92px** | Alpha4 bitmap | **Tight:** `WB Ext` fits easily; `White Balance Ext` will **not** fit. |
| Sidebar page pill (`WB-003`, `004`) | 36×20 | Centered | **≤30px** | Alpha4 bitmap | **Fits:** `1/2`, `2/2` (`23px` current) |
| Sidebar P1/P2 labels + values (`WB-005`..`036`) | 152×48 (`x=8..160`) | Label `x=18`, value right `x=152` -> **134px shared** (gap `6px`) | **≤128px combined** (e.g. label ≤70px + val ≤58px) | Alpha4 bitmap + `g_wb_asc_glyphs` | **Tight on combos:** `Ext. Temp` + `15000K` (`g_wb_asc_glyphs` `15000K` = **73px**!) leaves only `55px` for label! Needs compact Source Sans sizing for digits & labels. |
| Sidebar footer telemetry (`WB-042`) | 168px wide (`y=381`) | Centered | **≤156px** | 5×7 ASCII scale 1 | **Fits:** worst case `15000K  M+10` = `12*6 = 72px` |
| Sidebar footer hint (`WB-002`) | 168px wide (`y=399`) | Centered | **≤156px** | Alpha4 bitmap | Cannot yet measure in Source Sans |
| Live HUD Row 1 mode (`WB-018`..`021`, `026`) | 74×24 | 1px border each side, 4px pad | **≤64px** | Alpha4 bitmap | **Tight:** `Monitor` / `Raw Gain` may crowd `64px`; use `Mon`, `Gain`, `Kelvin`, `Bias`, `Locked` if tight. |
| Live HUD Row 2 Kelvin (`WB-043`) | 74px wide | 1px border each side (**72px inner**) | **≤68px** | `g_wb_asc_glyphs` (13px) | **CRITICAL:** Current `15000K` = `9+1+11+1+12+1+12+1+12+1+12` = **73px**! Overflows 72px inner width by **1px** (touches border). Must be narrower in Source Sans atlas. |
| Live HUD Row 3 tint (`WB-044`) | 74px wide | 1px border each side | **≤68px** | 5×7 ASCII scale 1 | **Fits:** `G-10`/`M+10` = `4*6 = 24px` |
| Live HUD Row 4 micro status (`WB-045`..`057`) | 74px wide | 1px border each side | **≤68px** | 5×7 ASCII scale 1 | **Fits:** longest `REC LCK` = `7*6 = 42px` |
| Sampling box header (`WB-037`..`040`) | 80×19 | 2px rounded corner each side | **≤72px** | Alpha4 bitmap | **Very tight:** `Hold WB`, `Moving`, `WB OK`, `Too Dark` target ≤64px. Note stale comment says `128x128` (`line 1166`), compiled box is `80x80` (`line 36`). |
| Toasts (`WB-058`..`061`) | System toast width | `a7r3_fb_toast_show` | System-managed | 5×7 ASCII | **Fits** (existing English) |

---

## 5. Dynamic-String & Edge-Case Analysis

| ID | Format | Shortest Case | Longest / Worst Case | Measured / Budget Impact |
| --- | --- | --- | --- | --- |
| `DCAL-013` | `k_lvl21_labels[val+10]` | `"0"` (10px at scale 2) | `"-10"` / `"+10"` (34px at scale 2) | Fixed 34px reserved; safe |
| `FBV-005` | `shots` (3..99) | `"3"` (12px) | `"99"` (24px) | Fixed right-align; safe |
| `FBV-007` | `step_idx + 1` (1..10) | `"1"` (12px) | `"10"` (24px) | Fixed right-align; safe |
| `FBV-013` | `<done>/<total>` | `"0/3"` (54px at scale 3) | `"99/99"` (90px at scale 3) | Fits inside 112px compact window (104px inner) |
| `RAD-029` | `S<1..8>` | `"S1"` (12px) | `"S8"` (12px) | Always 2 chars; safe |
| `WB-041` | `<kelvin>K` | `"1500K"` (~55px in `g_wb_asc_glyphs`) | `"15000K"` (**73px** in `g_wb_asc_glyphs`) | **Critical** in both sidebar row (`Ext. Temp` + `15000K`) and 74px HUD pill |
| `WB-041` | `[+]<warm>%` / `[+]<cool>%` | `"0%"` | `"-20%"` / `"+20%"` | Safe in sidebar row |
| `WB-042` / `WB-044` | `est_k` + `M+`/`G` tint | `"1500K  G0"` (54px) | `"15000K  M+10"` (72px) | Fits 168px footer and 74px HUD |

No user-configurable free-text strings appear in any of the four custom OSD modules (LUT filenames only appear in `a7r3_lut_view.c`, which is excluded from active translation).

---

## 6. Unsupported Glyph & Repertoire Analysis

Planned initial Latin atlas repertoire: **printable ASCII `U+0020`–`U+007E` plus `U+00B1` (`±`)**.

| Character | Code Point | Where Proposed / Mentioned | In Initial Repertoire? | Recommendation |
| --- | --- | --- | --- | --- |
| Printable ASCII (`A–Z`, `a–z`, `0–9`, `+`, `-`, `%`, `/`, `:`, `.`, space) | `U+0020`–`U+007E` | All 4 modules | **Yes** | Primary repertoire |
| Plus-minus `±` | `U+00B1` | Reserved for planned atlas (`CURRENT_HANDOFF.md`) | **Yes** | Keep (not currently required by active literals, useful for WB clamp/tint documentation if ever displayed) |
| Middle dot `·` | `U+00B7` | Optional hint separator in `DCAL-014` (`OK Set · Fn Orig · MENU Exit`) | **No** | Do **not** silently approximate; use plain ASCII separator (`  ` or `/`) or explicitly approve expanding repertoire |
| Right arrow `→` | `U+2192` | Optional direction indicator in `FBV-009`/`010` (`Near→Far`) | **No** | Do **not** silently approximate; use `Near-Far` / `Far-Near` unless repertoire is expanded to include `U+2192` |

All other proposed English strings use strictly `U+0020`–`U+007E`.

---

## 7. Ambiguous Translations & Discrepancies Requiring Human Review

1. **`DCAL-014` (`OK确认 Fn对比 MENU取消`):** Confirm separator (`  ` vs `/`) and short wording (`OK Set  Fn Orig  MENU Exit` vs `OK Confirm  Fn Orig  MENU Cancel`).
2. **`FBV-001` (`包围对焦`):** Confirm `Focus Bracket` vs `Focus Brk` (for 168px header).
3. **`FBV-008`–`FBV-011` (`方向` + `近到远` / `远到近` / `围绕焦点`):** Confirm `Direction` vs `Dir.`, `Near-Far` / `Far-Near`, and `Around` vs `Center`.
4. **`RAD-003` (`重曝`), `RAD-005` (`包围`), `RAD-007` (`白平衡`), `RAD-011` (`长曝`):** Confirm compact 40px sector abbreviations (`D-Exp`, `Brk` vs `FB`, `WB` vs `AWB`, `L-Exp`).
5. **`RAD-018`–`RAD-028` configurator boxes:** Currently display **both** English `act_tag` (`DISPLAY CAL`) and Chinese glyph (`校色`). Decide whether EN locale hides the duplicate glyph or renders a single unified label.
6. **`WB-001` (`白平衡增强`):** Confirm `WB Ext` vs `AWB Ext` inside the ~92px header slot.
7. **`WB-012` (`暖光偏置`) & `WB-013` (`混合G/M`):** Confirm `Warm Bias` (clean-white pull <3500K) and `Mid G/M` (3500–5500K range) vs `Mix G/M` (mixed light).
8. **`WB-024` (`连拍` vs HUD `S2 LCK`):** Confirm `Burst` vs `S2` / `S2 Burst` for sidebar–HUD parity.
9. **`WB-040` (`画面过暗` vs `WB SAMPLE ERR`):** `a7r3_wb_ext.c:1122` uses `WB_G_BX_DARK` for all failure codes (`!g_ovl_flash_ok`), whereas toast (`line 2096`) distinguishes `-2` (`WB TOO DARK`) vs other (`WB SAMPLE ERR`). Decide whether to keep unified `Error` / `Failed` or split into two status labels in Phase 3 implementation.
10. **Proposed inventory corrections (do NOT edit `PHASE3_TRANSLATION_INVENTORY.md` silently):**
    - Note stale source comments: `a7r3_radial_menu.c:24,480` say `176x176` (actual `RAD_W`/`RAD_H` = `216`); `a7r3_wb_ext.c:1166` says `128x128` (actual `WB_OVL_BOX_SZ` = `80`).
    - Note `WB_HUD_W = 74` exact overflow finding for `15000K` (`73px` in `72px` inner width) using existing `g_wb_asc_glyphs`.

---

## 8. Font Provenance & Licensing Decisions

Existing generator scripts (`tools/gen_dcal_font.py`, `tools/gen_fb_view_font.py`, `tools/gen_radial_menu_font.py`, `tools/gen_wb_font.py`) reference Windows-only `C:\Windows\Fonts\msyh.ttc` / `msyhbd.ttc`. These are **not** the approved Phase 3 Latin font.

### Maintainer Decisions Recorded (`2026-12-28`)

- **Approved wording:** The recommended English wording in Section 2 is **provisionally approved** for initial Phase 3 implementation. After implementation, the maintainer will review the entire English UI and compile a fix list.
- **Approved font family:** **Adobe Source Sans Pro** (locally available on this Windows laptop).
- **Temporary staging location:** `tools/i18n/` (12 `SourceSansPro-*.otf` files placed there temporarily for atlas generation).
- **Primary candidate weights & SHA-256 hashes (recorded for reproducibility):**
  - `SourceSansPro-Regular.otf` (`102,376` bytes): `0F2E883207335EB98298D4E5669B76300424F836D9787C9F2A4FF7EEB9EBCA44`
  - `SourceSansPro-Semibold.otf` (`102,460` bytes): `FCAB4121355CB759955C3B79EA2FF45D1A2D7E370A4BEF1B6AF71A7C0AB31B98`
  - `SourceSansPro-Bold.otf` (`104,684` bytes): `4511E0CC630E7EC5A186F938E63A9C6A836488CA259273A96CBCAED4388B0D99`

> **Mandatory Cleanup Reminder:** Do **NOT** commit any `tools/i18n/SourceSansPro-*.otf` files to Git. They are staged in `tools/i18n/` **temporarily only** and **must be deleted** after the shared Latin atlas header is generated and verified.

### Font / Atlas Technical Record (Implemented)

1. **License & attribution (SIL Open Font License 1.1):** The embedded rasterized bitmaps in `src/core/a7r3_latin4_font.h` are derived from **Adobe Source Sans Pro** (© Adobe / Paul D. Hunt), licensed under the **SIL Open Font License 1.1 (OFL-1.1)**. No raw `.otf` font files are committed or redistributed in this repository. Attribution and OFL-1.1 terms are preserved in `CREDITS.md` and this document; the font data retains its OFL-1.1 terms and is not relicensed under GPL-3.0.
2. **Rasterizer version pinned:** Generated with `tools/gen_latin4_atlas.py`, FreeType `2.13.3`, mode `ss2`, row-major 4-bit alpha packed 2 px/byte (high nibble first).
3. **Required glyph repertoire:** Locked to `U+0020`–`U+007E` + `U+00B1` (96 glyphs; plain ASCII alternatives used instead of `U+00B7` and `U+2192`).
4. **Embedded faces & sizes:** `g_a7r3_l4_title_15b` (`Bold @ 15 px`), `g_a7r3_l4_body_13r` (`Regular @ 13 px`), `g_a7r3_l4_num_13b` (`Bold @ 13 px`), `g_a7r3_l4_ui_11s` (`Semibold @ 11 px`) — `16,363 B` estimated `.rodata`.
5. **Fallback behavior:** Deterministic fallback glyph for unsupported/invalid UTF-8 sequences, host-tested in `tests/test_draw_latin4.c` (653 checks passing).

---

## 9. Protected Implementation Constraints

- Preserve existing **Chinese rendering paths** (`*_font.h` bitmaps and `a7r3_draw_alpha4_s`) untouched for Chinese locale.
- Preserve **runtime i18n architecture** (`src/core/a7r3_i18n.h`). Do **not** reintroduce compile-time `A7R3_LOCALE_EN` / `A7R3_UI_TEXT`.
- Preserve **existing panel dimensions and positions** (`168×416`, `168×260`, `112×52`, `74×88`, `80×100`).
- Preserve **radial menu geometry** (`216×216`, `RAD_X=212`, `RAD_Y=132`, `k_slot_lbl_*`, `k_slot_dot_y`, `CFG_*`) and **touch/joystick hit-testing**.
- Preserve **focus-bracketing overlay auto-show/sticky/close behavior**, **WB HUD/sidebar update logic**, and all camera feature/configuration behavior.
- Do **not** modify existing Chinese font generator scripts (`tools/gen_*_font.py`).
- Do **not** expand scope to Live LUT view (dormant `a7r3_lut_view_font_en.h` is reference only) or Double Exposure.

---

## 10. Approval Milestone Acceptance Checklist

- [x] Maintainer provisionally approved recommended English wording for initial Phase 3 implementation (`2026-12-28`); full UI review & fix list to follow after implementation.
- [x] Cross-module terminology table (Section 3) provisionally accepted as baseline.
- [x] Tight layout choices provisionally accepted (`DCAL-014`, `FBV-008`..`011`, radial sector labels, `WB-001`, `WB-037`..`040`; `WB-043` `15000K` fit to be solved in the Source Sans atlas).
- [x] Repertoire locked (`U+0020`–`U+007E` + `U+00B1`, with no unapproved `·` or `→`).
- [x] Font family decided: **Adobe Source Sans Pro** (temporary local files in `tools/i18n/` — SHA-256 recorded for `Regular`, `Semibold`, `Bold`).
- [x] **Font license & attribution recorded:** Adobe Source Sans Pro under SIL Open Font License 1.1 (recorded in `CREDITS.md` and Section 8 above).
- [ ] **Mandatory follow-up:** Delete all temporary `tools/i18n/SourceSansPro-*.otf` files after atlas generation is finalized (do **not** commit them).
- [x] **English terminology corrected & polished:** Updated in commits `05d4b01` (11 strings) and `6e8bfb0` (`MSG_T7_288` -> `Double Exposure`).
- [x] Native focus-bracketing menu confirmed out of scope for Phase 3 OSD.
- [x] Zero production code, font assets, or geometry modified during this milestone.

---

## 11. Source Files Inspected

- `CURRENT_HANDOFF.md`
- `docs/PHASE3_TRANSLATION_INVENTORY.md`
- `docs/PHASE3_BRANCH_RECONCILIATION.md`
- `src/modules/a7r3_display_cal.c` (lines 25–28, 450–620; `render_and_present`, `draw_right_ascii`)
- `src/modules/a7r3_display_cal.h` (lines 1–60)
- `src/modules/a7r3_focus_bracket_view.c` (lines 1–260; `render_sidebar`, `render_compact`)
- `src/modules/a7r3_radial_menu.c` (lines 1–620; `radial_render_ring_buf`, `cfg_render`, `act_tag`)
- `src/modules/a7r3_wb_ext.c` (lines 1–120, 164–170, 1080–1680, 2080–2115, 2260–2290; `wb_ovl_render`, `wb_panel_render`, `wb_hud_render`)
- `src/modules/a7r3_wb_ext.h` (lines 1–130)
- `src/modules/a7r3_wb_font.h` (lines 1150–1196; `g_wb_asc_chars`, `g_wb_asc_glyphs`)
- `src/core/a7r3_draw.c` (lines 105–284; `a7r3_draw_alpha4_s`, `a7r3_draw_text_ascii_s`)
- `src/modules/a7r3_native_tab7.c` (grep for `PROC_ID_EXT_FB_*` / `STR_SYN_FB_*`)
- `tools/i18n/en_US.json` (grep for Phase 2 terminology parity)

---

## 12. Known Limitations & Unresolved Questions

- Exact pixel widths in Adobe Source Sans cannot be verified until the font file is chosen and the shared Latin renderer/atlas is prototyped.
- No host C compiler or ARMv7 cross-compiler is installed in this environment; no builds or hardware tests were run (documentation-only milestone).
- Final wording decisions in Section 7 and font provenance decisions in Section 8 remain open for maintainer sign-off before implementation begins.
