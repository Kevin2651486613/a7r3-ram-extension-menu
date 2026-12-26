#!/usr/bin/env python3
"""Sony ILCE-7RM3 42MP ARW2 cRAW (8000x5320) decoder and .ARW / .DNG / preview PNG exporter."""
from pathlib import Path
import struct

import numpy as np
from PIL import Image

DEFAULT_WIDTH = 8000
DEFAULT_HEIGHT = 5320
DEFAULT_CROP_W = 7952
DEFAULT_CROP_H = 5304

# Calibrated CIE XYZ -> Camera RGB matrices for Sony ILCE-7RM3 (IMX251)
ILCE_7RM3_COLOR_MATRIX_1 = [
    (6640, 10000), (-1847, 10000), (-503, 10000),
    (-5238, 10000), (13010, 10000), (2474, 10000),
    (-993, 10000), (1673, 10000), (6527, 10000),
]
ILCE_7RM3_COLOR_MATRIX_2 = [
    (5991, 10000), (-1456, 10000), (-455, 10000),
    (-4764, 10000), (12485, 10000), (2533, 10000),
    (-707, 10000), (1405, 10000), (6701, 10000),
]

DEFAULT_Y_KNOTS = (8000, 10400, 12900, 14100)
DEFAULT_BLACK_LEVEL = (512, 512, 512, 512)
DEFAULT_WHITE_LEVEL = 16383
DEFAULT_WB_RGGB = (2500, 1024, 1024, 1660)


def build_sony_11_to_14bit_lut(y_knots=DEFAULT_Y_KNOTS) -> np.ndarray:
    """Exact 2048-entry Sony ARW2 11-bit -> 14-bit inverse companding LUT."""
    sony_curve = [0] + [(int(k) >> 2) & 0xFFF for k in y_knots] + [4095]
    curve4096 = [0] * 4096
    for i in range(5):
        step = 1 << i
        for j in range(sony_curve[i] + 1, sony_curve[i + 1] + 1):
            curve4096[j] = curve4096[j - 1] + step
    return np.array([min(16383, curve4096[v11 << 1]) for v11 in range(2048)], dtype=np.uint16)


def decode_arw2(raw_bytes: bytes, width: int = DEFAULT_WIDTH, height: int | None = None):
    """Vectorized Sony ARW2 16-byte / 16-px Even/Odd decoder.

    Returns (bayer_u16_14bit, stats_dict).
    """
    if height is None:
        height = len(raw_bytes) // width
    expected = width * height
    if len(raw_bytes) < expected:
        raise ValueError(f"Short ARW2 payload: {len(raw_bytes)} < {expected}")
    if width % 32 != 0:
        raise ValueError(f"Width {width} must be a multiple of 32")

    n_blocks = width // 16
    arr = np.frombuffer(raw_bytes[:expected], dtype=np.uint8).reshape(height, n_blocks, 16)
    lo = np.ascontiguousarray(arr[..., :8]).view(np.uint64).reshape(height, n_blocks)
    hi = np.ascontiguousarray(arr[..., 8:]).view(np.uint64).reshape(height, n_blocks)

    pmax = (lo & 0x7FF).astype(np.int32)
    pmin = ((lo >> 11) & 0x7FF).astype(np.int32)
    imax = ((lo >> 22) & 0xF).astype(np.int32)
    imin = ((lo >> 26) & 0xF).astype(np.int32)
    diff = pmax - pmin
    bad_diff = int((diff < 0).sum())
    bad_idx = int((imax == imin).sum())

    diff_c = np.maximum(diff, 0)
    sh = np.zeros_like(diff_c)
    for s in range(1, 5):
        sh = np.where((diff_c >> (s - 1)) > 0x7F, s, sh)

    deltas = np.empty((height, n_blocks, 14), dtype=np.int32)
    for i in range(14):
        b0 = 30 + i * 7
        if b0 + 7 <= 64:
            deltas[..., i] = ((lo >> b0) & 0x7F).astype(np.int32)
        elif b0 >= 64:
            deltas[..., i] = ((hi >> (b0 - 64)) & 0x7F).astype(np.int32)
        else:
            lb = 64 - b0
            deltas[..., i] = ((lo >> b0) | ((hi & ((1 << (7 - lb)) - 1)) << lb)).astype(np.int32)

    out_blk = np.empty((height, n_blocks, 16), dtype=np.int32)
    ri = np.arange(height)[:, None]
    ci = np.arange(n_blocks)[None, :]
    ptr = np.zeros((height, n_blocks), dtype=np.int32)
    for k in range(16):
        is_max = (k == imax)
        is_min = (k == imin)
        is_d = ~(is_max | is_min)
        dv = deltas[ri, ci, np.minimum(ptr, 13)]
        val = np.minimum(2047, pmin + (dv << sh))
        val = np.where(is_min, pmin, val)
        val = np.where(is_max, pmax, val)
        out_blk[..., k] = val
        ptr += is_d.astype(np.int32)

    g = n_blocks // 2
    bayer11 = np.empty((height, g, 32), dtype=np.int32)
    bayer11[..., 0::2] = out_blk[:, 0::2, :]
    bayer11[..., 1::2] = out_blk[:, 1::2, :]
    bayer11 = bayer11.reshape(height, width)

    lut = build_sony_11_to_14bit_lut()
    bayer14 = lut[np.clip(bayer11, 0, 2047)]
    stats = {
        "blocks": height * n_blocks,
        "bad_diff": bad_diff,
        "bad_idx": bad_idx,
        "pmin_med": float(np.median(pmin)),
        "pmax_med": float(np.median(pmax)),
    }
    return bayer14, stats


