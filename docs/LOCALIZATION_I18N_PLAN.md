# Sony α7R III Extension Menu — Runtime i18n Migration Plan

**Document Status:** Revised Planning Baseline (Verified Against `v3.4` Source — No Production Code Modified)
**Target Firmware:** Sony α7R III / ILCE-7RM3 (`v3.10` / `CX62001_CN2`, ARMv7-A)
**Planning Branch:** `feat/runtime-i18n-planning`
**Upstream Baseline:** `v3.4` (`64902c8` on `upstream/feat/native-tab7-a1`, dated `2026-12-26 21:55:55 +0800`)
**Preserved EN Localization Reference:** `feat/english-localization` (`14108e6`, based on `4bbe66b`)

---

## 1. Repository Baseline, Git State & Binary Lineage

| Item | Value / Commit | Source Evidence / Notes |
| --- | --- | --- |
| Working Branch (Planning) | `feat/runtime-i18n-planning` | Branched cleanly from `v3.4` (`64902c8`) |
| Upstream Latest Release Tag | `v3.4` (`64902c8`) | `upstream/feat/native-tab7-a1` (annotated tag object `ef5e5f29`) |
| Upstream `main` | `9db0218` | Merge of PR #22 (`liro`) + Dec 26 local payloads; merge-base with `v3.4` is `1709ae76` |
| Fork `main` (Untouched) | `3af752f` | Clean working tree prior to branching |
| User EN Branch (Untouched) | `feat/english-localization` (`14108e6`) | Preserved intact as translation reference for later porting |

### Verified `v3.4` (`64902c8`) Binary Lineage (Measured Directly on Disk)

| Path | Size (bytes) | SHA-256 | Notes |
| --- | ---: | --- | --- |
| `prebuilt/demo_native_tab7_ram.so` | `871,264` | `d7686e4da932355482edccf08b61281bbd3cfbf6182ea091f8fc0d92356c7f10` | USB injection artifact |
| `sd_card/A7R3EXT/PLUGIN.SO` | `893,396` | `8ba4197c74916834d18aff0425644ec8675b5e0e8d257dcb92732f6b029d2bac` | SD pack artifact (**+22,132 B** vs `prebuilt/`; ELF32 section breakdown below) |
| `prebuilt/a7r3_fl4.ko` | `46,304` | `b87a5b9e8e43215d8c96152485658bbb23203420241d30844a4f05682ef9f143` | Kernel module (no UI) |
| `prebuilt/a7r3_dma.ko` | `10,512` | `509616becf13c3ae17f609e8c7899ee8a5f1294f5874c44f1288e6bce4e61840` | PTP RAW DMA kmod (no UI) |

**Measured ELF32 Section Delta (`prebuilt/demo_native_tab7_ram.so` vs `sd_card/A7R3EXT/PLUGIN.SO`, `+22,132 B`):**
- **`.text`:** `552,352` → `569,480` (**`+17,128 B`**) — primary cause is compiled code difference (not a missing payload header).
- **`.relro_padding`:** `1,028` → `3,344` (`+2,316 B`); **`.symtab`:** `99,888` → `102,144` (`+2,256 B`); **`.strtab`:** `77,144` → `78,833` (`+1,689 B`); **`.rodata`:** `117,312` → `118,184` (`+872 B`).
- **`.rel.dyn`:** `11,720` → `11,816` (`+96 B`); **`.data.rel.ro`:** `8,728` → `8,796` (`+68 B`); **`.data`:** `1,704` → `1,728` (`+24 B`).
- **Runtime `.bss`:** `11,284,092` → `11,284,488` (`+396 B`, **`~10.76 MiB`** in RAM — keep new static buffers minimal). *(Unstripped `.symtab` + `.strtab` account for `~177–181 KiB` of the file size.)*

> **Discrepancy Note (`README.md` vs. actual `v3.4` artifacts):** `README.md` lines 42 and 279 still reference `v3.3` and `PLUGIN.SO` = `671,796 B`. Treat the measured values above as the baseline, not `README.md`.

### Persistent-Entry Loader Size Limit (Verified Nuance)
- `tools/export_sd_pack.py:31` enforces `PLUGIN_MAX_BYTES = 2 * 1024 * 1024 - 1` (`2,097,151` B), commenting `# matches upgraded A7R3PRE.SO (2 MiB mmap cap)`.
- Line 218–219 notes that any `PLUGIN.SO >= 512 KiB` requires the upgraded `/etc/A7R3PRE.SO` (`sha256 bdc0cf60...`); the legacy 512 KiB loader rejects it.
- Because `A7R3PRE.SO` source lives on `upstream/feat/persistent-entry-flash` (not on `v3.4`), Phase 0 must inspect the actual loader implementation before treating `2 MiB - 1` as an exact runtime limit. Binary size should be measured after every build, not estimated from source.

