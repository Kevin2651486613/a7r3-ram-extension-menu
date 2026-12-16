# Sony A7R III English Localization — Hardware Deployment & Validation Report

**Document Status:** Complete & Verified  
**Target Hardware:** Sony α7R III / ILCE-7RM3 (Firmware v3.10)  
**Test Date:** December 16, 2026  
**Operator Environment:** Windows 10/11 x64 PC over direct USB  

---

## 1. Environment & Hardware Prerequisites

* **Camera Body:** Sony A7R III / ILCE-7RM3
* **Camera Firmware Version:** Official v3.10
* **Initial USB State:** Camera connected via USB in **Mass Storage** mode.
* **Driver & Session Handling:** The project's automated `one-click` deployment workflow (`tools/a7r3_addon_console.py`) seamlessly executed the transition to USB Service Mode via `win_usb_driver.py` and restored standard Windows USB drivers (`USBSTOR`) immediately after memory injection.

---

## 2. English Artifact & Baseline Integrity

* **Build System:** Generated using the project's compile-time locale selection build system (`python tools/build_addon.py --locale en`).
* **Current Upstream Baseline (`upstream/feat/native-tab7-a1` @ `4bbe66b`):**
  * Official Chinese prebuilt binary (`prebuilt/demo_native_tab7_ram.so`): `466,772` bytes, SHA-256: `C5EC0278EDC3A73CD442A5E92F3E99ED19FEC914869769CE77C84C2443A66567` (updated upstream in commit `4bbe66b` to integrate real-time Live-View scope waveform support).
  * Current English build (`build/demo_native_tab7_ram_en.so`): `469,852` bytes, SHA-256: `2394D4574F3ED5312F97A8CF172FA59BEE29E037800E6F761E2064D042DF6448`.
* **Historical Hardware Test Artifacts (Tested Dec 16, 2026):**
  * Tested English binary (`build/demo_native_tab7_ram_en.so`): `438,088` bytes, SHA-256: `4FDEB5DE0C644AEF07E4EE3305161EB4992225B8AD08A7D7E1D9258B2EC26B3E`.
  * Pre-`4bbe66b` Chinese reference binary (`build/demo_native_tab7_ram_zh_reference.so`): `438,032` bytes, SHA-256: `A5BDBA1726C66B4B2796D9650F3538B8CACC96810ED7B7E4D33286229C97CE09`.
* **Static Audit:** The historical English binary underwent an exhaustive static audit against the Chinese reference binary prior to physical deployment, verifying 100% equivalence in ELF headers, `PT_LOAD` segments, dynamic symbol bindings (2,273 symbols), relocation entry targets (870 entries), and fail-closed camera model checks (`0x71030013`).

---

## 3. Physical Hardware Test Executions & Results

### Test Execution 1: Initial User-Space Deployment (`--no-lut`)

**Deployment Command:**
```powershell
python .\tools\a7r3_addon_console.py one-click --so .\build\demo_native_tab7_ram_en.so --no-lut
```

* **Purpose:** Validate basic RAM injection, native Category 7 menu rendering, and user-space UI interaction without loading kernel modules.
* **Observed Results:**
  1. The English extension deployed successfully into `/tmp_bt` tmpfs.
  2. The native Category 7 menu opened seamlessly with full English UI text and option labels.
  3. Menu navigation using physical dials, joystick, and rear buttons functioned normally.
  4. Menu Touch Control setting enabled smooth, responsive touchscreen navigation.
  5. Pinch-to-zoom gestures in live view and playback operated correctly.
  6. Playback focus-point reticle overlay rendered and tracked correctly.
  7. *Note on Scope:* As designed, kernel-module-dependent features (such as 4:3 crop, Bulb14, custom LUT preview) were intentionally unavailable during this initial `--no-lut` run.

### Test Execution 2: Full Extension Deployment (Kernel Modules Enabled)

**Deployment Command:**
```powershell
python .\tools\a7r3_addon_console.py one-click --so .\build\demo_native_tab7_ram_en.so
```

* **Purpose:** Validate full extension functionality, including pure-RAM kernel module loading (`a7r3_fl4.ko`) and hardware LUT features.
* **Observed Results:**
  1. The full extension deployed cleanly in a single one-click pass.
  2. Pure-RAM kernel module `a7r3_fl4.ko` initialized without error.
  3. All extension subsystems operated normally with zero observed regressions or unexpected behavior.

---

## 4. Safety & Runtime Disclaimer

* **Pure-RAM Execution:** The deployment operates entirely within volatile camera RAM (`/tmp_bt` tmpfs) and does not write to permanent NAND/Flash partitions. Powering off or removing the camera battery completely restores default camera state.
* **Risk Disclosure:** As noted in [DISCLAIMER.md](../DISCLAIMER.md) and [CONTRIBUTING.md](../CONTRIBUTING.md), interacting with camera process memory over Service Mode carries inherent operational risks. Pure-RAM deployment is not risk-free.
* **Test Scope Limitation:** While all primary user-facing features (menu navigation, touch gestures, playback focus overlay, and full kernel module functionality) operated normally during testing, this report does not claim exhaustive testing of every minor menu permutation, edge case, or shooting mode.
