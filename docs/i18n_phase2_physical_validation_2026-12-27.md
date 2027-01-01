# Phase 2 — Physical A7R III Validation Record

**Date:** 2026-12-27  
**Device:** Sony ILCE-7RM3  
**Camera build:** `37113_08.2019110603` (identified by the deployment tool from `/version.txt`)  
**Artifact:** `full_no_ptp_raw` (custom profile; PTP RAW excluded)  
**Artifact size:** 894,868 bytes  
**SHA-256:** `CBEB880FEBFBD84D33C083B9C7360FE92AE383FCD09C3173F30B81B2971EC8F8`

## 1. Deployment

**Command used:**

```powershell
python tools\a7r3_addon_console.py deploy --so $so --no-lut
```

The deployment console reported:

- RAM/tmpfs-only deployment to `/tmp_bt` and RAM, with zero NAND Flash writes.
- Camera identified as `ILCE-7RM3`, build `37113_08.2019110603`.
- An existing instance was detected and safely unloaded; the log reported restoration flags for native hooks.
- Runtime payloads were generated from local `viewStlrec.uxc`.
- `dlopen(/tmp_bt/addon_ram_2.so)` succeeded and returned handle `0x22151180`.
- Extension status reported running, with the background worker alive.
- The console's feature-status checks reported the listed menu and feature hooks as ready.

These are deployment-console reports. They do not independently prove every feature's complete behavior.

## 2. Physical observations

### Localization and rendering

- Initially, the extension menu displayed rectangles instead of Chinese glyphs, although the camera's system language was English.
- The language row was navigated without readable text. The user located the row whose value contained `/english` and selected English.
- Main-menu strings changed to English immediately; no reboot was needed for the visible change.
- Most radial-menu strings remained Chinese, so translation coverage is incomplete.
- Some English labels appear unnecessarily abbreviated despite available space. `DISP Enh.` is one example; wording and layout need review.

### Feature interaction and availability

- **Radial menu:** user reported normal operation and a good interaction experience.
- **Double exposure:** user reported that the function operated correctly.
- **Double-exposure JPEG preview:** appeared poor in quality. No saved full-resolution JPEG inspection or controlled comparison has been performed; the cause is unknown.
- **USB RAW Out:** displayed greyed out; reason not yet established.
- **AWB Enh.:** also displayed greyed out; reason not yet established.

**Radial-menu clarification:** The radial-menu interaction was
physically exercised during Phase 2. The remaining Chinese bitmap
labels and their English localization are Phase 3 work and do not,
by themselves, block Phase 2 acceptance.

### Power-off/on and battery-removal observations

Two separate tests were performed:

1. The camera was switched off for approximately one minute and then powered on again. The extension menu was still present.
2. The battery was subsequently removed and reinserted. After this full power interruption, the extension menu was no longer present, as expected for a RAM-only deployment.

The reason the menu remained available after the ordinary switch-off/on cycle has not been established. Do not interpret that observation as proof of persistent installation. The deployment console explicitly reported zero NAND Flash writes and a deployment limited to `/tmp_bt` (tmpfs) and RAM.

The battery-removal test confirms that the extension menu was cleared after complete power removal. Normal camera operation after reinsertion was not separately documented.

## 3. Validation matrix

| Test | Result | Evidence / limitation |
|---|---|---|
| Exact artifact deployed | Pass | Size and SHA-256 recorded above |
| Camera model/build gate | Pass | Console identified ILCE-7RM3 and build string |
| Shared-object load | Pass | `dlopen` returned a handle |
| Extension worker and menu hooks | Pass (console-reported) | Runtime status checks passed |
| Main-menu runtime English switch | Pass | English appeared immediately after selection |
| Initial Chinese glyph display | Issue | Rectangles appeared instead of glyphs |
| Radial-menu translation | Incomplete | Most strings remained Chinese |
| English label wording | Needs review | Some abbreviations appear unnecessary |
| Radial-menu interaction | Pass (user-observed) | User tested and reported normal operation |
| Double-exposure operation | Pass (user-observed) | Function operated correctly |
| Double-exposure JPEG preview | Needs investigation | Poor preview quality reported; no file-level diagnosis |
| USB RAW Out | Unavailable in this test | Greyed out; cause unknown |
| AWB Enh. | Unavailable in this test | Greyed out; cause unknown |
| Menu after ordinary switch-off/on | Observed present | Mechanism unknown; not proof of persistence |
| Menu after battery removal/reinsertion | Cleared as expected | Confirms extension did not remain available after complete power removal |
| Language setting after power cycle | Not verified | Menu presence alone does not prove language persistence |
| Reset All behavior | Not tested | Open |
| LCD versus EVF glyph coverage | Not tested | Open |

## 4. Follow-up work

1. Investigate why the initial language state produced rectangle glyphs, and test supported languages on both LCD and EVF.
2. Complete radial-menu translations and review label wording/available width, including `DISP Enh.`.
3. Determine the intended prerequisites or gating conditions for `USB RAW Out` and `AWB Enh.` before treating their disabled state as a defect.
4. Inspect the saved full-resolution double-exposure JPEG and compare it with the camera preview to determine whether the quality concern is preview-only or present in the file.
5. Test language persistence separately across a power cycle and test `Reset All` behavior.
6. Investigate why the menu remained present after ordinary switch-off/on. Do not infer NAND persistence from this observation.
7. Keep the battery-removal result as evidence that the RAM extension was cleared after complete power removal; do not generalize it into a broader recovery claim without additional checks.

## 5. Acceptance decision

**Phase 2 physical validation: partially passed; overall Phase 2 acceptance remains open.**

The exact `full_no_ptp_raw` build was loaded on an ILCE-7RM3 and several core runtime interactions were observed working. The main-menu language switch worked immediately, and the radial menu and double exposure were exercised. Initial glyph rendering, incomplete radial-menu translations, disabled features, output-quality questions and remaining acceptance checks are still open.
