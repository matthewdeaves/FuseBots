#!/usr/bin/env bash
#
# make-classic-disks.sh -- the classic Mac downloads, from build-classic.sh's
# output. Runs on Linux; needs hfsutils and a C compiler.
#
#   tools/make-classic-disks.sh DIST_DIR OUT_DIR
#
#   FuseBots-SE.bin -68K.bin -PPC-MacTCP.bin -PPC-OT.bin   MacBinary programs
#   FuseBots-SE-800K.dsk / .image   the SE program on a floppy: raw, and as a
#                                   Disk Copy 4.2 image
#   FuseBots-README.txt -LICENSE.txt   also on the floppy, and as text
#                                   resources in each program
#
# The floppy holds only the game and does not start up a Mac: nothing of
# Apple's is in the downloads.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '3,15p' "$0" >&2; exit 2; }
TOOLS="$(cd "$(dirname "$0")" && pwd)"
DIST="$(cd "$1" && pwd)"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export HOME="$WORK"          # hfsutils keeps the mounted volume's name there
cd "$WORK"

cc -o macfile "$TOOLS/macfile.c"

NAMES=(68k-se:SE 68k:68K ppc-mactcp:PPC-MacTCP ppc-ot:PPC-OT)
for pair in "${NAMES[@]}"; do
  cp "$DIST/${pair%%:*}/FuseBots.bin" "${pair#*:}.bin"
  ./macfile icon "${pair#*:}.bin"
  cp "${pair#*:}.bin" "$OUT/FuseBots-${pair#*:}.bin"
done

ROOT="$TOOLS/.."
sed "s/@VERSION@/$(cat "$ROOT/VERSION")/" "$ROOT/resources/README-CLASSIC.txt" > "$OUT/FuseBots-README.txt"
cp "$ROOT/LICENSE" "$OUT/FuseBots-LICENSE.txt"

# Copy a program in, copy it back out and compare: both forks must survive.
put() { # BIN NAME
  hcopy -m "$1" ":$2"
  hcopy -m ":$2" back.bin
  ./macfile same "$1" back.bin
}

# A text for TeachText or SimpleText: hcopy ends its lines as a Mac does.
text() { # FILE NAME
  hcopy -t "$1" ":$2"
  hattrib -t TEXT -c ttxt ":$2"
  hcopy -t ":$2" back.txt
  cmp "$1" back.txt
}

# floppy
truncate -s 800K floppy.dsk
hformat -l FuseBots floppy.dsk >/dev/null
hmount floppy.dsk >/dev/null
put SE.bin FuseBots
text "$OUT/FuseBots-README.txt" "Read Me"
text "$OUT/FuseBots-LICENSE.txt" Licence
hls -l
humount
cp floppy.dsk "$OUT/FuseBots-SE-800K.dsk"
./macfile diskcopy floppy.dsk "$OUT/FuseBots-SE-800K.image" FuseBots
./macfile floppy "$OUT/FuseBots-SE-800K.dsk" "$OUT/FuseBots-SE-800K.image"
ls -l "$OUT"
