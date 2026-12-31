#!/usr/bin/env python3
"""Live, read-only camera status check through the frozen official worker.

Calls only persistent_entry(action=check) with approved_flash=false. The
worker's upstream guard temporarily switches the Windows USB driver, enters
Service Mode, reads status, and restores drivers. No flash writes.
Run elevated.
"""
from __future__ import annotations

import argparse
import json
import os
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--worker", type=Path, default=APP_DIR / "build" / "runtime" / "worker" / "a7r3-sidecar.exe")
    ap.add_argument("--root", type=Path, default=APP_DIR / "build" / "runtime" / "repo")
    ap.add_argument("--timeout", type=float, default=300.0)
    ap.add_argument("--result", type=Path, default=APP_DIR / "build" / "live-camera-readonly-check.json")
    args = ap.parse_args()
    worker = args.worker.resolve()
    root = args.root.resolve()
    if not worker.is_file() or not (root / "tools" / "install_persistent_entry.py").is_file():
        print(f"[FAIL] worker or root missing: {worker} / {root}")
        return 2
    env = os.environ.copy()
    env["A7R3_CAMERA_BACKUP_DIR"] = str(APP_DIR / "build" / "live-check-camera-dump")
    env["PYTHONIOENCODING"] = "utf-8"
    env["PYTHONUNBUFFERED"] = "1"
    proc = subprocess.Popen(
        [str(worker), "--root", str(root)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        cwd=str(root), env=env, text=True, encoding="utf-8", errors="replace", bufsize=1,
    )
    lines: "queue.Queue[str]" = queue.Queue()

    def pump(stream, prefix: str) -> None:
        try:
            for line in iter(stream.readline, ""):
                lines.put(prefix + line.rstrip())
        finally:
            stream.close()

    threading.Thread(target=pump, args=(proc.stdout, ""), daemon=True).start()
    threading.Thread(target=pump, args=(proc.stderr, "[stderr] "), daemon=True).start()

    result_payload = None
    errors = []
    prints = []

    def consume(deadline: float) -> None:
        while time.monotonic() < deadline:
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                if proc.poll() is not None and lines.empty():
                    raise RuntimeError(f"worker exited early (code {proc.returncode})")
                continue
            if line.startswith("[stderr] "):
                print(line, flush=True)
                continue
            try:
                msg = json.loads(line)
            except json.JSONDecodeError:
                print(line, flush=True)
                continue
            if not isinstance(msg, dict):
                continue
            kind = msg.get("type")
            if kind == "event":
                event = msg.get("event")
                data = msg.get("data") or {}
                if event == "log":
                    text = str(data.get("line", ""))
                    prints.append(text)
                    print(text, flush=True)
                elif event == "ready":
                    methods = data.get("methods") or []
                    print("[ready] " + ", ".join(methods), flush=True)
                    if "persistent_entry" not in methods:
                        raise RuntimeError("worker has no persistent_entry method")
                    assert proc.stdin is not None
                    request = {"id": 1, "method": "persistent_entry", "params": {
                        "action": "check", "approved_flash": False,
                    }}
                    proc.stdin.write(json.dumps(request, ensure_ascii=False) + "\n")
                    proc.stdin.flush()
            elif kind == "response" and msg.get("id") == 1:
                return msg

    deadline = time.monotonic() + args.timeout
    response = None
    try:
        response = consume(deadline)
    except Exception as exc:
        errors.append(f"{type(exc).__name__}: {exc}")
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

    payload = {
        "mode": "READ_ONLY_CAMERA_STATUS_VIA_FROZEN_WORKER",
        "response": response,
        "errors": errors,
        "log_lines": prints,
        "worker": str(worker),
        "root": str(root),
        "checked_at": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
    }
    args.result.parent.mkdir(parents=True, exist_ok=True)
    args.result.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    ok = bool(response and response.get("ok") and (response.get("result") or {}).get("exit_code") == 0)
    print(f"LIVE_CAMERA_READONLY_CHECK={'OK' if ok else 'FAILED'}")
    if not ok:
        print(json.dumps({"response": response, "errors": errors, "last_logs": prints[-12:]},
                         ensure_ascii=False, indent=2))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
