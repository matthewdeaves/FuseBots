#!/usr/bin/env bash
#
# test-sdl.sh -- build the SDL game and run tests/sdl_drive.c on an X server.
# Needs DISPLAY (an Xvfb will do; without one, xvfb-run is used if present),
# SDL 2.0.14+ and libX11. Captures are left in $OUT/drive.
# env: as build-sdl.sh.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"
OUT="${OUT:-$REPO_ROOT/build-sdl}"
export CLOG_DIR="${CLOG_DIR:-$REPO_ROOT/../clog}" PEERTALK_DIR="${PEERTALK_DIR:-$REPO_ROOT/../peertalk}"
export GAMEKIT_DIR="${GAMEKIT_DIR:-$REPO_ROOT/../gamekit}"

OUT="$OUT" TARGET=sdl_drive bash tools/build-sdl.sh

mkdir -p "$OUT/drive"
RUN=()
[ -n "${DISPLAY:-}" ] || RUN=(xvfb-run -s "-screen 0 1600x1000x24")
# The game opens full screen; the window checks start from a window.
BT_WINDOW=off SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}" ${RUN[@]+"${RUN[@]}"} \
    "$OUT/sdl_drive" "$OUT/drive"

# Without a window it must say so and end, not play on unseen.
if [ "$(uname)" = Linux ]; then
    OUT="$OUT" TARGET=FuseBots bash tools/build-sdl.sh
    echo 'void *SDL_CreateWindow(void) { return 0; }' |
        "${CC:-cc}" -shared -fPIC -x c -o "$OUT/nowindow.so" -
    rc=0
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy LD_PRELOAD="$OUT/nowindow.so" \
        timeout 20 "$OUT/FuseBots" > "$OUT/nowindow.txt" 2>&1 || rc=$?
    if [ "$rc" -ne 1 ] || ! grep -q "cannot open its window" "$OUT/nowindow.txt"
    then
        echo "without a window it ended with status $rc" >&2
        exit 1
    fi
    # The apps for Macs are built without CMake, from the lists of
    # tools/sources.sh: what is missing there is missing here as well.
    mapfile -t lists < <(tools/sources.sh sdl; tools/sources.sh libs)
    read -ra sdl < <(pkg-config --cflags --libs sdl2)
    "${CC:-cc}" -std=gnu89 -w -DBT_POSIX -DPT_PLATFORM_POSIX -Iinclude \
        -I"$PEERTALK_DIR/include" -I"$PEERTALK_DIR/src/core" -I"$CLOG_DIR/include" \
        -I"$GAMEKIT_DIR/src/core" -I"$GAMEKIT_DIR/src/platform" \
        "${lists[@]}" "${sdl[@]}" -lm -o "$OUT/from-lists"
fi