### Upstream Delta Since `feat/english-localization` (`4bbe66b` → `v3.4` / `64902c8`)
- New UI-bearing modules: `a7r3_double_exp.c`, `a7r3_liro.c`, `a7r3_wb_ext.c`, `a7r3_radial_menu.c`, `a7r3_focus_bracket_view.c`, `a7r3_ptp_raw.c`.
- New pre-rendered 4-bit alpha font headers: `a7r3_focus_bracket_font.h`, `a7r3_radial_menu_font.h`, `a7r3_wb_font.h`.
- Tab 7 was reorganized from 4 top-level pages into **3 top-level pages + grouped submenus** (`g_page_nodes[3]`), even though `README.md` still describes 4 pages.
- `STR_SYN_*` `#define`s in `a7r3_native_tab7.c` grew from **203** (`4bbe66b`) to **309** (`v3.4`) (`+106` macros, `0` removed/renamed, `0` duplicate values, max `0x7f010701`).

---

## 2. Existing Localization Architecture & Build Environment

### 2.1 User's Compile-Time Localization (`feat/english-localization` @ `14108e6`)
- `src/modules/a7r3_ui_locale.h` defines `A7R3_UI_TEXT(zh, en)` switched by `-DA7R3_LOCALE_EN=1` (`python tools/build_addon.py --locale en`).
- `tools/gen_dcal_font.py` and `tools/gen_lut_view_font.py` emit `*_en.h` headers selected via `#if A7R3_LOCALE_EN`.
- **Limitations:** Separate `.so` binary per language; no runtime switching; does not scale past 2 languages; fell 106 `STR_SYN_*` definitions and 3 font headers behind upstream `v3.4`.

### 2.2 Existing Runtime Hook (`a7r3_native_tab7.c:2651`)
- `tab7_text_setstr_hook(void *sprite, unsigned res_id)` intercepts `libObj.so`'s `TextSprite::SetString(res_id)` for `res_id` in `[0x7f010000 .. 0x7f0107ff]` (chaining any prior hook, such as `A7R3PRE.SO`'s `CertificationLogo` rename at line 3707).
- It calls `lookup_synthetic_utf8(res_id)` and passes the resulting UTF-8 C string to `g_real_text_setstr_cstr(sprite, utf8)`.
- Sony's native `TextSprite::SetString(const char *)` uses the camera's built-in anti-aliased system font.
- **Architectural Implication:** Keep Sony's menu tree and synthetic `res_id` values intact; replace only the resolution backend inside `lookup_synthetic_utf8()`. Non-Tab7 UI strings (toasts, panels, DEXP browser) should use internal `enum a7r3_msg_id` values without consuming the `0x7f010000..0x7f0107ff` range.

### 2.3 Accurate Build Environment (`tools/build_addon.py:395-486`)
The extension is **not** "zero-libc standalone": it uses a freestanding *compilation* configuration while explicitly linking against the camera's runtime libraries.

- **Compiler/Linker flags:** `--target=arm-linux-gnueabi -march=armv7-a -mfloat-abi=soft -shared -fPIC -O2 -nostdlib -ffreestanding -fno-builtin -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden -Wall -Wextra -Werror -Wno-unused-parameter`
- **Link flags:** `-Wl,-z,now -Wl,-Bsymbolic -Wl,-z,nocombreloc -Wl,--no-as-needed`
- **Explicitly linked camera libraries:** `libc-2.11.2.so`, `libdl-2.11.2.so`, `libpthread-2.11.2.so`
- **Post-link ELF checks enforced by `build_addon.py`:**
  1. `DT_NEEDED` must contain `libc.so.6` and `libpthread.so.0`.
  2. `DT_RELCOUNT` must **not** be emitted (breaks glibc 2.11.2 `ld.so` `BIND_NOW`).
  3. Every `UND` symbol must resolve against `libc-2.11.2.so | libdl-2.11.2.so | libpthread-2.11.2.so`.
  4. `-Werror` is active; avoid introducing `__aeabi_idiv` or compiler-rt/libatomic helper calls.
- **Modular Build Profiles (`--profile`):** `tools/features_manifest.json` (plus `src/core/a7r3_features.h` and `src/modules/a7r3_feature_stubs.c`) defines `full`, `photo`, `video`, and `lite` profiles. `src/core/a7r3_i18n.c` must be added to **both** `CORE_SRCS` in `tools/build_addon.py` **and** `core_sources` in `tools/features_manifest.json` so it is never stripped from any profile (note `a7r3_native_tab7.c` currently has `0` `#if A7R3_FEAT_*` guards).

---

## 3. Complete Localization Audit (`v3.4` @ `64902c8`)

### 3.1 Classification of `a7r3_native_tab7.c` `STR_SYN_*` Entries (Correction to Naive Count)
The **309** `STR_SYN_*` macro definitions are **not** 309 ordinary static strings:

