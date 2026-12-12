#!/usr/bin/env python3
"""Offline .cube -> ZPLOOK01 converter & OKLab perceptual joint optimizer for Sony A7R3 v3.10.

Foolproof batch usage (recommended):
    1. Put one or more 3D .cube files into <repo>/lut_cubes/
       (optional subfolders std/, slog2/, slog3/, hlg/ or filename keywords).
    2. Run: python tools/cube_to_zplook.py   (or double-click 打包自定义LUT.bat)
       -> outputs build/custom-cubes.zplook and syncs to sd_card/LUT/ if present.

Advanced usage:
    python tools/cube_to_zplook.py --builtin-log-pack -o prebuilt/a7r3-log-rec709.zplook
    python tools/cube_to_zplook.py --cube my_slog3.cube --source slog3 --name "My SLog3" -o out.zplook
"""

from __future__ import annotations

import argparse
import re
import shutil
import struct
import sys
import zlib
from pathlib import Path

try:
    import numpy as np
except ImportError:
    print("[!] 缺少 numpy，无法进行 .cube 色彩拟合。请先运行: pip install numpy", file=sys.stderr)
    raise SystemExit(1)

REPO_DIR = Path(__file__).resolve().parent.parent
DEFAULT_CUBE_DIR = REPO_DIR / "lut_cubes"
DEFAULT_OUT_PATH = REPO_DIR / "build" / "custom-cubes.zplook"
DEFAULT_BUILTIN_OUT = REPO_DIR / "prebuilt" / "a7r3-log-rec709.zplook"
DEFAULT_SD_LUT_DIR = REPO_DIR / "sd_card" / "LUT"
MAX_PACK_LOOKS = 64

ZPL_MAGIC = b"ZPLOOK01"
ZPL_HEADER = 24
ZPL_ENTRY = 2604

FLAG_MATRIX_MUL = 1 << 1
TARGET_SHIFT = 8
TARGET_IDS = {
    "std": 0,
    "slog2": 1,
    "slog3": 2,
    "hlg": 3,
}

# Verified A7R3 v3.10 stock matrices (Q10, row-major)
M_STD = np.array(
    [[1141, -205, 88], [-52, 1229, -154], [70, -225, 1179]], dtype=np.float64
) / 1024.0
M_ITU709 = np.array(
    [[1282, -203, -55], [-9, 1033, 0], [132, -167, 1059]], dtype=np.float64
) / 1024.0
M_CINE = np.array(
    [[1259, -205, -30], [0, 1024, 0], [46, -47, 1025]], dtype=np.float64
) / 1024.0

# Exact A7R3_STOCK_GAMMA[96] (Creative Style Standard)
A7R3_STOCK_GAMMA = np.array([
    15, 30, 47, 63, 80, 97, 113, 129, 145, 160, 174, 188,
    201, 214, 226, 239, 250, 262, 273, 285, 296, 307, 318, 329,
    340, 351, 361, 372, 383, 393, 403, 413, 431, 448, 464, 479,
    493, 506, 518, 531, 542, 554, 565, 577, 588, 599, 609, 620,
    640, 658, 675, 691, 706, 720, 734, 746, 758, 769, 779, 788,
    797, 806, 814, 821, 850, 877, 898, 914, 929, 942, 953, 961,
    972, 982, 989, 996, 1003, 1009, 1016, 1023, 1023, 1023, 1023, 1023,
    1023, 1023, 1023, 1023, 1023, 1023, 1023, 1023, 1023, 1023, 1023, 1023,
], dtype=np.float64)

# Measured A7R3 v3.10 PP native 10-bit Gamma curves (indices 0,15,31,47,63,71,79,87,95)
PP_KNOT_IDX = np.array([0, 15, 31, 47, 63, 71, 79, 87, 95], dtype=np.float64)
PP_KNOT_VALUES = {
    "slog2": np.array([38, 269, 366, 471, 692, 805, 871, 918, 918], dtype=np.float64),
    "slog3": np.array([84, 336, 412, 489, 646, 724, 770, 803, 803], dtype=np.float64),
    "hlg":   np.array([15,  77, 176, 267, 571, 716, 796, 850, 850], dtype=np.float64),
}

# Measured linear scene-reflection anchors for the 9-segment axis (indices 0..95)
# Calibrated so index 31 = 0.18 middle gray, matching measured S-Log3/S-Log2/HLG2 pnat knots.
LOG_LINEAR_R = np.interp(
    np.arange(96, dtype=np.float64),
    PP_KNOT_IDX,
    np.array([0.0, 0.09, 0.18, 0.36, 1.44, 2.88, 4.32, 5.76, 8.64], dtype=np.float64),
)


