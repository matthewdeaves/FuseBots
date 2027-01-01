#!/bin/sh
# budget.sh cycles FILE     what tests/cycles.c said
# budget.sh size BIN ELF    a 68k build: its FuseBots.bin and .code.bin.gdb;
#                           SIZE is the toolchain's `size`
# budget.sh floppy BIN      the FuseBots.bin of the build for an SE only
# budget.sh traffic FILE    what tests/test_sim.c's cases said
# budget.sh lag FILE        what tests/lag.c said
# budget.sh bench FILE      the file "FuseBots Bench" of a timing build
# budget.sh colour FILE     the same from a colour Mac
# Compares with tests/budget.txt and fails when something is over its most (or
# under its least) or missing.
set -eu
budget=$(cd "$(dirname "$0")/.." && pwd)/tests/budget.txt
case "${1:-}" in
cycles | traffic | lag) grep "^$1: " "$2" ;;
size)
    echo "bytes: the program file: $(($(wc -c < "$2")))"
    "${SIZE:-size}" "$3" | awk 'NR == 2 {
        print "bytes: code: " $1; print "bytes: data and zeros at the start: " $2 + $3 }'
    ;;
floppy) echo "floppy: the SE program file: $(($(wc -c < "$2")))" ;;
bench | colour)
    tr '\r' '\n' < "$2" | awk -v kind="$1" '
        /^normal:/ { print kind ": slowest frame, quiet, ms: " $(NF - 1) }
        /^busy:/ { print kind ": slowest frame, busy, ms: " $(NF - 1) }
        /^ticks for/ { print kind ": ticks, quiet: " $(NF - 2); print kind ": ticks, busy: " $NF }
        /^cards:/ { print kind ": slowest picture of a card, ticks: " $8 }
        /^stack used/ { print kind ": stack used, bytes: " $3 }
        /^free memory/ { print kind ": free memory, K: " $3 }'
    ;;
*) sed -n '2,11s/^# \{0,1\}//p' "$0" >&2; exit 2 ;;
esac | awk -v kind="$([ "$1" = size ] && echo bytes || echo "$1")" '
    NR == FNR {
        if (/^#/ || !NF) next
        split($0, part, / \| /)
        least = sub(/^least /, "", part[1])
        if (index(part[1], kind ": ") == 1) { limit[part[1]] = part[2]; low[part[1]] = least }
        next
    }
    {
        value = $NF
        name = $0
        sub(/: [0-9]+$/, "", name)
        if (!(name in limit)) next
        bad = low[name] ? value + 0 < limit[name] + 0 : value + 0 > limit[name] + 0
        printf "%-52s %8d  %s %8d%s\n", name, value, low[name] ? "least" : "most ", limit[name], bad ? "  OVER BUDGET" : ""
        failed += bad
        delete limit[name]
    }
    END {
        for (name in limit) { print name ": not measured"; failed++ }
        exit failed > 0
    }' "$budget" -
