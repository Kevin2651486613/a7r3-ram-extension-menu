#!/usr/bin/env python3
"""Assemble the user-facing release folder, checksums and ZIP."""
from __future__ import annotations

import hashlib
import json
import shutil
import zipfile
from datetime import datetime
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
WORKSPACE = APP_DIR.parent
# 上游仓库内布局（sd-installer/ 与 sd_card/ 同级）时，发布物输出到 sd-installer/release/（已被 .gitignore 忽略）；
# 独立工作区布局（安装器目录与上游克隆并列）时保持 ../release。
IN_UPSTREAM_REPO = (WORKSPACE / "sd_card").is_dir()
RELEASE_PARENT = APP_DIR if IN_UPSTREAM_REPO else WORKSPACE
RELEASE_ROOT = RELEASE_PARENT / "release"
VERSION = "0.4.2"
FOLDER_NAME = f"A7R3-SD-Installer-v{VERSION}"
EXE_NAME = "A7R3-SD-Installer.exe"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for block in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def main() -> int:
    exe_src = APP_DIR / "build" / "gui_dist" / EXE_NAME
    if not exe_src.is_file():
        raise SystemExit(f"GUI exe not built: {exe_src}")
    for rel in ("使用说明.md", "README.md", "THIRD_PARTY_NOTICES.md", "LICENSE"):
        if not (APP_DIR / ("docs/" + rel if rel == "使用说明.md" else rel)).is_file():
            raise SystemExit(f"missing release input: {rel}")

    release_root = RELEASE_ROOT.resolve()
    if release_root.parent != RELEASE_PARENT.resolve():
        raise SystemExit(f"unexpected release root: {release_root}")
    release_dir = (release_root / FOLDER_NAME).resolve()
    if release_dir.parent != release_root:
        raise SystemExit(f"unexpected release dir: {release_dir}")
    if release_dir.exists():
        shutil.rmtree(release_dir)
    release_dir.mkdir(parents=True, exist_ok=True)
    shots_dir = release_dir / "screenshots"
    shots_dir.mkdir(parents=True, exist_ok=True)
    evidence_dir = release_dir / "验证记录"
    evidence_dir.mkdir(parents=True, exist_ok=True)

    shutil.copy2(exe_src, release_dir / EXE_NAME)
    shutil.copy2(APP_DIR / "docs" / "使用说明.md", release_dir / "使用说明.md")
    shutil.copy2(APP_DIR / "docs" / "LUT_REPOSITORY_API.md", release_dir / "LUT仓库接口.md")
    shutil.copy2(APP_DIR / "docs" / "ERROR_REPORTING_API.md", release_dir / "错误上报接口.md")
    shutil.copy2(APP_DIR / "docs" / "开发与验收说明.md", release_dir / "开发说明.md")
    shutil.copy2(APP_DIR / "CHANGELOG.md", release_dir / "版本更新说明.md")
    shutil.copy2(APP_DIR / "THIRD_PARTY_NOTICES.md", release_dir / "THIRD_PARTY_NOTICES.md")
    shutil.copy2(APP_DIR / "LICENSE", release_dir / "LICENSE.txt")

    screens = APP_DIR / "build" / "screens"
    shot_map = {
        "home_ready.png": "home_ready.png",
        "resources_final.png": "resources.png",
        "camera_final.png": "camera.png",
        "backups_filled.png": "backups_filled.png",
        "backups_restored.png": "backups_restored.png",
        "manual_final.png": "manual.png",
        "dialog_sd.png": "dialog_sd.png",
        "dialog_camera_install.png": "dialog_camera_install.png",
        "lut_final.png": "lut.png",
        "lut_online.png": "lut_online.png",
        "lut_online_paged.png": "lut_online_paged.png",
        "desktop_inject.png": "desktop_inject.png",
        "desktop_sfx.png": "desktop_sfx.png",
        "desktop_receive.png": "desktop_receive.png",
        "desktop_status.png": "desktop_status.png",
        "features_final.png": "features.png",
    }
    copied_shots = []
    for src_name, dst_name in shot_map.items():
        src = screens / src_name
        if src.is_file():
            shutil.copy2(src, shots_dir / dst_name)
            copied_shots.append(dst_name)
    if "home_ready.png" not in copied_shots:
        raise SystemExit("UI smoke screenshots missing; run tools/ui_smoke_test.py before packaging")

    evidence_map = {
        APP_DIR / "build" / "test-output.txt": "自动测试输出.txt",
        APP_DIR / "build" / "ui-smoke.log": "UI冒烟测试输出.txt",
        APP_DIR / "build" / "worker-check.log": "冻结工作器协议检查.txt",
        APP_DIR / "build" / "updater-test-output.txt": "自动更新单元测试输出.txt",
        APP_DIR / "build" / "driver-recovery-test-output.txt": "驱动恢复测试输出.txt",
        APP_DIR / "build" / "demo-data" / "logs" / "self-test.json": "源代码自检.json",
        APP_DIR / "build" / "v042-selftest-data" / "logs" / "self-test.json": "冻结EXE自检.json",
        APP_DIR / "build" / "v042-liveupdate-data" / "upstream" / "state.json": "冻结EXE自动更新检查.json",
        WORKSPACE / "camera_readonly_validation" / "README_只读验证报告.md": "真机只读验证报告.md",
        WORKSPACE / "camera_readonly_validation" / "extracted" / "summary.json": "真机只读提取摘要.json",
        WORKSPACE / "camera_readonly_validation" / "logs" / "live-camera-check.stdout.log": "真机只读状态检查.txt",
        WORKSPACE / "camera_readonly_validation" / "card_mirror_validation.log": "真实卡片镜像验证.txt",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "README_虚拟固件写入验证.md": "虚拟固件写入验证报告.md",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "summary.json": "虚拟固件写入验证摘要.json",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "checks.json": "虚拟固件写入验证检查结果.json",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "install.log": "虚拟固件安装日志.txt",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "restore.log": "虚拟固件回滚日志.txt",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "trace_install.jsonl": "虚拟固件安装命令轨迹.jsonl",
        WORKSPACE / "camera_readonly_validation" / "virtual_firmware" / "output" / "trace_restore.jsonl": "虚拟固件回滚命令轨迹.jsonl",
        WORKSPACE / "camera_readonly_validation" / "README_抢占接口核查.md": "抢占接口核查报告.md",
        WORKSPACE / "camera_readonly_validation" / "driver_guard_check.json": "抢占接口自动核查结果.json",
        WORKSPACE / "camera_readonly_validation" / "driver_guard_check.log": "抢占接口自动核查日志.txt",
        WORKSPACE / "camera_readonly_validation" / "driver_guard_check_overlay.json": "抢占接口自动核查结果-更新后overlay.json",
        WORKSPACE / "camera_readonly_validation" / "driver_guard_check_overlay.log": "抢占接口自动核查日志-更新后overlay.txt",
        WORKSPACE / "camera_readonly_validation" / "README_驱动绑定修复说明.md": "驱动绑定修复说明.md",
        WORKSPACE / "camera_readonly_validation" / "driver_recovery_check.json": "驱动恢复模拟结果.json",
        WORKSPACE / "camera_readonly_validation" / "driver_recovery_check.log": "驱动恢复模拟日志.txt",
        WORKSPACE / "camera_readonly_validation" / "driver_recovery_check_overlay.json": "驱动恢复模拟结果-更新后overlay.json",
        WORKSPACE / "camera_readonly_validation" / "driver_recovery_check_overlay.log": "驱动恢复模拟日志-更新后overlay.txt",
    }
    for src, dst in evidence_map.items():
        if src.is_file():
            shutil.copy2(src, evidence_dir / dst)

    meta = json.loads((APP_DIR / "build" / "runtime" / "build_meta.json").read_text(encoding="utf-8"))
    exe_sha = sha256(release_dir / EXE_NAME)
    meta["installer_exe"] = {
        "name": EXE_NAME,
        "size": (release_dir / EXE_NAME).stat().st_size,
        "sha256": exe_sha,
    }
    meta["release_folder"] = FOLDER_NAME
    meta["packaged_at"] = datetime.now().astimezone().isoformat(timespec="seconds")
    (release_dir / "版本信息.json").write_text(
        json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )

    checksum_lines = []
    for p in sorted(release_dir.rglob("*")):
        if p.is_file() and p.name != "SHA256SUMS.txt":
            checksum_lines.append(f"{sha256(p)}  {p.relative_to(release_dir).as_posix()}")
    (release_dir / "SHA256SUMS.txt").write_text("\n".join(checksum_lines) + "\n", encoding="utf-8", newline="\n")

    zip_path = release_root / f"{FOLDER_NAME}.zip"
    tmp_zip = zip_path.with_suffix(".zip.tmp")
    # The user-facing download package stays lean: only the EXE + user guide.
    # The expanded release folder still carries docs/verification/screenshots
    # for the dynamic website and internal verification.
    with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for name in (EXE_NAME, "使用说明.md"):
            p = release_dir / name
            if not p.is_file():
                raise SystemExit(f"missing release file for ZIP: {p}")
            zf.write(p, f"{FOLDER_NAME}/{name}")
    tmp_zip.replace(zip_path)

    print(f"[ok] release folder: {release_dir}")
    print(f"[ok] exe: {EXE_NAME} · {(release_dir / EXE_NAME).stat().st_size / 1048576:.1f} MB · sha256={exe_sha}")
    print(f"[ok] screenshots: {len(copied_shots)} · evidence files: {len(list(evidence_dir.iterdir()))}")
    print(f"[ok] zip: {zip_path} ({zip_path.stat().st_size / 1048576:.1f} MB; entries=2: EXE + 使用说明.md)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