def _serialize_ifd(entries: list[tuple[int, int, int, bytes]], ifd_off: int, extra: bytearray, next_ifd_off: int = 0) -> bytes:
    """Serialize one little-endian TIFF IFD with sorted tags; appends out-of-line payloads into `extra`."""
    entries = sorted(entries, key=lambda x: x[0])
    extra_base = ifd_off + 2 + len(entries) * 12 + 4
    buf = bytearray(struct.pack("<H", len(entries)))
    for tag, typ, count, payload in entries:
        if len(payload) <= 4:
            buf += struct.pack("<HHI4s", tag, typ, count, payload.ljust(4, b"\x00"))
        else:
            if len(extra) & 1:
                extra += b"\x00"
            val_off = extra_base + len(extra)
            extra += payload
            buf += struct.pack("<HHII", tag, typ, count, val_off)
    buf += struct.pack("<I", next_ifd_off)
    return bytes(buf)


def build_dng_header(
    width: int = DEFAULT_WIDTH,
    height: int = DEFAULT_HEIGHT,
    wb_rggb=DEFAULT_WB_RGGB,
    black_level=DEFAULT_BLACK_LEVEL,
    white_level: int = DEFAULT_WHITE_LEVEL,
) -> bytes:
    """Construct a 4096-byte aligned DNG 1.4 header for 16-bit uncompressed Bayer RGGB."""
    pixel_offset = 4096
    strip_bytes = width * height * 2

    r_gain, g_gain, _, b_gain = wb_rggb
    as_shot_neutral = [
        (g_gain, max(1, r_gain)),
        (1024, 1024),
        (g_gain, max(1, b_gain)),
    ]

    crop_x = 0
    crop_y = 0
    crop_w = DEFAULT_CROP_W if width >= DEFAULT_CROP_W else width
    crop_h = DEFAULT_CROP_H if height >= DEFAULT_CROP_H else height

    entries = [
        (0x00FE, 4, 1, struct.pack("<I", 0)),
        (0x0100, 4, 1, struct.pack("<I", width)),
        (0x0101, 4, 1, struct.pack("<I", height)),
        (0x0102, 3, 1, struct.pack("<H", 16)),
        (0x0103, 3, 1, struct.pack("<H", 1)),
        (0x0106, 3, 1, struct.pack("<H", 32803)),
        (0x010F, 2, 5, b"SONY\x00"),
        (0x0110, 2, 10, b"ILCE-7RM3\x00"),
        (0x0111, 4, 1, struct.pack("<I", pixel_offset)),
        (0x0112, 3, 1, struct.pack("<H", 1)),
        (0x0115, 3, 1, struct.pack("<H", 1)),
        (0x0116, 4, 1, struct.pack("<I", height)),
        (0x0117, 4, 1, struct.pack("<I", strip_bytes)),
        (0x011C, 3, 1, struct.pack("<H", 1)),
        (0x0131, 2, 19, b"a7r3_ptp_raw_dng\x00\x00\x00"[:19]),
        (0x828D, 3, 2, struct.pack("<2H", 2, 2)),
        (0x828E, 1, 4, bytes([0, 1, 1, 2])),
        (0xC612, 1, 4, bytes([1, 4, 0, 0])),
        (0xC613, 1, 4, bytes([1, 1, 0, 0])),
        (0xC614, 2, 15, b"Sony ILCE-7RM3\x00"),
        (0xC616, 1, 4, bytes([0, 1, 1, 2])),
        (0xC617, 3, 1, struct.pack("<H", 1)),
        (0xC619, 3, 2, struct.pack("<2H", 2, 2)),
        (0xC61A, 3, 4, struct.pack("<4H", *black_level)),
        (0xC61D, 4, 1, struct.pack("<I", white_level)),
        (0xC61F, 4, 2, struct.pack("<2I", crop_x, crop_y)),
        (0xC620, 4, 2, struct.pack("<2I", crop_w, crop_h)),
        (0xC621, 10, 9, b"".join(struct.pack("<ii", n, d) for n, d in ILCE_7RM3_COLOR_MATRIX_1)),
        (0xC622, 10, 9, b"".join(struct.pack("<ii", n, d) for n, d in ILCE_7RM3_COLOR_MATRIX_2)),
        (0xC628, 5, 3, b"".join(struct.pack("<II", n, d) for n, d in as_shot_neutral)),
        (0xC62A, 10, 1, struct.pack("<ii", 0, 100)),
        (0xC65A, 3, 1, struct.pack("<H", 17)),
        (0xC65B, 3, 1, struct.pack("<H", 21)),
    ]

    ifd_off = 8
    extra = bytearray()
    ifd_bytes = _serialize_ifd(entries, ifd_off, extra, 0)
    header = bytearray(b"II\x2a\x00" + struct.pack("<I", ifd_off)) + ifd_bytes + extra
    if len(header) > pixel_offset:
        raise ValueError(f"DNG header overflow: {len(header)} > {pixel_offset}")
    header += b"\x00" * (pixel_offset - len(header))
    return bytes(header)


