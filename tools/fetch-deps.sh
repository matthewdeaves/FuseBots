#!/bin/sh
#
# fetch-deps.sh DIR -- clone clog and PeerTalk into DIR/clog and DIR/peertalk
# at the versions CMakeLists.txt names (GIT_TAG), which is the one place to
# change them.  CI and the release build use it.
set -eu

[ $# -eq 1 ] || { echo "usage: $0 DIR" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

for lib in clog peertalk; do
    tag="$(grep -A3 "matthewdeaves/$lib.git" "$ROOT/CMakeLists.txt" |
           sed -n 's/.*GIT_TAG *\([^ ]*\).*/\1/p' | head -1)"
    [ -n "$tag" ] || { echo "no GIT_TAG for $lib in CMakeLists.txt" >&2; exit 1; }
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$tag" \
        "https://github.com/matthewdeaves/$lib.git" "$1/$lib"
    echo "$lib $tag"
done
