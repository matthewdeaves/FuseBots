#!/usr/bin/env bash
#
# make-app.sh -- wrap an SDL build of FuseBots in a Mac OS X .app bundle.
#
#   tools/make-app.sh BINARY OUT_DIR      -> OUT_DIR/FuseBots.app
#
# env: MIN (LSMinimumSystemVersion, default 10.3.9)
# The version comes from the file VERSION.
# Plain POSIX tools only, so it runs on Linux and on any Mac.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,9p' "$0" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$1"
APP="$2/FuseBots.app"
MIN="${MIN:-10.3.9}"
VERSION="$(cat "$ROOT/VERSION")"

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/FuseBots"
chmod 755 "$APP/Contents/MacOS/FuseBots"
cp "$ROOT/resources/gfx/icons/FuseBots.icns" "$APP/Contents/Resources/"

cp "$ROOT/LICENSE" "$APP/Contents/Resources/LICENSE.txt"
sed "s/@VERSION@/$VERSION/" "$ROOT/resources/README.txt" > "$APP/Contents/Resources/README.txt"

# Game data, laid out as assets_sdl.c looks it up.
for dir in gfx/sdl gfx/sdl128 sfx/sdl font; do
  if ls "$ROOT/resources/$dir"/* >/dev/null 2>&1; then
    mkdir -p "$APP/Contents/Resources/$dir"
    cp "$ROOT/resources/$dir"/* "$APP/Contents/Resources/$dir/"
  else
    echo "[app] WARNING: resources/$dir is missing; the app will use fallbacks" >&2
  fi
done

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>              <string>FuseBots</string>
    <key>CFBundleDisplayName</key>       <string>FuseBots</string>
    <key>CFBundleExecutable</key>        <string>FuseBots</string>
    <key>CFBundleIconFile</key>          <string>FuseBots</string>
    <key>CFBundleIdentifier</key>        <string>com.matthewdeaves.fusebots</string>
    <key>CFBundleInfoDictionaryVersion</key> <string>6.0</string>
    <key>CFBundlePackageType</key>       <string>APPL</string>
    <key>CFBundleSignature</key>         <string>FUSB</string>
    <key>CFBundleVersion</key>           <string>$VERSION</string>
    <key>CFBundleShortVersionString</key><string>$VERSION</string>
    <key>LSMinimumSystemVersion</key>    <string>$MIN</string>
    <key>NSHighResolutionCapable</key>   <true/>
    <key>NSPrincipalClass</key>          <string>NSApplication</string>
    <key>NSLocalNetworkUsageDescription</key>
    <string>FuseBots finds and plays with other players on your network.</string>
</dict>
</plist>
PLIST
printf 'APPLFUSB' > "$APP/Contents/PkgInfo"
echo "[app] $APP"
