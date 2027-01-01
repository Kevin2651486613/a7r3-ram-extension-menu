#!/usr/bin/env python3
"""Offline unit tests for a7r3_astrotracer fixed-point astronomy solver & safety invariants."""
from __future__ import annotations

import json
import math
import re
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
ASTRO_C = REPO_ROOT / "src" / "modules" / "a7r3_astrotracer.c"
ASTRO_H = REPO_ROOT / "src" / "modules" / "a7r3_astrotracer.h"
TAB7_C = REPO_ROOT / "src" / "modules" / "a7r3_native_tab7.c"
MANIFEST = REPO_ROOT / "tools" / "features_manifest.json"

OMEGA_EARTH = 7.292115e-5  # rad/s
PIXEL_PITCH_UM = 4.5146
K_LIN_Q26 = 54198
K_ROLL_Q10 = 11708
SAFE_MAX_XY = 7800
SAFE_MAX_DR = 2400


def parse_sin_table() -> list[int]:
    src = ASTRO_C.read_text(encoding="utf-8")
    m = re.search(r"k_sin_q15\[91\]\s*=\s*\{([^}]+)\};", src, re.S)
    assert m is not None, "k_sin_q15[91] table not found"
    vals = [int(x.rstrip("uU")) for x in re.findall(r"\b\d+[uU]?\b", m.group(1))]
    assert len(vals) == 91
    return vals


K_SIN_Q15 = parse_sin_table()


def sin_deg10_q15(deg10: int) -> int:
    sign = 1
    while deg10 < 0:
        deg10 += 3600
    while deg10 >= 3600:
        deg10 -= 3600
    if deg10 >= 1800:
        deg10 -= 1800
        sign = -1
    if deg10 > 900:
        deg10 = 1800 - deg10
    q = (deg10 * 0xCCCCCCCD) >> 35
    r = deg10 - q * 10
    y0 = K_SIN_Q15[q]
    y1 = K_SIN_Q15[q + 1] if q < 90 else y0
    val = y0 + (((y1 - y0) * r * 6554) >> 16)
    return sign * val


def cos_deg10_q15(deg10: int) -> int:
    return sin_deg10_q15(deg10 + 900)


def atan2_deg10(y: int, x: int) -> int:
    ax = abs(x)
    ay = abs(y)
    if ax == 0 and ay == 0:
        return 0
    lo, hi = 0, 900
    while lo < hi:
        mid = (lo + hi + 1) >> 1
        if ay * cos_deg10_q15(mid) >= ax * sin_deg10_q15(mid):
            lo = mid
        else:
            hi = mid - 1
    if x >= 0:
        return lo if y >= 0 else -lo
    return (1800 - lo) if y >= 0 else -(1800 - lo)


def solve_fixed_point(
    lat_deg: float,
    az_deg: float,
    alt_deg: float,
    roll_deg: float,
    focal_mm: float,
    cal_q2_x: int = 101,
    cal_q2_y: int = 102,
    roll_en: bool = True,
) -> tuple[float, float, float]:
    """Bit-exact mirror of solve_sidereal_rates() in a7r3_astrotracer.c (returns cnt/s)."""
    lat10 = round(lat_deg * 10)
    az10 = round(az_deg * 10)
    alt10 = round(alt_deg * 10)
    rol10 = round(roll_deg * 10)
    f01 = round(focal_mm * 10)

    sin_phi = sin_deg10_q15(lat10)
    cos_phi = cos_deg10_q15(lat10)
    sin_a = sin_deg10_q15(az10)
    cos_a = cos_deg10_q15(az10)
    sin_h = sin_deg10_q15(alt10)
    cos_h = cos_deg10_q15(alt10)
    sin_r = sin_deg10_q15(rol10)
    cos_r = cos_deg10_q15(rol10)

    w_r0 = (cos_phi * sin_a) >> 15
    sh_ca = (sin_h * cos_a) >> 15
    w_u0 = ((cos_phi * sh_ca) - (sin_phi * cos_h)) >> 15
    ch_ca = (cos_h * cos_a) >> 15
    w_f = (-(cos_phi * ch_ca) - (sin_phi * sin_h)) >> 15

    w_r = ((cos_r * w_r0) + (sin_r * w_u0)) >> 15
    w_u = (-(sin_r * w_r0) + (cos_r * w_u0)) >> 15

    vh_q16 = (f01 * cal_q2_y * w_u * K_LIN_Q26) >> 26
    vv_q16 = (f01 * cal_q2_x * (-w_r) * K_LIN_Q26) >> 26
    vr_q16 = ((w_f * K_ROLL_Q10) >> 10) if roll_en else 0
    return vv_q16 / 65536.0, vh_q16 / 65536.0, vr_q16 / 65536.0


