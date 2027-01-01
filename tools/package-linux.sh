#!/usr/bin/env bash
#
# package-linux.sh -- build FuseBots and pack it, with its data, for Linux:
# OUT/FuseBots-VERSION-linux-ARCH.tar.gz. Unpack anywhere and run ./FuseBots.
# The machine needs SDL2 (libsdl2-2.0-0) and a C library as new as the build's.
#
# env: as build-sdl.sh; OUT default build-linux. The version is in the file VERSION.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OUT:-$ROOT/build-linux}"
VERSION="$(cat "$ROOT/VERSION")"
NAME="FuseBots-$VERSION-linux-$(uname -m)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

OUT="$OUT/obj-sdl" bash "$ROOT/tools/build-sdl.sh"

rm -rf "${OUT:?}/$NAME"
mkdir -p "$OUT/$NAME"
cp "$OUT/obj-sdl/FuseBots" "$OUT/$NAME/"
strip "$OUT/$NAME/FuseBots"
cp "$ROOT/LICENSE" "$OUT/$NAME/LICENSE.txt"
sed "s/@VERSION@/$VERSION/" "$ROOT/resources/README.txt" > "$OUT/$NAME/README.txt"
cp "$ROOT/resources/font/LICENSE.txt" "$OUT/$NAME/FONT-LICENSE.txt"
# data next to the binary, where assets_sdl.c looks for it
for dir in gfx/sdl gfx/sdl128 sfx/sdl font; do
  mkdir -p "$OUT/$NAME/resources/$dir"
  cp "$ROOT/resources/$dir"/* "$OUT/$NAME/resources/$dir/"
done
tar -C "$OUT" --owner=0 --group=0 -czf "$OUT/$NAME.tar.gz" "$NAME"
echo "[linux] $OUT/$NAME.tar.gz"
