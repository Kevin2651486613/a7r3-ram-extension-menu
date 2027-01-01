# RAW correction bypass (English)

Covers manual §7.7, `ARCHITECTURE.md` section 23 and `FIRMWARE_OFFSETS_V310.md` section 19 in English, plus the motivation and hardware background, which are only here. Sony α7R III (ILCE-7RM3), firmware 3.10 only.

## Preliminaries

### Motivation

Before writing a RAW file, the A7R III applies several cosmetic corrections to the raw sensor readings. These are in the form of spatial filters for noise reduction and hot pixel removal, color shading correction, global raw scaling, row-patterned scaling on the left side, and cross-talk correction for PDAF-pixel neighbors. Several of these have been well-documented by Mark Shelley's article [here](https://www.markshelley.co.uk/Astronomy/camera_summary.html#SonyA7SII_A7III_A7RIII).

While these corrections are useful for correcting defects encountered in typical daylight photography, they can destroy detail (such as single or few-pixel stars) or otherwise introduce errors (like polygonal or circular rings) that do not calibrate out in a typical astrophotography capture pipeline (where flats and darks are used for calibrating vignetting and dark current, and rejection-stacking for removing hot pixels and noise). Therefore, it is desirable to astrophotographers to be able to disable each of these RAW correction steps.

### Hardware Blocks and Associated Corrections

Through tracing the firmware, we found that each of these steps is controlled by a (seemingly fixed-function) hardware block within the DFE, with memory-mapped control registers accessible from the Liro RTOS (`av-cam.bin`) before each frame readout.

| Override | Hardware block (DFE 0xfc000000 window) | What is applied in silicon vs. configured by firmware | Specific Defect |
| :--- | :--- | :--- | :--- |
| LGA | `IfmtLga` (`+0xa3e00..a3ffc`, ch0/ch1) | Applies the left-half row-interpolated fixed-point gain. The firmware loads a 32-node factory calibration table (camera-specific) and enable bit. | Primarily horizontal banding on the left half of the sensor. Does not calibrate out due to integer rounding, which can appear in heavily-stretched astrophotography |
| PGA | `ImgPga` (`+0xa5c00`, ch0/ch1) | Multiplies pixels by a fixed-point gain. The firmware computes and writes the 133/128 scale factor (or unity 1.0). The separate `IfmtPga` (`+0xa3c00`) carries any real digital ISO gain and is not touched. | Reduces max highlight headroom slightly (about 0.05 EV), while introducing concentric ring artifacts due to integer rounding. |
| MXCM | `ImgMxcm` (`+0xa5200..a548c`) | Applies the PDAF-neighbor crosstalk formula. The firmware loads the T1/T2/T3 tables, geometry, and bypass bit (`+0xa5290` bit 4). | The 7 green pixels around each pair of PDAF photosites are slightly reduced, and a small contribution of the neighboring blue pixels is added (away from the center, a little red is also added or removed). For very faint signals, the integer rounding leaves a fixed pattern that cannot calibrate out. |
| SHD | `ImgShd` (`+0xa5500..a57ac`) | Computes radial distance and linearly interpolates 32-knot gain curves to correct shading. The firmware picks a mode (0 = disabled, 1 = menu "Auto", 4 = menu "Off" with a recognized lens, which is **still active**) and writes centers, rates, and tables. | Produces concentric colored rings or polygons with some lenses, which when combined with integer rounding, do not calibrate out with flat frames. |
| Lim28 | `ImgSrsw` (`+0xa5f00..a5f1c`; HEAD half `HeadZdl` at `+3380`) | Executes the 8-neighbor spatial clamp. The firmware writes the enable bit (`+0xa5f00`) and short vs. 4+ s thresholds (`+0xa5f10/14`), which come from a stored table (T, below). | Applies the "star eater" filter on 4+s exposures, which deletes single-pixel stars, removes the cores of small stars, and can otherwise color-cast small stars. On shorter exposures it still clamps differences of 1 to 2 values, which alters the noise in calibration frames. |

## Menu Additions

We add a "RAW correction bypass" row on page 4 of the extension menu, which opens a submenu with overrides for each correction, and a toggle for all five corrections together.

