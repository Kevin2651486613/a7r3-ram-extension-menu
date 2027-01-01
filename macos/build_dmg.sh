#!/bin/bash
# Build the drag-to-Applications DMG installer for A7R3 一键注入.
# Usage: macos/build_dmg.sh [app-path] [output-directory]
# Defaults: ../A7R3 一键注入.app and the directory that contains the app.
#
# The disk image uses a warm-paper background rendered by
# macos/make_dmg_background.swift (same palette and Songti wordmark as the app),
# one copy of the app, and a symlink named 应用程序 pointing at /Applications.
# Finder's .DS_Store is produced by briefly opening the writable image, applying
# the icon-view layout with AppleScript, then closing it before converting to
# compressed UDZO.

set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
  echo "[!] This build script only runs on macOS." >&2
  exit 1
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="${1:-$(cd "$ROOT/.." && pwd)/A7R3 一键注入.app}"
if [[ ! -d "$APP" || ! -x "$APP/Contents/MacOS/A7R3Injector" ]]; then
  echo "[!] Built app not found at: $APP" >&2
  echo "    Run macos/build_app.sh first, or pass the app path as the first argument." >&2
  exit 1
fi
APP="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"
OUT_DIR="${2:-$(cd "$(dirname "$APP")" && pwd)}"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"

for tool in hdiutil osascript sips tiffutil SetFile xcrun; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "[!] Required tool not found: $tool" >&2
    exit 1
  fi
done

APP_NAME="A7R3 一键注入"
INFO_PLIST="$APP/Contents/Info.plist"
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$INFO_PLIST")"
VOL_NAME="${APP_NAME} v${VERSION}"
FINAL_DMG="$OUT_DIR/${VOL_NAME}.dmg"

# Finder window geometry, matched to the 720x460 background artwork.
WINDOW_LEFT=200
WINDOW_TOP=120
WINDOW_WIDTH=720
WINDOW_HEIGHT=488
ICON_SIZE=104
ICON_TEXT_SIZE=13
APP_ICON_X=188
APP_ICON_Y=243
APPS_ICON_X=532
APPS_ICON_Y=243

TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/a7r3-dmg.XXXXXX")"
MOUNT="/Volumes/$VOL_NAME"
MOUNTED=0
cleanup() {
  if [[ "$MOUNTED" == "1" ]]; then
    /usr/bin/hdiutil detach "$MOUNT" -force >/dev/null 2>&1 || true
    rmdir "$MOUNT" >/dev/null 2>&1 || true
  fi
  rm -rf "$TMP_DIR"
}
trap cleanup EXIT

echo "[1/6] Rendering DMG background..."
mkdir -p "$TMP_DIR/art"
BG_BIN="$TMP_DIR/make_dmg_background"
xcrun --sdk macosx swiftc -O -swift-version 5 \
  "$ROOT/macos/make_dmg_background.swift" -o "$BG_BIN"
"$BG_BIN" "$TMP_DIR/art/bg.png" 1 "$VERSION"
"$BG_BIN" "$TMP_DIR/art/bg@2x.png" 2 "$VERSION"
/usr/bin/tiffutil -cathidpicheck "$TMP_DIR/art/bg.png" "$TMP_DIR/art/bg@2x.png" \
  -out "$TMP_DIR/art/background.tiff" >/dev/null

echo "[2/6] Staging volume contents..."
STAGE="$TMP_DIR/stage"
mkdir -p "$STAGE/.background"
/usr/bin/ditto "$APP" "$STAGE/${APP_NAME}.app"
ln -s /Applications "$STAGE/应用程序"
chmod 644 "$TMP_DIR/art/background.tiff"
/bin/cp "$TMP_DIR/art/background.tiff" "$STAGE/.background/background.tiff"
if [[ -f "$APP/Contents/Resources/AppIcon.icns" ]]; then
  /bin/cp "$APP/Contents/Resources/AppIcon.icns" "$STAGE/.VolumeIcon.icns"
  chmod 644 "$STAGE/.VolumeIcon.icns"
fi

