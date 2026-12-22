#!/usr/bin/env python3
"""
Read the generated classic resources back with independent decoders and
compare them with the art and samples they were made from.
"""
import os
import re
import struct
import sys
import wave

try:
    from PIL import Image
except ImportError:
    print('skipping test_art_resources.py (needs Pillow; run in the game-art container)')
    sys.exit(0)

from test_png2pict import parse_pict  # noqa: E402  (the PICT reader)

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
RES = os.path.join(ROOT, 'resources')
NAMES = ['tiles', 'players', 'bombs', 'flame', 'powerups', 'icons', 'title', 'backdrop']
SOUNDS = ['place', 'explode', 'death', 'pickup', 'menu_move', 'menu_ok',
          'round_start', 'round_win', 'draw', 'hurry']


def read_r(filename):
    """{(type, id): bytes} from the data statements of a .r file."""
    text = open(os.path.join(RES, filename)).read()
    out = {}
    for m in re.finditer(r"data '(.{4})' \((\d+)[^)]*\) \{(.*?)\n\};", text, re.S):
        hexed = ''.join(re.findall(r'\$"([0-9A-F ]*)"', m.group(3))).replace(' ', '')
        key = (m.group(1), int(m.group(2)))
        assert key not in out, key
        out[key] = bytes.fromhex(hexed)
    return out


def pict(data, tmp):
    path = os.path.join(tmp, 'x.pict')
    with open(path, 'wb') as f:
        f.write(data)
    return parse_pict(path)


def check_colour(tmp):
    res = read_r('bombertalk_art_colour.r')
    clut = res[('clut', 300)]
    _, _, last = struct.unpack('>IHH', clut[:8])
    assert last == 255 and len(clut) == 8 + 256 * 8
    table = [tuple(v >> 8 for v in struct.unpack('>HHH', clut[10 + i * 8:16 + i * 8])) for i in range(256)]
    assert table[0] == (255, 255, 255) and table[255] == (0, 0, 0)
    for n, name in enumerate(NAMES):
        w, h, depth, palette, rows = pict(res[('PICT', 300 + n)], tmp)
        src = Image.open(os.path.join(RES, 'gfx', 'colour', name + '.png'))
        assert (w, h) == src.size and depth == 8 and palette == table, name
        got = b''.join(r[:w] for r in rows)
        assert got == src.tobytes(), name + ': pixels differ'


def check_se(tmp):
    res = read_r('bombertalk_art_se.r')
    for n, name in enumerate(NAMES):
        src = Image.open(os.path.join(RES, 'gfx', 'se', name + '.png')).convert('RGBA')
        px = src.load()
        for rid, is_mask in ((400 + n, False), (410 + n, True)):
            if is_mask and n > 5:
                continue
            data = res[('PICT', rid)]
            assert data[10:12] == b'\x11\x01', '%d is not a version 1 picture' % rid
            w, h, depth, _, rows = pict(data, tmp)
            assert (w, h) == src.size and depth == 1, name
            for y in range(h):
                for x in range(w):
                    bit = (rows[y][x >> 3] >> (7 - (x & 7))) & 1
                    r, g, b, a = px[x, y]
                    if is_mask:
                        want = 1 if a > 127 else 0
                    else:
                        want = 1 if a >= 128 and (r * 299 + g * 587 + b * 114) // 1000 < 128 else 0
                    assert bit == want, '%d pixel %d,%d' % (rid, x, y)


def decode_snd(data):
    fmt, synths, synth, _, cmds, cmd, p1, p2 = struct.unpack('>HHHIHHhI', data[:20])
    assert (fmt, synths, synth, cmds, cmd, p1, p2) == (1, 1, 5, 1, 0x8051, 0, 20)
    ptr, length, rate, start, end, encode, base = struct.unpack('>IIIIIBB', data[20:42])
    assert ptr == 0 and encode == 0 and base == 60 and len(data) == 42 + length
    return data[42:], rate >> 16, start, end


