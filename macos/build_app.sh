#!/bin/bash
# Build the native macOS GUI wrapper for the pure-RAM A7R3 extension menu.
# Usage: macos/build_app.sh [output-directory]
# Default output: the directory containing this repository.
#
# Build-time requirements:
#   - macOS Command Line Tools (clang, swiftc, iconutil, sips, codesign)
#   - a python.org framework Python 3.10+ with usb (pyusb), Cryptodome
#     (pycryptodomex), keystone-engine (set PYTHONPATH to a directory containing
#     these, or A7R3_DEPS_DIR); the same framework supplies the Python runtime
#     that is bundled into the app.
#   - the libusb-1.0.0.dylib shared library path via A7R3_LIBUSB_PATH
#   - the repository build/ directory already contains demo_native_tab7_ram.so and
#     the two dual_hud_*.bin caches (see README for the build command)
#   - optional: LLVM (clang + ld.lld) and the A7R3 v3.10 firmware /lib so the
#     build can precompile the bundled feature variants (full/photo/video/lite)
#     with tools/build_addon.py. Without them the app falls back to
#     build/demo_native_tab7_ram.so for the full preset; custom feature
#     combinations then need the toolchain at injection time.
# At runtime the app needs no system Python: the bundle carries its own pruned
# Python runtime (interpreter + standard library + OpenSSL), the Python
# dependencies and libusb.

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
PY_RUNTIME_SRC="$("$PYTHON_BIN" -c 'import sys; print(sys.base_prefix)')"
PY_RUNTIME_VER="$("$PYTHON_BIN" -c 'import sys; print("%d.%d" % sys.version_info[:2])')"
PY_RUNTIME_APP="$PY_RUNTIME_SRC/Resources/Python.app/Contents/MacOS/Python"
PY_RUNTIME_LIB="$PY_RUNTIME_SRC/Python"
PY_RUNTIME_STDLIB="$PY_RUNTIME_SRC/lib/python$PY_RUNTIME_VER"
if [[ ! -x "$PY_RUNTIME_APP" || ! -f "$PY_RUNTIME_LIB" || ! -d "$PY_RUNTIME_STDLIB" ]]; then
  echo "[!] Bundling the Python runtime requires a python.org framework Python (found base_prefix=$PY_RUNTIME_SRC)." >&2
  echo "    Install Python 3.10+ from python.org or set A7R3_PYTHON to its bin/python3." >&2
  exit 1
fi

echo "[1/7] Checking Python dependencies and tools..."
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

VARIANTS_DIR="$RESOURCES/variants"
mkdir -p "$VARIANTS_DIR"
echo "[2/7] Precompiling bundled feature variants (full/photo/video/lite)..."
for variant in full photo video lite; do
  if "$PYTHON_BIN" "$ROOT/tools/build_addon.py" --profile "$variant" --out "$VARIANTS_DIR/$variant.so" >"$TMP_DIR/variant-$variant.log" 2>&1; then
    echo "    built variants/$variant.so"
  else
    echo "[!] Could not build bundled variant '$variant':" >&2
    /bin/cat "$TMP_DIR/variant-$variant.log" >&2 || true
    rm -f "$VARIANTS_DIR/$variant.so"
    if [[ "$variant" == "full" ]]; then
      echo "[..] Falling back to build/demo_native_tab7_ram.so for the full preset." >&2
      /bin/cp "$ROOT/build/demo_native_tab7_ram.so" "$VARIANTS_DIR/full.so"
    else
      echo "[..] Skipping '$variant': this preset will need LLVM + firmware libraries at injection time." >&2
    fi
  fi
done

echo "[3/7] Building switch_senser helper..."
xcrun --sdk macosx clang -O2 -Wall -Wextra -isysroot "$SDK_PATH" -mmacosx-version-min=12.0 -arch "$ARCH" \
  "$ROOT/tools/macos/switch_senser.c" \
  -framework IOKit -framework CoreFoundation \
  -o "$RESOURCES/bin/switch_senser"

