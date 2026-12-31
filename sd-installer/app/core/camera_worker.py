"""Bridge to the upstream desktop sidecar (camera persistent-entry worker).

The worker is the official `desktop/backend/sidecar.py` from the updated
repository. Keeping it in a separate process gives us upstream's guarded USB
session, cancellation, and a clean JSON-lines log stream. We never grant
`approved_flash` from the UI except after the explicit typed confirmation.
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

from PySide6.QtCore import QObject, QProcess, QProcessEnvironment, QTimer, Signal

from . import runtime

ALLOWED_ACTIONS = {"check", "install", "restore", "reboot", "zero-wbi"}


def is_admin() -> bool:
    if os.name != "nt":
        return True
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


def relaunch_elevated(view: str = "camera") -> bool:
    """Ask Windows UAC to reopen the app as administrator on the same view.
    The normal (non-elevated) launch still supports every SD-card operation."""
    if os.name != "nt":
        return False
    try:
        import ctypes
        if runtime.is_frozen():
            exe = str(Path(sys.executable).resolve())
            params = f"--view {view}"
            cwd = str(Path(exe).parent)
        else:
            exe = sys.executable
            params = f'-m app.main --view {view}'
            cwd = str(runtime.project_root())
        result = ctypes.windll.shell32.ShellExecuteW(None, "runas", exe, params, cwd, 1)
        return int(result) > 32
    except Exception:
        return False


def _decode_output(data: bytes) -> list[str]:
    return data.decode("utf-8", errors="replace").splitlines()


class CameraWorker(QObject):
    """One-shot protocol client. Create a new worker for each camera action."""

    log = Signal(str)
    finished = Signal(dict)
    failed = Signal(str)

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._proc: QProcess | None = None
        self._buffer = b""
        self._request_id = 1
        self._done = False
        self._started = False
        self._action = ""
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.timeout.connect(self._on_timeout)

    def run(self, action: str, *, approved_flash: bool = False,
            skip_backup: bool = False, reboot: bool = False,
            restore_after: bool = True) -> None:
        if action not in ALLOWED_ACTIONS:
            self.failed.emit(f"未知相机操作：{action}")
            return
        self._action = action
        self._request_id += 1
        self._done = False
        self._started = False
        self._buffer = b""
        self._timer.start(35 * 60 * 1000)
        # Prefer the auto-updated private overlay of the upstream repo (if it
        # exists and is valid); otherwise use the bundled worker root.
        try:
            from .upstream_update import default_updater
            root = default_updater().active_worker_root()
        except Exception:
            root = runtime.worker_root()
        exe = runtime.worker_executable()
        proc = QProcess(self)
        self._proc = proc
        proc.setProcessChannelMode(QProcess.SeparateChannels)
        proc.setWorkingDirectory(str(root))
        env = QProcessEnvironment.systemEnvironment()
        env.insert("A7R3_CAMERA_BACKUP_DIR", str(runtime.camera_backup_root()))
        env.insert("PYTHONIOENCODING", "utf-8")
        env.insert("PYTHONUNBUFFERED", "1")
        proc.setProcessEnvironment(env)
        proc.started.connect(self._on_started)
        proc.readyReadStandardOutput.connect(self._on_stdout)
        proc.readyReadStandardError.connect(self._on_stderr)
        proc.errorOccurred.connect(self._on_error)
        proc.finished.connect(self._on_proc_finished)
        if exe.is_file():
            program = str(exe)
            args = ["--root", str(root)]
        else:
            script = root / "desktop" / "backend" / "sidecar.py"
            if not script.is_file():
                self._fail("相机工作器缺失，无法连接相机。请重新安装应用。")
                return
            program = sys.executable
            args = ["-X", "utf8", str(script), "--root", str(root)]
        self._params = {
            "action": action,
            "approved_flash": bool(approved_flash),
            "skip_backup": bool(skip_backup),
            "reboot": bool(reboot) and action == "install",
            "restore_after": bool(restore_after) and action == "install",
        }
        self.log.emit(f"[工作器] 启动相机操作：{action}")
        proc.start(program, args)

    def cancel(self) -> None:
        if self._done:
            return
        self._done = True
        self._timer.stop()
        proc = self._proc
        if proc is not None:
            try:
                proc.kill()
                proc.waitForFinished(2000)
            except Exception:
                pass
        self.log.emit("[工作器] 已取消相机操作（如已开始闪存写入，请先检查相机状态再拔线）")
        self.failed.emit("已取消相机操作")

    def _on_started(self) -> None:
        self._started = True
        self._send_request()

    def _send_request(self) -> None:
        proc = self._proc
        if proc is None or self._done:
            return
        request = {
            "id": self._request_id,
            "method": "persistent_entry",
            "params": self._params,
        }
        payload = (json.dumps(request, ensure_ascii=False) + "\n").encode("utf-8")
        proc.write(payload)

    def _on_stdout(self) -> None:
        proc = self._proc
        if proc is None:
            return
        self._buffer += bytes(proc.readAllStandardOutput())
        while b"\n" in self._buffer:
            line, self._buffer = self._buffer.split(b"\n", 1)
            self._handle_line(line.decode("utf-8", errors="replace").strip())

    def _handle_line(self, line: str) -> None:
        if not line:
            return
        try:
            msg = json.loads(line)
        except json.JSONDecodeError:
            self.log.emit(line)
            return
        if not isinstance(msg, dict):
            return
        kind = msg.get("type")
        if kind == "event":
            event = msg.get("event")
            data = msg.get("data") or {}
            if event == "log":
                text = str(data.get("line", ""))
                # Keep error lines in the log; the following structured
                # response carries the actionable failure details. Failing
                # here would hide the worker's exit_code/response message.
                self.log.emit(text)
            elif event == "ready":
                methods = data.get("methods") or []
                if "persistent_entry" not in methods:
                    self._fail("相机工作器版本不兼容：未提供 persistent_entry 方法")
            return
        if kind == "response" and msg.get("id") == self._request_id:
            if not msg.get("ok"):
                self._fail(str(msg.get("error") or "相机工作器返回错误"))
                return
            result = msg.get("result") or {}
            code = result.get("exit_code", 1)
            if code != 0:
                tail = str(result.get("output_tail") or "").strip()
                failure = result.get("failure") or {}
                detail = ""
                if isinstance(failure, dict):
                    detail = "；".join(str(failure.get(k, "")) for k in ("title", "reason", "suggestion") if failure.get(k))
                pieces = [p for p in (detail, tail.splitlines()[-1] if tail else "") if p]
                self._fail(f"相机操作失败（退出码 {code}）：" + (" | ".join(pieces) or "详见运行日志"))
                return
            self._done = True
            self._timer.stop()
            self.log.emit(f"[工作器] {self._action} 完成")
            self.finished.emit(result)
            self._terminate_worker()
            return
        if kind == "ready":
            return

    def _on_stderr(self) -> None:
        proc = self._proc
        if proc is None:
            return
        for line in _decode_output(bytes(proc.readAllStandardError())):
            if line.strip():
                self.log.emit(f"[stderr] {line.rstrip()}")

    def _on_error(self, error: QProcess.ProcessError) -> None:
        if self._done:
            return
        if error == QProcess.ProcessError.FailedToStart:
            self._fail("无法启动相机工作器。请确认应用完整，或尝试以管理员身份运行。")

    def _on_proc_finished(self, exit_code: int, _exit_status: QProcess.ExitStatus) -> None:
        self._timer.stop()
        if not self._done:
            # Drain any final protocol lines before declaring failure.
            self._on_stdout()
            if not self._done:
                self._fail(f"相机工作器提前退出（退出码 {exit_code}），未收到完成结果")

    def _on_timeout(self) -> None:
        self._fail("相机操作超时（35 分钟）。请检查数据线/相机状态后重试，或先点“只读检查”。")

    def _fail(self, message: str) -> None:
        if self._done:
            return
        self._done = True
        self._timer.stop()
        self.failed.emit(message)
        self._terminate_worker()

    def _terminate_worker(self) -> None:
        proc = self._proc
        if proc is None:
            return
        try:
            if proc.state() != QProcess.ProcessState.NotRunning:
                proc.terminate()
                if not proc.waitForFinished(500):
                    proc.kill()
                    proc.waitForFinished(1500)
        except Exception:
            pass
