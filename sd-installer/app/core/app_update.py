"""Application self-update: fetch the website manifest, verify and download the new EXE.

The app never silently replaces the running executable. It checks the manifest
automatically, then on user action downloads to %LOCALAPPDATA%\\A7R3SDTool\\updates,
verifies size + SHA-256 and launches the downloaded EXE.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any, Callable

from . import runtime

USER_AGENT = "A7R3-SD-Installer-AppUpdate/1.0"
MAX_EXE_BYTES = 256 * 1024 * 1024


class AppUpdateError(RuntimeError):
    pass


def parse_version(value: str) -> tuple[int, ...]:
    parts = [int(x) for x in re.findall(r"\d+", str(value or ""))]
    return tuple(parts) if parts else (0,)


def _with_sharecode(url: str, manifest_url: str) -> str:
    """WorkBuddy-hosted files require the sharecode query; keep it on resolved URLs."""
    manifest_q = urllib.parse.parse_qs(urllib.parse.urlparse(manifest_url).query)
    code = (manifest_q.get("sharecode") or [""])[0]
    if not code:
        return url
    parsed = urllib.parse.urlparse(url)
    query = urllib.parse.parse_qs(parsed.query)
    if query.get("sharecode"):
        return url
    query["sharecode"] = [code]
    return urllib.parse.urlunparse(parsed._replace(query=urllib.parse.urlencode(query, doseq=True)))


def _fetch_json(url: str, timeout: int = 15) -> dict[str, Any]:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = resp.read(2 * 1024 * 1024 + 1)
    except Exception as exc:
        raise AppUpdateError(f"无法获取更新清单：{exc}") from exc
    if len(data) > 2 * 1024 * 1024:
        raise AppUpdateError("更新清单过大")
    try:
        obj = json.loads(data.decode("utf-8"))
    except Exception as exc:
        raise AppUpdateError(f"更新清单不是有效 JSON：{exc}") from exc
    if not isinstance(obj, dict):
        raise AppUpdateError("更新清单格式错误")
    return obj


def check_for_app_update(manifest_url: str | None = None, *, timeout: int = 15) -> dict[str, Any]:
    url = (manifest_url or runtime.UPDATE_MANIFEST_URL).strip()
    if not url:
        raise AppUpdateError("未配置软件更新清单地址")
    manifest = _fetch_json(url, timeout=timeout)
    latest = str(manifest.get("version") or "").strip()
    if not latest:
        raise AppUpdateError("更新清单缺少 version")
    exe_url = str(manifest.get("exe_url") or "").strip()
    sha = str(manifest.get("sha256") or "").lower().strip()
    size = manifest.get("size_bytes")
    if not exe_url or len(sha) != 64 or any(c not in "0123456789abcdef" for c in sha):
        raise AppUpdateError("更新清单缺少有效的 exe_url/sha256")
    if not isinstance(size, int) or size <= 0 or size > MAX_EXE_BYTES:
        raise AppUpdateError("更新清单的 size_bytes 非法")
    exe_url = urllib.parse.urljoin(url, exe_url)
    exe_url = _with_sharecode(exe_url, url)
    current = runtime.APP_VERSION
    available = parse_version(latest) > parse_version(current)
    website = str(manifest.get("website") or runtime.WEBSITE_URL)
    return {
        "available": available,
        "current": current,
        "latest": latest,
        "exe_url": exe_url,
        "sha256": sha,
        "size_bytes": size,
        "notes": str(manifest.get("notes") or ""),
        "website": website,
        "manifest_url": url,
    }


def download_update(
    info: dict[str, Any],
    dest_dir: str | Path | None = None,
    *,
    timeout: int = 60,
    progress: Callable[[int, int], None] | None = None,
) -> dict[str, Any]:
    url = str(info.get("exe_url") or "")
    sha = str(info.get("sha256") or "").lower()
    size = int(info.get("size_bytes") or 0)
    latest = str(info.get("latest") or "new")
    if not url or len(sha) != 64 or size <= 0 or size > MAX_EXE_BYTES:
        raise AppUpdateError("更新信息不完整")
    dest = Path(dest_dir) if dest_dir else (runtime.data_dir() / "updates")
    dest.mkdir(parents=True, exist_ok=True)
    safe_version = re.sub(r"[^A-Za-z0-9_.-]+", "-", latest).strip("-.") or "new"
    out = dest / f"A7R3-SD-Installer-v{safe_version}.exe"
    part = out.with_name(out.name + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    h = hashlib.sha256()
    done = 0
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp, part.open("wb") as fh:
            total = int(resp.headers.get("Content-Length") or size)
            while True:
                chunk = resp.read(1024 * 1024)
                if not chunk:
                    break
                done += len(chunk)
                if done > MAX_EXE_BYTES:
                    raise AppUpdateError("下载文件超过大小上限")
                h.update(chunk)
                fh.write(chunk)
                if progress:
                    try:
                        progress(done, total)
                    except Exception:
                        pass
    except AppUpdateError:
        part.unlink(missing_ok=True)
        raise
    except Exception as exc:
        part.unlink(missing_ok=True)
        raise AppUpdateError(f"下载新版本失败：{exc}") from exc
    if done != size:
        part.unlink(missing_ok=True)
        raise AppUpdateError(f"下载大小不符：{done} ≠ {size}")
    if h.hexdigest().lower() != sha:
        part.unlink(missing_ok=True)
        raise AppUpdateError("新版本 SHA-256 校验失败，已删除下载文件")
    part.replace(out)
    return {"path": str(out), "sha256": sha, "size_bytes": size, "latest": latest}
