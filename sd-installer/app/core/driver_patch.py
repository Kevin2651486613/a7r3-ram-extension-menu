"""Patches for upstream Windows camera driver/session handling.

These patches are applied to the staged runtime and replayed after every
upstream overlay update. They address a real-camera failure observed when the
camera changed USB mode (Service Mode 0336 -> Mass Storage 0BFF) while
``wdi-simple.exe`` was installing libusb-win32. The upstream helper then kept
waiting only for the original PID, which was no longer online.
"""
from __future__ import annotations

INSTALL_PATCH_MARKER = "A7R3-SD-Installer driver-binding recovery v1"
SERVICE_PATCH_MARKER = "A7R3-SD-Installer service-mode recovery v1"
SESSION_RETRY_MARKER = "A7R3-SD-Installer session-retry v1"
TMPFS_GUARD_MARKER = "A7R3-SD-Installer tmpfs guard v1"
SIDECAR_FAILURE_MARKER = "A7R3-SD-Installer failure-classification v1"
TERMINAL_RESYNC_MARKER = "A7R3-SD-Installer terminal resync v1"
RAM_UPLOAD_RETRY_MARKER = "A7R3-SD-Installer ram-upload-retry v1"


TMPFS_GUARD_FUNC = r'''# A7R3-SD-Installer tmpfs guard v1
def ensure_tmpfs_ready(sh, need_bytes: int = 65536) -> None:
    """Make sure /tmp_bt is a writable RAM tmpfs before uploading helpers.

    Sony's BTUtils only mounts /tmp_bt when Bluetooth is enabled. With
    Bluetooth off or Airplane mode on, /tmp_bt stays on the read-only rootfs
    and creating a file there fails with "Read-only file system". Mirror
    deploy_ram.check_tmpbt_space(): remount/enlarge the existing tmpfs, or
    mount a pure-RAM 16M tmpfs ourselves (never flash).
    """
    mounts = sh("/bin/busybox grep ' /tmp_bt ' /proc/mounts", timeout=15).strip()
    is_tmpfs = bool(re.search(r"^\S+\s+/tmp_bt\s+tmpfs\s", mounts, re.M))
    if is_tmpfs:
        sh("mount -o remount,size=16M /tmp_bt", timeout=15)
    elif not mounts:
        if "DIR_OK" not in sh("if [ -d /tmp_bt ]; then echo DIR_OK; fi", timeout=15):
            raise RuntimeError("/tmp_bt 目录不存在，拒绝继续以保护 Flash")
        print("[*] 检测到相机未把 /tmp_bt 挂载为内存盘（可能关闭了蓝牙或开启了飞行模式），"
              "正在挂载 16M 纯内存 tmpfs（零 Flash 写入）...")
        sh("mount -t tmpfs -o size=16M none /tmp_bt", timeout=15)
        mounts = sh("/bin/busybox grep ' /tmp_bt ' /proc/mounts", timeout=15).strip()
        if not re.search(r"^\S+\s+/tmp_bt\s+tmpfs\s", mounts, re.M):
            raise RuntimeError(f"挂载 /tmp_bt tmpfs 失败，拒绝继续以保护 Flash: {mounts!r}")
    else:
        raise RuntimeError(f"/tmp_bt 不是 tmpfs 分区，拒绝继续以保护 Flash: {mounts!r}")
    df_out = sh("/bin/busybox df -k /tmp_bt 2>/dev/null || true", timeout=15)
    avail_kb = None
    for line in df_out.splitlines()[1:]:
        cols = line.split()
        if len(cols) >= 4 and cols[3].isdigit():
            avail_kb = int(cols[3])
            break
    need_kb = (need_bytes // 1024) + 64
    if avail_kb is not None and avail_kb < need_kb:
        raise RuntimeError(
            f"/tmp_bt 可用内存空间不足: 剩余 {avail_kb} KB < 至少需要 {need_kb} KB"
        )
'''


