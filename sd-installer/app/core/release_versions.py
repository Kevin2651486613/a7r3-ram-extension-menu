"""Upstream memory-injection plugin release management.

The upstream repository publishes each memory-injection build as a GitHub
Release asset (``demo_native_tab7_ram.so``, installed on the camera SD card as
``A7R3EXT/PLUGIN.SO``) together with matching kernel/LUT companions.

This module:
* lists stable releases (``vX.Y``) and lets the user pick a version manually;
* accepts both legacy asset names (demo_native_tab7_ram.so / a7r3_fl4.ko) and
  current GitHub Release names (PLUGIN.SO / FL4.KO);
* verifies downloaded assets using the size + SHA-256 published by GitHub's
  Release API (plus pinned hashes for known releases and ARM ELF checks);
* applies a release's assets to the *private* upstream payload overlay only;
* defaults to the newest stable release bundled at build time (v3.6.0), and
  whenever GitHub is reachable automatically moves to the newest stable
  release; when offline it keeps using the last successfully applied release.

Nothing here writes an SD card or touches the camera.
"""
from __future__ import annotations

import hashlib
import base64
import json
import os
import re
import shutil
import struct
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from .sd_manager import load_payload

REPO = "Kevin2651486613/a7r3-ram-extension-menu"
RELEASES_API_URL = f"https://api.github.com/repos/{REPO}/releases?per_page=100"
RELEASE_DOWNLOAD_BASE = f"https://github.com/{REPO}/releases/download"
CACHE_SECONDS = 3600
CATALOG_SCHEMA = 2  # v2: assets carry a repo-verified "path" (dynamic name mapping)
REQUEST_HEADERS = {
    "User-Agent": "A7R3-SD-Installer-updater/0.3",
    "Accept": "application/vnd.github+json",
    "X-GitHub-Api-Version": "2022-11-28",
}

# Fallback when no bundled payload/cached catalog is available. The build
# script bundles the newest stable GitHub release at build time; this constant
# is updated to the current latest stable release.
DEFAULT_VERSION = "3.6.1"
MIN_SELECTABLE = (3, 2)
AUTO_UPGRADE_MIN = (3, 4)
AUTO_SKIP_VERSIONS = {(3, 3)}  # still manually selectable; just not auto-selected

# Legacy release asset names (v3.2-v3.4) -> SD card payload path. Newer releases
# are mapped dynamically: release asset SHA-256 is compared with the files in
# upstream's sd_card/ tree at that release tag, so renamed assets are discovered
# automatically without hard-coding their names.
PLUGIN_PAYLOAD_PATH = "A7R3EXT/PLUGIN.SO"
ASSET_TO_PAYLOAD = {
    "demo_native_tab7_ram.so": "A7R3EXT/PLUGIN.SO",
    "a7r3_fl4.ko": "A7R3EXT/FL4.KO",
    "a7r3_lut_probe.ko": "A7R3EXT/LUT_PRB.KO",
    "a7r3_dma.ko": "A7R3EXT/A7R3_DMA.KO",
    "default-18.bin": "LUT/default-18.bin",
    "a7r3-log-rec709.zplook": "LUT/a7r3-log-rec709.zplook",
}
REQUIRED_ASSET = "demo_native_tab7_ram.so"
_ASSET_ORDER = {name: i for i, name in enumerate(ASSET_TO_PAYLOAD)}


def _is_plugin_path(path: str | None) -> bool:
    p = str(path or "").replace("\\", "/").upper()
    return p == PLUGIN_PAYLOAD_PATH.upper() or (p.startswith("A7R3EXT/") and p.endswith(".SO"))


def _looks_like_payload_asset(name: str) -> bool:
    """Release assets worth matching against upstream's sd_card/ payload."""
    return str(name).lower().endswith((".so", ".ko", ".bin", ".zplook", ".zpl"))


def is_plugin_asset(asset_name: str) -> bool:
    """Legacy helper: true for historical main-plugin asset names."""
    return ASSET_TO_PAYLOAD.get(str(asset_name)) == PLUGIN_PAYLOAD_PATH


def asset_path(asset: dict[str, Any]) -> str:
    """SD-card destination for a release asset (dynamic path, else legacy map)."""
    return str(asset.get("path") or ASSET_TO_PAYLOAD.get(str(asset.get("name") or "")) or "")


def plugin_asset(rel: dict[str, Any]) -> dict[str, Any] | None:
    assets = rel.get("assets") or []
    preferred = next((a for a in assets if str(asset_path(a)).upper() == PLUGIN_PAYLOAD_PATH.upper()), None)
    if preferred is not None:
        return preferred
    return next((a for a in assets if _is_plugin_path(asset_path(a))), None)

