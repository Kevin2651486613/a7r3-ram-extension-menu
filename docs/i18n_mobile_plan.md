# Sony α7R III Extension Menu — Runtime i18n Migration Plan (`v3.4`)

**Document Status:** Locked `v3.4` audit baseline with implementation tracking (Phase 2 source/catalog migration implemented; build and camera acceptance gates pending)  
**Target Firmware:** Sony α7R III / ILCE-7RM3 (`v3.10` / `CX62001_CN2`, ARMv7-A)  
**Planning Branch:** `docs/i18n-mobile-plan-v34` (branched directly from detached `v3.4` / `64902c8`)  
**Upstream Baseline:** `v3.4` (`64902c8747856ae42a625230e4c238352fc3fff5`, `upstream/feat/native-tab7-a1` at `0` commits ahead)  
**Preserved EN Reference:** `source-14108e6` / `feat/english-localization` (`14108e6`, untouched)

---

## 1. Verified `v3.4` (`64902c8`) Baseline & Retired Constraints

### 1.1 Git & Cross-Branch Lineage

| Item | Ref / Commit | Notes |
| --- | --- | --- |
| Planning Branch | `docs/i18n-mobile-plan-v34` | Branched directly from `v3.4` (`64902c8`) |
| Upstream `v3.4` Tag | `64902c8747856ae42a625230e4c238352fc3fff5` | `upstream/feat/native-tab7-a1` is at `64902c8` (`0` commits ahead); `upstream` push URL set to `no_push` |
| Fork `main` (Untouched) | `3af752f` | Clean, untouched |
| Previous Planning Branch (Untouched) | `agmobi18n` (`6f4fcab`) | Based on fork `main`, kept untouched |
| Upstream `main` Snapshot (Untouched) | `upstream-v34-base` (`9db0218`) | Kevin's `main` branch (older `0x7f60` / `0x7f0105ffu` snapshot), untouched |
| User EN Reference (Untouched) | `source-14108e6` (`14108e6`) | Source of existing ZH→EN reference strings; do **not** merge/rebase onto `v3.4` |
| Cross-Branch Loader Files | `src/loader/a7r3_flash_loader.c`, `tools/test_plugin/test_marker_plugin.py` | Live on `upstream/feat/persistent-entry-flash` (not present on `v3.4`) |
| Derived Translation Dumps | `build/en_14108e6_pairs.json`, `build/v34_new_cjk.json` | Gitignored generated dumps derivable via `git show 14108e6:<file>` |

### 1.2 Measured `v3.4` Binary Lineage (Direct On-Disk Measurement)

| Path | Size (bytes) | SHA-256 | Notes |
| --- | ---: | --- | --- |
| `prebuilt/demo_native_tab7_ram.so` | `871,264` | `d7686e4da932355482edccf08b61281bbd3cfbf6182ea091f8fc0d92356c7f10` | USB injection artifact |
| `sd_card/A7R3EXT/PLUGIN.SO` | `893,396` | `8ba4197c74916834d18aff0425644ec8675b5e0e8d257dcb92732f6b029d2bac` | SD pack artifact (**`+22,132 B`** vs `prebuilt/`) |
| `prebuilt/a7r3_fl4.ko` | `46,304` | `b87a5b9e8e43215d8c96152485658bbb23203420241d30844a4f05682ef9f143` | Kernel module (no UI) |
| `prebuilt/a7r3_dma.ko` | `10,512` | `509616becf13c3ae17f609e8c7899ee8a5f1294f5874c44f1288e6bce4e61840` | PTP RAW DMA kmod (no UI) |

- **Delta Cause (`+22,132 B`, Closed in Phase 0):** Both artifacts were built with the same toolchain (`clang version 18.1.8` / `Linker: LLD 18.1.8`), identical `DT_NEEDED` (`libc.so.6`, `libdl.so.2`, `libpthread.so.0`), `FLAGS: SYMBOLIC BIND_NOW`, no `DT_RELCOUNT`, and identical `UND` symbols. `prebuilt/demo_native_tab7_ram.so` (`871,264 B`) was last updated in commit `d51d6fa` (pre-`ptp_raw`), whereas `sd_card/A7R3EXT/PLUGIN.SO` (`893,396 B`) was rebuilt in `e2a32b3` / `2352783` with `ptp_raw` (primary `.text` delta `+17,128 B`).
- **Runtime `.bss`:** `~10.76 MiB` in RAM — keep new static `.bss` added by i18n minimal (only the 4-byte atomic `g_ui_lang`).
- **Stale `README.md` Note:** `README.md` lines 42, 43, and 279 still reference `v3.3` and `PLUGIN.SO` = `671,796 B`. Treat the measured values above as the baseline; leave `README.md` untouched in this task.

