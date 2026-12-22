"""
The Mac SE tiles and objects: 24 px, one bit, drawn at final size.

Floors are nearly white with a few marks, so everything that matters is the
darkest thing near it. Walls have a top and a front face in heavy patterns;
breakable blocks are light objects with a black outline on the floor. Each
theme has its own marks and shapes.
"""
import random

import numpy as np
from PIL import Image, ImageDraw

import flame
from common import A, BIG_POSES, blank_sheet, dilate, put

T = 24
K, W = 0, 255
GARDEN, FACTORY, ICE = range(3)


def new(fill=W):
    img = Image.new("L", (T, T), fill)
    d = ImageDraw.Draw(img)
    return img, d


def pattern(img, box, fn):
    """Set the pixels of box=(x0, y0, x1, y1) from fn(x, y): 0, 255 or None."""
    p = img.load()
    for y in range(box[1], box[3]):
        for x in range(box[0], box[2]):
            v = fn(x, y)
            if v is not None:
                p[x, y] = v


def dots(img, points, v=K):
    p = img.load()
    for x, y in points:
        if 0 <= x < img.width and 0 <= y < img.height:
            p[x, y] = v


# ------------------------------------------------------------------ floors

def floor(theme, variant):
    img, d = new()
    if theme == GARDEN:
        tufts = [(4, 7), (16, 17)] if variant == 0 else [(17, 5)]
        for x, y in tufts:            # a tuft of grass
            dots(img, [(x, y - 2), (x, y - 1), (x, y), (x - 2, y - 1), (x - 1, y), (x + 2, y - 1), (x + 1, y)])
        if variant == 1:              # a daisy
            dots(img, [(7, 15), (9, 15), (8, 14), (8, 16), (6, 13), (10, 13), (6, 17), (10, 17)])
    elif theme == FACTORY:            # floor plates with corner screws
        dots(img, [(x, 0) for x in range(0, T, 2)] + [(0, y) for y in range(0, T, 2)])
        dots(img, [(3, 3), (20, 3), (3, 20), (20, 20)])
        if variant == 1:              # tread marks
            for x, y in ((8, 9), (14, 13), (8, 17)):
                d.line([x, y, x + 3, y - 3], fill=K)
    else:                             # ice: glints and hairline cracks
        if variant == 0:
            d.line([4, 17, 8, 13], fill=K)
            d.line([6, 19, 7, 18], fill=K)
            dots(img, [(18, 5), (17, 6), (19, 6), (18, 7)])
        else:
            d.line([13, 3, 15, 8, 20, 10], fill=K)
            d.line([15, 8, 12, 12], fill=K)
            dots(img, [(5, 19), (6, 6)])
    return img


def shade(img):
    """The floor under a wall or block: a dotted shadow along the top."""
    out = img.copy()

    def fn(x, y):
        if y < 3:
            return K if (x + y) % 2 == 0 else W
        if y < 6:
            return K if (x % 4 == (2 if y == 4 else 0) and y in (4,)) or (y == 3 and x % 2 == 1) else None
        return None
    pattern(out, (0, 0, T, 6), fn)
    return out


# ------------------------------------------------------------------ walls

def border(theme):
    img, d = new(K)
    rnd = random.Random(70 + theme)
    if theme == GARDEN:               # clipped hedge: black mass, leaves in light
        for gy in range(0, 16, 5):
            for gx in range(0, T, 6):
                x, y = gx + (3 if gy % 10 else 0), gy + 2
                for dx, dy in ((0, 0), (1, -1), (2, -1), (3, 0)):
                    img.putpixel(((x + dx) % T, y + dy), W)
        for x in range(0, T, 6):      # leaves hanging over the front
            d.polygon([(x, 16), (x + 3, 19), (x + 5, 16)], fill=K)
        d.line([0, 16, T - 1, 16], fill=W)
        for x in range(0, T, 6):
            d.polygon([(x + 1, 16), (x + 3, 18), (x + 4, 16)], fill=K)
        dots(img, [(2, 21), (11, 20), (19, 22), (7, 22), (15, 21)], W)
    elif theme == FACTORY:            # riveted steel plate
        d.rectangle([2, 2, 21, 13], outline=W)
        pattern(img, (4, 4, 20, 12), lambda x, y: W if (x + y) % 4 == 0 and y % 2 == 0 else None)
        for x, y in ((4, 4), (18, 4), (4, 10), (18, 10)):
            d.rectangle([x, y, x + 1, y + 1], fill=W)
        d.line([0, 16, T - 1, 16], fill=W)
        pattern(img, (0, 18, T, 23), lambda x, y: W if (x + y) % 8 < 3 else K)   # hazard stripes
    else:                             # ice wall: dark blocks, white cracks
        d.line([0, 0, T - 1, 0], fill=W)
        d.line([0, 8, T - 1, 8], fill=W)
        d.line([11, 1, 11, 7], fill=W)
        d.line([3, 9, 3, 15], fill=W)
        d.line([19, 9, 19, 15], fill=W)
        d.line([4, 3, 7, 6], fill=W)
        d.line([14, 11, 16, 13, 15, 15], fill=W)
        d.rectangle([0, 16, T - 1, 17], fill=W)
        for x, n in ((1, 4), (6, 2), (10, 5), (15, 3), (20, 4)):   # icicles
            d.polygon([(x, 18), (x + 3, 18), (x + 1, 18 + n)], fill=W)
    return img