INSTALL_FUNC_REPLACEMENT = r'''# A7R3-SD-Installer driver-binding recovery v1
def install_libusb0_for_pid(
    vid: int,
    pid: int,
    device_name: str,
    timeout: int = 180,
) -> int:
    """Install temporary libusb-win32 for the camera's current USB mode.

    Returns the PID that was actually bound. If the camera changes USB mode
    (for example Service Mode 0336 -> Mass Storage 0BFF) while wdi-simple is
    running, re-evaluate the device that is actually online instead of waiting
    forever for a PID that has disappeared.
    """
    require_admin("安装临时 libusb-win32 驱动")
    if not WDI_SIMPLE_EXE.is_file():
        raise FileNotFoundError(f"缺少 Windows 驱动工具: {WDI_SIMPLE_EXE}")

    def _known_camera(d: dict) -> bool:
        return bool(
            d.get("present")
            and d.get("vid") == vid
            and (d.get("pid") in SENSER_PIDS or d.get("pid") == A7R3_MSC_PID)
        )

    def _bound(d: dict, wanted_pid: int) -> bool:
        return bool(
            _known_camera(d)
            and d.get("pid") == wanted_pid
            and d.get("status_upper", str(d.get("status", "")).upper()) == "OK"
            and d.get("service_lower") == "libusb0"
        )

    def _name_for(pid_value: int) -> str:
        return "Sony Service Mode (Temp libusb)" if pid_value in SENSER_PIDS else "Sony ILCE-7RM3 MSC (Temp libusb)"

    target_pid = pid
    target_name = device_name
    last_wdi_detail = ""
    for attempt in range(1, 4):
        devs = list_sony_pnp_devices()
        present = [d for d in devs if _known_camera(d)]
        if not present:
            # A PnP query can be transiently empty while the camera re-enumerates.
            settle_deadline = time.time() + 5.0
            while time.time() < settle_deadline and not present:
                time.sleep(0.5)
                devs = list_sony_pnp_devices()
                present = [d for d in devs if _known_camera(d)]
        if not present:
            raise RuntimeError(
                f"未检测到在线的 Sony 相机（目标 0x{vid:04x}:0x{target_pid:04x}），无法安装临时 libusb-win32 驱动。"
                "请确认相机已开机、数据线直连电脑且 USB 连接为「大容量存储 (Mass Storage)」。"
            )
        if any(_bound(d, target_pid) for d in present):
            print(f"[+] 0x{vid:04x}:0x{target_pid:04x} 已绑定临时 libusb-win32 驱动，跳过安装。")
            return target_pid
        target_dev = next((d for d in present if d["pid"] == target_pid), None)
        if target_dev is None:
            new_dev = present[0]
            print(
                f"[*] 目标 0x{vid:04x}:0x{target_pid:04x} 当前不在线；"
                f"检测到相机当前为 0x{vid:04x}:0x{new_dev['pid']:04x}"
                f" (Status={new_dev.get('status')}, Service={new_dev.get('service') or '无驱动'})，"
                "将按当前模式绑定。"
            )
            target_pid = new_dev["pid"]
            target_name = _name_for(target_pid)
        inf_name = f"a7r3_temp_{vid:04x}_{target_pid:04x}.inf"
        print(f"[*] 正在为 USB 设备 0x{vid:04x}:0x{target_pid:04x} 安装临时 libusb-win32 驱动（第 {attempt}/3 次）...")
        with tempfile.TemporaryDirectory(prefix="a7r3_wdi_") as tmp_dir:
            tmp_root = Path(tmp_dir).resolve()
            staged_exe = tmp_root / "wdi-simple.exe"
            drv_dir = tmp_root / "drv"
            drv_dir.mkdir(parents=True, exist_ok=True)
            # Copy content only so Windows MIC Low Mandatory Label / MOTW from
            # the repo/download folder is not inherited.
            shutil.copyfile(WDI_SIMPLE_EXE, staged_exe)
            cmd = [
                str(staged_exe),
                "--vid", f"0x{vid:04x}",
                "--pid", f"0x{target_pid:04x}",
                "--type", "1",  # WDI_LIBUSB0 (libusb-win32)
                "--name", target_name,
                "--inf", inf_name,
                "--dest", str(drv_dir),
                "--timeout", "60000",
                "--log", "0",
            ]
            res = subprocess.run(
                cmd,
                cwd=str(tmp_root),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=timeout,
                **_HIDDEN_SUBPROCESS_KW,
            )
        last_wdi_detail = (res.stdout + "\n" + res.stderr).strip()
        try:
            subprocess.run(
                ["pnputil", "/scan-devices"],
                capture_output=True, text=True, timeout=60,
                **_HIDDEN_SUBPROCESS_KW,
            )
        except Exception:
            pass
        deadline = time.time() + 30.0
        bound = False
        restarted: set[str] = set()
        target_changed = False
        while time.time() < deadline:
            devs = list_sony_pnp_devices()
            present = [d for d in devs if _known_camera(d)]
            if any(_bound(d, target_pid) for d in present):
                bound = True
                break
            # If the target vanished and the camera is now in another mode,
            # stop waiting and rebind the mode that is actually present.
            if not any(d["pid"] == target_pid for d in present) and present:
                new_dev = present[0]
                print(
                    f"[*] 驱动安装期间相机 USB 模式发生变化：0x{vid:04x}:0x{target_pid:04x} 已不在线，"
                    f"当前为 0x{vid:04x}:0x{new_dev['pid']:04x}。将按当前模式重新绑定。"
                )
                target_pid = new_dev["pid"]
                target_name = _name_for(target_pid)
                target_changed = True
                break
            for d in present:
                if d["pid"] != target_pid:
                    continue
                inst = d.get("instance_id") or ""
                if inst and inst not in restarted:
                    restarted.add(inst)
                    try:
                        subprocess.run(
                            ["pnputil", "/restart-device", inst],
                            capture_output=True, text=True, timeout=60,
                            **_HIDDEN_SUBPROCESS_KW,
                        )
                    except Exception:
                        pass
            time.sleep(0.5)
        if bound:
            print(f"[+] 0x{vid:04x}:0x{target_pid:04x} 已绑定临时 libusb-win32 驱动。")
            return target_pid
        if target_changed:
            continue
        if res.returncode != 0:
            detail = (res.stdout + "\n" + res.stderr).strip()
            raise RuntimeError(
                f"wdi-simple.exe 安装 0x{vid:04x}:0x{target_pid:04x} 驱动失败 (exit={_format_wdi_exit(res.returncode)})"
                + (f":\n{detail}" if detail else "")
            )
        if last_wdi_detail:
            print(f"[*] wdi-simple 输出（尚未检测到绑定，准备重试）: {last_wdi_detail[-600:]}")

    # All attempts exhausted. Report all currently present Sony camera nodes.
    devs = list_sony_pnp_devices()
    present = [d for d in devs if _known_camera(d)]
    diag_parts = []
    if not present:
        diag_parts.append("当前 PnP 未枚举到在线的 Sony 相机设备（可能已断开、回落中或查询瞬时失败）")
    for d in present:
        code = _device_problem_code(d.get("instance_id") or "")
        diag_parts.append(
            f"0x{vid:04x}:0x{d['pid']:04x} 状态={d.get('status') or '?'}，"
            f"Service={d.get('service') or '无驱动'}，"
            f"ProblemCode={code if code is not None else '未知'}"
        )
    raise RuntimeError(
        f"驱动安装返回完成，但未检测到目标设备绑定到 libusb0（最后目标 0x{vid:04x}:0x{target_pid:04x}）。"
        + (" " + "；".join(diag_parts) + "。" if diag_parts else "")
        + (f" wdi-simple 输出: {last_wdi_detail[-400:]}" if last_wdi_detail else "")
    )
'''