**On = the correction is skipped. Off = stock.** It needs `a7r3_fl4.ko`; if it isn't available the row is gray and its description says why.

### The rows

The names below are in the order of the menu, which follows the language set in "Language / 语言" on page 3.

| Row | Effect when On |
|---|---|
| Bypass all RAW (astro) | switches the five below together |
| 133/128 gain bypass (PGA) | no 133/128 digital gain; with it, stock RAWs never contain certain values |
| Star eater bypass (Lim28) | no spatial clamp: small stars are kept, **and so are hot pixels**. The clamp is strong at about 4 s and longer; at shorter exposures it only removes differences of 1 to 2 values |
| Lens shading bypass (SHD) | no lens shading correction in the RAW. With some lenses (e.g. Samyang AF 14mm F2.8) that correction leaves colored polygonal rings that flats don't remove |
| L/R half gain bypass (LGA) | no row-by-row gain correction between the left and right half |
| PDAF pixel bypass (MXCM) | no correction of the green pixels next to the phase-detection pixels |

### How to use it

1. Switch on what you need, check that all six rows show the right state, and leave the menu.
2. **Let live view run for about 5 seconds before the first photo.**
3. **Take lights, flats, darks and bias frames with exactly the same settings.** Bypassed lights with stock flats, or the other way round, leave errors.
4. The camera no longer removes hot pixels, so take darks and dither between photos.
5. **Everything goes back to Off when the camera is switched off**, even if the extension menu is still there. Check this page after every power-on.

- The settings are never saved to `CONFIG.CFG`. "Reset all to default" switches all of them off simultaneously.
- Keep long-exposure NR and pixel shift off: neither was tested.
- Only RAWs were checked. The effect on JPEG and video was not tested.
- If the page says that the last change was refused, the change did not happen; the settings shown are the real ones.

### How it works

As mentioned, each correction is applied by an individual hardware block in the DFE.

Each correction is controlled by **one data byte** in the camera's real-time firmware (`av-cam.bin`, base `0x635c6000`; physical address = virtual address - `0x60000000`). No code is changed. We found no path that writes these five bytes back to flash. We intentionally avoided other possibilities, such as directly editing the T table for Lim28, as this risked writing to flash via CamShadow. See the targeted bytes below:

| Bit | Name | Virtual address | Stock | Bypass | Meaning in the firmware |
|---|---|---|---|---|---|
| `0x01` | PGA | `0x646435f5` | `0x00` | `0x10` | high byte of the gain halfword at `0x646435f4`: 0 = stock 133/128, `0x1000` = unity |
| `0x02` | Lim28 | `0x6466167b` | `0x00` | `0x01` | option block +1: skip the spatial clamp |
| `0x04` | SHD | `0x6466167d` | `0x00` | `0x01` | option block +3: skip lens shading |
| `0x08` | LGA | `0x6466167a` | `0x00` | `0x01` | option block +0: skip the left/right gain |
| `0x10` | MXCM | `0x6435778c` | `0x14` | `0x00` | number of modes in the PDAF crosstalk descriptor; 0 = no mode matches |

- **Kernel interface:** control word `0x7E66` in `a7r3_fl4.ko`. Commands: `QUERY 0x100`, `CHECK 0x101`, `APPLY 0x200 | mask`, `RESTORE 0x300 | bits`.
- **Checks before writing:** 17 places in the firmware must match, each byte must hold its stock or bypass value, and 11 run-time guards must pass. Otherwise nothing is written. The guards never block going back to stock.
- **Writing:** inside `stop_machine()`, with cache maintenance and a read-back from memory. A wrong read-back rolls everything back.
- **Menu:** always shows the state read from memory, not a remembered one, because switching the camera off resets the bytes while the menu may survive. After a change, the plugin updates all six rows itself, because Sony's menu only re-reads the row that was edited.
- **Error codes:** `-1` permission, `-5` read-back failed and rolled back, `-14` memory not readable, `-19` other firmware, `-22` bad command, `-71` a guard failed, `-84` unknown value, `-117` rollback failed too.
- **Never write the MXCM backup record `0x3014d` (memory `0x64338800`).** It belongs to the camera's calibration data.

