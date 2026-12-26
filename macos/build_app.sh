#!/bin/bash
# Build the native macOS GUI wrapper for the pure-RAM A7R3 extension menu.
# Usage: macos/build_app.sh [output-directory]
# Default output: the directory containing this repository.
#
# Build-time requirements:
#   - macOS Command Line Tools (clang, swiftc, iconutil, sips, codesign)
#   - Python 3.10+ with usb (pyusb), Cryptodome (pycryptodomex), keystone-engine
#     (set PYTHONPATH to a directory containing these, or A7R3_DEPS_DIR)
#   - the libusb-1.0.0.dylib shared library path via A7R3_LIBUSB_PATH
#   - the repository build/ directory already contains demo_native_tab7_ram.so and
#     the two dual_hud_*.bin caches (see README for the build command)
# The runtime bundle is self-contained for these Python dependencies and libusb;
# LLVM and the firmware libraries are only needed to build the .so, not to run.

set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
  echo "[!] This build script only runs on macOS." >&2
  exit 1
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="${1:-$(cd "$ROOT/.." && pwd)}"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"

APP_NAME="A7R3 一键注入"
APP="$OUT_DIR/${APP_NAME}.app"
EXECUTABLE_NAME="A7R3Injector"

# Load optional local settings (gitignored) so rebuilds are one command.
if [[ -f "$ROOT/.env.local" ]]; then
  set -a
  source "$ROOT/.env.local"
  set +a
fi

PYTHON_BIN="${A7R3_PYTHON:-}"
if [[ -z "$PYTHON_BIN" ]]; then
  if [[ -x /Library/Frameworks/Python.framework/Versions/3.14/bin/python3 ]]; then
    PYTHON_BIN=/Library/Frameworks/Python.framework/Versions/3.14/bin/python3
  else
    PYTHON_BIN="$(command -v python3 || true)"
  fi
fi
if [[ -z "$PYTHON_BIN" || ! -x "$PYTHON_BIN" ]]; then
  echo "[!] Python 3 not found. Set A7R3_PYTHON to a Python 3.10+ interpreter." >&2
  exit 1
fi

echo "[1/6] Checking Python dependencies and tools..."
if [[ -n "${A7R3_DEPS_DIR:-}" ]]; then
  DEPS_ROOT="$A7R3_DEPS_DIR"
else
  DEPS_ROOT="$("$PYTHON_BIN" - <<'PY'
import os
import usb, Cryptodome, keystone
dirs = [os.path.dirname(os.path.abspath(m.__file__)) for m in (usb, Cryptodome, keystone)]
print(os.path.commonpath(dirs))
PY
)"
fi
for pkg in usb Cryptodome keystone; do
  if [[ ! -d "$DEPS_ROOT/$pkg" ]]; then
    echo "[!] Missing Python package '$pkg' under $DEPS_ROOT." >&2
    echo "    Set PYTHONPATH to a directory containing usb, Cryptodome and keystone (or set A7R3_DEPS_DIR)." >&2
    exit 1
  fi
done
if [[ ! -f "$DEPS_ROOT/keystone/libkeystone.dylib" ]]; then
  echo "[!] Missing keystone/libkeystone.dylib under $DEPS_ROOT." >&2
  exit 1
fi

LIBUSB_SRC="${A7R3_LIBUSB_PATH:-}"
if [[ -z "$LIBUSB_SRC" ]]; then
  for candidate in \
    /opt/homebrew/lib/libusb-1.0.0.dylib \
    /usr/local/lib/libusb-1.0.0.dylib \
    /opt/homebrew/opt/libusb/lib/libusb-1.0.0.dylib \
    /usr/local/opt/libusb/lib/libusb-1.0.0.dylib \
    /opt/local/lib/libusb-1.0.0.dylib; do
    if [[ -f "$candidate" ]]; then
      LIBUSB_SRC="$candidate"
      break
    fi
  done
fi
LIBUSB_SRC="${LIBUSB_SRC/#\~/$HOME}"
if [[ -z "$LIBUSB_SRC" || ! -f "$LIBUSB_SRC" ]]; then
  echo "[!] libusb-1.0.0.dylib not found. Set A7R3_LIBUSB_PATH to its full path." >&2
  exit 1
fi

