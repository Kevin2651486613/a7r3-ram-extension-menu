"""User LUT pack helpers: staging .cube files and building a one-file payload."""
from __future__ import annotations

import hashlib
import json
import re
import shutil
from datetime import datetime
from pathlib import Path
from typing import Iterable

LUT_PACK_FILENAME = "custom-cubes.zplook"
LUT_PACK_REL = f"LUT/{LUT_PACK_FILENAME}"
ZPLOOK_MAGIC = b"ZPLOOK01"
MAX_PACK_LOOKS = 64
MAX_PACK_BYTES = 16 * 1024 * 1024
SOURCE_KEYS = ("std", "slog2", "slog3", "hlg")
SOURCE_LABELS = {
    "std": "标准（PP 关闭 / 原生风格）",
    "slog2": "S-Log2",
    "slog3": "S-Log3",
    "hlg": "HLG",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for block in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def detect_lut_source(path: str | Path, root: str | Path | None = None) -> str:
    """Match upstream cube_to_zplook.detect_source_from_path()."""
    p = Path(path)
    candidates: list[str] = []
    if root is not None:
        try:
            for part in p.resolve().relative_to(Path(root).resolve()).parent.parts:
                low = part.strip().lower()
                if low in SOURCE_KEYS:
                    return low
                candidates.append(low)
        except ValueError:
            pass
    candidates.append(p.stem.lower())
    for text in candidates:
        if re.search(r"s[-_]?log[-_]?3", text) or re.search(r"(?:^|[^a-z0-9])sl3(?:$|[^a-z0-9])", text) or "sl3sg3" in text:
            return "slog3"
        if re.search(r"s[-_]?log[-_]?2", text) or re.search(r"(?:^|[^a-z0-9])sl2(?:$|[^a-z0-9])", text) or "sl2sg3" in text:
            return "slog2"
        if re.search(r"(?:^|[^a-z0-9])hlg(?:$|[^a-z0-9])", text) or "hlg" in text:
            return "hlg"
    return "std"


def collect_cube_files(paths: Iterable[str | Path]) -> tuple[list[Path], list[str]]:
    """Expand files/folders into a de-duplicated list of .cube files."""
    found: list[Path] = []
    skipped: list[str] = []
    seen: set[str] = set()

    def add(p: Path) -> None:
        try:
            rp = p.resolve()
        except OSError:
            skipped.append(str(p))
            return
        key = str(rp).lower()
        if key in seen:
            return
        if rp.is_file() and rp.suffix.lower() == ".cube":
            seen.add(key)
            found.append(rp)
        else:
            skipped.append(str(p))

    for raw in paths:
        p = Path(raw)
        if p.is_dir():
            for child in sorted(p.rglob("*"), key=lambda x: str(x).lower()):
                if child.is_file() and child.suffix.lower() == ".cube" and not child.name.startswith("."):
                    add(child)
        elif p.is_file() and p.suffix.lower() == ".cube":
            add(p)
        else:
            skipped.append(str(p))
    return found, skipped


def stage_cube_files(paths: Iterable[str | Path], dest_root: str | Path, *,
                     source_override: str = "auto",
                     source_overrides: dict[str, str] | None = None) -> list[dict]:
    """Copy .cube files into source-named subfolders for upstream conversion."""
    root = Path(dest_root)
    root.mkdir(parents=True, exist_ok=True)
    if source_override != "auto" and source_override not in SOURCE_KEYS:
        raise ValueError(f"不支持的源色彩空间：{source_override}")
    records: list[dict] = []
    used: dict[str, set[str]] = {}
    for raw in paths:
        src = Path(raw).resolve()
        if not src.is_file() or src.suffix.lower() != ".cube":
            raise ValueError(f"不是有效的 .cube 文件：{src}")
        if source_override == "auto":
            mapped = (source_overrides or {}).get(str(src))
            source = mapped if mapped in SOURCE_KEYS else detect_lut_source(src)
        else:
            source = source_override
        dest_dir = root / source
        dest_dir.mkdir(parents=True, exist_ok=True)
        names = used.setdefault(source, set())
        stem = src.stem
        candidate = f"{stem}.cube"
        n = 2
        while candidate.lower() in names or (dest_dir / candidate).exists():
            candidate = f"{stem}-{n}.cube"
            n += 1
        names.add(candidate.lower())
        dst = dest_dir / candidate
        shutil.copyfile(src, dst)
        records.append({
            "original": str(src),
            "staged": str(dst),
            "name": src.name,
            "staged_name": candidate,
            "source": source,
            "size": dst.stat().st_size,
        })
    return records


def validate_zplook(path: str | Path) -> dict:
    p = Path(path)
    if not p.is_file():
        raise ValueError(f"生成的 LUT 包不存在：{p}")
    size = p.stat().st_size
    if size < len(ZPLOOK_MAGIC) or size > MAX_PACK_BYTES:
        raise ValueError(f"LUT 包大小异常：{size} 字节（上限 {MAX_PACK_BYTES}）")
    with p.open("rb") as fh:
        magic = fh.read(len(ZPLOOK_MAGIC))
    if magic != ZPLOOK_MAGIC:
        raise ValueError(f"生成的文件不是 A7R3 ZPLOOK01 包（magic={magic!r}）")
    return {"path": str(p), "size": size, "sha256": sha256_file(p)}


def build_custom_lut_payload(pack_path: str | Path, payload_dir: str | Path) -> dict:
    """Create a one-file SD payload for LUT/custom-cubes.zplook.

    The payload manifest is consumed by the existing transactional SDCardManager,
    so backup, verification and rollback all use the normal backup journal.
    """
    info = validate_zplook(pack_path)
    root = Path(payload_dir)
    if root.exists():
        shutil.rmtree(root)
    (root / "LUT").mkdir(parents=True, exist_ok=True)
    dst = root / "LUT" / LUT_PACK_FILENAME
    shutil.copyfile(Path(pack_path), dst)
    now = datetime.now().astimezone()
    manifest = {
        "schema": 1,
        "payload_version": f"用户 LUT 包 · {now.strftime('%Y-%m-%d %H:%M')}",
        "source_commit": "user-lut",
        "source_commit_date": now.isoformat(timespec="seconds"),
        "source_commit_subject": "用户自定义 LUT 包（.cube → ZPLOOK01）",
        "created_at": now.isoformat(timespec="seconds"),
        "files": [{
            "path": LUT_PACK_REL,
            "size": info["size"],
            "sha256": info["sha256"],
        }],
    }
    (root / "payload_manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n"
    )
    return {"payload_root": str(root), "pack": info, "manifest": manifest}
