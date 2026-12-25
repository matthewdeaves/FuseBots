#!/usr/bin/env bash
#
# bench-se.sh -- builds the timing version, plays it on an emulated Mac SE and
# compares what it says with tests/budget.txt.
#
#   MACS=folder tools/bench-se.sh [OUT]
#
# MACS     has MacSE.ROM and a system disk se.hfs (System 6): Apple's, so they
#          are not here
# OUT      gets the program, its report and a picture of it (default build-bench)
# PROFILE  1: where the time of the busy scene went as well, by routine, into OUT/profile.txt
# GAMEKIT_DIR, PEERTALK_DIR, CLOG_DIR, IMG: as for build-classic.sh
set -euo pipefail
[ -n "${MACS:-}" ] || { sed -n '6,14s/^# \{0,1\}//p' "$0" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/build-bench}"
GK="$(cd "${GAMEKIT_DIR:-$ROOT/../gamekit}" && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

GAMEKIT_DIR="$GK" OUT="$OUT" CMAKE_ARGS="-DFUSEBOTS_PROFILE=ON" bash "$ROOT/tools/build-classic.sh" 68k
# the busy scene is played from 24 to 36 s after the start
SAMPLES="$([ -z "${PROFILE:-}" ] || echo 400)" EVERY=27 \
    sh "$GK/tools/start-se.sh" "$OUT/68k/FuseBots.bin" "$ROOT/tests/bench-se.dbg" "$OUT/run" "FuseBots Bench"
cat "$OUT/run/report"
if [ -n "${PROFILE:-}" ]; then
    # shellcheck disable=SC2016 # for the shell in the container
    docker run --rm --network none --user "$(id -u):$(id -g)" -v "$GK:/gk:ro" -v "$OUT:/o" -w /o \
        --entrypoint sh "${CC_IMAGE:-home-server/retro-ci:1}" -c \
        'cc -O2 -o seprof /gk/tools/seprof.c && ./seprof run/said 68k/FuseBots.code.bin.gdb top=40' > "$OUT/profile.txt"
    echo "profile: $OUT/profile.txt"
fi
sh "$ROOT/tools/budget.sh" bench "$OUT/run/report"