### 1.3 Verified `v3.4` Hook Bounds, IDs & Retired Constraints

Verified directly in `src/modules/a7r3_native_tab7.c`:

- **`tab7_text_setstr_hook()` (line 2651–2653):** intercepts `res_id >= STR_SYN_BASE && res_id <= 0x7f0107ffu` (`[0x7f010000 .. 0x7f0107ff]`).
- **`PROC_ID_EXT_MAX` (line 194):** `0x7f7f` (routing check at line 2726).
- **`STR_SYN_GRP_CFG_G` (line 507):** `0x7f0105fbu` (`case` at line 2544).
- **`STR_SYN_*` macros:** **`309`** `#define`s (`0` duplicates), max value **`0x7f010701u`** (`STR_SYN_PTP_RAW_G`).
  - **`44`** range-base markers not in `switch`.
  - **`265`** unique `switch` cases inside `lookup_synthetic_utf8()` (**`224`** static + **`41`** conditional).
- **Retired Constraint:** The older `0x7f0105fbu` / `0x7f0105ffu` upper-bound cap from earlier drafts / Kevin's `main` snapshot (`9db0218`) is **retired** — superseded by `v3.4` (`0x7f0107ffu` hook range, current max `0x7f010701u`, leaving `0x7f010702u..0x7f0107ffu` available without expanding the hook).
- **`a7r3_ui_locale.h`:** **Absent** on `v3.4` (exists only on `14108e6` / fork `main`).

### 1.4 Persistent-Entry Loader Limit (`tools/export_sd_pack.py` & `upstream/feat/persistent-entry-flash`)

- `tools/export_sd_pack.py:31`: `PLUGIN_MAX_BYTES = 2 * 1024 * 1024 - 1` (`# matches upgraded A7R3PRE.SO (2 MiB mmap cap)`).
- `tools/export_sd_pack.py:32`: `LEGACY_LOADER_PLUGIN_LIMIT = 512 * 1024`.
- `tools/export_sd_pack.py:218–220`: Any `PLUGIN.SO >= 512 KiB` requires the upgraded `/etc/A7R3PRE.SO` (`2 MiB` mmap cap, `sha256 bdc0cf60...`); the legacy 512 KiB loader (`ec8eda0e...`) rejects it.
- **Verified in Phase 0 (`upstream/feat/persistent-entry-flash:src/loader/a7r3_flash_loader.c` lines 26 & 285):** `PLUGIN_CAP = (2UL * 1024UL * 1024UL)` (`2,097,152 B` transient anonymous `mmap`) with `if (total >= PLUGIN_CAP) return -7;` → exact strict maximum accepted file size is **`2,097,151 B` (`2 MiB - 1`)**, matching `PLUGIN_MAX_BYTES`.

### 1.5 Verified Source Audit Figures (`v3.4` On Disk)

