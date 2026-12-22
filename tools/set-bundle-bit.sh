#!/bin/sh
# Set the Finder "has bundle" flag in a MacBinary II file, so the Finder reads
# the application's BNDL and shows its icon. Rez cannot set it.
#   tools/set-bundle-bit.sh FILE.bin
set -eu
f=$1

byte() { od -An -tu1 -j "$1" -N 1 "$f" | tr -d ' '; }
put() { printf "\\$(printf '%03o' "$2")" | dd of="$f" bs=1 seek="$1" conv=notrunc 2>/dev/null; }

put 73 $(( $(byte 73) | 32 ))

# CRC-16/XMODEM over the first 124 header bytes, stored at 124
crc=0
for b in $(od -An -v -tu1 -N 124 "$f"); do
    crc=$(( crc ^ (b << 8) ))
    i=0
    while [ $i -lt 8 ]; do
        if [ $(( crc & 32768 )) -ne 0 ]; then
            crc=$(( ((crc << 1) ^ 4129) & 65535 ))
        else
            crc=$(( (crc << 1) & 65535 ))
        fi
        i=$(( i + 1 ))
    done
done
put 124 $(( crc >> 8 ))
put 125 $(( crc & 255 ))
