#!/usr/bin/env python3
"""The parts of making a classic Mac disk that hfsutils does not do.

  classic_disk.py icon IN.bin OUT.bin          let the Finder show the app's icon
  classic_disk.py bless DISK BOOT_DISK DIR_ID  make an HFS volume bootable
  classic_disk.py diskcopy RAW OUT.image NAME  800K floppy as Disk Copy 4.2
"""
import struct
import sys


def read(path):
    with open(path, "rb") as f:
        return bytearray(f.read())


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


def crc16(data):
    """CRC-16-CCITT, as in a MacBinary II header."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = (crc << 1 ^ (0x1021 if crc & 0x8000 else 0)) & 0xFFFF
    return crc


def icon(src, dst):
    """A disk made off a Mac has no Desktop database, so the icon has to come
    from the file: set hasBundle, clear hasBeenInited."""
    data = read(src)
    data[73] = (data[73] | 0x20) & ~0x01
    data[124:126] = struct.pack(">H", crc16(data[:124]))
    write(dst, data)


def bless(disk, boot_disk, dir_id):
    """Copy the boot blocks and name the System Folder in the volume header."""
    data, boot = read(disk), read(boot_disk)[:1024]
    if boot[:2] != b"LK" or data[1024:1026] != b"BD":
        sys.exit("bless: no boot blocks in %s, or %s is not HFS" % (boot_disk, disk))
    data[:1024] = boot
    data[1116:1120] = struct.pack(">I", int(dir_id))
    write(disk, data)


def diskcopy(raw, out, name):
    data, label = read(raw), name.encode("mac_roman")
    if len(data) != 819200 or len(label) > 63:
        sys.exit("diskcopy: needs an 800K disk and a short name")
    total = 0
    for (word,) in struct.iter_unpack(">H", data):
        total = (total + word) & 0xFFFFFFFF
        total = total >> 1 | (total & 1) << 31
    # sizes, checksums (no tag data), 800K GCR, Macintosh format, signature
    head = struct.pack(">64p4I2BH", label, len(data), 0, total, 0, 1, 0x22, 0x100)
    write(out, head + data)


COMMANDS = {"icon": (icon, 2), "bless": (bless, 3), "diskcopy": (diskcopy, 3)}
if len(sys.argv) < 2 or sys.argv[1] not in COMMANDS or \
        len(sys.argv) - 2 != COMMANDS[sys.argv[1]][1]:
    sys.exit(__doc__)
COMMANDS[sys.argv[1]][0](*sys.argv[2:])
