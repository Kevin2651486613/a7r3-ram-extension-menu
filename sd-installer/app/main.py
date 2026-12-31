from __future__ import annotations

import argparse
import logging
import os
import sys
from logging.handlers import RotatingFileHandler
from pathlib import Path

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QFont, QGuiApplication
from PySide6.QtWidgets import QApplication

from .core import error_report, runtime
from .ui.main_window import MainWindow
from .ui.theme import STYLE, app_icon, asset_path


def setup_logging() -> None:
    try:
        log_dir = runtime.log_dir()
        log_dir.mkdir(parents=True, exist_ok=True)
        handler = RotatingFileHandler(log_dir / "app.log", maxBytes=2 * 1024 * 1024,
                                      backupCount=3, encoding="utf-8")
        handler.setFormatter(logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s"))
        root = logging.getLogger()
        root.setLevel(logging.INFO)
        root.addHandler(handler)
    except Exception:
        pass


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="A7R3-SD-Installer", add_help=True)
    parser.add_argument("--view", default="home", choices=["home", "lut", "resources", "features", "camera", "backups", "manual"])
    parser.add_argument("--screenshot", default="", help="For UI verification: save a screenshot and exit")
    parser.add_argument("--self-test", action="store_true",
                        help="Read-only check of bundled payload + worker; writes logs/self-test.json and exits")
    args = parser.parse_args(argv)

    setup_logging()
    if args.self_test:
        from .core.selftest import run_worker_selftest
        result = run_worker_selftest()
        out_dir = runtime.log_dir()
        out_dir.mkdir(parents=True, exist_ok=True)
        out_file = out_dir / "self-test.json"
        out_file.write_text(__import__("json").dumps(result, ensure_ascii=False, indent=2) + "\n",
                            encoding="utf-8")
        logging.getLogger("a7r3sd").info("self-test result: %s", result.get("ok"))
        try:
            print(__import__("json").dumps(result, ensure_ascii=False, indent=2))
        except Exception:
            pass
        return 0 if result.get("ok") else 1

    # Automatic error reporting (no-op in UI test mode / when disabled).
    error_report.install_exception_hooks()

    if hasattr(QGuiApplication, "setHighDpiScaleFactorRoundingPolicy"):
        try:
            QGuiApplication.setHighDpiScaleFactorRoundingPolicy(Qt.HighDpiScaleFactorRoundingPolicy.PassThrough)
        except Exception:
            pass
    app = QApplication(sys.argv[:1])
    app.setApplicationName(runtime.APP_NAME)
    app.setApplicationDisplayName(runtime.APP_NAME)
    app.setOrganizationName("A7R3SDTool")
    app.setWindowIcon(app_icon())
    app.setStyle("Fusion")
    app.setFont(QFont("Microsoft YaHei UI", 10))
    qss = STYLE.replace("__CHECK_ICON__", asset_path("check.svg").as_posix())
    app.setStyleSheet(qss)

    window = MainWindow(initial_view=args.view)
    window.show()

    if args.screenshot:
        out = Path(args.screenshot).resolve()

        def snap() -> None:
            try:
                out.parent.mkdir(parents=True, exist_ok=True)
                pix = window.grab()
                if not pix.save(str(out)):
                    raise RuntimeError(f"failed to save screenshot: {out}")
                logging.getLogger("a7r3sd").info("UI screenshot saved: %s", out)
            except Exception as exc:
                logging.getLogger("a7r3sd").exception("screenshot failed: %s", exc)
            window.close()
            app.quit()

        QTimer.singleShot(1000, snap)

    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