# Pinned from the GitHub Releases API on 2026-12-29. These are the releases
# whose hashes we know and are allowed to select/auto-upgrade with.
_PINNED_META = {
    "3.2": {
        "tag": "v3.2",
        "name": "v3.2 — 原生 640×320 回放示波器套件 / 1080p 4:2:2 / 录制红框 / EV 拨盘替代 / 5GHz 高清图传 / PP-Log 校准",
        "published_at": "2026-12-13T17:29:49Z",
    },
    "3.3": {
        "tag": "v3.3",
        "name": "v3.3 — 机内双重曝光 / 环形快捷菜单重做 / 模块解耦可定制构建 / 一键注入固化升级",
        "published_at": "2026-12-22T17:43:50Z",
    },
    "3.4": {
        "tag": "v3.4",
        "name": "v3.4 — USB 3.0 PTP RAW 直出 / 原生 4:3 修复 (#25 #26) / 白平衡增强",
        "published_at": "2026-12-26T14:09:27Z",
    },
}
# version -> legacy asset name -> (size, sha256).
_PINNED_ASSETS = {
    "3.2": {
        "demo_native_tab7_ram.so": (438032, "a5bdba1726c66b4b2796d9650f3538b8cacc96810ed7b7e4d33286229c97ce09"),
        "a7r3_fl4.ko": (39084, "db94ba00afc3d8ba41af422e2ccfc12d14cc8d6a1ce0b9a3024fb4f59f26a6a7"),
        "a7r3_lut_probe.ko": (6380, "3346b620f554524ea9ef9adfb043af97f35864dbac1bc8c9dea3b79461c4f147"),
        "default-18.bin": (38832, "10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f"),
        "a7r3-log-rec709.zplook": (18256, "3a8123155be4db52a06dea03e0f625c84a107ab94feac59ca5c4038ecc3b9eaa"),
    },
    "3.3": {
        "demo_native_tab7_ram.so": (671796, "429d68701384f88208c130ffb704572a218e6857b31caa01c1899f7c1bb2b0d7"),
        "a7r3_fl4.ko": (40800, "bbeb36891131f3c6e727cbeaaf07aed9db117c036f47ce2aa290df5c92d08cf2"),
        "a7r3_lut_probe.ko": (6380, "3346b620f554524ea9ef9adfb043af97f35864dbac1bc8c9dea3b79461c4f147"),
        "default-18.bin": (38832, "10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f"),
        "a7r3-log-rec709.zplook": (18256, "3a8123155be4db52a06dea03e0f625c84a107ab94feac59ca5c4038ecc3b9eaa"),
    },
    "3.4": {
        "demo_native_tab7_ram.so": (893396, "8ba4197c74916834d18aff0425644ec8675b5e0e8d257dcb92732f6b029d2bac"),
        "a7r3_fl4.ko": (46304, "b87a5b9e8e43215d8c96152485658bbb23203420241d30844a4f05682ef9f143"),
        "a7r3_lut_probe.ko": (6380, "3346b620f554524ea9ef9adfb043af97f35864dbac1bc8c9dea3b79461c4f147"),
        "a7r3_dma.ko": (10512, "509616becf13c3ae17f609e8c7899ee8a5f1294f5874c44f1288e6bce4e61840"),
        "default-18.bin": (38832, "10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f"),
        "a7r3-log-rec709.zplook": (18256, "3a8123155be4db52a06dea03e0f625c84a107ab94feac59ca5c4038ecc3b9eaa"),
    },
}


class ReleaseVersionError(RuntimeError):
    """Release lookup/download/apply failed; the previous payload stays intact."""


# --------------------------------------------------------------------------- utils
def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: str | os.PathLike[str]) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for block in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def now_iso() -> str:
    return datetime.now().astimezone().isoformat(timespec="seconds")


def parse_version(value: str) -> tuple[int, int, int] | None:
    m = re.fullmatch(r"v?(\d+)\.(\d+)(?:\.(\d+))?", str(value).strip())
    if not m:
        return None
    return (int(m.group(1)), int(m.group(2)), int(m.group(3) or 0))


def version_text(t: tuple[int, int, int]) -> str:
    return f"{t[0]}.{t[1]}" if t[2] == 0 else f"{t[0]}.{t[1]}.{t[2]}"


def _asset_url(tag: str, name: str) -> str:
    return f"{RELEASE_DOWNLOAD_BASE}/{tag}/{name}"


def pinned_release(version: str) -> dict[str, Any]:
    meta = _PINNED_META[version]
    tag = meta["tag"]
    assets = [
        {"name": name, "path": ASSET_TO_PAYLOAD[name], "size": size, "sha256": sha,
         "url": _asset_url(tag, name)}
        for name, (size, sha) in _PINNED_ASSETS[version].items()
    ]
    return {"tag": tag, "version": version, "name": meta["name"],
            "published_at": meta["published_at"], "assets": _sort_assets(assets)}


def _sort_assets(assets: list[dict[str, Any]]) -> list[dict[str, Any]]:
    return sorted(assets, key=lambda a: (
        asset_path(a), _ASSET_ORDER.get(str(a.get("name") or ""), 99), str(a.get("name") or "")))


def normalize_release(raw: dict[str, Any]) -> dict[str, Any] | None:
    """Normalize a GitHub Releases API object; ignore drafts/prereleases/non vX.Y.

    Legacy asset names (v3.2-v3.4) get their SD-card path immediately. Newer
    releases keep payload-like assets (even with renamed files) so their
    SHA-256 can be matched against upstream's sd_card/ tree afterwards.
    """
    if not isinstance(raw, dict) or raw.get("draft") or raw.get("prerelease"):
        return None
    tag = str(raw.get("tag_name") or "").strip()
    parsed = parse_version(tag)
    if parsed is None:
        return None
    version = version_text(parsed)
    assets: list[dict[str, Any]] = []
    seen_names: set[str] = set()
    for item in raw.get("assets") or []:
        if not isinstance(item, dict):
            continue
        name = str(item.get("name") or "")
        if not name or name in seen_names:
            continue
        seen_names.add(name)
        path = ASSET_TO_PAYLOAD.get(name, "")
        if not path and not _looks_like_payload_asset(name):
            continue
        size = int(item.get("size") or 0)
        digest = str(item.get("digest") or "")
        sha = digest[7:].strip().lower() if digest.startswith("sha256:") else ""
        pinned = _PINNED_ASSETS.get(version, {}).get(name)
        if pinned is not None:
            if not sha:
                sha = pinned[1]
            if not size:
                size = pinned[0]
        url = str(item.get("browser_download_url") or _asset_url(tag, name))
        asset = {"name": name, "size": size, "sha256": sha, "url": url}
        if path:
            asset["path"] = path
        assets.append(asset)
    return {"tag": tag, "version": version, "name": str(raw.get("name") or tag),
            "published_at": str(raw.get("published_at") or ""), "assets": _sort_assets(assets)}