def pillar(theme):
    img, d = new()
    if theme == GARDEN:               # stone planter with a flowering bush
        d.rectangle([2, 13, 21, 22], fill=K)
        d.rectangle([1, 11, 22, 14], fill=W, outline=K)
        pattern(img, (4, 16, 20, 21), lambda x, y: W if x % 5 == 1 and y % 3 == 1 else None)
        for x, y, r in ((7, 8, 5), (16, 8, 5), (12, 5, 5)):
            d.ellipse([x - r, y - r, x + r, y + r], fill=K, outline=K)
        for x, y in ((7, 7), (15, 9), (12, 3), (17, 5)):
            dots(img, [(x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)], W)
        d.line([2, 23, 21, 23], fill=K)
    elif theme == FACTORY:            # steel column: bright cap, dark shaft
        d.rectangle([1, 1, 22, 14], fill=W, outline=K, width=2)
        for x, y in ((4, 4), (18, 4), (4, 10), (18, 10)):
            d.rectangle([x, y, x + 1, y + 1], fill=K)
        d.ellipse([8, 4, 15, 11], outline=K, width=2)
        d.rectangle([1, 15, 22, 23], fill=K)
        d.line([4, 17, 4, 21], fill=W)
        d.line([6, 17, 6, 21], fill=W)
        pattern(img, (16, 17, 21, 22), lambda x, y: W if (x + y) % 3 == 0 else None)
    else:                             # snow-capped boulder
        d.polygon([(1, 22), (2, 10), (7, 3), (17, 2), (22, 9), (22, 22)], fill=K)
        d.polygon([(3, 10), (8, 4), (16, 3), (21, 9), (18, 12), (16, 9), (13, 13), (9, 9), (6, 12)], fill=W)
        d.line([6, 15, 9, 20], fill=W)
        d.line([15, 16, 18, 14], fill=W)
        d.line([13, 19, 17, 21], fill=W)
        d.line([1, 23, 22, 23], fill=K)
    return img


# ------------------------------------------------------------------ blocks

def block_art(theme):
    """The breakable block as (image, mask) so it can also be broken up."""
    img, d = new()
    m = Image.new("L", (T, T), 0)
    dm = ImageDraw.Draw(m)
    if theme == GARDEN:               # wooden crate with a cross brace
        dm.rectangle([1, 1, 22, 22], fill=255)
        d.rectangle([1, 1, 22, 22], fill=W, outline=K, width=2)
        d.rectangle([5, 5, 18, 18], outline=K)
        d.line([6, 17, 17, 6], fill=K, width=3)
        d.line([6, 15, 15, 6], fill=W)
        for x, y in ((3, 3), (20, 3), (3, 20), (20, 20)):
            dots(img, [(x, y)])
        d.rectangle([21, 3, 22, 22], fill=K)
        d.rectangle([3, 21, 22, 22], fill=K)
    elif theme == FACTORY:            # oil drum
        dm.rectangle([3, 3, 20, 21], fill=255)
        dm.ellipse([3, 0, 20, 7], fill=255)
        dm.ellipse([3, 16, 20, 23], fill=255)
        d.ellipse([3, 16, 20, 23], fill=K)
        d.rectangle([3, 3, 20, 20], fill=W)
        d.line([3, 3, 3, 20], fill=K, width=1)
        d.rectangle([17, 3, 20, 20], fill=K)
        d.line([15, 5, 15, 19], fill=K)
        d.line([3, 9, 20, 9], fill=K, width=2)
        d.line([3, 16, 20, 16], fill=K, width=2)
        d.ellipse([3, 0, 20, 7], fill=W, outline=K, width=1)
        d.ellipse([12, 2, 16, 4], fill=K)
        d.line([6, 11, 6, 14], fill=K)
    else:                             # ice cube
        dm.rounded_rectangle([1, 1, 22, 22], 4, fill=255)
        d.rounded_rectangle([1, 1, 22, 22], 4, fill=W, outline=K, width=1)
        d.rounded_rectangle([4, 4, 19, 19], 3, outline=K)
        d.line([4, 4, 1, 1], fill=K)
        d.line([19, 19, 22, 22], fill=K)
        d.line([7, 13, 13, 7], fill=K, width=2)
        d.line([10, 16, 16, 10], fill=K)
        pattern(img, (3, 20, 22, 23), lambda x, y: K if m.getpixel((x, y)) and (x + y) % 2 == 0 else None)
        d.line([21, 5, 21, 20], fill=K, width=2)
    return img, m


def block(theme):
    img = floor(theme, 0)
    b, m = block_art(theme)
    ring = dilate(np.asarray(m) > 0)
    a = np.asarray(img).copy()
    a[ring] = W
    img = Image.fromarray(a, "L")
    img.paste(b, (0, 0), m)
    return img


