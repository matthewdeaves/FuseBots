#!/usr/bin/env bash
#
# build-osx-ppc.sh -- FuseBots.app and its disk image for Mac OS X 10.3.9 - 10.5 on PowerPC (G3+),
# cross-built on Linux in a container with a powerpc-apple-darwin toolchain
# (it holds Apple's SDK, so no such image is public: PPC_DARWIN_IMG names yours).
#
# env:
#   SDL_SRC       your own copy of the SDL source (read only, never built in).
#                 Unset: the pinned commit below is fetched into OUT/sdl-src,
#                 which needs git and, the first time, the network.
#   PROFILE=1     timing build (notes/performance.md)
#   PEERTALK_DIR  default ../peertalk        CLOG_DIR  default ../clog
#   GAMEKIT_DIR   default ../gamekit
#   OUT           default build-osx-ppc      (SDL is built once into OUT/sdl2)
#   PPC_DARWIN_IMG  default home-server/ppc-darwin-cross:1
#   JOBS / CPUS   default 2
set -euo pipefail

# The one SDL 2.0.3 tree known to build and run here: the Panther fork.
SDL_REPO=https://github.com/matthewdeaves/SDL
SDL_TAG=retro/panther-ppc-sdl1-fix-v2
SDL_COMMIT=1b299830ce15b9d4e8bf7bee3c14436ed5376506

die() { echo "[ppc] $*" >&2; exit 1; }

# Fetch the pinned commit once; a half-made fetch is started again.
fetch_sdl() {
  if [ "$(git -C "$1" rev-parse -q --verify HEAD 2>/dev/null)" != "$SDL_COMMIT" ] ||
     [ ! -f "$1/configure" ]; then
    echo "[ppc] fetching SDL $SDL_TAG from $SDL_REPO"
    rm -rf "$1"
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "$SDL_REPO" "$SDL_COMMIT" ||
      die "cannot fetch $SDL_COMMIT from $SDL_REPO; set SDL_SRC to a copy of it"
    git -C "$1" -c advice.detachedHead=false checkout -q FETCH_HEAD
  fi
}

# Refuse a tree that would fail halfway through a long build.
check_sdl() {
  local version
  if ! [ -f "$1/configure" ] || ! [ -f "$1/include/SDL_version.h" ]; then
    die "SDL_SRC=$1 is not an SDL source tree"
  fi
  version="$(awk '/#define SDL_(MAJOR_VERSION|MINOR_VERSION|PATCHLEVEL)[ \t]/ {printf "%s.", $3}' "$1/include/SDL_version.h")"
  if [ "$version" != 2.0.3. ] || ! [ -f "$1/src/joystick/darwin/SDL_sysjoystick_legacy.c" ]; then
    die "SDL_SRC=$1 is the wrong tree. Needed: tag $SDL_TAG ($SDL_COMMIT) of $SDL_REPO; unset SDL_SRC to fetch it"
  fi
}