def solve_float_reference(
    lat_deg: float,
    az_deg: float,
    alt_deg: float,
    roll_deg: float,
    focal_mm: float,
    cal_q2_x: int = 101,
    cal_q2_y: int = 102,
) -> tuple[float, float, float]:
    """Exact floating-point ENU -> Camera 3D vector projection."""
    phi = math.radians(lat_deg)
    a = math.radians(az_deg)
    h = math.radians(alt_deg)
    r = math.radians(roll_deg)

    # Apparent sky rotation vector in ENU: -omega_earth * (0, cos(phi), sin(phi))
    w_sky = (0.0, -math.cos(phi), -math.sin(phi))

    # Camera orthonormal basis in ENU
    f_vec = (math.cos(h) * math.sin(a), math.cos(h) * math.cos(a), math.sin(h))
    r0_vec = (math.cos(a), -math.sin(a), 0.0)
    u0_vec = (-math.sin(h) * math.sin(a), -math.sin(h) * math.cos(a), math.cos(h))

    # Rotate right/up by camera roll
    r_vec = tuple(math.cos(r) * r0_vec[i] + math.sin(r) * u0_vec[i] for i in range(3))
    u_vec = tuple(-math.sin(r) * r0_vec[i] + math.cos(r) * u0_vec[i] for i in range(3))

    def dot(u, v):
        return u[0] * v[0] + u[1] * v[1] + u[2] * v[2]

    w_r = dot(w_sky, r_vec)
    w_u = dot(w_sky, u_vec)
    w_f = dot(w_sky, f_vec)

    cnt_per_um_x = (cal_q2_x / 4.0) / PIXEL_PITCH_UM
    cnt_per_um_y = (cal_q2_y / 4.0) / PIXEL_PITCH_UM
    f_um = focal_mm * 1000.0

    vy_cnt_s = f_um * OMEGA_EARTH * w_u * cnt_per_um_y
    vp_cnt_s = -f_um * OMEGA_EARTH * w_r * cnt_per_um_x
    vr_dr_s = w_f * OMEGA_EARTH * 78400.0
    return vp_cnt_s, vy_cnt_s, vr_dr_s


