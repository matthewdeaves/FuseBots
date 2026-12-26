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
    from PIL import Image, ImageChops
except ImportError:
    print('skipping test_art_resources.py (needs Pillow; run in the game-art container)')
    sys.exit(77)

from test_png2pict import parse_pict  # noqa: E402  (the PICT reader)

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
RES = os.path.join(ROOT, 'resources')
# (name, colour PICT, Mac SE PICT, Mac SE mask)
PICTS = [('tiles', 300, 400, 410), ('players', 301, 401, 411), ('bombs', 302, 402, 412),
         ('flame', 303, 403, 413), ('powerups', 304, 404, 414), ('icons', 305, 405, 415),
         ('title', 306, 406, None), ('backdrop', 307, 407, None), ('fx', 308, 408, 416),
         ('shield', 309, 409, 417), ('marks', 311, 502, 512),
         ('moods', 312, None, None), ('titlelife', 313, 504, None),
         ('life', 314, 505, 515)]


def ui_sheets():
    """(name, SE mask?, (SE w, h), (colour w, h)) out of include/uiplaces.def."""
    with open(os.path.join(ROOT, 'include', 'uiplaces.def')) as f:
        rows = re.findall(r'^UI_SHEET\((.*)\)$', f.read(), re.M)
    out = []
    for row in rows:
        v = [x.strip().strip('"') for x in row.split(',')]
        cols, lines = int(v[2]), int(v[3])
        out.append((v[1], v[7] == 'M', (cols * int(v[4]), lines * int(v[5])), (cols * int(v[8]), lines * int(v[9]))))
    return out


UI = ui_sheets()
PICTS += [(name, 320 + i, 420 + i if se[0] else None, 440 + i if mask else None)
          for i, (name, mask, se, _) in enumerate(UI)]
# (name, takes, takes on a one voice Mac), in the order of their numbers
with open(os.path.join(ROOT, 'include', 'sounds.def')) as f:
    SOUNDS = [(line.split('"')[1], *(int(v) for v in line.split('"')[2].split(',')[1:3]))
              for line in f if line.startswith('SOUND(')]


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
    res = read_r('fusebots_art_colour.r')
    clut = res[('clut', 300)]
    _, _, last = struct.unpack('>IHH', clut[:8])
    assert last == 255 and len(clut) == 8 + 256 * 8
    table = [tuple(v >> 8 for v in struct.unpack('>HHH', clut[10 + i * 8:16 + i * 8])) for i in range(256)]
    assert table[0] == (255, 255, 255) and table[255] == (0, 0, 0)
    for name, rid, _, _ in PICTS:
        w, h, depth, palette, rows = pict(res[('PICT', rid)], tmp)
        src = Image.open(os.path.join(RES, 'gfx', 'colour', name + '.png'))
        assert (w, h) == src.size and depth == 8 and palette == table, name
        got = b''.join(r[:w] for r in rows)
        assert got == src.tobytes(), name + ': pixels differ'


def check_se(tmp):
    res = read_r('fusebots_art_se.r')
    for name, _, pict_id, mask_id in PICTS:
        if pict_id is None:
            continue
        src = Image.open(os.path.join(RES, 'gfx', 'se', name + '.png')).convert('RGBA')
        px = src.load()
        for rid, is_mask in ((pict_id, False), (mask_id, True)):
            if rid is None:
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
    return data[42:], (rate + 0x8000) >> 16, start, end


def wav(sub, name):
    with wave.open(os.path.join(RES, 'sfx', 'classic', sub, name + '.wav'), 'rb') as w:
        return w.readframes(w.getnframes()), w.getframerate()