SERVICE_FUNC_REPLACEMENT = r'''# A7R3-SD-Installer service-mode recovery v1
def ensure_service_mode_driver_ready(seen_pids: set[int] | None = None) -> bool:
    """Called during MSC -> Service Mode transition: auto-bind libusb0 if 0336/02A9 appears unbound."""
    if not is_windows():
        return False
    present = [d for d in list_sony_pnp_devices() if d["present"] and d["pid"] in SENSER_PIDS]
    for d in present:
        status_up = d.get("status_upper", str(d["status"]).upper())
        if d["service_lower"] == "libusb0" and status_up == "OK":
            return True
        if seen_pids is not None and d["pid"] in seen_pids:
            continue
        if not is_admin():
            return False
        if seen_pids is not None:
            seen_pids.add(d["pid"])
        cur_drv = d["service"] or "无驱动"
        print(f"[*] 检测到新进入 Service Mode 的设备 0x054C:0x{d['pid']:04X} (Status={d['status']}, Service={cur_drv})，正在自动装配临时 libusb-win32...")
        try:
            actual_pid = install_libusb0_for_pid(SONY_VID, d["pid"], "Sony Service Mode (Temp libusb)")
        except Exception:
            if seen_pids is not None:
                seen_pids.discard(d["pid"])
            raise
        if actual_pid not in SENSER_PIDS:
            if seen_pids is not None:
                seen_pids.discard(d["pid"])
            raise RuntimeError(
                f"相机在绑定驱动期间从 Service Mode 切换到 0x054C:0x{actual_pid:04X}，需要重新进入服务模式"
            )
        return True
    return False
'''


