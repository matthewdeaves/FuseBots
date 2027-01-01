#!/bin/sh
# tools/release-classic.sh stops at a file with the slow memcpy, or with none.
set -eu
check() { bash "$(dirname "$0")/../tools/release-classic.sh" check "$@" 2>/dev/null; }
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
{ printf 'code\n\000'; printf '\040\010\002\200\000\000\000\001\146\000'; } > "$d/quick"
{ printf 'code\n\000'; printf '\040\010\002\200\000\000\000\003\146\000'; } > "$d/slow"
cat "$d/quick" "$d/slow" > "$d/both"
echo nothing > "$d/none"
check "$d/quick"
for f in slow both none; do
    if check "$d/quick" "$d/$f"; then echo "$f went through" >&2; exit 1; fi
done