for required in \
  "$ROOT/build/demo_native_tab7_ram.so" \
  "$ROOT/build/dual_hud_payload.bin" \
  "$ROOT/build/dual_hud_v2_payload.bin" \
  "$ROOT/prebuilt/a7r3_fl4.ko" \
  "$ROOT/prebuilt/default-18.bin"; do
  if [[ ! -f "$required" ]]; then
    echo "[!] Missing build input: $required" >&2
    exit 1
  fi
done

if ! command -v xcrun >/dev/null 2>&1; then
  echo "[!] xcrun not found. Install the macOS Command Line Tools first." >&2
  exit 1
fi

TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/a7r3-injector.XXXXXX")"
trap 'rm -rf "$TMP_DIR"' EXIT
BUILD_APP="$TMP_DIR/${APP_NAME}.app"
RESOURCES="$BUILD_APP/Contents/Resources"
mkdir -p "$BUILD_APP/Contents/MacOS" "$RESOURCES/bin" "$RESOURCES/deps/python" "$RESOURCES/deps/lib"

ARCH="$(uname -m)"
TARGET="${ARCH}-apple-macos12.0"
SDK_PATH="$(xcrun --sdk macosx --show-sdk-path)"

echo "[2/6] Building switch_senser helper..."
xcrun --sdk macosx clang -O2 -Wall -Wextra -isysroot "$SDK_PATH" -mmacosx-version-min=12.0 -arch "$ARCH" \
  "$ROOT/tools/macos/switch_senser.c" \
  -framework IOKit -framework CoreFoundation \
  -o "$RESOURCES/bin/switch_senser"

echo "[3/6] Compiling Swift app..."
(
  cd "$ROOT"
  xcrun --sdk macosx swiftc -O -swift-version 5 -target "$TARGET" -framework Cocoa \
    macos/main.swift macos/AppDelegate.swift \
    -o "$BUILD_APP/Contents/MacOS/$EXECUTABLE_NAME"
)

echo "[4/6] Assembling resources and app icon..."
cp "$ROOT/macos/Info.plist" "$BUILD_APP/Contents/Info.plist"
ICON_SRC="$ROOT/macos/AppIcon.png"
if [[ -f "$ICON_SRC" ]]; then
  ICONSET="$TMP_DIR/AppIcon.iconset"
  mkdir -p "$ICONSET"
  while read -r size name; do
    [[ -z "$size" ]] && continue
    /usr/bin/sips -z "$size" "$size" "$ICON_SRC" --out "$ICONSET/$name" >/dev/null
  done <<'ICONS'
16 icon_16x16.png
32 icon_16x16@2x.png
32 icon_32x32.png
64 icon_32x32@2x.png
128 icon_128x128.png
256 icon_128x128@2x.png
256 icon_256x256.png
512 icon_256x256@2x.png
512 icon_512x512.png
1024 icon_512x512@2x.png
ICONS
  /usr/bin/iconutil -c icns "$ICONSET" -o "$RESOURCES/AppIcon.icns"
else
  echo "[!] macos/AppIcon.png not found; building without an app icon" >&2
fi

echo "[5/6] Bundling repo, Python packages, and libusb..."
/usr/bin/rsync -a \
  --exclude '.git' --exclude '.env.local' --exclude '__pycache__' \
  --exclude '*.pyc' --exclude '.DS_Store' \
  "$ROOT/" "$RESOURCES/repo/"
for pkg in usb Cryptodome keystone; do
  /usr/bin/rsync -a --exclude '__pycache__' --exclude '*.pyc' --exclude '.DS_Store' \
    "$DEPS_ROOT/$pkg/" "$RESOURCES/deps/python/$pkg/"
done
/bin/cp -L "$LIBUSB_SRC" "$RESOURCES/deps/lib/libusb-1.0.0.dylib"
chmod -R u+rwX,go+rX "$BUILD_APP/Contents"

echo "[6/6] Signing (ad-hoc) and verifying..."
/usr/bin/codesign --force --deep --sign - --identifier com.hxxx.a7r3-injector "$BUILD_APP" >/dev/null
/usr/bin/codesign --verify --deep --strict "$BUILD_APP"
/usr/bin/xattr -cr "$BUILD_APP" 2>/dev/null || true

case "$APP" in
  */"${APP_NAME}.app") ;;
  *) echo "[!] Refusing to replace unexpected path: $APP" >&2; exit 1 ;;
esac
rm -rf "$APP"
mv "$BUILD_APP" "$APP"
echo "[+] Built: $APP"
