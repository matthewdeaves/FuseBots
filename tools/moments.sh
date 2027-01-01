#!/usr/bin/env bash
#
# moments.sh -- pictures of the moments in tests/moments.txt, each from the
# running program on an emulated Mac: a build with -DFUSEBOTS_SHOTS=ON.
#
#   MACS=folder EMULATOR=maxivmac tools/moments.sh se|colour PROGRAM.bin OUT [NAMES]
#
# MACS      has MacSE.ROM and se.hfs, MacII.ROM and ii608.hfs: Apple's, so they
#           are not here
# NAMES     an extended regular expression: only these
# FILM      how many pictures of a strip (240), EVERY so many ms (83)
# MAC_IMAGE the image with hfsutils and what the emulator needs
# Fails when a moment did not say READY in the game's log.
set -euo pipefail
if [ $# -lt 3 ] || [ -z "${MACS:-}" ] || [ -z "${EMULATOR:-}" ]; then
    sed -n '6,15s/^# \{0,1\}//p' "$0" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/.." && pwd)"
macs="$(cd "$MACS" && pwd)"
mkdir -p "$3"
out="$(cd "$3" && pwd)"
case $1 in
se) model=MacSE disk=se more=(--ram=4M) at="471 105" boot=40 load=25 ;;
colour) model=MacII disk=ii608 more=(--ram=8M --screen=640x480x8) at="599 105" boot=45 load=45 ;;
*) exit 2 ;;
esac
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
double() { printf 'click %s hold 80ms\nwait for 100ms\nclick %s hold 80ms\nwait for 8s\n' "$1" "$1"; }
grep -E "^(${4:-[0-9a-z]}).* SCREEN=" "$root/tests/moments.txt" | while read -r name line; do
    printf '%s \r' "$line" > "$work/shot"
    cp "$2" "$work/program.bin"
    {
        echo "wait for ${boot}s"
        double "$at"
        double "109 107"
        echo "move 2000 2000"   # the arrow out of the picture
        case $name in
        strip-* | film-*)    # 12 a second, from about the first page on
            echo "wait for ${load}s"
            for i in $(seq -w "${FILM:-240}"); do
                printf 'screenshot "/work/%s-%s.png"\nwait for %sms\n' "$name" "$i" "${EVERY:-83}"
            done ;;
        *) printf 'wait for %ss\nscreenshot "/work/%s.png"\n' "$((load + 35))" "$name" ;;
        esac
        echo "exit 0"
    } > "$work/s.dbg"
    rm -f "$work/log"
    docker run --rm --network none --cpu-shares 64 --cpus 1 --memory 1g \
        --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$macs:/macs:ro" -v "$work:/work" \
        -v "$(realpath "$EMULATOR"):/usr/local/bin/maxivmac:ro" -w /work \
        --entrypoint sh "${MAC_IMAGE:-home-server/mac-vms:1}" -euc '
            disk=$1 model=$2; shift 2
            cp "/macs/$disk.hfs" /tmp/system.hfs; chmod u+w /tmp/system.hfs
            truncate -s 8M /tmp/game.hfs
            hformat -l Game /tmp/game.hfs >/dev/null
            hmount /tmp/game.hfs >/dev/null
            hcopy -m program.bin ":FuseBots"; hcopy -r shot ":FuseBots Shot"
            humount
            maxivmac --headless --silent --model="$model" --rom="/macs/$model.ROM" "$@" \
                --speed=0 --eth=none --dbg-script=s.dbg /tmp/system.hfs /tmp/game.hfs >said 2>&1
            hmount /tmp/game.hfs >/dev/null
            hcopy -t ":FuseBots Log" log' sh "$disk" "$model" "${more[@]}" </dev/null ||
        { tail -5 "$work/said" >&2; exit 1; }
    tr '\r' '\n' < "$work/log" | grep -q "READY" || { echo "$name: never came" >&2; exit 1; }
    mv "$work"/*.png "$out/"
    echo "$name"
done
