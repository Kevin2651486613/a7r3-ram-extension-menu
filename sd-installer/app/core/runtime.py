from __future__ import annotations

import json
import os
import sys
from pathlib import Path
from typing import Any

APP_NAME = "A7R3 一键固化器"
APP_VERSION = "0.4.2"
ERROR_REPORT_URL = os.environ.get(
    "A7R3_ERROR_REPORT_URL",
    "https://a7r3-lut-repo.app.workbuddy.host/?sharecode=LR7RR62PQS"
    "&x=https%3A%2F%2Fa7r3-lut-repo.app.workbuddy.host%7CLR7RR62PQS:",
)
ERROR_REPORT_INGEST_KEY = os.environ.get(
    "A7R3_ERROR_REPORT_INGEST_KEY",
    "",
)
REPO_URL = "https://github.com/Kevin2651486613/a7r3-ram-extension-menu"
WEBSITE_URL = os.environ.get(
    "A7R3_WEBSITE_URL",
    "https://a7r3-sd-installer.app.workbuddy.host/?sharecode=4VIEKVV7UV",
)
UPDATE_MANIFEST_URL = os.environ.get(
    "A7R3_UPDATE_MANIFEST_URL",
    "https://a7r3-sd-installer.app.workbuddy.host/update.json?sharecode=4VIEKVV7UV",
)
DEFAULT_LUT_REPO_URL = (
    "https://a7r3-lut-repo.app.workbuddy.host/?sharecode=LR7RR62PQS"
    "&x=https%3A%2F%2Fa7r3-lut-repo.app.workbuddy.host%7CLR7RR62PQS:"
)
LUT_REPO_HOME_URL = "https://a7r3-lut-repo.app.workbuddy.host/?sharecode=LR7RR62PQS"
LUT_REPO_UPLOAD_URL = "https://a7r3-lut-repo.app.workbuddy.host/upload?sharecode=LR7RR62PQS"
MIN_PLUGIN_BYTES = 4096


def project_root() -> Path:
    # app/core/runtime.py -> app/core -> app -> project
    return Path(__file__).resolve().parents[2]


def is_frozen() -> bool:
    return bool(getattr(sys, "frozen", False)) and hasattr(sys, "_MEIPASS")


def bundle_root() -> Path:
    if is_frozen():
        return Path(sys._MEIPASS).resolve()  # type: ignore[attr-defined]
    return project_root()


def runtime_root() -> Path:
    if is_frozen():
        return bundle_root() / "runtime"
    return project_root() / "build" / "runtime"


def payload_root() -> Path:
    return runtime_root() / "payload"


def worker_root() -> Path:
    return runtime_root() / "repo"


def worker_executable() -> Path:
    return runtime_root() / "worker" / "a7r3-sidecar.exe"


def worker_script() -> Path:
    return worker_root() / "desktop" / "backend" / "sidecar.py"


def load_meta() -> dict[str, Any]:
    path = runtime_root() / "build_meta.json"
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception:
        return {
            "app_version": APP_VERSION,
            "upstream_commit_short": "unknown",
            "upstream_commit_date": "",
            "sd_pack_commit": "",
            "payload_version": "尚未打包",
            "payload_files": 0,
            "payload_total_bytes": 0,
            "memory_plugin_version": "3.6.1",
            "memory_plugin_tag": "v3.6.1",
            "memory_plugin_size": 1086500,
            "memory_plugin_sha256": "6461ed675ae99a7e9aabed65de52269bd4cc0a9e146a7d7f5da0fb7a154c37e4",
            "memory_plugin_source": "bundled",
            "repo_url": REPO_URL,
        }


def data_dir() -> Path:
    override = os.environ.get("A7R3_SD_DATA_DIR", "").strip()
    if override:
        return Path(override)
    base = os.environ.get("LOCALAPPDATA") or str(Path.home() / "AppData" / "Local")
    return Path(base) / "A7R3SDTool"


def backup_root() -> Path:
    return data_dir() / "backups"


def camera_backup_root() -> Path:
    return data_dir() / "camera_dump"


def log_dir() -> Path:
    return data_dir() / "logs"


def test_target_from_env() -> str | None:
    """Only used by automated tests and UI screenshots; never set by normal
    launches. Enables selecting a folder as a simulated SD card."""
    if os.environ.get("A7R3_SD_TEST_MODE") != "1":
        return None
    raw = os.environ.get("A7R3_SD_TEST_TARGET", "").strip()
    return raw or None


def test_mode_enabled() -> bool:
    return test_target_from_env() is not None
