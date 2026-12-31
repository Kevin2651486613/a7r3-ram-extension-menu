#!/usr/bin/env python3
"""Build & verify Pure-RAM A7R3 v3.10 kernel modules (a7r3_lut_probe.ko, a7r3_fl4.ko)."""
import argparse
import hashlib
import subprocess
import sys
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
SDK_DIR = TOOLS_DIR.parent
KMOD_DIR = SDK_DIR / "src" / "kmod"
BUILD_DIR = SDK_DIR / "build"

if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))
from build_addon import resolve_llvm_bin, tool_exe  # noqa: E402

EXPECTED_VERMAGIC = "vermagic=3.0.27_nl-rt106+ SMP preempt mod_unload ARMv7 "
ALLOWED_RELOCS = {"R_ARM_ABS32", "R_ARM_CALL", "R_ARM_JUMP24", "R_ARM_V4BX"}
ALLOWED_UND_SYMS = {"kallsyms_lookup_name", "printk", "stop_machine", "on_each_cpu"}

KMOD_CFLAGS = [
    "--target=arm-linux-gnueabi",
    "-march=armv5te",
    "-marm",
    "-mfloat-abi=soft",
    "-Os",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-pic",
    "-fno-stack-protector",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Wno-unused-parameter",
]


def run_cmd(cmd: list[str]) -> str:
    res = subprocess.run(cmd, check=True, capture_output=True, text=True)
    return res.stdout


def verify_ko(readelf: Path, ko_path: Path, need_cleanup: bool) -> None:
    rels = run_cmd([str(readelf), "-rW", str(ko_path)])
    bad_rels = set()
    rel_types = set()
    for line in rels.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[0].isalnum() and len(parts[0]) == 8 and parts[2].startswith("R_ARM_"):
            rel_types.add(parts[2])
            if parts[2] not in ALLOWED_RELOCS:
                bad_rels.add(parts[2])
    if bad_rels:
        raise RuntimeError(f"{ko_path.name}: unsupported Linux 3.0 kernel relocations: {sorted(bad_rels)}")

    syms = run_cmd([str(readelf), "-sW", str(ko_path)])
    und_syms = set()
    has_this_mod = False
    has_init = False
    has_cleanup = False
    for line in syms.splitlines():
        parts = line.split()
        if len(parts) < 8:
            continue
        ndx, name = parts[6], parts[7]
        if ndx == "UND" and name:
            und_syms.add(name)
        elif name == "__this_module":
            has_this_mod = True
        elif name == "init_module" and parts[4] == "GLOBAL":
            has_init = True
        elif name == "cleanup_module" and parts[4] == "GLOBAL":
            has_cleanup = True

    bad_und = und_syms - ALLOWED_UND_SYMS
    if bad_und:
        raise RuntimeError(f"{ko_path.name}: unexpected undefined symbols: {sorted(bad_und)}")
    if not has_this_mod or not has_init:
        raise RuntimeError(f"{ko_path.name}: missing __this_module ({has_this_mod}) or init_module ({has_init})")
    if need_cleanup and not has_cleanup:
        raise RuntimeError(f"{ko_path.name}: missing cleanup_module")

    secs = run_cmd([str(readelf), "-SW", str(ko_path)])
    this_mod_sz = None
    for line in secs.splitlines():
        if " .gnu.linkonce.this_module " in line:
            parts = line.split(" .gnu.linkonce.this_module ", 1)[1].split()
            # PROGBITS <addr> <off> <size>
            if len(parts) >= 4:
                this_mod_sz = int(parts[3], 16)
                break
    if this_mod_sz != 0x13C:
        raise RuntimeError(f"{ko_path.name}: .gnu.linkonce.this_module size={this_mod_sz}, expected 0x13c")

    modinfo = run_cmd([str(readelf), "-p", ".modinfo", str(ko_path)])
    if EXPECTED_VERMAGIC not in modinfo:
        raise RuntimeError(f"{ko_path.name}: missing expected vermagic {EXPECTED_VERMAGIC!r}")

    data = ko_path.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    print(f"[+] Built & verified {ko_path} ({len(data)} bytes, sha256={sha[:16]}...)")
    print(f"    relocs={sorted(rel_types)} und={sorted(und_syms)}")


