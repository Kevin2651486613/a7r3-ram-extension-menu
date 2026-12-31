#!/usr/bin/env python3
"""Read-only smoke test of the frozen camera worker JSON-lines protocol.

Never performs a flash action. It only calls ping, check_env and an invalid
persistent_entry action that upstream rejects before opening any camera.
"""
from __future__ import annotations

import json
import os
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
RUNTIME = APP_DIR / "build" / "runtime"
EXE = RUNTIME / "worker" / "a7r3-sidecar.exe"
ROOT = RUNTIME / "repo"


def main() -> int:
    if not EXE.is_file():
        raise SystemExit(f"frozen worker missing: {EXE}")
    env = os.environ.copy()
    env["A7R3_CAMERA_BACKUP_DIR"] = str(APP_DIR / "build" / "frozen-worker-backups")
    env["PYTHONIOENCODING"] = "utf-8"
    proc = subprocess.Popen(
        [str(EXE), "--root", str(ROOT)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        cwd=str(ROOT), env=env, text=True, encoding="utf-8", errors="replace", bufsize=1,
    )
    lines: "queue.Queue[str]" = queue.Queue()

    def pump(stream, prefix: str) -> None:
        for line in iter(stream.readline, ""):
            lines.put(prefix + line.rstrip())
        stream.close()

    threading.Thread(target=pump, args=(proc.stdout, ""), daemon=True).start()
    threading.Thread(target=pump, args=(proc.stderr, "[stderr] "), daemon=True).start()

    def wait_for(pred, timeout=30.0) -> str:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                if proc.poll() is not None:
                    raise RuntimeError(f"worker exited early: {proc.returncode}")
                continue
            if line.startswith("[stderr] "):
                print(line)
                continue
            if pred(line):
                return line
        raise TimeoutError("timed out waiting for worker response")

    assert proc.stdin is not None
    ready = json.loads(wait_for(lambda l: '"event": "ready"' in l))
    methods = ready["data"]["methods"]
    print("ready methods:", ", ".join(methods))
    assert "persistent_entry" in methods
    assert "check_env" in methods

    proc.stdin.write(json.dumps({"id": 1, "method": "ping", "params": {}}) + "\n")
    proc.stdin.flush()
    resp = json.loads(wait_for(lambda l: '"id": 1' in l))
    print("ping:", resp["result"])
    assert resp["ok"] and resp["result"]["pong"] is True

    proc.stdin.write(json.dumps({"id": 2, "method": "check_env", "params": {}}) + "\n")
    proc.stdin.flush()
    resp = json.loads(wait_for(lambda l: '"id": 2' in l))
    env_items = resp["result"]["items"]
    for item in env_items:
        print(("OK  " if item["ok"] else "BAD ") + item["name"] + " — " + item["detail"])
    assert all(item["ok"] for item in env_items), [i for i in env_items if not i["ok"]]

    proc.stdin.write(json.dumps({
        "id": 3, "method": "persistent_entry", "params": {"action": "invalid-no-op"},
    }) + "\n")
    proc.stdin.flush()
    resp = json.loads(wait_for(lambda l: '"id": 3' in l))
    assert resp["ok"] and resp["result"]["exit_code"] == 2
    print("invalid persistent action rejected as expected:", resp["result"]["output_tail"])
    print("FROZEN_WORKER_OK")
    proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
