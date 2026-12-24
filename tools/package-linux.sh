#!/usr/bin/env bash
#
# package-linux.sh -- build FuseBots and pack it, with its data, for Linux:
# OUT/FuseBots-VERSION-linux-ARCH.tar.gz. Unpack anywhere and run ./FuseBots.
# The machine needs SDL2 (libsdl2-2.0-0) and a C library as new as the build's.
#
# env: as build-sdl.sh, plus VERSION (default 2.0); OUT default build-linux
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OUT:-$ROOT/build-linux}"
VERSION="${VERSION:-2.0}"
NAME="FuseBots-$VERSION-linux-$(uname -m)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

OUT="$OUT/obj-sdl" bash "$ROOT/tools/build-sdl.sh"

rm -rf "${OUT:?}/$NAME"
mkdir -p "$OUT/$NAME"
cp "$OUT/obj-sdl/FuseBots" "$OUT/$NAME/"
strip "$OUT/$NAME/FuseBots"
# data next to the binary, where assets_sdl.c looks for it
cp "$ROOT/LICENSE" "$OUT/$NAME/"
cp "$ROOT/resources/font/LICENSE.txt" "$OUT/$NAME/FONT-LICENSE.txt"
for dir in gfx/sdl sfx/sdl font; do
  mkdir -p "$OUT/$NAME/resources/$dir"
  cp "$ROOT/resources/$dir"/* "$OUT/$NAME/resources/$dir/"
done
tar -C "$OUT" --owner=0 --group=0 -czf "$OUT/$NAME.tar.gz" "$NAME"
echo "[linux] $OUT/$NAME.tar.gz"