| Category | Exact Count / Scope (`v3.4`) | Handling Requirement |
| --- | --- | --- |
| Total `#define STR_SYN_*` | `309` (`0` duplicates, max `0x7f010701`) | Preserve existing hex values |
| Range-base macros **not** in `switch` | `44` (`STR_SYN_BASE` + `43` `*_BASE` markers) | Never auto-extract as single strings |
| Explicit `case STR_SYN_*:` in `lookup_synthetic_utf8()` | `265` unique cases | Split into static vs. conditional below |
| — Pure static `switch` cases | `224` (`265 - 41`) | Direct 1:1 `a7r3_tr(msg_id)` entries |
| — Conditional / state-dependent `switch` cases | `41` (contain `if (...)` or `?:`, e.g., `STR_SYN_EV_HOLD_G`, `STR_SYN_DUAL_HUD_G`, `STR_SYN_LUT_*_G`, `STR_SYN_VID_*_G`, `STR_SYN_DCAL_*_G`, `STR_SYN_FB_START_T`, `STR_SYN_SFX_SCAN_DONE`, `STR_SYN_LUT_SCAN_DONE`) | Each branch gets its own `msg_id`; runtime condition picks the ID |
| Option-array range lookups | `39` static/numeric ranges (e.g., `STR_SYN_WIFI5G_OPT_BASE`, `STR_SYN_FB_SHOTS_BASE`, `STR_SYN_VID_*_BASE`, `STR_SYN_DEXP_*_BASE`, `STR_SYN_WB_*_BASE`, `STR_SYN_RAD_*_BASE`, `STR_SYN_EV_HOLD_BASE`) | Map `(range_base, idx)` → table of `msg_id`s; leave pure numeric ranges (`"-6".."+6"`, `"10%".."200%"`) locale-neutral |
| Delegated module range | `STR_SYN_VID_PRESET_BASE .. 0x7f0103ffu` | Delegates to `a7r3_video_mod_lookup_utf8()` |
| **Dynamic user-provided names** | `STR_SYN_SFX_ITEM_BASE` (SD WAV filenames), `STR_SYN_LUT_ITEM_BASE` (LUT look names), `STR_SYN_LUT_PACK_BASE` (LUT pack filenames) | **Must remain dynamic providers** (only fallback/placeholder labels like `"关闭"` / `"内置默认"` are translated) |
| **Formatted dynamic scan messages** | `format_scan_strings()` (`g_scan_row_msg`, `g_scan_popup_msg`) and `format_lut_scan_strings()` (`g_lut_scan_row_msg`, `g_lut_scan_popup_msg`) | Replace `append_cstr` fragment assembly with bounded template formatting (`%u`) |

### 3.2 Full Source File & Asset Audit