def check_sounds():
    for filename, sub, base in (('fusebots_snd.r', '22k', 1000), ('fusebots_snd_se.r', '11k', 1100)):
        res = read_r(filename)
        total = 0
        at = base
        for name, takes, few in SOUNDS:
            for n in range(takes):
                if sub == '11k' and n >= few:       # not for a one voice Mac
                    assert ('snd ', at + n) not in res
                    continue
                samples, rate, _, end = decode_snd(res[('snd ', at + n)])
                assert (samples, rate) == wav(sub, '%s-%d' % (name, n + 1)) and end == 0, name
                total += len(res[('snd ', at + n)])
            at += takes
        assert at <= base + 90, 'the numbers run into the title loop'
        # the SE's kick and takes of place are paid for by art it never draws
        assert total < (265 if sub == '22k' else 68) * 1024, '%s: %d bytes' % (filename, total)
        if sub == '22k':
            samples, rate, start, end = decode_snd(res[('snd ', 1090)])
            assert (samples, rate) == wav('11k', 'mus_title') and start == 0 and end == len(samples)
            total += len(res[('snd ', 1090)])
            assert total < 345 * 1024, 'colour sound total %d' % total


def se_size(name):
    with Image.open(os.path.join(RES, 'gfx', 'se', name + '.png')) as im:
        return im.size


def check_sizes():
    """The Mac SE keeps every sheet and picture unpacked in a 1.5 MB partition:
    one bit a pixel, rows rounded to 32 bits (the blitter pads cells, so allow
    twice the sheet for padded copies), masks included."""
    size = sum(len(v) for f in ('fusebots_art_se.r', 'fusebots_snd_se.r') for v in read_r(f).values())
    assert size < 256 * 1024, 'SE art and sound resources: %d bytes' % size
    unpacked = 0
    for name, _, se_id, mask_id in PICTS:
        if se_id is None:
            continue
        w, h = se_size(name)
        plane = (w + 31) // 32 * 4 * h
        unpacked += plane * (4 if mask_id else 1)
    assert unpacked < 640 * 1024, 'SE art in memory: %d bytes' % unpacked


