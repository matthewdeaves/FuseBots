#!/usr/bin/env bash
#
# build-macos.sh -- universal (arm64 + x86_64) BomberTalk.app, run on a modern
# Mac with the command line tools. Not used for PowerPC (build-osx-ppc.sh).
#
# SDL2 comes from the official universal SDL2.framework (libsdl.org, placed in
# /Library/Frameworks or wherever SDL2_FRAMEWORK_DIR points); it is copied into
# the app. A single-architecture build against another SDL2 install:
#   ARCHS=arm64 SDL2_CONFIG=sdl2-config tools/build-macos.sh
#
# env: PEERTALK_DIR, CLOG_DIR, OUT (build-macos), ARCHS, MIN (11.0)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
PEERTALK_DIR="${PEERTALK_DIR:-$ROOT/../peertalk}"
CLOG_DIR="${CLOG_DIR:-$ROOT/../clog}"
OUT="${OUT:-$ROOT/build-macos}"
ARCHS="${ARCHS:-arm64 x86_64}"
MIN="${MIN:-11.0}"
FWDIR="${SDL2_FRAMEWORK_DIR:-/Library/Frameworks}"

ARCHFLAGS=""
for a in $ARCHS; do ARCHFLAGS="$ARCHFLAGS -arch $a"; done
if [ -n "${SDL2_CONFIG:-}" ]; then
  SDL_CFLAGS="-I$("$SDL2_CONFIG" --prefix)/include"
  SDL_LIBS="$("$SDL2_CONFIG" --libs)"
  FRAMEWORK=""
else
  FRAMEWORK="$FWDIR/SDL2.framework"
  [ -d "$FRAMEWORK" ] || { echo "no $FRAMEWORK (see the top of this script)" >&2; exit 1; }
  SDL_CFLAGS="-F$FWDIR"
  SDL_LIBS="-F$FWDIR -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks"
fi

SOURCES="$(sed -n '/^GAME_SOURCES="/,/^"/p' tools/build-sdl.sh | grep -o 'src/[a-z0-9_]*\.c')"
mkdir -p "$OUT"
# shellcheck disable=SC2086
clang $ARCHFLAGS -mmacosx-version-min="$MIN" -O2 -std=gnu89 -Wall -Wextra \
  -DBT_POSIX -DPT_PLATFORM_POSIX -Iinclude -I"$PEERTALK_DIR/include" \
  -I"$PEERTALK_DIR/src/core" -isystem "$CLOG_DIR/include" $SDL_CFLAGS \
  $SOURCES "$PEERTALK_DIR"/src/core/pt_{core,memory,discovery,messaging}.c \
  "$PEERTALK_DIR/src/platform/posix/pt_posix.c" "$CLOG_DIR/src/clog_posix.c" \
  $SDL_LIBS -o "$OUT/BomberTalk"

MIN="$MIN" bash tools/make-app.sh "$OUT/BomberTalk" "$OUT"
APP="$OUT/BomberTalk.app"
if [ -n "$FRAMEWORK" ]; then
  mkdir -p "$APP/Contents/Frameworks"
  cp -R "$FRAMEWORK" "$APP/Contents/Frameworks/"
fi
codesign --force --deep --sign - "$APP"      # ad hoc; arm64 will not run unsigned
lipo -info "$APP/Contents/MacOS/BomberTalk"