def build_ko(
    clang: Path,
    lld: Path,
    objcopy: Path,
    readelf: Path,
    c_srcs: list[Path],
    s_srcs: list[Path],
    out_ko: Path,
    need_cleanup: bool,
) -> None:
    obj_dir = BUILD_DIR / "kmod_obj"
    obj_dir.mkdir(parents=True, exist_ok=True)
    objs: list[Path] = []
    for src in c_srcs:
        obj = obj_dir / f"{src.stem}.o"
        cmd = [str(clang), *KMOD_CFLAGS, f"-I{KMOD_DIR}", "-c", str(src), "-o", str(obj)]
        print("[*] Compiling:", " ".join(cmd))
        subprocess.run(cmd, check=True)
        objs.append(obj)
    for src in s_srcs:
        obj = obj_dir / f"{src.stem}.o"
        cmd = [str(clang), "--target=arm-linux-gnueabi", "-march=armv5te", "-marm", "-c", str(src), "-o", str(obj)]
        print("[*] Assembling:", " ".join(cmd))
        subprocess.run(cmd, check=True)
        objs.append(obj)

    link_cmd = [str(lld), "-r", "-o", str(out_ko), *[str(o) for o in objs]]
    print("[*] Linking:", " ".join(link_cmd))
    subprocess.run(link_cmd, check=True)
    subprocess.run(
        [
            str(objcopy),
            "-R", ".ARM.exidx",
            "-R", ".rel.ARM.exidx",
            "-R", ".ARM.extab",
            "-R", ".rel.ARM.extab",
            str(out_ko),
        ],
        check=True,
    )
    verify_ko(readelf, out_ko, need_cleanup=need_cleanup)


def main() -> int:
    ap = argparse.ArgumentParser(description="Build A7R3 Pure-RAM Custom LUT kernel modules.")
    ap.add_argument("--llvm-bin", type=Path, default=None, help="Directory with clang, ld.lld, llvm-readelf")
    args = ap.parse_args()

    llvm_bin = resolve_llvm_bin(args.llvm_bin)
    if llvm_bin is None:
        print("[-] Could not find LLVM toolchain (clang/ld.lld). Pass --llvm-bin.", file=sys.stderr)
        return 1
    clang = tool_exe(llvm_bin, "clang")
    lld = tool_exe(llvm_bin, "ld.lld")
    objcopy = tool_exe(llvm_bin, "llvm-objcopy")
    readelf = tool_exe(llvm_bin, "llvm-readelf")

    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_lut_probe.c"],
        [KMOD_DIR / "meta_probe.S"],
        BUILD_DIR / "a7r3_lut_probe.ko",
        need_cleanup=True,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_fl4.c", KMOD_DIR / "a7r3_fl4_stub.c", KMOD_DIR / "a7r3_wb_stub.c"],
        [KMOD_DIR / "meta_fl4.S"],
        BUILD_DIR / "a7r3_fl4.ko",
        need_cleanup=False,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_bulb14.c"],
        [KMOD_DIR / "meta_bulb14.S"],
        BUILD_DIR / "a7r3_bulb14.ko",
        need_cleanup=True,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_staple.c"],
        [KMOD_DIR / "meta_staple.S"],
        BUILD_DIR / "a7r3_staple.ko",
        need_cleanup=True,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_hevc_probe.c"],
        [KMOD_DIR / "meta_hevc_probe.S"],
        BUILD_DIR / "a7r3_hevc_probe.ko",
        need_cleanup=True,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_hevc_pb_probe.c"],
        [KMOD_DIR / "meta_hevc_pb_probe.S"],
        BUILD_DIR / "a7r3_hevc_pb_probe.ko",
        need_cleanup=True,
    )
    build_ko(
        clang,
        lld,
        objcopy,
        readelf,
        [KMOD_DIR / "a7r3_aed_boost.c"],
        [KMOD_DIR / "meta_aed_boost.S"],
        BUILD_DIR / "a7r3_aed_boost.ko",
        need_cleanup=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
