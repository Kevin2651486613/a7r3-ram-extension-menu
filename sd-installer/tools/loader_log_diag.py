#!/usr/bin/env python3
"""Read-only diagnostic for the camera-side 「一键注入」 loader.

The persistent loader (/etc/A7R3PRE.SO) renames the page-7 item to
「一键注入」 and, when it is pressed, mounts the SD card, copies
A7R3EXT/PLUGIN.SO to /tmp_bt/a7r3_plugin.so and dlopens it. Its step log is
/tmp_bt/a7r3_loader.log (RAM only, so it disappears on power-off).

This helper opens the existing upstream USB service session, reads that log
and a few read-only state files, and writes one report next to the user's
Desktop. It never writes camera flash, /tmp_bt or the SD card.

Run directly with Python (development) or through the frozen sidecar:
    a7r3-sidecar.exe tools/loader_log_diag.py --assume-ready
"""
from __future__ import annotations

import argparse
import os
import sys
import time
import traceback
from datetime import datetime
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
REPO_DIR = TOOLS_DIR.parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))


COMMANDS = (
    ("一键注入加载器日志（/tmp_bt/a7r3_loader.log）",
     "/bin/busybox cat /tmp_bt/a7r3_loader.log 2>&1 || true", 30),
    ("入口文件与日志文件是否存在",
     "/bin/busybox ls -l /etc/A7R3PRE.SO /etc/ld.so.preload /tmp_bt/a7r3_loader.log /tmp_bt/a7r3_plugin.so 2>&1 || true", 30),
    ("入口文件、日志与插件 MD5",
     "/bin/busybox md5sum /etc/A7R3PRE.SO /etc/ld.so.preload /tmp_bt/a7r3_plugin.so 2>&1 || true", 30),
    ("/etc/ld.so.preload 内容",
     "/bin/busybox cat /etc/ld.so.preload 2>&1 || true", 30),
    ("/tmp_bt 挂载状态",
     "/bin/busybox grep ' /tmp_bt ' /proc/mounts 2>&1 || true", 30),
    ("相机固件版本文件",
     "/bin/busybox cat /version.txt 2>&1 || true", 30),
    ("/dev/nflasha5 头部 64 字节 MD5（全零应为 3b5d3c7d207e37dceeedd301e35e2e58）",
     "/bin/busybox dd if=/dev/nflasha5 bs=64 count=1 2>/dev/null | /bin/busybox md5sum", 30),
    ("已加载插件的日志末尾（/tmp_bt/addon.log，若存在）",
     "/bin/busybox tail -n 80 /tmp_bt/addon.log 2>&1 || true", 30),
)


def default_report_path() -> Path:
    home = Path(os.environ.get("USERPROFILE") or str(Path.home()))
    desktop = home / "Desktop"
    if desktop.is_dir() and os.access(desktop, os.W_OK):
        base = desktop
    else:
        base = TOOLS_DIR
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return base / f"A7R3一键注入日志_{stamp}.txt"


def run_commands(sh, add) -> str:
    """Run read-only commands and return all captured text."""
    collected: list[str] = []
    for title, cmd, timeout in COMMANDS:
        add("")
        add("=" * 72)
        add(f"## {title}")
        add(f"$ {cmd}")
        try:
            output = (sh(cmd, timeout=timeout) or "").strip()
            if not output:
                output = "（无输出）"
        except Exception as exc:  # keep going: the other commands may still help
            output = f"[命令执行失败] {type(exc).__name__}: {exc}"
        add(output)
        collected.append(output)
    return "\n".join(collected)


