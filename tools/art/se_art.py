"""
The Mac SE tiles and objects: 24 px, one bit, drawn at final size.

Floors are nearly white with a few marks, so everything that matters is the
darkest thing near it. Walls have a top and a front face in heavy patterns;
breakable blocks are light objects with a black outline on the floor. Each
theme has its own marks and shapes.
"""
import os
import random
import re

import numpy as np
from PIL import Image, ImageDraw

import flame
from common import A, GFX, ROOT, blank_sheet, cell, dilate, put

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
        tufts = ([(4, 7), (16, 17)], [(17, 5)], [(14, 9)], [(6, 18)])[variant]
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
        elif variant == 3:            # a scratch
            d.line([9, 14, 13, 12], fill=K)
    else:                             # ice: glints and hairline cracks
        if variant == 0:
            d.line([4, 17, 8, 13], fill=K)
            d.line([6, 19, 7, 18], fill=K)
            dots(img, [(18, 5), (17, 6), (19, 6), (18, 7)])
        elif variant == 2:
            d.line([14, 9, 17, 6], fill=K)
            dots(img, [(6, 18)])
        elif variant == 3:
            dots(img, [(8, 7), (17, 16), (18, 15)])
        else:
            d.line([13, 3, 15, 8, 20, 10], fill=K)
            d.line([15, 8, 12, 12], fill=K)
            dots(img, [(5, 19), (6, 6)])
    return img


def shade(img, left=False, right=False):
    """The floor under a wall or block: a dotted shadow along the top, cut
    slantwise at a side where the next tile has none."""
    out = img.copy()

    def fn(x, y):
        if (left and x < 2 + y) or (right and T - 1 - x < 2 + y):
            return None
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
    elif theme == FACTORY:            # a pipe with two clamps over dark plates, brick below
        d.line([11, 0, 11, 15], fill=W)
        d.rectangle([0, 5, T - 1, 10], fill=W)
        d.line([0, 8, T - 1, 8], fill=K)
        for x in (4, 16):
            d.rectangle([x - 1, 3, x + 3, 12], fill=K)
            d.rectangle([x, 4, x + 2, 11], fill=W)
            d.line([x + 2, 5, x + 2, 11], fill=K)
        for y in (15, 19, 23):
            d.line([0, y, T - 1, y], fill=W)
        for x, y in ((5, 16), (17, 16), (11, 20), (23, 20)):
            d.line([x, y, x, y + 2], fill=W)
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


def border_b(theme, stir=0):
    """The second wall; stir 1 to 3 as it moves (artdefs.h, ART_LIFE_*)."""
    img = border(theme)
    d = ImageDraw.Draw(img)
    if theme == GARDEN:               # a flower in the hedge
        d.rectangle([6, 3, 17, 12], fill=K)
        lean = (0, 2, 0, -2)[stir]
        for x, y in ((11, 4), (8, 7), (14, 7), (11, 10)):
            x, y = x + (lean if y < 10 else 0), y - (stir == 2)
            d.rectangle([x - 1 + (x - lean < 11) * 1, y, x + 1, y + 1], fill=W)
        d.rectangle([11 + lean, 7, 12 + lean, 8], fill=W)
    elif theme == FACTORY:            # a valve wheel
        d.rectangle([4, 1, 18, 13], fill=K)
        d.ellipse([6, 2, 16, 12], outline=W, width=1)
        for x, y in (((4, 0), (0, 4)), ((4, 2), (-2, 4)), ((3, 3), (-3, 3)), ((2, 4), (-4, 2)))[stir]:
            d.line([11 - x, 7 - y, 11 + x, 7 + y], fill=W)
        for x, y, r, b in ((), ((20, 2, 21, 3),), ((20, 0, 21, 0), (19, 1, 22, 2)), ((21, 0, 23, 1), (17, 0, 18, 0)))[stir]:
            d.rectangle([x, y, r, b], fill=W)         # steam
    else:                             # crystals
        d.rectangle([4, 1, 19, 15], fill=K)
        for x, y, h in ((7, 6, 8), (12, 2, 12), (16, 7, 7)):
            d.polygon([(x - 2, y + 3), (x, y), (x + 2, y + 3), (x + 1, y + h), (x - 1, y + h)], fill=W)
            d.line([x, y + 3, x, y + h - 1], fill=K)
        if stir:                      # a glint goes from tip to tip
            x, y = ((7, 6), (12, 3), (16, 7))[stir - 1]
            d.rectangle([x - 3, y - 3, x + 3, y + 3], fill=K)
            d.line([x - 3, y, x + 3, y], fill=W)
            d.line([x, y - 3, x, y + 3], fill=W)
    return img


def life():
    """The second wall as it stirs, less what is the same as in the tile."""
    s = blank_sheet("life", T)
    for th in range(A["ART_THEMES"]):
        still = np.asarray(border_b(th).convert("RGBA")).astype(int)
        for f in range(A["ART_LIFE_FRAMES"]):
            a = np.asarray(border_b(th, f + 1).convert("RGBA")).copy()
            a[..., 3] = np.where((a.astype(int) != still).any(axis=2), 255, 0)
            put(s, "life", T, f, th, Image.fromarray(a, "RGBA"))
    return s


