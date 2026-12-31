#!/usr/bin/env python3
"""Build the single-file Windows GUI executable (expects runtime/worker staged)."""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
RUNTIME = APP_DIR / "build" / "runtime"
EXE_NAME = "A7R3-SD-Installer"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--clean", action="store_true")
    args = ap.parse_args()
    if not (RUNTIME / "payload" / "payload_manifest.json").is_file():
        raise SystemExit("Run tools/prepare_runtime.py first.")
    if not (RUNTIME / "worker" / "a7r3-sidecar.exe").is_file():
        raise SystemExit("Run tools/build_worker.py first.")
    icon = APP_DIR / "assets" / "app.ico"
    if not icon.is_file():
        raise SystemExit("Run tools/make_icon.py first.")
    dist = APP_DIR / "build" / "gui_dist"
    work = APP_DIR / "build" / "gui_work"
    spec = APP_DIR / "build" / "gui_spec"
    cmd = [
        sys.executable, "-m", "PyInstaller", "--noconfirm",
        "--onefile", "--windowed", "--name", EXE_NAME,
        "--icon", str(icon), "--version-file", str(APP_DIR / "assets" / "version_info.txt"),
        "--distpath", str(dist), "--workpath", str(work), "--specpath", str(spec),
        "--paths", str(APP_DIR),
        "--collect-submodules", "app",
        "--add-data", f"{RUNTIME};runtime",
        "--add-data", f"{APP_DIR / 'assets'};assets",
        "--exclude-module", "tkinter",
        str(APP_DIR / "run_app.py"),
    ]
    if args.clean:
        cmd.insert(3, "--clean")
    print("[*] Building single-file GUI executable...", flush=True)
    done = subprocess.run(cmd, cwd=str(APP_DIR))
    if done.returncode != 0:
        return done.returncode
    exe = dist / f"{EXE_NAME}.exe"
    if not exe.is_file():
        raise SystemExit(f"GUI exe missing: {exe}")
    print(f"[ok] GUI built: {exe} ({exe.stat().st_size / 1048576:.1f} MB)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
