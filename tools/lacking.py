#!/usr/bin/env python3
"""A copy of a program (MacBinary) without some of its resources, for
smoke-lacking.sh: their type is renamed, so that the program finds none.

  lacking.py IN.bin OUT.bin TYPE...
"""
import struct
import sys


def rename(image, lacks):
    """Renames the types in the resource map's list; returns those not there."""
    data_length = struct.unpack_from(">I", image, 83)[0]
    start = 128 + (data_length + 127) // 128 * 128
    map_at = start + struct.unpack_from(">I", image, start + 4)[0]
    types = map_at + struct.unpack_from(">H", image, map_at + 24)[0]
    count = struct.unpack_from(">H", image, types)[0] + 1
    left = set(lacks)
    for entry in range(types + 2, types + 2 + 8 * count, 8):
        name = image[entry:entry + 4].decode("mac_roman")
        if name in left:
            image[entry:entry + 4] = name[:3].encode("mac_roman") + b"~"
            left.discard(name)
    return left


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        image = bytearray(f.read())
    left = rename(image, sys.argv[3:])
    if left:
        sys.exit(f"lacking.py: the program has no {', '.join(sorted(left))}")
    with open(sys.argv[2], "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main()
