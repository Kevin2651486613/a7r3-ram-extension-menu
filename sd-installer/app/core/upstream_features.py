"""Fetch and cache the upstream feature manifest for the in-app promo page."""
from __future__ import annotations

import html
import json
import urllib.request
from datetime import datetime
from pathlib import Path
from typing import Any

from . import runtime

REPO_SLUG = "Kevin2651486613/a7r3-ram-extension-menu"
API_COMMIT = f"https://api.github.com/repos/{REPO_SLUG}/commits/main"
RAW_MANIFEST = f"https://raw.githubusercontent.com/{REPO_SLUG}/main/tools/features_manifest.json"
USER_AGENT = "A7R3-SD-Installer-Features/1.0"

CATEGORY_ORDER = ("base", "tab1", "tab2", "tab3", "tab4")
CATEGORY_LABELS = {
    "base": "基础状态",
    "tab1": "第 1 页 · 显示与取景",
    "tab2": "第 2 页 · 拍摄与 RAW",
    "tab3": "第 3 页 · LUT 与校色",
    "tab4": "第 4 页 · 视频与扩展",
}
CATEGORY_ICONS = {
    "base": "基础",
    "tab1": "01",
    "tab2": "02",
    "tab3": "03",
    "tab4": "04",
}


def cache_path() -> Path:
    return runtime.data_dir() / "upstream_features_cache.json"


def _get(url: str, timeout: int = 15, accept: str = "*/*") -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": accept})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read(4 * 1024 * 1024)


def _normalise_manifest(raw: Any) -> dict[str, Any] | None:
    if not isinstance(raw, dict):
        return None
    features = raw.get("features")
    if not isinstance(features, list) or not features:
        return None
    clean: list[dict[str, Any]] = []
    for item in features:
        if not isinstance(item, dict):
            continue
        fid = str(item.get("id") or "").strip()
        name = str(item.get("name_zh") or item.get("name") or fid).strip()
        if not fid or not name:
            continue
        cat = str(item.get("category") or "base")
        if cat not in CATEGORY_LABELS:
            cat = "base"
        clean.append({
            "id": fid,
            "name_zh": name,
            "description_zh": str(item.get("description_zh") or item.get("description") or ""),
            "category": cat,
            "default": bool(item.get("default", False)),
            "requires_kmod": bool(item.get("requires_kmod", False)),
        })
    if not clean:
        return None
    profiles = raw.get("profiles") if isinstance(raw.get("profiles"), dict) else {}
    return {
        "schema_version": raw.get("schema_version", 1),
        "description": str(raw.get("description") or ""),
        "features": clean,
        "profiles": {str(k): len(v) for k, v in profiles.items() if isinstance(v, list)},
    }


def load_cached_features() -> dict[str, Any] | None:
    p = cache_path()
    if not p.is_file():
        return None
    try:
        data = json.loads(p.read_text(encoding="utf-8"))
        manifest = _normalise_manifest(data)
        if not manifest:
            return None
        manifest.update({k: data.get(k) for k in (
            "commit_short", "commit_sha", "commit_date", "commit_subject", "fetched_at", "source_url"
        )})
        manifest["source"] = "cache"
        return manifest
    except Exception:
        return None


def bundled_features() -> dict[str, Any] | None:
    for root in (runtime.worker_root(), runtime.runtime_root() / "repo"):
        p = root / "tools" / "features_manifest.json"
        if not p.is_file():
            continue
        try:
            manifest = _normalise_manifest(json.loads(p.read_text(encoding="utf-8")))
            if manifest:
                manifest.update({
                    "commit_short": "", "commit_sha": "", "commit_date": "", "commit_subject": "",
                    "fetched_at": "", "source_url": str(p), "source": "bundled",
                })
                return manifest
        except Exception:
            continue
    return None


def fetch_upstream_features(*, timeout: int = 15, use_cache_on_error: bool = True) -> dict[str, Any]:
    """Fetch latest commit + feature manifest from GitHub; fall back to cache/bundled."""
    commit_sha = ""
    commit_short = ""
    commit_date = ""
    commit_subject = ""
    try:
        commit = json.loads(_get(API_COMMIT, timeout=timeout, accept="application/vnd.github+json").decode("utf-8"))
        commit_sha = str(commit.get("sha") or "")
        commit_short = commit_sha[:7]
        c = commit.get("commit") or {}
        commit_date = str((c.get("committer") or {}).get("date") or (c.get("author") or {}).get("date") or "")
        commit_subject = str(c.get("message") or "").splitlines()[0]
    except Exception:
        pass
    manifest_url = RAW_MANIFEST
    if commit_sha:
        manifest_url = f"https://raw.githubusercontent.com/{REPO_SLUG}/{commit_sha}/tools/features_manifest.json"
    try:
        raw = json.loads(_get(manifest_url, timeout=timeout).decode("utf-8"))
        manifest = _normalise_manifest(raw)
        if not manifest:
            raise ValueError("feature manifest is empty or invalid")
        manifest.update({
            "commit_sha": commit_sha,
            "commit_short": commit_short,
            "commit_date": commit_date,
            "commit_subject": commit_subject,
            "fetched_at": datetime.now().astimezone().isoformat(timespec="seconds"),
            "source_url": manifest_url,
            "source": "online",
        })
        try:
            p = cache_path()
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        except Exception:
            pass
        return manifest
    except Exception as exc:
        if use_cache_on_error:
            cached = load_cached_features()
            if cached:
                cached["stale_reason"] = str(exc)
                return cached
            bundled = bundled_features()
            if bundled:
                bundled["stale_reason"] = str(exc)
                return bundled
        raise


