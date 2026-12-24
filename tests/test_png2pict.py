#!/usr/bin/env python3
"""
Host test for tools/png2pict.py.

png2pict writes pictures that only real QuickDraw can truly judge -- common
decoders render the BitMap form as solid black or white whatever the bits say.

So this file parses the emitted picture back independently, walking the
opcode stream by the Inside Macintosh: Imaging With QuickDraw layout rather
than by png2pict's own writer code, and asserts the pixels survive the trip.
That catches structural, offset, and PackBits errors. It cannot catch a
misreading of the spec itself -- for that, see the hardware/emulator check in
docs/asset-pipeline.md.

    python3 tests/test_png2pict.py
"""
import os
import struct
import subprocess
import sys
import tempfile

try:
    from PIL import Image
except ImportError:
    print('skipping test_png2pict.py (needs Pillow; run in the game-art container)')
    sys.exit(77)

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
PNG2PICT = os.path.join(REPO, 'tools', 'png2pict.py')

failures = []


# ---- an independent PICT reader ----------------------------------------

class Reader:
    def __init__(self, data):
        self.d = data
        self.p = 0

    def u8(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def u16(self):
        v = struct.unpack_from('>H', self.d, self.p)[0]
        self.p += 2
        return v

    def u32(self):
        v = struct.unpack_from('>I', self.d, self.p)[0]
        self.p += 4
        return v

    def rect(self):
        v = struct.unpack_from('>hhhh', self.d, self.p)
        self.p += 8
        return v

    def take(self, n):
        v = self.d[self.p:self.p + n]
        self.p += n
        return v


def unpackbits(data, expected):
    """Inverse of Apple PackBits; stops once `expected` bytes are produced."""
    out = bytearray()
    i = 0
    while len(out) < expected:
        flag = data[i]
        i += 1
        if flag < 128:
            n = flag + 1
            out += data[i:i + n]
            i += n
        else:
            n = 257 - flag
            out += bytes([data[i]]) * n
            i += 1
    return bytes(out[:expected])


def parse_pict(path):
    """Returns (width, height, pixel_size, palette_or_None, rows_of_bytes)."""
    with open(path, 'rb') as f:
        data = f.read()
    if len(data) > 512 and data[:512] == b'\x00' * 512:
        data = data[512:]

    r = Reader(data)
    pic_size = r.u16()
    assert pic_size == len(data) & 0xFFFF, f'picSize {pic_size} != file body {len(data)}'
    top, left, bottom, right = r.rect()
    width, height = right - left, bottom - top

    version1 = r.d[r.p] == 0x11
    if version1:                                 # byte opcodes (the 1-bit form)
        assert (r.u8(), r.u8()) == (0x11, 0x01), 'expected version 1'
        assert r.u8() == 0x01, 'expected clipRgn'
    else:
        assert r.u16() == 0x0011, 'expected VersionOp'
        assert r.u16() == 0x02FF, 'expected version 2'
        assert r.u16() == 0x0C00, 'expected HeaderOp'
        r.take(24)
        assert r.u16() == 0x0001, 'expected ClipRgn'
    rgn_size = r.u16()
    r.take(rgn_size - 2)

    assert (r.u8() if version1 else r.u16()) == 0x0098, 'expected PackBitsRect'
    row_bytes_field = r.u16()
    is_pixmap = bool(row_bytes_field & 0x8000)
    row_bytes = row_bytes_field & 0x3FFF
    r.rect()                                     # bounds

    palette = None
    if is_pixmap:
        r.u16(); r.u16(); r.u32()                # pmVersion, packType, packSize
        r.u32(); r.u32()                         # hRes, vRes
        r.u16()                                  # pixelType
        pixel_size = r.u16()
        r.u16(); r.u16()                         # cmpCount, cmpSize
        r.u32(); r.u32(); r.u32()                # planeBytes, pmTable, pmReserved
        r.u32()                                  # ctSeed
        r.u16()                                  # ctFlags
        count = r.u16() + 1
        palette = []
        for _ in range(count):
            r.u16()                              # value
            palette.append(tuple(r.u16() >> 8 for _ in range(3)))
    else:
        pixel_size = 1

    r.rect(); r.rect(); r.u16()                  # srcRect, dstRect, mode

    rows = []
    for _ in range(height):
        if row_bytes < 8:
            rows.append(r.take(row_bytes))
        else:
            n = r.u8() if row_bytes <= 250 else r.u16()
            rows.append(unpackbits(r.take(n), row_bytes))

    if version1:
        assert not is_pixmap, 'a version 1 picture must hold a BitMap'
        assert r.u8() == 0xFF, 'expected EndOfPicture'
    else:
        if r.p % 2:
            r.u8()
        assert r.u16() == 0x00FF, 'expected EndOfPicture'
    assert r.p == len(data), f'{len(data) - r.p} trailing bytes'

    return width, height, pixel_size, palette, rows


def pict_pixels(path):
    """Decode a PICT to a flat list of (r, g, b)."""
    width, height, pixel_size, palette, rows = parse_pict(path)
    out = []
    for y in range(height):
        row = rows[y]
        for x in range(width):
            if pixel_size == 1:
                bit = (row[x >> 3] >> (7 - (x & 7))) & 1
                out.append((0, 0, 0) if bit else (255, 255, 255))
            elif pixel_size == 4:
                nib = (row[x >> 1] >> 4) if not (x & 1) else (row[x >> 1] & 0x0F)
                out.append(palette[nib])
            else:
                out.append(palette[row[x]])
    return width, height, out


def png_pixels(path):
    img = Image.open(path).convert('RGBA')
    raw = img.tobytes()
    return img.width, img.height, [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]


# ---- checks -------------------------------------------------------------

def run(name, fn):
    try:
        fn()
    except Exception as exc:                     # noqa: BLE001 - report, keep going
        failures.append(f'{name}: {exc}')
        print(f'FAIL {name}: {exc}')
    else:
        print(f'ok   {name}')


def make_png(tmp, name, width, height, fn, mode='RGBA'):
    """A test image whose pixel (x, y) is fn(x, y)."""
    path = os.path.join(tmp, name)
    img = Image.new('RGBA', (width, height))
    img.putdata([fn(x, y) for y in range(height) for x in range(width)])
    img.convert(mode).save(path)
    return path


def ramp(colours):
    """A red to blue ramp across the picture using exactly `colours` colours."""
    def fn(x, y):
        k = (x + y * 7) % colours
        return (255 - k * 5, k * 3, k * 6, 255)
    return fn


def solid(rgba):
    return lambda x, y: rgba


def convert(png, out, *extra):
    # stderr is dropped: png2pict warns when the top-left pixel is not the
    # transparency key, which most of these synthetic fixtures are not.
    subprocess.run([sys.executable, PNG2PICT, png, out] + list(extra),
                   check=True, stderr=subprocess.DEVNULL)


def main():
    with tempfile.TemporaryDirectory() as tmp:

        def one_bit_roundtrips():
            # A pattern with both long runs (PackBits) and busy areas.
            png = make_png(tmp, 'pat.png', 64, 64, lambda x, y: (0, 0, 0, 255)
                           if ((x // 8 + y // 8) % 2 or (x * y) % 5 == 0) else (255, 255, 255, 255))
            pict = os.path.join(tmp, 'pat.pict')
            convert(png, pict, '--mode', '1bit')
            _, _, src = png_pixels(png)
            w, h, got = pict_pixels(pict)
            assert (w, h) == (64, 64), f'size {w}x{h}'
            for i, (s, g) in enumerate(zip(src, got)):
                dark = s[3] >= 128 and (s[0] * 299 + s[1] * 587 + s[2] * 114) // 1000 < 128
                want = (0, 0, 0) if dark else (255, 255, 255)
                assert g == want, f'pixel {i}: {g} != {want}'

        def one_bit_narrow_rows_are_unpacked():
            # rowBytes < 8 must be stored raw, not PackBits-compressed.
            png = make_png(tmp, 'narrow.png', 16, 16, solid((0, 0, 0, 255)))
            pict = os.path.join(tmp, 'narrow.pict')
            convert(png, pict, '--mode', '1bit')
            _, _, _, _, rows = parse_pict(pict)
            assert len(rows) == 16 and all(r == b'\xff\xff' for r in rows), rows[:2]

        def one_bit_transparent_reads_as_white():
            png = make_png(tmp, 'alpha.png', 8, 8, solid((0, 0, 0, 0)))
            pict = os.path.join(tmp, 'alpha.pict')
            convert(png, pict, '--mode', '1bit')
            _, _, got = pict_pixels(pict)
            assert all(p == (255, 255, 255) for p in got), 'alpha should be white'

        def indexed_4bit_roundtrips():
            png = make_png(tmp, 'few.png', 32, 32, ramp(8))
            pict = os.path.join(tmp, 'few.pict')
            convert(png, pict, '--mode', 'indexed')
            _, _, pixel_size, _, _ = parse_pict(pict)
            assert pixel_size == 4, f'8 colours + key should pack 4-bit, got {pixel_size}'
            _, _, src = png_pixels(png)
            _, _, got = pict_pixels(pict)
            for i, (s, g) in enumerate(zip(src, got)):
                assert g == s[:3], f'pixel {i}: {g} != {s[:3]}'

        def indexed_8bit_roundtrips():
            png = make_png(tmp, 'many.png', 32, 32, ramp(40))
            pict = os.path.join(tmp, 'many.pict')
            convert(png, pict, '--mode', 'indexed')
            _, _, pixel_size, _, _ = parse_pict(pict)
            assert pixel_size == 8, f'40 colours needs 8-bit, got {pixel_size}'
            _, _, src = png_pixels(png)
            _, _, got = pict_pixels(pict)
            for i, (s, g) in enumerate(zip(src, got)):
                assert g == s[:3], f'pixel {i}: {g} != {s[:3]}'

        def indexed_key_is_slot_zero():
            png = make_png(tmp, 'key.png', 8, 8, solid((0, 0, 0, 0)))
            pict = os.path.join(tmp, 'key.pict')
            convert(png, pict, '--mode', 'indexed')
            _, _, _, palette, rows = parse_pict(pict)
            assert palette[0] == (255, 0, 255), f'slot 0 is {palette[0]}'
            assert all(b == 0 for row in rows for b in row), 'transparent should index 0'

        def indexed_opaque_keeps_every_slot():
            # A fully opaque image must not burn a palette slot on the
            # transparency key -- at 256 colours that is the difference
            # between fitting and being rejected.
            png = make_png(tmp, 'opaque.png', 32, 32, ramp(16), mode='RGB')
            pict = os.path.join(tmp, 'opaque.pict')
            convert(png, pict, '--mode', 'indexed')
            _, _, pixel_size, palette, _ = parse_pict(pict)
            assert pixel_size == 4, f'16 opaque colours must still fit 4-bit, got {pixel_size}'
            assert palette[0] != (255, 0, 255), 'key should not be reserved when opaque'
            _, _, src = png_pixels(png)
            _, _, got = pict_pixels(pict)
            for i, (s_, g) in enumerate(zip(src, got)):
                assert g == s_[:3], f'pixel {i}: {g} != {s_[:3]}'

        def one_bit_is_a_version_1_picture():
            png = make_png(tmp, 'v1.png', 8, 8, solid((0, 0, 0, 255)))
            pict = os.path.join(tmp, 'v1.pict')
            convert(png, pict, '--mode', '1bit', '--no-header')
            data = open(pict, 'rb').read()
            assert data[10:12] == b'\x11\x01', data[10:12]

        def no_header_omits_512_bytes():
            png = make_png(tmp, 'hdr.png', 8, 8, solid((0, 0, 0, 255)))
            with_hdr = os.path.join(tmp, 'hdr_with.pict')
            without = os.path.join(tmp, 'hdr_without.pict')
            convert(png, with_hdr, '--mode', '1bit')
            convert(png, without, '--mode', '1bit', '--no-header')
            a, b = open(with_hdr, 'rb').read(), open(without, 'rb').read()
            assert len(a) - len(b) == 512, f'delta {len(a) - len(b)}'
            assert a[512:] == b, 'body differs between header forms'

        def odd_width_pads_rows():
            png = make_png(tmp, 'odd.png', 15, 7, ramp(6))
            pict = os.path.join(tmp, 'odd.pict')
            convert(png, pict, '--mode', 'indexed')
            _, _, _, _, rows = parse_pict(pict)
            assert len(rows[0]) % 2 == 0, f'rowBytes {len(rows[0])} must be even'
            _, _, src = png_pixels(png)
            _, _, got = pict_pixels(pict)
            for i, (s, g) in enumerate(zip(src, got)):
                assert g == s[:3], f'pixel {i}: {g} != {s[:3]}'

        run('1-bit round-trips through the opcode stream', one_bit_roundtrips)
        run('1-bit narrow rows stored unpacked', one_bit_narrow_rows_are_unpacked)
        run('1-bit treats alpha as white', one_bit_transparent_reads_as_white)
        run('indexed packs 4-bit when it fits', indexed_4bit_roundtrips)
        run('indexed falls back to 8-bit', indexed_8bit_roundtrips)
        run('indexed keys transparency to slot 0', indexed_key_is_slot_zero)
        run('indexed spends no slot when fully opaque', indexed_opaque_keeps_every_slot)
        run('1-bit is a version 1 picture', one_bit_is_a_version_1_picture)
        run('--no-header drops exactly the 512-byte header', no_header_omits_512_bytes)
        run('odd widths pad to even rowBytes', odd_width_pads_rows)

    if failures:
        print(f'\n{len(failures)} PNG2PICT TEST(S) FAILED')
        return 1
    print('\nPNG2PICT TESTS PASSED')
    return 0


if __name__ == '__main__':
    sys.exit(main())