# The walls down the sides and round the corners (artdefs.h, ART_TILE_SIDE_L
# and on), drawn for the left; the right is their mirror. What is the wall's
# front at the top lies here along the inner edge, right of x = 15, and in a
# corner the two meet in a mitre.

def leaf(img, x, y):
    dots(img, [(x, y), (x + 1, y - 1), (x + 2, y - 1), (x + 3, y)], W)


def side(theme):
    img, d = new(K)
    if theme == GARDEN:
        for n, y in enumerate((2, 8, 14, 20)):
            for x in (-3, 3, 9) if n % 2 else (0, 6):
                leaf(img, x, y)
        d.line([15, 0, 15, T - 1], fill=W)
        for y in range(0, T, 6):              # leaves over the edge, and the foot in and out
            d.polygon([(14, y + 1), (17, y + 3), (14, y + 4)], fill=K)
            d.line([22, y + 4, 22, y + 5], fill=W)
        d.line([23, 0, 23, T - 1], fill=W)
        dots(img, [(19, 2), (18, 9), (20, 13), (18, 19), (20, 21)], W)
    elif theme == FACTORY:                    # the top's picture, turned
        return border(FACTORY).transpose(Image.ROTATE_90)
    else:
        for x in (0, 8):
            d.line([x, 0, x, T - 1], fill=W)
        d.line([1, 12, 7, 12], fill=W)
        for y in (4, 20):
            d.line([9, y, 15, y], fill=W)
        d.line([3, 17, 6, 20], fill=W)
        d.line([11, 9, 13, 11, 12, 14], fill=W)
        d.rectangle([16, 0, 17, T - 1], fill=W)
        for y, r in ((3, 3), (10, 2), (15, 2), (20, 3)):      # snow against the foot
            d.ellipse([23 - r, y - r, 23 + r, y + r], fill=W)
        d.line([23, 0, 23, T - 1], fill=W)
    return img


def corner(theme, top):
    """The corner at the left, at the top or at the bottom."""
    img = border(theme)
    d = ImageDraw.Draw(img)
    if theme == GARDEN:
        if top:
            beside = side(theme)
            img.paste(beside.crop((0, 15, 16, T)), (0, 15))
            img.paste(beside.crop((16, 21, T, T)), (16, 21))
            d.line([15, 16, T - 1, 16], fill=W)
            d.line([15, 16, 15, T - 1], fill=W)
        return img
    if theme == FACTORY:
        d.rectangle([0, 0, T - 1, 14], fill=K)
        if top:                               # the bricks go round, in a mitre
            d.rectangle([0, 15, T - 1, T - 1], fill=K)
            for n in (15, 19, 23):
                d.line([n, n, T - 1, n], fill=W)
                d.line([n, n, n, T - 1], fill=W)
            dots(img, [(20, 16), (20, 17), (20, 18), (16, 21), (17, 21), (18, 21)], W)
        # the pipe's bend, and a clamp on each side of it
        q = (5, 5, 27, 27) if top else (5, -12, 27, 10)
        turn = (180, 270) if top else (90, 180)
        for grow, colour in ((0, W), (3, K), (4, W)):
            box = [q[0] + grow, q[1] + grow, q[2] - grow, q[3] - grow]
            d.pieslice(box, *turn, fill=colour)
        d.pieslice([q[0] + 6, q[1] + 6, q[2] - 6, q[3] - 6], *turn, fill=K)
        d.rectangle([16, 5, T - 1, 10], fill=W)
        d.line([16, 8, T - 1, 8], fill=K)
        d.rectangle([19, 3, 23, 12], fill=K)
        d.rectangle([20, 4, 22, 11], fill=W)
        if not top:
            d.rectangle([5, 0, 10, 2], fill=W)
            d.line([8, 0, 8, 2], fill=K)
        else:
            d.rectangle([5, 16, 10, T - 1], fill=W)
            d.line([8, 16, 8, T - 1], fill=K)
            d.rectangle([3, 19, 12, 23], fill=K)
            d.rectangle([4, 20, 11, 22], fill=W)
        return img
    d.line([0, 0, 0, T - 1 if top else 15], fill=W)
    if not top:
        d.rectangle([1, 1, 15, 7], fill=K)
        d.line([8, 0, 8, 8], fill=W)
        d.line([1, 0, 7, 0], fill=K)
        d.line([9, 0, 15, 0], fill=K)
        return img
    d.rectangle([1, 1, 15, T - 1], fill=K)
    d.rectangle([0, 9, 7, 9], fill=K)
    d.line([8, 8, T - 1, 8], fill=W)
    d.line([8, 8, 8, T - 1], fill=W)
    d.line([0, 0, 0, T - 1], fill=W)
    d.line([3, 3, 7, 7], fill=W)
    d.line([9, 19, 15, 19], fill=W)
    d.line([1, 14, 7, 14], fill=W)
    d.rectangle([16, 9, 18, 15], fill=K)      # what the crack there leaves
    d.rectangle([16, 16, T - 1, T - 1], fill=K)
    d.rectangle([16, 16, T - 1, 17], fill=W)
    d.rectangle([16, 16, 17, T - 1], fill=W)
    d.polygon([(19, 18), (21, 18), (20, 21)], fill=W)
    d.ellipse([21, 21, 26, 26], fill=W)
    return img


