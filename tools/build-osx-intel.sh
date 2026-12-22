#!/usr/bin/env bash
#
# build-osx-intel.sh -- the Intel half of FuseBots.app for Mac OS X 10.6 and
# later, run on an old Mac with Xcode 3 or 4. With PPC_BINARY (the program
# build-osx-ppc.sh made) the result is one app for PowerPC and Intel.
#
# env:
#   SDL2_I386, SDL2_X86_64  prefixes holding lib/libSDL2.a and include/SDL2
#   PPC_BINARY    a PowerPC FuseBots to join in (optional)
#   PEERTALK_DIR  default ../peertalk        CLOG_DIR  default ../clog
#   OUT           default build-osx-intel    CC        default gcc-4.2
#   PROFILE=1     timing build (notes/performance.md)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
PEERTALK_DIR="${PEERTALK_DIR:-$ROOT/../peertalk}"
CLOG_DIR="${CLOG_DIR:-$ROOT/../clog}"
OUT="${OUT:-$ROOT/build-osx-intel}"
CC="${CC:-/usr/bin/gcc-4.2}"
MIN="${MIN:-10.6}"
: "${SDL2_I386:?where is the i386 SDL2?}" "${SDL2_X86_64:?where is the x86_64 SDL2?}"

# gcc 4.2 has no immintrin.h, which newer SDL2 headers ask for
DEFS="-DBT_POSIX -DPT_PLATFORM_POSIX -D_THREAD_SAFE -DSDL_DISABLE_IMMINTRIN_H"
if [ "${PROFILE:-0}" = 1 ]; then DEFS="$DEFS -DBT_PROFILE"; fi
SOURCES="$(sed -n '/^GAME_SOURCES="/,/^"/p' tools/build-sdl.sh | grep -o 'src/[a-z0-9_]*\.c')"
SOURCES="$SOURCES $PEERTALK_DIR/src/core/pt_core.c $PEERTALK_DIR/src/core/pt_memory.c
  $PEERTALK_DIR/src/core/pt_discovery.c $PEERTALK_DIR/src/core/pt_messaging.c
  $PEERTALK_DIR/src/platform/posix/pt_posix.c $CLOG_DIR/src/clog_posix.c"
FRAMEWORKS="-framework Cocoa -framework Carbon -framework IOKit -framework CoreAudio
  -framework AudioUnit -framework AudioToolbox -framework OpenGL -framework ForceFeedback -framework CoreVideo"

mkdir -p "$OUT"
build() { # ARCH SDL_PREFIX
  echo "[intel] $1"
  # shellcheck disable=SC2086
  "$CC" -arch "$1" -mmacosx-version-min="$MIN" -O2 -std=gnu89 -Wall -Wextra \
    -Wno-unused-parameter $DEFS -Iinclude -I"$PEERTALK_DIR/include" \
    -I"$PEERTALK_DIR/src/core" -isystem "$CLOG_DIR/include" -isystem "$2/include" \
    $SOURCES "$2/lib/libSDL2.a" -liconv -lobjc -lm $FRAMEWORKS -o "$OUT/FuseBots-$1"
  strip -S "$OUT/FuseBots-$1"
}
build i386 "$SDL2_I386"
build x86_64 "$SDL2_X86_64"
# shellcheck disable=SC2086
lipo -create "$OUT/FuseBots-i386" "$OUT/FuseBots-x86_64" ${PPC_BINARY:-} -output "$OUT/FuseBots"
bash tools/make-app.sh "$OUT/FuseBots" "$OUT"
lipo -info "$OUT/FuseBots.app/Contents/MacOS/FuseBots"