| Source File | Feature / Context | Renderer / Path | Exact Count (`v3.4`) | EN Branch (`14108e6`) | Status / Gaps |
| --- | --- | --- | --- | --- | --- |
| `src/modules/a7r3_native_tab7.c` | Tab 7 menus, submenus, guides, option arrays, scan popups | `TextSprite::SetString(utf8)` | `309` `STR_SYN_*` (`224` static + `41` conditional cases, `44` base markers), `430` non-comment CJK literals | `203` `STR_SYN_*` (`294` `A7R3_UI_TEXT` calls) | **106 new `STR_SYN_*` IDs** untranslated (`dexp`, `wb_ext`, `radial` cfg, `liro`, `ptp_raw`, `fb` p2, group headers) |
| `src/modules/a7r3_video_mod.c` | `g_vid_presets[]` labels & guides | `TextSprite::SetString(utf8)` | **`19` preset rows**, `28` CJK literals (`13` ASCII short labels + `6` CJK oversampling labels + `22` CJK guides across `16` single-guide & `3` dual-guide rows) | `28` wrapped | Complete in `14108e6`; keep `13` pure-ASCII short labels (and ASCII codec labels like `"H.265 (4K 60M)"` in `a7r3_native_tab7.c:2003`) direct/neutral |
| `src/modules/a7r3_lut.c` | `"关闭"`, built-in pack labels, scan fallbacks | `TextSprite::SetString(utf8)` | `8` CJK literals | `8` wrapped | Complete in `14108e6`; dynamic pack/look names stay dynamic |
| `src/modules/a7r3_shutter_sfx.c` | Built-in SFX & empty SD placeholder | `TextSprite::SetString(utf8)` | `2` CJK literals | `2` wrapped | Complete in `14108e6`; SD WAV filenames stay dynamic |
| `src/modules/a7r3_display_cal.c` + `a7r3_display_cal_font.h` | 1/4-screen Display Cal side panel | `a7r3_draw_alpha4_s()` + `a7r3_draw_text_ascii_s()` | `9` glyphs (`7,592 B` `uint8_t` arrays) | `9` EN glyphs (`8,894 B`) | Compile-time only |
| `src/modules/a7r3_lut_view.c` + `a7r3_lut_view_font.h` | 1/4-screen Live LUT side panel | `a7r3_draw_alpha4_s()` + `a7r3_draw_text_ascii_s()` | `11` glyphs (`8,684 B` `uint8_t` arrays) | `11` EN glyphs (`10,226 B`) | Compile-time only |
| `src/modules/a7r3_focus_bracket_view.c` + `a7r3_focus_bracket_font.h` | Focus Bracket side panel + counter HUD | `a7r3_draw_alpha4_s()` + `a7r3_draw_text_ascii_s()` | `10` glyphs (`7,809 B` `uint8_t` arrays) | **0 (New in `v3.4`)** | 100% ZH-only |
| `src/modules/a7r3_radial_menu.c` + `a7r3_radial_menu_font.h` | 8-way radial menu + slot customizer | `a7r3_draw_alpha4_s()` + `a7r3_draw_text_ascii_s()` | `17` glyphs (`12,179 B` `uint8_t` arrays) | **0 (New in `v3.4`)** | 100% ZH-only |
| `src/modules/a7r3_wb_ext.c` + `a7r3_wb_font.h` | WB Extension side panel + sample box | `a7r3_draw_alpha4_s()` + `a7r3_draw_text_ascii_s()` | **`40` glyphs + `19` ASCII** (`31,516 B` `uint8_t` arrays) | **0 (New in `v3.4`)** | 100% ZH-only; plus `2` EN-only toast calls (`4` literals) |
| `src/entries/demo_native_tab7.c` | Startup toast | `a7r3_fb_toast_show()` (5×7 ASCII) | `1` toast (`"EXT LOADED"`) | EN-only ASCII | Untranslated in ZH/other locales |
| `src/modules/a7r3_config.c` | Config save toast | `a7r3_fb_toast_show()` (5×7 ASCII) | `2` literals (`"CONFIG SAVED"`, `"CONFIG SAVE ERR"`) | EN-only ASCII | Untranslated in ZH/other locales |
| `src/modules/a7r3_ai_bridge.c` | AI Hub toast | `a7r3_fb_toast_show()` (5×7 ASCII) | `1` toast (`"AI HUB LINKED"`) | EN-only ASCII | Untranslated in ZH/other locales |
| `src/modules/a7r3_double_exp.c` | DEXP toasts + panel + JPEG browser | `a7r3_fb_toast_show()` + `a7r3_draw_text_ascii[_s]()` | **`20` toast calls** (`19` literals + `out_name`) + `5` browser UI calls (`"X"`, `"< PRV"`, `"NXT >"`, `"NO DEXP PHOTOS"`, `info`) + panel calls (`"DEXP"`, `blend_short_name()`, `"[VIEW]"`, etc.) | EN-only ASCII | Untranslated in ZH/other locales |
| `src/modules/a7r3_focus_bracket.c` | Focus bracket status/diag toasts | `a7r3_fb_toast_show()` (5×7 ASCII) | `8` toast templates (`"PRESS SHUTTER TO START..."`, `"FB RETURN..."`, `"FB DONE"`, `"FB CANCEL"`, `"FB LIMIT"`, `"FB ERR S2"`, `"FB STARTING..."`) | EN-only ASCII | Untranslated in ZH/other locales |
| `src/modules/a7r3_pb_wave.c`, `a7r3_lv_wave.c` | Scope HUD badges (`Sxx`, `H/L/P`, `41%/70%`) | `a7r3_draw_text_ascii_s()` | Technical abbreviations (`a7r3_pb_wave.c` has `0` non-comment non-ASCII literals) | Universal ASCII | Keep universal |

**Total ZH Panel Glyph `.rodata` (`uint8_t` arrays only, `v3.4`):** `7,592 + 8,684 + 7,809 + 12,179 + 31,516 =` **`67,780` bytes (`~66.2 KiB`)**. Per-phrase EN bitmaps are larger (`8,894 B` vs `7,592 B` for `dcal`, `10,226 B` vs `8,684 B` for `lut_view`, i.e., `+17%`), so duplicating per-phrase bitmaps for every Latin language would add **`~80 KiB` per language**!

### 3.3 Non-UI / Developer-Only Strings & Separate Desktop Scope
- **Excluded from Camera i18n:** `a7r3_liro.c` (`a7r3_txt_put` SD telemetry report), `a7r3_log_str` / `a7r3_kmod_log`, `src/kmod/*`, `src/entries/probe_*.c`, `src/legacy/*` (archived MD3).
- **Separate Scope (Host Tools / Desktop App):** `desktop/src/App.tsx` (`397` non-ASCII lines), `desktop/backend/sidecar.py` (`135`), `desktop/src/api.ts` (`33`), `tools/a7r3_addon_console.py` (`190`), `tools/deploy_ram.py` (`90`), `tools/install_persistent_entry.py` (`85`), `tools/win_usb_driver.py` (`42`), `tools/features_manifest.json` (`name_zh`, `description_zh`).

---

## 4. Exact Menu Layout, Config Capacity & `PROC_ID` Allocation

Verified directly in `src/modules/a7r3_native_tab7.c` and `src/modules/a7r3_config.c`:

- **Tab 7 Top-Level Structure (`g_page_nodes[3]`):**
  - **Page 1 (`g_p1_ptrs`):** `6` items (full)
  - **Page 2 (`g_p2_ptrs`):** `6` items (full)
  - **Page 3 (`g_p3_ptrs`):** `5` items (`1` free slot). Item `[3]` (`g_p3_nodes[3]`) is the **Config submenu** (`g_grp_cfg_root_props`).
