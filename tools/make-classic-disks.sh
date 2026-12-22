#!/usr/bin/env bash
#
# make-classic-disks.sh -- the classic Mac downloads, from build-classic.sh's
# output. Runs on Linux; needs hfsutils, python3 and djjr on the PATH.
#
#   tools/make-classic-disks.sh DIST_DIR OUT_DIR
#
#   FuseBots-SE.bin -68K.bin -PPC-MacTCP.bin -PPC-OT.bin   MacBinary programs
#   FuseBots-SE-800K.dsk / .image   the SE program on a floppy: raw, and as a
#                                   Disk Copy 4.2 image
#   FuseBots-20MB.dsk               System 6.0.8 startup disk with all four
#   HD1_FuseBots.hda                the same for BlueSCSI, as SCSI ID 1
#
# The floppy does not start up a Mac: System 6 and the game do not both fit.
#
# env: SYSTEM_DISK  a System 6.0.8 startup floppy image; fetched when unset
set -euo pipefail
[ $# -eq 2 ] || { sed -n '3,18p' "$0" >&2; exit 2; }
TOOLS="$(cd "$(dirname "$0")" && pwd)"
DIST="$(cd "$1" && pwd)"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export HOME="$WORK"          # hfsutils keeps the mounted volume's name there
cd "$WORK"

SYSTEM_URL=https://raw.githubusercontent.com/matthewdeaves/ArtfulType/7bc8088c660b7084e9f1983bde5d064137fb4b1c/disk-base/system6.dsk
SYSTEM_SHA256=6be7eeff54610a7c3a5b026b822c2d29f2e77d854ef738b956a567c06e012bc6
if [ -n "${SYSTEM_DISK:-}" ]; then cp "$SYSTEM_DISK" system.dsk
else curl -fsSL -o system.dsk "$SYSTEM_URL"; fi
echo "$SYSTEM_SHA256  system.dsk" | sha256sum -c --quiet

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

# hard disk; the first folder made on a new HFS volume always has ID 16
hmount system.dsk >/dev/null
hcd "System Folder"
hcopy -m :System System.bin
hcopy -m :Finder Finder.bin
humount
truncate -s 20M hd.dsk
hformat -l FuseBots hd.dsk >/dev/null
hmount hd.dsk >/dev/null
hmkdir "System Folder"
# short names: System 6 sets the icons close together
put SE.bin "FuseBots SE"
put 68K.bin "FuseBots 68K"
put PPC-MacTCP.bin "FuseBots PPC"
put PPC-OT.bin "FuseBots PPC OT"
hls -ld -i ":System Folder" | grep -qE '^ *16 ' || { echo "System Folder is not folder 16" >&2; exit 1; }
hcd "System Folder"
hcopy -m System.bin :System
hcopy -m Finder.bin :Finder
humount
python3 "$TOOLS/classic_disk.py" bless hd.dsk system.dsk 16
report="$(djjr analyze hd.dsk)"
case "$report" in *"(bootable)"*) ;; *) echo "$report" >&2; exit 1 ;; esac
cp hd.dsk "$OUT/FuseBots-20MB.dsk"
djjr convert to-device "$WORK/hd.dsk" "$OUT/HD1_FuseBots.hda" >/dev/null
report="$(djjr analyze "$OUT/HD1_FuseBots.hda")"
case "$report" in *"HFS Volume"*) ;; *) echo "$report" >&2; exit 1 ;; esac
ls -l "$OUT"