def build_arw_header(
    raw_len: int,
    width: int = DEFAULT_WIDTH,
    height: int = DEFAULT_HEIGHT,
    y_knots=DEFAULT_Y_KNOTS,
    black_level=DEFAULT_BLACK_LEVEL,
    white_level: int = DEFAULT_WHITE_LEVEL,
    wb_rggb=DEFAULT_WB_RGGB,
) -> bytes:
    """Construct a 4096-byte aligned Sony ARW2 (Compression=32767) TIFF-EP container header."""
    pixel_offset = 4096
    crop_w = DEFAULT_CROP_W if width >= DEFAULT_CROP_W else width
    crop_h = DEFAULT_CROP_H if height >= DEFAULT_CROP_H else height

    # Layout:
    #   [0..8)       TIFF header ("II", 42, ifd0_off=8)
    #   [8..~120)    IFD0 (Make, Model, Orientation, SubIFDs, Software, ExifIFD)
    #   [256..~560)  SubIFD (RAW image, Compression=32767, Sony tags 0x7010/0x7310/0x7313)
    #   [1024..~1100) ExifIFD (ColorSpace, ExifVersion)
    sub_off = 256
    exif_off = 1024

    ifd0_entries = [
        (0x010F, 2, 5, b"SONY\x00"),
        (0x0110, 2, 10, b"ILCE-7RM3\x00"),
        (0x0112, 3, 1, struct.pack("<H", 1)),
        (0x0131, 2, 15, b"ILCE-7RM3 v3.10\x00"[:15]),
        (0x014A, 4, 1, struct.pack("<I", sub_off)),
        (0x8769, 4, 1, struct.pack("<I", exif_off)),
    ]
    ifd0_extra = bytearray()
    ifd0_bytes = _serialize_ifd(ifd0_entries, 8, ifd0_extra, 0)

    sub_entries = [
        (0x00FE, 4, 1, struct.pack("<I", 0)),
        (0x0100, 4, 1, struct.pack("<I", width)),
        (0x0101, 4, 1, struct.pack("<I", height)),
        (0x0102, 3, 1, struct.pack("<H", 8)),
        (0x0103, 3, 1, struct.pack("<H", 32767)),  # Sony ARW2 compressed
        (0x0106, 3, 1, struct.pack("<H", 32803)),  # CFA
        (0x0111, 4, 1, struct.pack("<I", pixel_offset)),
        (0x0115, 3, 1, struct.pack("<H", 1)),
        (0x0116, 4, 1, struct.pack("<I", height)),
        (0x0117, 4, 1, struct.pack("<I", raw_len)),
        (0x011C, 3, 1, struct.pack("<H", 1)),
        (0x7010, 3, 4, struct.pack("<4H", *y_knots)),
        (0x7310, 3, 4, struct.pack("<4H", *black_level)),
        (0x7313, 8, 4, struct.pack("<4h", *wb_rggb)),
        (0x828D, 3, 2, struct.pack("<2H", 2, 2)),
        (0x828E, 1, 4, bytes([0, 1, 1, 2])),
        (0xC61D, 4, 1, struct.pack("<I", white_level)),
        (0xC61F, 4, 2, struct.pack("<2I", 0, 0)),
        (0xC620, 4, 2, struct.pack("<2I", crop_w, crop_h)),
    ]
    sub_extra = bytearray()
    sub_bytes = _serialize_ifd(sub_entries, sub_off, sub_extra, 0)

    exif_entries = [
        (0x9000, 7, 4, b"0231"),
        (0xA001, 3, 1, struct.pack("<H", 1)),
    ]
    exif_extra = bytearray()
    exif_bytes = _serialize_ifd(exif_entries, exif_off, exif_extra, 0)

    buf = bytearray(pixel_offset)
    buf[0:8] = b"II\x2a\x00" + struct.pack("<I", 8)
    buf[8:8 + len(ifd0_bytes)] = ifd0_bytes
    ifd0_xoff = 8 + len(ifd0_bytes)
    buf[ifd0_xoff:ifd0_xoff + len(ifd0_extra)] = ifd0_extra
    if ifd0_xoff + len(ifd0_extra) > sub_off:
        raise ValueError("ARW IFD0 overflow")

    buf[sub_off:sub_off + len(sub_bytes)] = sub_bytes
    sub_xoff = sub_off + len(sub_bytes)
    buf[sub_xoff:sub_xoff + len(sub_extra)] = sub_extra
    if sub_xoff + len(sub_extra) > exif_off:
        raise ValueError("ARW SubIFD overflow")

    buf[exif_off:exif_off + len(exif_bytes)] = exif_bytes
    exif_xoff = exif_off + len(exif_bytes)
    buf[exif_xoff:exif_xoff + len(exif_extra)] = exif_extra
    if exif_xoff + len(exif_extra) > pixel_offset:
        raise ValueError("ARW ExifIFD overflow")

    return bytes(buf)