- **Config Submenu (`g_grp_cfg_page` / `g_grp_cfg_ptrs`):**
  - Currently **`3` items** (out of 6 slots per native page):
    - `g_grp_cfg_nodes[0]`: `g_p4_cfg_auto_props` (Auto-save)
    - `g_grp_cfg_nodes[1]`: `g_p4_cfg_save_props` (Save now)
    - `g_grp_cfg_nodes[2]`: `g_p2_rst_props` (Reset all — distinct item from `g_p4_cfg_save`, placed inside `g_grp_cfg_page`)
  - **Recommended Placement for Language Selector:** Add as the 4th item in `g_grp_cfg_page` (`g_grp_cfg_nodes[3]`), requiring no new top-level page.
    - **Title:** Bilingual `"语言 / Language"` (or `"Language / 语言"`).
    - **Option Labels (Endonyms):** Use `"中文"` and `"English"` (never translate language names) so users cannot get stranded in an unreadable language.
    - **New `STR_SYN_*` Headroom:** Allocate selector IDs inside `0x7f010702..0x7f0107ff` (well past current max `0x7f010701` = `STR_SYN_PTP_RAW_G`).
    - **Reset All Policy (`case PROC_ID_EXT_RESET_ALL:` at `a7r3_native_tab7.c:3608-3641`):** Decide explicitly whether Reset All resets `ui_lang` to `0` (`zh_CN`) or leaves it untouched. **Recommended:** leave `ui_lang` untouched (matching `cfg.autosave`) so Reset All never flips a user into an unreadable language.
- **Configuration Table (`a7r3_config.c`):**
  - Currently **`88` registered entries** (`85` `CFG_INT`, `3` `CFG_STR`) out of `CFG_MAX_ENTRIES = 128` (**`40` free slots**).
  - Adding `ui_lang` (`CFG_TYPE_INT`) to `g_cfg_table[]` is only the persistence half — `a7r3_native_tab7.c` must also allocate a `PROC_ID_EXT_UI_LANG`, build its `cmn_setting_node` + option nodes, handle `getValue`/`setValue`/`isGrayout`/`isDisable` in `CmnViewProcessDataMgr`, and connect its setter to `a7r3_i18n_set_lang()`.
- **Unused `PROC_ID_EXT_*` Slots (`0x7f01 .. 0x7f7f`):**
  - `119` defines, **`10` unused gaps:** `0x7f20`, `0x7f58`–`0x7f5f`, `0x7f7f`. Verify `CmnViewProcessDataMgr` routing bounds before claiming a gap (e.g., `0x7f58`) vs. extending `PROC_ID_EXT_MAX`.

---

## 5. Refined Runtime i18n Architecture

### 5.1 Approach Comparison

| Criterion | Approach A: Compiled-In Indexed Tables + Shared 4-bit Latin Renderer | Approach B: External SD-Card `.BIN` Language Packs |
| --- | --- | --- |
| Lookup & Boot Reliability | `O(1)` array index; works with no SD card (USB-only injection) | Requires SD card read (`PrFILE2`/exFAT) + version/CRC validation |
| Binary Size Impact | ~15–25 KB `.rodata` per string table; **one** ~8–12 KB Latin font replaces per-phrase EN bitmaps (~80 KB saved per Latin locale!) | Smallest `.so`, but adds ~64–96 KB static BSS buffer + pack parser code |
| Adding Future Languages | Add `<lang>.json` → run codegen → rebuild `.so` (zero C feature edits) | Drop `.BIN` on SD card; complex for custom OSD glyph atlases |
| Maintenance Complexity | Low; compile-time type/completeness checks | High; ABI versioning between `.so` and external `.BIN` packs |

**Decision:** Adopt **Approach A** (compiled-in indexed tables behind `a7r3_i18n` API). Defer Approach B until community language count actually threatens the loader limit.

### 5.2 Core Design Specification
1. **API & ID Separation (`src/core/a7r3_i18n.{h,c}`):**
   - Keep existing Sony `STR_SYN_*` hex IDs unchanged.
   - Standardize the public API prefix to **`a7r3_i18n_*`**:
     - `const char *a7r3_i18n_tr(enum a7r3_msg_id id);`
     - `unsigned a7r3_i18n_fmt_u(char *dst, unsigned cap, enum a7r3_msg_id id, unsigned val);`
     - `const char *a7r3_i18n_plural(enum a7r3_msg_id id_one, enum a7r3_msg_id id_other, unsigned n);`
     - `void a7r3_i18n_set_lang(int lang);` / `int a7r3_i18n_get_lang(void);`
   - Define a dense internal `enum a7r3_msg_id` (`0 .. A7R3_MSG_COUNT - 1`) generated from `tools/i18n/zh_CN.json` and `tools/i18n/en_US.json` via `tools/gen_i18n.py`.
   - Map `STR_SYN_*` IDs (and range-base arrays) inside `lookup_synthetic_utf8()` to `a7r3_i18n_tr(msg_id)`.
   - Keep dynamic LUT/SFX names strictly in their existing dynamic provider callbacks (only static fallback/placeholder strings enter the catalog).
   - **Pointer Relocations in `.data.rel.ro`:** `static const char *const g_i18n_tbl[LANG_COUNT][MSG_COUNT]` emits `R_ARM_RELATIVE` entries under `-Wl,-z,nocombreloc` (~`3.6 KB` of pointers / ~`7.2 KB` `.rel.dyn` for 2 languages × ~450 IDs — negligible alongside the existing `8,728 B` `.data.rel.ro` and `11,720 B` `.rel.dyn`). If expanding to `5+` locales, switch the backend behind `a7r3_i18n_tr()` to a flat `const char pool[]` + `uint32_t offset[]` table to avoid relocation bloat.