def build_features_html(data: dict[str, Any]) -> str:
    """Render the promo page HTML for QTextBrowser."""
    source = data.get("source") or "cache"
    source_label = {
        "online": "在线获取 · GitHub 最新",
        "cache": "本地缓存（上次在线获取）",
        "bundled": "内置功能清单（离线）",
    }.get(source, source)
    commit = html.escape(str(data.get("commit_short") or ""))
    commit_date = html.escape(str(data.get("commit_date") or "").replace("T", " ")[:16])
    commit_subject = html.escape(str(data.get("commit_subject") or ""))
    fetched = html.escape(str(data.get("fetched_at") or "").replace("T", " ")[:19])
    profiles = data.get("profiles") or {}
    profile_text = " · ".join(f"{html.escape(str(k))} {v} 项" for k, v in profiles.items())
    features = data.get("features") or []
    stale = html.escape(str(data.get("stale_reason") or ""))
    repo = html.escape(runtime.REPO_URL)
    parts: list[str] = [
        "<style>",
        "h1 { font-size: 27px; color: #0F1D35; margin: 0 0 8px; }",
        "h2 { font-size: 18px; color: #163A6B; margin: 24px 0 10px; padding: 9px 12px; background: #F3F8FE; border-left: 4px solid #2E6BF2; }",
        "p { font-size: 13px; line-height: 160%; color: #33445E; }",
        ".meta { color: #687A93; font-size: 12px; }",
        ".note { background: #EEF6FF; border: 1px solid #CFE2FB; border-left: 4px solid #2E6BF2; padding: 12px 14px; color: #174A86; }",
        ".warn { background: #FFF7E8; border: 1px solid #F0D7A8; border-left: 4px solid #D18A19; padding: 12px 14px; color: #6A4A16; }",
        "td { border-bottom: 1px solid #E8EFF8; padding: 11px 10px; vertical-align: top; }",
        ".name { font-size: 13px; font-weight: bold; color: #14345F; }",
        ".id { font-size: 11px; color: #8292A8; font-family: Consolas, monospace; }",
        ".desc { font-size: 13px; color: #33445E; line-height: 158%; }",
        "</style>",
        "<h1>A7R3 拓展菜单 · 上游功能一览</h1>",
        f"<p class='meta'>数据来源：<b>{html.escape(source_label)}</b>"
        + (f" · main@{commit}" if commit else "")
        + (f" · {commit_date}" if commit_date else "")
        + (f" · 获取于 {fetched}" if fetched else "")
        + "</p>",
    ]
    if commit_subject:
        parts.append(f"<p class='meta'>最新提交：{commit_subject}</p>")
    parts.append(
        "<div class='note'><b>这是上游拓展菜单的全部功能清单。</b>"
        f"共 {len(features)} 项功能"
        + (f"；配置档：{profile_text}" if profile_text else "")
        + "。实际可用项取决于相机固件、加载的插件版本与配置；点击右上角“刷新在线功能”可重新从 GitHub 获取。</div>"
    )
    if stale:
        parts.append(f"<div class='warn'>在线获取失败，当前显示上次缓存：{stale}</div>")
    for cat in CATEGORY_ORDER:
        items = [f for f in features if f.get("category") == cat]
        if not items:
            continue
        parts.append(f"<h2>{html.escape(CATEGORY_ICONS.get(cat, '·'))} · {html.escape(CATEGORY_LABELS.get(cat, cat))}（{len(items)} 项）</h2>")
        parts.append("<table width='100%' cellspacing='0' cellpadding='0'>")
        for f in items:
            name = html.escape(str(f.get("name_zh") or ""))
            fid = html.escape(str(f.get("id") or ""))
            desc = html.escape(str(f.get("description_zh") or ""))
            flags = []
            if f.get("requires_kmod"):
                flags.append("需内核模块")
            if not f.get("default", True):
                flags.append("默认关闭")
            flag_text = f" <span class='id'>· {' / '.join(flags)}</span>" if flags else ""
            parts.append(
                "<tr>"
                f"<td width='34%'><span class='name'>{name}</span>{flag_text}<br><span class='id'>{fid}</span></td>"
                f"<td class='desc'>{desc}</td>"
                "</tr>"
            )
        parts.append("</table>")
    parts.append(
        f"<p style='color:#7C8CA2;font-size:12px;margin-top:20px;'>"
        f"上游仓库：<a href='{repo}'>{repo}</a> · 完整说明与操作手册请查看仓库 README / docs。"
        "功能清单与上游源码同步，预编译资源以随包/自动更新实际文件为准。</p>"
    )
    return "\n".join(parts)