SESSION_WRAPPER_REPLACEMENT = r'''# A7R3-SD-Installer session-retry v1
def _open_service_session_guarded(force=False, on_wait_senser=None, **kw):
    cb = on_wait_senser or (_wait_for_senser if con.is_windows_host() else None)
    last_exc = None
    for attempt in range(1, 4):
        try:
            return _orig_open_service_session(force=force, on_wait_senser=cb, **kw)
        except Exception as exc:
            last_exc = exc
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
            print(f"[*] 打开相机服务会话失败（第 {attempt} 次）：{exc}")
            print("[*] 正在重新确认相机当前 USB 模式并重绑临时驱动，然后重试…")
            try:
                from win_usb_driver import ensure_camera_driver_for_entry as _ensure_camera_driver
                _ensure_camera_driver()
            except Exception as rebind_exc:
                print(f"[!] 重试前重新绑定驱动失败：{rebind_exc}")
            time.sleep(1.0)
    raise last_exc
'''


def patch_win_usb_driver(text: str) -> str:
    """Return win_usb_driver.py with the recovery patches applied."""
    if INSTALL_PATCH_MARKER not in text:
        start = text.find("def install_libusb0_for_pid(")
        end = text.find("def ensure_camera_driver_for_entry(", start + 1)
        if start < 0 or end < 0:
            raise ValueError("upstream install_libusb0_for_pid boundary changed; cannot apply driver-binding recovery")
        text = text[:start] + INSTALL_FUNC_REPLACEMENT.strip() + "\n\n\n" + text[end:]
    if SERVICE_PATCH_MARKER not in text:
        start = text.find("def ensure_service_mode_driver_ready(")
        end = text.find("def restore_all_sony_drivers(", start + 1)
        if start < 0 or end < 0:
            raise ValueError("upstream ensure_service_mode_driver_ready boundary changed; cannot apply service-mode recovery")
        text = text[:start] + SERVICE_FUNC_REPLACEMENT.strip() + "\n\n\n" + text[end:]
    for needle in (
        "def install_libusb0_for_pid(",
        "def ensure_camera_driver_for_entry(",
        "def ensure_service_mode_driver_ready(",
        "def restore_all_sony_drivers(",
        "class SonyDriverGuard",
    ):
        if needle not in text:
            raise ValueError(f"upstream win_usb_driver.py is missing required symbol: {needle}")
    return text


def patch_installer_session_wrapper(text: str) -> str:
    """Add retry-on-driver-transition around the service-session opener."""
    if SESSION_RETRY_MARKER in text:
        return text
    old = '''def _open_service_session_guarded(force=False, on_wait_senser=None, **kw):
    cb = on_wait_senser or (_wait_for_senser if con.is_windows_host() else None)
    return _orig_open_service_session(force=force, on_wait_senser=cb, **kw)
'''
    if old not in text:
        raise ValueError("upstream _open_service_session_guarded changed; cannot apply session retry")
    return text.replace(old, SESSION_WRAPPER_REPLACEMENT.strip() + "\n", 1)


