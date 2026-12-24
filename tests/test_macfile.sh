#!/bin/sh
# test_macfile.sh MACFILE -- tools/macfile.c on files made up here: right
# answers, and a refusal for each thing that can be wrong.
set -eu
macfile=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"
bad=0
yes() { "$macfile" "$@" > out 2>&1 || { echo "FAIL: $*: $(cat out)"; bad=1; }; }
no() { if "$macfile" "$@" > out 2>&1; then echo "FAIL: allowed: $*"; bad=1; fi; }
zeros() { dd if=/dev/zero bs="$1" count=1 2>/dev/null; }
hex() { od -An -v -tx1 "$@" | tr -d ' \n'; }
# shellcheck disable=SC2059 # the text is ours, with \\ooo in it
poke() { printf "$3" | dd of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null; }

# MacBinary: 5 bytes of data, 3 of resources. The CRC was worked out
# with the two tools this one replaced.
{ zeros 65; printf 'APPLFUSB\001'; zeros 12; printf '\005\000\000\000\003'; zeros 37
  printf hello; zeros 123; printf res; } > a.bin
[ "$(wc -c < a.bin)" -eq 259 ] || { echo "the test's own file is wrong"; exit 1; }
cp a.bin b.bin
yes program a.bin APPLFUSB
no program a.bin APPLXXXX
yes icon b.bin
[ "$(hex -j73 -N1 b.bin)" = 20 ] || { echo "FAIL: flags"; bad=1; }
[ "$(hex -j124 -N2 b.bin)" = 72c2 ] || { echo "FAIL: CRC $(hex -j124 -N2 b.bin)"; bad=1; }
yes same a.bin b.bin
poke b.bin 257 X
no same a.bin b.bin
head -c 258 a.bin > cut.bin
no program cut.bin APPLFUSB

# a floppy of nothing but HFS's signature; the checksum is that one word's
zeros 819200 > raw
no diskcopy a.bin image FuseBots
yes diskcopy raw image FuseBots
no floppy raw image
poke raw 1024 BD
no floppy raw image
yes diskcopy raw image FuseBots
yes floppy raw image
[ "$(hex -N9 image)" = 0846757365426f7473 ] || { echo "FAIL: name"; bad=1; }
poke raw 0 LK
yes diskcopy raw image FuseBots
no floppy raw image

# universal binaries: PowerPC is big-endian, the others little
{ printf '\376\355\372\316\000\000\000\022\000\000\000\011'; zeros 100; } > ppc
{ printf '\317\372\355\376\014\000\000\001\000\000\000\000'; zeros 5000; } > arm64
yes fuse fat arm64 ppc
[ "$(cat out)" = "$(printf 'ppc       9       112\narm64     0      5012')" ] || { echo "FAIL: fuse says $(cat out)"; bad=1; }
[ "$(hex -N48 fat)" = cafebabe00000002000000120000000900001000000000700000000c0100000c0000000000004000000013940000000e ] ||
  { echo "FAIL: header $(hex -N48 fat)"; bad=1; }
tail -c 5012 fat | cmp - arm64 || bad=1
yes fuse again fat
cmp fat again || bad=1
no fuse twice ppc ppc
no slices a.bin
head -c 20000 fat > short
no slices short
[ "$bad" -eq 0 ] && echo "test_macfile: ok"
exit "$bad"
