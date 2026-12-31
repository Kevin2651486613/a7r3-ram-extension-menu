"""Generic clients for the bundled upstream sidecar worker (JSON-lines protocol)."""
from __future__ import annotations

import json
import sys
from typing import Any

from PySide6.QtCore import QObject, QProcess, QProcessEnvironment, QTimer, Signal

from . import runtime


def _worker_root():
    try:
        from .upstream_update import default_updater
        return default_updater().active_worker_root()
    except Exception:
        return runtime.worker_root()


def _start_process(parent: QObject | None = None) -> QProcess:
    root = _worker_root()
    exe = runtime.worker_executable()
    proc = QProcess(parent)
    proc.setProcessChannelMode(QProcess.SeparateChannels)
    proc.setWorkingDirectory(str(root))
    env = QProcessEnvironment.systemEnvironment()
    env.insert("A7R3_CAMERA_BACKUP_DIR", str(runtime.camera_backup_root()))
    env.insert("PYTHONIOENCODING", "utf-8")
    env.insert("PYTHONUNBUFFERED", "1")
    proc.setProcessEnvironment(env)
    if exe.is_file():
        proc.start(str(exe), ["--root", str(root)])
    else:
        script = root / "desktop" / "backend" / "sidecar.py"
        proc.start(sys.executable, ["-X", "utf8", str(script), "--root", str(root)])
    return proc


class SidecarWorker(QObject):
    """One-shot call to a worker method; emits log/step and a final result."""

    log = Signal(str)
    step = Signal(dict)
    finished = Signal(dict)
    failed = Signal(str)

    def __init__(self, parent: QObject | None = None, *, timeout_ms: int = 35 * 60 * 1000):
        super().__init__(parent)
        self._proc: QProcess | None = None
        self._buffer = b""
        self._request_id = 0
        self._done = False
        self._method = ""
        self._params: dict[str, Any] = {}
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.timeout.connect(self._on_timeout)
        self._timeout_ms = timeout_ms

    def run(self, method: str, params: dict[str, Any] | None = None, *, timeout_ms: int | None = None) -> None:
        if self._proc is not None and self._proc.state() != QProcess.ProcessState.NotRunning:
            self.failed.emit("已有工作器任务正在运行")
            return
        self._method = method
        self._params = dict(params or {})
        self._request_id += 1
        self._done = False
        self._buffer = b""
        self._timer.start(int(timeout_ms or self._timeout_ms))
        proc = _start_process(self)
        self._proc = proc
        proc.started.connect(self._on_started)
        proc.readyReadStandardOutput.connect(self._on_stdout)
        proc.readyReadStandardError.connect(self._on_stderr)
        proc.errorOccurred.connect(self._on_error)
        proc.finished.connect(self._on_proc_finished)
        self.log.emit(f"[工作器] 启动：{method}")

    def cancel(self) -> None:
        if self._done:
            return
        self._done = True
        self._timer.stop()
        if self._proc is not None:
            try:
                self._proc.kill()
                self._proc.waitForFinished(2000)
            except Exception:
                pass
        self.log.emit("[工作器] 已取消当前操作")

    def _on_started(self) -> None:
        proc = self._proc
        if proc is None or self._done:
            return
        request = {"id": self._request_id, "method": self._method, "params": self._params}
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
            event = msg.get("event")
            data = msg.get("data") or {}
            if event == "log":
                text = str(data.get("line", ""))
                if text:
                    self.log.emit(text)
            elif event == "step":
                self.step.emit(data if isinstance(data, dict) else {})
            return
        if kind != "response" or msg.get("id") != self._request_id:
            return
        if not msg.get("ok"):
            self._fail(str(msg.get("error") or "工作器返回错误"))
            return
        result = msg.get("result") or {}
        code = result.get("exit_code", 0) if isinstance(result, dict) else 0
        if code not in (0, None):
            detail = ""
            failure = result.get("failure") if isinstance(result, dict) else None
            if isinstance(failure, dict):
                detail = "；".join(str(failure.get(k, "")) for k in ("title", "reason", "suggestion") if failure.get(k))
            tail = str((result or {}).get("output_tail") or "").strip()
            pieces = [p for p in (detail, tail.splitlines()[-1] if tail else "") if p]
            self._fail(f"操作失败（退出码 {code}）：" + (" | ".join(pieces) or "详见日志"))
            return
        self._done = True
        self._timer.stop()
        self.finished.emit(result if isinstance(result, dict) else {"value": result})
        self._terminate()

    def _on_stderr(self) -> None:
        proc = self._proc
        if proc is None:
            return
        for line in bytes(proc.readAllStandardError()).decode("utf-8", errors="replace").splitlines():
            if line.strip():
                self.log.emit(f"[stderr] {line.rstrip()}")

    def _on_error(self, error: QProcess.ProcessError) -> None:
        if not self._done and error == QProcess.ProcessError.FailedToStart:
            self._fail("无法启动工作器，请确认应用完整或尝试以管理员身份运行。")

    def _on_proc_finished(self, exit_code: int, _status: QProcess.ExitStatus) -> None:
        self._timer.stop()
        if not self._done:
            self._on_stdout()
            if not self._done:
                self._fail(f"工作器提前退出（退出码 {exit_code}），未收到结果")

    def _on_timeout(self) -> None:
        self._fail("工作器操作超时，请检查设备连接或稍后重试。")

    def _fail(self, message: str) -> None:
        if self._done:
            return
        self._done = True
        self._timer.stop()
        self.log.emit(f"[错误] {message}")
        self.failed.emit(message)
        self._terminate()

    def _terminate(self) -> None:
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