def second(img, theme, x, y):
    """What the second of a kind has at x, y: nothing that stirs."""
    img = img.copy()
    d = ImageDraw.Draw(img)
    if theme == GARDEN:                       # young shoots
        d.rectangle([x - 5, y - 5, x + 5, y + 5], fill=K)
        for dx, dy in ((0, -4), (0, 2), (-4, -1), (4, -1)):
            d.line([x + dx, y + dy, x + dx, y + dy + 2], fill=W)
            d.line([x + dx - 1, y + dy + 1, x + dx + 1, y + dy + 1], fill=W)
    elif theme == FACTORY:                    # a gauge
        d.ellipse([x - 7, y - 7, x + 7, y + 7], fill=K)
        d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=W)
        d.line([x, y, x + 2, y - 3], fill=K)
        dots(img, [(x - 3, y), (x - 2, y - 3), (x + 3, y)])
    else:                                     # two splinters of ice
        d.rectangle([x - 6, y - 6, x + 6, y + 5], fill=K)
        for dx, dy, h in ((-2, -5, 9), (3, -2, 6)):
            d.polygon([(x + dx - 2, y + dy + 3), (x + dx, y + dy), (x + dx + 2, y + dy + 3),
                       (x + dx + 1, y + dy + h), (x + dx - 1, y + dy + h)], fill=W)
            d.line([x + dx, y + dy + 3, x + dx, y + dy + h - 1], fill=K)
    return img


def ring(theme):
    """The cells of the outer wall but for the top's: {column: picture}."""
    a, b = side(theme), second(side(theme), theme, 7, 11)
    cells = {"SIDE_L": a, "SIDE_L_B": b, "CORNER_TL": corner(theme, True), "CORNER_BL": corner(theme, False)}
    for name in list(cells):
        cells[name.replace("_L", "_R") if name.startswith("SIDE") else name[:-1] + "R"] = cells[name].transpose(Image.FLIP_LEFT_RIGHT)
    cells["BOTTOM"] = border(theme)
    cells["BOTTOM_B"] = second(border(theme), theme, 11, 8)
    return {A["ART_TILE_" + name]: img for name, img in cells.items()}


# What stands and what breaks must be told apart at a glance, on every map:
# what stands is a dark square, what breaks is light all over, slatted or
# round, in thin lines. Solid black round white is for the robots alone. So
# there is one pillar and two blocks a map here; colour has two and three.

def pillar(theme):
    """Half grey with a dark foot: only robots and bombs are big and black."""
    img, d = new()
    d.rectangle([1, 1, 22, 23], fill=K)
    pattern(img, (2, 2, 21, 17), lambda x, y: W if (x + y) % 2 else None)
    d.line([2, 2, 21, 2], fill=W)               # the light's edge
    d.line([2, 2, 2, 17], fill=W)
    if theme == GARDEN:               # a stone
        pattern(img, (3, 20, 21, 21), lambda x, y: W if x % 5 == 1 and y == 20 else None)
        dots(img, [(1, 1), (22, 1)], W)
    elif theme == FACTORY:            # a steel plate with bolts, its foot in hazard stripes
        for x, y in ((4, 4), (17, 4), (4, 13), (17, 13)):
            d.rectangle([x - 1, y - 1, x + 2, y + 2], fill=W)
            d.rectangle([x, y, x + 1, y + 1], fill=K)
        pattern(img, (2, 19, 22, 22), lambda x, y: W if (x + y) % 8 < 3 else None)
    else:                             # a rock under snow
        dots(img, [(1, 1), (22, 1)], W)
        d.polygon([(3, 3), (20, 3), (20, 7), (17, 9), (14, 7), (10, 9), (7, 7), (3, 9)], fill=W)
        d.line([3, 9, 7, 7, 10, 9, 14, 7, 17, 9, 20, 7], fill=K)
        d.line([6, 19, 7, 21], fill=W)
        d.line([14, 21, 16, 19], fill=W)
    return img


# ------------------------------------------------------------------ blocks

def block_art(theme):
    """The breakable block as (image, mask) so it can also be broken up."""
    img, d = new()
    m = Image.new("L", (T, T), 0)
    dm = ImageDraw.Draw(m)
    if theme == GARDEN:               # a crate of boards
        dm.rectangle([1, 1, 22, 22], fill=255)
        d.rectangle([1, 1, 22, 22], fill=W, outline=K)
        for y in range(5, 21, 4):
            d.line([2, y, 21, y], fill=K)
        for x in (4, 16):
            d.rectangle([x, 2, x + 3, 21], fill=W)
            d.line([x, 2, x, 21], fill=K)
            d.line([x + 3, 2, x + 3, 21], fill=K)
    elif theme == FACTORY:            # a drum with ribs
        dm.rectangle([3, 3, 20, 20], fill=255)
        dm.ellipse([3, 0, 20, 7], fill=255)
        dm.ellipse([3, 15, 20, 22], fill=255)
        for y in (15, 11, 7, 3, 0):
            d.ellipse([3, y, 20, y + 7], fill=W, outline=K)
        d.line([3, 3, 3, 18], fill=K)
        d.line([20, 3, 20, 18], fill=K)
        d.line([7, 3, 9, 3], fill=K)
    else:                             # ice cube
        dm.rounded_rectangle([1, 1, 22, 22], 5, fill=255)
        d.rounded_rectangle([1, 1, 22, 22], 5, fill=W, outline=K)
        d.rounded_rectangle([4, 4, 19, 16], 3, outline=K)
        d.line([7, 13, 13, 7], fill=K)
        d.line([10, 14, 16, 8], fill=K)
        for y in (18, 20):
            for x in range(4 + y % 4, 20, 3):
                img.putpixel((x, y), K)
    return img, m


