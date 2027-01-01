#!/usr/bin/env bash
#
# build-macos.sh -- FuseBots.app for modern Macs, run on a Mac with Xcode or
# its command line tools. SDL2 is built from a pinned commit and linked in, so
# the app needs nothing installed. The slices for older Macs come from
# build-osx-ppc.sh and build-osx-notary-intel.sh; GameKit's tools/release joins them.
#
# env:
#   ARCHS         default "arm64"; "arm64 x86_64" for both
#   MIN           oldest macOS (default 11.0)
#   SDL_SRC       an SDL2 source tree to use in place of the pinned commit
#   PEERTALK_DIR  default ../peertalk        CLOG_DIR  default ../clog
#   GAMEKIT_DIR   default ../gamekit
#   OUT           default build-macos        JOBS      default 4
#   PROFILE=1     timing build (notes/performance.md)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
PEERTALK_DIR="${PEERTALK_DIR:-$ROOT/../peertalk}"
CLOG_DIR="${CLOG_DIR:-$ROOT/../clog}"
GAMEKIT_DIR="${GAMEKIT_DIR:-$ROOT/../gamekit}"
OUT="${OUT:-$ROOT/build-macos}"
ARCHS="${ARCHS:-arm64}"
MIN="${MIN:-11.0}"
JOBS="${JOBS:-4}"

SDL_REPO=https://github.com/libsdl-org/SDL
SDL_COMMIT=5d249570393f7a37e037abf22cd6012a4cc56a71    # release-2.32.10

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
if [ -z "${SDL_SRC:-}" ]; then
  SDL_SRC="$OUT/sdl-src"
  if [ "$(git -C "$SDL_SRC" rev-parse -q --verify HEAD 2>/dev/null)" != "$SDL_COMMIT" ]; then
    rm -rf "$SDL_SRC"
    git init -q "$SDL_SRC"
    git -C "$SDL_SRC" fetch -q --depth 1 "$SDL_REPO" "$SDL_COMMIT"
    git -C "$SDL_SRC" -c advice.detachedHead=false checkout -q FETCH_HEAD
  fi
fi

# SDL is built once for each source, architecture list and minimum system.
SDL_KEY="$(git -C "$SDL_SRC" rev-parse HEAD 2>/dev/null || echo unversioned) $ARCHS $MIN"
SDL="$OUT/sdl2"
if [ "$(cat "$SDL/built-from" 2>/dev/null)" != "$SDL_KEY" ]; then
  echo "[mac] building SDL2 ($SDL_KEY)"
  rm -rf "$SDL" "$OUT/sdl-build"
  cmake -S "$SDL_SRC" -B "$OUT/sdl-build" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="${ARCHS// /;}" -DCMAKE_OSX_DEPLOYMENT_TARGET="$MIN" \
    -DCMAKE_INSTALL_PREFIX="$SDL" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF \
    > "$OUT/sdl-configure.log" 2>&1 || { tail -30 "$OUT/sdl-configure.log"; exit 1; }
  cmake --build "$OUT/sdl-build" -j "$JOBS" --target install \
    > "$OUT/sdl-build.log" 2>&1 || { tail -40 "$OUT/sdl-build.log"; exit 1; }
  echo "$SDL_KEY" > "$SDL/built-from"
fi

ARCHFLAGS=""
for a in $ARCHS; do ARCHFLAGS="$ARCHFLAGS -arch $a"; done
DEFS="-DBT_POSIX -DPT_PLATFORM_POSIX"
if [ "${PROFILE:-0}" = 1 ]; then DEFS="$DEFS -DBT_PROFILE"; fi
SOURCES="$(tools/sources.sh sdl) $(PEERTALK_DIR="$PEERTALK_DIR" CLOG_DIR="$CLOG_DIR" GAMEKIT_DIR="$GAMEKIT_DIR" tools/sources.sh libs)"
# shellcheck disable=SC2046,SC2086
xcrun --sdk macosx clang $ARCHFLAGS -mmacosx-version-min="$MIN" -O2 -std=gnu89 -Wall -Wextra \
  $DEFS -Iinclude -I"$PEERTALK_DIR/include" \
  -I"$PEERTALK_DIR/src/core" -isystem "$CLOG_DIR/include" -I"$GAMEKIT_DIR/src/core" -I"$GAMEKIT_DIR/src/platform" -isystem "$SDL/include" -isystem "$SDL/include/SDL2" \
  $SOURCES \
  $("$SDL/bin/sdl2-config" --static-libs) -o "$OUT/FuseBots"
strip -S "$OUT/FuseBots"

MIN="$MIN" PART=1 "$GAMEKIT_DIR/tools/release/app.sh" release.conf "$(cat VERSION)" "$OUT" "$OUT/FuseBots"
codesign --force --sign - "$OUT/FuseBots.app"      # arm64 will not run unsigned
if otool -L "$OUT/FuseBots" | grep -E '^[[:space:]]' | grep -vE '[[:space:]](/usr/lib|/System)/'; then
  echo "[mac] the program needs a library outside the system (above)" >&2
  exit 1
fi
lipo -info "$OUT/FuseBots"
