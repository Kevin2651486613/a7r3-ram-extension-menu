from __future__ import annotations

import json
import os
import queue
import subprocess
import threading
import time
from pathlib import Path
from typing import Any

from . import runtime


def run_worker_selftest(timeout: float = 40.0) -> dict[str, Any]:
    """Read-only check of the bundled payload and frozen camera worker.

    Allowed calls: ping, check_env, and persistent_entry with an invalid
    action (rejected before any camera/USB access). No flash action is ever
    invoked by this self-test.
    """
    result: dict[str, Any] = {
        "ok": False, "steps": [], "errors": [],
        "runtime_root": str(runtime.runtime_root()),
        "worker": str(runtime.worker_executable()),
    }
    exe = runtime.worker_executable()
    root = runtime.worker_root()
    if not exe.is_file():
        result["errors"].append(f"worker missing: {exe}")
        return result
    if not (root / "tools" / "install_persistent_entry.py").is_file():
        result["errors"].append(f"worker root incomplete: {root}")
        return result

    backup_dir = runtime.camera_backup_root()
    backup_dir.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["A7R3_CAMERA_BACKUP_DIR"] = str(backup_dir)
    env["PYTHONIOENCODING"] = "utf-8"
    env["PYTHONUNBUFFERED"] = "1"
    try:
        proc = subprocess.Popen(
            [str(exe), "--root", str(root)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            cwd=str(root), env=env, text=True, encoding="utf-8", errors="replace", bufsize=1,
        )
    except Exception as exc:
        result["errors"].append(f"could not start worker: {exc}")
        return result
    lines: "queue.Queue[str]" = queue.Queue()

    def pump(stream, prefix: str) -> None:
        try:
            for line in iter(stream.readline, ""):
                lines.put(prefix + line.rstrip())
        finally:
            stream.close()

    threading.Thread(target=pump, args=(proc.stdout, ""), daemon=True).start()
    threading.Thread(target=pump, args=(proc.stderr, "[stderr] "), daemon=True).start()

    def wait_for_number(request_id: int, timeout_sec: float) -> dict[str, Any]:
        deadline = time.monotonic() + timeout_sec
        while time.monotonic() < deadline:
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                if proc.poll() is not None:
                    raise RuntimeError(f"worker exited early with code {proc.returncode}")
                continue
            if line.startswith("[stderr] "):
                if line.strip() != "[stderr]":
                    result["steps"].append(line[:600])
                continue
            try:
                msg = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(msg, dict) and msg.get("type") == "response" and msg.get("id") == request_id:
                return msg
        raise TimeoutError(f"worker response {request_id} timed out")

    def wait_ready(timeout_sec: float) -> dict[str, Any]:
        deadline = time.monotonic() + timeout_sec
        while time.monotonic() < deadline:
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                if proc.poll() is not None:
                    raise RuntimeError(f"worker exited early with code {proc.returncode}")
                continue
            if line.startswith("[stderr] "):
                continue
            try:
                msg = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(msg, dict) and msg.get("type") == "event" and msg.get("event") == "ready":
                return msg
        raise TimeoutError("worker ready event timed out")

    try:
        assert proc.stdin is not None
        ready = wait_ready(timeout)
        methods = (ready.get("data") or {}).get("methods") or []
        if "persistent_entry" not in methods:
            raise RuntimeError("worker is missing persistent_entry method")
        result["steps"].append("worker ready: " + ", ".join(methods))

        proc.stdin.write(json.dumps({"id": 1, "method": "ping", "params": {}}) + "\n")
        proc.stdin.flush()
        resp = wait_for_number(1, timeout)
        if not resp.get("ok") or not (resp.get("result") or {}).get("pong"):
            raise RuntimeError(f"ping failed: {resp}")
        result["steps"].append("ping ok")

        proc.stdin.write(json.dumps({"id": 2, "method": "check_env", "params": {}}) + "\n")
        proc.stdin.flush()
        resp = wait_for_number(2, timeout)
        env_items = (resp.get("result") or {}).get("items") or []
        bad = [i for i in env_items if not i.get("ok")]
        if not resp.get("ok") or bad:
            raise RuntimeError(f"check_env failed: {bad or resp}")
        result["steps"].append(f"check_env ok ({len(env_items)} items)")

        # Invalid persistent_entry action: rejected inside upstream before
        # opening a camera session. This validates the flash-path plumbing
        # without sending any write or service-mode command.
        proc.stdin.write(json.dumps({
            "id": 3, "method": "persistent_entry", "params": {"action": "selftest-no-op-invalid"},
        }) + "\n")
        proc.stdin.flush()
        resp = wait_for_number(3, timeout)
        sub = resp.get("result") or {}
        if not resp.get("ok") or sub.get("exit_code") != 2:
            raise RuntimeError(f"invalid-action guard did not reject as expected: {resp}")
        result["steps"].append("persistent_entry guard rejected invalid action before hardware access")
        result["ok"] = True
    except Exception as exc:
        result["errors"].append(f"{type(exc).__name__}: {exc}")
    finally:
        try:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=3)
        except Exception:
            pass
    return result