SHARDS = [  # polygon, direction
    ([(0, 0), (11, 0), (9, 8), (0, 10)], (-1, -1)),
    ([(11, 0), (24, 0), (24, 9), (15, 11), (9, 8)], (1, -1)),
    ([(0, 10), (9, 8), (15, 11), (10, 16), (0, 17)], (-1.3, 0)),
    ([(24, 9), (24, 17), (14, 18), (10, 16), (15, 11)], (1.3, 0.1)),
    ([(0, 17), (10, 16), (14, 18), (11, 24), (0, 24)], (-0.8, 1)),
    ([(14, 18), (24, 17), (24, 24), (11, 24)], (0.9, 1)),
]


def crumble(theme, f):
    """Six frames drawn over the floor; returns RGBA."""
    b, m = block_art(theme)
    out = Image.new("RGBA", (T, T), (0, 0, 0, 0))

    def stamp(img, mask, halo=True):
        a = np.asarray(out).copy()
        mm = np.asarray(mask) > 0
        if halo:
            a[dilate(mm)] = (255, 255, 255, 255)
        g = np.asarray(img)
        a[mm] = np.dstack([g, g, g, np.full_like(g, 255)])[mm]
        return Image.fromarray(a, "RGBA")

    if f == 0:                        # it cracks
        b = b.copy()
        d = ImageDraw.Draw(b)
        for path in ([(12, 0), (10, 8), (14, 12), (9, 17), (12, 23)], [(10, 8), (3, 10)], [(14, 12), (22, 9)]):
            d.line(path, fill=W, width=4)
            d.line(path, fill=K, width=2)
        return stamp(b, m, False)
    rnd = random.Random(theme * 10 + f)
    spread = [0, 1.6, 3.6, 5.5, 7, 8][f]
    scale = [1, 0.92, 0.70, 0.48, 0.30, 0.16][f]
    for n, (poly, (dx, dy)) in enumerate(SHARDS):
        if f >= 4 and n % 2:
            continue
        cx = sum(p[0] for p in poly) / float(len(poly))
        cy = sum(p[1] for p in poly) / float(len(poly))
        pm = Image.new("L", (T, T), 0)
        ImageDraw.Draw(pm).polygon([(cx + (x - cx) * scale, cy + (y - cy) * scale) for x, y in poly], fill=255)
        pm = np.asarray(pm) > 0
        mm = pm & (np.asarray(m) > 0) if f < 4 else pm
        piece = np.asarray(b).copy()
        edge = mm & ~_erode(mm)
        piece[edge] = K
        if f >= 3:                    # small chips read better solid
            piece[mm] = K
        ox = int(round(dx * spread + rnd.uniform(-0.6, 0.6)))
        oy = int(round(dy * spread * 0.8 + (f - 2.5) * 0.8 * (f > 2)))
        moved_m = _move(mm.astype(np.uint8) * 255, ox, oy)
        moved_p = _move(piece, ox, oy)
        out = stamp(Image.fromarray(moved_p), Image.fromarray(moved_m))
    if f in (2, 3, 4):                # dust: loose dots, not rings
        out = out.copy()
        p = out.load()
        r = [0, 0, 7, 9, 10][f]
        for y in range(T):
            for x in range(T):
                q = ((x - 12) ** 2 + (y - 14) ** 2 * 1.6) ** 0.5
                if q < r and q > r - [0, 0, 5, 3, 2][f] and (x + y * 3 + f) % (f + 1) == 0 and p[x, y][3] == 0:
                    p[x, y] = (0, 0, 0, 255)
    return out


def _erode(m):
    p = np.pad(m, 1)
    return p[1:-1, 1:-1] & p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:]


def _move(a, dx, dy):
    out = np.zeros_like(a)
    h, w = a.shape
    out[max(0, dy):h + min(0, dy), max(0, dx):w + min(0, dx)] = \
        a[max(0, -dy):h + min(0, -dy), max(0, -dx):w + min(0, -dx)]
    return out


def tiles():
    s = blank_sheet("tiles", T)

    def solid(img):
        return img.convert("RGBA")

    for th in range(A["ART_THEMES"]):
        a = floor(th, 0)
        cells = {A["ART_TILE_FLOOR_A"]: solid(a), A["ART_TILE_FLOOR_B"]: solid(floor(th, 1)),
                 A["ART_TILE_FLOOR_SHADE"]: solid(shade(a)), A["ART_TILE_BORDER"]: solid(border(th)),
                 A["ART_TILE_PILLAR"]: solid(pillar(th)), A["ART_TILE_BLOCK"]: solid(block(th))}
        for f in range(A["ART_CRUMBLE_FRAMES"]):
            cells[A["ART_TILE_CRUMBLE"] + f] = crumble(th, f)
        for col, im in cells.items():
            put(s, "tiles", T, col, th, im)
    return s


# ------------------------------------------------------------------ objects