def _canonical_release(item: dict[str, Any]) -> dict[str, Any] | None:
    if not isinstance(item, dict):
        return None
    if "tag_name" in item:
        return normalize_release(item)
    tag = str(item.get("tag") or "").strip()
    parsed = parse_version(tag)
    if parsed is None:
        return None
    version = version_text(parsed)
    assets: list[dict[str, Any]] = []
    seen_paths: set[str] = set()
    for a in item.get("assets") or []:
        if not isinstance(a, dict):
            continue
        name = str(a.get("name") or "")
        name = str(name)
        if not name:
            continue
        path = str(a.get("path") or ASSET_TO_PAYLOAD.get(name) or "")
        if not path or path in seen_paths:
            continue
        seen_paths.add(path)
        size = int(a.get("size") or 0)
        sha = str(a.get("sha256") or "").lower()
        pinned = _PINNED_ASSETS.get(version, {}).get(name)
        if pinned is not None:
            if not sha:
                sha = pinned[1]
            if not size:
                size = pinned[0]
        url = str(a.get("url") or _asset_url(tag, name))
        assets.append({"name": name, "path": path, "size": size, "sha256": sha, "url": url})
    return {"tag": tag, "version": version, "name": str(item.get("name") or tag),
            "published_at": str(item.get("published_at") or ""), "assets": _sort_assets(assets)}


def _canonicalize_list(items: Any) -> list[dict[str, Any]]:
    out: dict[str, dict[str, Any]] = {}
    if isinstance(items, dict):
        items = items.get("releases")
    for item in items or []:
        rel = _canonical_release(item)
        if rel and rel["version"] not in out:
            out[rel["version"]] = rel
    # Keep the v3.3 row visible in the selector even if a cached or filtered
    # list does not contain it.
    if "3.3" not in out:
        out["3.3"] = pinned_release("3.3")
    return sorted(out.values(), key=lambda r: parse_version(r["tag"]) or (0, 0, 0), reverse=True)


def fallback_catalog() -> list[dict[str, Any]]:
    return _canonicalize_list([pinned_release(v) for v in ("3.2", "3.3", "3.4")])


def describe_release(rel: dict[str, Any]) -> dict[str, Any]:
    """Return a copy with policy fields used by the UI and auto-updater."""
    out = dict(rel)
    parsed = parse_version(str(rel.get("tag") or rel.get("version") or ""))
    version = version_text(parsed) if parsed else str(rel.get("version") or "")
    assets = rel.get("assets") or []
    plugin = plugin_asset(rel)
    has_plugin = bool(plugin and plugin.get("size") and plugin.get("sha256"))
    missing_digest = any(not a.get("sha256") or not a.get("size") for a in assets)
    if parsed is None or parsed < MIN_SELECTABLE:
        out.update(blocked=False, block_reason="", selectable=False, auto_target=False,
                   policy_status="too_old", policy_label="旧版本（不支持切换）")
    elif not has_plugin or missing_digest:
        out.update(blocked=False, block_reason="", selectable=False, auto_target=False,
                   policy_status="unusable", policy_label="缺少必要资产或校验摘要（不可用）")
    elif version == DEFAULT_VERSION:
        out.update(blocked=False, block_reason="", selectable=True, auto_target=True,
                   policy_status="default", policy_label="默认版本")
    elif parsed >= AUTO_UPGRADE_MIN and (parsed[0], parsed[1]) not in AUTO_SKIP_VERSIONS:
        out.update(blocked=False, block_reason="", selectable=True, auto_target=True,
                   policy_status="auto", policy_label="可选版本")
    else:
        out.update(blocked=False, block_reason="", selectable=True, auto_target=False,
                   policy_status="available", policy_label="可选版本")
    out["display_label"] = f"{rel.get('tag') or ('v' + version)} · {out['policy_label']}"
    return out


def _canonical_only(rel: dict[str, Any]) -> dict[str, Any]:
    return {"tag": rel["tag"], "version": rel["version"], "name": rel.get("name", rel["tag"]),
            "published_at": rel.get("published_at", ""), "assets": _sort_assets(list(rel.get("assets") or []))}


def manifest_metadata_for_release(rel: dict[str, Any], *, source: str) -> dict[str, Any]:
    assets = rel.get("assets") or []
    plugin = plugin_asset(rel)
    if plugin is None:
        raise ReleaseVersionError(
            f"Release {rel.get('tag')} 没有主插件资产（PLUGIN.SO 或 demo_native_tab7_ram.so）")
    return {
        "memory_plugin_version": str(rel["version"]),
        "memory_plugin_tag": str(rel["tag"]),
        "memory_plugin_asset": str(plugin["name"]),
        "memory_plugin_path": asset_path(plugin),
        "memory_plugin_size": int(plugin["size"]),
        "memory_plugin_sha256": str(plugin["sha256"]),
        "memory_plugin_source": str(source),
        "memory_plugin_assets": [
            {"asset": a["name"], "path": asset_path(a),
             "size": int(a["size"]), "sha256": str(a["sha256"])}
            for a in assets if asset_path(a)
        ],
    }


def payload_version_label(rel: dict[str, Any]) -> str:
    return f"内存注入插件 v{rel['version']}（上游 Release {rel['tag']}）"


# --------------------------------------------------------------------------- validation
def _check_elf(data: bytes, expected_type: int, label: str) -> None:
    if len(data) < 52 or data[:4] != b"\x7fELF":
        raise ReleaseVersionError(f"{label} 不是有效的 ELF 文件")
    if data[4] != 1 or data[5] != 1:
        raise ReleaseVersionError(f"{label} 不是 ELF32 小端文件")
    e_type, e_machine = struct.unpack_from("<HH", data, 16)
    if e_type != expected_type or e_machine != 40:
        raise ReleaseVersionError(f"{label} 类型/架构不符（type={e_type}, machine={e_machine}）")


def validate_asset_bytes(asset_name: str, data: bytes, path: str = "") -> None:
    relpath = str(path or ASSET_TO_PAYLOAD.get(asset_name) or "")
    if _is_plugin_path(relpath) or is_plugin_asset(asset_name):
        if len(data) < 4096 or len(data) > 2 * 1024 * 1024 - 1:
            raise ReleaseVersionError(f"主插件大小超出范围：{len(data)} 字节")
        _check_elf(data, 3, "内存注入主插件")
    elif relpath.lower().endswith(".ko") or asset_name.lower().endswith(".ko"):
        _check_elf(data, 1, asset_name)


