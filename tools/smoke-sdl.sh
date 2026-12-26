#!/usr/bin/env bash
#
# smoke-sdl.sh PROGRAM -- start a built SDL game without a screen, let it draw
# its menu and quit.  Fails if it does not, if its data is not found, or if it
# logs an error.  CI runs it on the Linux package and the macOS app.
#
#   tools/smoke-sdl.sh build-linux/FuseBots-VERSION-linux-x86_64/FuseBots
set -euo pipefail

[ $# -eq 1 ] || { echo "usage: $0 PROGRAM" >&2; exit 2; }
BIN="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
mkdir -p Library/Logs

HOME="$WORK" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    BT_SCREENSHOT="$WORK/menu.bmp" "$BIN" > out.txt 2>&1 &
pid=$!
# a hung game must fail the job, not stall it
( sleep 60; kill "$pid" 2>/dev/null ) > /dev/null 2>&1 &
watch=$!
rc=0
wait "$pid" || rc=$?
kill "$watch" 2>/dev/null || true

# on a Mac the log goes to ~/Library/Logs
LOG="FuseBots Log"
[ -f "$LOG" ] || LOG="Library/Logs/FuseBots Log"
fail() { echo "smoke: $1" >&2; cat out.txt "$LOG" >&2 || true; exit 1; }
[ "$rc" -eq 0 ] || fail "the game ended with status $rc"
[ -s menu.bmp ] || fail "no picture was drawn"
grep -q "Shutting down" "$LOG" || fail "the log does not reach the end"
if grep -E '\[ERR\]|drawing shapes|using the 8x8 font' "$LOG" >&2; then
    fail "errors or missing data"
fi
echo "smoke: $BIN started, drew its menu and quit"
