#!/usr/bin/env python3
"""A copy of a program (MacBinary) that lacks something, for smoke-lacking.sh.

  lacking.py IN.bin OUT.bin [TYPE...] [--memory KB]

TYPE      resources of this type are not found: the type is renamed
--memory  the size the program asks for, and is given
"""
import struct
import sys


def resource_types(image, start):
    """Yields where each entry of the resource map's list of types is."""
    data_at, map_at = struct.unpack_from(">II", image, start)
    types = start + map_at + struct.unpack_from(">H", image, start + map_at + 24)[0]
    count = (struct.unpack_from(">H", image, types)[0] + 1) & 0xFFFF
    for i in range(count):
        yield types, types + 2 + 8 * i, start + data_at


def change(image, lacks, memory):
    """Renames the types in lacks; sets the program's memory in KB."""
    data_length = struct.unpack_from(">I", image, 83)[0]
    start = 128 + (data_length + 127) // 128 * 128
    left = set(lacks) | ({"SIZE"} if memory else set())
    for types, entry, data in resource_types(image, start):
        name = image[entry:entry + 4].decode("mac_roman")
        if name in lacks:
            image[entry:entry + 4] = name[:3].encode("mac_roman") + b"~"
            left.discard(name)
        elif name == "SIZE" and memory:
            count, refs = struct.unpack_from(">HH", image, entry + 4)
            for i in range(count + 1):
                ref = types + refs + 12 * i
                at = data + (struct.unpack_from(">I", image, ref + 4)[0] & 0xFFFFFF)
                struct.pack_into(">II", image, at + 4 + 2, memory * 1024, memory * 1024)
            left.discard(name)
    if left:
        sys.exit(f"lacking.py: the program has no {', '.join(sorted(left))}")


def main():
    args = sys.argv[1:]
    memory = 0
    if "--memory" in args:
        at = args.index("--memory")
        memory = int(args[at + 1])
        del args[at:at + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    with open(args[0], "rb") as f:
        image = bytearray(f.read())
    change(image, args[2:], memory)
    with open(args[1], "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main()