def _verify_pinned_release(rel: dict[str, Any]) -> None:
    pinned = _PINNED_ASSETS.get(rel["version"])
    if pinned is None:
        return
    actual = {a["name"]: a for a in rel.get("assets") or []}
    for name, (size, sha) in pinned.items():
        a = actual.get(name)
        if a is None:
            raise ReleaseVersionError(f"Release {rel['tag']} 缺少固定资产 {name}，拒绝使用")
        if int(a.get("size") or 0) != size or str(a.get("sha256") or "").lower() != sha:
            raise ReleaseVersionError(
                f"Release {rel['tag']} 的 {name} 与内置固定摘要不一致，拒绝使用"
            )


def _allowed_url(url: str) -> bool:
    p = urllib.parse.urlparse(url)
    if p.scheme != "https":
        return False
    if p.netloc == "github.com":
        return p.path.startswith(f"/{REPO}/releases/download/")
    return p.netloc == "objects.githubusercontent.com"


def _default_get_json(url: str, timeout: float = 25.0) -> Any:
    last_exc: Exception | None = None
    for attempt in range(3):
        req = urllib.request.Request(url, headers=REQUEST_HEADERS)
        try:
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            if exc.code >= 500 and attempt < 2:
                last_exc = exc
            else:
                raise
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            last_exc = exc
        if attempt < 2:
            time.sleep(1.0 * (attempt + 1))
    if last_exc is not None:
        raise last_exc
    raise ReleaseVersionError(f"获取版本列表失败：{url}")


def _default_fetch_bytes(url: str, timeout: float = 40.0) -> bytes:
    last_exc: Exception | None = None
    for attempt in range(3):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": REQUEST_HEADERS["User-Agent"]})
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                return resp.read()
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            last_exc = exc
            if attempt < 2:
                time.sleep(1.0 * (attempt + 1))
    if last_exc is not None:
        raise last_exc
    raise ReleaseVersionError(f"下载失败：{url}")


REPO_API_BASE = f"https://api.github.com/repos/{REPO}"


def _repo_sd_card_hashes(ref: str, get_json: Callable[[str], Any],
                         fetch_bytes: Callable[[str], bytes] | None = None) -> dict[str, str]:
    """Return {sha256: sd_card relative path} from the upstream repo at ref."""
    tree = get_json(f"{REPO_API_BASE}/git/trees/{urllib.parse.quote(str(ref), safe='')}?recursive=1")
    entries = tree.get("tree") if isinstance(tree, dict) else []
    out: dict[str, str] = {}
    for ent in entries or []:
        if not isinstance(ent, dict) or ent.get("type") != "blob":
            continue
        path = str(ent.get("path") or "")
        if not path.startswith("sd_card/"):
            continue
        rel = path[len("sd_card/"):]
        low = rel.lower()
        if low.endswith((".txt", ".md", ".cfg", ".sample", ".json")):
            continue
        data: bytes | None = None
        if fetch_bytes is not None:
            # raw.githubusercontent.com is not subject to the GitHub API's
            # 60-requests/hour anonymous limit, so prefer it when available.
            raw_url = (f"https://raw.githubusercontent.com/{REPO}/{urllib.parse.quote(str(ref), safe='')}/"
                       f"{urllib.parse.quote(path, safe='/')}")
            try:
                data = fetch_bytes(raw_url)
            except Exception:
                data = None
        if data is None:
            blob = get_json(f"{REPO_API_BASE}/git/blobs/{ent.get('sha')}")
            if not isinstance(blob, dict):
                continue
            content = str(blob.get("content") or "")
            if blob.get("encoding") == "base64":
                try:
                    data = base64.b64decode(content)
                except Exception:
                    continue
            else:
                data = content.encode("utf-8")
        out[hashlib.sha256(data).hexdigest()] = rel
    return out


def _enrich_release_from_repo(rel: dict[str, Any], get_json: Callable[[str], Any],
                              fetch_bytes: Callable[[str], bytes] | None = None) -> dict[str, Any]:
    """Map renamed release assets to SD-card paths by comparing SHA-256 with upstream sd_card/."""
    assets = list(rel.get("assets") or [])
    needs_mapping = (plugin_asset(rel) is None or any(
        not asset_path(a) and _looks_like_payload_asset(str(a.get("name") or "")) for a in assets))
    if needs_mapping:
        repo_map: dict[str, str] = {}
        for ref in (str(rel.get("tag") or ""), "main"):
            if not ref:
                continue
            try:
                repo_map = _repo_sd_card_hashes(ref, get_json, fetch_bytes)
            except Exception:
                repo_map = {}
            if repo_map:
                break
        if repo_map:
            for a in assets:
                if asset_path(a):
                    continue
                sha = str(a.get("sha256") or "").lower()
                path = repo_map.get(sha)
                if path:
                    a["path"] = path
    rel["assets"] = _sort_assets([a for a in assets if asset_path(a)])
    return rel


def fetch_releases_online(
    *, get_json: Callable[[str], Any] | None = None, timeout: float = 25.0,
    raw_releases: Any = None, fetch_bytes: Callable[[str], bytes] | None = None,
) -> list[dict[str, Any]]:
    fetcher = get_json or (lambda url: _default_get_json(url, timeout))
    raw = raw_releases if raw_releases is not None else fetcher(RELEASES_API_URL)
    releases = _canonicalize_list(raw)
    return [_enrich_release_from_repo(rel, fetcher, fetch_bytes) for rel in releases]


def _write_bytes_atomic(path: Path, data: bytes) -> None:
    tmp = path.with_name(f".{path.name}.tmp-{os.getpid()}-{int(time.time() * 1000)}")
    path.parent.mkdir(parents=True, exist_ok=True)
    with tmp.open("wb") as fh:
        fh.write(data)
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, path)


def _write_json_atomic(path: Path, data: Any) -> None:
    _write_bytes_atomic(path, (json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))