2. **Thread Safety & ARMv7 Atomics:**
   - The repo *already* uses compiler `__atomic_*` builtins in `src/core/a7r3_sys.c:202-321` under the exact same `clang --target=arm-linux-gnueabi -march=armv7-a` toolchain.
   - Mandate:
     - Immutable `const` translation tables (`static const char *const g_i18n_tbl[A7R3_LANG_COUNT][A7R3_MSG_COUNT]`).
     - Atomic language index: `__atomic_load_n(&g_ui_lang, __ATOMIC_ACQUIRE)` and `__atomic_store_n(&g_ui_lang, lang, __ATOMIC_RELEASE)` (not plain `volatile`).
     - Zero mutexes or blocking calls inside `tab7_text_setstr_hook()`.
     - Zero shared mutable formatting buffers for concurrent callers — formatters always write into a caller-owned `(char *dst, unsigned cap)` buffer and guarantee NUL termination.
     - Post-build check: verify `readelf --dyn-syms` shows no newly introduced `__atomic_*` external libcalls.
   - *Existing issue noted:* `a7r3_fb_toast_show()` (`src/core/a7r3_fb.c:805-821`) writes `g_toast_req_txt` byte-by-byte without a lock/seqlock; keep that out of `a7r3_i18n_tr()` and document fixing it separately if concurrent toast calls are introduced.
3. **Safe Fallback Chain:**
   - `a7r3_i18n_tr(id)`: `bounds-check id` → `g_i18n_tbl[lang][id]` → `g_i18n_tbl[LANG_EN][id]` → `g_i18n_tbl[LANG_ZH][id]` → `"?"`. Never returns `NULL`.
4. **Bounded Formatting, Stale Scan Buffers & `fmt_diag_toast()`:**
   - Replace `append_cstr` fragment builders with single-`%u` template strings (e.g., `"%u SFX"`, `"Found %u SFX"` / `"刷新成功！找到 %u 个音效"`), formatted by `a7r3_i18n_fmt_u()` using subtraction-based decimal conversion (no `libc` `snprintf`, no `__aeabi_idiv`) and `a7r3_i18n_plural()`.
   - **Prevent stale-language scan messages:** `g_scan_popup_msg[64]`, `g_scan_row_msg[32]`, `g_lut_scan_popup_msg[64]`, and `g_lut_scan_row_msg[32]` are currently baked only when a scan runs. Store raw scan state (`sfx_scan_cnt`, `lut_scan_cnt`, `lut_ready`) instead, and either format on demand inside `lookup_synthetic_utf8()` into a UI-thread-only buffer (preserving the single-threaded UI hook contract) or re-run the formatters when `a7r3_i18n_set_lang()` runs (never mutating shared buffers concurrently from worker threads).
   - **`fmt_diag_toast()` (`src/modules/a7r3_focus_bracket.c:620-645`):** Emits multi-field developer telemetry (`"%s T%d ST=%d\nM=%d->%d D=%d..."` on error, `"%s %u/%u T%d\nM=%d->%d D=%d..."` on normal exit). Do **not** expand `a7r3_i18n_fmt_u()` into a multi-arg printf clone — keep the compact technical `M=/D=/T/ST=` suffix intact and localize only the short `label` string if desired.
5. **Menu Refresh Semantics (Corrected Claim):**
   - `tab7_text_setstr_hook()` guarantees that **all newly constructed menu strings** resolve in the selected language.
   - It does **not** prove Sony refreshes already-instantiated `TextSprite` objects on an open page without reconstruction.
   - Phase 2 must explicitly test whether navigating away/back suffices or whether a safe `PAS_MenuListTab` redraw/re-enter call exists on the UI thread; acceptance criteria require no reboot and no re-injection, with refresh behavior explicitly verified on hardware.