def patch_nf10_backup_tmpfs(text: str) -> str:
    """Mount a writable /tmp_bt tmpfs before uploading the nf10 helper.

    Upstream's deploy_ram.check_tmpbt_space() already handles cameras whose
    Bluetooth is off (Sony BTUtils then never mounts /tmp_bt and it remains on
    the read-only rootfs). nf10_backup.upload_helper() did not, so the backup
    step failed with "Read-only file system" and the terminal helper timed out.
    """
    if TMPFS_GUARD_MARKER in text:
        return text
    old = "def upload_helper(sh, elf: bytes) -> None:\n    local_md5 = hashlib.md5(elf).hexdigest()\n"
    if old not in text:
        raise ValueError("upstream nf10_backup.upload_helper changed; cannot apply tmpfs guard")
    new = (
        TMPFS_GUARD_FUNC.strip() + "\n\n\n"
        + "def upload_helper(sh, elf: bytes) -> None:\n"
        + "    ensure_tmpfs_ready(sh, max(65536, len(elf) + 65536))\n"
        + "    local_md5 = hashlib.md5(elf).hexdigest()\n"
    )
    return text.replace(old, new, 1)


def patch_preload_write_tmpfs(text: str) -> str:
    """Mount a writable /tmp_bt tmpfs before the RAM-only LD_PRELOAD self-test."""
    if TMPFS_GUARD_MARKER in text:
        return text
    old = '    if stage == "ram":\n        want_md5 = hashlib.md5(lib).hexdigest()\n'
    if old not in text:
        raise ValueError("upstream preload_write.run_stage changed; cannot apply tmpfs guard")
    new = (
        '    if stage == "ram":\n'
        f'        # {TMPFS_GUARD_MARKER}\n'
        '        from nf10_backup import ensure_tmpfs_ready as _ensure_tmpfs_ready\n'
        '        _ensure_tmpfs_ready(sh, len(lib) + 65536)\n'
        '        want_md5 = hashlib.md5(lib).hexdigest()\n'
    )
    return text.replace(old, new, 1)


def patch_installer_tmpfs_guard(text: str) -> str:
    """Ensure /tmp_bt is ready before reading /dev/nflasha5 through it.

    Used by both the install flow (step 4) and the standalone zero-wbi action,
    including when --skip-backup means the backup helper never ran.
    """
    if TMPFS_GUARD_MARKER in text:
        return text
    anchor = '    """Dump first 64 B of /dev/nflasha5 into /tmp_bt (tmpfs) and verify MD5 over USB."""\n'
    if anchor not in text:
        raise ValueError("upstream read_nflasha5_head64 changed; cannot apply tmpfs guard")
    guard = (
        f'    # {TMPFS_GUARD_MARKER}\n'
        '    nf10_backup.ensure_tmpfs_ready(sh, 65536)\n'
    )
    return text.replace(anchor, anchor + guard, 1)


SIDECAR_FAILURE_REPLACEMENT = r'''    # A7R3-SD-Installer failure-classification v1
    (r"Read-only file system|挂载 /tmp_bt tmpfs 失败|/tmp_bt (?:不是 tmpfs|目录不存在|可用内存空间不足)",
     "相机临时内存不可写（/tmp_bt 未就绪）",
     "相机当前没有把 /tmp_bt 挂载为可写的纯内存盘（常见于关闭蓝牙或开启飞行模式），操作已在写入前停止，不会写入相机闪存。",
     "无需开启蓝牙：程序会自动在后台挂载 16M 纯内存 tmpfs 后继续。若仍失败，请彻底冷重启相机后重新连接再试。"),
    (r"TimeoutError|Service terminal command timed out|timed out after \d+s",
     "相机响应超时",
     "相机终端在等待时间内没有返回结果，操作已停止；是否写入闪存取决于日志中最后完成的步骤。",
     "请保持相机开机与数据线连接，等待几秒后重试；若反复超时，请拔插电池彻底冷重启相机后再试。"),
    (r"(?:not (?:an? )?(?:valid )?ELF(?:32)?(?: little-endian)?|非\s*ELF|不是有效的?\s*ELF|ELF (?:类型|架构|格式|文件头).*?(?:不符|不是|错误|无效)|invalid ELF(?:32)?|bad ELF(?:32)?|ELF header mismatch)|SHA-256.*(?:不一致|不匹配)|指纹校验失败|MISMATCH|校验.*未通过|insmod.*失败",
'''