| File | Verified Measurement (`64902c8`) | Localization Scope |
| --- | --- | --- |
| `src/modules/a7r3_native_tab7.c` | `309` `STR_SYN_*` (`44` range-base, `224` static + `41` conditional cases); `g_page_nodes[3]` (`6`, `6`, `5` items at lines 1412, 1875–1877) | Phase 2 (`TextSprite`) |
| `src/modules/a7r3_video_mod.c` | **`19`** entries in `g_vid_presets[VID_PRESET_COUNT]` (line 78): **`13`** ASCII short labels, **`6`** CJK oversampling labels, **`22`** CJK guides (**`16`** single-guide + **`3`** dual-guide rows: `"30p 200M"`, `"24p 200M"`, `"25p 200M"`; **`28`** non-comment CJK literals total) | Phase 2 (`TextSprite`; keep `13` ASCII labels neutral) |
| `src/modules/a7r3_lut.c` | **`8`** static non-comment CJK literals (`"关闭"` ×4, `"内置默认 (.zplook)"`, `"内置默认 (.bin)"`, `"刷新LUT包"`, `"LUT包"`) | Phase 2 (static fallbacks only; SD pack/look names stay dynamic) |
| `src/modules/a7r3_shutter_sfx.c` | **`2`** static non-comment CJK literals (`"内置测试音效"`, `"SD卡暂无WAV (点击刷新)"`) | Phase 2 (static fallbacks only; SD WAV filenames stay dynamic) |
| `src/modules/a7r3_display_cal_font.h` | **`9`** glyph `uint8_t` arrays (**`7,592 B`** compiled `.rodata` array bytes; `.h` file `32,708 B`) | Phase 3 (panel renderer) |
| `src/modules/a7r3_lut_view_font.h` | **`11`** glyph `uint8_t` arrays (**`8,684 B`** compiled `.rodata` array bytes; `.h` file `37,570 B`) | Phase 3 (panel renderer) |
| `src/modules/a7r3_focus_bracket_font.h` | **`10`** glyph `uint8_t` arrays (**`7,809 B`** compiled `.rodata` array bytes; `.h` file `33,871 B`) | Phase 3 (panel renderer) |
| `src/modules/a7r3_radial_menu_font.h` | **`17`** glyph `uint8_t` arrays (**`12,179 B`** compiled `.rodata` array bytes; `.h` file `52,828 B`) | Phase 3 (panel renderer) |
| `src/modules/a7r3_wb_font.h` | **`59`** `uint8_t` arrays (**`40`** unique `WB_G_*` CJK/UI glyphs with no aliases + **`19`** ASCII glyphs, **`31,516 B`** compiled `.rodata` array bytes; `.h` file `137,825 B`) | Phase 3 (panel renderer) |
| `src/modules/a7r3_config.c` | `CFG_MAX_ENTRIES = 128u` (line 37); `ui_lang` registered as `CFG_INT` in Phase 1 (`89/128` entries) | Phase 1 (persistence) |

> **Font Totals Across 5 Headers:** **`87`** CJK/UI `uint8_t` arrays (**`67`** new in `v3.4`: `10 + 17 + 40`) + **`19`** ASCII arrays = **`106`** total `uint8_t` arrays (**`67,780 B`** compiled `.rodata` array bytes; `.h` source files total `294,802 B`).

**Verified Menu Placement for Language Selector (`a7r3_native_tab7.c`):**
- Config group page: **`g_grp_cfg_page`** / **`g_grp_cfg_nodes[3]`** / **`g_grp_cfg_ptrs[3]`** (lines 1169–1174, 1694–1697), mounted at `g_p3_nodes[3]` (`g_grp_cfg_root_props`, line 1725):
  - `[0]`: `g_p4_cfg_auto_props` (Auto-save, line 736)
  - `[1]`: `g_p4_cfg_save_props` (Save now, line 737)
  - `[2]`: `g_p2_rst_props` (Reset all, line 723)
  - **Implemented `[3]` on `feat/i18n-runtime-v34`:** Language selector (`"语言 / Language"`, endonyms `"中文"` / `"English"`), with `g_grp_cfg_nodes[4]` / `g_grp_cfg_ptrs[4]` and new `STR_SYN_*` IDs `0x7f010702u..0x7f010705u`.
- **`PROC_ID_EXT_RESET_ALL` (`0x7f09`, line 85; handler lines 3608–3641):** Resets feature modules and calls `a7r3_config_mark_dirty()`, leaving `cfg.autosave` untouched.

---

## 2. Locked Decisions

1. **Languages (This Pass):** `zh_CN` (`0`, default) and `en_US` (`1`) only. Catalog schema and API must be extensible to additional languages with zero feature-module edits.
2. **Persistence & Reset All Policy:** Add `ui_lang` (`CFG_TYPE_INT`, `0 = zh_CN`, `1 = en_US`) to `src/modules/a7r3_config.c` (`A7R3EXT\CONFIG.CFG`). **`PROC_ID_EXT_RESET_ALL` must leave `ui_lang` untouched** so users can never be flipped into an unreadable language.
3. **Standardized Public API Naming:**
   - `const char *a7r3_tr(enum a7r3_msg_id id);`
   - `unsigned a7r3_tr_fmt_u(char *dst, unsigned cap, enum a7r3_msg_id id, unsigned val);`
   - `const char *a7r3_tr_plural(enum a7r3_msg_id id_one, enum a7r3_msg_id id_other, unsigned n);`
   - `void a7r3_i18n_set_lang(unsigned lang);` / `unsigned a7r3_i18n_get_lang(void);` (matches the implemented Phase 1 API)
   - **Fallback Chain:** active lang → `en_US` → `zh_CN` → `"?"` (never returns `NULL` to `TextSprite::SetString`).