6. **Shared Proportional 4-bit Latin Font Renderer (Full Spec Required Before Phase 3):**
   - Currently `a7r3_draw_text_ascii_s()` (`src/core/a7r3_draw.c:252-277`) is fixed 5×7 ASCII (bytes `< 0x20` or `> 0x7e` become `'?'`), and `a7r3_draw_alpha4_s()` only blits a pre-rendered bitmap.
   - Before migrating the 5 panels, **prototype independently** a compact renderer (`a7r3_draw_text_latin4_s`) specifying:
     - Minimal UTF-8 decoder (1–2 byte sequences for ASCII + Latin-1 `U+00A0..U+00FF`, covering `é ü ñ ç ö ä ß`, plus safe `?` fallback).
     - Sorted/indexed codepoint-to-glyph lookup table.
     - Per-glyph metrics: `w`, `h`, `xoff`, `yoff`, `xadvance`, `offset` into a packed 4-bit alpha array (2 pixels/byte optional to halve size).
     - Horizontal clipping against `(cw, ch)` and `stride`.
     - Exact width measurement helper `int a7r3_measure_text_latin4(font, utf8)` for right-alignment and centering inside `168 px` side panels and `176×176` radial sectors.
   - Toast box limits (`src/core/a7r3_fb.c:787-914`): `TOAST_W=360`, `TOAST_H=68`, `TOAST_TXT_MAX=64`, `scale=2` (`12 px/char` → max **`~29` chars** per single line, `l1[32]` / `l2[32]` on `\n` split). Keep toast strings within these bounds.

---

## 6. Phased Implementation Plan & Acceptance Criteria

Every phase requires a **binary regression comparison** against the baseline `v3.4` build (`llvm-size`, exact `.so` bytes, `DT_NEEDED`, no `DT_RELCOUNT`, exact `UND` symbol list). **Host compile/test passes are tracked separately from physical camera validation.**

| Phase | Scope | Key Acceptance Criteria |
| --- | --- | --- |
| **Phase 0: Baseline & Spec Lock** | Confirm source commit behind `+17,128 B` `.text` delta between `prebuilt/` and `sd_card/A7R3EXT/PLUGIN.SO`; inspect `A7R3PRE.SO` loader cap on `feat/persistent-entry-flash`; classify all 309 `STR_SYN_*` + 41 conditional cases + 19 video presets (`6` CJK labels, `13` ASCII labels, `22` guides) + panel glyphs + toasts; verify `PROC_ID_EXT_*` gap (`0x7f58` etc.) and `ui_lang` Reset All policy. | Written classification manifest verified against `v3.4`; baseline build SHA-256 & symbol table recorded. |
| **Phase 1: Core i18n Engine & Codegen** | Implement `src/core/a7r3_i18n.{h,c}` (atomic lang index, immutable tables, fallback chain, `a7r3_i18n_fmt_u`, `a7r3_i18n_plural`), register it in both `CORE_SRCS` (`tools/build_addon.py`) and `core_sources` (`tools/features_manifest.json`), add `tools/gen_i18n.py` (duplicate/missing ID, placeholder, UTF-8, and width-budget checks), initial `zh_CN.json` + `en_US.json`, and `ui_lang` entry in `a7r3_config.c`. | Builds cleanly with `-Werror` under `full`, `photo`, `video`, and `lite` profiles; zero unexpected `UND` symbols or `__atomic_*`/`__aeabi_idiv` libcalls; host unit tests pass for fallback, bounds, NUL-termination, and formatting. |
| **Phase 2: Native Tab 7 & `TextSprite` Modules** | Migrate `a7r3_native_tab7.c` (static + conditional + option arrays + raw-state scan formatting), `a7r3_video_mod.c` (`19` presets, leaving `13` ASCII labels neutral), `a7r3_lut.c` (static fallbacks only), `a7r3_shutter_sfx.c` (static fallbacks only); port verified EN strings from `14108e6` (checking casing/edge-fit items like `"5 GHz Wi-Fi"`, Extended Long Exposure, Video Enhancements, Chroma & Bit Depth) and add `106` new `v3.4` EN translations; wire `"语言 / Language"` (`"中文"` / `"English"` endonyms) into `g_grp_cfg_nodes[3]` using `0x7f010702..0x7f0107ff`. | `0` unwrapped CJK literals in migrated `TextSprite` paths; clean build under `full`, `photo`, `video`, `lite` profiles; dynamic LUT/SFX names unaffected; switching languages never leaves stale scan text; newly constructed strings update immediately; refresh behavior of already-open page verified on-camera without reboot/re-injection; `ui_lang` persists in `A7R3EXT\CONFIG.CFG`. |
| **Phase 3: Custom OSD Panels, Radial Menu & Toasts** | Independently prototype & validate `a7r3_draw_text_latin4_s` + packed Latin-1 atlas; migrate all 5 panels (`display_cal`, `lut_view`, `focus_bracket_view`, `radial_menu`, `wb_ext`) keeping ZH 4-bit bitmaps for `LANG_ZH`; localize DEXP browser & toast strings within `29`-char/`31`-char box limits. | Prototype passes host rendering/clipping tests; all 5 panels verified on-camera in ZH and EN with zero clipping inside `168×416` / `176×176` bounds; `.so` size measured against loader cap. |
| **Phase 4: Future Languages & Optional External Packs** | Document contributor workflow for adding `<lang>.json`; evaluate Sony `v3.10` system font coverage for European accents/Cyrillic/Japanese. Defer SD-card `.BIN` packs unless total `.so` size approaches the verified loader cap. | New language added strictly via catalog JSON + codegen + rebuild with zero feature-module edits. |