def patch_sidecar_failure_patterns(text: str) -> str:
    """Stop the sidecar from misclassifying every log line containing ``*.elf``.

    The old pattern ``ELF`` was applied with re.IGNORECASE and matched the
    read-only status line "im.elf (PID=158) : 未加载", so a /tmp_bt write
    failure was reported as "插件文件校验未通过". Tighten the ELF matcher and
    add accurate patterns for /tmp_bt and generic terminal timeouts.
    """
    if SIDECAR_FAILURE_MARKER in text:
        return text
    old = '    (r"ELF|SHA-256.*不一致|指纹校验失败|MISMATCH|校验.*未通过|insmod.*失败",\n'
    if old not in text:
        raise ValueError("upstream sidecar FAILURE_PATTERNS changed; cannot apply failure-classification patch")
    return text.replace(old, SIDECAR_FAILURE_REPLACEMENT, 1)


def patch_terminal_shell_resync(text: str) -> str:
    """Reset the Sony service terminal after a timeout and raise normally.

    A real v0.4.0 install run stalled during the RAM-only LD_PRELOAD upload:
    one chunk command timed out and the captured tail ended in a prompt with
    a truncated echo. Leaving that partial line in the tty makes every later
    command unreliable. On timeout, send Ctrl-C/newlines and drain the stale
    output before raising TimeoutError. This helper never retries the command
    itself; callers decide whether a retry is safe (the RAM upload does).

    Also slightly slow the chunked writer so the camera's terminal echo has
    more time to keep up with long ``echo -ne`` commands.
    """
    if TERMINAL_RESYNC_MARKER in text:
        return text
    old_tail = (
        '    tail = buf[-160:].decode("utf-8", errors="replace")\n'
        '    raise TimeoutError(f"Service terminal command timed out after {timeout}s '
        '(cmd={cmd_clean!r}, tail={tail!r})")\n'
    )
    if old_tail not in text:
        raise ValueError("upstream terminal_shell timeout block changed; cannot apply terminal resync")
    new_tail = (
        '    tail = buf[-160:].decode("utf-8", errors="replace")\n'
        f'    # {TERMINAL_RESYNC_MARKER}\n'
        '    _resync_terminal_after_timeout(dev)\n'
        '    raise TimeoutError(f"Service terminal command timed out after {timeout}s '
        '(cmd={cmd_clean!r}, tail={tail!r})")\n'
    )
    updated = text.replace(old_tail, new_tail, 1)
    old_chunk = "_WRITE_CHUNK = 48\n"
    if old_chunk not in updated:
        raise ValueError("upstream terminal_shell chunk size changed; cannot apply terminal resync")
    updated = updated.replace(
        old_chunk,
        f"# {TERMINAL_RESYNC_MARKER}\n_WRITE_CHUNK = 32\n",
        1,
    )
    old_sleep = "            time.sleep(0.002)\n"
    if old_sleep not in updated:
        raise ValueError("upstream terminal_shell chunk delay changed; cannot apply terminal resync")
    updated = updated.replace(old_sleep, "            time.sleep(0.005)\n", 1)
    helper = '''# A7R3-SD-Installer terminal resync v1
def _resync_terminal_after_timeout(dev) -> None:
    """Cancel a partial line on timeout and drain stale terminal output.

    This only sends Ctrl-C/newlines and reads; it does not re-run the
    timed-out command. Callers that retry must restart their operation from
    a known state (for example, truncate and re-upload the RAM-only test lib).
    """
    try:
        for _ in range(2):
            dev.writeTerminal(b"\\x03")
            time.sleep(0.05)
            dev.writeTerminal(b"\\n")
            time.sleep(0.05)
        deadline = time.monotonic() + 0.8
        while time.monotonic() < deadline:
            chunk = dev.readTerminal()
            if not chunk:
                time.sleep(0.02)
    except Exception:
        return
'''
    return updated.rstrip("\n") + "\n\n\n" + helper