def pnat_curve_96(source: str) -> np.ndarray:
    if source == "std":
        return A7R3_STOCK_GAMMA.copy()
    vals = PP_KNOT_VALUES[source]
    return np.interp(np.arange(96, dtype=np.float64), PP_KNOT_IDX, vals)


def srgb_to_oklab(rgb: np.ndarray) -> np.ndarray:
    """Convert display-referred sRGB [0,1] (..., 3) to perceptual OKLab."""
    c = np.clip(rgb, 0.0, 1.0)
    lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    l = 0.4122214708 * lin[..., 0] + 0.5363325363 * lin[..., 1] + 0.0514459929 * lin[..., 2]
    m = 0.2119034982 * lin[..., 0] + 0.6806995451 * lin[..., 1] + 0.1073969566 * lin[..., 2]
    s = 0.0883024619 * lin[..., 0] + 0.2817188376 * lin[..., 1] + 0.6299787005 * lin[..., 2]
    l_ = np.cbrt(np.maximum(l, 0.0))
    m_ = np.cbrt(np.maximum(m, 0.0))
    s_ = np.cbrt(np.maximum(s, 0.0))
    L = 0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_
    a = 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_
    b = 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_
    return np.stack([L, a, b], axis=-1)


def parse_cube(path: Path) -> np.ndarray:
    size = None
    has_1d = False
    vals: list[list[float]] = []
    for raw in path.read_text(encoding="utf-8-sig", errors="ignore").splitlines():
        if "#" in raw:
            raw = raw.split("#", 1)[0]
        line = raw.strip()
        if not line:
            continue
        if line.startswith("LUT_3D_SIZE"):
            size = int(line.split()[1])
            continue
        if line.startswith("LUT_1D_SIZE"):
            has_1d = True
            continue
        if line[0].isalpha():
            continue
        parts = line.split()
        if len(parts) >= 3:
            vals.append([float(parts[0]), float(parts[1]), float(parts[2])])
    if size is None:
        if has_1d:
            raise ValueError(f"Unsupported 1D .cube LUT (requires 3D LUT_3D_SIZE): {path}")
        raise ValueError(f"Missing LUT_3D_SIZE in .cube file: {path}")
    if size < 2 or len(vals) != size ** 3:
        raise ValueError(f"Invalid .cube file {path}: size={size}, entries={len(vals)}")
    # .cube order: R fastest, then G, then B -> reshape (B, G, R, 3) then transpose to (R, G, B, 3)
    arr = np.asarray(vals, dtype=np.float64).reshape((size, size, size, 3))
    return np.transpose(arr, (2, 1, 0, 3))


def eval_cube_trilinear(cube: np.ndarray, rgb: np.ndarray) -> np.ndarray:
    n = cube.shape[0]
    p = np.clip(rgb, 0.0, 1.0) * (n - 1)
    i0 = np.floor(p).astype(np.int32)
    i0 = np.minimum(i0, n - 2)
    f = p - i0
    r0, g0, b0 = i0[..., 0], i0[..., 1], i0[..., 2]
    fr, fg, fb = f[..., 0:1], f[..., 1:2], f[..., 2:3]

    c000 = cube[r0, g0, b0]
    c100 = cube[r0 + 1, g0, b0]
    c010 = cube[r0, g0 + 1, b0]
    c110 = cube[r0 + 1, g0 + 1, b0]
    c001 = cube[r0, g0, b0 + 1]
    c101 = cube[r0 + 1, g0, b0 + 1]
    c011 = cube[r0, g0 + 1, b0 + 1]
    c111 = cube[r0 + 1, g0 + 1, b0 + 1]

    c00 = c000 * (1.0 - fr) + c100 * fr
    c10 = c010 * (1.0 - fr) + c110 * fr
    c01 = c001 * (1.0 - fr) + c101 * fr
    c11 = c011 * (1.0 - fr) + c111 * fr
    c0 = c00 * (1.0 - fg) + c10 * fg
    c1 = c01 * (1.0 - fg) + c11 * fg
    return np.clip(c0 * (1.0 - fb) + c1 * fb, 0.0, 1.0)


