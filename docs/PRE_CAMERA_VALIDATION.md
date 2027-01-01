# Pre-camera validation workflow

The GitHub Actions workflow at .github/workflows/i18n-precamera-validation.yml runs the checks that can be performed without the camera-specific firmware shared libraries.

## What the workflow checks

1. The committed translation header matches the two JSON catalogs (tools/gen_i18n.py --check).
2. Generator validation rejects duplicate JSON keys, catalog mismatches, malformed UTF-8, control characters, over-budget strings and invalid scan placeholders. It also verifies that ordinary UI strings can contain literal percent signs.
3. The feature manifest resolves full, photo, video and lite and references existing source files. The i18n source remains registered in both build paths.
4. Host C tests exercise the current i18n API, language bounds, fallback chain, plural selection, formatting, NUL termination and truncation.
5. The i18n core compiles to an ARMv7-A object with the repository's freestanding warning policy. The object is checked for undefined symbols and the expected 4-byte i18n language-state BSS.
6. The migrated i18n core and modules compile as individual ARMv7 translation units under each profile that includes them; feature macros and source inclusion are derived from the actual manifest.
7. Per-object compiler logs, section headers, complete symbol tables, all relocation sections and section-size reports are uploaded as a short-lived Actions artifact.

## What it deliberately does not claim

- It does not link the complete .so for full, photo, video or lite.
- It does not claim the four complete add-on profiles were built.
- It does not test the five Phase 3 OSD renderers; they have not been implemented yet.
- It does not validate Sony TextSprite glyph coverage, LCD/EVF layout, runtime redraw, camera stability or physical-camera behavior.

The full add-on link requires the ARM LLVM linker and the matching ILCE-7RM3 v3.10 runtime libraries (libc-2.11.2.so, libdl-2.11.2.so and libpthread-2.11.2.so) referenced by A7R3_FW_LIB_DIR. These are not in the repository. Do not upload extracted firmware libraries as public repository files just to make a hosted build pass. Run the four linked profiles locally once the authorized firmware extraction and toolchain are available.

A successful workflow run is therefore a **pre-camera host/static/ARM-object pass**, not a complete firmware link or camera validation.


## Latest verified run

- **Run:** [GitHub Actions #6 — SUCCESS](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52013169760)
- **Commit:** `b47d3bcc0455fcecefa12125fef99e63f3243e17` on `docs/i18n-phase3-roadmap-v34`
- **Python regression suite:** 18 tests passed.
- **Translation generation:** `python tools/gen_i18n.py --check` passed.
- **Feature manifest:** `python tools/build_addon.py --list-features` passed.
- **Host C tests:** `ALL HOST I18N C TESTS PASSED`.
- **Core ARMv7 object:** compiled with `-Wall -Wextra -Werror`; zero named undefined symbols and `.bss = 4 B`. Section report: `.text = 780 B`, `.ARM.exidx = 40 B`, `.bss = 4 B`, `.rodata.str1.1 = 27,152 B`, `.data.rel.ro = 3,384 B`, `.rodata = 40 B`, `.ARM.attributes = 58 B`.
- **Migrated-module matrix:** all **17/17** translation-unit/profile cases compiled successfully.
- **Named UND counts by translation unit:** i18n core 0; native Tab 7 242; video module 15; LUT 12; shutter SFX 18. These are per-object cross-object/project/runtime references, not a final-link verdict. No symbol matched the compiler-helper watchlist.
- **Artifact:** [Download all ARMv7 object diagnostics — 106 files](https://github.com/HumamKhelili/a7r3-ram-extension-menu/actions/runs/52013169760/artifacts/17937337234).
- **Workflow warning:** GitHub emitted the existing Node.js 20 deprecation warning for the pinned action major versions. It did not affect the successful run; action-version maintenance remains separate.

The first diagnostic attempt exposed an unused static `append_uint()` helper in `a7r3_native_tab7.c`. Source inspection found only its definition and no call sites; it was removed in commit `b47d3bcc`. The final run above validates that cleanup. No active scan-string formatting path was changed.

This is a **pre-camera host/static/ARM-object pass**. It does not link the complete add-on for any profile, resolve camera firmware runtime symbols, prove final shared-library ELF invariants, or validate LCD/EVF rendering or physical-camera behavior. Phase 2 acceptance gates remain open.

## Migrated-module ARMv7 translation-unit diagnostics

The workflow additionally runs `tools/ci_compile_modules.py`. It imports the repository's `tools/build_addon.py` feature resolver and `tools/features_manifest.json`; it does not maintain a second, hand-written profile macro list.

For each of `full`, `photo`, `video` and `lite`, the helper derives:
- the enabled and disabled `A7R3_FEAT_*=1/0` definitions from `resolve_features()`;
- whether each target translation unit is present in that profile's actual `core_sources` plus resolved feature source set;
- the same ARMv7-A, soft-float, freestanding, PIC and warning-as-error compiler policy used by the add-on build, with link-only options omitted.

The current manifest results in **17 compile cases**: `a7r3_i18n.c` and `a7r3_native_tab7.c` and `a7r3_shutter_sfx.c` in all four profiles; `a7r3_lut.c` in full/photo/video; and `a7r3_video_mod.c` in full/video.

For each object, the workflow retains:
- compiler command and output;
- `llvm-readelf -SW` section-header dump;
- `llvm-readelf -sW` symbol-table dump;
- `llvm-readelf -rW` relocation dump for all relocation sections;
- `llvm-size -A` section-size report.

The helper writes `build/ci_obj_diag/SUMMARY.md` and appends the same concise table to the GitHub Actions job summary. It reports all named undefined symbols and highlights a diagnostic watchlist (`__aeabi_*`, `__gnu_*`, `__atomic_*`, `__stack_chk_*`, and common memory/formatting routines). Undefined symbols are **not** a failure condition for individual translation units because cross-object project references and camera/runtime APIs are expected before final linking. A source compilation failure remains a hard CI failure.

This additional step is still compile-only. It does not prove cross-file linking, firmware runtime symbol availability, final shared-library ELF invariants, camera runtime behavior, or physical-camera validation. The existing single-object i18n zero-UND / 4-byte-BSS check remains unchanged.

## Output directory path handling

`tools/ci_compile_modules.py --out-dir` accepts either an absolute path or a relative path. Relative paths are interpreted from the process working directory. The CLI now expands and resolves the path once, then passes the same absolute path to both object-diagnostics generation and `SUMMARY.md` writing. This prevents `Path.relative_to(ROOT)` from failing when object paths were created from a relative output directory.

A unit regression test covers the CLI handoff of the normalized path to both stages. This test does not compile ARM objects; the normal 17-case compiler matrix remains a separate compile-only validation.