class AstrotracerMathTests(unittest.TestCase):
    def test_sin_cos_q15_accuracy(self) -> None:
        max_err = 0.0
        for deg10 in range(-3600, 7201, 7):
            got = sin_deg10_q15(deg10) / 32768.0
            ref = math.sin(math.radians(deg10 / 10.0))
            max_err = max(max_err, abs(got - ref))
            got_c = cos_deg10_q15(deg10) / 32768.0
            ref_c = math.cos(math.radians(deg10 / 10.0))
            max_err = max(max_err, abs(got_c - ref_c))
        self.assertLess(max_err, 0.0005, f"sin/cos Q15 max error too high: {max_err}")

    def test_atan2_deg10_all_quadrants(self) -> None:
        for deg in range(-179, 180, 3):
            x = int(round(16384 * math.cos(math.radians(deg))))
            y = int(round(16384 * math.sin(math.radians(deg))))
            got = atan2_deg10(y, x) / 10.0
            err = abs(((got - deg + 180.0) % 360.0) - 180.0)
            self.assertLessEqual(err, 0.15, f"deg={deg}: got={got}")

    def test_celestial_equator_pure_horizontal(self) -> None:
        # Lat=+35N, pointing South (Az=180), Alt=55 -> exact celestial equator (Dec=0)
        vp, vy, vr = solve_fixed_point(35.0, 180.0, 55.0, 0.0, 28.0)
        expected_vy = -28.0 * 1000.0 * OMEGA_EARTH * (102.0 / 4.0) / PIXEL_PITCH_UM
        self.assertAlmostEqual(vp, 0.0, delta=0.05)
        self.assertAlmostEqual(vr, 0.0, delta=0.05)
        self.assertAlmostEqual(vy, expected_vy, delta=0.05)

    def test_north_celestial_pole_pure_roll(self) -> None:
        # Lat=+35N, pointing North (Az=0), Alt=35 -> pointing directly at Polaris
        vp, vy, vr = solve_fixed_point(35.0, 0.0, 35.0, 0.0, 50.0)
        self.assertAlmostEqual(vp, 0.0, delta=0.05)
        self.assertAlmostEqual(vy, 0.0, delta=0.05)
        self.assertAlmostEqual(abs(vr), OMEGA_EARTH * 78400.0, delta=0.05)

    def test_arbitrary_3d_poses_match_float_reference(self) -> None:
        cases = [
            (35.0, 135.0, 42.0, 25.0, 50.0),
            (35.0, 90.0, 0.0, 0.0, 28.0),
            (-35.0, 225.0, 30.0, -18.0, 85.0),
            (60.0, 315.0, 70.0, 45.0, 135.0),
            (0.0, 45.0, 20.0, -90.0, 20.0),
        ]
        for lat, az, alt, roll, f in cases:
            vp, vy, vr = solve_fixed_point(lat, az, alt, roll, f)
            rvp, rvy, rvr = solve_float_reference(lat, az, alt, roll, f)
            scale = max(abs(rvp), abs(rvy), 1.0)
            self.assertLess(abs(vp - rvp) / scale, 0.005, f"vp mismatch on {cases}")
            self.assertLess(abs(vy - rvy) / scale, 0.005, f"vy mismatch on {cases}")
            self.assertLess(abs(vr - rvr), 0.05, f"vr mismatch on {cases}")

    def test_c_hygiene_and_safety_invariants(self) -> None:
        c_src = ASTRO_C.read_text(encoding="utf-8")
        # Strip comments before checking code invariants
        c_code = re.sub(r"/\*.*?\*/", "", c_src, flags=re.S)
        c_code = re.sub(r"//.*", "", c_code)

        self.assertNotRegex(c_code, r"\b(float|double)\b", "Floating-point forbidden in freestanding module")
        self.assertNotIn("O_SYNC", c_code, "Cached pwrite64 requires O_RDWR without O_SYNC")
        self.assertNotIn("0x04631E98", c_code, "Must never touch Backup.bin RAM mirror")
        self.assertNotRegex(c_code, r"\b(printf|snprintf|memcpy|memset|malloc)\b")
        # Ensure zero `/` or `%` operators in C code (guarantees zero __aeabi_idiv/uidiv)
        self.assertNotIn("/", c_code.replace('"/dev/mem"', "").replace('"/viewUnified2.so"', ""))
        self.assertNotIn("%", c_code)

    def test_manifest_and_tab7_id_hygiene(self) -> None:
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        self.assertIn("astrotracer", manifest["profiles"]["full"])
        self.assertIn("astrotracer", manifest["profiles"]["photo"])
        feat = next((f for f in manifest["features"] if f["id"] == "astrotracer"), None)
        self.assertIsNotNone(feat)
        self.assertFalse(feat["requires_kmod"])
        self.assertEqual(feat["macro"], "A7R3_FEAT_ASTROTRACER")

        tab7 = TAB7_C.read_text(encoding="utf-8")
        astro_strs = [int(x, 16) for x in re.findall(r"#define\s+STR_SYN_ASTRO_\w+\s+(0x[0-9a-fA-F]+)u", tab7)]
        self.assertGreaterEqual(len(astro_strs), 20)
        for sid in astro_strs:
            self.assertGreaterEqual(sid, 0x7F010860)
            self.assertLessEqual(sid, 0x7F0108FF)


if __name__ == "__main__":
    unittest.main()
