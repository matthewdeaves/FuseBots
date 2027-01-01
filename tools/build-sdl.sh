#!/usr/bin/env bash
#
# build-sdl.sh -- the SDL game for this computer (Linux or macOS), with CMake;
# tools/build-macos.sh makes the app for modern Macs.
#
# env:
#   PEERTALK_DIR  peertalk checkout (default: ../peertalk)
#   CLOG_DIR      clog checkout     (default: ../clog)
#   GAMEKIT_DIR   gamekit checkout  (default: ../gamekit)
#   CC            compiler          (default: cc)
#   OUT           output dir        (default: build-sdl)
#   TARGET        CMake target      (default: FuseBots)
#   JOBS          make jobs         (default: 2)
#   PROFILE=1     timing build (notes/performance.md): plays one fixed round,
#                 logs the figures to "FuseBots Log" and quits
#   SDL203_INCLUDE  SDL 2.0.3 headers for the API check
#                   (default: ../panther-sdl2/include; skipped if absent)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OUT:-$ROOT/build-sdl}"
export CLOG_DIR="${CLOG_DIR:-$ROOT/../clog}" PEERTALK_DIR="${PEERTALK_DIR:-$ROOT/../peertalk}"
export GAMEKIT_DIR="${GAMEKIT_DIR:-$ROOT/../gamekit}"

cmake -S "$ROOT" -B "$OUT" \
  -DFUSEBOTS_PROFILE="$([ "${PROFILE:-0}" = 1 ] && echo ON || echo OFF)" \
  -DBT_NEED_SDL=ON -DSDL203_INCLUDE="${SDL203_INCLUDE:-$ROOT/../panther-sdl2/include}"
targets=("${TARGET:-FuseBots}")
[ ! -d "$OUT/sdl203" ] || targets+=(sdl203_api)
"$ROOT/tools/optimised.sh" "$OUT"
cmake --build "$OUT" -j "${JOBS:-2}" --target "${targets[@]}"
echo "[sdl] $OUT/${targets[0]}"