def shapes(t):
    a = artdefs()

    def big(t):
        return t * a['ART_BIG_SCALE_SDL' if t >= 64 else 'ART_BIG_SCALE_CLASSIC']

    return {'tiles': (a['ART_TILE_COLS'] * t, a['ART_THEMES'] * t),
            'players': (a['ART_POSE_COLS'] * t, a['ART_COLOURS'] * a['ART_POSE_ROWS'] * t * 3 // 2),
            'bombs': (a['ART_BOMB_FRAMES'] * t, t),
            'flame': (a['ART_FLAME_PIECES'] * t,
                      a['ART_SE_FLAME_ROWS' if t == 24 else 'ART_FLAME_FRAMES'] * t),
            'powerups': (a['ART_POWER_TYPES'] * t, a['ART_POWER_FRAMES'] * t),
            'icons': (a['ART_ICONS'] * t, t),
            'fx': (a['ART_FX_FRAMES'] * t,
                   a['ART_SE_FX_ROWS' if t == 24 else 'ART_FX_ROWS'] * t),
            'shield': (a['ART_SHIELD_FRAMES'] * t, t * 3 // 2),
            'bigbots': (a['ART_BIG_COLS'] * big(t), a['ART_COLOURS'] * big(t) * 3 // 2)}


def artdefs():
    text = open(os.path.join(ROOT, 'include', 'artdefs.h')).read()
    return {m.group(1): int(m.group(2))
            for m in re.finditer(r'#define[ \t]+(ART_\w+)[ \t]+(\d+)\b', text)}


def check_tiers():
    a = artdefs()
    for sub, t in (('colour', 32), ('se', 24)):
        for name, size in shapes(t).items():
            with Image.open(os.path.join(RES, 'gfx', sub, name + '.png')) as im:
                assert im.size == size, (sub, name, im.size, size)
    for name, _, se, colour in UI:
        if se[0]:
            assert se_size(name) == se, (name, se_size(name))
        with Image.open(os.path.join(RES, 'gfx', 'colour', name + '.png')) as im:
            assert im.size == colour, (name, im.size)
    for name in ('title', 'backdrop'):
        assert se_size(name) == (a['ART_SE_WIN_W'], a['ART_SE_WIN_H']), name
    # the middle of each title is left calm for the menu: no character pixels
    with Image.open(os.path.join(RES, 'gfx', 'se', 'title.png')) as im:
        x, y, w, h = (a['ART_TITLE_FREE_SE_' + k] for k in 'XYWH')
        assert im.convert('L').crop((x, y, x + w, y + h)).getextrema() == (0, 0), 'SE title free rect'


def check_fit():
    """No bomber is cut off: nothing solid touches the left, right or top edge
    of its cell (the feet may stand on the bottom one)."""
    a = artdefs()
    bad = []
    for sub, t, ext in (('sdl', 64, 'bmp'), ('colour', 32, 'png'), ('se', 24, 'png')):
        big = a['ART_BIG_SCALE_SDL' if t >= 64 else 'ART_BIG_SCALE_CLASSIC']
        for name, scale in (('players', 1), ('bigbots', big)):
            cw, ch = t * scale, t * scale * 3 // 2
            with Image.open(os.path.join(RES, 'gfx', sub, name + '.' + ext)) as im:
                if sub == 'colour':      # index 1 is transparent
                    solid = im.point(lambda v: 255 if v != 1 else 0, 'L')
                else:
                    rgba = im.convert('RGBA')
                    solid = rgba.getchannel('A').point(lambda v: 255 if v >= 128 else 0)
                    if sub == 'se':      # the white halo may be cut, the ink may not
                        dark = rgba.convert('L').point(lambda v: 255 if v < 128 else 0)
                        solid = ImageChops.multiply(solid, dark)
                for y in range(0, im.height, ch):
                    for x in range(0, im.width, cw):
                        box = solid.crop((x, y, x + cw, y + ch)).getbbox()
                        if box and (box[0] == 0 or box[2] == cw or box[1] == 0):
                            bad.append((sub, name, x // cw, y // ch, box))
    assert not bad, '%d cells cut off: %s' % (len(bad), bad[:12])


def check_se_pom():
    """The Mac SE Zig wears its pom in every pose it stands, walks or dances
    in: a solid ball on the tip of the cone, the first ink of the cell."""
    a = artdefs()
    with Image.open(os.path.join(RES, 'gfx', 'se', 'players.png')) as im:
        px = im.convert('RGBA').load()
    poses = list(range(a['ART_POSE_DEATH'])) + list(range(a['ART_POSE_WIN'], a['ART_POSES']))
    poses.remove(a['ART_POSE_SPAWN'])                # a spark, no robot yet
    bad = []
    for p in poses:
        x0 = p % a['ART_POSE_COLS'] * 24
        y0 = (3 * a['ART_POSE_ROWS'] + p // a['ART_POSE_COLS']) * 36
        runs = []                                    # longest black run of each row
        for y in range(y0, y0 + 36):
            run = best = 0
            for x in range(x0, x0 + 24):
                run = run + 1 if px[x, y][3] > 127 and px[x, y][0] < 128 else 0
                best = max(best, run)
            runs.append(best)
        top = next(y for y, w in enumerate(runs) if w)
        if runs[top] < 3 or min(runs[top + 1:top + 4]) < 5:
            bad.append(p)
    assert not bad, 'no pom in poses %s' % bad


def check_se_feet():
    """On the Mac SE nobody is cut at the cell's foot (its last row stays free
    of ink), and nobody who is whole has a foot apart from his body: the ink of
    the lowest row leads up to the head. Zig, tall in his hat, lost his twice a
    step. In the heap after a death and in the puff of an arrival parts lie
    about on purpose."""
    a = artdefs()
    pieces = [*range(a['ART_POSE_DEATH'] + 3, a['ART_POSE_WIN']), a['ART_POSE_SPAWN']]
    solid = solid_pixels('se', 'players', 'png', 128)
    bad = []
    for colour in range(a['ART_COLOURS']):
        for pose in range(a['ART_POSES']):
            x = pose % a['ART_POSE_COLS'] * 24
            y = (colour * a['ART_POSE_ROWS'] + pose // a['ART_POSE_COLS']) * 36
            ink = solid.crop((x, y, x + 24, y + 36)).load()
            dots = {(i, j) for j in range(36) for i in range(24) if ink[i, j]}
            low = max(j for _, j in dots)
            todo = [d for d in dots if d[1] == low]
            seen = set(todo)
            while todo:
                i, j = todo.pop()
                near = {(i + u, j + v) for u in (-1, 0, 1) for v in (-1, 0, 1)} & dots - seen
                seen |= near
                todo += near
            if low > 34 or (pose not in pieces and min(j for _, j in seen) > 20):
                bad.append((colour, pose, low))
    assert not bad, 'cut or loose feet (robot, pose, last row): %s' % bad[:12]


def solid_pixels(sub, name, ext, alpha):
    """Where a sheet draws: black ink for the SE (its white halo may be cut),
    every index but the transparent one for colour."""
    with Image.open(os.path.join(RES, 'gfx', sub, name + '.' + ext)) as im:
        if sub == 'colour':
            return im.point(lambda v: 255 if v != 1 else 0, 'L')
        rgba = im.convert('RGBA')
    out = rgba.getchannel('A').point(lambda v: 255 if v >= alpha else 0)
    if sub == 'se':
        out = ImageChops.multiply(out, rgba.convert('L').point(lambda v: 255 if v < 128 else 0))
    return out


def check_edges():
    """Bombs, the shield and a breaking block are whole inside their cells:
    nothing drawn lies on an edge, where it was cut off flat."""
    a = artdefs()
    last = a['ART_TILE_CRUMBLE'] + a['ART_CRUMBLE_FRAMES']
    bad = []
    for sub, t, ext in (('sdl', 64, 'bmp'), ('colour', 32, 'png'), ('se', 24, 'png')):
        # (sheet, cell height, columns, the edges that count: left top right bottom)
        sheets = [('bombs', t, range(a['ART_BOMB_FRAMES']), (1, 1, 1, sub != 'se')),
                  ('tiles', t, range(a['ART_TILE_CRUMBLE'] + (3 if sub == 'se' else 1), last), (1, 1, 1, 1))]
        if sub != 'se':                      # the SE's shield is the cell's corners
            sheets.append(('shield', t * 3 // 2, range(a['ART_SHIELD_FRAMES']), (1, 1, 1, 1)))
        for name, ch, cols, edges in sheets:
            solid = solid_pixels(sub, name, ext, 40 if name == 'shield' else 128)
            for y in range(solid.height // ch):
                for x in cols:
                    box = solid.crop((x * t, y * ch, x * t + t, y * ch + ch)).getbbox()
                    if box and any(on and v == limit for on, v, limit in zip(edges, box, (0, 0, t, ch))):
                        bad.append((sub, name, x, y, box))
    assert not bad, '%d cells cut at an edge: %s' % (len(bad), bad[:12])


def check_outlines():
    """Bolt and Zig are two shapes, not two colours of one: the tops of their
    outlines differ in every standing and walking pose (colour and SDL; they
    once differed by a quarter)."""
    a = artdefs()
    bad = []
    for sub, t, ext in (('sdl', 64, 'bmp'), ('colour', 32, 'png')):
        solid = solid_pixels(sub, 'players', ext, 128)
        ch = t * 3 // 2
        for pose in range(a['ART_POSE_IDLE']):
            col, row = pose % a['ART_POSE_COLS'], pose // a['ART_POSE_COLS']
            cells = [solid.crop((col * t, y * ch, col * t + t, (y + 1) * ch))
                     for y in (c * a['ART_POSE_ROWS'] + row for c in (2, 3))]
            boxes = [c.getbbox() for c in cells]
            top = min(b[1] for b in boxes)
            cut = top + (max(b[3] for b in boxes) - top) * 2 // 5
            bolt, zig = (c.crop((0, top, t, cut)) for c in cells)
            apart = sum(ImageChops.difference(bolt, zig).histogram()[1:])
            either = sum(ImageChops.lighter(bolt, zig).histogram()[1:])
            if apart < 0.40 * either:
                bad.append((sub, pose, round(apart / either, 2)))
    assert not bad, 'Bolt and Zig alike: %s' % bad[:12]


def check_se_shield():
    """On the SE the shield stays in the corners of the cell: nothing black
    over a bomber's head or body, where a ring merged with its outline."""
    with Image.open(os.path.join(RES, 'gfx', 'se', 'shield.png')) as im:
        rgba = im.convert('RGBA')
    dark = ImageChops.multiply(rgba.getchannel('A'), rgba.convert('L').point(lambda v: 255 if v < 128 else 0))
    for f in range(artdefs()['ART_SHIELD_BREAK']):
        assert dark.crop((f * 24 + 6, 8, f * 24 + 18, 28)).getbbox() is None, 'frame %d' % f


def check_sdl():
    want = dict(shapes(64), title=(1280, 832), backdrop=(1280, 832))
    want.update((name, (w * 2, h * 2)) for name, _, _, (w, h) in UI)
    for name, size in want.items():
        path = os.path.join(RES, 'gfx', 'sdl', name + '.bmp')
        head = open(path, 'rb').read(30)
        assert head[:2] == b'BM' and struct.unpack('<ii', head[18:26])[0] == size[0], name
        assert struct.unpack('<H', head[28:30])[0] == (24 if name in ('title', 'backdrop') else 32), name
        with Image.open(path) as im:
            assert im.size == size, name
    files = ['%s-%d' % (name, n + 1) for name, takes, _ in SOUNDS for n in range(takes)]
    for name in files + ['mus_title', 'mus_game', 'mus_sudden', 'mus_match']:
        with wave.open(os.path.join(RES, 'sfx', 'sdl', name + '.wav'), 'rb') as w:
            assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 22050), name


def check_icons():
    data = open(os.path.join(RES, 'gfx', 'icons', 'FuseBots.icns'), 'rb').read()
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
    check_finder_icons()


def check_finder_icons():
    """ICN#, icl4, icl8 and the small ones share one mask; outside it the
    colour depths are white (index 0) and the 1-bit drawing is empty."""
    res = read_r('fusebots_icons.r')
    for one, four, eight, n in (('ICN#', 'icl4', 'icl8', 32), ('ics#', 'ics4', 'ics8', 16)):
        sizes = ((one, n * n // 4), (four, n * n // 2), (eight, n * n))
        for kind, size in sizes:
            assert len(res[(kind, 128)]) == size, kind

        def bit(data, i):
            return data[i // 8] >> (7 - i % 8) & 1

        image, mask = res[(one, 128)][:n * n // 8], res[(one, 128)][n * n // 8:]
        for i in range(n * n):
            if bit(mask, i):
                continue
            assert not bit(image, i), '%s: black outside the mask' % one
            assert res[(eight, 128)][i] == 0, '%s: colour outside the mask' % eight
            assert not res[(four, 128)][i // 2] >> (0 if i % 2 else 4) & 15, \
                '%s: colour outside the mask' % four
        # no holes: everything outside the mask is reached from the edge
        out = set((x, y) for y in range(n) for x in range(n) if not bit(mask, y * n + x))
        todo = [p for p in out if 0 in p or n - 1 in p]
        seen = set(todo)
        while todo:
            x, y = todo.pop()
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if q in out and q not in seen:
                    seen.add(q)
                    todo.append(q)
        assert seen == out, '%s: the mask has holes' % one


def check_life():
    """What stirs on the border is seen there: laid over its tile, each picture
    differs from the tile alone and from the picture before."""
    a = artdefs()
    for sub, t, ext, least in (('se', 24, 'png', 6), ('colour', 32, 'png', 12), ('sdl', 64, 'bmp', 60)):
        with Image.open(os.path.join(RES, 'gfx', sub, 'tiles.' + ext)) as im:
            tiles = im.convert('RGB')
        with Image.open(os.path.join(RES, 'gfx', sub, 'life.' + ext)) as im:
            life = im.convert('RGBA')
        for theme in range(a['ART_THEMES']):
            x = a['ART_TILE_BORDER_B'] * t
            before = tiles.crop((x, theme * t, x + t, theme * t + t))
            bare = before
            for frame in range(a['ART_LIFE_FRAMES']):
                cell = life.crop((frame * t, theme * t, frame * t + t, theme * t + t))
                clear = cell.getchannel('A').point(lambda v: 255 if v > 127 else 0)
                if sub != 'se':
                    pink = Image.new('RGB', cell.size, (255, 0, 255))
                    same = ImageChops.difference(cell.convert('RGB'), pink).convert('L')
                    clear = ImageChops.multiply(clear, same.point(lambda v: 255 if v else 0))
                now = Image.composite(cell.convert('RGB'), bare, clear)
                for other in (bare, before):
                    dots = ImageChops.difference(now, other).convert('L').point(lambda v: 255 if v > 24 else 0)
                    n = dots.histogram()[255]
                    assert n >= least, (sub, theme, frame, n)
                before = now


def apart(im, one, two):
    """How far two strips of a picture are apart, a dot on average."""
    dots = ImageChops.difference(im.crop(one), im.crop(two)).convert('L').histogram()
    return sum(v * n for v, n in enumerate(dots)) / float(sum(dots))


def check_ring():
    """The outer wall goes on from cell to cell, down the sides and round the
    corners: across a seam the picture changes hardly more than it does somewhere
    inside the two cells (a hedge's leaves lie as they fall). And a side is not
    the picture from the top."""
    a = artdefs()
    col = {k[9:]: v for k, v in a.items() if k.startswith('ART_TILE_')}
    down = [(p + s, q + s) for s in 'LR' for p, q in (
        ('SIDE_', 'SIDE_'), ('CORNER_T', 'SIDE_'), ('SIDE_', 'CORNER_B'))]
    down += [('SIDE_' + s, 'SIDE_%s_B' % s) for s in 'LR'] + [('SIDE_%s_B' % s, 'SIDE_' + s) for s in 'LR']
    along = [('CORNER_TL', 'BORDER'), ('BORDER', 'CORNER_TR'), ('CORNER_BL', 'BOTTOM'),
             ('BOTTOM', 'CORNER_BR'), ('BOTTOM', 'BOTTOM'), ('BOTTOM', 'BOTTOM_B'), ('BOTTOM_B', 'BOTTOM')]
    bad = []
    for sub, t, ext in (('sdl', 64, 'bmp'), ('colour', 32, 'png'), ('se', 24, 'png')):
        with Image.open(os.path.join(RES, 'gfx', sub, 'tiles.' + ext)) as im:
            sheet = im.convert('RGB')
        for theme in range(a['ART_THEMES']):
            def tile(name, theme=theme, t=t, sheet=sheet):
                x = col[name] * t
                return sheet.crop((x, theme * t, x + t, theme * t + t))
            if not ImageChops.difference(tile('SIDE_L'), tile('BORDER')).getbbox():
                bad.append((sub, theme, 'a side like the top'))
            for pairs, turn in ((down, 0), (along, 1)):
                for one, two in pairs:
                    both = Image.new('RGB', (t, 2 * t))
                    for k, name in enumerate((one, two)):
                        cell = tile(name)
                        both.paste(cell.transpose(Image.TRANSPOSE) if turn else cell, (0, k * t))
                    # a side ends at the wall along the bottom, but for its top
                    x0, x1 = {'SIDE_LCORNER_BL': (0, t * 5 // 8), 'SIDE_RCORNER_BR': (t * 3 // 8, t)}.get(one + two, (0, t))
                    steps = [apart(both, (x0, y, x1, y + 1), (x0, y + 1, x1, y + 2)) for y in range(2 * t - 1)]
                    seam = steps.pop(t - 1)
                    if seam > max(steps) * 1.5:
                        bad.append((sub, theme, one, two, round(seam), round(max(steps))))
    assert not bad, bad


def check_lids():
    """The Mac SE copies whole words: the shut eyes begin at a multiple of 16
    dots in their sheet and in the title, and change it."""
    a = artdefs()
    w, h = a['ART_TITLE_LIFE_SE_W'], a['ART_TITLE_LIFE_SE_H']
    assert w % 16 == 0, w
    with Image.open(os.path.join(RES, 'gfx', 'se', 'title.png')) as im:
        title = im.convert('L')
    with Image.open(os.path.join(RES, 'gfx', 'se', 'titlelife.png')) as im:
        lids = im.convert('L')
    assert lids.size == (4 * w, h)
    for k in range(4):
        x, y = a['ART_TITLE_LIFE_SE_X%d' % k], a['ART_TITLE_LIFE_SE_Y%d' % k]
        assert x % 16 == 0 and x + w <= title.width, (k, x)
        box = ImageChops.difference(title.crop((x, y, x + w, y + h)), lids.crop((k * w, 0, k * w + w, h))).getbbox()
        # eyes, whole: the change ends inside the cell
        assert box and box[0] > 0 and box[1] > 0 and box[2] < w and box[3] < h, (k, box)


def check_wind():
    """SDL's title: the grass and the stars change inside their cells and meet
    the picture at the edges, clear of the robots that breathe."""
    a = artdefs()
    with Image.open(os.path.join(RES, 'gfx', 'sdl', 'title.bmp')) as im:
        title = im.convert('RGB')
    with Image.open(os.path.join(RES, 'gfx', 'sdl', 'titlewind.bmp')) as im:
        sheet = im.convert('RGB')
    top = 0
    for kind, seam in (('WIND', 2), ('STAR', 12)):
        name = 'ART_TITLE_%s_SDL_' % kind
        w, h, n = (a[name + k] for k in ('W', 'H', 'COUNT'))
        for k in range(n):
            x, y = a[name + 'X%d' % k], a[name + 'Y%d' % k]
            for r in range(4):
                # Rusty's begins left of the window
                bx, by = (a.get('ART_TITLE_BREATH_SDL_%s%d' % (c, r), 0) for c in 'XY')
                assert x + w <= bx or bx + a['ART_TITLE_BREATH_SDL_W'] <= x or \
                    y + h <= by or by + a['ART_TITLE_BREATH_SDL_H'] <= y, (kind, k, 'over robot', r)
            for f in range(2):
                cell = sheet.crop((k * w, top + f * h, k * w + w, top + f * h + h))
                diff = ImageChops.difference(cell, title.crop((x, y, x + w, y + h))).convert('L')
                assert diff.getextrema()[1] > 20, (kind, k, f, 'does not move')
                diff.paste(0, (1, 1, w - 1, h - 1))
                assert diff.getextrema()[1] <= seam, (kind, k, f, 'has a seam')
        top += 2 * h


def check_shield_seen():
    """Who has a shield is seen on every map, on SDL too: along its rim the
    bubble is at least 25 of 255 lighter or darker than the floor."""
    a = artdefs()
    with Image.open(os.path.join(RES, 'gfx', 'sdl', 'tiles.bmp')) as im:
        tiles = im.convert('RGBA')
    with Image.open(os.path.join(RES, 'gfx', 'sdl', 'shield.bmp')) as im:
        sheet = im.convert('RGBA')
    for theme in range(a['ART_THEMES']):
        for kind in ('A', 'B'):
            x = a['ART_TILE_FLOOR_' + kind] * 64
            floor = Image.new('RGBA', (64, 96))
            for y in (0, 64):
                floor.paste(tiles.crop((x, theme * 64, x + 64, theme * 64 + 64)), (0, y))
            for f in range(a['ART_SHIELD_BREAK'] + 1):
                cell = sheet.crop((f * 64, 0, f * 64 + 64, 96))
                rim = cell.getchannel('A').point(lambda v: 255 if v >= 128 else 0)
                on = Image.alpha_composite(floor, cell).convert('L')
                off = ImageChops.difference(on, floor.convert('L')).histogram(rim)
                n = sum(off)
                assert n > 300, 'frame %d has no rim: %d dots' % (f, n)
                mean = sum(v * k for v, k in enumerate(off)) / float(n)
                assert mean >= 25, (theme, kind, f, round(mean))


def main():
    import tempfile
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        for name, fn in (('colour PICTs and clut match the art', lambda: check_colour(tmp)),
                         ('SE PICTs and masks match the art', lambda: check_se(tmp)),
                         ('snd resources match the samples and the budget', check_sounds),
                         ('SE art and sound fit', check_sizes),
                         ('sheets have the shapes of artdefs.h', check_tiers),
                         ('SDL sheets and waves have the agreed shapes', check_sdl),
                         ('no bomber is cut off by its cell', check_fit),
                         ('the SE shield leaves the bomber clear', check_se_shield),
                         ('the SE Zig wears its pom', check_se_pom),
                         ('the SE robots have their feet', check_se_feet),
                         ('no bomb, shield or debris is cut by its cell', check_edges),
                         ('Bolt and Zig are apart by outline', check_outlines),
                         ('the life of the border is seen', check_life),
                         ('the outer wall goes on from cell to cell', check_ring),
                         ('the shut eyes of the SE title fall on whole words', check_lids),
                         ('the shield is seen on every map', check_shield_seen),
                         ('the grass and stars of the SDL title fit into it', check_wind),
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