def wav(sub, name):
    with wave.open(os.path.join(RES, 'sfx', 'classic', sub, name + '.wav'), 'rb') as w:
        return w.readframes(w.getnframes()), w.getframerate()


def check_sounds():
    for filename, sub, base in (('bombertalk_snd.r', '22k', 1000), ('bombertalk_snd_se.r', '11k', 1100)):
        res = read_r(filename)
        total = 0
        for i, name in enumerate(SOUNDS):
            samples, rate, _, end = decode_snd(res[('snd ', base + i)])
            assert (samples, rate) == wav(sub, name) and end == 0, name
            total += len(res[('snd ', base + i)])
        assert total < (200 if sub == '22k' else 56) * 1024, '%s: %d bytes' % (filename, total)
        if sub == '22k':
            samples, rate, start, end = decode_snd(res[('snd ', 1020)])
            assert (samples, rate) == wav('11k', 'mus_title') and start == 0 and end == len(samples)
            total += len(res[('snd ', 1020)])
            assert total < 200 * 1024, 'colour sound total %d' % total


def check_sizes():
    size = sum(len(v) for f in ('bombertalk_art_se.r', 'bombertalk_snd_se.r') for v in read_r(f).values())
    assert size < 256 * 1024, 'SE art and sound: %d bytes' % size


def check_sdl():
    want = {'tiles': (640, 192), 'players': (1280, 384), 'bombs': (256, 64), 'flame': (448, 256),
            'powerups': (192, 128), 'icons': (512, 64), 'title': (1280, 832), 'backdrop': (1280, 832)}
    for name, size in want.items():
        path = os.path.join(RES, 'gfx', 'sdl', name + '.bmp')
        head = open(path, 'rb').read(30)
        assert head[:2] == b'BM' and struct.unpack('<ii', head[18:26])[0] == size[0], name
        assert struct.unpack('<H', head[28:30])[0] == (24 if name in ('title', 'backdrop') else 32), name
        assert Image.open(path).size == size, name
    for name in SOUNDS + ['mus_title', 'mus_game']:
        with wave.open(os.path.join(RES, 'sfx', 'sdl', name + '.wav'), 'rb') as w:
            assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 22050), name


def check_icons():
    data = open(os.path.join(RES, 'gfx', 'icons', 'BomberTalk.icns'), 'rb').read()
    assert data[:4] == b'icns' and struct.unpack('>I', data[4:8])[0] == len(data)
    entries, p = {}, 8
    while p < len(data):
        kind, size = data[p:p + 4], struct.unpack('>I', data[p + 4:p + 8])[0]
        entries[kind] = data[p + 8:p + size]
        p += size
    for kind, mask, size in ((b'is32', b's8mk', 16), (b'il32', b'l8mk', 32),
                             (b'ih32', b'h8mk', 48), (b'it32', b't8mk', 128)):
        d = entries[kind][4 if kind == b'it32' else 0:]
        out, i = bytearray(), 0
        while i < len(d):
            if d[i] >= 128:
                out += d[i + 1:i + 2] * (d[i] - 125)
                i += 2
            else:
                out += d[i + 1:i + 2 + d[i]]
                i += 2 + d[i]
        assert len(out) == 3 * size * size and len(entries[mask]) == size * size, kind
    res = read_r('bombertalk_icons.r')
    for kind, size in (('ICN#', 256), ('icl8', 1024), ('ics#', 64), ('ics8', 256)):
        assert len(res[(kind, 128)]) == size, kind


def main():
    import tempfile
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        for name, fn in (('colour PICTs and clut match the art', lambda: check_colour(tmp)),
                         ('SE PICTs and masks match the art', lambda: check_se(tmp)),
                         ('snd resources match the samples and the budget', check_sounds),
                         ('SE art and sound fit', check_sizes),
                         ('SDL sheets and waves have the agreed shapes', check_sdl),
                         ('icons are well formed', check_icons)):
            try:
                fn()
                print('ok   ' + name)
            except Exception as exc:                 # noqa: BLE001
                failed += 1
                print('FAIL %s: %r' % (name, exc))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
