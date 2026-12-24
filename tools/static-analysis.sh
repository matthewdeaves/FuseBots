#!/usr/bin/env bash
# shellcheck disable=SC2317 # the stages are called by name
#
# static-analysis.sh -- the analysers that need more than one command, over the
# SDL build's sources. What one command does is the health target
# (cmake --build build --target health); .clang-tidy lists tidy's checks.
#
#   PEERTALK_DIR=../peertalk CLOG_DIR=../clog GAMEKIT_DIR=../gamekit tools/static-analysis.sh [stage...]
#   stages: cppcheck tidy scan tests retro68      (default: all)
#
# env: OUT (default build-static), LLVM_BIN, RETRO68_TOOLCHAIN (for retro68)
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
export PEERTALK_DIR="${PEERTALK_DIR:-$PWD/../peertalk}" CLOG_DIR="${CLOG_DIR:-$PWD/../clog}" GAMEKIT_DIR="${GAMEKIT_DIR:-$PWD/../gamekit}"
OUT="${OUT:-$PWD/build-static}"
[ -z "${LLVM_BIN:-}" ] || PATH="$LLVM_BIN:$PATH"
mkdir -p "$OUT"

mapfile -t SRC < <(tools/sources.sh sdl)
read -ra SDL < <(pkg-config --cflags sdl2) || { echo "SDL2 dev package needed" >&2; exit 1; }
FLAGS=(-DBT_POSIX -DPT_PLATFORM_POSIX -I include -I "$PEERTALK_DIR/include" -isystem "$CLOG_DIR/include" -isystem "$GAMEKIT_DIR/src/core" -isystem "$GAMEKIT_DIR/src/platform" "${SDL[@]}")
[ "$(uname)" != Darwin ] || FLAGS+=(-isysroot "$(xcrun --show-sdk-path)")

run_cppcheck() {
  cppcheck --enable=warning,performance,portability,style --inconclusive --language=c \
    --std=c89 --platform=unix64 --check-level=exhaustive --quiet \
    --suppress=unusedFunction --suppress=staticFunction --suppress=variableScope \
    --suppress=missingIncludeSystem --suppress=constVariablePointer \
    --suppress=constParameterPointer --suppress=constParameterCallback \
    --inline-suppr --error-exitcode=2 "${FLAGS[@]}" "${SRC[@]}"
}

run_tidy() { clang-tidy --quiet "${SRC[@]}" -- -std=gnu89 "${FLAGS[@]}"; }

# An analyser that lacks one of these checks analyses nothing and still reports
# no bugs: ask only for those it knows, and fail on its own errors.
run_scan() {
  local known c en=()
  known="$(clang -cc1 -analyzer-checker-help -analyzer-checker-help-alpha
           clang -cc1 -analyzer-checker-help-developer)" 2>/dev/null
  for c in alpha.unix.cstring.OutOfBounds alpha.unix.cstring.BufferOverlap \
      alpha.core.TestAfterDivZero optin.taint.GenericTaint optin.taint.TaintedAlloc \
      optin.taint.TaintedDiv alpha.security.taint.GenericTaint \
      alpha.security.taint.TaintPropagation; do
    if grep -qw -- "$c" <<< "$known"; then en+=(-enable-checker "$c"); else echo "(no $c here)"; fi
  done
  rm -rf "$OUT/scan-build"
  # shellcheck disable=SC2016 # for the inner shell
  scan-build --use-cc=clang "${en[@]}" --status-bugs -o "$OUT/scan-build" \
    bash -ec 'out=$1; shift; n=$1; shift; src=("${@:1:n}"); shift "$n"
      for f in "${src[@]}"; do $CC -std=gnu89 "$@" -c "$f" -o "$out/scan.o"; done' \
    sh "$OUT" "${#SRC[@]}" "${SRC[@]}" "${FLAGS[@]}" 2>&1 | tee "$OUT/scan-build.txt"
  [ "${PIPESTATUS[0]}" = 0 ] && ! grep -qE '^error:|encountered problems' "$OUT/scan-build.txt"
}

run_tests() {
  make -C tests check BUILD="$OUT/tests" \
    SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -fno-omit-frame-pointer"
}

run_retro68() {
  [ -n "${RETRO68_TOOLCHAIN:-}" ] || { echo "skipped (RETRO68_TOOLCHAIN unset)"; return 0; }
  local arch f
  for arch in m68k powerpc; do
    for f in $(tools/sources.sh classic); do
      "$RETRO68_TOOLCHAIN/bin/$arch-apple-macos-gcc" -O2 -fanalyzer -std=gnu89 -Wall -Wextra \
        -I include -I "$PEERTALK_DIR/include" -I "$CLOG_DIR/include" \
        -I "$GAMEKIT_DIR/src/core" -I "$GAMEKIT_DIR/src/platform" -c "$f" -o /dev/null
    done
  done 2>&1 | tee "$OUT/retro68-all.txt"
  ! grep -q Wanalyzer "$OUT/retro68-all.txt"
}

[ $# -gt 0 ] || set -- cppcheck tidy scan tests retro68
bad=0
for stage in "$@"; do
  case "$stage" in cppcheck|tidy|scan|tests|retro68) ;; *) echo "unknown stage $stage" >&2; exit 2 ;; esac
  if "run_$stage" > "$OUT/$stage.txt" 2>&1; then
    echo "ok   $stage"
  else
    echo "FAIL $stage"; grep -E 'warning:|error:|FAIL' "$OUT/$stage.txt" | sort -u | head -40; bad=1
  fi
done
exit $bad