### Side effects

When active, the SHD override supersedes the stock menu's "Shading Compensation" setting. The live-view path uses some of the same switches, so artifacts like hot pixels may be visible there. Furthermore, each of the overrides is reset when the camera powers off by the power switch. If needed, re-toggle them back on after turning the camera back on.

With the PGA bypass, clipped pixels no longer all sit at 16383 but between about 16223 and 16383, possibly due to small physical differences in the photosites. If highlights turn pink or magenta, set the white level to 16200 in the RAW converter (measured at ISO 640).

## Reference: parameters behind each block

Background for maintainers. **The feature does not change the records and tables listed here, and they should not be patched.** Except for the MXCM tables, they are RAM copies of stored settings (Backup records), which the firmware's CamShadow mechanism can write back to flash.

- **Preset** = value in Sony's 3.10 update package. A camera's own stored copy can differ.
- Register values come from running the firmware code in an emulator. They were not read from the hardware.
- What the hardware does with them is inferred from RAW files. There is no datasheet.

| Block | Parameters come from | Address |
|---|---|---|
| Lim28 | record `0x30070` / `0x30132` (table T) | `0x64620b7e` |
| PGA | record `0x30145` | `0x64342db8` |
| SHD | record `0x30071`, plus data from the lens | `0x6433c6a0` |
| LGA | record `0x3000f` (factory calibration of each camera), `0x3006d` (settings) | `0x6461d4de`, `0x6433c600` |
| MXCM | tables in the firmware image; record `0x3014d` holds a force switch | `0x63e20f20`; `0x64338800` |

### The option bytes (Lim28, SHD, LGA)

These are three of the five bytes the feature does write. They are part of one block at `0x6466167a`: `+0` LGA, `+1` Lim28, `+3` SHD. The firmware clears it at power-on and copies it to `0x6466166b` for each job, so we simply write the source byte.

**Only 0 and 1 are safe.** SHD = 2 forces the lens correction on. Lim28 = `0x10` or `0x20` makes the firmware write uninitialized stack data to the registers (emulated).

### Lim28: table T

Firmware path: `0x639bb290` → `0x639be0fc` → `0x639bd564` (on or off) and `0x639bdbb4` (thresholds) → `0x639bd2d0` (registers).

The firmware picks one configuration byte per photo, from the ISO band and from whether the exposure is "short" or "long":

| Offset in T | Preset | Meaning |
|---|---|---|
| `+0x30`, `+0x32` | `0x09ff`, `0x07ff` | limits of the ISO bands. ISO code: `0x1000` = ISO 100, minus `0x100` per stop |
| `+0x1d0..0x1dc` | `0x0e00` | timed photos: long if the shutter code is at or below this. `0x0e00` is exactly 4 s; 3.2 s is `0x0e56` |
| `+0x1e0..0x1ec` | 4000 | Bulb: long if the timer reaches this, about 4 s |
| `+0x75`, `+0x76`, `+0x77` | `0x31`, `0x31`, `0x12` | configuration byte, short, for the three ISO bands |
| `+0x7d`, `+0x7e`, `+0x7f` | `0x11`, `0x11`, `0x11` | configuration byte, long |
| `+0x6a`, `+0x6c`, `+0x6e` | 1, 2, `0xff` | mode 1 thresholds and an extra byte, used only if bit 5 is set |
| `+0x70`, `+0x72`, `+0x74` | `0x3fff`, `0x3fff`, 0 | the same for mode 2 |
| `+0x78`, `+0x7a`, `+0x7c` | 300, 1000, 3 | the same for mode 3, which no preset configuration byte selects |

Configuration byte: bits 0 to 3 = mode (0 = off). Bit 4 is always set in the preset; its effect is unknown. Bit 5 = use the thresholds above; without it both are `0x3fff`, the full 14-bit range.