def export_arw(raw_bytes: bytes, out_path: Path, width: int = DEFAULT_WIDTH, height: int | None = None) -> Path:
    if height is None:
        height = len(raw_bytes) // width
    expected = width * height
    payload = raw_bytes[:expected]
    hdr = build_arw_header(len(payload), width=width, height=height)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(hdr)
        f.write(payload)
    return out_path


def export_dng(raw_bytes: bytes, out_path: Path, width: int = DEFAULT_WIDTH, height: int | None = None):
    if height is None:
        height = len(raw_bytes) // width
    bayer14, stats = decode_arw2(raw_bytes, width=width, height=height)
    hdr = build_dng_header(width=width, height=height)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(hdr)
        f.write(np.ascontiguousarray(bayer14, dtype="<u2").tobytes())
    return out_path, stats, bayer14


def export_preview_png(bayer14: np.ndarray, out_path: Path, max_width: int = 1600) -> Path:
    h2 = (bayer14.shape[0] // 2) * 2
    w2 = (bayer14.shape[1] // 2) * 2
    lin = bayer14[:h2, :w2].astype(np.float32)
    p00, p01 = lin[0::2, 0::2], lin[0::2, 1::2]
    p10, p11 = lin[1::2, 0::2], lin[1::2, 1::2]
    rgb = np.stack([p00, 0.5 * (p01 + p10), p11], axis=-1)
    rgb = np.maximum(0.0, rgb - 512.0)
    g = rgb[..., 1]
    mask = (g > np.percentile(g, 35)) & (g < np.percentile(g, 98))
    if np.any(mask):
        wb = rgb[mask].mean(axis=0)
        rgb *= wb[1] / np.maximum(wb, 1e-3)
    hi = float(np.percentile(rgb, 99.6))
    rgb = np.clip(rgb / max(hi, 1.0), 0.0, 1.0)
    rgb = np.power(rgb, 1.0 / 2.2)
    u8 = (rgb * 255.0).astype(np.uint8)
    img = Image.fromarray(u8)
    if u8.shape[1] > max_width:
        th = max(1, int(u8.shape[0] * max_width / u8.shape[1]))
        img = img.resize((max_width, th), Image.Resampling.LANCZOS)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_path)
    return out_path
