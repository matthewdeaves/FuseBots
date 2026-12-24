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
PEERTALK_DIR="${PEERTALK_DIR:-$REPO_ROOT/../peertalk}"
CLOG_DIR="${CLOG_DIR:-$REPO_ROOT/../clog}"
CC="${CC:-cc}"

OUT="$OUT" bash tools/build-sdl.sh

# shellcheck disable=SC2046
"$CC" -O1 -std=gnu89 -Wall -Wextra -DBT_POSIX -DPT_PLATFORM_POSIX \
    -Iinclude -I"$PEERTALK_DIR/include" -isystem "$CLOG_DIR/include" \
    $(pkg-config --cflags sdl2) tests/sdl_drive.c \
    $(ls "$OUT"/obj/*.o | grep -v '/main_posix\.o$') \
    $(pkg-config --libs sdl2) -lX11 -lpthread -lm -o "$OUT/sdl_drive"

mkdir -p "$OUT/drive"
RUN=()
[ -n "${DISPLAY:-}" ] || RUN=(xvfb-run -s "-screen 0 1600x1000x24")
# The game opens full screen; the window checks start from a window.
BT_WINDOW=off SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}" ${RUN[@]+"${RUN[@]}"} \
    "$OUT/sdl_drive" "$OUT/drive"
