#!/usr/bin/env bash
#
# release-mac.sh -- one notarised FuseBots disk image for PowerPC, Intel and
# Apple Silicon, from the slices the build scripts make. Run on a current Mac.
#
#   tools/release-mac.sh VERSION OUT_DIR PPC I386 X86_64 ARM64
#
# env:
#   SIGN_ID         the "Developer ID Application: ..." identity in the keychain
#   NOTARY_PROFILE  a profile saved with: xcrun notarytool store-credentials
#   PRECHECK        optional command, run on the image before it goes to Apple
set -euo pipefail
[ $# -eq 6 ] || { sed -n '2,11p' "$0" >&2; exit 2; }
: "${SIGN_ID:?set SIGN_ID}" "${NOTARY_PROFILE:?set NOTARY_PROFILE}"
VERSION="$1"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
shift 2
TOOLS="$(cd "$(dirname "$0")" && pwd)"
APP="$OUT/FuseBots.app"
PROGRAM="$APP/Contents/MacOS/FuseBots"
# No version in the name, so the README can link to the latest one.
DMG="$OUT/FuseBots-Mac-OS-X.dmg"

notarise() { # FILE
  local result
  result="$(xcrun notarytool submit "$1" --keychain-profile "$NOTARY_PROFILE" --wait --output-format json)"
  echo "$result" > "$1.notary.json"
  case "$result" in
    *'"status":"Accepted"'*|*'"status": "Accepted"'*) echo "[release] Apple accepted $(basename "$1")" ;;
    *) echo "[release] Apple refused $(basename "$1"): $result" >&2
       echo "[release] see: xcrun notarytool log ID --keychain-profile PROFILE" >&2; exit 1 ;;
  esac
}

names() { python3 -I "$TOOLS/fuse-mac.py" --list "$1" | cut -d' ' -f1 | tr '\n' ' '; }

python3 -I "$TOOLS/fuse-mac.py" "$OUT/FuseBots-fat" "$@"
VERSION="$VERSION" "$TOOLS/make-app.sh" "$OUT/FuseBots-fat" "$OUT"
xattr -cr "$APP"
codesign --force --sign "$SIGN_ID" --options runtime --timestamp "$APP"
codesign --verify --strict --all-architectures "$APP"
# Signing must not have dropped a slice.
[ "$(names "$PROGRAM")" = "ppc i386 x86_64 arm64 " ] ||
  { echo "[release] wrong slices: $(names "$PROGRAM")" >&2; exit 1; }

# The app gets its own ticket, so it opens offline once copied out.
rm -f "$OUT/app.zip"
ditto -c -k --keepParent "$APP" "$OUT/app.zip"
notarise "$OUT/app.zip"
xcrun stapler staple -q "$APP"

"$TOOLS/make-dmg.sh" "$APP" "$DMG"
codesign --force --sign "$SIGN_ID" --timestamp "$DMG"
if [ -n "${PRECHECK:-}" ]; then $PRECHECK "$DMG"; fi
notarise "$DMG"
xcrun stapler staple -q "$DMG"

spctl --assess --type execute -v "$APP"
spctl --assess --type open --context context:primary-signature -v "$DMG"
(cd "$OUT" && shasum -a 256 "$(basename "$DMG")" | tee "$(basename "$DMG").sha256")
