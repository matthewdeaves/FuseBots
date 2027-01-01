#!/usr/bin/env bash
#
# release-classic.sh -- the classic downloads of a release: built from a clean
# clone of its tag, with the clog, PeerTalk and GameKit it names, by the one
# compiler that the gate and the bench use. No release may be slower than what
# was measured: the limits of tests/budget.txt are tried on the folder its file
# comes from, and a slow memcpy in a file stops it.
#
#   tools/release-classic.sh TAG OUT_DIR
#   tools/release-classic.sh check FILE...    only look for the slow memcpy
set -euo pipefail
COMPILER=sha256:f44cc73472c0a1bd7280015bdbe0e31cb36c0da9787afccc30d58ec13ad3d5a2
[ $# -ge 2 ] || { sed -n '3,11p' "$0" >&2; exit 2; }

# Retro68's C library has had two: a 68000 puts data at even addresses, and the
# older one copies byte by byte unless both addresses divide by 4. Here the test
# of the first: movel a0,d0; andil #1 or #3,d0; bne.
quick_copies() { # FILE...
    local f bad=0
    for f in "$@"; do
        if LC_ALL=C grep -qaP '\x20\x08\x02\x80\x00\x00\x00\x03\x66' "$f"; then
            echo "$f: the slow memcpy" >&2; bad=1
        elif ! LC_ALL=C grep -qaP '\x20\x08\x02\x80\x00\x00\x00\x01\x66' "$f"; then
            echo "$f: no memcpy that is known" >&2; bad=1
        fi
    done
    return $bad
}
if [ "$1" = check ]; then shift; quick_copies "$@"; exit; fi

[ "$(docker image inspect -f '{{.Id}}' home-server/retro68:1)" = "$COMPILER" ] ||
    { echo "home-server/retro68:1 is not $COMPILER" >&2; exit 1; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
[ -z "$(ls -A "$OUT")" ] || { echo "$OUT is not empty" >&2; exit 1; }
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git clone -q -c advice.detachedHead=false --branch "$1" "$ROOT" "$WORK/fusebots"
cd "$WORK/fusebots"
[ "$1" = "v$(cat VERSION)" ] || { echo "the file VERSION says $(cat VERSION)" >&2; exit 1; }
sh tools/fetch-deps.sh "$WORK"
unset RETRO68_TOOLCHAIN PEERTALK_DIR CLOG_DIR GAMEKIT_DIR PEERTALK_REF CLOG_REF GAMEKIT_REF PREFIX
IMG=$COMPILER CHECK=1 CMAKE_ARGS=-DFUSEBOTS_DEBUG=OFF OUT="$WORK/dist" \
    bash tools/build-classic.sh
grep -q 'budget_cycles .*Passed' "$WORK/dist/68k/ctest.log"

mkdir "$WORK/out"
docker run --rm --network none --user "$(id -u):$(id -g)" -v "$WORK:$WORK" \
    -v "$WORK/out:/out" --entrypoint bash "$COMPILER" \
    "$WORK/fusebots/tools/make-classic-disks.sh" "$WORK/dist" /out
cd "$WORK/out"
quick_copies FuseBots-68K.bin FuseBots-SE.bin FuseBots-SE-800K.dsk FuseBots-SE-800K.image
{ echo "# compiler: $COMPILER"; sha256sum -- FuseBots-*; } > SHA256SUMS-classic.txt
cp ./* "$OUT/"
cat SHA256SUMS-classic.txt
