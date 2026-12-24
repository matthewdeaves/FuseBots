#!/usr/bin/env bash
#
# smoke-classic.sh -- start a classic build in the maxivmac emulator and take
# pictures of it.  A local check: it needs a Mac ROM and a system disk, which
# are Apple's and are neither here nor in CI.
#
#   tools/smoke-classic.sh EMULATOR ROM SYSTEM_DISK PROGRAM.bin OUT_DIR
#
#   EMULATOR      maxivmac
#   ROM           the ROM of the machine emulated
#   SYSTEM_DISK   a bootable HFS image; a copy is used, the file is not touched
#   PROGRAM.bin   build-68k-se/FuseBots.bin for an SE, build-68k/ for a Mac II
#   OUT_DIR       pictures and the game's log, if it wrote one
#
# env: SMOKE_MODEL (MacSE), SMOKE_RAM (4M), SMOKE_DISK_AT ("471 105") and
# SMOKE_APP_AT ("109 108"): where to double click the game's disk on the
# desktop and then the game in its window.  These depend on the system disk;
# if b-window.png shows no game icon there, set them from the pictures.
#
# Needs hfsutils.  It does not judge the pictures: look at them.  d-game.png
# should show the FuseBots menu.
set -euo pipefail

[ $# -eq 5 ] || { sed -n '3,22p' "$0" >&2; exit 2; }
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
    echo "wait for 30s"
    echo "screenshot \"$OUT/d-game.png\""
    echo "exit 0"
} > "$WORK/smoke.dbg"

rm -f "$OUT"/[a-d]-*.png "$OUT/FuseBots Log"
"$EMU" --headless --silent --model="${SMOKE_MODEL:-MacSE}" --rom="$ROM" \
    --ram="${SMOKE_RAM:-4M}" --speed=0 --eth=none \
    --dbg-script="$WORK/smoke.dbg" "$WORK/system.hfs" "$WORK/game.hfs"

[ -s "$OUT/d-game.png" ] || { echo "smoke: the emulator left no pictures" >&2; exit 1; }
# only a debug build writes one, and the last lines may not be on the disk yet
if hmount "$WORK/game.hfs" >/dev/null 2>&1; then
    hcopy -r ":FuseBots Log" "$OUT/FuseBots Log" 2>/dev/null || true
    humount
fi
echo "smoke: pictures in $OUT -- look at d-game.png"