if [ "${1:-}" != --inside ]; then
  ROOT="$(cd "$(dirname "$0")/.." && pwd)"
  PEERTALK_DIR="$(cd "${PEERTALK_DIR:-$ROOT/../peertalk}" && pwd)"
  CLOG_DIR="$(cd "${CLOG_DIR:-$ROOT/../clog}" && pwd)"
  GAMEKIT_DIR="$(cd "${GAMEKIT_DIR:-$ROOT/../gamekit}" && pwd)"
  OUT="${OUT:-$ROOT/build-osx-ppc}"
  mkdir -p "$OUT"
  OUT="$(cd "$OUT" && pwd)"
  if [ -z "${SDL_SRC:-}" ]; then
    SDL_SRC="$OUT/sdl-src"
    fetch_sdl "$SDL_SRC"
  fi
  [ -d "$SDL_SRC" ] || die "SDL_SRC=$SDL_SRC does not exist"
  SDL_SRC="$(cd "$SDL_SRC" && pwd)"
  check_sdl "$SDL_SRC"
  SDL_ID="$(git -C "$SDL_SRC" rev-parse -q --verify HEAD 2>/dev/null || echo unversioned)"
  [ "$SDL_ID" = "$SDL_COMMIT" ] || echo "[ppc] note: SDL_SRC is at $SDL_ID, not the pinned commit" >&2
  docker run --rm --network none --cpus "${CPUS:-2}" \
    --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -e PROFILE="${PROFILE:-0}" -e SDL_ID="$SDL_ID" \
    -v "$ROOT:/bt:ro" -v "$SDL_SRC:/sdlsrc:ro" -v "$PEERTALK_DIR:/peertalk:ro" \
    -v "$CLOG_DIR:/clog:ro" -v "$GAMEKIT_DIR:/gamekit:ro" -v "$OUT:/out" \
    "${PPC_DARWIN_IMG:-home-server/ppc-darwin-cross:1}" \
    bash /bt/tools/build-osx-ppc.sh --inside
  bash "$ROOT/tools/make-dmg.sh" "$OUT/FuseBots.app" "$OUT/FuseBots-$(cat "$ROOT/VERSION")-osx-ppc.dmg"
  exit 0
fi

export PATH="/opt/ppc-darwin/bin:$PATH"
CC=powerpc-apple-darwin8-gcc
# built again when the source or our patch is not the one the library came from
SDL_ID="$SDL_ID $(cksum < /bt/tools/sdl2-ppc-window.patch)"
if [ ! -f /out/sdl2/lib/libSDL2.a ] ||
   [ "$(cat /out/sdl2/source-commit 2>/dev/null)" != "$SDL_ID" ]; then
  echo "[ppc] building SDL 2.0.3"
  rm -rf /out/sdl2
  bash /bt/tools/build-sdl2-ppc.sh /sdlsrc /out/sdl2
  echo "$SDL_ID" > /out/sdl2/source-commit
fi

FLAGS="-mmacosx-version-min=10.3 -mcpu=750 -isysroot $PPC_SDK_103 -O2 -fwrapv -std=gnu89"
INCS="-I/bt/include -I/peertalk/include -I/peertalk/src/core -isystem /clog/include -I/gamekit/src/core -I/gamekit/src/platform -isystem /out/sdl2/include -isystem /out/sdl2/include/SDL2 -D_THREAD_SAFE"
DEFS="-DBT_POSIX -DPT_PLATFORM_POSIX"
if [ "${PROFILE:-0}" = 1 ]; then DEFS="$DEFS -DBT_PROFILE"; fi
rm -rf /out/obj
mkdir -p /out/obj

SOURCES="$(/bt/tools/sources.sh sdl) $(PEERTALK_DIR=/peertalk CLOG_DIR=/clog GAMEKIT_DIR=/gamekit /bt/tools/sources.sh libs)"
OBJS=""
for src in $SOURCES; do
  case "$src" in /*) path="$src" ;; *) path="/bt/$src" ;; esac
  obj="/out/obj/$(basename "${src%.c}").o"
  # shellcheck disable=SC2086
  $CC $FLAGS -Wall -Wextra $INCS $DEFS -c "$path" -o "$obj"
  OBJS="$OBJS $obj"
done

echo "[ppc] link"
# shellcheck disable=SC2086
$CC $FLAGS -static-libgcc $OBJS /out/sdl2/lib/libSDL2.a -liconv -lobjc -lm \
  -Wl,-framework,Cocoa -Wl,-framework,Carbon -Wl,-framework,IOKit \
  -Wl,-framework,CoreAudio -Wl,-framework,AudioUnit -Wl,-framework,AudioToolbox \
  -Wl,-framework,OpenGL -o /out/FuseBots
powerpc-apple-darwin8-strip -S /out/FuseBots
bash /bt/tools/make-app.sh /out/FuseBots /out
powerpc-apple-darwin8-otool -hv /out/FuseBots
powerpc-apple-darwin8-otool -L /out/FuseBots
