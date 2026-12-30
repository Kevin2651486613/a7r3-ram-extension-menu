#!/usr/bin/env bash
# Rebuild the two camera artifacts of the persistent-entry branch and check their sha256.
#
#   preload  -> build/a7r3_loader_preload.so          (installed on the camera as /etc/A7R3PRE.SO)
#                expected sha256 19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d (v1.2)
#   plugin   -> build/demo_native_tab7_ram_sd_payload.so (installed on the SD card as A7R3EXT/PLUGIN.SO)
#                delegates to tools/build_addon.py so it never drifts from the module manifest
#
# Usage:  tools/build_entry_artifacts.sh preload|plugin
# Env:    CLANG (default clang, needs ld.lld available as -fuse-ld=lld)
#         A7R3_FW_LIB_DIR  plugin only: firmware /lib dir with libc-2.11.2.so, libdl-2.11.2.so, libpthread-2.11.2.so
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
CLANG="${CLANG:-clang}"
OUT_DIR="$REPO/build"
MODE="${1:-}"

COMMON_FLAGS=(
  --target=arm-linux-gnueabi -march=armv7-a -mfloat-abi=soft
  -shared -fPIC -O2 -fuse-ld=lld -nostdlib -ffreestanding
  -fno-builtin -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables
  -fvisibility=hidden -Wall -Wextra -Werror -Wno-unused-parameter
  -Wl,-z,now -Wl,-Bsymbolic -Wl,-z,nocombreloc
)

check_sha() {  # $1 file, $2 expected
  local got
  got="$(sha256sum "$1" | cut -d' ' -f1)"
  if [ "$got" != "$2" ]; then
    echo "[!] sha256 mismatch for $1: got $got, expected $2" >&2
    exit 1
  fi
  echo "[+] $1 sha256 OK ($got)"
}

build_preload() {
  local out="$OUT_DIR/a7r3_loader_preload.so"
  mkdir -p "$OUT_DIR"
  (cd "$REPO" && "$CLANG" "${COMMON_FLAGS[@]}" -DA7R3_PRELOAD_MODE=1 \
      -Isrc -Isrc/core -Isrc/loader -o "$out" \
      src/core/a7r3_sys.c src/loader/a7r3_loader_check.c src/loader/a7r3_flash_loader.c)
  check_sha "$out" 19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d
}

build_plugin() {
  local fw="${A7R3_FW_LIB_DIR:-}"
  local out="$OUT_DIR/demo_native_tab7_ram_sd_payload.so"
  local extra=()
  if [ -n "$fw" ]; then
    extra+=(--fw-lib-dir "$fw")
  fi
  mkdir -p "$OUT_DIR"
  python3 "$REPO/tools/build_addon.py" --out "$out" "${extra[@]}"
  echo "[+] $out sha256 $(sha256sum "$out" | cut -d' ' -f1)"
}

case "$MODE" in
  preload) build_preload ;;
  plugin)  build_plugin ;;
  *) echo "usage: $0 preload|plugin" >&2; exit 2 ;;
esac