def block_b(theme):
    """Another to break, as light as the first."""
    img, d = new()
    m = Image.new("L", (T, T), 0)
    dm = ImageDraw.Draw(m)
    if theme == GARDEN:               # upright boards under two battens
        dm.rectangle([1, 1, 22, 22], fill=255)
        d.rectangle([1, 1, 22, 22], fill=W, outline=K)
        for x in range(5, 21, 4):
            d.line([x, 2, x, 21], fill=K)
        for y in (4, 16):
            d.rectangle([2, y, 21, y + 3], fill=W)
            d.line([2, y, 21, y], fill=K)
            d.line([2, y + 3, 21, y + 3], fill=K)
    elif theme == FACTORY:            # a drum lying on its side
        dm.rounded_rectangle([1, 3, 22, 20], 6, fill=255)
        d.rounded_rectangle([1, 3, 22, 20], 6, fill=W, outline=K)
        for x in range(10, 21, 4):
            d.line([x, 4, x, 19], fill=K)
        d.ellipse([1, 3, 7, 20], fill=W, outline=K)
        d.line([4, 9, 4, 11], fill=K)
    else:                             # ice with bubbles in it
        dm.rounded_rectangle([1, 1, 22, 22], 5, fill=255)
        d.rounded_rectangle([1, 1, 22, 22], 5, fill=W, outline=K)
        for x, y, q in ((5, 12, 5), (13, 5, 4), (14, 13, 3), (7, 5, 3), (11, 10, 2), (17, 10, 2), (11, 18, 2)):
            d.ellipse([x, y, x + q, y + q], outline=K)
    return img, m


def block(theme, art=block_art):
    img = floor(theme, 0)
    b, m = art(theme)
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
    spread = [0, 1.0, 2.2, 3.4, 4.2, 4.6][f]
    scale = [1, 0.80, 0.62, 0.46, 0.30, 0.16][f]
    for n, (poly, (dx, dy)) in enumerate(SHARDS):
        if f >= 4:                     # thrown clear: only the dust is left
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
        ys, xs = np.nonzero(mm)
        if len(xs):                   # a piece stops at the edge, it is never cut
            ox = int(np.clip(ox, min(0, 1 - xs.min()), max(0, T - 2 - xs.max())))
            oy = int(np.clip(oy, min(0, 1 - ys.min()), max(0, T - 2 - ys.max())))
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
    # (the sheet may still be narrower than this one: the mark's column stays)
    drawn = Image.open(os.path.join(GFX, "se", "tiles.png")).convert("RGBA")

    def solid(img):
        return img.convert("RGBA")

    for th in range(A["ART_THEMES"]):
        a = floor(th, 0)
        cells = {A["ART_TILE_FLOOR_A"]: solid(a), A["ART_TILE_FLOOR_B"]: solid(floor(th, 1)),
                 A["ART_TILE_FLOOR_C"]: solid(floor(th, 2)), A["ART_TILE_FLOOR_D"]: solid(floor(th, 3)),
                 A["ART_TILE_FLOOR_SHADE"]: solid(shade(a)), A["ART_TILE_BORDER"]: solid(border(th)),
                 A["ART_TILE_PILLAR"]: solid(pillar(th)), A["ART_TILE_BLOCK"]: solid(block(th)),
                 A["ART_TILE_SHADE_L"]: solid(shade(a, left=True)), A["ART_TILE_SHADE_R"]: solid(shade(a, right=True)),
                 A["ART_TILE_SHADE_LR"]: solid(shade(a, True, True)), A["ART_TILE_BORDER_B"]: solid(border_b(th)),
                 A["ART_TILE_PILLAR_B"]: solid(pillar(th)), A["ART_TILE_BLOCK_B"]: solid(block(th, block_b)),
                 A["ART_TILE_BLOCK_C"]: solid(block(th))}
        cells.update((col, solid(img)) for col, img in ring(th).items())
        for f in range(A["ART_CRUMBLE_FRAMES"]):
            cells[A["ART_TILE_CRUMBLE"] + f] = crumble(th, f)
        for col, im in cells.items():
            put(s, "tiles", T, col, th, im)
        # the falling mark is drawn by hand, in the picture itself
        falling = A["ART_TILE_FALLING"]
        put(s, "tiles", T, falling, th, cell(drawn, "tiles", T, falling, th))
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
    d.line([cx + 3, y0 - 2, cx + 4, max(3, y0 - 4), cx + 6, max(4, y0 - 2)], fill=BK, width=2)
    sx, sy = cx + 6, max(6, y0 - 1)
    if not hot:
        spark(d, sx + [0, 0, -1, -1, 0, 0][f], sy + [0, -1, 0, 1, 0, -1][f], [5, 4, 5, 4, 5, 4][f], f)
    else:
        spark(d, sx - 1, sy + 1, 5, f)
        spark(d, sx - 1, sy + 1, 4, f + 1)
        for x, y in ((2, 4), (4, 6), (2, 9)) if invert else ((20, 15), (21, 19), (1, 14), (2, 5)):
            d.line([x, y, x + 1, y - 1], fill=BK)
    return o.done()


