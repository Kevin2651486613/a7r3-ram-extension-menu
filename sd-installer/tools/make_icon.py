#!/usr/bin/env python3
"""Render assets/logo.svg into PNG and a multi-resolution Windows .ico."""
from __future__ import annotations

import struct
import sys
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP_DIR))

from PySide6.QtCore import QBuffer, QByteArray, QIODevice, Qt  # noqa: E402
from PySide6.QtGui import QGuiApplication, QImage, QPainter  # noqa: E402
from PySide6.QtSvg import QSvgRenderer  # noqa: E402


def render_png(renderer: QSvgRenderer, size: int) -> bytes:
    image = QImage(size, size, QImage.Format.Format_ARGB32)
    image.fill(Qt.GlobalColor.transparent)
    painter = QPainter(image)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
    painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform, True)
    renderer.render(painter)
    painter.end()
    payload = QByteArray()
    buf = QBuffer(payload)
    buf.open(QIODevice.OpenModeFlag.WriteOnly)
    if not image.save(buf, "PNG"):
        raise RuntimeError(f"could not encode PNG at {size}px")
    buf.close()
    return bytes(payload)


def main() -> int:
    app = QGuiApplication.instance() or QGuiApplication(sys.argv[:1])
    assets = APP_DIR / "assets"
    renderer = QSvgRenderer(str(assets / "logo.svg"))
    if not renderer.isValid():
        raise SystemExit("logo.svg is not valid")
    sizes = [16, 24, 32, 48, 64, 128, 256]
    images = [(s, render_png(renderer, s)) for s in sizes]
    (assets / "logo_256.png").write_bytes(images[-1][1])
    (assets / "logo_64.png").write_bytes(dict(images)[64])

    # ICO with PNG-compressed entries (supported on Windows Vista+).
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = bytearray()
    body = bytearray()
    for size, data in images:
        encoded = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", encoded, encoded, 0, 0, 1, 32, len(data), offset)
        body += data
        offset += len(data)
    (assets / "app.ico").write_bytes(header + bytes(entries) + bytes(body))
    print(f"[ok] wrote app.ico ({len(sizes)} sizes) and logo PNGs")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