def download_release_assets(
    rel: dict[str, Any], dest_dir: str | os.PathLike[str], *,
    fetch_bytes: Callable[[str], bytes] | None = None,
    log: Callable[[str], None] | None = None,
) -> list[Path]:
    """Download + verify every mapped asset of a release into ``dest_dir``."""
    _verify_pinned_release(rel)
    assets = rel.get("assets") or []
    if plugin_asset(rel) is None:
        raise ReleaseVersionError(
            f"Release {rel.get('tag')} 缺少主插件资产（PLUGIN.SO 或 demo_native_tab7_ram.so）")
    dest = Path(dest_dir)
    dest.mkdir(parents=True, exist_ok=True)
    fetch = fetch_bytes or _default_fetch_bytes
    out: list[Path] = []
    for a in assets:
        name = str(a["name"])
        if not asset_path(a):
            continue
        size = int(a.get("size") or 0)
        sha = str(a.get("sha256") or "").lower()
        if size <= 0 or len(sha) != 64:
            raise ReleaseVersionError(f"Release {rel.get('tag')} 的 {name} 缺少大小或 SHA-256 摘要，拒绝下载")
        target = dest / name
        if target.is_file() and target.stat().st_size == size and sha256_file(target) == sha:
            out.append(target)
            continue
        url = str(a.get("url") or _asset_url(rel["tag"], name))
        if not _allowed_url(url):
            raise ReleaseVersionError(f"拒绝非 GitHub Releases 下载地址：{url}")
        if log:
            log(f"[版本] 下载 {rel['tag']} / {name}（{size:,} 字节）…")
        data = fetch(url)
        if len(data) != size:
            raise ReleaseVersionError(f"{rel['tag']} 的 {name} 大小不符：{len(data)} ≠ {size}")
        if sha256_bytes(data) != sha:
            raise ReleaseVersionError(f"{rel['tag']} 的 {name} SHA-256 校验失败，拒绝使用")
        validate_asset_bytes(name, data, asset_path(a))
        _write_bytes_atomic(target, data)
        out.append(target)
    meta = {"tag": rel["tag"], "version": rel["version"], "name": rel.get("name", rel["tag"]),
            "published_at": rel.get("published_at", ""), "assets": assets, "downloaded_at": now_iso()}
    _write_json_atomic(dest / "release_meta.json", meta)
    return out


