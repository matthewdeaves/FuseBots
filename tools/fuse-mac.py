#!/usr/bin/env python3
"""Join single-architecture Mac programs into one universal program.

  tools/fuse-mac.py OUT SLICE [SLICE...]     join
  tools/fuse-mac.py --list FILE              print each slice and its sha256

Apple's lipo on a current Mac drops PowerPC slices without an error, so this
writes the universal header itself. Slices are copied byte for byte.
"""
import hashlib
import struct
import sys

FAT = 0xCAFEBABE
NAMES = {18: "ppc", 7: "i386", 0x01000007: "x86_64", 0x0100000C: "arm64"}
# power of two each slice starts on: arm64 has 16 KB pages, the others 4 KB
ALIGN = {0x0100000C: 14}


def arch(data, name):
    """(cputype, cpusubtype) of a thin Mach-O of either byte order."""
    for order in ">", "<":
        magic, cpu, sub = struct.unpack(order + "3I", data[:12])
        if magic in (0xFEEDFACE, 0xFEEDFACF):
            if cpu not in NAMES:
                sys.exit("%s: unknown processor type %#x" % (name, cpu))
            return cpu, sub
    sys.exit("%s: not a single-architecture Mach-O file" % name)


def slices(data, name):
    if struct.unpack(">I", data[:4])[0] != FAT:
        return [(*arch(data, name), data)]
    out = []
    for i in range(struct.unpack(">I", data[4:8])[0]):
        cpu, sub, off, size, _ = struct.unpack(">5I", data[8 + 20 * i:28 + 20 * i])
        if arch(data[off:off + size], name)[0] != cpu:
            sys.exit("%s: slice %d is not what its header says" % (name, i))
        out.append((cpu, sub, data[off:off + size]))
    return out


def fuse(parts):
    cpus = [cpu for cpu, _, _ in parts]
    if len(set(cpus)) != len(cpus):
        sys.exit("two slices for one processor type")
    # PowerPC first and arm64 last, the order old loaders have always met
    parts = sorted(parts, key=lambda p: list(NAMES).index(p[0]))
    header = struct.pack(">2I", FAT, len(parts))
    body, pos = b"", 8 + 20 * len(parts)
    start = pos
    for cpu, sub, data in parts:
        align = ALIGN.get(cpu, 12)
        off = -(-pos >> align) << align
        body += b"\0" * (off - pos) + data
        header += struct.pack(">5I", cpu, sub, off, len(data), align)
        pos = off + len(data)
    assert len(header) == start
    return header + body


def show(path):
    with open(path, "rb") as f:
        for cpu, sub, data in slices(f.read(), path):
            print("%-7s %3d %9d %s" % (NAMES[cpu], sub & 0xFFFFFF, len(data),
                                       hashlib.sha256(data).hexdigest()))


def main(args):
    if len(args) == 2 and args[0] == "--list":
        show(args[1])
        return
    if len(args) < 2 or args[0].startswith("-"):
        sys.exit(__doc__)
    parts = []
    for path in args[1:]:
        with open(path, "rb") as f:
            parts += slices(f.read(), path)
    with open(args[0], "wb") as f:
        f.write(fuse(parts))
    show(args[0])


main(sys.argv[1:])