# ---- marks: over a bomb, and on the floor

def mark_rivets(o, colour):
    """A stud for each place of the owner's colour, under the strap and well
    inside the ball: any lower and they cut its round bottom flat. On the one
    white-hot frame their black bed shows."""
    n = colour + 1
    x = 11 - (3 * n - 1) // 2
    o.d.rectangle([x - 1, 17, x + 3 * n - 1, 20], fill=BK)
    for i in range(n):
        o.d.rectangle([x + 3 * i, 18, x + 1 + 3 * i, 19], fill=WH)


def mark_plate(o, colour):
    """The same studs on a plate of their own, below the spark."""
    n = colour + 1
    x = (T - 4 * n) // 2
    o.d.rectangle([x - 1, 19, x + 4 * n, 23], fill=BK)
    for i in range(n):
        o.d.rectangle([x + 1 + 4 * i, 20, x + 2 + 4 * i, 22], fill=WH)


def mark_band(o, y):
    """A white strap round the black bomb."""
    o.d.rectangle([5, y - 1, 17, y + 2], fill=BK)
    o.d.rectangle([5, y, 17, y + 1], fill=WH)


def mark_arrow(o):
    """What pierces: an arrow's head out on either side, for the fire goes both
    ways; a white line keeps the ball a ball."""
    for x, way in ((0, 1), (T - 1, -1)):
        o.d.line([x + 4 * way, 8, x + 4 * way, 18], fill=WH)
        for k in range(4):
            o.d.line([x + k * way, 11 - k, x + k * way, 15 + k], fill=WH)
            o.d.line([x + k * way, 13 - k, x + k * way, 13 + k], fill=BK)


def mark_scorch(o):
    for a, b in (((6, 6), (17, 17)), ((17, 6), (6, 17))):
        o.d.line([a, b], fill=BK, width=3)


def mark_puff(o):
    for x, y, r in ((4, 18, 4), (19, 19, 4), (12, 21, 2)):
        o.d.ellipse([x - r, y - r, x + r, min(23, y + r)], fill=WH, outline=BK)


def mark_out(o, colour):
    """The spark of one who is out, with a face; the studs tell whose it is."""
    for a, b in (((11, 0), (11, 16)), ((3, 8), (20, 8)), ((5, 2), (18, 15)), ((18, 2), (5, 15))):
        o.d.line([a, b], fill=BK, width=2)
    o.d.ellipse([5, 2, 18, 15], fill=WH, outline=BK, width=2)
    o.d.rectangle([8, 6, 9, 10], fill=BK)
    o.d.rectangle([14, 6, 15, 10], fill=BK)
    mark_plate(o, colour)


def mark_coming(o):
    """The corners of the crate that will stand here."""
    for x, dx in ((2, 1), (21, -1)):
        for y, dy in ((2, 1), (21, -1)):
            o.d.line([x, y, x + 6 * dx, y], fill=BK, width=2)
            o.d.line([x, y, x, y + 6 * dy], fill=BK, width=2)
    for a in (11, 12):
        dots(o.img, [(a, 2), (a, 21), (2, a), (21, a)], BK)


def mark(look, colour):
    o, sizes = Obj(), A["ART_MARK_SIZES"]
    if look >= 2 * sizes:
        draw = (mark_scorch, mark_puff, lambda q: mark_out(q, colour), mark_coming)[look - 2 * sizes]
        draw(o)
        return o.done()
    for y in ((), (12,), (10, 15))[look % sizes]:
        mark_band(o, y)
    if look >= sizes:
        mark_arrow(o)
    mark_rivets(o, colour)
    return o.done(False)


def marks():
    s = blank_sheet("marks", T)
    for c in range(A["ART_COLOURS"]):
        for look in range(2 * A["ART_MARK_SIZES"] + 4):
            put(s, "marks", T, look, c, mark(look, c))
    return s


# ---- the menus' pieces, off: the bare shape, no greys

def edge_of(ink):
    """The outline of everything that is not reached from outside."""
    h, w = ink.shape
    out = np.zeros((h + 2, w + 2), bool)
    out[0, 0] = True
    free = np.pad(~ink, 1, constant_values=True)
    while True:
        more = dilate(out) & free
        if (more == out).all():
            break
        out = more
    body = ~out
    return (body & dilate(out))[1:-1, 1:-1]


def off_signs():
    path = os.path.join(GFX, "se", "ui-sign.png")
    a = np.asarray(Image.open(path).convert("RGBA")).copy()
    w = a.shape[1] // 2
    for y in range(0, a.shape[0], w):
        a[y:y + w, w:] = np.where(edge_of(a[y:y + w, :w, 3] > 127)[..., None], BK, (0, 0, 0, 0))
    Image.fromarray(a.astype(np.uint8), "RGBA").save(path, optimize=True)


