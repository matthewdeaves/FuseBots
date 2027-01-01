#!/bin/sh
#
# fetch-deps.sh DIR [hub] -- get clog, PeerTalk and GameKit into DIR/clog,
# DIR/peertalk and DIR/gamekit, and with "hub" PeerTalk's hub into
# DIR/peertalk-hub, at the versions CMakeLists.txt and server/CMakeLists.txt
# name (GIT_TAG), which is the one place to change them.  CI and the release
# build use it.
set -eu

[ $# -eq 1 ] || [ "$#-${2:-}" = 2-hub ] || { echo "usage: $0 DIR [hub]" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

for lib in clog peertalk gamekit ${2:+peertalk-hub}; do
    file="$ROOT/CMakeLists.txt"
    [ "$lib" != peertalk-hub ] || file="$ROOT/server/CMakeLists.txt"
    tag="$(grep -B1 -A3 "matthewdeaves/$lib.git" "$file" |
           sed -n 's/.*GIT_TAG *\([^ ]*\).*/\1/p' | head -1)"
    [ -n "$tag" ] || { echo "no GIT_TAG for $lib in $file" >&2; exit 1; }
    # a tag or a commit, which clone does not take
    git init -q "$1/$lib"
    git -C "$1/$lib" fetch -q --depth 1 \
        "https://github.com/matthewdeaves/$lib.git" "$tag"
    git -C "$1/$lib" -c advice.detachedHead=false checkout -q FETCH_HEAD
    echo "$lib $tag"
done
