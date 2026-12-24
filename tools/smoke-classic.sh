#!/usr/bin/env bash
#
# smoke-classic.sh -- start a classic build in the maxivmac emulator, let it
# play a round by itself, and pass or fail on what its log says.  A local
# check: it needs a Mac ROM and a system disk, which are Apple's and are
# neither here nor in CI.
#
#   tools/smoke-classic.sh EMULATOR ROM SYSTEM_DISK PROGRAM.bin OUT_DIR
#
#   EMULATOR      maxivmac
#   ROM           the ROM of the machine emulated
#   SYSTEM_DISK   a bootable HFS image; a copy is used, the file is not touched
#   PROGRAM.bin   an unattended build, which plays one round of bots and quits:
#                 CMAKE_ARGS=-DFUSEBOTS_AUTOPLAY=machines=1,bots=3,bestof=1,net=0 \
#                 OUT=build-auto tools/build-classic.sh 68k-se
#   OUT_DIR       pictures and the game's log
#
# It passes when the round was played to a result and the game then quit
# properly without logging an error.
#
# env: SMOKE_MODEL (MacSE), SMOKE_RAM (4M), SMOKE_PLAY (seconds from the start
# of the game to its end, 300), SMOKE_DISK_AT ("471 105") and SMOKE_APP_AT
# ("109 108"): where to double click the game's disk on the desktop and then the
# game in its window.  These depend on the system disk; if b-window.png shows no
# game icon there, set them from the pictures.
#
# Needs hfsutils.
set -euo pipefail

[ $# -eq 5 ] || { sed -n '3,31p' "$0" >&2; exit 2; }
EMU="$1"; ROM="$2"; SYS="$3"; BIN="$4"
for f in "$ROM" "$SYS" "$BIN"; do
    [ -f "$f" ] || { echo "smoke: no file $f" >&2; exit 2; }
done
command -v "$EMU" >/dev/null || { echo "smoke: cannot run $EMU" >&2; exit 2; }
command -v hformat >/dev/null || { echo "smoke: hfsutils is needed" >&2; exit 2; }
mkdir -p "$5"
OUT="$(cd "$5" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

export HOME="$WORK"          # hfsutils keeps the mounted volume's name there
cp "$SYS" "$WORK/system.hfs"
truncate -s 4M "$WORK/game.hfs"
hformat -l Smoke "$WORK/game.hfs" >/dev/null
hmount "$WORK/game.hfs" >/dev/null
hcopy -m "$BIN" ":FuseBots"
humount

double_click() {
    printf 'click %s hold 80ms\nwait for 100ms\nclick %s hold 80ms\n' "$1" "$1"
}
{
    echo "wait for 40s"
    echo "screenshot \"$OUT/a-desktop.png\""
    double_click "${SMOKE_DISK_AT:-471 105}"
    echo "wait for 6s"
    echo "screenshot \"$OUT/b-window.png\""
    double_click "${SMOKE_APP_AT:-109 108}"
    echo "wait for 30s"
    echo "screenshot \"$OUT/c-start.png\""
    echo "wait for $((${SMOKE_PLAY:-300} - 30))s"
    echo "screenshot \"$OUT/d-end.png\""
    echo "exit 0"
} > "$WORK/smoke.dbg"

rm -f "$OUT"/[a-d]-*.png "$OUT/FuseBots Log"
"$EMU" --headless --silent --model="${SMOKE_MODEL:-MacSE}" --rom="$ROM" \
    --ram="${SMOKE_RAM:-4M}" --speed=0 --eth=none \
    --dbg-script="$WORK/smoke.dbg" "$WORK/system.hfs" "$WORK/game.hfs"

fail() { echo "smoke: FAILED: $1 (pictures in $OUT)" >&2; exit 1; }
[ -s "$OUT/d-end.png" ] || fail "the emulator left no pictures"
hmount "$WORK/game.hfs" >/dev/null || fail "the game's disk is damaged"
hcopy -r ":FuseBots Log" "$OUT/log.mac" 2>/dev/null ||
    fail "the game wrote no log: it did not start, or logging is off in this build"
humount
tr '\r' '\n' < "$OUT/log.mac" > "$OUT/FuseBots Log"
rm "$OUT/log.mac"
has() { grep -q "$1" "$OUT/FuseBots Log"; }
has "RESULT round=" || fail "no round was played to its end"
has "AUTOPLAY done" || fail "the match did not end"
has "Shutting down" || fail "the game did not quit"
# the emulated Mac has no network, which the game may say
if grep -F '[ERR]' "$OUT/FuseBots Log" | grep -v "PT_Init failed" >&2; then
    fail "it logged an error"
fi
echo "smoke: $(basename "$BIN") played a round and quit"
grep "RESULT round=" "$OUT/FuseBots Log"
