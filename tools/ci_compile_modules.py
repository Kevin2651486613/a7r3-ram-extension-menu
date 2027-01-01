#!/usr/bin/env python3
"""Compile selected i18n translation units for each real feature profile.

This is compile-only diagnostics: it deliberately does not link the add-on or
claim that camera firmware symbols are resolvable.
"""
from __future__ import annotations

import argparse
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import build_addon  # noqa: E402


TARGET_SOURCES = (
    "src/core/a7r3_i18n.c",
    "src/modules/a7r3_native_tab7.c",
    "src/modules/a7r3_video_mod.c",
    "src/modules/a7r3_lut.c",
    "src/modules/a7r3_shutter_sfx.c",
)

COMMON_FLAGS = (
    "--target=arm-linux-gnueabi",
    "-march=armv7-a",
    "-mfloat-abi=soft",
    "-fPIC",
    "-O2",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-exceptions",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-fvisibility=hidden",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Wno-unused-parameter",
)

WATCH_PREFIXES = ("__aeabi_", "__gnu_", "__atomic_", "__stack_chk_")
WATCH_EXACT = {"memcpy", "memmove", "memset", "memcmp", "printf", "snprintf"}


def profile_plan(manifest: dict) -> list[dict]:
    """Return the requested TUs and exact feature macros for each manifest profile."""
    profiles = manifest.get("profiles", {})
    feature_map = {entry["id"]: entry for entry in manifest.get("features", [])}
    core_sources = list(manifest.get("core_sources", []))
    plans = []
    for profile_name, requested in profiles.items():
        enabled, _auto_added, disabled = build_addon.resolve_features(manifest, list(requested))
        present = set(core_sources)
        for feature_id in enabled:
            present.update(feature_map[feature_id].get("sources", []))
        selected_sources = [source for source in TARGET_SOURCES if source in present]
        defines = [
            f"-D{feature_map[fid]['macro']}=1" for fid in enabled
        ] + [
            f"-D{feature_map[fid]['macro']}=0" for fid in disabled
        ]
        plans.append({
            "profile": profile_name,
            "enabled": enabled,
            "disabled": disabled,
            "sources": selected_sources,
            "defines": defines,
        })
    return plans


def _tool(name: str, llvm_bin: Path | None = None) -> str:
    if llvm_bin is not None:
        candidate = build_addon.tool_exe(llvm_bin, name)
        if candidate.is_file():
            return str(candidate)
    found = shutil.which(name)
    if not found:
        raise RuntimeError(f"Required tool not found on PATH: {name}")
    return found


