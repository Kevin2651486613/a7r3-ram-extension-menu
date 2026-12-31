#!/usr/bin/env python3
"""Render confirmation dialogs for visual inspection (no camera hardware)."""
from __future__ import annotations

import os
import shutil
import sys
import time
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP_DIR))
CARD = APP_DIR / "build" / "dialog-card"
DATA = APP_DIR / "build" / "dialog-data"
SCREENS = APP_DIR / "build" / "screens"
for p in (CARD, DATA):
    if p.exists():
        shutil.rmtree(p)
CARD.mkdir(parents=True, exist_ok=True)
DATA.mkdir(parents=True, exist_ok=True)
SCREENS.mkdir(parents=True, exist_ok=True)
os.environ["A7R3_SD_TEST_MODE"] = "1"
os.environ["A7R3_SD_TEST_TARGET"] = str(CARD)
os.environ["A7R3_SD_DATA_DIR"] = str(DATA)

from PySide6.QtGui import QFont  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402

from app.ui.dialogs import CameraConfirmDialog, RollbackConfirmDialog, SDConfirmDialog  # noqa: E402
from app.ui.main_window import MainWindow  # noqa: E402
from app.ui.theme import STYLE, asset_path  # noqa: E402


def main() -> int:
    app = QApplication(sys.argv[:1])
    app.setStyle("Fusion")
    app.setFont(QFont("Microsoft YaHei UI", 10))
    app.setStyleSheet(STYLE.replace("__CHECK_ICON__", asset_path("check.svg").as_posix()))
    window = MainWindow("home")
    window.show()
    app.processEvents()
    time.sleep(0.3)
    app.processEvents()
    plan = window.manager.plan_install(str(CARD))
    dialogs = []
    d = SDConfirmDialog(plan, window)
    d.show()
    app.processEvents()
    d.grab().save(str(SCREENS / "dialog_sd.png"))
    print("dialog_sd", d.width(), d.height())
    d.close()

    d = CameraConfirmDialog("install", window)
    d.ack.setChecked(True)
    d.phrase_input.setText("确认固化")
    d.show()
    app.processEvents()
    d.grab().save(str(SCREENS / "dialog_camera_install.png"))
    print("dialog_camera_install", d.width(), d.height())
    d.close()

    d = CameraConfirmDialog("restore", window)
    d.ack.setChecked(True)
    d.phrase_input.setText("确认回滚")
    d.show()
    app.processEvents()
    d.grab().save(str(SCREENS / "dialog_camera_restore.png"))
    print("dialog_camera_restore", d.width(), d.height())
    d.close()

    # A synthetic plan is enough to render the rollback confirmation layout.
    fake = {
        "backup_id": "20261229-020000-example",
        "target_display": "测试目标 · dialog-card",
        "created_at": "2026-12-29T02:00:00+08:00",
        "actions": [
            {"path": "A7R3EXT/PLUGIN.SO", "action": "restore"},
            {"path": "A7R3EXT/FL4.KO", "action": "restore"},
            {"path": "A7R3EXT/A7R3_DMA.KO", "action": "delete"},
        ],
    }
    d = RollbackConfirmDialog(fake, window, allow_different_card=True)
    d.ack.setChecked(True)
    d.show()
    app.processEvents()
    d.grab().save(str(SCREENS / "dialog_rollback.png"))
    print("dialog_rollback", d.width(), d.height())
    d.close()
    window.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
