"""Reserved client/API contract for a future online LUT repository.

Expected server API (v1)
------------------------
GET {base}/api/v1/lut/packs
    -> {"schema": 1, "packs": [
          {"id": "my-pack", "name": "My Pack", "author": "...",
           "description": "...", "version": "1.0",
           "format": "zplook" | "cube",
           "download_url": "/files/my-pack.zplook" | "https://...",
           "sha256": "<64 hex>", "size_bytes": 12345,
           "source": "std" | "slog2" | "slog3" | "hlg" (cube only),
           "tags": ["..."], "looks_count": 12, "updated_at": "..."}
       ]}

The client verifies SHA-256/size and the file magic before exposing a
downloaded pack to the LUT workbench. No repository is enabled by default;
the UI only calls this client when the user enters a base URL and clicks
"检查仓库".  Environment override: A7R3_LUT_REPO_URL.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

from .lut_tools import MAX_PACK_BYTES, ZPLOOK_MAGIC, validate_zplook

MAX_MANIFEST_BYTES = 2 * 1024 * 1024
MAX_DOWNLOAD_BYTES = 64 * 1024 * 1024
USER_AGENT = "A7R3-SD-Installer-LUT-Repo/1.0"


class LutRepoError(RuntimeError):
    pass


def _normalise_base(base_url: str) -> str:
    url = (base_url or "").strip()
    if not url:
        raise LutRepoError("未配置在线 LUT 仓库地址")
    parsed = urllib.parse.urlparse(url)
    if parsed.scheme not in ("http", "https") or not parsed.netloc:
        raise LutRepoError("在线 LUT 仓库地址必须是 http(s) URL")
    return url.rstrip("/")


def _request_bytes(url: str, *, timeout: int = 15, max_bytes: int = MAX_MANIFEST_BYTES) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "*/*"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            length = resp.headers.get("Content-Length")
            if length and length.isdigit() and int(length) > max_bytes:
                raise LutRepoError(f"远程文件过大：{int(length)} 字节")
            data = resp.read(max_bytes + 1)
    except LutRepoError:
        raise
    except urllib.error.HTTPError as exc:
        raise LutRepoError(f"仓库返回 HTTP {exc.code}") from exc
    except Exception as exc:
        raise LutRepoError(f"无法连接 LUT 仓库：{exc}") from exc
    if len(data) > max_bytes:
        raise LutRepoError(f"远程文件超过大小上限（{max_bytes} 字节）")
    return data


class LutRepositoryClient:
    def __init__(self, base_url: str, *, timeout: int = 15):
        self.base_url = _normalise_base(base_url)
        self.timeout = timeout

    @classmethod
    def from_environment(cls, explicit: str = "") -> "LutRepositoryClient | None":
        url = (explicit or os.environ.get("A7R3_LUT_REPO_URL", "")).strip()
        return cls(url) if url else None

    def list_packs(
        self,
        query: str = "",
        *,
        source: str = "",
        tag: str = "",
        sort: str = "",
        page: int | None = None,
        page_size: int | None = None,
    ) -> list[dict[str, Any]]:
        url = f"{self.base_url}/api/v1/lut/packs"
        params: dict[str, Any] = {}
        if query.strip():
            params["q"] = query.strip()
        if source.strip():
            params["source"] = source.strip()
        if tag.strip():
            params["tag"] = tag.strip()
        if sort.strip():
            params["sort"] = sort.strip()
        if page is not None:
            params["page"] = int(page)
        if page_size is not None:
            params["page_size"] = int(page_size)
        if params:
            url += "?" + urllib.parse.urlencode(params)
        data = _request_bytes(url, timeout=self.timeout)
        try:
            payload = json.loads(data.decode("utf-8"))
        except Exception as exc:
            raise LutRepoError(f"仓库清单不是有效 JSON：{exc}") from exc
        if not isinstance(payload, dict) or not isinstance(payload.get("packs"), list):
            raise LutRepoError("仓库清单格式错误：缺少 packs 数组")
        packs: list[dict[str, Any]] = []
        for raw in payload["packs"]:
            if not isinstance(raw, dict):
                continue
            pack_id = str(raw.get("id") or "").strip()
            name = str(raw.get("name") or pack_id).strip()
            fmt = str(raw.get("format") or "zplook").lower()
            dl = str(raw.get("download_url") or "").strip()
            sha = str(raw.get("sha256") or "").lower().strip()
            size = raw.get("size_bytes")
            if not pack_id or not name or fmt not in ("zplook", "cube"):
                continue
            if not dl or len(sha) != 64 or any(c not in "0123456789abcdef" for c in sha):
                continue
            if not isinstance(size, int) or size <= 0 or size > MAX_DOWNLOAD_BYTES:
                continue
            source = str(raw.get("source") or "std").lower()
            if source not in ("std", "slog2", "slog3", "hlg"):
                source = "std"
            packs.append({
                "id": pack_id,
                "name": name,
                "author": str(raw.get("author") or ""),
                "description": str(raw.get("description") or ""),
                "version": str(raw.get("version") or ""),
                "format": fmt,
                "download_url": urllib.parse.urljoin(self.base_url + "/", dl),
                "sha256": sha,
                "size_bytes": size,
                "source": source,
                "tags": [str(t) for t in (raw.get("tags") or []) if isinstance(t, (str, int))][:16],
                "category": str(raw.get("category") or ""),
                "preview_url": str(raw.get("preview_url") or ""),
                "original_download_url": str(raw.get("original_download_url") or ""),
                "looks_count": raw.get("looks_count"),
                "download_count": int(raw.get("download_count") or 0),
                "updated_at": str(raw.get("updated_at") or ""),
            })
        return packs

    def list_all_packs(
        self,
        query: str = "",
        *,
        source: str = "",
        tag: str = "",
        sort: str = "",
        page_size: int = 48,
        max_packs: int = 5000,
    ) -> list[dict[str, Any]]:
        """Fetch every page from GET /lut/packs (the server caps page_size at 48).

        The repository's list endpoint defaults to page_size=24; using only
        list_packs() therefore shows just the newest 24 packs on the desktop.
        This helper follows pages until a short/empty page, de-duplicates by
        pack id and returns the complete list for local search/filter/sort.
        """
        size = max(1, min(48, int(page_size)))
        if max_packs <= 0:
            raise LutRepoError("max_packs 必须大于 0")
        packs: list[dict[str, Any]] = []
        seen: set[str] = set()
        page = 1
        while len(packs) < max_packs:
            batch = self.list_packs(query, source=source, tag=tag, sort=sort,
                                    page=page, page_size=size)
            if not batch:
                break
            for pack in batch:
                key = str(pack.get("id") or "")
                if key and key in seen:
                    continue
                if key:
                    seen.add(key)
                packs.append(pack)
                if len(packs) >= max_packs:
                    break
            if len(batch) < size:
                break
            page += 1
        return packs

    def download_pack(self, pack: dict[str, Any], dest_dir: str | Path) -> dict[str, Any]:
        fmt = str(pack.get("format") or "zplook").lower()
        if fmt not in ("zplook", "cube"):
            raise LutRepoError(f"不支持的包格式：{fmt}")
        sha = str(pack.get("sha256") or "").lower()
        size = int(pack.get("size_bytes") or 0)
        if len(sha) != 64 or any(c not in "0123456789abcdef" for c in sha):
            raise LutRepoError("仓库条目缺少有效的 sha256")
        if size <= 0 or size > MAX_DOWNLOAD_BYTES:
            raise LutRepoError("仓库条目大小非法")
        url = str(pack.get("download_url") or "")
        parsed = urllib.parse.urlparse(url)
        if parsed.scheme not in ("http", "https") or not parsed.netloc:
            raise LutRepoError("仓库条目的下载地址非法")
        data = _request_bytes(url, timeout=max(self.timeout, 30), max_bytes=MAX_DOWNLOAD_BYTES)
        if len(data) != size:
            raise LutRepoError(f"下载大小不符：{len(data)} ≠ {size}")
        if hashlib.sha256(data).hexdigest().lower() != sha:
            raise LutRepoError("下载文件 SHA-256 校验失败")
        if fmt == "zplook" and (len(data) < len(ZPLOOK_MAGIC) or data[:len(ZPLOOK_MAGIC)] != ZPLOOK_MAGIC):
            raise LutRepoError("下载文件不是有效的 ZPLOOK01 包")
        if fmt == "cube":
            text = data[:65536].decode("utf-8", errors="ignore")
            if "LUT_3D_SIZE" not in text:
                raise LutRepoError("下载文件不是有效的 3D .cube LUT")
        safe_id = re.sub(r"[^A-Za-z0-9_.-]+", "-", str(pack.get("id") or "lut-pack")).strip("-.") or "lut-pack"
        dest = Path(dest_dir)
        dest.mkdir(parents=True, exist_ok=True)
        suffix = ".zplook" if fmt == "zplook" else ".cube"
        out = dest / (safe_id + suffix)
        tmp = out.with_name(out.name + ".part")
        tmp.write_bytes(data)
        tmp.replace(out)
        result = {
            "path": str(out),
            "format": fmt,
            "size_bytes": size,
            "sha256": sha,
            "id": pack.get("id"),
            "name": pack.get("name"),
            "source": pack.get("source") or "std",
        }
        if fmt == "zplook":
            result.update(validate_zplook(out))
        return result
