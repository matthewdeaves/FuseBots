#!/usr/bin/env bash
#
# build-osx-notary-intel.sh -- the Intel slices of FuseBots for release, for Mac
# OS X 10.6 and later, run on a 10.7 Mac with Xcode 4.6. Apple notarises Intel code only
# when it is linked against a 10.9 or newer SDK, so SDK must be a real one
# (from Xcode 6.4, say); the oldest system is set apart from it, by MIN.
#
#   build-osx-notary-intel.sh [i386] [x86_64]       (default: both)
#
# env:
#   SDK           path to MacOSX10.10.sdk (required)
#   MIN           default 10.6
#   PEERTALK_DIR  default ../peertalk        CLOG_DIR  default ../clog
#   GAMEKIT_DIR   default ../gamekit
#   OUT           default build-osx-intel    JOBS      default 2
#   PROFILE=1     timing build (notes/performance.md)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
: "${SDK:?set SDK to a MacOSX10.9 or newer SDK}"
[ -d "$SDK/usr/include" ] || { echo "[x86_64] no SDK at $SDK" >&2; exit 1; }
PEERTALK_DIR="${PEERTALK_DIR:-$ROOT/../peertalk}"
CLOG_DIR="${CLOG_DIR:-$ROOT/../clog}"
GAMEKIT_DIR="${GAMEKIT_DIR:-$ROOT/../gamekit}"
OUT="${OUT:-$ROOT/build-osx-intel}"
MIN="${MIN:-10.6}"
JOBS="${JOBS:-2}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
export MACOSX_DEPLOYMENT_TARGET="$MIN"
# Xcode's own compiler: an older clang may come first in PATH.
XC="${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}"
export PATH="$XC/Toolchains/XcodeDefault.xctoolchain/usr/bin:$XC/usr/bin:$PATH"
# 2.0.22 is the newest SDL2 that Xcode 4.6 compiles.
SDL_VER=2.0.22
SDL_SHA256=fe7cbf3127882e3fc7259a75a0cb585620272c51745d3852ab9dd87960697f2e

DEFS="-DBT_POSIX -DPT_PLATFORM_POSIX -D_THREAD_SAFE"
if [ "${PROFILE:-0}" = 1 ]; then DEFS="$DEFS -DBT_PROFILE"; fi
SOURCES="$(tools/sources.sh sdl) $(PEERTALK_DIR="$PEERTALK_DIR" CLOG_DIR="$CLOG_DIR" GAMEKIT_DIR="$GAMEKIT_DIR" tools/sources.sh libs)"

build_sdl() { # ARCH FLAGS SDL_PREFIX
  local arch="$1" flags="$2" sdl="$3" key="$SDL_VER $MIN $SDK"
  [ "$(cat "$sdl/built-from" 2>/dev/null)" != "$key" ] || return 0
  echo "[$arch] building SDL $SDL_VER"
  TGZ="$OUT/SDL2-$SDL_VER.tar.gz"
  [ -f "$TGZ" ] || curl -fsSL -o "$TGZ" "https://www.libsdl.org/release/SDL2-$SDL_VER.tar.gz"
  [ "$(shasum -a 256 "$TGZ" | cut -d' ' -f1)" = "$SDL_SHA256" ] ||
    { echo "[$arch] $TGZ has the wrong checksum" >&2; exit 1; }
  rm -rf "$sdl" "$OUT/src-$arch"
  mkdir -p "$OUT/src-$arch"
  tar xzf "$TGZ" -C "$OUT/src-$arch" --strip-components 1
  # This clang cannot parse one attribute in the 10.10 Foundation headers. It
  # only advises ARC, which SDL does not use: blank it in a private copy.
  mkdir -p "$OUT/shadow/Foundation"
  sed 's/^#define NS_RETURNS_INNER_POINTER.*/#define NS_RETURNS_INNER_POINTER/' \
    "$SDK/System/Library/Frameworks/Foundation.framework/Headers/NSObjCRuntime.h" \
    > "$OUT/shadow/Foundation/NSObjCRuntime.h"
  ( cd "$OUT/src-$arch"
    CC="clang $flags" CFLAGS="-O2 $flags -I$OUT/shadow" LDFLAGS="$flags" \
      ./configure --prefix="$sdl" --build="$arch-apple-darwin11" --disable-shared \
      --enable-static --disable-render-metal --disable-video-x11 > "$OUT/sdl-$arch.log" 2>&1 &&
    make -j"$JOBS" >> "$OUT/sdl-$arch.log" 2>&1 &&
    make install >> "$OUT/sdl-$arch.log" 2>&1 ) ||
    { tail -30 "$OUT/sdl-$arch.log"; exit 1; }
  echo "$key" > "$sdl/built-from"
}

build() { # ARCH
  local arch="$1" flags="-arch $1 -isysroot $SDK -mmacosx-version-min=$MIN" sdl="$OUT/sdl2-$1"
  build_sdl "$arch" "$flags" "$sdl"
  # shellcheck disable=SC2046,SC2086
  clang $flags -O2 -std=gnu89 -Wall -Wextra $DEFS -Iinclude -I"$PEERTALK_DIR/include" \
    -I"$PEERTALK_DIR/src/core" -isystem "$CLOG_DIR/include" -I"$GAMEKIT_DIR/src/core" -I"$GAMEKIT_DIR/src/platform" -isystem "$sdl/include" -isystem "$sdl/include/SDL2" \
    $SOURCES \
    $("$sdl/bin/sdl2-config" --static-libs) -o "$OUT/FuseBots-$arch"
  strip -S "$OUT/FuseBots-$arch"
  otool -L "$OUT/FuseBots-$arch"
  otool -l "$OUT/FuseBots-$arch" | grep -A3 LC_VERSION_MIN
}

[ $# -gt 0 ] || set -- i386 x86_64
for arch in "$@"; do
  case "$arch" in i386|x86_64) build "$arch" ;; *) echo "unknown slice: $arch" >&2; exit 2 ;; esac
done