def summarize(text: str, add) -> None:
    add("")
    add("=" * 72)
    add("## 初步判断（供反馈排查参考）")
    if "SDK_LDR_DLOPEN_OK" in text:
        add("加载器日志显示 SDK_LDR_DLOPEN_OK：PLUGIN.SO 已成功加载到相机。"
            "如果屏幕没有菜单，请确认是否短暂出现 EXT LOADED、然后按 MENU 查看第 7 大类；"
            "并查看本报告末尾的 /tmp_bt/addon.log。")
    elif "SDK_LDR_DLOPEN_FAIL" in text:
        add("加载器读到了 PLUGIN.SO，但 SDK_LDR_DLOPEN_FAIL（动态加载失败）："
            "可能是插件与固件/加载器不兼容或插件文件损坏，请把本报告发给反馈联系人。")
    elif "SDK_LDR_BAD_ELF" in text:
        add("加载器报告 SDK_LDR_BAD_ELF：PLUGIN.SO 不是有效 ELF（文件可能复制不完整或已损坏），"
            "请重新写入 SD 卡或换用已知可用的 PLUGIN.SO 再试。")
    elif "SDK_LDR_TOO_BIG" in text:
        add("加载器报告 SDK_LDR_TOO_BIG：PLUGIN.SO 超过加载器上限（常见于机内仍是旧 512 KiB 加载器，"
            "或 PLUGIN.SO 不是给 A7R3 v3.10 的文件）。请核对 /etc/A7R3PRE.SO 应为 13,776 字节。")
    elif "SDK_LDR_NO_PLUGIN" in text:
        add("加载器报告 SDK_LDR_NO_PLUGIN：SD 卡可能已挂载，但没找到 A7R3EXT\\PLUGIN.SO。"
            "常见原因是用了另一张卡/另一卡槽、文件套了额外目录，或文件实际不在卡根目录。")
    elif "SDK_LDR_MMAP_FAIL" in text or "SDK_LDR_WRITE_FAIL" in text:
        add("加载器报告 MMAP_FAIL/WRITE_FAIL：PLUGIN.SO 无法写入 /tmp_bt 或内存不足。"
            "重点检查 /tmp_bt 是否为可写 tmpfs（蓝牙关闭/飞行模式时可能未挂载），以及相机剩余内存。")
    elif "SDK_LDR_MOUNT_RC=" in text or "SDK_LDR_SD_RC=" in text or "SDK_LDR_DRIVES=" in text:
        add("已看到 SD 挂载阶段日志（SDK_LDR_MOUNT_RC / SDK_LDR_SD_RC / SDK_LDR_DRIVES），"
            "请重点看这些行的返回值与驱动器列表；返回非 0 或驱动器列表为空说明点击时 SD 卡没有挂载成功。"
            "可只插一张卡到 Slot 1、开机前插卡、拔掉电脑 USB 线后重试。")
    elif "SDK_LDR_" not in text:
        add("没有从 /tmp_bt/a7r3_loader.log 读到任何 SDK_LDR_ 行："
            "可能是 /tmp_bt 未挂载为可写 tmpfs（加载器连日志都写不进去），"
            "或相机上按「一键注入」后加载线程没有执行。请保持相机当前开机状态，"
            "把本报告发给反馈联系人；如能确认蓝牙已开启/飞行模式关闭，也请一并说明。")
    else:
        add("已读到部分加载器日志，但不足以自动分类；请把本报告发给反馈联系人分析。")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="只读读取 A7R3 相机「一键注入」的加载器日志，生成可发送的报告。")
    parser.add_argument("--assume-ready", action="store_true",
                        help="不再提示用户先按相机上的「一键注入」（由启动脚本负责提示）")
    parser.add_argument("--out", default="", help="报告输出路径（默认桌面）")
    parser.add_argument("--no-open", action="store_true", help="保存后不要自动打开报告")
    parser.add_argument("--fake", action="store_true", help="开发自测用：不连接相机")
    parser.add_argument("--selfcheck", action="store_true",
                        help="只检查相机通信模块能否导入，不连接相机")
    args = parser.parse_args(argv)

    if args.selfcheck:
        import deploy_ram  # noqa: F401
        import win_usb_driver  # noqa: F401
        from win_usb_driver import SonyDriverGuard  # noqa: F401
        print("DIAG_IMPORT_OK")
        return 0

    out_path = Path(args.out).expanduser() if args.out else default_report_path()
    lines: list[str] = []

    def add(text: str = "") -> None:
        print(text, flush=True)
        lines.append(str(text))

    add("A7R3 一键注入诊断报告（只读）")
    add("=" * 72)
    add(f"生成时间：{datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    add("说明：本工具只读相机内存日志与文件状态，不会写相机闪存，也不会修改 SD 卡。")
    add("它会临时切换 USB 驱动进入服务模式，结束后自动还原系统原生驱动；")
    add("请保持相机开机，不要拔线或关机（关机后 /tmp_bt 内存日志会丢失）。")

    if not args.assume_ready:
        try:
            input("\n请先在相机上（先不要连电脑）MENU → 设置 → 第 7 页按一次「一键注入」，"
                  "等 3 秒；然后保持相机开机，用 USB 连接电脑并设为「大容量存储」，"
                  "再按回车开始… ")
        except EOFError:
            pass

    driver_ctx = None
    collected_text = ""
    try:
        if args.fake:
            print("（自测模式：不连接相机）", flush=True)

            class FakeSh:
                def __call__(self, cmd: str, timeout: float = 15) -> str:
                    if "a7r3_loader.log" in cmd and "cat" in cmd:
                        return ("SDK_LDR_ALIVE\nSDK_LDR_CAP=0x200000\nSDK_LDR_TMPFS_OK\n"
                                "SDK_LDR_DRIVES=mmcblk0p1\nSDK_LDR_MOUNT_RC=0\nSDK_LDR_SD_RC=0\n"
                                "SDK_LDR_PLUGIN_LEN=1102616\nSDK_LDR_WRITE_OK\nSDK_LDR_DLOPEN_OK\n")
                    return "FAKE OUTPUT"

            collected_text = run_commands(FakeSh(), add)
        else:
            add("")
            add("正在连接相机（只读；不会写闪存或 SD 卡）……")
            import deploy_ram as dr
            from win_usb_driver import (
                SonyDriverGuard,
                ensure_camera_driver_for_entry,
                ensure_service_mode_driver_ready,
            )

            with SonyDriverGuard(auto_restore=True):
                dr.require_usb_runtime()
                driver_ctx = dr.open_usb_drivers()
                driver = driver_ctx.__enter__()
                try:
                    seen_senser: set[int] = set()

                    def wait_for_senser() -> bool:
                        # The camera enumerates as a new PID (0x0336) after the
                        # MSC -> Service Mode switch. Bind libusb0 to that new
                        # PID while ensure_service_terminal() is waiting, just
                        # like the app's guarded camera session does.
                        return ensure_service_mode_driver_ready(seen_senser)

                    dev = None
                    for attempt in range(1, 4):
                        try:
                            dev = dr.ensure_service_terminal(
                                driver, force=True, on_wait_senser=wait_for_senser
                            )
                            break
                        except Exception as exc:
                            low = str(exc).lower()
                            retryable = any(t in low for t in (
                                "timed out waiting for service mode",
                                "自动切换 service mode 驱动失败",
                                "service mode",
                                "no backend",
                                "libusb",
                                "驱动",
                                "not found",
                            ))
                            if attempt >= 3 or not retryable:
                                raise
                            add(f"[*] 连接服务模式失败（第 {attempt} 次）：{exc}")
                            add("[*] 正在重新确认相机 USB 模式并重绑临时驱动后重试……")
                            try:
                                ensure_camera_driver_for_entry()
                            except Exception as rebind_exc:
                                add(f"[!] 重试前重绑驱动失败：{rebind_exc}")
                            time.sleep(1.0)
                    if dev is None:
                        raise RuntimeError("连接服务模式失败（重试 3 次）")
                    sh = lambda cmd, timeout=15: dr.shell_command(dev, cmd, timeout=timeout)
                    add("相机服务终端已连接，开始读取（只读）……")
                    collected_text = run_commands(sh, add)
                finally:
                    try:
                        driver_ctx.__exit__(None, None, None)
                    except Exception:
                        pass
                    driver_ctx = None
    except Exception as exc:
        add("")
        add(f"[读取失败] {type(exc).__name__}: {exc}")
        add(traceback.format_exc())
        add("")
        add("常见原因：相机未连接、USB 模式不是「大容量存储」、相机被其他程序占用、"
            "USB 线/接口不稳定，或相机未成功进入服务模式。")
        add("请拔掉相机 USB 线，确认相机开机并处于大容量存储模式，再重新运行本工具。")
    finally:
        if driver_ctx is not None:
            try:
                driver_ctx.__exit__(None, None, None)
            except Exception:
                pass

    if collected_text:
        summarize(collected_text, add)
    add("")
    add("=" * 72)
    add("报告结束。请把本文件发给反馈联系人。")

    try:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text("\n".join(lines) + "\n", encoding="utf-8-sig")
        print(f"\n报告已保存：{out_path}")
        if not args.no_open and not args.fake:
            try:
                os.startfile(str(out_path))  # type: ignore[attr-defined]
            except Exception:
                pass
    except Exception as exc:
        print(f"报告保存失败：{exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