# --------------------------------------------------------------------------- manager
class ReleaseVersionManager:
    """Manage which upstream Release's memory-injection file the private payload uses."""

    def __init__(
        self, overlay_dir: str | os.PathLike[str], bundled_payload: str | os.PathLike[str], *,
        seed_path: str | os.PathLike[str] | None = None,
        timeout: float = 25.0,
        get_json: Callable[[str], Any] | None = None,
        fetch_bytes: Callable[[str], bytes] | None = None,
        now: Callable[[], float] | None = None,
    ):
        self.overlay_dir = Path(overlay_dir)
        self.payload = self.overlay_dir / "payload"
        self.bundled_payload = Path(bundled_payload)
        self.seed_path = Path(seed_path) if seed_path else None
        self.timeout = timeout
        self._get_json = get_json or (lambda url: _default_get_json(url, min(15.0, self.timeout)))
        self._fetch_bytes = fetch_bytes or (lambda url: _default_fetch_bytes(url, max(40.0, self.timeout)))
        self._now = now or time.time
        self.assets_root = self.overlay_dir / "release_assets"
        self.selection_path = self.overlay_dir / "release_selection.json"
        self.cache_path = self.overlay_dir / "release_catalog.json"

    # ------------------------------------------------------------ paths/state
    def _read_json(self, path: Path) -> Any:
        try:
            return json.loads(path.read_text(encoding="utf-8"))
        except Exception:
            return None

    def bundled_version(self) -> str:
        manifest = self._read_json(self.bundled_payload / "payload_manifest.json")
        if isinstance(manifest, dict):
            v = str(manifest.get("memory_plugin_version") or "").strip()
            if parse_version(v):
                return version_text(parse_version(v))  # type: ignore[arg-type]
        return DEFAULT_VERSION

    def _bundled_release(self, version: str | None = None) -> dict[str, Any] | None:
        """Reconstruct the bundled Release from the payload manifest (any asset names)."""
        manifest = self._read_json(self.bundled_payload / "payload_manifest.json")
        if not isinstance(manifest, dict):
            return None
        parsed = parse_version(str(manifest.get("memory_plugin_version") or ""))
        if parsed is None:
            return None
        ver = version_text(parsed)
        if version is not None and ver != version:
            return None
        tag = str(manifest.get("memory_plugin_tag") or f"v{ver}")
        assets: list[dict[str, Any]] = []
        for a in manifest.get("memory_plugin_assets") or []:
            if not isinstance(a, dict):
                continue
            name = str(a.get("asset") or "")
            path = str(a.get("path") or "")
            size = int(a.get("size") or 0)
            sha = str(a.get("sha256") or "").lower()
            if not name or not path or size <= 0 or len(sha) != 64:
                continue
            assets.append({"name": name, "path": path, "size": size, "sha256": sha,
                           "url": _asset_url(tag, name)})
        if not assets:
            return pinned_release(ver) if ver in _PINNED_META else None
        return {"tag": tag, "version": ver,
                "name": str(manifest.get("memory_plugin_tag") or tag),
                "published_at": "", "assets": _sort_assets(assets)}

    def ensure_ready(self) -> dict[str, Any]:
        self.overlay_dir.mkdir(parents=True, exist_ok=True)
        state = self._read_selection()
        if not state:
            version = self.bundled_version()
            rel = self._bundled_release(version)
            if rel is None and version in _PINNED_META:
                rel = pinned_release(version)
            if rel is None:
                seed = self._load_seed_catalog()
                rel = next((r for r in seed.get("releases") or [] if r.get("version") == version), None)
            if rel is None:
                version = "3.4" if "3.4" in _PINNED_META else max(_PINNED_META)
                rel = pinned_release(version)
            state = {"selected_version": version, "selected_tag": rel["tag"],
                     "selection_source": "bundled", "release": rel, "updated_at": now_iso()}
            _write_json_atomic(self.selection_path, state)
        return state

    def _read_selection(self) -> dict[str, Any] | None:
        data = self._read_json(self.selection_path)
        if not isinstance(data, dict):
            return None
        ver = str(data.get("selected_version") or "")
        if not parse_version(ver):
            return None
        rel = _canonical_release(data.get("release") or {})
        if rel is None or rel["version"] != version_text(parse_version(ver)):  # type: ignore[arg-type]
            # Reconstruct from pinned data when possible.
            if ver in _PINNED_META:
                rel = pinned_release(ver)
            else:
                return None
        data["release"] = rel
        return data

    def current_selection(self) -> dict[str, Any]:
        return self._read_selection() or self.ensure_ready()

    def current_applied_info(self) -> dict[str, Any]:
        manifest = self._read_json(self.payload / "payload_manifest.json")
        if not isinstance(manifest, dict):
            return {}
        files = manifest.get("files") or []
        plugin = next((f for f in files if f.get("path") == "A7R3EXT/PLUGIN.SO"), {})
        return {
            "version": str(manifest.get("memory_plugin_version") or ""),
            "tag": str(manifest.get("memory_plugin_tag") or ""),
            "source": str(manifest.get("memory_plugin_source") or ""),
            "plugin_size": int(manifest.get("memory_plugin_size") or plugin.get("size") or 0),
            "plugin_sha256": str(manifest.get("memory_plugin_sha256") or plugin.get("sha256") or ""),
            "payload_version": str(manifest.get("payload_version") or ""),
            "files": len(files),
            "total_size": sum(int(f.get("size") or 0) for f in files if isinstance(f, dict)),
        }

    # ------------------------------------------------------------- catalog
    def _load_cache(self) -> dict[str, Any] | None:
        data = self._read_json(self.cache_path)
        if not isinstance(data, dict):
            return None
        if int(data.get("schema") or 0) != CATALOG_SCHEMA:
            return None
        releases = _canonicalize_list(data.get("releases"))
        if not releases:
            return None
        try:
            ts = float(data.get("fetched_at_ts") or 0)
        except Exception:
            ts = 0.0
        return {"releases": releases, "fetched_at_ts": ts,
                "fetched_at": str(data.get("fetched_at") or "")}

    def _save_cache(self, releases: list[dict[str, Any]]) -> None:
        now = self._now()
        _write_json_atomic(self.cache_path, {
            "schema": CATALOG_SCHEMA,
            "releases": [_canonical_only(r) for r in releases],
            "fetched_at": now_iso(),
            "fetched_at_ts": now,
        })

    def _load_seed_catalog(self) -> dict[str, Any]:
        if self.seed_path and self.seed_path.is_file():
            data = self._read_json(self.seed_path)
            rels = _canonicalize_list(data.get("releases") if isinstance(data, dict) else data)
            if rels:
                return {"releases": rels, "fetched_at": "内置目录", "source": "seed"}
        return {"releases": fallback_catalog(), "fetched_at": "内置目录", "source": "seed"}

    def _result(self, releases: Any, source: str, fetched_at: str, error: str) -> dict[str, Any]:
        canonical = _canonicalize_list(releases)
        return {"releases": [describe_release(r) for r in canonical],
                "source": source, "fetched_at": fetched_at, "error": error}

    def catalog(self, *, force: bool = False, log: Callable[[str], None] | None = None,
                allow_network: bool = True) -> dict[str, Any]:
        cache = self._load_cache()
        now = self._now()
        if (not force and cache and cache.get("fetched_at_ts")
                and now - float(cache["fetched_at_ts"]) < CACHE_SECONDS):
            return self._result(cache["releases"], "cache", cache.get("fetched_at", ""), "")
        if allow_network:
            try:
                raw = self._get_json(RELEASES_API_URL)
                releases = fetch_releases_online(
                    raw_releases=raw, get_json=self._get_json, fetch_bytes=self._fetch_bytes)
                if not releases:
                    raise ReleaseVersionError("GitHub Releases 返回空列表")
                self._save_cache(releases)
                if log:
                    log(f"[版本] 已获取上游 Releases 列表（{len(releases)} 个稳定版本）")
                return self._result(releases, "github", now_iso(), "")
            except Exception as exc:
                err = f"获取上游版本列表失败：{exc}"
                if log:
                    log(f"[版本] {err}（继续使用缓存/内置目录）")
                if cache:
                    return self._result(cache["releases"], "cache", cache.get("fetched_at", ""), err)
                seed = self._load_seed_catalog()
                return self._result(seed["releases"], seed["source"], seed["fetched_at"], err)
        if cache:
            return self._result(cache["releases"], "cache", cache.get("fetched_at", ""),
                                "离线：未刷新版本列表")
        seed = self._load_seed_catalog()
        return self._result(seed["releases"], seed["source"], seed["fetched_at"], "离线：使用内置版本目录")

    # ------------------------------------------------------------ asset source
    def _assets_dir_matches(self, folder: Path, rel: dict[str, Any]) -> bool:
        assets = rel.get("assets") or []
        if plugin_asset(rel) is None:
            return False
        for a in assets:
            if not asset_path(a):
                continue
            p = folder / str(a["name"])
            if not p.is_file() or p.stat().st_size != int(a.get("size") or 0):
                return False
            if sha256_file(p) != str(a.get("sha256") or ""):
                return False
        return True

    def _bundled_assets_match(self, rel: dict[str, Any]) -> bool:
        if rel["version"] != self.bundled_version():
            return False
        for a in rel.get("assets") or []:
            if not asset_path(a):
                continue
            p = self.bundled_payload / asset_path(a)
            if not p.is_file() or p.stat().st_size != int(a.get("size") or 0):
                return False
            if sha256_file(p) != str(a.get("sha256") or ""):
                return False
        return True

    def _acquire_assets(self, rel: dict[str, Any], *, allow_network: bool,
                        log: Callable[[str], None] | None = None) -> dict[str, Path]:
        _verify_pinned_release(rel)
        assets = rel.get("assets") or []
        if plugin_asset(rel) is None:
            raise ReleaseVersionError(
                f"Release {rel['tag']} 缺少主插件资产（PLUGIN.SO 或 demo_native_tab7_ram.so）")
        if self._bundled_assets_match(rel):
            return {a["name"]: self.bundled_payload / asset_path(a)
                    for a in assets if asset_path(a)}
        d = self.assets_root / rel["tag"]
        if self._assets_dir_matches(d, rel):
            return {a["name"]: d / a["name"] for a in assets if asset_path(a)}
        if not allow_network:
            raise ReleaseVersionError(f"版本 {rel['tag']} 的资源尚未下载到本地，请联网后重试")
        tmp = d.with_name(d.name + f".tmp-{os.getpid()}")
        if tmp.exists():
            shutil.rmtree(tmp, ignore_errors=True)
        try:
            download_release_assets(rel, tmp, fetch_bytes=self._fetch_bytes, log=log)
            if not self._assets_dir_matches(tmp, rel):
                raise ReleaseVersionError(f"下载后的 {rel['tag']} 资源校验不完整")
            self.assets_root.mkdir(parents=True, exist_ok=True)
            if d.exists():
                shutil.rmtree(d)
            os.replace(tmp, d)
        except Exception:
            shutil.rmtree(tmp, ignore_errors=True)
            raise
        return {a["name"]: d / a["name"] for a in assets if asset_path(a)}

    # ------------------------------------------------------------ apply payload
    def _apply_release_to_payload(
        self, rel: dict[str, Any], assets: dict[str, Path], *, source: str,
        log: Callable[[str], None] | None = None,
    ) -> dict[str, Any]:
        payload = self.payload
        manifest_path = payload / "payload_manifest.json"
        load_payload(payload)  # existing payload must be valid before touching it
        manifest = self._read_json(manifest_path)
        if not isinstance(manifest, dict):
            raise ReleaseVersionError(f"payload manifest unreadable: {manifest_path}")
        old_manifest_bytes = manifest_path.read_bytes()
        entries = {str(e["path"]): dict(e) for e in manifest.get("files") or [] if isinstance(e, dict) and e.get("path")}
        backups: dict[str, bytes | None] = {}
        changed_files: list[str] = []
        added: list[str] = []
        plugin_sha = ""
        plugin_size = 0
        try:
            for a in rel.get("assets") or []:
                name = str(a["name"])
                relpath = asset_path(a)
                if not relpath:
                    continue
                data = assets[name].read_bytes()
                if len(data) != int(a.get("size") or 0) or sha256_bytes(data) != str(a.get("sha256") or ""):
                    raise ReleaseVersionError(f"本地资源校验失败：{name}")
                validate_asset_bytes(name, data, relpath)
                target = payload / relpath
                old = target.read_bytes() if target.is_file() else None
                entry = entries.get(relpath)
                if (old != data or entry is None
                        or int(entry.get("size") or 0) != len(data)
                        or str(entry.get("sha256") or "") != str(a.get("sha256") or "")):
                    backups[relpath] = old
                    _write_bytes_atomic(target, data)
                    changed_files.append(relpath)
                    if old is None:
                        added.append(relpath)
                    entries[relpath] = {"path": relpath, "size": len(data), "sha256": str(a.get("sha256") or "")}
                if _is_plugin_path(relpath):
                    plugin_sha = str(a.get("sha256") or "")
                    plugin_size = len(data)
            manifest["files"] = [entries[k] for k in sorted(entries)]
            manifest.update(manifest_metadata_for_release(rel, source=source))
            manifest["memory_plugin_applied_at"] = now_iso()
            manifest["payload_version"] = payload_version_label(rel)
            new_manifest_bytes = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
            if new_manifest_bytes != old_manifest_bytes:
                _write_bytes_atomic(manifest_path, new_manifest_bytes)
            load_payload(payload)
        except Exception as exc:
            for relpath, old in backups.items():
                try:
                    target = payload / relpath
                    if old is None:
                        target.unlink(missing_ok=True)
                    else:
                        _write_bytes_atomic(target, old)
                except Exception:
                    pass
            try:
                _write_bytes_atomic(manifest_path, old_manifest_bytes)
            except Exception:
                pass
            if isinstance(exc, ReleaseVersionError):
                raise
            raise ReleaseVersionError(f"应用 Release {rel['tag']} 到本地资源失败，已回滚：{exc}") from exc
        changed = bool(changed_files) or new_manifest_bytes != old_manifest_bytes
        if changed and log:
            log(f"[版本] 已应用内存注入插件 v{rel['version']}（上游 Release {rel['tag']}）："
                f"PLUGIN.SO {plugin_size:,} 字节，SHA-256 {plugin_sha[:16]}…；"
                f"本次变更 {len(changed_files) or len(rel.get('assets') or [])} 个文件")
        return {"changed": changed, "changed_files": changed_files, "added": added,
                "plugin_size": plugin_size, "plugin_sha256": plugin_sha,
                "payload_version": payload_version_label(rel)}

    # ------------------------------------------------------------ apply/reapply
    def _apply_release(self, rel: dict[str, Any], *, source: str,
                       log: Callable[[str], None] | None = None) -> dict[str, Any]:
        parsed = parse_version(rel.get("version") or rel.get("tag") or "")
        if parsed is None:
            raise ReleaseVersionError(f"非法版本：{rel.get('version')}")
        version = version_text(parsed)
        desc = describe_release(rel)
        if not desc["selectable"]:
            raise ReleaseVersionError(f"{desc['tag']} 不可选择：{desc['policy_label']}")
        if source == "auto" and not desc["auto_target"]:
            raise ReleaseVersionError(f"{desc['tag']} 不满足自动更新条件（需要 v3.4 及以上、且非屏蔽版本）")
        assets = self._acquire_assets(desc, allow_network=True, log=log)
        result = self._apply_release_to_payload(desc, assets, source=source, log=log)
        state = {"selected_version": version, "selected_tag": desc["tag"],
                 "selection_source": source, "release": _canonical_only(desc),
                 "updated_at": now_iso()}
        _write_json_atomic(self.selection_path, state)
        return {"updated": bool(result["changed"]), "version": version, "tag": desc["tag"],
                "source": source, "plugin_size": result["plugin_size"],
                "plugin_sha256": result["plugin_sha256"],
                "changed_files": result["changed_files"], "added": result["added"],
                "payload_version": result["payload_version"]}

    def apply_version(self, version: str, *, source: str = "manual",
                      log: Callable[[str], None] | None = None) -> dict[str, Any]:
        parsed = parse_version(version)
        if parsed is None:
            raise ReleaseVersionError(f"非法版本：{version}")
        want = version_text(parsed)
        cat = self.catalog(force=False, log=log, allow_network=True)
        rel = next((r for r in cat["releases"] if r["version"] == want), None)
        if rel is None:
            raise ReleaseVersionError(f"未找到上游版本 {version}（请刷新版本列表）")
        return self._apply_release(rel, source=source, log=log)

    def refresh_catalog(self, *, force: bool = True,
                        log: Callable[[str], None] | None = None) -> dict[str, Any]:
        cat = self.catalog(force=force, log=log, allow_network=True)
        cat["current"] = self.current_applied_info()
        return cat

    def enforce_current_payload(self, log: Callable[[str], None] | None = None) -> dict[str, Any]:
        """Re-apply the selected release to the private payload (no network)."""
        state = self.current_selection()
        rel = _canonical_release(state.get("release") or {})
        if rel is None:
            version = str(state.get("selected_version") or DEFAULT_VERSION)
            if version in _PINNED_META:
                rel = pinned_release(version)
            else:
                raise ReleaseVersionError(f"无法恢复已选择的版本 {version}")
        rel = describe_release(rel)
        assets = self._acquire_assets(rel, allow_network=False, log=log)
        result = self._apply_release_to_payload(rel, assets,
                                                source=str(state.get("selection_source") or "bundled"),
                                                log=log)
        if result["changed"] and log:
            log(f"[版本] 已确保本地资源包使用内存注入插件 v{rel['version']}（上游 Release {rel['tag']}）")
        return result

    def postprocess_payload(self, payload_path: str | os.PathLike[str],
                            log: Callable[[str], None] | None = None) -> dict[str, Any]:
        """Hook called by UpstreamUpdater after it rebuilds the overlay payload."""
        if Path(payload_path).resolve() != self.payload.resolve():
            raise ReleaseVersionError(f"postprocess payload path mismatch: {payload_path}")
        return self.enforce_current_payload(log=log)

    def check_auto_update(self, *, force: bool = False,
                          log: Callable[[str], None] | None = None) -> dict[str, Any]:
        """Online: auto-select the newest stable release >= v3.4.

        Offline: keep the last successfully applied release (bundled v3.6.0 by
        default, or the newest release from the last online check). Download or
        apply failures keep the current payload intact. The newest stable
        release always wins when GitHub is reachable, even after a manual test
        of an older release; the selector still allows applying any version for
        the current session/offline use.
        """
        cat = self.catalog(force=force, log=log, allow_network=True)
        releases = cat["releases"]
        state = self.current_selection()
        cur_v = str(state.get("selected_version") or DEFAULT_VERSION)
        cur_t = parse_version(cur_v) or (0, 0, 0)
        base = {"checked": not bool(cat.get("error")), "catalog_source": cat["source"],
                "catalog_error": cat.get("error", ""), "from_version": cur_v}
        online_ok = cat["source"] in ("github", "cache") and not cat.get("error")
        candidates = [r for r in releases if r.get("auto_target")] if online_ok else []
        if candidates:
            best = max(candidates, key=lambda r: parse_version(r["version"]) or (0, 0, 0))
            best_t = parse_version(best["version"]) or (0, 0, 0)
            if best_t > cur_t:
                try:
                    res = self._apply_release(best, source="auto", log=log)
                except Exception as exc:
                    if log:
                        log(f"[版本] 自动更新到 {best['tag']} 未成功，保持当前 v{cur_v}：{exc}")
                    try:
                        self.enforce_current_payload(log=log)
                    except Exception:
                        pass
                    return {**base, "updated": False, "current_version": cur_v, "to_version": cur_v,
                            "auto_error": str(exc),
                            "message": f"检测到 {best['tag']} 但自动更新失败，当前仍为 v{cur_v}：{exc}"}
                if log:
                    log(f"[版本] 已自动更新内存注入插件：v{cur_v} → {best['tag']}"
                        "（仅应用私有副本；写入 SD 卡后才生效）")
                return {**base, "updated": True, "current_version": best["version"],
                        "to_version": best["version"], "tag": best["tag"],
                        "plugin_size": res["plugin_size"], "plugin_sha256": res["plugin_sha256"],
                        "changed_files": res["changed_files"],
                        "message": f"已自动更新到内存注入插件 {best['tag']}；还需在「一键固化」写入 SD 卡后生效"}
        try:
            res = self.enforce_current_payload(log=log)
        except Exception as exc:
            return {**base, "updated": False, "current_version": cur_v, "to_version": cur_v,
                    "auto_error": str(exc), "message": f"当前版本资源同步失败：{exc}"}
        return {**base, "updated": False, "current_version": cur_v, "to_version": cur_v,
                "payload_changed": bool(res["changed"]),
                "message": f"当前内存注入插件 v{cur_v} 已是可用的最新版本"
                if online_ok else f"离线或版本列表不可用，保持当前 v{cur_v}"}


def default_release_manager() -> ReleaseVersionManager:
    from . import runtime
    overlay = runtime.data_dir() / "upstream"
    seed = runtime.runtime_root() / "release_catalog_seed.json"
    return ReleaseVersionManager(overlay, runtime.payload_root(), seed_path=seed)