def off_maps():
    """White, with the walls alone as small black blocks in a thin frame."""
    with open(os.path.join(ROOT, "src", "tilemap.c")) as f:
        rows = re.findall(r'^ {8}"([#S.+]{15})"', f.read(), re.M)
    path = os.path.join(GFX, "se", "ui-map.png")
    a = np.asarray(Image.open(path).convert("RGBA")).copy()
    h, w = a.shape[0] // 3, a.shape[1] // 2
    for theme in range(3):
        cell = np.ones((h, w), bool)
        cell[1:-1, 1:-1] = False
        for y in range(1, 12):
            for x in range(1, 14):
                if rows[theme * 13 + y][x] == "#":
                    cell[y * 3:y * 3 + 2, x * 3:x * 3 + 2] = True
        a[theme * h:(theme + 1) * h, w:] = np.where(cell[..., None], BK, WH)
    Image.fromarray(a.astype(np.uint8), "RGBA").save(path, optimize=True)


def empty_cup():
    """The cards' trophies: one still to be won, every other dot of its outline,
    and below it the won one, black with a shine. (The game's icon, white in a
    black line, is for the panel, which is black.)"""
    ink = np.array([list(q + q[::-1]) for q in TROPHY]) != "."
    yy, xx = np.mgrid[0:T, 0:T]
    line = edge_of(ink) & ((xx + yy) % 2 == 0) & (xx < T // 2)
    line |= line[:, ::-1]                   # the same on both sides
    won = ink.copy()
    for y, x0, x1 in ((4, 6, 7), (5, 6, 7), (6, 6, 7), (7, 6, 7), (8, 6, 7), (9, 6, 7), (10, 7, 8), (11, 8, 8), (12, 9, 9), (18, 7, 9)):
        won[y, x0:x1 + 1] = False               # the light on it
    a = np.where(np.vstack([line, won])[..., None], BK, (0, 0, 0, 0)).astype(np.uint8)
    Image.fromarray(a, "RGBA").save(os.path.join(GFX, "se", "ui-cup.png"), optimize=True)


def gifts():
    """The six pick-ups at rest, for the help page: on white, as on the field,
    for the page is black."""
    s = Image.new("RGBA", (T * A["ART_POWER_TYPES"], T), (0, 0, 0, 0))
    d = ImageDraw.Draw(s)
    for k in range(A["ART_POWER_TYPES"]):
        d.rounded_rectangle([k * T, 0, k * T + T - 1, T - 1], 4, fill=WH)
        sign = power(k, 0, False).crop((0, 2, T, T - 1))           # without its shadow
        s.alpha_composite(sign, (k * T, 1))
    s.save(os.path.join(GFX, "se", "ui-gift.png"), optimize=True)


def tags():
    """The plates that lie over the field, black for white words, with a white
    edge towards what is dark: for a tip with a line inside and its corners
    bolted, for the name over a robot's head round and plain."""
    s = Image.new("RGBA", (24, 36), WH)
    d = ImageDraw.Draw(s)
    d.rectangle([1, 1, 22, 16], fill=BK)
    d.rectangle([2, 2, 21, 15], outline=WH)
    for x in (2, 19):
        for y in (2, 13):
            d.rectangle([x, y, x + 2, y + 2], fill=BK)
            d.point((x + 1, y + 1), fill=WH)
    d.rounded_rectangle([1, 19, 22, 34], 4, fill=BK)
    s.save(os.path.join(GFX, "se", "ui-tag.png"), optimize=True)


def bombs():
    s = blank_sheet("bombs", T)
    for f in range(A["ART_BOMB_FRAMES"]):
        put(s, "bombs", T, f, 0, bomb(f))
    return s


# ---- flame: hard shapes, white hot inside a ragged black edge

def _zig(u):
    """A 6 px tall triangle wave, three teeth to a tile, so arms join."""
    k = (u % 8) / 8.0
    return 3.0 * (1.0 - np.abs(k * 4 - 2))


def flame_cell(piece, f):
    """A black blast with a white bolt down its middle. Nothing else on the
    board is mostly black with a zigzag in it, so no part of a deadly tile can
    be taken for floor. f is the burst or the fire: all the SE draws."""
    x, y = flame.grid(T)
    d = flame.depth(piece, x, y, A["ART_FLAME_BURN"])
    yy, xx = np.mgrid[0:T, 0:T]
    burst = f < A["ART_FLAME_BURN"]
    across = piece in (A["ART_FLAME_H"], A["ART_FLAME_END_L"], A["ART_FLAME_END_R"])
    # teeth round the outline: two pixels in, two out
    inside = d > 0.02 + 0.12 * (((xx + yy + (2 if burst else 0)) // 2) % 2)
    mid = (T - 1) / 2.0
    h = (np.abs(yy - mid - _zig(xx)) <= 2.0) & (d > 0.30)
    v = (np.abs(xx - mid - _zig(yy)) <= 2.0) & (d > 0.30)
    if piece == A["ART_FLAME_CENTRE"]:
        r = np.hypot(xx - mid, yy - mid)
        ang = np.arctan2(yy - mid, xx - mid)
        star = r <= 6.0 + 3.5 * np.cos(ang * 8)
        bolt = (h | v | star) & ~(r <= 2.5)
    else:
        bolt = h if across or piece == A["ART_FLAME_END_L"] else v
    if burst:
        # fatter and whiter for its moment, still edged and cored with black
        core = bolt
        bolt = (dilate(dilate(core)) & (d > 0.25)) & ~core
    out = np.zeros((T, T, 4), np.uint8)
    out[inside] = BK
    out[inside & bolt] = WH
    halo = dilate(out[..., 3] > 0) & ~(out[..., 3] > 0)
    # no halo on the cell edge, or neighbouring pieces would show a seam
    halo[0, :] = halo[-1, :] = halo[:, 0] = halo[:, -1] = False
    out[halo] = WH
    return Image.fromarray(out, "RGBA")


def flames():
    s = blank_sheet("flame", T)
    for row in range(A["ART_SE_FLAME_ROWS"]):
        for p in range(A["ART_FLAME_PIECES"]):
            put(s, "flame", T, p, row, flame_cell(p, row + A["ART_SE_FLAME_FIRST"]))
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
    elif kind == A["ART_POWER_BOMB"]:      # one bomb more: a small one and a fat plus
        body = _ellipse_mask([1, y + 6, 14, y + 19]) | _bits(["####", "####"], 6, y + 4)
        black = body.copy()
        white = _bits([".###", "##..", "#...", "#..."], 4, y + 9)
        plus = _bits(["...###...", "...###...", "...###...", "#########", "#########", "#########",
                      "...###...", "...###...", "...###..."], 13, y)
        body = (body & ~dilate(dilate(plus))) | plus
        black = body.copy()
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
    elif kind == A["ART_POWER_KICK"]:      # a boot, sole apart, swinging
        dx = (0, 0, 1, 2, 1, 0)[f]
        body = _poly_mask([(6, 1), (13, 1), (13, 9), (18, 10), (21, 13), (21, 19), (6, 19)], dx - 1, y)
        black = _poly_mask([(8, 6), (11, 6), (11, 11), (17, 12), (19, 14), (8, 14)], dx - 1, y)
        for j, row in enumerate((5, 10, 15)):
            line = np.zeros((T, T), bool)
            line[y + row, 0:2 + (f + j) % 3] = True
            line &= ~body
            body |= line
            black |= line
    else:                                  # pierce: a fat arrow through a broken bar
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
    return body, black, white


def power(kind, f, twinkle=True):
    y = [2, 1, 0, 0, 1, 2][f]
    body, black, white = emblem(kind, f, y)
    inner = _erode(body)
    a = np.zeros((T, T, 4), np.uint8)
    a[body] = BK
    a[_erode(inner)] = WH
    a[black & inner] = BK
    a[white & inner] = WH
    if kind in (A["ART_POWER_SPEED"], A["ART_POWER_BOMB"]):
        a[black & ~white] = BK
        a[white] = WH
    ink = a[..., 3] > 0
    halo = dilate(ink) & ~ink
    a[halo] = WH
    # a twinkle beside it: what every pickup has and no danger does
    for k, (sx, sy) in enumerate(((2, 3), (21, 2), (21, 17))):
        r = (0, 1, 2, 1, 0, 0)[(f + 2 * k) % 6]
        if twinkle and r and not ink[sy - 2:sy + 3, max(0, sx - 2):sx + 3].any():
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


# ---- the shield: a bubble round the bomber, then it shatters.
# A closed ring is as narrow as a bomber and merges with its outline, hands and
# feet, so only its upper part is drawn, a dome over the head; a gleam runs
# round. Every row costs time in the fullest frames: from the top one to the
# lowest, empty or not (notes/performance.md).

SH = 36
RIM = (12.0, 18.4, 11.6, 17.4)      # centre and radii


def arcs():
    """The black pixels of the dome."""
    ring, at = _ring(1.0, 1.3)
    return ring & (np.sin(at) > 0.25)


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
        black = arcs()
        stroke(black, True)
        at = np.angle(np.exp(1j * (_ring()[1] - (0.5 - frame) * np.pi / 3)))
        a[black & (np.abs(at) < 0.24)] = WH
        return Image.fromarray(a, "RGBA")
    if frame == A["ART_SHIELD_BREAK"]:   # the dome flares and bursts
        stroke(dilate(arcs()), True)
        for x, y in ((4, 6), (19, 30)):
            _twinkle(a, x, y, 3)
        return Image.fromarray(a, "RGBA")
    k = frame - A["ART_SHIELD_BREAK"]
    grow = [1.0, 1.04, 1.07, 1.09, 1.10][k]
    for i in range(8):
        at = i * np.pi / 4 + 0.35 + (i % 3 - 1) * 0.12
        x = cx + rx * grow * np.cos(at) * (1.0 if i % 2 else 0.94)
        y = cy - ry * grow * np.sin(at) * (1.0 if i % 2 else 0.94) + (k - 1) * (k - 1) * 0.7
        x, y = min(T - 3.5, max(3.5, x)), min(SH - 3.5, max(3.5, y))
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
        for col in range(A["ART_BIG_COLS"]):
            put(s, "bigbots", T, col, c, se_actors.podium_image(c, col))
    return s


# ---- effects

def puff(d, x, y, r):
    if r >= 1:
        d.ellipse([x - r, y - r, x + r, y + r], fill=WH, outline=BK)


def fx_cell(kind, f, theme=0):
    """A sparkle, or what the map's block breaks into: splinters of crate,
    rivets and bent plate off a drum, shards of ice."""
    o = Obj()
    d = o.d
    if kind == A["ART_FX_PICKUP"]:    # sparkles bursting upwards
        r = 3 + f * 1.7
        for k in range(6):
            ang = k * np.pi / 3 - np.pi / 2
            x, y = 12 + r * np.cos(ang), 13 + r * np.sin(ang) - f * 0.6
            n = [3, 4, 3, 2, 2, 1][f] if k % 2 == 0 else [1, 2, 3, 2, 1, 1][f]
            d.line([x - n, y, x + n, y], fill=BK)
            d.line([x, y - n, x, y + n], fill=BK)
        return o.done()
    rnd = random.Random(5)
    for k in range(9 if theme == 0 else 7):
        ang = k * 2 * np.pi / (9 if theme == 0 else 7) + rnd.uniform(-0.3, 0.3)
        v = rnd.uniform(1.4, 2.4)
        x = 12 + np.cos(ang) * v * (f + 1)
        y = 12 + np.sin(ang) * v * (f + 1) * 0.7 + f * f * 0.45
        n = 3 if f < 2 else (2 if f < 4 else 1)
        if theme == 0:
            if k % 2:
                n -= 1
            d.rectangle([x, y, x + n, y + max(1, n - 1)], fill=BK)
        elif theme == 1:              # hollow rivets and washers
            if n > 1 and k % 2 == 0:
                d.ellipse([x - 2, y - 2, x + 2, y + 2], outline=BK, fill=WH)
            else:
                d.line([x, y, x + n, y - n], fill=BK, width=2 if n > 1 else 1)
        else:                         # white shards with a black edge
            m = n if k % 2 == 0 else max(1, n - 1)
            d.polygon([(x, y - m - 1), (x + m, y), (x, y + m + 1), (x - m, y)],
                      fill=WH, outline=BK)
    return o.done()


def fx():
    s = blank_sheet("fx", T)
    for f in range(A["ART_FX_FRAMES"]):
        put(s, "fx", T, f, 0, fx_cell(A["ART_FX_PICKUP"], f))
        for theme in range(A["ART_THEMES"]):
            put(s, "fx", T, f, A["ART_SE_FX_ROW_CHIPS"] + theme,
                fx_cell(A["ART_FX_CHIPS"], f, theme))
    return s


# ---- icons

# The panel portraits and the trophy, pixel by pixel. Each row is the left half
# of a 24 pixel line, mirrored: "#" black, "o" white, "." nothing. A white rim
# is added round them. Faces first, no fuse: the four differ by head shape and
# by how the eyes are drawn. On the chin, on Zig's hat, the studs of its bombs.
PORTRAITS = [
    # Pip: round white head, ball antenna, black visor, white eyes
    ("............", "..........oo", ".........ooo", ".........ooo", "..........oo",
     "...........o", "...........o", "......######", "....##oooooo", "...#oooooooo",
     "..#ooooooooo", ".##oo#######", "#o#o########", "#o#o##ooo###", "#o#o##ooo###",
     "#o#o##ooo###", "#o#o########", ".##oo#######", "..#ooooooooo", "..#ooooooooo",
     "...#ooooo##o", "....##ooo##o", "......######", "............"),
    # Rusty: black square head, big ears, white visor, black eyes
    ("............", ".##.........", ".###........", ".####.......", ".#o###......",
     ".#oo###.....", ".#ooo###....", ".###########", ".###########", ".###########",
     ".###oooooooo", ".##ooooooooo", ".##ooo###ooo", ".##ooo###ooo", ".##ooo###ooo",
     ".##ooooooooo", ".###oooooooo", ".###########", ".#######oo##", ".#######oo##",
     ".###########", "..##########", "............", "............"),
    # Bolt: big black headphones round a white head, as on the field
    ("............", "......######", "....########", "...#########", "..#####ooooo",
     "..###ooooooo", "..##oooooooo", ".####ooooooo", ".####ooooooo", ".####oo#####",
     ".####o######", ".####o#ooo##", ".####o#ooo##", ".####o#ooo##", ".####o######",
     ".####oo#####", ".####ooooooo", "..###ooooooo", "....ooo##oo#", "....ooo##oo#",
     ".....ooooooo", "......oooooo", "............", "............"),
    # Zig: tall striped cone with a brim, black visor, tall white eyes
    ("...........o", "..........oo", "..........oo", "..........oo", ".........#oo",
     ".........###", "........#ooo", ".......#oooo", ".......#####", "......#ooooo",
     ".....#o##o##", "....#oo##o##", ".###########", "..#ooooooooo", "..#oo#######",
     "..#o###oo###", "..#o###oo###", "..#o###oo###", "..#oo#######", "..#ooooooooo",
     "...#oooooo##", "....########", "............", "............"),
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

    obj(A["ART_ICON_BOT"], bot)
    obj(A["ART_ICON_READY"], tick)
    return s


def sheets():
    import se_actors
    players = se_actors.players()
    return {"tiles": tiles(), "players": players, "bombs": bombs(), "flame": flames(),
            "powerups": powerups(), "icons": icons(), "fx": fx(), "shield": shield(),
            "bigbots": bigbots(), "marks": marks(), "life": life()}
