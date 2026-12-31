#!/usr/bin/env python3
"""End-to-end UI smoke test against a disposable simulated SD card.

Runs the real Qt window, real worker thread, real backup/journal code and
renders screenshots. It never touches real drives: the target and data dirs
are folders under this project's build/ directory.
"""
from __future__ import annotations

import os
import shutil
import sys
import time
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP_DIR))
# Environment must be configured before importing the app modules.
CARD = (APP_DIR / "build" / "ui-card").resolve()
DATA = (APP_DIR / "build" / "ui-data").resolve()
SCREENS = (APP_DIR / "build" / "screens").resolve()
for p in (CARD, DATA):
    if p.exists():
        # Refuse to clean anything outside this app's own build directory.
        if (APP_DIR / "build") not in p.parents:
            raise SystemExit(f"refusing to clean path outside build/: {p}")
        shutil.rmtree(p)
CARD.mkdir(parents=True, exist_ok=True)
DATA.mkdir(parents=True, exist_ok=True)
SCREENS.mkdir(parents=True, exist_ok=True)
os.environ["A7R3_SD_TEST_MODE"] = "1"
os.environ["A7R3_SD_TEST_TARGET"] = str(CARD)
os.environ["A7R3_SD_DATA_DIR"] = str(DATA)
os.environ["PYTHONIOENCODING"] = "utf-8"

from PySide6.QtCore import Qt  # noqa: E402
from PySide6.QtGui import QFont  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402

from app.core import runtime  # noqa: E402
from app.core.sd_manager import load_payload, sha256_file  # noqa: E402
from app.ui.dialogs import CameraConfirmDialog, RollbackConfirmDialog, SDConfirmDialog  # noqa: E402
from app.ui.main_window import MainWindow  # noqa: E402
from app.ui.theme import STYLE, asset_path  # noqa: E402


def wait_until(app: QApplication, condition, timeout: float = 60.0, label: str = "condition") -> None:
    deadline = time.monotonic() + timeout
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError(f"timed out waiting for {label}")
        app.processEvents()
        time.sleep(0.02)
    app.processEvents()


def shot(window: MainWindow, name: str) -> None:
    app = QApplication.instance()
    app.processEvents()
    pix = window.grab()
    path = SCREENS / name
    if not pix.save(str(path)):
        raise RuntimeError(f"could not save {path}")
    print(f"[shot] {path.name} ({pix.width()}x{pix.height()})")


def write(rel: str, data: bytes) -> None:
    p = CARD / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(data)