def patch_preload_write_ram_retry(text: str) -> str:
    """Retry the RAM-only LD_PRELOAD upload from scratch after a timeout.

    v0.4.0 stalled on one chunk while writing /tmp_bt/a7r3pre_test.so, after
    the nflasha10 backup had succeeded. A timeout on an append command can
    leave a partial file, so this retry truncates the RAM file and restarts
    the whole upload. It never runs for flash-writing stages.
    """
    if RAM_UPLOAD_RETRY_MARKER in text:
        return text
    if "import time\n" not in text:
        old_imports = "import hashlib\nimport re\nimport sys\n"
        if old_imports not in text:
            raise ValueError("upstream preload_write imports changed; cannot apply RAM upload retry")
        text = text.replace(old_imports, old_imports + "import time\n", 1)
    old_block = (
        '        got = None\n'
        '        for attempt in range(2):\n'
        '            cmd = f": > {RAM_LIB}"; assert_cmd(cmd); sh(cmd, timeout=30)\n'
        '            for cmd in hex_cmds(lib, "append", RAM_LIB):\n'
        '                assert_cmd(cmd); sh(cmd, timeout=60)\n'
        '            got = camera_md5(sh, RAM_LIB)\n'
        '            if got == want_md5:\n'
        '                break\n'
        '            print(f"[*] RAM 自检上传校验不一致 (attempt={attempt + 1}, got={got}, want={want_md5})，重试一次...")\n'
    )
    if old_block not in text:
        raise ValueError("upstream preload_write RAM upload loop changed; cannot apply RAM upload retry")
    new_block = (
        '        got = None\n'
        f'        # {RAM_UPLOAD_RETRY_MARKER}\n'
        '        # A timed-out chunk may or may not have reached /tmp_bt. Restarting\n'
        '        # the whole RAM-only upload from a truncated file is safe; never\n'
        '        # retry a flash-writing stage this way. The terminal helper resets\n'
        '        # the tty on timeout, so the next attempt starts from a clean prompt.\n'
        '        for attempt in range(3):\n'
        '            try:\n'
        '                cmd = f": > {RAM_LIB}"; assert_cmd(cmd); sh(cmd, timeout=30)\n'
        '                for cmd in hex_cmds(lib, "append", RAM_LIB):\n'
        '                    assert_cmd(cmd); sh(cmd, timeout=60)\n'
        '                got = camera_md5(sh, RAM_LIB)\n'
        '            except Exception as exc:\n'
        '                got = None\n'
        '                if attempt >= 2:\n'
        '                    raise\n'
        '                print(\n'
        '                    f"[*] RAM 自检上传第 {attempt + 1} 次中断（{type(exc).__name__}），"\n'
        '                    "服务终端已复位，仅重传内存文件后重试……",\n'
        '                    flush=True,\n'
        '                )\n'
        '                time.sleep(0.5)\n'
        '                continue\n'
        '            if got == want_md5:\n'
        '                break\n'
        '            if attempt >= 2:\n'
        '                raise RuntimeError(f"RAM 自检上传 MD5 不一致（got={got}, want={want_md5}）")\n'
        '            print(f"[*] RAM 自检上传校验不一致 (attempt={attempt + 1}, got={got}, want={want_md5})，仅重传内存文件后重试……", flush=True)\n'
        '            time.sleep(0.2)\n'
        '        result["ram_upload_attempts"] = attempt + 1\n'
    )
    return text.replace(old_block, new_block, 1)
