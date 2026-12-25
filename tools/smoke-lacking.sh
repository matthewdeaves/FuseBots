#!/usr/bin/env bash
#
# smoke-lacking.sh -- smoke-classic.sh again with a program that lacks its
# pictures, its sounds or memory: each time it has to play its round and quit.
#
#   tools/smoke-lacking.sh EMULATOR ROM SYSTEM_DISK PROGRAM.bin OUT_DIR
#
# As there. env: LACKING, which of "pictures sounds memory"; MEMORY, how many
# KB count as little (1200, the least the SIZE resource allows).
set -euo pipefail
[ $# -eq 5 ] || { sed -n '3,12p' "$0" >&2; exit 2; }
here="$(dirname "$0")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
for what in ${LACKING:-pictures sounds memory}; do
    case "$what" in
        pictures) lacks=(PICT) ;;
        sounds)   lacks=("snd ") ;;
        memory)   lacks=(--memory "${MEMORY:-1200}") ;;
        *)        echo "smoke-lacking: no $what" >&2; exit 2 ;;
    esac
    python3 -B "$here/lacking.py" "$4" "$work/$what.bin" "${lacks[@]}"
    bash "$here/smoke-classic.sh" "$1" "$2" "$3" "$work/$what.bin" "$5/$what"
done