echo "[3/6] Creating writable disk image..."
RW_DMG="$TMP_DIR/rw.dmg"
/usr/bin/hdiutil create -volname "$VOL_NAME" -srcfolder "$STAGE" \
  -ov -format UDRW -fs HFS+ "$RW_DMG" >"$TMP_DIR/hdiutil-create.log" 2>&1 || {
  cat "$TMP_DIR/hdiutil-create.log" >&2
  exit 1
}

echo "[4/6] Mounting and applying Finder layout..."
/usr/bin/hdiutil attach -readwrite -noverify -noautoopen -mountpoint "$MOUNT" "$RW_DMG" \
  >"$TMP_DIR/hdiutil-attach.log" 2>&1 || {
  cat "$TMP_DIR/hdiutil-attach.log" >&2
  exit 1
}
MOUNTED=1

# Custom volume icon (visible in Finder's sidebar / desktop).
/usr/bin/SetFile -a C "$MOUNT"

/usr/bin/osascript - "$VOL_NAME" "$WINDOW_LEFT" "$WINDOW_TOP" \
  "$WINDOW_WIDTH" "$WINDOW_HEIGHT" "$ICON_SIZE" "$ICON_TEXT_SIZE" \
  "$APP_ICON_X" "$APP_ICON_Y" "$APPS_ICON_X" "$APPS_ICON_Y" \
  "$APP_NAME" <<'APPLESCRIPT'
on run argv
  set volName to item 1 of argv
  set winLeft to (item 2 of argv) as integer
  set winTop to (item 3 of argv) as integer
  set winRight to winLeft + ((item 4 of argv) as integer)
  set winBottom to winTop + ((item 5 of argv) as integer)
  set iconSize to (item 6 of argv) as integer
  set textSize to (item 7 of argv) as integer
  set appPos to {(item 8 of argv) as integer, (item 9 of argv) as integer}
  set appsPos to {(item 10 of argv) as integer, (item 11 of argv) as integer}
  set appName to item 12 of argv
  tell application "Finder"
    tell disk volName
      open
      delay 1
      set containerWindow to container window
      set current view of containerWindow to icon view
      set toolbar visible of containerWindow to false
      set statusbar visible of containerWindow to false
      set the bounds of containerWindow to {winLeft, winTop, winRight, winBottom}
      set viewOptions to the icon view options of containerWindow
      set arrangement of viewOptions to not arranged
      set icon size of viewOptions to iconSize
      set text size of viewOptions to textSize
      set background picture of viewOptions to file ".background:background.tiff"
      -- Park dotfiles below the window; with AppleShowAllFiles=YES they would
      -- otherwise push the two visible icons off the artwork's circles.
      try
        set position of item ".background" of containerWindow to {188, 650}
      end try
      try
        set position of item ".fseventsd" of containerWindow to {532, 650}
      end try
      set position of item (appName & ".app") of containerWindow to appPos
      set position of item "应用程序" of containerWindow to appsPos
      update without registering applications
      delay 1
      close containerWindow
    end tell
  end tell
  delay 1
end run
APPLESCRIPT

sync
sleep 1
if [[ ! -s "$MOUNT/.DS_Store" ]]; then
  echo "[!] Finder did not write .DS_Store to the disk image." >&2
  exit 1
fi
/usr/bin/hdiutil detach "$MOUNT" >"$TMP_DIR/hdiutil-detach.log" 2>&1 || {
  sleep 2
  /usr/bin/hdiutil detach "$MOUNT" -force >"$TMP_DIR/hdiutil-detach.log" 2>&1
}
MOUNTED=0

echo "[5/6] Converting to compressed read-only DMG..."
/usr/bin/hdiutil convert "$RW_DMG" -format UDZO -imagekey zlib-level=9 \
  -ov -o "$FINAL_DMG" >"$TMP_DIR/hdiutil-convert.log" 2>&1 || {
  cat "$TMP_DIR/hdiutil-convert.log" >&2
  exit 1
}
chmod 644 "$FINAL_DMG"

GUIDE_SRC="$ROOT/docs/客户首次打开与放行指南.md"
if [[ -f "$GUIDE_SRC" ]]; then
  /bin/cp "$GUIDE_SRC" "$OUT_DIR/首次打开与放行指南.md"
  /bin/chmod 644 "$OUT_DIR/首次打开与放行指南.md"
fi

echo "[6/6] Done."
echo "[+] Built DMG: $FINAL_DMG"