---

## 7. Risks & Unresolved Questions

1. **Unverified `A7R3PRE.SO` Runtime Limit:** Confirm actual mmap/copy cap on `upstream/feat/persistent-entry-flash` before projecting multi-language headroom near `2 MiB`.
2. **`prebuilt/` vs `sd_card/PLUGIN.SO` Size Delta:** Measured via ELF32 section diff — `+17,128 B` is in `.text` (not a payload header), indicating the two tracked binaries were built from slightly different code/options; confirm exact origin in Phase 0.
3. **Active-Page Refresh on Language Toggle:** Determine on-camera whether `PAS_MenuListTab` requires leaving/re-entering the page or supports an explicit UI-thread redraw call.
4. **Sony System Font Coverage:** Verify whether ILCE-7RM3 `v3.10` `TextSprite` renders accented Latin (`é`, `ü`, `ñ`), Japanese, or Cyrillic — and verify non-CN Sony system fonts render the `"中文"` endonym — without missing-glyph boxes (`□`).
5. **5×7 Toast Font Is ASCII-Only:** CJK toasts cannot be drawn by `a7r3_fb_toast_show()` without adding a 4-bit bitmap/panel toast path.
6. **Existing Race in `a7r3_fb_toast_show()`:** Unsynchronized writes to `g_toast_req_txt` should be hardened separately if multi-thread toast usage grows.

---

## 8. Translation Production & Verification Workflow

To maximize accuracy and minimize manual C editing when completing the `106` new `v3.4` strings and future languages:

1. **Translation Production (Catalog-Only):** Provide one upstream source module (or extracted JSON slice) plus the corresponding `feat/english-localization` (`14108e6`) reference. Generate catalog entries **only** — do not rewrite C source files during translation. Preserve option ordering, placeholder tokens (`%u`), and LCD length limits.
2. **Source Verification:** Diff proposed entries against exact `v3.4` source strings and ensure no code, identifier, or dynamic provider string was altered.
3. **Automated Validation (`tools/gen_i18n.py`):** Reject missing/duplicate IDs, missing translations, placeholder mismatches, invalid UTF-8, and strings exceeding per-context width budgets (Tab 7 row titles, option labels, `29`-char toasts, `168 px` side panels, `176×176` radial sectors).
4. **Integration & Hardware Gate:** Only validated catalog entries enter codegen; compile/ELF verification runs first, followed by separate physical `ILCE-7RM3 v3.10` LCD verification.

## 9. Implementation Status Reconciliation — 2026-12-27

### Phase 0 — Baseline and source classification

The baseline and source classification work is recorded in the
implementation history.

### Phase 1 — Core i18n engine and code generation

The runtime i18n engine and translation catalogs are implemented.
Recorded CI, host-test and ARMv7 compilation results are documented
in the implementation journal. These results are not physical-camera
validation.

### Phase 2 — Native TextSprite localization

The source migration is implemented and was accepted by the maintainer
on 2026-12-27.

The maintainer's acceptance was based on the successful intended build,
smooth physical deployment of the custom `full_no_ptp_raw` artifact to
the ILCE-7RM3, the expected language switch and correct extension-menu
rendering.

Four custom-profile artifacts have been built and audited:
`full_no_ptp_raw`, `photo_no_ptp_raw`, `video` and `lite`.

The first two are custom feature configurations, not official
`full` and `photo` profile builds. Those official profiles still
depend on the private PTP RAW ABI header.

Physical-camera validation was performed on an ILCE-7RM3 running
firmware build `37113_08.2019110603`. Battery removal cleared the
RAM-resident extension. The ordinary power-off/on observation must
not be interpreted as proof of persistent installation.

**Acceptance boundary:** The maintainer's decision does not establish
that every originally identified validation item passed. LCD/EVF glyph
coverage, the initial Chinese glyph-rendering issue, language
persistence, Reset All behavior and other observations remain
limitations or follow-up work. The double-exposure output quality and
the reason for disabled `USB RAW Out` / `AWB Enh.` also remain
unresolved. These items must not be represented as independently
validated.

Remaining Chinese bitmap labels and localization/layout polish,
including radial-menu labels, are assigned to Phase 3.

See:
- [Phase 2 build audit](I18N_PHASE2_BUILD_AUDIT_2026-12-27.md)
- [Phase 2 physical validation](i18n_phase2_physical_validation_2026-12-27.md)

### Phase 3 — Custom OSD localization

The design and source audit have been reviewed, but the new shared
Latin atlas/renderer and English localization migration have not
started.

The existing custom OSD modules, Chinese bitmap assets and
module-specific font generators predate this phase.

The planned scope covers display calibration, live LUT view,
focus bracket view, radial menu and white-balance extension.

The implementation should begin with an independently tested
shared Latin renderer while preserving existing Chinese bitmap
rendering. Font source, licensing and reproducibility must be
established before integration.

### Phase 4 — Future languages and optional external packs

Deferred. External SD-card language packs are not part of the
current implementation scope.
