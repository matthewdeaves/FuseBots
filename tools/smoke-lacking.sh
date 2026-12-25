#!/usr/bin/env bash
#
# smoke-lacking.sh -- smoke-classic.sh again with a program that lacks its
# pictures or its sounds, and in a Mac with little memory: each time it has to
# play its round and quit.
#
#   tools/smoke-lacking.sh EMULATOR ROM SYSTEM_DISK PROGRAM.bin OUT_DIR
#
# As there. env: LACKING, which of "pictures sounds memory"; LITTLE, the memory
# of the last (2M: System 6 gives a program all that it leaves).
set -euo pipefail
[ $# -eq 5 ] || { sed -n '3,12p' "$0" >&2; exit 2; }
here="$(dirname "$0")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
for what in ${LACKING:-pictures sounds memory}; do
    ram="${SMOKE_RAM:-4M}"
    case "$what" in
        pictures) python3 -B "$here/lacking.py" "$4" "$work/$what.bin" PICT ;;
        sounds)   python3 -B "$here/lacking.py" "$4" "$work/$what.bin" "snd " ;;
        memory)   cp "$4" "$work/$what.bin"; ram="${LITTLE:-2M}" ;;
        *)        echo "smoke-lacking: no $what" >&2; exit 2 ;;
    esac
    SMOKE_RAM="$ram" bash "$here/smoke-classic.sh" "$1" "$2" "$3" "$work/$what.bin" "$5/$what"
done
