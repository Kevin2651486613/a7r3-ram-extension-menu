#!/usr/bin/env python3
"""Stage the runtime tree from the updated upstream checkout.

This script is run on the build machine only. It never edits the upstream
checkout: files copied to build/runtime/repo/ are patched in the staging copy
so camera backups land in the app's persistent data directory instead of the
PyInstaller temporary directory.
"""
from __future__ import annotations

import argparse
import hashlib
import html
import json
import re
import shutil
import struct
import subprocess
import sys
import urllib.request
import urllib.parse
from datetime import datetime
from pathlib import Path

APP_DIR = Path(__file__).resolve().parents[1]
if str(APP_DIR) not in sys.path:
    sys.path.insert(0, str(APP_DIR))
# 上游仓库内布局（sd-installer/ 与 sd_card/ 同级）时仓库根就是上级目录；
# 独立工作区布局（安装器目录与上游克隆并列）时保持 ../a7r3-ram-extension-menu。
DEFAULT_REPO = (APP_DIR.parent if (APP_DIR.parent / "sd_card").is_dir()
                else APP_DIR.parent / "a7r3-ram-extension-menu")
DEFAULT_OUT = APP_DIR / "build" / "runtime"


def _fetch_html_release_asset_names(tag: str) -> list[str]:
    """List Release asset names from GitHub's public expanded-assets HTML (no API quota)."""
    url = f"https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases/expanded_assets/{tag}"
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        text = resp.read().decode("utf-8", "replace")
    return sorted(set(re.findall(r"/releases/download/" + re.escape(tag) + r"/([^\"?]+)", text)))


def _enrich_releases_from_local_repo(releases: list[dict], repo: Path, release_versions) -> list[dict]:
    """Build-time fallback when GitHub API quota is exhausted.

    Release asset names are read from the public Release HTML; each downloaded
    file is SHA-256 matched against the freshly fetched upstream repo's sd_card/
    files to derive its SD-card destination.
    """
    sd_map: dict[str, str] = {}
    sd_paths: list[str] = []
    for p in (repo / "sd_card").rglob("*"):
        if p.is_file():
            sd_map[sha256_file(p)] = p.relative_to(repo / "sd_card").as_posix()
            sd_paths.append(p.relative_to(repo / "sd_card").as_posix())

    def tag_sd_map(tag: str) -> dict[str, str]:
        out: dict[str, str] = {}
        def one(relpath: str):
            url = (f"https://raw.githubusercontent.com/{release_versions.REPO}/"
                   f"{urllib.parse.quote(tag, safe='')}/{urllib.parse.quote(relpath, safe='/')}")
            try:
                req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
                with urllib.request.urlopen(req, timeout=60) as resp:
                    return hashlib.sha256(resp.read()).hexdigest(), relpath
            except Exception:
                return None
        import concurrent.futures
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            for res in pool.map(one, sd_paths):
                if res:
                    out[res[0]] = res[1]
        return out

    for rel in releases:
        if release_versions.plugin_asset(rel) is not None:
            continue
        tag = str(rel.get("tag") or "")
        try:
            names = _fetch_html_release_asset_names(tag)
        except Exception as exc:
            print(f"[warn] repomap {tag}: {exc}", flush=True)
            continue
        cache = APP_DIR / "build" / "release_sources" / tag
        cache.mkdir(parents=True, exist_ok=True)
        meta_map: dict[str, str] = {}
        try:
            meta_file = cache / "release_meta.json"
            if meta_file.is_file():
                for a in json.loads(meta_file.read_text(encoding="utf-8")).get("assets") or []:
                    if isinstance(a, dict) and a.get("sha256") and a.get("path"):
                        meta_map[str(a["sha256"]).lower()] = str(a["path"])
        except Exception:
            meta_map = {}
        assets = []
        downloaded: list[tuple[str, str, int, str, str]] = []
        for name in names:
            if not name.lower().endswith((".so", ".ko", ".bin", ".zplook", ".zpl")):
                continue
            url = f"https://github.com/{release_versions.REPO}/releases/download/{tag}/{urllib.parse.quote(name)}"
            target = cache / name
            try:
                if not target.is_file():
                    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
                    with urllib.request.urlopen(req, timeout=120) as resp:
                        target.write_bytes(resp.read())
                sha = sha256_file(target)
                downloaded.append((name, url, target.stat().st_size, sha, str(target)))
            except Exception as exc:
                print(f"[warn] {tag}/{name}: {exc}", flush=True)
        use_map = sd_map
        if not any(release_versions._is_plugin_path(use_map.get(sha)) for _n, _u, _s, sha, _p in downloaded):
            try:
                use_map = tag_sd_map(tag)
            except Exception:
                use_map = sd_map
        for name, url, size, sha, path_file in downloaded:
            try:
                path = use_map.get(sha) or meta_map.get(sha)
                if path:
                    assets.append({"name": name, "path": path, "size": size,
                                   "sha256": sha, "url": url})
                else:
                    print(f"[warn] {tag}/{name}: no matching sd_card file in upstream repo", flush=True)
            except Exception as exc:
                print(f"[warn] {tag}/{name}: {exc}", flush=True)
        if assets:
            rel["assets"] = release_versions._sort_assets(assets)
            print(f"[ok] local repo map: {tag} -> {[a['name'] + ' => ' + a['path'] for a in assets]}", flush=True)
    return releases