def build_tone_curve_96(r_in: np.ndarray, style: str) -> np.ndarray:
    """Analytic Log/HLG -> Rec.709 96-point tone curve with smooth highlight roll-off."""
    # Map r=0.18 -> ~0.405..0.415 with filmic shoulder preserving extra highlight stops
    if style == "rec709":
        # Modified ITU709 + smooth soft-knee above 0.72 so 1.5~4.0x exposure rolls cleanly into [0.85..1.0]
        knee = 0.72
        max_r = 4.6
        y = np.zeros_like(r_in)
        for i, r in enumerate(r_in):
            if r <= 0.018:
                v = 4.5 * r
            elif r <= knee:
                v = 1.099 * (r ** 0.45) - 0.099
            else:
                v_k = 1.099 * (knee ** 0.45) - 0.099
                t = min(1.0, (r - knee) / (max_r - knee))
                # smooth asymptotic shoulder approaching 1.0 without abrupt hard clip
                v = v_k + (1.0 - v_k) * (1.0 - (1.0 - t) ** 2.2)
            y[i] = v
    elif style == "cine709":
        # Slightly softer blacks + rolled shoulder (Sony LC-709A inspired)
        y = np.zeros_like(r_in)
        for i, r in enumerate(r_in):
            t = r / (r + 0.255)
            # Lift toe slightly while keeping 0.18 around 0.41
            v = 0.02 + 0.98 * (t ** 0.92)
            y[i] = v
    elif style == "warm_film":
        # Rich contrast + lifted black floor + smooth filmic highlights
        y = np.zeros_like(r_in)
        for i, r in enumerate(r_in):
            t = r / (r + 0.245)
            v = 0.032 + 0.955 * (t ** 1.03)
            y[i] = v
    else:
        raise ValueError(f"Unknown tone style: {style}")
    y10 = np.round(np.clip(y, 0.0, 1.0) * 1023.0)
    return np.maximum.accumulate(y10).astype(np.int32)


