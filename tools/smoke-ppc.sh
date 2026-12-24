#!/usr/bin/env bash
#
# smoke-ppc.sh -- start a PowerPC classic build under Mac OS 9 in QEMU, let it
# play a round by itself, and pass or fail on what its log says. A local check:
# the system disk is Apple's and is neither here nor in CI.
#
#   tools/smoke-ppc.sh SYSTEM_DISK PROGRAM.bin OUT_DIR [QEMU_ARGS...]
#
#   SYSTEM_DISK   Mac OS 9 on a bootable disk image that QEMU can read; changes
#                 go to a temporary file, the image is not touched
#   PROGRAM.bin   an unattended build, which plays one round of bots and quits:
#                 CMAKE_ARGS=-DFUSEBOTS_AUTOPLAY=machines=1,bots=3,bestof=1,net=0 \
#                 OUT=build-auto tools/build-classic.sh ppc-ot
#   OUT_DIR       pictures and the game's log
#   QEMU_ARGS     e.g. -L FOLDER, where the image needs another video driver
#
# It passes when the round was played to a result and the game then quit
# properly without logging an error.
#
# env: SMOKE_BOOT (seconds from power on to an idle Finder, 240) and SMOKE_PLAY
# (seconds from the start of the game to its end, 240). On a busy computer give
# both more. QEMU (qemu-system-ppc).
#
# Needs QEMU and hfsutils. The game is started from the keyboard, so nothing
# depends on where icons are.
set -euo pipefail

[ $# -ge 3 ] || { sed -n '3,27p' "$0" >&2; exit 2; }
SYS="$1"; BIN="$2"
mkdir -p "$3"
OUT="$(cd "$3" && pwd)"
shift 3
QEMU="${QEMU:-qemu-system-ppc}"
for f in "$SYS" "$BIN"; do [ -f "$f" ] || { echo "smoke: no file $f" >&2; exit 2; }; done
for t in "$QEMU" qemu-img hformat; do
    command -v "$t" >/dev/null || { echo "smoke: cannot run $t" >&2; exit 2; }
done
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export HOME="$WORK"          # hfsutils keeps the mounted volume's name there
DISK="$WORK/game.img"
fail() { echo "smoke: FAILED: $1 (pictures in $OUT)" >&2; exit 1; }

# Mac OS 9 mounts a hard disk only by a driver on that disk. The game's disk
# takes the partition map and the drivers from the system disk; its own 16 MB
# are where the first Mac partition starts there.
qemu-img create -q -f qcow2 -b "$(realpath "$SYS")" \
    -F "$(qemu-img info "$SYS" | sed -n 's/^file format: //p')" "$WORK/system.qcow2"
qemu-img dd -f qcow2 -O raw bs=512 count=8192 "if=$WORK/system.qcow2" "of=$DISK"
u32() { od -An -tu4 --endian=big -j "$1" -N4 "$DISK" | tr -d ' '; }
put32() { # OFFSET VALUE
    # shellcheck disable=SC2059 # the format is the four bytes
    printf "$(printf '\\x%02x\\x%02x\\x%02x\\x%02x' $(($2 >> 24 & 255)) \
        $(($2 >> 16 & 255)) $(($2 >> 8 & 255)) $(($2 & 255)))" |
        dd of="$DISK" bs=1 seek="$1" conv=notrunc 2>/dev/null
}
SIZE=32768
entry=0
for i in $(seq "$(u32 $((512 + 4)))"); do
    at=$((512 * i))
    type="$(dd if="$DISK" bs=1 skip=$((at + 48)) count=9 2>/dev/null | tr -d '\0')"
    [ "$type" != Apple_HFS ] || { entry=$at; break; }
done
[ "$entry" -gt 0 ] || fail "the system disk has no Mac partition map"
start="$(u32 $((entry + 8)))"
put32 4 $((start + SIZE))                       # the disk, in blocks
put32 $((entry + 12)) $SIZE                     # the partition, and what is used
put32 $((entry + 84)) $SIZE
put32 $((512 + 4)) $((entry / 512))             # it is the last one
for i in $(seq $((entry / 512))); do put32 $((512 * i + 4)) $((entry / 512)); done
truncate -s $((512 * (start + SIZE))) "$DISK"
hformat -l Smoke "$DISK" 1 >/dev/null
hmount "$DISK" 1 >/dev/null
hcopy -m "$BIN" ":FuseBots"
humount

keys() { for k in "$@"; do echo "sendkey $k"; sleep 0.4; done; }
picture() { echo "screendump $WORK/$1.png -f png"; sleep 2; }
PLAY="${SMOKE_PLAY:-240}"
{
    sleep "${SMOKE_BOOT:-240}"
    keys meta_l-alt-w                           # no window: keys pick a disk
    sleep 5
    picture a-desktop
    keys s m o k e meta_l-o
    sleep 8
    picture b-window
    keys f u s e meta_l-o
    sleep 30
    picture c-start
    sleep $((PLAY - 30))
    picture d-end
    echo quit
} | "$QEMU" -M mac99,via=pmu -m 256 -vga std -g 1024x768x32 "$@" \
    -display none -audio none -nic none -monitor stdio \
    -drive "file=$WORK/system.qcow2,format=qcow2,if=none,id=system" \
    -device ide-hd,bus=ide.0,unit=0,drive=system,bootindex=1 \
    -drive "file=$DISK,format=raw,if=none,id=game" \
    -device ide-hd,bus=ide.0,unit=1,drive=game > "$WORK/monitor.txt" ||
    { tail -5 "$WORK/monitor.txt" >&2; fail "QEMU stopped"; }

cp "$WORK"/[a-d]-*.png "$OUT/" || fail "the emulator left no pictures"
hmount "$DISK" 1 >/dev/null || fail "the game's disk is damaged"
hcopy -r ":FuseBots Log" "$WORK/log.mac" 2>/dev/null ||
    fail "the game wrote no log: it did not start, or logging is off in this build"
humount
sh "$(dirname "$0")/smoke-log.sh" "$WORK/log.mac" "$OUT" "$(basename "$BIN")"