4. **Out of Scope (Explicitly Excluded):**
   - Keep **all** `a7r3_fb_toast_show()` calls unchanged (including `a7r3_wb_ext.c`'s 2 toasts).
   - Keep the `a7r3_double_exp.c` JPEG browser UI unchanged.
5. **Upstream PR-Readiness & Repo Hygiene:**
   - Default `ui_lang = 0` (`zh_CN`) preserves upstream behavior out of the box.
   - Commit generated C/H translation tables alongside `tools/i18n/*.json` + `tools/gen_i18n.py` so upstream builds do **not** require a mandatory codegen step.
   - Leave `desktop/`, `tools/a7r3_addon_console.py`, `src/legacy/`, `README.md`, compiler stripping flags, and tracked `prebuilt/*.so` / `sd_card/A7R3EXT/PLUGIN.SO` untouched.
   - Normalize `"5 Ghz Wi-Fi"` → `"5 GHz Wi-Fi"` when porting reference EN strings from `14108e6`.

---

## 3. Architecture & Build Constraints

1. **Selected Approach — Approach A:** Compiled-in indexed `.rodata` string tables behind `a7r3_tr(msg_id)`, paired with a single shared packed 4-bit Latin-1 atlas in Phase 3 (avoiding ~80 KiB/language of duplicated per-phrase bitmaps). Approach B (external SD-card `.BIN` language packs) is deferred unless future language count threatens the loader cap.
2. **Thread Safety & Zero Static `.bss`:**
   - Immutable `const` translation tables (`static const char *const`).
   - Atomic language index using `__atomic_load_n` (`__ATOMIC_ACQUIRE`) / `__atomic_store_n` (`__ATOMIC_RELEASE`) — matching existing `__atomic_*` usage in `src/core/a7r3_sys.c`.
   - Zero mutexes/blocking in `tab7_text_setstr_hook()`.
   - Formatters write into caller-owned `(char *dst, unsigned cap)` buffers with guaranteed NUL termination; store raw scan counts so language switches never leave stale pre-baked scan messages.
3. **ID Separation:** Keep existing `STR_SYN_*` hex values unchanged. `lookup_synthetic_utf8()` maps them to `a7r3_tr(msg_id)` using a dense internal `enum a7r3_msg_id`; non-Tab7 UI strings use `enum a7r3_msg_id` without consuming `[0x7f010000 .. 0x7f0107ff]`.
4. **Freestanding Build & Manifest Invariants (`tools/build_addon.py`, `tools/features_manifest.json`):**
   - Flags: `-nostdlib -ffreestanding -fno-builtin -Wall -Wextra -Werror` (plus `-Wl,-z,now -Wl,-Bsymbolic -Wl,-z,nocombreloc`).
   - Linked camera libs: `libc-2.11.2.so`, `libdl-2.11.2.so`, `libpthread-2.11.2.so`.
   - Post-link ELF checks enforced by `tools/build_addon.py`:
     - `DT_NEEDED` must include `libc.so.6` and `libpthread.so.0` (lines 448–452).
     - `DT_RELCOUNT` must **not** be emitted (line 455; breaks glibc 2.11.2 `ld.so` `BIND_NOW`).
     - Zero unresolved symbols outside `libc-2.11.2.so | libdl-2.11.2.so | libpthread-2.11.2.so`.
     - Zero new `__aeabi_idiv` or `__atomic_*` external libcalls.
   - **Dual Registration Required:** Register `src/core/a7r3_i18n.c` in **both** `CORE_SRCS` (`tools/build_addon.py:28`) and `core_sources` (`tools/features_manifest.json`) so all `--profile` builds (`full`, `photo`, `video`, `lite`) include it.

---

## 4. Phased Implementation Plan & Binary Regression Gates

Every phase requires a binary regression check against the `v3.4` baseline (`llvm-size`, exact `.so` bytes, `DT_NEEDED`, no `DT_RELCOUNT`, exact `UND` symbol list). Host build/test passes are tracked separately from physical ILCE-7RM3 `v3.10` hardware verification.

| Phase | Scope | Acceptance Criteria / Gates |
| --- | --- | --- |
| **Phase 0: Baseline & Spec Lock** | Audit exact build diff behind `+22,132 B` (`prebuilt/` vs `sd_card/A7R3EXT/PLUGIN.SO`); inspect `A7R3PRE.SO` loader cap on `upstream/feat/persistent-entry-flash`; record baseline `.so` SHA-256 / `llvm-size` / `UND` symbols; generate gitignored `build/en_14108e6_pairs.json` and `build/v34_new_cjk.json` via `git show 14108e6:<file>`. | Verified manifest + recorded baseline SHA-256 / symbol list; loader cap confirmed from source. |
| **Phase 1: Core Engine & Codegen** | Add `src/core/a7r3_i18n.{h,c}`, `tools/i18n/zh_CN.json`, `tools/i18n/en_US.json`, `tools/gen_i18n.py` (duplicate/missing ID, placeholder `%u`, UTF-8, and width-budget checks), committed generated C/H tables, `ui_lang` in `src/modules/a7r3_config.c` (preserved across `PROC_ID_EXT_RESET_ALL`), and register `a7r3_i18n.c` in both `CORE_SRCS` (`tools/build_addon.py`) and `core_sources` (`tools/features_manifest.json`). | Clean `-Werror` builds under `full`, `photo`, `video`, `lite` profiles; zero new `UND`, `__atomic_*`, or `__aeabi_idiv` libcalls; `0` B new static `.bss`; host unit tests pass for fallback, bounds, NUL-termination, and `a7r3_tr_fmt_u`/`a7r3_tr_plural`. |
| **Phase 2: `TextSprite` Modules (source migration implemented; acceptance gates pending)** | Migrate `a7r3_native_tab7.c` (224 static + 41 conditional + option arrays + raw-state scan templates), `a7r3_video_mod.c` (`19` presets, keeping `13` ASCII labels neutral), `a7r3_lut.c` (`8` static fallbacks only), `a7r3_shutter_sfx.c` (`2` static fallbacks only). Port verified EN strings from `14108e6` (normalizing `"5 GHz Wi-Fi"`) and translate all `134` unmatched CJK strings (`106` new `STR_SYN_*` IDs plus `28` non-`STR_SYN_*` literals). Bump `g_grp_cfg_nodes[3]` / `g_grp_cfg_ptrs[3]` → **`[4]`** and wire Language selector (`"语言 / Language"`, `"中文"` / `"English"`) as `g_grp_cfg_nodes[3]` in `g_grp_cfg_page` using IDs `0x7f010702u..0x7f010705u`. | `0` unwrapped CJK literals in migrated `TextSprite` paths; clean builds on all 4 profiles; dynamic LUT/SFX names unaffected; no stale scan text after toggle; `ui_lang` persists in `A7R3EXT\CONFIG.CFG` and survives Reset All; active-page refresh behavior verified on-camera (no reboot / no re-injection). |
| **Phase 3: Localized Custom OSD Panels (detailed roadmap)** | Add a shared packed-alpha Latin glyph atlas and stride-aware UTF-8 renderer; migrate display calibration, LUT view, focus-bracket sidebar, radial ring/slot editor, and all three WB text surfaces. Preserve Chinese bitmap paths; exclude toast calls and the DEXP browser. See [`i18n_phase3_roadmap.md`](i18n_phase3_roadmap.md) for repertoire, atlas format, font licensing, generator, module-by-module scope and sequencing. | Deterministic host renderer tests, reproducible atlas generation, four-profile builds and ELF/size audit, then LCD/EVF physical-camera acceptance in both languages. Phase 2 acceptance is a prerequisite. |
| **Phase 4: Deferred** | Document contributor workflow for future `<lang>.json`; evaluate Sony `v3.10` `TextSprite` glyph coverage (accented Latin, Cyrillic, Japanese, and `"中文"` endonym on non-CN firmware). Defer SD-card `.BIN` packs unless total `.so` size nears the verified loader cap. | New language addable strictly via JSON catalog + codegen + rebuild with zero feature-module edits. |

---

## 5. Open Risks & Unresolved Questions

1. **~~Unverified `A7R3PRE.SO` Runtime Cap~~ (Closed in Phase 0):** Confirmed `PLUGIN_CAP = 2,097,152 B` with `total >= PLUGIN_CAP` → strict max **`2,097,151 B` (`2 MiB - 1`)**.
2. **~~Exact Origin of `+22,132 B` Binary Delta~~ (Closed in Phase 0):** `prebuilt/demo_native_tab7_ram.so` (`d51d6fa`, pre-`ptp_raw`) vs `sd_card/A7R3EXT/PLUGIN.SO` (`e2a32b3`/`2352783`, with `ptp_raw`), same `clang 18.1.8` / `LLD 18.1.8` toolchain.
3. **Active-Page Refresh on Language Toggle:** Verify on-camera whether an already-open `PAS_MenuListTab` page updates immediately or requires leaving/re-entering (or a safe UI-thread redraw call).
4. **Sony `v3.10` `TextSprite` Glyph Coverage:** Confirm whether Sony's system font renders accented Latin (`é`, `ü`, `ñ`), Cyrillic, Japanese — and `"中文"` on non-CN firmware — without missing-glyph boxes (`□`).
5. **ARMv7 Cross-Link Pending:** Current sandbox has `clang 18.1.3`/`gcc`/`readelf`/`size` but lacks `ld.lld` and camera firmware `/lib` (`A7R3_FW_LIB_DIR`), so ARMv7 cross-linking against `libc-2.11.2.so` must run in a cross-build environment.


## 6. Current Implementation Status (2026-12-26)

The Phase 2 source/catalog migration is implemented on `feat/i18n-runtime-v34`. The original audit measurements above remain a historical snapshot of the v3.4 baseline; this status records the implementation against that baseline.

- The catalogs contain 423 message IDs, preserving the original Phase 1 seed entries and covering all 134 Tab 7 strings that were unmatched against the `14108e6` English reference.
- `a7r3_native_tab7.c` now resolves translated menu strings through the Phase 1 runtime API, including 29 CJK-bearing static option arrays and complete-string scan templates. The Language selector is mounted at `g_grp_cfg_nodes[3]`; `ui_lang` remains backed by the existing config entry and is not reset by the unchanged Reset All handler.
- `a7r3_video_mod.c` localizes all 19 preset rows; `a7r3_lut.c` and `a7r3_shutter_sfx.c` localize their static built-in labels. Dynamic SD-card LUT/look names and WAV filenames remain dynamic.
- Source-level checks find no remaining CJK string literals in the four migrated module files, and the Reset All handler body remains unchanged.
- **Not yet accepted:** generator execution and negative tests, all four profile builds, host i18n tests, ARMv7 link/ELF checks, and physical-camera verification of active-page redraw, language persistence after power-cycle, LCD/EVF glyph coverage and clipping. Phase 2 should not be considered fully hardware-validated until these gates pass.


## 7. Detailed Phase 3 Roadmap

The former abbreviated Phase 3 table entry is superseded by the reviewed, source-audited roadmap in [`docs/i18n_phase3_roadmap.md`](i18n_phase3_roadmap.md).

Key refinements include:
- Existing "4-bit alpha" glyph arrays store one 4-bit value in each byte; the new two-pixels-per-byte atlas must use a separate renderer and data format.
- The initial OSD character repertoire is printable ASCII plus U+00B1, subject to re-audit after Phase 3 catalog strings are finalized; it is not a promise of full Latin-1 or other scripts.
- White balance scope includes the settings panel, live-view HUD and sampling overlay.
- The radial slot editor already has English tags and must avoid duplicate labels in English.
- Existing CJK glyph generators are Windows-font-dependent; Phase 3 needs a pinned, license-reviewed redistributable font and deterministic generator.
- Binary-size savings must be measured; no fixed reduction is assumed.

Phase 3 production implementation must start from a Phase 2 commit that has passed its acceptance gates. The documentation branch is not the production implementation branch.