def main() -> int:
    app = QApplication(sys.argv[:1])
    app.setStyle("Fusion")
    app.setFont(QFont("Microsoft YaHei UI", 10))
    app.setStyleSheet(STYLE.replace("__CHECK_ICON__", asset_path("check.svg").as_posix()))

    # Simulate an old card pack plus user files that must survive.
    write("A7R3EXT/PLUGIN.SO", b"OLD-PLUGIN-v3.1")
    write("A7R3EXT/FL4.KO", b"OLD-FL4")
    write("A7R3EXT/CONFIG.CFG", b"my-menu-settings=1\n")
    write("A7R3EXT/DCAL.CFG", b"legacy-calibration\n")
    write("A7R3EXT/DEXP_IDX.TXT", b"DXP index\n")
    write("LUT/my-user-look.zplook", b"USER-LUT-KEEP")
    write("LUT/custom-cubes.zplook", b"USER-OWNED-CUSTOM-PACK-MUST-STAY")
    write("DCIM/100MSDCF/DSC00042.JPG", b"FAKE-USER-PHOTO-DO-NOT-TOUCH")
    write("SHUTTER_SFX/custom.wav", b"RIFF-USER-SFX")

    window = MainWindow("home")
    window.show()
    app.processEvents()
    wait_until(app, lambda: bool(window.sd_plan), label="initial plan")
    assert window.selected_root == str(CARD), window.selected_root
    assert window.sd_install_btn.isEnabled()
    print("[ok] initial drive scan + plan")

    # Dialog logic: confirm button disabled for fixed drive unless acknowledged,
    # and allowed in test mode. Camera dialog requires BOTH checkbox + phrase.
    sd_dlg = SDConfirmDialog(window.sd_plan, window)
    assert sd_dlg.confirm_btn.isEnabled(), "test target should not require fixed-disk ack"
    sd_dlg.close()
    cam_dlg = CameraConfirmDialog("install", window)
    assert not cam_dlg.confirm_btn.isEnabled()
    cam_dlg.ack.setChecked(True)
    cam_dlg.phrase_input.setText("确认固化")
    assert cam_dlg.confirm_btn.isEnabled()
    cam_dlg.phrase_input.setText("确认")
    assert not cam_dlg.confirm_btn.isEnabled()
    cam_dlg.reboot_box.setChecked(True)
    cam_dlg.phrase_input.setText("确认固化")
    cam_dlg.accept()
    assert cam_dlg.approved_flash and cam_dlg.reboot and not cam_dlg.skip_backup
    print("[ok] double-authorization camera dialog gating")
    restore_dlg = CameraConfirmDialog("restore", window)
    restore_dlg.ack.setChecked(True)
    restore_dlg.phrase_input.setText("确认固化")
    assert not restore_dlg.confirm_btn.isEnabled(), "restore must require its own phrase"
    restore_dlg.phrase_input.setText("确认回滚")
    assert restore_dlg.confirm_btn.isEnabled()
    restore_dlg.close()

    # 1) Write through the real UI thread path.
    window._start_sd_install(str(CARD))
    wait_until(app, lambda: window.sd_ready and window.sd_thread is None, timeout=90, label="SD install")
    payload = load_payload(runtime.payload_root())
    for f in payload["files"]:
        assert sha256_file(CARD / f["path"]) == f["sha256"], f["path"]
    assert (CARD / "A7R3EXT/CONFIG.CFG").read_bytes() == b"my-menu-settings=1\n"
    assert (CARD / "DCIM/100MSDCF/DSC00042.JPG").read_bytes() == b"FAKE-USER-PHOTO-DO-NOT-TOUCH"
    assert (CARD / "LUT/my-user-look.zplook").read_bytes() == b"USER-LUT-KEEP"
    assert (CARD / "LUT/custom-cubes.zplook").read_bytes() == b"USER-OWNED-CUSTOM-PACK-MUST-STAY"
    assert (CARD / "SHUTTER_SFX/custom.wav").read_bytes() == b"RIFF-USER-SFX"
    assert window.sd_result_banner.isVisible() and window.sd_next_btn.isVisible()
    assert window.activity_log.toPlainText().count("SHA-256") >= 2
    backups = window.manager.list_backups()
    assert len(backups) == 1 and backups[0]["status"] == "committed"
    backup_id = backups[0]["id"]
    assert backups[0]["updated"] == 2 and backups[0]["added"] == 8
    shot(window, "home_ready.png")
    print(f"[ok] UI SD install: 7 added + 2 updated, backup {backup_id}")

    # 2) Backup page should show the record and populate its detail.
    window.goto("backups")
    app.processEvents()
    wait_until(app, lambda: window.selected_backup_id == backup_id and window.backup_detail is not None,
               label="backup detail")
    assert window.rollback_btn.isEnabled()
    assert "恢复旧文件" in window.backup_entries.toPlainText()
    shot(window, "backups_filled.png")
    print("[ok] backup page populated")

    # Rollback confirmation dialog accepts only after acknowledgement.
    plan = window.manager.plan_rollback(backup_id, str(CARD))
    rb_dlg = RollbackConfirmDialog(plan, window)
    assert not rb_dlg.confirm_btn.isEnabled()
    rb_dlg.ack.setChecked(True)
    assert rb_dlg.confirm_btn.isEnabled()
    rb_dlg.close()

    # 3) Roll back through the real UI thread path.
    window._start_rollback(backup_id, str(CARD), False)
    wait_until(app, lambda: window.rollback_thread is None and not window.rollback_busy,
               timeout=60, label="rollback")
    assert not window.rollback_busy
    assert (CARD / "A7R3EXT/PLUGIN.SO").read_bytes() == b"OLD-PLUGIN-v3.1"
    assert (CARD / "A7R3EXT/FL4.KO").read_bytes() == b"OLD-FL4"
    assert not (CARD / "A7R3EXT/A7R3_DMA.KO").exists()
    assert not (CARD / "LUT/default-18.bin").exists()
    assert (CARD / "LUT/custom-cubes.zplook").read_bytes() == b"USER-OWNED-CUSTOM-PACK-MUST-STAY"
    assert (CARD / "A7R3EXT/CONFIG.CFG").read_bytes() == b"my-menu-settings=1\n"
    assert (CARD / "DCIM/100MSDCF/DSC00042.JPG").read_bytes() == b"FAKE-USER-PHOTO-DO-NOT-TOUCH"
    assert window.manager.get_backup(backup_id)["status"] == "restored"
    assert "回滚完成" in window.backup_result_label.text()
    app.processEvents()
    shot(window, "backups_restored.png")
    print("[ok] UI rollback restored old pack and preserved user data")

    # 4) LUT workbench page with a sample .cube queued (no conversion here).
    sample_dir = APP_DIR / "build" / "sample-lut"
    sample_dir.mkdir(parents=True, exist_ok=True)
    sample_cube = sample_dir / "slog3-sample.cube"
    cube_lines = ["LUT_3D_SIZE 2"]
    for b in (0.0, 1.0):
        for g in (0.0, 1.0):
            for r in (0.0, 1.0):
                cube_lines.append(f"{r} {g} {b}")
    sample_cube.write_text("\n".join(cube_lines) + "\n", encoding="utf-8")
    window.goto("lut")
    app.processEvents()
    demo_packs = [
        {"id": "cinema-film", "name": "电影胶片 · 暖调", "author": "Demo Studio", "description": "暖调胶片风格，适合人像与街头；支持 S-Log3 还原。", "format": "zplook", "source": "slog3", "tags": ["film", "warm", "portrait"], "looks_count": 6, "updated_at": "2026-12-29T12:00:00+08:00", "sha256": "0" * 64, "size_bytes": 12345, "download_url": "https://example.com/demo.zplook"},
        {"id": "clean-rec709", "name": "干净 Rec.709", "author": "Demo Studio", "description": "自然色彩与轻微对比，适合日常直出。", "format": "zplook", "source": "std", "tags": ["clean", "daily"], "looks_count": 4, "updated_at": "2026-12-28T12:00:00+08:00", "sha256": "0" * 64, "size_bytes": 12345, "download_url": "https://example.com/demo.zplook"},
        {"id": "hlg-soft", "name": "HLG 柔和胶片", "author": "Demo Studio", "description": "高光柔和、阴影带青，适合视频与 HLG 素材。", "format": "zplook", "source": "hlg", "tags": ["hlg", "film", "video"], "looks_count": 3, "updated_at": "2026-12-27T12:00:00+08:00", "sha256": "0" * 64, "size_bytes": 12345, "download_url": "https://example.com/demo.zplook"},
    ]
    window._on_lut_repo_list(demo_packs)
    window.lut_repo_status.setText("仓库连接成功：找到 3 个 LUT 包（界面演示数据）")
    app.processEvents()
    assert window.lut_repo_summary.text().startswith("共 3 个 LUT 包")
    shot(window, "lut_online.png")
    print("[ok] LUT online browse/search cards rendered (demo data)")

    # 4b) Regression: all server pages are fetched; the UI pages through 60 cards
    # and "最多下载" actually sorts by the API's download_count field.
    big_packs = []
    for i in range(130):
        big_packs.append({
            "id": f"page-{i:03d}", "name": f"分页测试 {i:03d}", "author": "Page Test",
            "description": "分页与下载量排序回归测试", "format": "zplook", "source": "std",
            "tags": ["page-test"], "looks_count": 1,
            "updated_at": f"2026-12-29T12:{i // 60:02d}:{i % 60:02d}+08:00",
            "download_count": 999 if i == 129 else (500 if i == 0 else 0),
            "sha256": "0" * 64, "size_bytes": 2632,
            "download_url": "https://example.com/page.zplook",
        })
    window._on_lut_repo_list(big_packs)
    app.processEvents()
    assert window.lut_repo_summary.text().startswith("共 130 个 LUT 包"), window.lut_repo_summary.text()
    assert "第 1/3 页" in window.lut_repo_summary.text(), window.lut_repo_summary.text()
    assert window.lut_cards_grid.count() == 60, window.lut_cards_grid.count()
    window.lut_sort_combo.setCurrentIndex(window.lut_sort_combo.findData("popular"))
    app.processEvents()
    assert window.lut_filtered_packs[0]["id"] == "page-129", window.lut_filtered_packs[0]["id"]
    assert window.lut_filtered_packs[1]["id"] == "page-000", window.lut_filtered_packs[1]["id"]
    assert window.lut_filtered_packs[2]["id"] == "page-128", window.lut_filtered_packs[2]["id"]
    assert window.lut_page_label.text() == "第 1 / 3 页", window.lut_page_label.text()
    # Let the scroll area/grid finish laying out the 60 freshly built cards.
    for _ in range(10):
        app.processEvents()
        time.sleep(0.05)
    shot(window, "lut_online_paged.png")
    window._change_lut_page(1)
    app.processEvents()
    assert window.lut_page == 2 and "第 2/3 页" in window.lut_repo_summary.text()
    assert window.lut_cards_grid.count() == 60, window.lut_cards_grid.count()
    window._change_lut_page(1)
    app.processEvents()
    assert window.lut_page == 3 and window.lut_cards_grid.count() == 10, window.lut_cards_grid.count()
    assert not window.lut_next_page_btn.isEnabled() and window.lut_prev_page_btn.isEnabled()
    print("[ok] LUT online pagination (60/page) + popular sort uses download_count")
    # Restore the small demo list for the remaining UI checks.
    window.lut_sort_combo.setCurrentIndex(window.lut_sort_combo.findData("latest"))
    window._on_lut_repo_list(demo_packs)
    window.lut_repo_status.setText("仓库连接成功：找到 3 个 LUT 包（界面演示数据）")
    app.processEvents()
    window.lut_tabs.setCurrentIndex(1)
    app.processEvents()
    window.refresh_lut_targets()
    window._on_lut_drop_paths([str(sample_cube)])
    app.processEvents()
    assert len(window.lut_files) == 1 and window.lut_start_btn.isEnabled()
    shot(window, "lut_final.png")
    print("[ok] LUT workbench queue + target selection")

    # 5) Upstream feature promo page (bundled manifest in test mode).
    window.goto("features")
    app.processEvents()
    assert window.features_data and len(window.features_data.get("features") or []) >= 20
    assert "上游功能一览" in window.features_browser.toPlainText()
    shot(window, "features_final.png")
    print("[ok] upstream feature page rendered")

    # 5b) Release-version selector: v3.6.1 bundled/current, plain selectable v3.2/v3.3/v3.4/v3.6.
    window.goto("resources")
    app.processEvents()
    assert window.meta.get("memory_plugin_version") == "3.6.1", window.meta.get("memory_plugin_version")
    versions = {str(r.get("version")): r for r in window.release_versions}
    assert {"3.2", "3.3", "3.4", "3.6", "3.6.1"}.issubset(versions), versions
    assert versions["3.3"].get("selectable") and not versions["3.3"].get("blocked")
    assert not versions["3.3"].get("auto_target")
    assert versions["3.4"].get("selectable") and versions["3.4"].get("auto_target")
    assert versions["3.6"].get("selectable") and versions["3.6"].get("auto_target")
    assert versions["3.6.1"].get("selectable") and versions["3.6.1"].get("auto_target")
    assert versions["3.6.1"].get("policy_label") == "默认版本", versions["3.6.1"]
    model = window.release_combo.model()
    for i, rel in enumerate(window.release_versions):
        item = model.item(i)
        assert item is not None
        if str(rel.get("version")) == "3.3":
            assert item.flags() & Qt.ItemFlag.ItemIsEnabled, "v3.3 must remain manually selectable"
            assert "Bug" not in item.text() and "屏蔽" not in item.text() and "不要用" not in item.text(), item.text()
        if str(rel.get("version")) == "3.6.1":
            assert "默认版本" in item.text(), item.text()
    current_idx = window.release_combo.currentIndex()
    assert window.release_versions[current_idx].get("version") == "3.6.1"
    assert window.release_apply_btn.isEnabled()
    assert "v3.6" in window.release_current_label.text(), window.release_current_label.text()
    assert hasattr(window, "error_report_cb") and window.error_report_cb.isChecked()
    assert "自动上传错误日志" in window.error_report_cb.text()
    app.processEvents()
    shot(window, "release_versions.png")
    print("[ok] release selector: v3.6.1 default bundled/latest, v3.2/v3.3/v3.4/v3.6 selectable without warning labels")

    # 5c) Hierarchical navigation + desktop GUI pages exist and render.
    assert {"home", "backups", "inject", "camera", "receive", "status", "lut", "sfx", "resources", "features", "manual"}.issubset(window.pages)
    for view in ("inject", "sfx", "receive", "status"):
        window.goto(view)
        app.processEvents()
    window.goto("inject")
    app.processEvents()
    shot(window, "desktop_inject.png")
    window.goto("sfx")
    app.processEvents()
    shot(window, "desktop_sfx.png")
    window.goto("receive")
    app.processEvents()
    shot(window, "desktop_receive.png")
    window.goto("status")
    app.processEvents()
    shot(window, "desktop_status.png")
    assert window.pages["inject"].findChild(type(window.inject_log)) is not None
    print("[ok] desktop GUI pages: inject / sfx / receive / status render in hierarchical menu")

    # 6) Other pages should still render and navigate after operations.
    for view in ("resources", "camera", "manual"):
        window.goto(view)
        app.processEvents()
        shot(window, f"{view}_final.png")
    print("UI_SMOKE_OK")
    window.close()
    app.processEvents()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