def _fetch_releases_from_atom(release_versions) -> list[dict]:
    """Fallback release list from the public releases.atom feed (no API quota)."""
    url = "https://github.com/Kevin2651486613/a7r3-ram-extension-menu/releases.atom"
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        text = resp.read().decode("utf-8", "replace")
    out: dict[str, dict] = {}
    for block in re.findall(r"<entry>(.*?)</entry>", text, re.S):
        title = re.search(r"<title>(.*?)</title>", block, re.S)
        link = re.search(r"<link[^>]*href=\"([^\"]+)\"", block)
        updated = re.search(r"<updated>(.*?)</updated>", block)
        if not (title and link):
            continue
        tag = link.group(1).rstrip("/").split("/")[-1]
        parsed = release_versions.parse_version(tag)
        if parsed is None:
            continue
        version = release_versions.version_text(parsed)
        if version in out:
            continue
        raw = {"tag_name": tag, "name": html.unescape(title.group(1)).strip(),
               "published_at": updated.group(1) if updated else "",
               "draft": False, "prerelease": False, "assets": []}
        if version in ("3.2", "3.3", "3.4"):
            # Legacy pinned metadata is authoritative for these versions.
            out[version] = release_versions.pinned_release(version)
            continue
        rel = release_versions.normalize_release(raw)
        if rel is not None:
            out[version] = rel
    return sorted(out.values(), key=lambda r: release_versions.parse_version(r["version"]) or (0, 0, 0),
                  reverse=True)


def _releases_from_cached_sources(release_versions) -> list[dict]:
    """Build-time fallback: reuse previously verified/cached Release metadata."""
    out: dict[str, dict] = {}
    base = APP_DIR / "build" / "release_sources"
    if base.is_dir():
        for meta_file in base.glob("*/release_meta.json"):
            try:
                data = json.loads(meta_file.read_text(encoding="utf-8"))
                rel = release_versions._canonical_release(data)
                if rel and release_versions.plugin_asset(rel) is not None:
                    out[rel["version"]] = rel
            except Exception:
                continue
    for ver in ("3.2", "3.3", "3.4"):
        out.setdefault(ver, release_versions.pinned_release(ver))
    return sorted(out.values(), key=lambda r: release_versions.parse_version(r["version"]) or (0, 0, 0),
                  reverse=True)

