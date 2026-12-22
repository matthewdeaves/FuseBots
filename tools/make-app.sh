#!/usr/bin/env bash
#
# make-app.sh -- wrap an SDL build of BomberTalk in a Mac OS X .app bundle.
#
#   tools/make-app.sh BINARY OUT_DIR      -> OUT_DIR/BomberTalk.app
#
# env: MIN (LSMinimumSystemVersion, default 10.3.9), VERSION (default 2.0)
# Plain POSIX tools only, so it runs on Linux and on any Mac.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,8p' "$0" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$1"
APP="$2/BomberTalk.app"
MIN="${MIN:-10.3.9}"
VERSION="${VERSION:-2.0}"

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/BomberTalk"
chmod 755 "$APP/Contents/MacOS/BomberTalk"
cp "$ROOT/resources/osx/BomberTalk.icns" "$APP/Contents/Resources/"

# Game data, laid out as assets_sdl.c looks it up.
for dir in gfx/sdl sfx/sdl font; do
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
    <key>CFBundleName</key>              <string>BomberTalk</string>
    <key>CFBundleDisplayName</key>       <string>BomberTalk</string>
    <key>CFBundleExecutable</key>        <string>BomberTalk</string>
    <key>CFBundleIconFile</key>          <string>BomberTalk</string>
    <key>CFBundleIdentifier</key>        <string>com.matthewdeaves.bombertalk</string>
    <key>CFBundleInfoDictionaryVersion</key> <string>6.0</string>
    <key>CFBundlePackageType</key>       <string>APPL</string>
    <key>CFBundleSignature</key>         <string>BTLK</string>
    <key>CFBundleVersion</key>           <string>$VERSION</string>
    <key>CFBundleShortVersionString</key><string>$VERSION</string>
    <key>LSMinimumSystemVersion</key>    <string>$MIN</string>
    <key>NSHighResolutionCapable</key>   <true/>
    <key>NSPrincipalClass</key>          <string>NSApplication</string>
    <key>NSLocalNetworkUsageDescription</key>
    <string>BomberTalk finds and plays with other players on your network.</string>
</dict>
</plist>
PLIST
printf 'APPLBTLK' > "$APP/Contents/PkgInfo"
echo "[app] $APP"
