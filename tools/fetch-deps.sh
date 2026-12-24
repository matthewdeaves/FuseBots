#!/bin/sh
#
# fetch-deps.sh DIR -- get clog, PeerTalk and GameKit into DIR/clog,
# DIR/peertalk and DIR/gamekit at the versions CMakeLists.txt names (GIT_TAG), which is the one place to
# change them.  CI and the release build use it.
set -eu

[ $# -eq 1 ] || { echo "usage: $0 DIR" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

for lib in clog peertalk gamekit; do
    tag="$(grep -A3 "matthewdeaves/$lib.git" "$ROOT/CMakeLists.txt" |
           sed -n 's/.*GIT_TAG *\([^ ]*\).*/\1/p' | head -1)"
    [ -n "$tag" ] || { echo "no GIT_TAG for $lib in CMakeLists.txt" >&2; exit 1; }
    # a tag or a commit, which clone does not take
    git init -q "$1/$lib"
    git -C "$1/$lib" fetch -q --depth 1 \
        "https://github.com/matthewdeaves/$lib.git" "$tag"
    git -C "$1/$lib" -c advice.detachedHead=false checkout -q FETCH_HEAD
    echo "$lib $tag"
done