SD_README = """A7R3 固化入口 · SD 卡部署说明
================================

本目录由「A7R3 一键固化器」部署到相机存储卡根目录。

【文件说明】
  A7R3EXT/PLUGIN.SO    拓展菜单主插件（插件本体仍每次加载到内存，断电即清空）
  A7R3EXT/FL4.KO       LUT / B门 / 4:3 / 视频等内核模块
  A7R3EXT/LUT_PRB.KO   只读探针（校验通过后才加载 FL4.KO）
  A7R3EXT/DUALHUD.BIN  水平仪 + 直方图同显载荷（旧版回退）
  A7R3EXT/DUALHUD2.BIN 双显 V2 载荷
  A7R3EXT/A7R3_DMA.KO  DMA 辅助内核模块
  LUT/*                内置与自定义风格包

【每次开机的正确操作】
  1. 先确认相机内已经安装过一次固化入口加载器（/etc/A7R3PRE.SO）。
     仅把文件复制到 SD 卡，不会自动获得开机注入能力。
  2. 插入本卡并彻底冷启动相机。
  3. 按 MENU → 设置 → 第 7 页，点击「一键注入」（安装入口后原「认证标识」改名）。
  4. 看到 EXT LOADED 后，再按 MENU 进入第 7 大类「拓展菜单」。

【重要边界】
  · 不是“开机自动执行”。每次断电重启后，都需要手动点一次「一键注入」。
  · 插件和内核模块只存在于内存；断电重启后旧实例消失，但 SD 卡文件仍在。
  · 卡上的 A7R3EXT/CONFIG.CFG、DCAL.CFG、DEXP_IDX.TXT 是用户数据，本工具不覆盖。
  · 正式版仅适用于 Sony ILCE-7RM3（A7R3），固件 v3.10；其他机型/固件不要使用。
  · 相机入口写入有变砖、失保风险，详情与回滚方法见固化器「使用说明」。
"""


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for block in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def git(repo: Path, *args: str) -> str:
    done = subprocess.run(["git", "-C", str(repo), *args], capture_output=True,
                          text=True, encoding="utf-8", errors="replace", check=True)
    return done.stdout.strip()


def check_arm_elf(path: Path, e_type: int, label: str) -> None:
    data = path.read_bytes()
    if len(data) < 52 or data[:4] != b"\x7fELF":
        raise SystemExit(f"{label} 不是 ELF：{path}")
    if data[4] != 1 or data[5] != 1:
        raise SystemExit(f"{label} 不是 32-bit little-endian ELF：{path}")
    got_type, machine = struct.unpack_from("<HH", data, 16)
    if got_type != e_type or machine != 40:
        raise SystemExit(f"{label} ELF 类型/架构不符（type={got_type}, machine={machine}）：{path}")


