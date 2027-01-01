#!/usr/bin/env bash
#
# bench-colour.sh -- the timing build on an emulated Mac II with 256 colours,
# and what it says against tests/budget.txt.  Some seven minutes.
#
#   MACS=folder EMULATOR=maxivmac tools/bench-colour.sh PROGRAM.bin OUT
#
# PROGRAM.bin  from tools/bench-se.sh: OUT/68k/FuseBots.bin
# MACS         has MacII.ROM and ii608.hfs: Apple's, so they are not here
# MAC_IMAGE    the image with hfsutils and what the emulator needs
set -euo pipefail
if [ $# -ne 2 ] || [ -z "${MACS:-}" ] || [ -z "${EMULATOR:-}" ]; then
    sed -n '6,10s/^# \{0,1\}//p' "$0" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$2"
out="$(cd "$2" && pwd)"
cp "$1" "$out/program.bin"
double() { printf 'click %s hold 80ms\nwait for 100ms\nclick %s hold 80ms\n' "$1" "$1"; }
{
    echo "wait for 45s"
    double "599 105"
    echo "wait for 8s"
    double "109 105"
    echo "wait for 400s"
    echo "exit 0"
} > "$out/s.dbg"
docker run --rm --network none --cpu-shares 64 --cpus 1 --memory 1g \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$(realpath "$MACS"):/macs:ro" \
    -v "$out:/work" -v "$(realpath "$EMULATOR"):/usr/local/bin/maxivmac:ro" \
    -w /work --entrypoint sh "${MAC_IMAGE:-home-server/mac-vms:1}" -euc '
        cp /macs/ii608.hfs /tmp/system.hfs; chmod u+w /tmp/system.hfs
        truncate -s 8M /tmp/game.hfs
        hformat -l Game /tmp/game.hfs >/dev/null
        hmount /tmp/game.hfs >/dev/null
        hcopy -m program.bin ":FuseBots"
        humount
        maxivmac --headless --silent --model=MacII --rom=/macs/MacII.ROM --ram=8M \
            --screen=640x480x8 --speed=0 --eth=none --dbg-script=s.dbg \
            /tmp/system.hfs /tmp/game.hfs >said 2>&1
        hmount /tmp/game.hfs >/dev/null
        hcopy -t ":FuseBots Bench" report'
tr '\r' '\n' < "$out/report"
sh "$root/tools/budget.sh" colour "$out/report"
