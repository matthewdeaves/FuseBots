#!/usr/bin/env bash
#
# check-release.sh -- download a release's files and check every one. Run on a
# current Mac, on the draft before publishing and again once it is public.
#
#   tools/check-release.sh TAG          a release on GitHub, draft or public
#   tools/check-release.sh TAG FOLDER   the same files, already on this Mac
set -uo pipefail
[ $# -ge 1 ] || { sed -n '3,8p' "$0" >&2; exit 2; }
TAG="$1"
REPO=matthewdeaves/FuseBots
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d)"
MNT="$WORK/mnt"
trap 'hdiutil detach -quiet "$MNT" 2>/dev/null; rm -rf "$WORK"' EXIT
BAD=0
ok() { echo "ok    $*"; }
bad() { echo "WRONG $*"; BAD=1; }
check() { local what="$1"; shift; if "$@" >"$WORK/out" 2>&1; then ok "$what"; else bad "$what"; sed 's/^/        /' "$WORK/out" | head -5; fi; }

DRAFT=true
if [ $# -ge 2 ]; then
  DIR="$(cd "$2" && pwd)"
else
  DIR="$WORK/files"
  gh release download "$TAG" -R "$REPO" -D "$DIR" || exit 1
  DRAFT="$(gh release view "$TAG" -R "$REPO" --json isDraft --jq .isDraft)"
fi

# every file the README and the notes link to is in the release
links="$(grep -ohE 'releases/(latest/download|download/[^/)]+)/[^)]+' "$ROOT/README.md" "$ROOT/docs/releases/$TAG.md" | sort -u)"
[ -n "$links" ] || bad "no download links found"
for name in $(echo "$links" | sed 's#.*/##' | sort -u) FuseBots-SE.bin; do
  check "$name is there" test -s "$DIR/$name"
done
if echo "$links" | grep -v '/latest/' | grep -qv "/download/$TAG/"; then bad "the notes link to another version"; fi

# the links work for somebody without an account, and give the same bytes
if [ "$DRAFT" = false ]; then
  for link in $links; do
    if curl -fsSL -o "$WORK/got" "https://github.com/$REPO/$link" && cmp -s "$WORK/got" "$DIR/${link##*/}"; then ok "$link"; else bad "$link"; fi
  done
fi

for sums in "$DIR"/SHA256SUMS-classic.txt "$DIR"/FuseBots-Mac-OS-X.dmg.sha256; do
  check "checksums in $(basename "$sums")" sh -c 'cd "$1" && shasum -a 256 -c "$2"' sh "$DIR" "$sums"
done

# the Mac app
DMG="$DIR/FuseBots-Mac-OS-X.dmg"
APP="$MNT/FuseBots.app"
check "disk image notarised" xcrun stapler validate "$DMG"
check "disk image accepted by Gatekeeper" spctl --assess --type open --context context:primary-signature "$DMG"
mkdir "$MNT"
check "disk image opens" hdiutil attach -quiet -nobrowse -readonly -mountpoint "$MNT" "$DMG"
check "app notarised" xcrun stapler validate "$APP"
check "app accepted by Gatekeeper" spctl --assess --type execute "$APP"
check "signature covers every part" codesign --verify --strict --all-architectures "$APP"
for arch in ppc i386 x86_64 arm64; do
  check "app has $arch" sh -c 'python3 -I "$1" --list "$2" | grep -q "^$3 "' sh "$ROOT/tools/fuse-mac.py" "$APP/Contents/MacOS/FuseBots" "$arch"
done
version="$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")"
check "app says it is ${TAG#v} (it says $version)" test "$version" = "${TAG#v}"

# the classic files
for name in SE 68K PPC-MacTCP PPC-OT; do
  check "FuseBots-$name.bin is a MacBinary program" python3 -I -c '
import sys
d = open(sys.argv[1], "rb").read()
assert d[0] == 0 and d[74] == 0 and d[65:73] == b"APPLFUSB", d[65:73]
n, r = int.from_bytes(d[83:87], "big"), int.from_bytes(d[87:91], "big")
assert len(d) >= 128 + (n + 127) // 128 * 128 + r, "cut short"' "$DIR/FuseBots-$name.bin"
done
check "floppy is 800K and HFS" python3 -I -c '
import sys
d = open(sys.argv[1], "rb").read()
assert len(d) == 819200 and d[1024:1026] == b"BD"
i = open(sys.argv[2], "rb").read()
assert i[84:84 + 819200] == d, "the two floppies differ"' "$DIR/FuseBots-SE-800K.dsk" "$DIR/FuseBots-SE-800K.image"
check "startup disks have boot blocks, and match" python3 -I -c '
import sys
d = open(sys.argv[1], "rb").read()
assert d[:2] == b"LK" and d[1024:1026] == b"BD"
h = open(sys.argv[2], "rb").read()
assert h[:2] == b"ER" and d[:4096] in h' "$DIR/FuseBots-20MB.dsk" "$DIR/HD1_FuseBots.hda"

[ "$BAD" = 0 ] && echo "ALL GOOD" || echo "PROBLEMS FOUND"
exit "$BAD"