| Exposure | ISO | Byte | `+0xa5f10` | Effect in the RAW |
|---|---|---|---|---|
| up to 3.2 s | up to 25600 | `0x31` | `0x00020001` | clamps only pixels 1 to 2 values outside the range of their neighbors |
| up to 3.2 s | 32000 and up | `0x12` | `0x3fff3fff` | removes only large outliers, above roughly 128 values |
| 4 s and longer | all | `0x11` | `0x3fff3fff` | clamps every pixel to the range of its neighbors: **the star eater** |

So in normal single photos the filter is never off in stock: at 4 s the firmware removes its limit. The bypass clears the low byte of `+0xa5f00` (mode 0) and leaves the thresholds alone. In emulation, the filter mode recorded in the MakerNote does not change, so check the pixels, not the tag.

Changing the long bytes in T from `0x11` to `0x31` should give the short-exposure behavior at any length, but T can be written back to flash, and the filter would still run.

### PGA: 133/128

- The gain is stored as a logarithm in steps of 1/256 EV: record `0x30145` `+0x484` = 15. The firmware turns it into 256 × 2^(15/256) = 266, and 266/256 = 133/128.
- Result: `out = 512 + floor((133 × n + 64) / 128)`, with `n` the value above black. Five of every 133 output values never occur (these are the gaps in the histogram that Mark Shelley reports). The first above black are 525, 552, 578, 605 and 632.
- It runs after the shading correction, so the two rounding errors add up. In 12-bit files it runs before the cut to 12 bits.
- At ISO 25600, `IfmtPga` also applies a real gain of 589/256. The override keeps it, as this is a genuine component of the gain for said ISO.

### SHD: gain curves

- Four curves (R, G1, G2, B) with 32 points each, linearly interpolated over the distance from the frame center to the corner. `out = (n × gain + 8192) >> 14`, with 16384 = 1.0; this formula matches our flats.
- MakerNote `0x9405` (encrypted) records the mode at `+0x354` and the curves from `+0x1b8`, there with 4096 = 1.0.

| Mode | When | Curves |
|---|---|---|
| 0 | no recognized lens, or our bypass | block disabled |
| 1 | menu "Auto" | lens vignetting curve times the color curves of mode 4 |
| 4 | menu "Off" with a recognized lens | color curves only |

In mode 4, a Tamron 28-75 mm and a Sony 200-600 mm had flat curves. A Samyang AF 14 mm F2.8 had steps of 1/128, with up to +3.1 % in red, +0.8 % in green, none in blue. Each step shows as a ring. The rings are polygons with 16 corners, not circles: seen from the frame center, the corners lie on the axes, on the diagonals and at slopes of 1/2 and 2 (measured: 26.6 ± 0.1 degrees; slope 1/2 is 26.57). So the hardware most likely approximates the distance with straight-line segments.

### LGA: row gains

- 32 points per color at `+0xa3f00`, about 171 rows apart in full-frame photos, linearly interpolated. Each is a right/left ratio from the factory calibration, stored as a deviation from 16384 (= 1.0).
- Only the left half (up to about column 3992) is multiplied. The deviations are small: up to 0.25 % on the test camera.
- Because the result is rounded to whole values, the gain does nothing below about 200 values above black. Faint lights therefore keep the sensor's own left/right difference while bright flats have it corrected, which leaves bands and a step in the middle after calibration.

### MXCM: crosstalk factors

`out = G - (cG × G + cR × R + cB × B) / 1024`, above black, with R and B from the nearest ordinary pixels:

| Green pixel | cG | cR | cB |
|---|---|---|---|
| above or below a PDAF site | 5 | 0 | -2 |
| left of the pair | 10 / 5 / 12 | 0 / 0 / -1 | -3 / -2 / -2 |
| between the two | 14 / 8 / 14 | -1 / 0 / -1 | -5 / -4 / -5 |
| right of the pair | 12 / 6 / 10 | -1 / 0 / 1 | -2 / -2 / -3 |

Three numbers = left edge / center (columns 2048 to 5948) / right edge, linear in between. They are the firmware tables T1, T2 and T3 times 58, 6 and 21, divided by 64. About 2 million green pixels are affected, by 0.4 to 0.9 % in our flats.

Record `0x3014d` also has a force switch at `+0x90` that could bypass the block. It is not used here for the reason in the warning above: the record belongs to the calibration data and can be written back.