echo "[4/7] Compiling Swift app..."
(
  cd "$ROOT"
  xcrun --sdk macosx swiftc -O -swift-version 5 -target "$TARGET" -framework Cocoa -framework SwiftUI \
    macos/main.swift macos/AppDelegate.swift macos/Theme.swift macos/Components.swift \
    macos/FeatureCatalog.swift macos/AppModel.swift macos/RootView.swift macos/AboutView.swift \
    macos/SelfTest.swift \
    -o "$BUILD_APP/Contents/MacOS/$EXECUTABLE_NAME"
)

echo "[5/7] Assembling resources and app icon..."
cp "$ROOT/macos/Info.plist" "$BUILD_APP/Contents/Info.plist"
GUIDE_SRC="$ROOT/docs/客户首次打开与放行指南.md"
if [[ -f "$GUIDE_SRC" ]]; then
  /bin/cp "$GUIDE_SRC" "$RESOURCES/首次打开与放行指南.md"
fi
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

echo "[6/7] Bundling repo, Python runtime, Python packages, and libusb..."
/usr/bin/rsync -a \
  --exclude '.git' --exclude '.env.local' --exclude '__pycache__' --exclude '*.pyc' \
  --exclude '.DS_Store' --exclude '.venv' --exclude 'venv' \
  --exclude '.vscode' --exclude '.idea' --exclude 'CLAUDE.md' \
  --exclude 'firmware' --exclude 'extraction' --exclude 'experiments' \
  --exclude 're_notes' --exclude 'lut_cubes' \
  --exclude '*.cube' --exclude '*.CUBE' --exclude '*.local.h' \
  --exclude 'src/md3_demo_labels.h' \
  --exclude '*.log' --exclude '*.raw' --exclude '*.dump' \
  "$ROOT/" "$RESOURCES/repo/"

PY_RUNTIME="$RESOURCES/python-runtime"
PY_LIB_NAME="libpython$PY_RUNTIME_VER.dylib"
mkdir -p "$PY_RUNTIME/bin" "$PY_RUNTIME/lib"
/bin/cp "$PY_RUNTIME_APP" "$PY_RUNTIME/bin/python3"
/bin/cp "$PY_RUNTIME_LIB" "$PY_RUNTIME/lib/$PY_LIB_NAME"
chmod u+w "$PY_RUNTIME/bin/python3" "$PY_RUNTIME/lib/$PY_LIB_NAME"
/usr/bin/install_name_tool -change "$PY_RUNTIME_LIB" "@executable_path/../lib/$PY_LIB_NAME" "$PY_RUNTIME/bin/python3"
/usr/bin/install_name_tool -id "@rpath/$PY_LIB_NAME" "$PY_RUNTIME/lib/$PY_LIB_NAME"
/usr/bin/rsync -a \
  --exclude '__pycache__' --exclude '*.pyc' --exclude '.DS_Store' \
  --exclude 'test/' --exclude 'idlelib/' --exclude 'tkinter/' --exclude 'turtledemo/' \
  --exclude 'ensurepip/' --exclude 'pydoc_data/' --exclude 'site-packages/' --exclude 'config-*/' \
  "$PY_RUNTIME_STDLIB/" "$PY_RUNTIME/lib/python$PY_RUNTIME_VER/"

# GUI / test extensions that need frameworks we do not ship.
PY_DYNLOAD="$PY_RUNTIME/lib/python$PY_RUNTIME_VER/lib-dynload"
rm -f "$PY_DYNLOAD"/_curses*.so "$PY_DYNLOAD"/_curses_panel*.so "$PY_DYNLOAD"/_tkinter*.so \
  "$PY_DYNLOAD"/_zstd*.so "$PY_DYNLOAD"/_ctypes_test*.so "$PY_DYNLOAD"/xxlimited*.so \
  "$PY_DYNLOAD"/_test*.so "$PY_DYNLOAD"/_xxtestfuzz*.so

