#!/usr/bin/env bash
#
# make-dmg.sh -- put a FuseBots.app in a disk image that 10.3.9 and later open.
#
#   tools/make-dmg.sh APP OUT.dmg
#
# On a Mac this is hdiutil. Elsewhere it is genisoimage (an ISO with Rock Ridge,
# so the program stays executable, and Apple's extensions): the one installed,
# or else one fetched into a throwaway Debian container, which needs network.
#
# env: DMG_IMG (that container's image, default debian:trixie-slim)
#      DMG_NET (its network, default bridge; host where bridges have no NAT)
set -euo pipefail
if [ $# -ne 2 ] || ! [ -d "$1" ]; then sed -n '2,11p' "$0" >&2; exit 2; fi
APP="$(cd "$1" && pwd)"
OUTDIR="$(cd "$(dirname "$2")" && pwd)"
DMG="$OUTDIR/$(basename "$2")"

STAGE="$(mktemp -d "$OUTDIR/dmg-stage.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
# beside the app, where a player sees them
for text in README LICENSE; do
  cp "$APP/Contents/Resources/$text.txt" "$STAGE/"
done
# the modes the copy on the image gets: its owner may write, or a copy dragged
# to a disk could not be replaced or deleted without a password
chmod 755 "$STAGE"
chmod -R u+rwX,go+rX,go-w "$STAGE"/*.app "$STAGE"/*.txt
rm -f "$DMG"

ISO_ARGS=(-quiet -V FuseBots -D -R -apple -no-pad)
if command -v hdiutil >/dev/null 2>&1; then
  hdiutil create -quiet -fs HFS+ -layout SPUD -format UDZO -volname FuseBots -srcfolder "$STAGE" "$DMG"
elif command -v genisoimage >/dev/null 2>&1; then
  genisoimage "${ISO_ARGS[@]}" -o "$DMG" "$STAGE"
else
  docker run --rm --network "${DMG_NET:-bridge}" -e OWNER="$(id -u):$(id -g)" -e NAME="$(basename "$DMG")" \
    -v "$STAGE:/stage:ro" -v "$OUTDIR:/out" "${DMG_IMG:-debian:trixie-slim}" sh -ec '
      apt-get update -qq >/dev/null
      apt-get install -y -qq --no-install-recommends genisoimage >/dev/null 2>&1
      genisoimage "$@" -o "/out/$NAME" /stage
      chown "$OWNER" "/out/$NAME"' sh "${ISO_ARGS[@]}" ||
    { echo "[dmg] could not fetch genisoimage; if the container has no network, try DMG_NET=host" >&2; exit 1; }
fi
echo "[dmg] $DMG"
