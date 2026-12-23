#!/usr/bin/env bash
#
# make-classic-disks.sh -- the classic Mac downloads, from build-classic.sh's
# output. Runs on Linux; needs hfsutils and python3.
#
#   tools/make-classic-disks.sh DIST_DIR OUT_DIR
#
#   FuseBots-SE.bin -68K.bin -PPC-MacTCP.bin -PPC-OT.bin   MacBinary programs
#   FuseBots-SE-800K.dsk / .image   the SE program on a floppy: raw, and as a
#                                   Disk Copy 4.2 image
#
# The floppy holds only the game and does not start up a Mac: nothing of
# Apple's is in the downloads.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '3,13p' "$0" >&2; exit 2; }
TOOLS="$(cd "$(dirname "$0")" && pwd)"
DIST="$(cd "$1" && pwd)"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export HOME="$WORK"          # hfsutils keeps the mounted volume's name there
cd "$WORK"

NAMES=(68k-se:SE 68k:68K ppc-mactcp:PPC-MacTCP ppc-ot:PPC-OT)
for pair in "${NAMES[@]}"; do
  python3 "$TOOLS/classic_disk.py" icon "$DIST/${pair%%:*}/FuseBots.bin" "${pair#*:}.bin"
  cp "${pair#*:}.bin" "$OUT/FuseBots-${pair#*:}.bin"
done

# Copy a program in, copy it back out and compare: both forks must survive.
put() { # BIN NAME
  hcopy -m "$1" ":$2"
  hcopy -m ":$2" back.bin
  python3 - "$1" back.bin <<'PY'
import struct, sys
def forks(path):
    d = open(path, "rb").read()
    n, r = struct.unpack(">2I", d[83:91])
    start = 128 + (n + 127) // 128 * 128
    return d[65:73], d[128:128 + n], d[start:start + r]
if forks(sys.argv[1]) != forks(sys.argv[2]):
    sys.exit("disk copy of %s is damaged" % sys.argv[1])
PY
}

# floppy
truncate -s 800K floppy.dsk
hformat -l FuseBots floppy.dsk >/dev/null
hmount floppy.dsk >/dev/null
put SE.bin FuseBots
humount
cp floppy.dsk "$OUT/FuseBots-SE-800K.dsk"
python3 "$TOOLS/classic_disk.py" diskcopy floppy.dsk "$OUT/FuseBots-SE-800K.image" FuseBots
ls -l "$OUT"