class SidecarSession(QObject):
    """Long-lived sidecar process for receivers (PTP/FTP) that keep state."""

    log = Signal(str)
    response = Signal(int, object, str)  # request_id, result or None, error text
    step = Signal(dict)

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._proc: QProcess | None = None
        self._buffer = b""
        self._next_id = 1
        self._outbox: list[bytes] = []
        self._started = False
        self._stderr_lines: list[str] = []

    def call(self, method: str, params: dict[str, Any] | None = None) -> int:
        rid = self._next_id
        self._next_id += 1
        if self._proc is None or self._proc.state() == QProcess.ProcessState.NotRunning:
            self._start()
        payload = json.dumps({"id": rid, "method": method, "params": params or {}}, ensure_ascii=False) + "\n"
        data = payload.encode("utf-8")
        if self._started and self._proc is not None:
            self._proc.write(data)
        else:
            self._outbox.append(data)
        return rid

    def _start(self) -> None:
        self._started = False
        self._buffer = b""
        self._outbox = []
        proc = _start_process(self)
        self._proc = proc
        proc.started.connect(self._on_started)
        proc.readyReadStandardOutput.connect(self._on_stdout)
        proc.readyReadStandardError.connect(self._on_stderr)
        proc.finished.connect(self._on_finished)

    def _on_started(self) -> None:
        self._started = True
        proc = self._proc
        if proc is not None:
            for data in self._outbox:
                proc.write(data)
            self._outbox.clear()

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
            return
        if not isinstance(msg, dict):
            return
        if msg.get("type") == "event":
            if msg.get("event") == "log":
                text = str((msg.get("data") or {}).get("line", ""))
                if text:
                    self.log.emit(text)
            elif msg.get("event") == "step":
                self.step.emit(msg.get("data") or {})
            return
        if msg.get("type") == "response":
            rid = int(msg.get("id") or 0)
            if not msg.get("ok"):
                self.response.emit(rid, None, str(msg.get("error") or "工作器返回错误"))
                return
            result = msg.get("result") or {}
            code = result.get("exit_code", 0) if isinstance(result, dict) else 0
            if code not in (0, None):
                detail = ""
                failure = result.get("failure") if isinstance(result, dict) else None
                if isinstance(failure, dict):
                    detail = "；".join(str(failure.get(k, "")) for k in ("title", "reason", "suggestion") if failure.get(k))
                tail = str(result.get("output_tail") or "").strip()
                pieces = [p for p in (detail, tail.splitlines()[-1] if tail else "") if p]
                self.response.emit(rid, result, " | ".join(pieces) or f"退出码 {code}")
            else:
                self.response.emit(rid, result, "")

    def _on_stderr(self) -> None:
        proc = self._proc
        if proc is None:
            return
        for line in bytes(proc.readAllStandardError()).decode("utf-8", errors="replace").splitlines():
            if line.strip():
                self.log.emit(f"[stderr] {line.rstrip()}")

    def _on_finished(self, exit_code: int, _status: QProcess.ExitStatus) -> None:
        self._started = False
        for data in list(self._outbox):
            try:
                rid = int(json.loads(data.decode("utf-8")).get("id") or 0)
            except Exception:
                rid = 0
            if rid:
                self.response.emit(rid, None, f"工作器已退出（退出码 {exit_code}）")
        self._outbox.clear()
        if self._proc is not None:
            self._proc.deleteLater()
            self._proc = None

    def is_running(self) -> bool:
        return bool(self._proc is not None and self._proc.state() != QProcess.ProcessState.NotRunning)

    def shutdown(self) -> None:
        """Best-effort: stop receivers, then terminate the sidecar process."""
        proc = self._proc
        if proc is None:
            return
        try:
            if proc.state() != QProcess.ProcessState.NotRunning:
                for method, params in (("ptp", {"action": "stop"}), ("ftp", {"action": "stop"})):
                    rid = self._next_id
                    self._next_id += 1
                    proc.write((json.dumps({"id": rid, "method": method, "params": params}) + "\n").encode("utf-8"))
                proc.waitForBytesWritten(800)
                if not proc.waitForFinished(2000):
                    proc.kill()
                    proc.waitForFinished(1500)
        except Exception:
            pass
        self._proc = None
        self._started = False