def copy_tree(src: Path, dst: Path) -> None:
    shutil.copytree(
        src, dst, dirs_exist_ok=True,
        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "*.pyo", ".DS_Store"),
    )


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=Path, default=DEFAULT_REPO)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = ap.parse_args()

    repo = args.repo.resolve()
    out = args.out.resolve()
    if not (repo / "sd_card" / "A7R3EXT" / "PLUGIN.SO").is_file():
        raise SystemExit(f"在仓库中没有找到 sd_card/A7R3EXT/PLUGIN.SO：{repo}")
    if not (repo / "prebuilt" / "a7r3_loader_preload.so").is_file():
        raise SystemExit("缺少 prebuilt/a7r3_loader_preload.so")

    if out.exists():
        # Guard: only remove the staging directory this script owns.
        expected_parent = (APP_DIR / "build").resolve()
        if out.parent != expected_parent or out.name != "runtime":
            raise SystemExit(f"拒绝清理非默认 staging 目录：{out}")
        shutil.rmtree(out)
    payload = out / "payload"
    web_root = out / "repo"
    payload.mkdir(parents=True)

    # 1) Copy upstream's tracked SD pack verbatim (the binary payload source).
    copy_tree(repo / "sd_card", payload)
    # 2) Replace upstream's ambiguous README with accurate instructions.
    (payload / "A7R3EXT" / "README.txt").write_text(SD_README, encoding="utf-8", newline="\r\n")

    # 3) The official package contains ONLY upstream built-in LUT packs. Private
    #    custom LUT packs are never bundled, even if leftover build artifacts or
    #    a future upstream sd_card snapshot happen to contain a custom-cubes file.
    builtin_luts = {"default-18.bin", "a7r3-log-rec709.zplook"}
    lut_dir = payload / "LUT"
    for extra in list(lut_dir.iterdir()):
        if extra.is_file() and extra.name.lower() not in builtin_luts:
            extra.unlink()

    # 3b) Bundle the newest stable upstream Release at build time. A bundled
    #     payload is what offline first-run uses; once online the app itself
    #     moves to the newest stable release and keeps the last good version.
    from app.core import release_versions
    import os
    offline_build = os.environ.get("A7R3_PREPARE_OFFLINE") == "1"
    releases_online = None
    if not offline_build:
        try:
            releases_online = release_versions.fetch_releases_online(
                timeout=25, fetch_bytes=release_versions._default_fetch_bytes)
        except Exception as exc:
            print(f"[warn] 无法在线获取上游 Releases（{exc}）；尝试 releases.atom/本地缓存", flush=True)
    if not releases_online and not offline_build:
        try:
            releases_online = _fetch_releases_from_atom(release_versions)
            print("[ok] Release 列表来自 releases.atom（GitHub API 限流时回退）", flush=True)
        except Exception as exc:
            print(f"[warn] releases.atom 获取失败：{exc}", flush=True)
    if not releases_online:
        try:
            releases_online = _releases_from_cached_sources(release_versions)
            if releases_online:
                print(f"[ok] Release 列表来自本地缓存 + 固定资产目录（{len(releases_online)} 个）", flush=True)
        except Exception:
            releases_online = None
    if releases_online:
        # GitHub API quota can be exhausted on the build machine; fall back to
        # public Release HTML + local repo sd_card hashes for renamed assets.
        releases_online = _enrich_releases_from_local_repo(
            releases_online, repo, release_versions)
    default_release = None
    if releases_online:
        usable = [r for r in releases_online
                  if release_versions.describe_release(r).get("selectable")]
        if usable:
            default_release = max(
                usable, key=lambda r: release_versions.parse_version(r["version"]) or (0, 0, 0))
    if default_release is None:
        fallback_version = release_versions.DEFAULT_VERSION
        if fallback_version not in release_versions._PINNED_META:
            fallback_version = max(release_versions._PINNED_META, key=release_versions.parse_version)
        default_release = release_versions.pinned_release(fallback_version)
    plugin = release_versions.plugin_asset(default_release)
    if plugin is None:
        raise SystemExit(f"Release {default_release['tag']} 没有主插件资产")
    release_cache = APP_DIR / "build" / "release_sources" / default_release["tag"]
    try:
        release_versions.download_release_assets(
            default_release, release_cache, log=lambda msg: print(msg, flush=True))
    except Exception as exc:
        raise SystemExit(
            f"无法取得上游 Release {default_release['tag']} 的内存注入文件（{exc}）。"
            f"请联网重试，或把已校验的 v{release_versions.DEFAULT_VERSION} 资产放到 {release_cache}。"
        )
    for asset in default_release["assets"]:
        relpath = release_versions.asset_path(asset)
        if not relpath:
            continue
        target = payload / relpath
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(release_cache / asset["name"], target)
    print(f"[ok] default memory-injection plugin: Release {default_release['tag']} "
          f"PLUGIN.SO={int(plugin['size']):,} B",
          flush=True)

    # 4) Validate the executable payloads before they can be packaged.
    check_arm_elf(payload / "A7R3EXT" / "PLUGIN.SO", 3, "PLUGIN.SO")
    if (payload / "A7R3EXT" / "PLUGIN.SO").stat().st_size > 2 * 1024 * 1024 - 1:
        raise SystemExit("PLUGIN.SO 超过新版加载器的 2 MiB 上限")
    for ko in ("FL4.KO", "LUT_PRB.KO", "A7R3_DMA.KO"):
        p = payload / "A7R3EXT" / ko
        if p.is_file():
            check_arm_elf(p, 1, ko)
    for required in ("A7R3EXT/PLUGIN.SO", "A7R3EXT/FL4.KO", "A7R3EXT/LUT_PRB.KO",
                     "LUT/default-18.bin", "LUT/a7r3-log-rec709.zplook"):
        if not (payload / required).is_file():
            raise SystemExit(f"SD 资源包缺少必需文件：{required}")

    # 5) Build the integrity manifest consumed by the app at runtime AND by
    #    our tests. Paths are always relative to the SD card root.
    files = []
    for p in sorted(payload.rglob("*")):
        if not p.is_file() or p.name == "payload_manifest.json":
            continue
        rel = p.relative_to(payload).as_posix()
        files.append({"path": rel, "size": p.stat().st_size, "sha256": sha256_file(p)})
    commit = git(repo, "rev-parse", "HEAD")
    commit_date = git(repo, "show", "-s", "--format=%cI", "HEAD")
    commit_subject = git(repo, "show", "-s", "--format=%s", "HEAD")
    sd_pack_date = git(repo, "show", "-s", "--format=%cI", "HEAD", "--", "sd_card")
    sd_pack_short = git(repo, "log", "-1", "--format=%h · %cs", "--", "sd_card")
    base_payload_version = f"SD 资源包 {git(repo, 'log', '-1', '--format=%cs', '--', 'sd_card')} · 仓库 main@{commit[:7]}"
    payload_version = (f"内存注入插件 v{default_release['version']}（上游 Release {default_release['tag']}）"
                       f" · 基线 main@{commit[:7]}")
    plugin_entry = next(f for f in files if f["path"] == "A7R3EXT/PLUGIN.SO")
    manifest = {
        "schema": 1,
        "payload_version": payload_version,
        "base_payload_version": base_payload_version,
        "source_commit": commit,
        "source_commit_date": commit_date,
        "sd_pack_date": sd_pack_date,
        "sd_pack_commit": sd_pack_short,
        "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "files": files,
        **release_versions.manifest_metadata_for_release(default_release, source="bundled"),
    }
    (payload / "payload_manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )

    # 6) Stage a sidecar root for the official camera worker. The upstream
    #    checkout stays clean; only this staging copy gets a backup-dir override.
    for name in ("tools", "prebuilt", "src", "sd_card", "docs"):
        copy_tree(repo / name, web_root / name)
    # Bundle the persistent-entry loader v1.2. Upstream main still ships v1.0,
    # which cannot expand /tmp_bt from the default 1 MiB tmpfs; a v3.6.x
    # PLUGIN.SO (>1 MiB) then fails with SDK_LDR_WRITE_FAIL. The v1.2 loader
    # remounts /tmp_bt to 16M before writing the plugin (upstream
    # feat/persistent-entry-flash). Its hashes are synchronised below/in
    # apply_camera_tool_patches.
    vendor_loader_dir = APP_DIR / "vendor" / "loader_v1.2"
    vendor_loader = vendor_loader_dir / "a7r3_loader_preload.so"
    if not vendor_loader.is_file():
        raise SystemExit(f"missing bundled loader v1.2: {vendor_loader}")
    shutil.copy2(vendor_loader, web_root / "prebuilt" / "a7r3_loader_preload.so")
    loader_source_dir = web_root / "src" / "loader"
    loader_source_dir.mkdir(parents=True, exist_ok=True)
    for name in ("a7r3_flash_loader.c", "a7r3_loader_check.c", "a7r3_loader_check.h"):
        src_file = vendor_loader_dir / name
        if src_file.is_file():
            shutil.copy2(src_file, loader_source_dir / name)
    # Development-mode launcher for the same official worker protocol. In
    # packaged builds this is replaced by the frozen a7r3-sidecar.exe.
    dev_worker = web_root / "desktop" / "backend"
    dev_worker.mkdir(parents=True, exist_ok=True)
    shutil.copy2(repo / "desktop" / "backend" / "sidecar.py", dev_worker / "sidecar.py")
    for name in ("requirements.txt", "一键注入拓展菜单.bat", "启动拓展菜单工具.bat",
                 "DISCLAIMER.md", "README.md"):
        if (repo / name).is_file():
            shutil.copy2(repo / name, web_root / name)

    from app.core.upstream_update import apply_camera_tool_patches, update_wanted
    apply_camera_tool_patches(web_root)

    # Record the ORIGINAL upstream Git blob ids of all allow-listed files.
    # The overlay updater compares remote tree entries against these blobs,
    # so our local camera-tool patches do not look like perpetual upstream
    # changes. Patched bytes never become the comparison baseline.
    blobs: dict[str, str] = {}
    for line in git(repo, "-c", "core.quotepath=false", "ls-tree", "-r", "HEAD").splitlines():
        left, sep, rel = line.partition("\t")
        parts = left.split()
        if sep and len(parts) == 3 and parts[1] == "blob" and update_wanted(rel):
            blobs[rel] = parts[2]
    (out / "upstream_blobs.json").write_text(
        json.dumps(blobs, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )

    # 7) Build metadata for the application's About/header widgets.
    meta = {
        "app_version": "0.4.2",
        "upstream_commit": commit,
        "upstream_commit_short": commit[:7],
        "upstream_commit_date": commit_date,
        "upstream_commit_subject": commit_subject,
        "sd_pack_commit": sd_pack_short,
        "sd_pack_date": sd_pack_date,
        "payload_version": payload_version,
        "payload_files": len(files),
        "payload_total_bytes": sum(f["size"] for f in files),
        "memory_plugin_version": default_release["version"],
        "memory_plugin_tag": default_release["tag"],
        "memory_plugin_size": plugin_entry["size"],
        "memory_plugin_sha256": plugin_entry["sha256"],
        "memory_plugin_source": "bundled",
        "plugin_sha256": sha256_file(payload / "A7R3EXT" / "PLUGIN.SO"),
        "plugin_size": (payload / "A7R3EXT" / "PLUGIN.SO").stat().st_size,
        "loader_sha256": sha256_file(web_root / "prebuilt" / "a7r3_loader_preload.so"),
        "loader_size": (web_root / "prebuilt" / "a7r3_loader_preload.so").stat().st_size,
        "prepared_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "repo_url": "https://github.com/Kevin2651486613/a7r3-ram-extension-menu",
    }
    (out / "build_meta.json").write_text(
        json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )

    # 8) Seed the upstream release selector. The app refreshes it online at
    #    runtime; an offline build still gets the pinned catalog.
    if releases_online is not None:
        seed_releases = releases_online
        seed_source = "github"
    else:
        print("[warn] 无法在线生成 Release 目录种子，使用内置固定目录", flush=True)
        seed_releases = release_versions.fallback_catalog()
        seed_source = "builtin"
    seed_payload = {
        "schema": 1,
        "source": seed_source,
        "fetched_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "releases": seed_releases,
    }
    (out / "release_catalog_seed.json").write_text(
        json.dumps(seed_payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )
    print(f"[ok] runtime staged at {out}")
    print(f"[ok] payload: {len(files)} files, {meta['payload_total_bytes']:,} bytes, {payload_version}")
    print(f"[ok] release catalog seed: {len(seed_releases)} versions ({seed_source})")
    print(f"[ok] plugin sha256: {meta['plugin_sha256']}")
    print(f"[ok] loader sha256: {meta['loader_sha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