def rgb_to_ycbcr_grid_coords(rgb: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Map display RGB [0,1] into 5(L) x 9(Cr/Cb) 3D grid coordinates in [0,4] x [0,8] x [0,8]."""
    y = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    cb = (rgb[..., 2] - y) * 0.564 + 0.5
    cr = (rgb[..., 0] - y) * 0.713 + 0.5
    return np.clip(y * 4.0, 0.0, 4.0), np.clip(cb * 8.0, 0.0, 8.0), np.clip(cr * 8.0, 0.0, 8.0)


def fit_cube_oklab_joint(
    source: str,
    target_rgb_fn,
    base_mat: np.ndarray,
    rel_mat: bool,
    gamma_override: np.ndarray | None = None,
    linear_domain: bool = False,
    iters: int = 6,
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, dict[str, float]]:
    """Jointly optimize 3x3 matrix + 96-pt Gamma + 5x9x9 s7 Grid in perceptual OKLab space."""
    pnat = pnat_curve_96(source) / 1023.0
    if linear_domain:
        x_axis = (LOG_LINEAR_R / LOG_LINEAR_R[-1]) if source != "std" else np.linspace(0.0, 1.0, 96)
    else:
        x_axis = pnat

    # Sample 3D lattice (11x11x11 = 1331) + extra neutral/skin anchor samples
    if linear_domain:
        # Concentrate linear samples logarithmically in shadows/mids (0.005..0.95)
        g1d = np.geomspace(0.008, 0.96, 11)
        g1d[0] = 0.0
    else:
        g1d = np.linspace(0.02, 0.98, 11)
    rr, gg, bb = np.meshgrid(g1d, g1d, g1d, indexing="ij")
    pts = np.stack([rr.ravel(), gg.ravel(), bb.ravel()], axis=-1)

    # Extra weights: neutral axis + skin-tone region
    gray_vals = np.geomspace(0.01, 0.95, 25) if linear_domain else np.linspace(0.05, 0.95, 25)
    gray_axis = np.repeat(gray_vals[:, None], 3, axis=1)
    skin_pts = np.array([
        [0.45, 0.34, 0.27], [0.55, 0.42, 0.34], [0.65, 0.50, 0.41], [0.35, 0.26, 0.20],
        [0.72, 0.58, 0.48], [0.48, 0.35, 0.26], [0.60, 0.45, 0.36],
    ], dtype=np.float64)
    if linear_domain:
        # Approximate linear equivalents of mid-tone skin patches
        skin_pts = skin_pts ** 2.2
    skin_pts = np.repeat(skin_pts, 4, axis=0)
    all_pts = np.vstack([pts, gray_axis, skin_pts])

    is_gray = np.zeros(len(all_pts), dtype=bool)
    is_gray[len(pts) : len(pts) + len(gray_axis)] = True
    is_skin = np.zeros(len(all_pts), dtype=bool)
    is_skin[len(pts) + len(gray_axis) :] = True

    weights = np.ones(len(all_pts), dtype=np.float64)
    weights[is_gray] = 4.0
    weights[is_skin] = 3.0

    # Target RGB from target_rgb_fn
    if linear_domain:
        # Map normalized linear axis -> camera native OETF curve -> .cube
        x_encoded = np.stack([np.interp(all_pts[..., c], x_axis, pnat) for c in range(3)], axis=-1)
        tgt_rgb = target_rgb_fn(x_encoded)
    else:
        tgt_rgb = target_rgb_fn(all_pts)
    tgt_lab = srgb_to_oklab(tgt_rgb)

    # Initial 1D gamma
    if gamma_override is not None:
        gamma96 = gamma_override.astype(np.float64).copy()
    else:
        in_curve = pnat if not linear_domain else np.interp(x_axis, x_axis, pnat)
        gray_in = np.repeat(in_curve[:, None], 3, axis=1)
        g_out = target_rgb_fn(gray_in)
        luma = 0.299 * g_out[:, 0] + 0.587 * g_out[:, 1] + 0.114 * g_out[:, 2]
        gamma96 = np.maximum.accumulate(np.round(np.clip(luma, 0.0, 1.0) * 1023.0))

    mat = base_mat.copy()
    grid_s7 = np.zeros((5, 9, 9, 3), dtype=np.float64)

    def forward_sim(x_rgb: np.ndarray, m: np.ndarray, gam: np.ndarray, gr: np.ndarray) -> np.ndarray:
        xm = np.clip(x_rgb @ m.T, 0.0, 1.0)
        g_norm = gam / 1023.0
        xg = np.stack([np.interp(xm[..., c], x_axis, g_norm) for c in range(3)], axis=-1)
        yi, cbi, cri = rgb_to_ycbcr_grid_coords(xg)
        iy = np.minimum(np.floor(yi).astype(np.int32), 3)
        icb = np.minimum(np.floor(cbi).astype(np.int32), 7)
        icr = np.minimum(np.floor(cri).astype(np.int32), 7)
        fy, fcb, fcr = (yi - iy)[..., None], (cbi - icb)[..., None], (cri - icr)[..., None]
        d = (
            gr[iy, icb, icr] * (1 - fy) * (1 - fcb) * (1 - fcr)
            + gr[iy + 1, icb, icr] * fy * (1 - fcb) * (1 - fcr)
            + gr[iy, icb + 1, icr] * (1 - fy) * fcb * (1 - fcr)
            + gr[iy + 1, icb + 1, icr] * fy * fcb * (1 - fcr)
            + gr[iy, icb, icr + 1] * (1 - fy) * (1 - fcb) * fcr
            + gr[iy + 1, icb, icr + 1] * fy * (1 - fcb) * fcr
            + gr[iy, icb + 1, icr + 1] * (1 - fy) * fcb * fcr
            + gr[iy + 1, icb + 1, icr + 1] * fy * fcb * fcr
        ) / 256.0
        return np.clip(xg + d, 0.0, 1.0)

    # Stage A: when fitting an arbitrary .cube without a locked gamma_override,
    # jointly refine the 3x3 linear matrix via weighted least squares in inverse-gamma space.
    if gamma_override is None and not rel_mat:
        g_norm = gamma96 / 1023.0
        # Invert 1D gamma back to linear pre-gamma target coordinates (preserving relative chroma)
        inv_tgt = np.stack([np.interp(tgt_rgb[..., c], g_norm, x_axis) for c in range(3)], axis=-1)
        # Solve weighted M * x_rgb^T ~= inv_tgt^T with slight ridge toward base_mat
        sw = np.sqrt(weights)[:, None]
        X = all_pts * sw
        lam = 2.0
        XtX = X.T @ X + lam * np.eye(3)
        for ch in range(3):
            rhs = X.T @ (inv_tgt[:, ch] * weights ** 0.5) + lam * base_mat[ch]
            mat[ch] = np.linalg.solve(XtX, rhs)

    # Stage B: Alternating weighted least squares on 405-node 3D Grid + Laplacian smoothness
    for _ in range(iters):
        pred = forward_sim(all_pts, mat, gamma96, grid_s7)
        res_rgb = tgt_rgb - pred
        g_norm = gamma96 / 1023.0
        xm = np.clip(all_pts @ mat.T, 0.0, 1.0)
        xg = np.stack([np.interp(xm[..., c], x_axis, g_norm) for c in range(3)], axis=-1)
        yi, cbi, cri = rgb_to_ycbcr_grid_coords(xg)
        iy = np.minimum(np.floor(yi).astype(np.int32), 3)
        icb = np.minimum(np.floor(cbi).astype(np.int32), 7)
        icr = np.minimum(np.floor(cri).astype(np.int32), 7)
        fy, fcb, fcr = yi - iy, cbi - icb, cri - icr

        num = np.zeros_like(grid_s7)
        den = np.zeros((5, 9, 9, 1), dtype=np.float64) + 0.25
        for dy in (0, 1):
            wy = fy if dy else (1.0 - fy)
            for dcb in (0, 1):
                wcb = fcb if dcb else (1.0 - fcb)
                for dcr in (0, 1):
                    wcr = fcr if dcr else (1.0 - fcr)
                    w = weights * wy * wcb * wcr
                    np.add.at(num, (iy + dy, icb + dcb, icr + dcr), res_rgb * w[:, None])
                    np.add.at(den, (iy + dy, icb + dcb, icr + dcr), w[:, None])

        step_s7 = (num / den) * 256.0
        grid_s7 = np.clip(grid_s7 + 0.65 * step_s7, -64.0, 63.0)

        lap = np.zeros_like(grid_s7)
        lap[1:-1, :, :] += 0.5 * (grid_s7[:-2, :, :] + grid_s7[2:, :, :] - 2 * grid_s7[1:-1, :, :])
        lap[:, 1:-1, :] += 0.5 * (grid_s7[:, :-2, :] + grid_s7[:, 2:, :] - 2 * grid_s7[:, 1:-1, :])
        lap[:, :, 1:-1] += 0.5 * (grid_s7[:, :, :-2] + grid_s7[:, :, 2:] - 2 * grid_s7[:, :, 1:-1])
        grid_s7 = np.clip(grid_s7 + 0.18 * lap, -64.0, 63.0)

    # Quantize hardware fields
    mat_q10 = np.round(mat * 1024.0).astype(np.int32)
    for r in range(3):
        s = int(np.sum(mat_q10[r]))
        if s != 1024:
            mat_q10[r, r] += (1024 - s)
    mat_q10 = np.clip(mat_q10, -4096, 4096)

    gamma_q10 = np.maximum.accumulate(np.clip(np.round(gamma96).astype(np.int32), 0, 1023))
    grid_q7 = np.clip(np.round(grid_s7).astype(np.int32), -64, 63)

    # Evaluate final quantized perceptual metrics (OKLab ΔE * 100 approx CIE scale)
    pred_final = forward_sim(all_pts, mat_q10 / 1024.0, gamma_q10.astype(np.float64), grid_q7.astype(np.float64))
    pred_lab = srgb_to_oklab(pred_final)
    de = np.linalg.norm(pred_lab - tgt_lab, axis=-1) * 100.0
    metrics = {
        "mean_de": float(np.mean(de)),
        "p95_de": float(np.percentile(de, 95)),
        "skin_de": float(np.mean(de[is_skin])),
        "gray_de": float(np.mean(de[is_gray])),
    }
    coef = np.array([0, 0, 0, 0, 128, 128, 128, 128], dtype=np.int32)
    return mat_q10.ravel(), coef, gamma_q10, grid_q7, metrics


def pack_grid_1620(grid_q7: np.ndarray) -> list[int]:
    flat = grid_q7.reshape(405, 3)
    words: list[int] = []
    for a, b, c in flat:
        w = ((int(a) & 0x7F) << 16) | ((int(b) & 0x7F) << 8) | (int(c) & 0x7F)
        words.append(w)
    return words


def encode_fixed_utf8(s: str, cap: int) -> bytes:
    raw = s.encode("utf-8")
    if len(raw) >= cap:
        raw = raw[: cap - 1]
        while True:
            try:
                raw.decode("utf-8")
                break
            except UnicodeDecodeError:
                raw = raw[:-1]
    if not raw:
        raw = b"LUT"
    return raw + b"\x00" * (cap - len(raw))


def serialize_zplook(entries: list[dict]) -> bytes:
    assert 1 <= len(entries) <= 64
    chunks = [struct.pack("<8sIIII", ZPL_MAGIC, 1, len(entries), ZPL_ENTRY, 0)]
    for ent in entries:
        id_b = encode_fixed_utf8(ent["id"], 32)
        name_b = encode_fixed_utf8(ent["name"], 64)
        mask = int(ent["mask"]) & 15
        flags = int(ent["flags"])
        mat = [int(x) for x in ent["matrix"]]
        coef = [int(x) for x in ent["coef"]]
        grid = [int(x) & 0x007F7F7F for x in ent["grid1620"]]
        gamma16 = [(int(y) << 6) for y in ent["gamma96"]]
        assert len(mat) == 9 and len(coef) == 8 and len(grid) == 405 and len(gamma16) == 96

        body = bytearray()
        body += id_b
        body += name_b
        body += b"\x00" * 16
        body += struct.pack("<II", mask, flags)
        body += struct.pack("<9h", *mat)
        body += b"\x00" * 18  # 120 + 18 + 18 = 156 (matches a7r3_lut.c coef offset 156!)
        body += struct.pack("<8h", *coef)
        body += b"\x00" * 20  # 156 + 16 + 20 = 192 (matches grid offset 192!)
        body += struct.pack("<405I", *grid)  # 192 + 1620 = 1812
        body += b"\x00" * 384  # 1812 + 384 = 2196 (matches gamma96 offset 2196!)
        body += struct.pack("<96I", *gamma16)  # 2196 + 384 = 2580
        body += b"\x00" * 20  # 2580 + 20 = 2600
        assert len(body) == ZPL_ENTRY - 4
        crc = zlib.crc32(body) & 0xFFFFFFFF
        chunks.append(bytes(body) + struct.pack("<I", crc))

    payload = b"".join(chunks)
    total_crc = zlib.crc32(payload) & 0xFFFFFFFF
    return payload + struct.pack("<I", total_crc)


def make_builtin_log_looks() -> list[dict]:
    """Synthesize 7 ready-to-shoot S-Log3 / S-Log2 / HLG -> Rec.709 / Film in-camera looks."""
    specs = [
        ("slog3-709",  "SL3-Rec709 标准",  "slog3", "rec709",   M_ITU709, (1.00, 1.00, 1.00), 0.0),
        ("slog3-cine", "SL3-Cine709 电影", "slog3", "cine709",  M_CINE * 0.5 + M_STD * 0.5, (1.02, 1.00, 0.97), 0.0),
        ("slog3-film", "SL3-WarmFilm 胶片","slog3", "warm_film",
         np.array([[1160, -160, 24], [-25, 1105, -56], [40, -175, 1159]], dtype=np.float64) / 1024.0,
         (1.04, 1.01, 0.94), 0.02),
        ("slog2-709",  "SL2-Rec709 标准",  "slog2", "rec709",   M_ITU709, (1.00, 1.00, 1.00), 0.0),
        ("slog2-cine", "SL2-Cine709 电影", "slog2", "cine709",  M_STD,    (1.02, 1.00, 0.97), 0.0),
        ("hlg-709",    "HLG-Rec709 标准",  "hlg",   "rec709",   M_STD,    (1.00, 1.00, 1.00), 0.0),
        ("hlg-film",   "HLG-Film709 柔和", "hlg",   "cine709",  M_CINE * 0.4 + M_STD * 0.6, (1.03, 1.00, 0.96), 0.015),
    ]

    entries: list[dict] = []
    for lid, name, src, tone_style, base_mat, rgb_bias, teal_shadow in specs:
        gam96 = build_tone_curve_96(LOG_LINEAR_R, tone_style)
        pnat = pnat_curve_96(src) / 1023.0

        def target_fn(x_rgb: np.ndarray, pnat=pnat, gam96=gam96, base_mat=base_mat, rgb_bias=rgb_bias, teal_shadow=teal_shadow) -> np.ndarray:
            xm = np.clip(x_rgb @ base_mat.T, 0.0, 1.0)
            g_norm = gam96 / 1023.0
            out = np.stack([np.interp(xm[..., c], pnat, g_norm) for c in range(3)], axis=-1)
            # Subtle film split-tone & highlight tint if requested
            luma = 0.299 * out[..., 0] + 0.587 * out[..., 1] + 0.114 * out[..., 2]
            hi_w = np.clip((luma - 0.45) / 0.55, 0.0, 1.0)[..., None]
            sh_w = np.clip((0.40 - luma) / 0.40, 0.0, 1.0)[..., None]
            bias_vec = np.array(rgb_bias, dtype=np.float64)[None, :] - 1.0
            out = out + hi_w * bias_vec * 0.25 + sh_w * np.array([-teal_shadow, 0.0, teal_shadow])[None, :]
            return np.clip(out, 0.0, 1.0)

        mat_q10, coef, gam_q10, grid_q7, metrics = fit_cube_oklab_joint(
            source=src,
            target_rgb_fn=target_fn,
            base_mat=base_mat,
            rel_mat=False,
            gamma_override=gam96,
            iters=4,
        )
        has_grid = int(np.any(grid_q7 != 0))
        mask = 0x7 | (0x8 if has_grid else 0x0)
        flags = (TARGET_IDS[src] << TARGET_SHIFT)  # absolute Rec.709 base matrix (no MATRIX_MUL)
        entries.append({
            "id": lid,
            "name": name,
            "mask": mask,
            "flags": flags,
            "matrix": mat_q10,
            "coef": coef,
            "gamma96": gam_q10,
            "grid1620": pack_grid_1620(grid_q7),
            "metrics": metrics,
        })
    return entries


def detect_source_from_path(cube_path: Path, root_dir: Path | None) -> str:
    """Detect source color space from subfolder name (std/slog2/slog3/hlg) or filename."""
    if root_dir is not None:
        try:
            rel_parts = cube_path.relative_to(root_dir).parent.parts
            for part in rel_parts:
                low = part.strip().lower()
                if low in TARGET_IDS:
                    return low
        except ValueError:
            pass

    stem = cube_path.stem.lower()
    if re.search(r"s[-_]?log[-_]?3", stem) or re.search(r"(?:^|[^a-z0-9])sl3(?:$|[^a-z0-9])", stem):
        return "slog3"
    if re.search(r"s[-_]?log[-_]?2", stem) or re.search(r"(?:^|[^a-z0-9])sl2(?:$|[^a-z0-9])", stem):
        return "slog2"
    if re.search(r"(?:^|[^a-z0-9])hlg(?:$|[^a-z0-9])", stem) or "hlg" in stem:
        return "hlg"
    return "std"


def make_look_id_and_name(cube_path: Path, used_ids: set[str], index: int) -> tuple[str, str]:
    clean_name = "".join(ch for ch in cube_path.stem.strip() if ord(ch) >= 0x20)
    if not clean_name:
        clean_name = f"LUT-{index:02d}"

    slug = re.sub(r"[^a-z0-9]+", "-", cube_path.stem.lower()).strip("-")
    if not slug:
        slug = f"cube-{index:02d}"
    base_id = slug[:27].rstrip("-") or f"cube-{index:02d}"
    cand = base_id
    suffix = 2
    while cand in used_ids:
        cand = f"{base_id[:26]}-{suffix}"
        suffix += 1
    used_ids.add(cand)
    return cand, clean_name


def collect_cubes_in_dir(root: Path) -> list[Path]:
    cubes = [
        p for p in root.rglob("*")
        if p.is_file() and p.suffix.lower() == ".cube" and not p.name.startswith(".")
    ]
    cubes.sort(key=lambda p: p.relative_to(root).as_posix().lower())
    return cubes


def convert_single_cube(
    cube_path: Path,
    source: str,
    look_id: str,
    look_name: str,
    rel_matrix: bool,
    iters: int,
) -> dict:
    cube = parse_cube(cube_path)
    use_rel_mat = bool(rel_matrix and source == "std")
    base_mat = np.eye(3) if use_rel_mat else (M_STD if source == "std" else M_ITU709)
    target_fn = lambda pts, c=cube: eval_cube_trilinear(c, pts)
    mat_q10, coef, gam_q10, grid_q7, metrics = fit_cube_oklab_joint(
        source=source,
        target_rgb_fn=target_fn,
        base_mat=base_mat,
        rel_mat=use_rel_mat,
        gamma_override=None,
        linear_domain=(not use_rel_mat),
        iters=iters,
    )
    has_grid = int(np.any(grid_q7 != 0))
    flags = (FLAG_MATRIX_MUL if use_rel_mat else 0) | (TARGET_IDS[source] << TARGET_SHIFT)
    return {
        "id": look_id,
        "name": look_name,
        "source": source,
        "mask": 0x7 | (0x8 if has_grid else 0x0),
        "flags": flags,
        "matrix": mat_q10,
        "coef": coef,
        "gamma96": gam_q10,
        "grid1620": pack_grid_1620(grid_q7),
        "metrics": metrics,
    }


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Batch-convert .cube LUTs in lut_cubes/ (or a single .cube) into A7R3 ZPLOOK01 pack."
    )
    ap.add_argument(
        "input_path",
        nargs="?",
        type=Path,
        default=None,
        help="Optional .cube file or folder (defaults to lut_cubes/ when omitted)",
    )
    ap.add_argument("--builtin-log-pack", action="store_true", help="Generate prebuilt S-Log3/S-Log2/HLG -> Rec.709 pack")
    ap.add_argument("--dir", dest="cube_dir", type=Path, default=None, help="Directory of .cube files to pack")
    ap.add_argument("--cube", type=Path, default=None, help="Single input .cube 3D LUT file")
    ap.add_argument(
        "--source",
        choices=("auto", *TARGET_IDS.keys()),
        default="auto",
        help="Source PP/CS space (default: auto from subfolder/filename)",
    )
    ap.add_argument("--id", default=None, help="Look ID override in single-cube mode (<=31 UTF-8 bytes)")
    ap.add_argument("--name", default=None, help="Display name override in single-cube mode (<=63 UTF-8 bytes)")
    ap.add_argument("--rel-matrix", action="store_true", help="Store MATRIX_MUL relative matrix (std only)")
    ap.add_argument("--iters", type=int, default=6, help="OKLab optimizer iterations (default: 6)")
    ap.add_argument(
        "-o",
        "--out",
        type=Path,
        default=None,
        help=f"Output .zplook path (default: {DEFAULT_OUT_PATH})",
    )
    ap.add_argument("--no-sync-sd", action="store_true", help="Do not auto-copy default output to sd_card/LUT/")
    args = ap.parse_args()

    out_was_default = args.out is None
    if args.builtin_log_pack:
        out_path = args.out if args.out is not None else DEFAULT_BUILTIN_OUT
        entries = make_builtin_log_looks()
    else:
        out_path = args.out if args.out is not None else DEFAULT_OUT_PATH
        single_cube: Path | None = args.cube
        batch_dir: Path | None = args.cube_dir
        using_default_dir = False

        if single_cube is None and batch_dir is None:
            if args.input_path is not None:
                if args.input_path.is_dir():
                    batch_dir = args.input_path
                elif args.input_path.is_file():
                    single_cube = args.input_path
                else:
                    print(f"[!] 找不到路径: {args.input_path}", file=sys.stderr)
                    return 1
            else:
                batch_dir = DEFAULT_CUBE_DIR
                using_default_dir = True
                batch_dir.mkdir(parents=True, exist_ok=True)

        if single_cube is not None:
            if not single_cube.is_file():
                print(f"[!] 找不到 .cube 文件: {single_cube}", file=sys.stderr)
                return 1
            used_ids: set[str] = set()
            auto_id, auto_name = make_look_id_and_name(single_cube, used_ids, 1)
            src = detect_source_from_path(single_cube, None) if args.source == "auto" else args.source
            entries = [
                convert_single_cube(
                    cube_path=single_cube,
                    source=src,
                    look_id=args.id or auto_id,
                    look_name=args.name or auto_name,
                    rel_matrix=args.rel_matrix,
                    iters=args.iters,
                )
            ]
        else:
            assert batch_dir is not None
            if not batch_dir.is_dir():
                print(f"[!] 目录不存在: {batch_dir}", file=sys.stderr)
                return 1
            cubes = collect_cubes_in_dir(batch_dir)
            if not cubes:
                print(f"[!] 在 {batch_dir} 中未找到任何 .cube 文件。")
                if using_default_dir:
                    print(
                        "    请先把 .cube LUT 文件放入 lut_cubes/ 目录（可选按 std/、slog2/、slog3/、hlg/ 建子目录），\n"
                        "    然后重新双击 打包自定义LUT.bat 或运行: python tools/cube_to_zplook.py"
                    )
                return 1
            if len(cubes) > MAX_PACK_LOOKS:
                print(f"[!] 找到 {len(cubes)} 个 .cube 文件，ZPLOOK01 单包最多 {MAX_PACK_LOOKS} 个，将仅打包前 {MAX_PACK_LOOKS} 个。")
                cubes = cubes[:MAX_PACK_LOOKS]

            print(f"[*] 扫描到 {len(cubes)} 个 .cube 文件，开始 OKLab 联合拟合...")
            entries = []
            used_ids = set()
            for idx, cp in enumerate(cubes, start=1):
                src = detect_source_from_path(cp, batch_dir) if args.source == "auto" else args.source
                lid, lname = make_look_id_and_name(cp, used_ids, idx)
                ent = convert_single_cube(
                    cube_path=cp,
                    source=src,
                    look_id=lid,
                    look_name=lname,
                    rel_matrix=args.rel_matrix,
                    iters=args.iters,
                )
                m = ent["metrics"]
                rel_p = cp.relative_to(batch_dir)
                print(
                    f"  [{idx:2d}/{len(cubes):2d}] {str(rel_p):32s} [{src:5s}] -> "
                    f"dE={m['mean_de']:.2f} skin={m['skin_de']:.2f}"
                )
                entries.append(ent)

    blob = serialize_zplook(entries)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(blob)
    print(f"[+] Wrote {out_path} ({len(blob)} B, {len(entries)} looks):")
    for e in entries:
        m = e["metrics"]
        print(
            f"  - {e['id']:16s} | {e['name']:24s} | flags=0x{e['flags']:03x} "
            f"| OKLab mean_dE={m['mean_de']:.2f} p95={m['p95_de']:.2f} "
            f"skin={m['skin_de']:.2f} gray={m['gray_de']:.2f}"
        )

    if not args.builtin_log_pack and out_was_default and not args.no_sync_sd and DEFAULT_SD_LUT_DIR.is_dir():
        sd_dst = DEFAULT_SD_LUT_DIR / out_path.name
        shutil.copy2(out_path, sd_dst)
        print(f"[+] Synced to SD card pack: {sd_dst}")
        print("    接下来: 把 sd_card/LUT/custom-cubes.zplook (或整份 sd_card/) 拷到 SD 卡 /LUT/，"
              "在相机 Tab 7 第 2 页点「刷新SD卡LUT包」即可。")
    elif not args.builtin_log_pack:
        print(f"    接下来: 把 {out_path} 复制到相机 SD 卡根目录 /LUT/，在菜单第 2 页点「刷新SD卡LUT包」。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