class Obj:
    """A masked cell: black and white drawing with a white halo."""

    def __init__(self):
        self.img = Image.new("RGBA", (T, T), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def done(self, halo=True):
        a = np.asarray(self.img).copy()
        a[..., 3] = np.where(a[..., 3] > 127, 255, 0)
        if halo:
            ink = a[..., 3] > 0
            a[dilate(ink) & ~ink] = (255, 255, 255, 255)
        return Image.fromarray(a, "RGBA")


BK, WH = (0, 0, 0, 255), (255, 255, 255, 255)


def spark(d, x, y, r, turn):
    """A star that changes shape as it turns."""
    arms = ((1, 0), (0, 1), (-1, 0), (0, -1)) if turn % 2 == 0 else ((1, 1), (-1, 1), (-1, -1), (1, -1))
    k = 1.0 if turn % 2 == 0 else 0.75
    for dx, dy in arms:
        d.line([x, y, x + dx * r * k, y + dy * r * k], fill=BK, width=1)
    d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=WH, outline=BK)


def bomb(f):
    o = Obj()
    d = o.d
    hot = f >= A["ART_BOMB_HOT"]
    if not hot:
        w, h = [(17, 16), (18, 16), (19, 17), (18, 18), (17, 18), (16, 17)][f]
    else:
        w, h = [(19, 18), (21, 19)][f - A["ART_BOMB_HOT"]]
    cx, bottom = 11, 22
    x0, y0 = cx - w // 2, bottom - h
    invert = f == A["ART_BOMB_HOT"]
    body, lit = (WH, BK) if invert else (BK, WH)
    d.rectangle([cx, y0 - 2, cx + 5, y0 + 1], fill=body, outline=BK)           # the cap
    d.ellipse([x0, y0, x0 + w, bottom], fill=body, outline=BK, width=2)
    d.arc([x0 + 3, y0 + 3, x0 + w - 3, bottom - 3], 180, 262, fill=lit, width=2)
    d.point((x0 + 4, y0 + h // 2 + 2), fill=lit)
    band = y0 + h // 2 + 2
    d.line([x0 + 2, band, x0 + w - 2, band], fill=lit)
    for x in range(x0 + 5, x0 + w - 3, 4):
        d.point((x, band + 2), fill=lit)
    d.line([cx + 4, y0 - 2, cx + 6, y0 - 4, cx + 8, y0 - 3], fill=BK, width=2)
    sx, sy = cx + 9, max(4, y0 - 2)
    if not hot:
        spark(d, sx + [0, 0, -1, -1, 0, 0][f], sy + [0, -1, 0, 1, 0, -1][f], [5, 4, 5, 4, 5, 4][f], f)
    else:
        spark(d, sx - 1, sy + 1, 5, f)
        spark(d, sx - 1, sy + 1, 4, f + 1)
        for x, y in ((2, 4), (4, 6), (2, 9)) if invert else ((21, 16), (23, 19), (1, 14), (2, 5)):
            d.line([x, y, x + 1, y - 1], fill=BK)
    return o.done()


def bombs():
    s = blank_sheet("bombs", T)
    for f in range(A["ART_BOMB_FRAMES"]):
        put(s, "bombs", T, f, 0, bomb(f))
    return s


# ---- flame: hard shapes, white hot inside a ragged black edge

def flame_cell(piece, f):
    """A ragged black-edged band, white hot inside. The two dying frames keep
    the same footprint (the tile still kills) and turn into grey smoke, then
    into a broken outline."""
    die = f - A["ART_FLAME_DIE"]
    x, y = flame.grid(T)
    d = flame.depth(piece, x, y, f)
    yy, xx = np.mgrid[0:T, 0:T]
    inside = d > 0.02
    out = np.zeros((T, T, 4), np.uint8)
    out[inside] = WH
    alt = f % 2
    if die < 0:
        black = inside & (d <= 0.40)
        # tongues of black licking into the heat, swapping places every frame
        u = x if piece in (A["ART_FLAME_H"], A["ART_FLAME_END_L"], A["ART_FLAME_END_R"]) else y
        if piece == A["ART_FLAME_CENTRE"]:
            u = np.arctan2(y - 0.5, x - 0.5) / np.pi * 2
        lick = 0.40 + 0.30 * np.abs(((u * 4 + alt * 0.5) % 1.0) * 2 - 1)
        black |= inside & (d <= lick)
        # a dotted ember ring, then the white heat
        black |= inside & (d <= 0.82) & ((xx + yy + alt) % 2 == 0) & ((xx - yy) % 4 == 0)
    elif die == 0:
        black = inside & ((d <= 0.24) | (((xx + yy) % 2 == 0) & (d <= 0.70)))
    else:
        black = inside & (((d <= 0.24) & (((xx + yy) // 3) % 2 == 0))
                          | ((xx % 4 == 1) & (yy % 4 == 1)))
    out[black] = BK
    halo = dilate(out[..., 3] > 0) & ~(out[..., 3] > 0)
    # no halo on the cell edge, or neighbouring pieces would show a seam
    halo[0, :] = halo[-1, :] = halo[:, 0] = halo[:, -1] = False
    out[halo] = WH
    return Image.fromarray(out, "RGBA")


def flames():
    s = blank_sheet("flame", T)
    for f in range(A["ART_FLAME_FRAMES"]):
        for p in range(A["ART_FLAME_PIECES"]):
            put(s, "flame", T, p, f, flame_cell(p, f))
    return s


# ---- power-ups: six emblems that differ by outline alone, bobbing and twinkling

def _poly_mask(pts, ox=0, oy=0):
    m = Image.new("L", (T, T), 0)
    ImageDraw.Draw(m).polygon([(x + ox, y + oy) for x, y in pts], fill=255)
    return np.asarray(m) > 127


def _ellipse_mask(box):
    m = Image.new("L", (T, T), 0)
    ImageDraw.Draw(m).ellipse(box, fill=255)
    return np.asarray(m) > 127


def _bits(rows, ox, oy):
    """A hand drawn patch: '#' in the mask at (ox, oy) on."""
    m = np.zeros((T, T), bool)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == "#" and 0 <= y + oy < T and 0 <= x + ox < T:
                m[y + oy, x + ox] = True
    return m


FLAMES = [
    [(11, 0), (14, 4), (15, 7), (18, 4), (21, 10), (21, 14), (18, 18), (14, 19), (8, 19), (4, 17),
     (2, 13), (3, 8), (6, 5), (7, 9), (9, 6)],
    [(13, 0), (14, 5), (17, 7), (19, 5), (21, 11), (21, 14), (18, 18), (14, 19), (8, 19), (4, 17),
     (2, 13), (3, 6), (5, 3), (7, 8), (10, 5)],
]
BOLT = [(10, 0), (20, 0), (15, 7), (21, 7), (5, 20), (9, 11), (3, 11)]
CREST = [(2, 1), (8, 2), (11, 0), (12, 0), (15, 2), (21, 1), (21, 10), (17, 15), (12, 19), (11, 19),
         (6, 15), (2, 10)]


def emblem(kind, f, y):
    """(body mask, black detail, white detail) for one frame, top at y."""
    black, white = np.zeros((T, T), bool), np.zeros((T, T), bool)
    if kind == A["ART_POWER_FLAME"]:
        body = _poly_mask(FLAMES[(f // 2) % 2], 0, y)
        core = [(12, 7), (13, 10), (16, 10), (16, 15), (13, 17), (10, 17), (7, 15), (7, 12), (10, 12)]
        if f % 2:
            core = [(10, 7), (12, 11), (15, 9), (16, 15), (13, 17), (10, 17), (7, 15), (8, 10)]
        black = _poly_mask(core, 0, y)
        white = _ellipse_mask([10, y + 13, 13, y + 16])
    elif kind == A["ART_POWER_BOMB"]:      # a round token: little bomb and a plus
        body = _ellipse_mask([2, y, 21, y + 19])
        black = _ellipse_mask([5, y + 7, 14, y + 16])
        black |= _bits(["..##", ".##.", "##.."], 11, y + 5)
        black |= _bits([".##.", ".##.", "####", "####", ".##.", ".##."], 14, y + 10)
        black &= ~_bits(["#..#", "....", "....", "....", "....", "#..#"], 14, y + 10)
        white = _bits([".##", "#..", "#.."], 7, y + 9)
        black |= _bits([["#.#", ".#.", "#.#"], [".#.", "###", ".#."]][f % 2], 14, y + 2)
    elif kind == A["ART_POWER_SPEED"]:     # a bolt, solid
        body = _poly_mask(BOLT, 0, y)
        black = body.copy()
        white = _poly_mask([(12, 2), (16, 2), (11, 9), (8, 9)], 0, y) if f % 3 != 2 else white
        for j, row in enumerate((4, 14, 17)):
            n = 2 + (f + j * 2) % 3
            x0 = (1, 17, 14)[j]
            line = np.zeros((T, T), bool)
            line[y + row, x0:x0 + n] = True
            body |= line
            black |= line
    elif kind == A["ART_POWER_SHIELD"]:    # a crest, quartered
        body = _poly_mask(CREST, 0, y)
        black = body & (_bits(["#" * 9] * 7, 3, y + 3) | _bits(["#" * 9] * 9, 12, y + 10))
    elif kind == A["ART_POWER_PIERCE"]:    # a fat arrow through a broken bar
        dx = (-1, 0, 1, 2, 1, 0)[f]
        arrow = [(1, 4), (5, 7), (12, 7), (12, 2), (22, 10), (12, 18), (12, 13), (5, 13), (1, 16),
                 (4, 10)]
        body = _poly_mask(arrow, dx - 1 if dx > 0 else 0, y)
        black = _poly_mask([(4, 9), (13, 9), (13, 7), (18, 10), (13, 13), (13, 11), (4, 11)],
                           dx - 1 if dx > 0 else 0, y)
        for top, n in ((0, 5), (15, 5)):           # the two halves of the bar
            jolt = 1 if f in (2, 3) else 0
            piece = np.zeros((T, T), bool)
            y0 = max(0, y + top + (-jolt if top == 0 else jolt))
            piece[y0:y0 + n, 7:11] = True
            piece &= ~body
            body |= piece
            black |= piece
    else:                                  # a ghost: round head, ragged hem
        head = _ellipse_mask([3, y, 20, y + 17])
        head[y + 9:, :] = False
        trunk = np.zeros((T, T), bool)
        trunk[y + 8:y + 17, 3:21] = True
        body = head | trunk
        shift = (f % 4 >= 2) * 3
        for x in range(3, 21):
            k = (x + shift) % 6
            depth = (0, 1, 3, 3, 1, 0)[k]
            body[y + 17:y + 17 + depth, x] = True
        eye = ["###", "###", "###", "###"] if f != 4 else ["...", "...", "###", "..."]
        look = (0, 0, 1, 1, 0, -1)[f]
        black = _bits(eye, 7 + look, y + 5) | _bits(eye, 14 + look, y + 5)
        black |= _bits(["##", "##"], 11 + look, y + 11)
    return body, black, white


def power(kind, f):
    y = [2, 1, 0, 0, 1, 2][f]
    body, black, white = emblem(kind, f, y)
    inner = _erode(body)
    a = np.zeros((T, T, 4), np.uint8)
    a[body] = BK
    a[_erode(inner)] = WH
    a[black & inner] = BK
    a[white & inner] = WH
    if kind == A["ART_POWER_SPEED"]:
        a[black] = BK
    ink = a[..., 3] > 0
    halo = dilate(ink) & ~ink
    a[halo] = WH
    # a twinkle beside it: what every pickup has and no danger does
    for k, (sx, sy) in enumerate(((2, 3), (21, 2), (21, 17))):
        r = (0, 1, 2, 1, 0, 0)[(f + 2 * k) % 6]
        if r and not ink[sy - 2:sy + 3, max(0, sx - 2):sx + 3].any():
            for d in range(-r, r + 1):
                a[sy, min(T - 1, max(0, sx + d))] = BK
                a[min(T - 1, max(0, sy + d)), sx] = BK
    # its shadow stays on the floor and narrows as it rises
    inset = 6 - y
    if not ink[23].any():
        a[23, 2 + inset:22 - inset] = BK
    return Image.fromarray(a, "RGBA")


def powerups():
    s = blank_sheet("powerups", T)
    for k in range(A["ART_POWER_TYPES"]):
        for f in range(A["ART_POWER_FRAMES"]):
            put(s, "powerups", T, k, f, power(k, f))
    return s


# ---- the shield: four heavy corner arcs and a glint, then it shatters.
# A closed ring is as narrow as a bomber and merges with its outline, so the
# corners of the cell, which no standing bomber reaches, carry the shield.

SH = 36
RIM = (12.0, 19.5, 11.2, 16.0)      # centre and radii the shards fly out from

ARC_HEAD = ("..####",              # the top left arc ...
            ".#####",
            "##....",
            "##....",
            "##....",
            "##....")
ARC_HEEL = (".###",                # ... and the shorter bottom left one, upside
            "##..",                # down here: the feet leave it less room
            "##..",
            "##..",
            "##..",
            "##..")
ARC_TOP, ARC_FOOT = 1, 29
# where the glint sits, clockwise from the top left
GLINT = ((2, 3), (21, 3), (22, 8), (21, 32), (2, 32), (1, 8))


def arcs():
    """The black pixels of the four arcs, 2 pixels wide, at the cell's edges."""
    m = np.zeros((SH, T), bool)
    for rows, y, flip_y in ((ARC_HEAD, ARC_TOP, False), (ARC_HEEL, ARC_FOOT, True)):
        a = np.array([[ch == "#" for ch in row] for row in rows])
        h, w = a.shape
        b = a[::-1] if flip_y else a
        m[y:y + h, :w] |= b
        m[y:y + h, T - w:] |= b[:, ::-1]
    return m


def _ring(k=1.0, width=1.0):
    """Pixels on the ellipse, and the angle of every pixel round it."""
    cx, cy, rx, ry = RIM
    yy, xx = np.mgrid[0:SH, 0:T] + 0.5
    dx, dy = xx - cx, yy - cy
    r = np.hypot(dx / (rx * k), dy / (ry * k))
    dist = np.abs(r - 1.0) * (np.hypot(dx, dy) / np.maximum(r, 1e-3))
    return dist <= width / 2.0, np.arctan2(-dy / ry, dx / rx)


def _twinkle(a, x, y, r):
    pts = [(x + d, y) for d in range(-r, r + 1)] + [(x, y + d) for d in range(-r, r + 1)]
    m = np.zeros(a.shape[:2], bool)
    for px, py in pts:
        if 0 <= px < a.shape[1] and 0 <= py < a.shape[0]:
            m[py, px] = True
    a[dilate(m) & ~m] = WH
    a[m] = BK


def shield_cell(frame):
    a = np.zeros((SH, T, 4), np.uint8)
    cx, cy, rx, ry = RIM

    yy, xx = np.mgrid[0:SH, 0:T] + 0.5
    outside = np.hypot((xx - cx) / rx, (yy - cy) / ry) > 1.0

    def stroke(m, inner_halo=False):
        # a white edge outside only, so loose shards do not eat into the robot
        a[dilate(m) & ~m & (a[..., 3] == 0) & (outside | inner_halo)] = WH
        a[m] = BK

    if frame < A["ART_SHIELD_BREAK"]:
        m = arcs()
        stroke(m, True)
        x, y = GLINT[frame % len(GLINT)]
        d = np.abs(xx - 0.5 - x) + np.abs(yy - 0.5 - y)
        star = (d <= 2) | (((xx - 0.5 == x) | (yy - 0.5 == y)) & (d <= 3))
        a[dilate(star) & ~star] = BK
        a[star] = WH
        return Image.fromarray(a, "RGBA")
    k = frame - A["ART_SHIELD_BREAK"]
    if k == 0:                       # the arcs flare and burst
        stroke(dilate(arcs()), True)
        for x, y in GLINT[:2] + GLINT[3:5]:
            _twinkle(a, x, y, 3)
        return Image.fromarray(a, "RGBA")
    grow = [1.0, 1.04, 1.07, 1.09, 1.10][k]
    half = [0.0, 0.30, 0.20, 0.10, 0.0][k]
    for i in range(8):
        at = i * np.pi / 4 + 0.35 + (i % 3 - 1) * 0.12
        x = cx + rx * grow * np.cos(at) * (1.0 if i % 2 else 0.94)
        y = cy - ry * grow * np.sin(at) * (1.0 if i % 2 else 0.94) + (k - 1) * (k - 1) * 0.7
        x, y = min(T - 2.5, max(2.5, x)), min(SH - 2.5, max(2.5, y))
        if k < 4:                    # a tumbling sliver of the shell
            tilt = at + np.pi / 2 + (k - 1) * (0.7 if i % 2 else -0.7)
            n = [0, 4.0, 3.0, 2.0][k]
            m = Image.new("L", (T, SH), 0)
            ImageDraw.Draw(m).polygon(
                [(x - n * np.cos(tilt), y + n * np.sin(tilt)), (x + n * np.cos(tilt), y - n * np.sin(tilt)),
                 (x + n * 0.6 * np.cos(at), y - n * 0.6 * np.sin(at))], fill=255, outline=255)
            stroke(np.asarray(m) > 127)
        if (k >= 2 and (i + k) % 2 == 0) or k == 4:
            _twinkle(a, int(x), int(y), 1 if k == 4 or i % 3 else 2)
    return Image.fromarray(a, "RGBA")


def shield():
    s = blank_sheet("shield", T)
    for f in range(A["ART_SHIELD_FRAMES"]):
        put(s, "shield", T, f, 0, shield_cell(f))
    return s


def bigbots():
    import se_actors
    s = blank_sheet("bigbots", T)
    for c in range(A["ART_COLOURS"]):
        for i, pose in enumerate(BIG_POSES):
            put(s, "bigbots", T, i, c, se_actors.big_image(c, pose))
    return s


# ---- effects

def puff(d, x, y, r):
    if r >= 1:
        d.ellipse([x - r, y - r, x + r, y + r], fill=WH, outline=BK)


def fx_cell(kind, f):
    o = Obj()
    d = o.d
    if kind == A["ART_FX_DUST"]:      # two little clouds kicked out sideways
        r = [2, 3, 3, 2, 2, 1][f]
        for s in (-1, 1):
            puff(d, 12 + s * (3 + f * 1.6), 20 - f // 2, r)
            if f in (1, 2, 3):
                puff(d, 12 + s * (1 + f * 1.1), 21 - f, r - 1)
        if f >= 4:
            d.point([(12 - 11, 17), (12 + 11, 17)], fill=BK)
    elif kind == A["ART_FX_PICKUP"]:  # sparkles bursting upwards
        r = 3 + f * 1.7
        for k in range(6):
            ang = k * np.pi / 3 - np.pi / 2
            x, y = 12 + r * np.cos(ang), 13 + r * np.sin(ang) - f * 0.6
            n = [3, 4, 3, 2, 2, 1][f] if k % 2 == 0 else [1, 2, 3, 2, 1, 1][f]
            d.line([x - n, y, x + n, y], fill=BK)
            d.line([x, y - n, x, y + n], fill=BK)
    elif kind == A["ART_FX_SMOKE"]:   # thinning rings drifting up
        for i, (x, y, r) in enumerate(((8, 16, 4), (16, 15, 5), (12, 9, 4))):
            rr = r + [0, 1, 1, 0, -1, -2][f] - (f >= 4) * (i == 0)
            puff(d, x + (i - 1) * f * 0.7, y - f * 1.3, rr)
    else:                             # chips of block flying out
        rnd = random.Random(5)
        for k in range(9):
            ang = k * 2 * np.pi / 9 + rnd.uniform(-0.3, 0.3)
            v = rnd.uniform(1.4, 2.4)
            x = 12 + np.cos(ang) * v * (f + 1)
            y = 12 + np.sin(ang) * v * (f + 1) * 0.7 + f * f * 0.45
            n = 3 if f < 2 else (2 if f < 4 else 1)
            if k % 2:
                n -= 1
            d.rectangle([x, y, x + n, y + max(1, n - 1)], fill=BK)
    return o.done()


def fx():
    s = blank_sheet("fx", T)
    for k in range(A["ART_FX_KINDS"]):
        for f in range(A["ART_FX_FRAMES"]):
            put(s, "fx", T, f, k, fx_cell(k, f))
    return s


# ---- icons

# The panel portraits and the trophy, pixel by pixel. Each row is the left half
# of a 24 pixel line, mirrored: "#" black, "o" white, "." nothing. A white rim
# is added round them. Faces first, no fuse: the four differ by head shape and
# by how the eyes are drawn.
PORTRAITS = [
    # Pip: round white head, ball antenna, black visor, white eyes
    ("............", "..........oo", ".........ooo", ".........ooo", "..........oo",
     "...........o", "...........o", "......######", "....##oooooo", "...#oooooooo",
     "..#ooooooooo", ".##oo#######", "#o#o########", "#o#o##ooo###", "#o#o##ooo###",
     "#o#o##ooo###", "#o#o########", ".##oo#######", "..#ooooooooo", "..#ooooooooo",
     "...#oooooooo", "....##oooooo", "......######", "............"),
    # Rusty: black square head, big ears, white visor, black eyes
    ("............", ".##.........", ".###........", ".####.......", ".#o###......",
     ".#oo###.....", ".#ooo###....", ".###########", ".###########", ".###########",
     ".###oooooooo", ".##ooooooooo", ".##ooo###ooo", ".##ooo###ooo", ".##ooo###ooo",
     ".##ooooooooo", ".###oooooooo", ".###########", ".###########", ".#####o#o#o#",
     ".###########", "..##########", "............", "............"),
    # Bolt: big white headphones round a white head, black visor, square eyes
    ("............", "......oooooo", "....oooooooo", "...ooo######", "..ooo##ooooo",
     "..oo##oooooo", "..oo#ooooooo", ".oooo#oooooo", ".oooo#oooooo", ".oooo#######",
     ".oooo#######", ".oooo#oo####", ".oooo#oo####", ".oooo#######", ".oooo#######",
     ".oooo#oooooo", ".oooo#oooooo", "..ooo#oooooo", "....#oooo###", ".....#oooooo",
     "......######", "............", "............", "............"),
    # Zig: tall striped cone with a brim, bare white face, tall black eyes
    ("...........o", "..........oo", "..........oo", "..........oo", ".........#oo",
     ".........###", "........#ooo", ".......#oooo", ".......#####", "......#ooooo",
     ".....#oooooo", "....#ooooooo", ".###########", "..#ooooooooo", "..#ooooooooo",
     "..#ooo##oooo", "..#ooo##oooo", "..#ooo##oooo", "..#ooooooooo", "..#ooooooo##",
     "...#oooooooo", "....########", "............", "............"),
]

TROPHY = (                            # a solid white cup, two handles, a base
    "............", "............", "....########", "....#ooooooo", ".####ooooooo",
    "#oo##ooooooo", "#o###ooooooo", "#o#.#ooooooo", "#oo##ooooooo", ".#oo#ooooooo",
    "..###ooooooo", ".....#oooooo", "......#ooooo", ".......##ooo", ".........#oo",
    ".........#oo", ".........#oo", ".......###oo", "......#ooooo", "......######",
    ".....#oooooo", ".....#######", "............", "............")


def pixels(rows):
    """A mirrored pixel drawing as an image with its white rim."""
    g = np.array([list(r + r[::-1]) for r in rows])
    a = np.zeros((T, T, 4), np.uint8)
    ink = g != "."
    a[dilate(dilate(ink))] = BK       # unseen on the black panel, an edge on white
    a[dilate(ink)] = WH
    a[g == "#"] = BK
    a[g == "o"] = WH
    return Image.fromarray(a, "RGBA")


def icons():
    s = blank_sheet("icons", T)
    for c in range(4):
        put(s, "icons", T, c, 0, pixels(PORTRAITS[c]))
    put(s, "icons", T, A["ART_ICON_TROPHY"], 0, pixels(TROPHY))

    def obj(i, draw):
        o = Obj()
        draw(o.d)
        put(s, "icons", T, i, 0, o.done())

    def bot(d):                       # a robot head: antenna, ears, two big eyes
        d.ellipse([9, 1, 14, 6], fill=BK)
        d.rectangle([11, 5, 12, 8], fill=BK)
        d.rectangle([1, 12, 3, 17], fill=BK)
        d.rectangle([20, 12, 22, 17], fill=BK)
        d.rounded_rectangle([4, 8, 19, 22], radius=3, fill=WH, outline=BK, width=2)
        d.rectangle([7, 12, 10, 15], fill=BK)
        d.rectangle([13, 12, 16, 15], fill=BK)
        d.point([(8, 13), (14, 13)], fill=WH)
        d.rectangle([8, 18, 15, 19], fill=BK)

    def tick(d):
        d.ellipse([1, 1, 22, 22], fill=BK)
        d.line([6, 12, 10, 16, 17, 7], fill=WH, width=3)

    def net(d):
        pts = [(5, 18), (18, 18), (12, 5)]
        d.line(pts + [pts[0]], fill=BK, width=2)
        for x, y in pts:
            d.rectangle([x - 4, y - 3, x + 4, y + 3], fill=WH, outline=BK, width=2)

    obj(A["ART_ICON_BOT"], bot)
    obj(A["ART_ICON_READY"], tick)
    obj(A["ART_ICON_NET"], net)
    return s


def sheets():
    import se_actors
    players = se_actors.players()
    return {"tiles": tiles(), "players": players, "bombs": bombs(), "flame": flames(),
            "powerups": powerups(), "icons": icons(), "fx": fx(), "shield": shield(),
            "bigbots": bigbots()}
