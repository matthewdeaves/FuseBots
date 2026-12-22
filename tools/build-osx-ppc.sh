#!/usr/bin/env bash
#
# build-osx-ppc.sh -- BomberTalk.app for Mac OS X 10.3.9 - 10.5 on PowerPC (G3+),
# cross-built on Linux with the home-server powerpc-apple-darwin container
# (it holds Apple's SDK: keep that image local).
#
# env:
#   SDL_SRC       panther SDL 2.0.3 source, see build-sdl2-ppc.sh
#                 (default ../panther-sdl2; read only, never built in)
#   PEERTALK_DIR  default ../peertalk        CLOG_DIR  default ../clog
#   OUT           default build-osx-ppc      (SDL is built once into OUT/sdl2)
#   PPC_DARWIN_IMG  default home-server/ppc-darwin-cross:1
#   JOBS / CPUS   default 2
set -euo pipefail

if [ "${1:-}" != --inside ]; then
  ROOT="$(cd "$(dirname "$0")/.." && pwd)"
  SDL_SRC="$(cd "${SDL_SRC:-$ROOT/../panther-sdl2}" && pwd)"
  PEERTALK_DIR="$(cd "${PEERTALK_DIR:-$ROOT/../peertalk}" && pwd)"
  CLOG_DIR="$(cd "${CLOG_DIR:-$ROOT/../clog}" && pwd)"
  OUT="${OUT:-$ROOT/build-osx-ppc}"
  mkdir -p "$OUT"
  OUT="$(cd "$OUT" && pwd)"
  exec docker run --rm --network none --cpus "${CPUS:-2}" \
    --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$ROOT:/bt:ro" -v "$SDL_SRC:/sdlsrc:ro" -v "$PEERTALK_DIR:/peertalk:ro" \
    -v "$CLOG_DIR:/clog:ro" -v "$OUT:/out" \
    "${PPC_DARWIN_IMG:-home-server/ppc-darwin-cross:1}" \
    bash /bt/tools/build-osx-ppc.sh --inside
fi

export PATH="/opt/ppc-darwin/bin:$PATH"
CC=powerpc-apple-darwin8-gcc
if [ ! -f /out/sdl2/lib/libSDL2.a ]; then
  echo "[ppc] building SDL 2.0.3"
  bash /bt/tools/build-sdl2-ppc.sh /sdlsrc /out/sdl2
fi

FLAGS="-mmacosx-version-min=10.3 -mcpu=750 -isysroot $PPC_SDK_103 -O2 -std=gnu89"
INCS="-I/bt/include -I/peertalk/include -I/peertalk/src/core -isystem /clog/include -isystem /out/sdl2/include -D_THREAD_SAFE"
DEFS="-DBT_POSIX -DPT_PLATFORM_POSIX"
rm -rf /out/obj
mkdir -p /out/obj

# The game sources are the list in build-sdl.sh.
SOURCES="$(sed -n '/^GAME_SOURCES="/,/^"/p' /bt/tools/build-sdl.sh | grep -o 'src/[a-z0-9_]*\.c')"
OBJS=""
for src in $SOURCES /peertalk/src/core/pt_core.c /peertalk/src/core/pt_memory.c \
           /peertalk/src/core/pt_discovery.c /peertalk/src/core/pt_messaging.c \
           /peertalk/src/platform/posix/pt_posix.c /clog/src/clog_posix.c; do
  case "$src" in /*) path="$src" ;; *) path="/bt/$src" ;; esac
  obj="/out/obj/$(basename "${src%.c}").o"
  # shellcheck disable=SC2086
  $CC $FLAGS -Wall -Wextra -Wno-unused-parameter $INCS $DEFS -c "$path" -o "$obj"
  OBJS="$OBJS $obj"
done

echo "[ppc] link"
# shellcheck disable=SC2086
$CC $FLAGS -static-libgcc $OBJS /out/sdl2/lib/libSDL2.a -liconv -lobjc -lm \
  -Wl,-framework,Cocoa -Wl,-framework,Carbon -Wl,-framework,IOKit \
  -Wl,-framework,CoreAudio -Wl,-framework,AudioUnit -Wl,-framework,AudioToolbox \
  -Wl,-framework,OpenGL -o /out/BomberTalk
powerpc-apple-darwin8-strip -S /out/BomberTalk
bash /bt/tools/make-app.sh /out/BomberTalk /out
powerpc-apple-darwin8-otool -hv /out/BomberTalk
powerpc-apple-darwin8-otool -L /out/BomberTalk
