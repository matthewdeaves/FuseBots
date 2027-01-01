#!/bin/sh
# sources.sh BUILD [LAYER] -- the files of a build (classic or sdl) out of
# src/SOURCES, for the scripts that run where there is no CMake.
# sources.sh libs -- the files of clog, PeerTalk and GameKit that an SDL build
# needs, from CLOG_DIR, PEERTALK_DIR and GAMEKIT_DIR.
set -eu
[ $# -ge 1 ] || { echo "usage: $0 classic|sdl [LAYER] | libs" >&2; exit 2; }
if [ "$1" = libs ]; then
    for f in core/pt_core core/pt_memory core/pt_discovery core/pt_messaging \
             platform/posix/pt_posix; do
        echo "${PEERTALK_DIR:?}/src/$f.c"
    done
    echo "${CLOG_DIR:?}/src/clog_posix.c"
    # all of its portable part: a list here fell behind once
    for f in "${GAMEKIT_DIR:?}"/src/core/*.c; do echo "$f"; done
    echo "$GAMEKIT_DIR/src/platform/sdl/gk_time.c"
    echo "$GAMEKIT_DIR/src/platform/sdl/gk_file.c"
    exit 0
fi
awk -v build="$1" -v layer="${2:-}" '
    !/^#/ && NF == 3 && ($2 == build || $2 == "both") &&
    (layer == "" || $1 == layer) { print "src/" $3 }' \
    "$(dirname "$0")/../src/SOURCES"
