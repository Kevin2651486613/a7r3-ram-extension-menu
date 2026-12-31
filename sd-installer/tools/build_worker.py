#!/usr/bin/env python3
"""Build the frozen upstream camera worker into build/runtime/worker/."""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
RUNTIME = APP_DIR / "build" / "runtime"
REPO_STAGE = RUNTIME / "repo"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--clean", action="store_true")
    args = ap.parse_args()
    if not (REPO_STAGE / "desktop" / "backend" / "sidecar.py").is_file():
        raise SystemExit("Run tools/prepare_runtime.py first; worker source is missing.")
    build_root = APP_DIR / "build" / "worker_build"
    if args.clean and build_root.exists():
        shutil.rmtree(build_root)
    build_root.mkdir(parents=True, exist_ok=True)

    libusb_dll = Path(r"C:\Windows\System32\libusb0.dll")
    if not libusb_dll.is_file():
        found = list(Path(r"C:\Windows\System32\DriverStore\FileRepository").glob("**/amd64/libusb0.dll"))
        libusb_dll = found[0] if found else libusb_dll
    if not libusb_dll.is_file():
        raise SystemExit("libusb0.dll not found; camera driver communication may fail in the frozen worker.")

    dist = build_root / "dist"
    work = build_root / "work"
    spec = build_root / "spec"
    cmd = [
        sys.executable, "-m", "PyInstaller", "--noconfirm", "--clean" if args.clean else "--noconfirm",
        "--onedir", "--console", "--name", "a7r3-sidecar",
        "--distpath", str(dist), "--workpath", str(work), "--specpath", str(spec),
        "--paths", str(REPO_STAGE / "tools"),
        "--paths", str(REPO_STAGE / "tools" / "vendor"),
        "--collect-all", "usb",
        "--collect-all", "keystone",
        "--collect-all", "Cryptodome",
        "--collect-all", "numpy",
        "--collect-all", "pmca",
        "--add-binary", f"{libusb_dll};.",
        "--hidden-import", "deploy_ram",
        "--hidden-import", "build_addon",
        "--hidden-import", "build_lut_kmod",
        "--hidden-import", "win_usb_driver",
        "--hidden-import", "env_config",
        "--hidden-import", "gen_dual_hud_payload",
        "--hidden-import", "cube_to_zplook",
        "--hidden-import", "install_persistent_entry",
        "--hidden-import", "nf10_backup",
        "--hidden-import", "preload_write",
        "--hidden-import", "ram_loader.build_mem_writer",
        "--hidden-import", "ram_loader.build_show_hex",
        "--hidden-import", "ram_loader.build_ram_tools",
        "--hidden-import", "ram_loader.terminal_shell",
        str(REPO_STAGE / "desktop" / "backend" / "sidecar.py"),
    ]
    print("[*] Building frozen camera worker (PyInstaller onedir)...", flush=True)
    done = subprocess.run(cmd, cwd=str(APP_DIR))
    if done.returncode != 0:
        return done.returncode
    source = dist / "a7r3-sidecar"
    exe = source / "a7r3-sidecar.exe"
    if not exe.is_file():
        raise SystemExit(f"worker exe missing after PyInstaller run: {exe}")
    target = RUNTIME / "worker"
    if target.exists():
        shutil.rmtree(target)
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(source, target)
    size = sum(p.stat().st_size for p in target.rglob("*") if p.is_file())
    print(f"[ok] worker ready: {target / 'a7r3-sidecar.exe'} ({size / 1048576:.1f} MB)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