# hashlib/ssl extras shipped by python.org: carry their OpenSSL dylibs and point
# the extensions at the copies inside the bundle.
for lib in libcrypto.3.dylib libssl.3.dylib; do
  if [[ ! -f "$PY_RUNTIME_SRC/lib/$lib" ]]; then
    echo "[!] Missing $PY_RUNTIME_SRC/lib/$lib (needed by bundled hashlib/ssl)." >&2
    exit 1
  fi
  /bin/cp "$PY_RUNTIME_SRC/lib/$lib" "$PY_RUNTIME/lib/$lib"
done
chmod u+w "$PY_RUNTIME/lib/libcrypto.3.dylib" "$PY_RUNTIME/lib/libssl.3.dylib"
/usr/bin/install_name_tool -id "@loader_path/libcrypto.3.dylib" "$PY_RUNTIME/lib/libcrypto.3.dylib"
/usr/bin/install_name_tool -change "$PY_RUNTIME_SRC/lib/libcrypto.3.dylib" "@loader_path/libcrypto.3.dylib" "$PY_RUNTIME/lib/libssl.3.dylib" 2>/dev/null || true
/usr/bin/install_name_tool -id "@loader_path/libssl.3.dylib" "$PY_RUNTIME/lib/libssl.3.dylib"
for mod in _hashlib _ssl; do
  src="$(ls "$PY_RUNTIME_STDLIB/lib-dynload/${mod}".*.so 2>/dev/null | head -1 || true)"
  if [[ -z "$src" || ! -f "$src" ]]; then
    echo "[!] Missing standard extension ${mod} under $PY_RUNTIME_STDLIB/lib-dynload." >&2
    exit 1
  fi
  dst="$PY_DYNLOAD/$(basename "$src")"
  /bin/cp "$src" "$dst"
  chmod u+w "$dst"
  /usr/bin/install_name_tool -change "$PY_RUNTIME_SRC/lib/libcrypto.3.dylib" "@loader_path/../../libcrypto.3.dylib" "$dst" 2>/dev/null || true
  /usr/bin/install_name_tool -change "$PY_RUNTIME_SRC/lib/libssl.3.dylib" "@loader_path/../../libssl.3.dylib" "$dst" 2>/dev/null || true
done
for f in "$PY_RUNTIME/bin/python3" "$PY_RUNTIME/lib/$PY_LIB_NAME" \
  "$PY_RUNTIME/lib/libcrypto.3.dylib" "$PY_RUNTIME/lib/libssl.3.dylib" \
  "$PY_DYNLOAD"/_hashlib*.so "$PY_DYNLOAD"/_ssl*.so; do
  /usr/bin/codesign --force --sign - "$f" >/dev/null 2>&1
done

for pkg in usb Cryptodome keystone; do
  /usr/bin/rsync -a --exclude '__pycache__' --exclude '*.pyc' --exclude '.DS_Store' \
    "$DEPS_ROOT/$pkg/" "$RESOURCES/deps/python/$pkg/"
done
/bin/cp -L "$LIBUSB_SRC" "$RESOURCES/deps/lib/libusb-1.0.0.dylib"
chmod -R u+rwX,go+rX "$BUILD_APP/Contents"

echo "[7/7] Signing (ad-hoc) and verifying..."
/usr/bin/codesign --force --deep --sign - --identifier com.hxxx.a7r3-injector "$BUILD_APP" >/dev/null
/usr/bin/codesign --verify --deep --strict "$BUILD_APP"
/usr/bin/xattr -cr "$BUILD_APP" 2>/dev/null || true

case "$APP" in
  */"${APP_NAME}.app") ;;
  *) echo "[!] Refusing to replace unexpected path: $APP" >&2; exit 1 ;;
esac
rm -rf "$APP"
mv "$BUILD_APP" "$APP"
if [[ -f "$GUIDE_SRC" ]]; then
  /bin/cp "$GUIDE_SRC" "$OUT_DIR/首次打开与放行指南.md"
  /bin/chmod 644 "$OUT_DIR/首次打开与放行指南.md"
fi
echo "[+] Built: $APP"
