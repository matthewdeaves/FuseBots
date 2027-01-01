#!/usr/bin/env bash
#
# play-se.sh -- plays a build on an emulated Mac SE as tests/play-se.dbg says:
# every page, a match, the end.  Fails when the game touches a word or a long
# at an odd address: the emulator goes on, a real 68000 stops there (error 2);
# and when it has not quit from its title at the end, or logged an error.
#
#   MACS=folder EMULATOR=maxivmac tools/play-se.sh PROGRAM.bin OUT [SCRIPT]
#
# MACS      has MacSE.ROM and a system disk se.hfs (System 6): Apple's, so they
#           are not here
# EMULATOR  a maxivmac that knows --report-odd-access
# OUT       gets the pictures, what the emulator said, and the game's log
# MAC_IMAGE the image with hfsutils and what the emulator needs
set -euo pipefail
if [ $# -lt 2 ] || [ -z "${MACS:-}" ] || [ -z "${EMULATOR:-}" ]; then
    sed -n '7,14s/^# \{0,1\}//p' "$0" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/.." && pwd)"
macs="$(cd "$MACS" && pwd)"
mkdir -p "$2"
out="$(cd "$2" && pwd)"
rm -f "$out"/*.png "$out/said" "$out/log"
cp "$1" "$out/program.bin"
cp "${3:-$root/tests/play-se.dbg}" "$out/script.dbg"
docker run --rm --network none --cpu-shares 64 --cpus 1 --memory 1g \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$macs:/macs:ro" \
    -v "$(realpath "$EMULATOR"):/usr/local/bin/maxivmac:ro" -v "$out:/out" -w /out \
    --entrypoint sh "${MAC_IMAGE:-home-server/mac-vms:1}" -euc '
        cp /macs/se.hfs /tmp/system.hfs
        truncate -s 8M /tmp/game.hfs
        hformat -l Game /tmp/game.hfs >/dev/null
        hmount /tmp/game.hfs >/dev/null
        hcopy -m program.bin ":FuseBots"
        humount
        maxivmac --headless --silent --model=MacSE --rom=/macs/MacSE.ROM --ram=4M \
            --speed=0 --eth=none --report-odd-access --dbg-script=script.dbg \
            /tmp/system.hfs /tmp/game.hfs >said 2>&1
        hmount /tmp/game.hfs >/dev/null
        hcopy -t ":FuseBots Log" log' || { tail -12 "$out/said"; exit 1; }
# the ROM's own disk code does one, at the start of every Mac SE as well; what
# other ROM routines do is ours, they were given our addresses
# shellcheck disable=SC2016 # the dollar is the emulator's
if grep 'odd access.*running application "FuseBots"' "$out/said" |
    grep -v 'word read at \$00000E19,.*a1=\$0043476C '; then
    echo "on a real Mac SE the game stops there" >&2
    exit 1
fi
# the last step quits by the title's last row: a game that ended by itself, or
# that stood on another page, has not said this
tr '\r' '\n' <"$out/log" >"$out/log.txt"
if ! tail -1 "$out/log.txt" | grep -q "Shutting down"; then
    echo "the game was not on its title at the end, or had ended before:" >&2
    tail -3 "$out/log.txt" >&2
    exit 1
fi
if grep -F "[ERR]" "$out/log.txt" | grep -v "PT_Init failed" >&2; then
    echo "it logged an error" >&2
    exit 1
fi
echo "played on a Mac SE: ok, look at the pictures in $out"