def _run_dump(command: list[str], destination: Path) -> str:
    result = subprocess.run(command, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    destination.write_text(result.stdout, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(f"Diagnostic command failed ({result.returncode}): {' '.join(command)}")
    return result.stdout


def _undefined_symbols(symbol_text: str) -> list[str]:
    names = []
    for line in symbol_text.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[6] == "UND" and parts[-1] not in ("", "0"):
            names.append(parts[-1].split("@", 1)[0])
    return sorted(set(names))


def _watchlisted(name: str) -> bool:
    return name in WATCH_EXACT or name.startswith(WATCH_PREFIXES)


def run_diagnostics(output_dir: Path, compiler: str, readelf: str, llvm_size: str) -> list[dict]:
    manifest = build_addon.load_manifest()
    plans = profile_plan(manifest)
    output_dir.mkdir(parents=True, exist_ok=True)
    results = []

    for plan in plans:
        profile = plan["profile"]
        for relative_source in plan["sources"]:
            source = ROOT / relative_source
            stem = Path(relative_source).stem
            object_dir = output_dir / profile
            object_dir.mkdir(parents=True, exist_ok=True)
            obj = object_dir / f"{stem}.armv7.o"
            command = [
                compiler, *COMMON_FLAGS,
                *build_addon.clang_warning_compat_flags(compiler),
                f"-I{ROOT / 'src'}",
                f"-I{ROOT / 'src/core'}",
                f"-I{ROOT / 'src/modules'}",
                *plan["defines"],
                "-c", str(source), "-o", str(obj),
            ]
            log_path = object_dir / f"{stem}.compile.txt"
            completed = subprocess.run(
                command, cwd=ROOT, text=True,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            )
            log_path.write_text(
                "$ " + shlex.join(command) + "\n" + completed.stdout,
                encoding="utf-8",
            )
            if completed.returncode:
                results.append({
                    "profile": profile,
                    "source": relative_source,
                    "object": str(obj.relative_to(ROOT)),
                    "bytes": obj.stat().st_size if obj.exists() else 0,
                    "undefined": [],
                    "watch": [],
                    "sections": [],
                    "ok": False,
                    "error": completed.stdout.strip()[-5000:],
                })
                continue

            _run_dump([readelf, "-SW", str(obj)], object_dir / f"{stem}.sections.txt")
            symbols = _run_dump([readelf, "-sW", str(obj)], object_dir / f"{stem}.symbols.txt")
            _run_dump([readelf, "-rW", str(obj)], object_dir / f"{stem}.relocations.txt")
            size_text = _run_dump([llvm_size, "-A", str(obj)], object_dir / f"{stem}.size.txt")
            undefined = _undefined_symbols(symbols)
            watch = [name for name in undefined if _watchlisted(name)]
            size_rows = []
            for line in size_text.splitlines():
                fields = line.split()
                if len(fields) >= 2 and fields[1].isdigit():
                    size_rows.append((fields[0], int(fields[1])))
            results.append({
                "profile": profile,
                "source": relative_source,
                "object": str(obj.relative_to(ROOT)),
                "bytes": obj.stat().st_size,
                "undefined": undefined,
                "watch": watch,
                "sections": size_rows,
                "ok": True,
                "error": "",
            })

    return results


def write_summary(results: list[dict], output_dir: Path) -> str:
    lines = [
        "# ARMv7 profile translation-unit diagnostics",
        "",
        f"Compiled translation units: **{len(results)}**",
        "",
        "| Status | Profile | Source | Object bytes | Named UND symbols | Watchlist |",
        "|---|---|---|---:|---:|---|",
    ]
    for item in results:
        lines.append(
            f"| {'PASS' if item['ok'] else 'FAIL'} | {item['profile']} "
            f"| `{item['source']}` | {item['bytes']} "
            f"| {len(item['undefined'])} | "
            f"{', '.join(item['watch']) if item['watch'] else '—'} |"
        )
        if not item["ok"]:
            lines.extend(["", f"**Compile failure: {item['profile']}/{item['source']}**", "", "```text", item["error"], "```"])
    lines.extend([
        "",
        "Undefined symbols are reported, not treated as link failures: individual "
        "translation units naturally reference other project objects and camera/runtime APIs.",
        "Watchlist prefixes include compiler helpers (`__aeabi_*`, `__gnu_*`, "
        "`__atomic_*`, `__stack_chk_*`) plus common memory/formatting functions.",
        "This is compile-only evidence. It does not establish cross-file linking, "
        "firmware symbol availability, final ELF invariants, runtime behavior or camera validation.",
        "",
        "Per-object section headers, symbol tables, all relocation sections, size reports "
        "and compiler logs are stored under `build/ci_obj_diag/`.",
    ])
    summary = "\n".join(lines) + "\n"
    (output_dir / "SUMMARY.md").write_text(summary, encoding="utf-8")
    step_summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if step_summary:
        with open(step_summary, "a", encoding="utf-8") as handle:
            handle.write(summary)
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build/ci_obj_diag")
    parser.add_argument("--compiler", default=os.environ.get("CC", "clang"))
    parser.add_argument("--llvm-bin", type=Path, default=None)
    args = parser.parse_args()
    try:
        readelf = _tool("llvm-readelf", args.llvm_bin)
        llvm_size = _tool("llvm-size", args.llvm_bin)
        output_dir = args.out_dir.expanduser().resolve()
        results = run_diagnostics(output_dir, args.compiler, readelf, llvm_size)
        summary = write_summary(results, output_dir)
    except (OSError, RuntimeError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    print(summary)
    failures = [item for item in results if not item["ok"]]
    if failures:
        print(f"ERROR: {len(failures)} of {len(results)} ARMv7 translation-unit compiles failed.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
