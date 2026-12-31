"""Qt bridge to the upstream sidecar's LUT conversion method."""
from __future__ import annotations

import json
import sys
from typing import Any

from PySide6.QtCore import QObject, QProcess, QProcessEnvironment, QTimer, Signal

from . import runtime


class LutWorker(QObject):
    """One-shot client for sidecar method ``lut_convert`` (no camera access)."""

    log = Signal(str)
    finished = Signal(dict)
    failed = Signal(str)

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._proc: QProcess | None = None
        self._buffer = b""
        self._done = False
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.timeout.connect(self._on_timeout)

    def convert(self, params: dict[str, Any]) -> None:
        self._done = False
        self._buffer = b""
        self._params = dict(params)
        self._timer.start(35 * 60 * 1000)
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
        env.insert("PYTHONIOENCODING", "utf-8")
        env.insert("PYTHONUNBUFFERED", "1")
        proc.setProcessEnvironment(env)
        proc.started.connect(self._on_started)
        proc.readyReadStandardOutput.connect(self._on_stdout)
        proc.readyReadStandardError.connect(self._on_stderr)
        proc.finished.connect(self._on_proc_finished)
        if exe.is_file():
            program = str(exe)
            args = ["--root", str(root)]
        else:
            script = root / "desktop" / "backend" / "sidecar.py"
            if not script.is_file():
                self._fail("LUT 转换工作器缺失，无法转换。请重新安装应用。")
                return
            program = sys.executable
            args = ["-X", "utf8", str(script), "--root", str(root)]
        self.log.emit("[LUT 工作器] 启动转换任务…")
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
        self.failed.emit("已取消 LUT 转换")

    def _on_started(self) -> None:
        proc = self._proc
        if proc is None or self._done:
            return
        request = {
            "id": 1,
            "method": "lut_convert",
            "params": self._params,
        }
        proc.write((json.dumps(request, ensure_ascii=False) + "\n").encode("utf-8"))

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
            data = msg.get("data") or {}
            if msg.get("event") == "log":
                self.log.emit(str(data.get("line", "")))
            elif msg.get("event") == "ready":
                methods = data.get("methods") or []
                if "lut_convert" not in methods:
                    self._fail("当前工作器版本不支持 LUT 转换（缺少 lut_convert）")
            return
        if kind == "response" and msg.get("id") == 1:
            if not msg.get("ok"):
                self._fail(str(msg.get("error") or "LUT 转换工作器返回错误"))
                return
            result = msg.get("result") or {}
            if result.get("exit_code", 1) != 0:
                failure = result.get("failure") or {}
                detail = ""
                if isinstance(failure, dict):
                    detail = "；".join(str(failure.get(k, "")) for k in ("title", "reason", "suggestion") if failure.get(k))
                self._fail("LUT 转换失败：" + (detail or f"退出码 {result.get('exit_code')}"))
                return
            self._done = True
            self._timer.stop()
            self.finished.emit(result)
            self._terminate_worker()

    def _on_stderr(self) -> None:
        proc = self._proc
        if proc is None:
            return
        text = bytes(proc.readAllStandardError()).decode("utf-8", errors="replace")
        for line in text.splitlines():
            if line.strip():
                self.log.emit(f"[stderr] {line.rstrip()}")

    def _on_proc_finished(self, exit_code: int, _status: QProcess.ExitStatus) -> None:
        self._timer.stop()
        if not self._done:
            self._on_stdout()
            if not self._done:
                self._fail(f"LUT 转换工作器提前退出（退出码 {exit_code}）")

    def _on_timeout(self) -> None:
        self._fail("LUT 转换超时（35 分钟）。请减少文件数量或重试。")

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
        except Exception:
            pass
