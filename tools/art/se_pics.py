"""
se_pics.py -- the Mac SE's title and backdrop, 512 x 312, built for one bit:
a black stage (the game draws white text with a black edge on it), pixel art
cast from the game's own sprites, and hard edges everywhere. The rectangle
ART_TITLE_FREE_* of artdefs.h is left black for the menu.
"""
import numpy as np
from PIL import ImageFilter, Image, ImageDraw, ImageFont

import se_art
from common import A

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
WH, BK = (255, 255, 255, 255), (0, 0, 0, 255)


def scale3(img):
    """Treble a sprite, smoothing the diagonals (the AdvMAME3x rule)."""
    p = np.asarray(img.convert("RGBA"))
    key = (p[..., 0] > 127).astype(np.int8) + 2 * (p[..., 3] > 127)
    k = np.pad(key, 1, mode="edge")
    px = np.pad(p, ((1, 1), (1, 1), (0, 0)), mode="edge")
    out = np.repeat(np.repeat(p, 3, 0), 3, 1).copy()
    h, w = key.shape
    for y in range(h):
        for x in range(w):
            a, b, c = k[y, x], k[y, x + 1], k[y, x + 2]
            d, e, f = k[y + 1, x], k[y + 1, x + 1], k[y + 1, x + 2]
            g, hh, i = k[y + 2, x], k[y + 2, x + 1], k[y + 2, x + 2]
            if b == hh or d == f:
                continue
            up, down = px[y, x + 1], px[y + 2, x + 1]
            left, right = px[y + 1, x], px[y + 1, x + 2]
            o = out[y * 3:y * 3 + 3, x * 3:x * 3 + 3]
            if d == b:
                o[0, 0] = left
            if (d == b and e != c) or (b == f and e != a):
                o[0, 1] = up
            if b == f:
                o[0, 2] = right
            if (d == b and e != g) or (d == hh and e != a):
                o[1, 0] = left
            if (b == f and e != i) or (hh == f and e != c):
                o[1, 2] = right
            if d == hh:
                o[2, 0] = left
            if (d == hh and e != i) or (hh == f and e != g):
                o[2, 1] = down
            if hh == f:
                o[2, 2] = right
    return Image.fromarray(out, "RGBA")


def paste(img, sprite, x, y):
    img.paste(sprite, (x, y), sprite.getchannel("A"))


def stars(d, w, h, seed, n):
    rng = np.random.RandomState(seed)
    for _ in range(n):
        x, y = int(rng.randint(4, w - 4)), int(rng.randint(4, h - 4))
        if 140 < x < 372 and y > 124:
            continue
        if rng.rand() < 0.14:
            d.line([x - 2, y, x + 2, y], fill=WH)
            d.line([x, y - 2, x, y + 2], fill=WH)
        else:
            d.point((x, y), fill=WH)


BAYER = (np.array([[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26],
                   [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
                   [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25],
                   [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]]) + 0.5) / 64.0


def dither(img, light):
    """Light the black stage: white dots where `light` (0..1) passes the matrix."""
    a = np.asarray(img).copy()
    h, w = light.shape
    a[light > np.tile(BAYER, (h // 8 + 1, w // 8 + 1))[:h, :w]] = WH
    return Image.fromarray(a, "RGBA")


def glow(img, cx, cy, rx, ry, peak):
    w, h = img.size
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot((xx - cx) / float(rx), (yy - cy) / float(ry))
    return dither(img, peak * np.clip(1.0 - r, 0, 1))


def curve(points, n=24):
    """A smooth line through the points (Catmull-Rom)."""
    p = [points[0]] + list(points) + [points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = [np.array(q, float) for q in p[i - 1:i + 3]]
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                              + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    out.append(np.array(points[-1], float))
    return out


def cord(d, points, width):
    """A twisted cord: white with slanted black strands, black edged."""
    pts = [(float(x), float(y)) for x, y in curve(points)]
    for colour, wid in ((BK, width + 4), (WH, width)):
        for x, y in pts:
            r = wid / 2.0
            d.ellipse([x - r, y - r, x + r, y + r], fill=colour)
    run = 0.0
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        step = np.hypot(x1 - x0, y1 - y0)
        before, run = run, run + step
        if width >= 4 and int(run / 6.0) != int(before / 6.0) and step > 0:
            ux, uy = (x1 - x0) / step, (y1 - y0) / step
            r = width / 2.0
            d.line([x1 - (ux - uy) * r * 0.8, y1 - (uy + ux) * r * 0.8,
                    x1 + (ux - uy) * r * 0.8, y1 + (uy + ux) * r * 0.8], fill=BK)


def sparkle(d, x, y, r, rays=8):
    """A burning point: long and short rays, black edged."""
    pts = []
    for k in range(rays * 2):
        a = k * np.pi / rays
        rr = r * (0.28 if k % 2 else (1.0 if k % 4 == 0 else 0.62))
        pts.append((x + rr * np.cos(a), y + rr * np.sin(a)))
    d.polygon(pts, fill=WH, outline=BK)
    d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=WH, outline=BK)


def logo(img):
    """FUSEBOTS, with a lit fuse from the last letter to a bomb."""
    word, font = "FUSEBOTS", ImageFont.truetype(FONT, 60)
    yy, xx = np.mgrid[0:img.size[1], 0:img.size[0]]

    def mask(at, grow=0):
        m = Image.new("L", img.size, 0)
        md = ImageDraw.Draw(m)
        md.fontmode = "1"
        md.text(at, word, font=font, fill=255, anchor="mm", stroke_width=grow, stroke_fill=255)
        return np.asarray(m) > 127

    img = glow(img, 466, 78, 62, 62, 0.75)
    a = np.asarray(img).copy()
    at = (214, 50)
    for dy in range(8, 0, -1):               # a solid block shadow, dotted
        a[mask((at[0] + dy, at[1] + dy), 4)] = BK
        if dy == 8:
            a[mask((at[0] + dy, at[1] + dy), 3) & ((xx + yy) % 2 == 0)] = WH
    a[mask(at, 5)] = WH                      # white rim, black gap, white face
    a[mask(at, 3)] = BK
    face = mask(at)
    a[face] = WH
    shade = np.clip((yy - at[1] - 2) / 26.0, 0, 0.55)
    a[face & (shade > np.tile(BAYER, (img.size[1] // 8 + 1, img.size[0] // 8 + 1))[:img.size[1], :img.size[0]])] = BK
    img = Image.fromarray(a, "RGBA")

    bomb = scale3(se_art.bombs().crop((0, 0, 24, 24)))
    paste(img, bomb, 430, 42)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    # from the top of the S, over in two loops, down to the bomb's own fuse
    cord(d, [(384, 30), (400, 9), (423, 22), (446, 9), (474, 15), (484, 48)], 5)
    sparkle(d, 484, 50, 19)
    for x, y in ((503, 33), (506, 66), (466, 27)):
        sparkle(d, x, y, 5, 4)
    return img


def floor(img):
    """A pool of light under each pair, with the arena's tile seams in it; the
    middle, where the menu is, stays black."""
    w, h = img.size
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    light = np.zeros((h, w))
    for cx in (68, 444):
        r = np.hypot((xx - cx) / 104.0, (yy - 284) / 50.0)
        light = np.maximum(light, np.clip(1.25 * (1.0 - r * r), 0, 0.8))
    depth = 3200.0 / (yy - 150.0).clip(20, None)          # floor distance
    across = (xx - 256.0) * depth / 620.0
    check = (np.floor(depth / 3.4) + np.floor(across / 1.45)).astype(int) % 2
    light *= np.where(check == 0, 1.0, 0.45)
    # fading out well before the menu, so the pools have no straight edges
    near = np.clip(np.maximum(150.0 - xx, xx - 362.0) / 72.0, 0, 1)
    light *= np.where(yy >= 124, near * near * (3 - 2 * near), 1.0)
    light[132:, 152:360] = 0
    return dither(img, light)


BOT_W, BOT_H = 72, 120                 # the title's own robots, larger than any sprite


def big_bot(c):
    """One bomber for the title: white, with a few bold black shapes, so that it
    reads at a glance on the black screen. (image, spark position)."""
    k = 4
    im = Image.new("L", (BOT_W * k, BOT_H * k), 0)
    mask = Image.new("L", im.size, 0)
    d, m = ImageDraw.Draw(im), ImageDraw.Draw(mask)

    def q(v):
        return [n * k for n in v]

    def shape(kind, box, fill=255, line=3, r=0):
        for draw, colour, edge in ((d, fill, 0), (m, 255, 255)):
            if kind == "oval":
                draw.ellipse(q(box), fill=colour, outline=edge, width=line * k)
            elif kind == "box":
                draw.rounded_rectangle(q(box), radius=r * k, fill=colour, outline=edge, width=line * k)
            else:
                pts = [(x * k, y * k) for x, y in box]
                draw.polygon(pts, fill=colour)
                if line:
                    draw.line(pts + pts[:2], fill=edge, width=line * k, joint="curve")

    def cord_(pts):
        for width, colour in ((7, 255), (3, 0)):
            d.line([(x * k, y * k) for x, y in pts], fill=colour, width=width * k, joint="curve")
        m.line([(x * k, y * k) for x, y in pts], fill=255, width=7 * k, joint="curve")

    # fuse first: the head stands in front of its foot
    fuse = (((45, 44), (50, 28), (59, 19)), ((36, 46), (33, 30), (40, 19)),
            ((40, 42), (44, 24), (55, 18)), ((38, 14), (48, 8), (57, 16)))[c]
    if c != 3:
        cord_(fuse)
    for x in (14, 39):                          # feet
        shape("box", (x, 106, x + 19, 119), r=6)
    shape("box", (19, 82, 53, 111), r=9)        # body
    shape("oval", (32, 92, 40, 100), 0)
    for x in (7, 52):                           # hands
        shape("oval", (x, 87, x + 13, 101))
    if c == 0:                                  # Pip: egg head, antenna and ball
        d.line(q((36, 42, 36, 18)), fill=255, width=5 * k)
        m.line(q((36, 42, 36, 18)), fill=255, width=5 * k)
        shape("oval", (28, 6, 44, 22))
        shape("oval", (33, 11, 39, 17), 0)
        shape("oval", (8, 36, 64, 88))
    elif c == 1:                                # Rusty: square head, black-hearted ears
        for flip in (False, True):
            def ear(pts, flip=flip):
                return [(72 - x, y) if flip else (x, y) for x, y in pts]
            shape("poly", ear(((9, 54), (11, 16), (33, 44))))
            shape("poly", ear(((14, 44), (15, 27), (25, 42))), 0, 0)
        shape("box", (9, 40, 63, 87), r=7)
    elif c == 2:                                # Bolt: drum head, black cap and cups
        shape("box", (11, 42, 61, 87), r=17)
        shape("box", (20, 34, 52, 47), 0, 3, r=4)
        d.rounded_rectangle(q((20, 34, 52, 47)), radius=4 * k, outline=255, width=2 * k)
        for x in (1, 57):
            shape("box", (x, 53, x + 14, 77), r=6)
            shape("box", (x + 4, 58, x + 10, 72), 0, 0, r=3)
    else:                                       # Zig: cone hat with two broad bands
        shape("oval", (11, 46, 61, 88))
        cone = ((12, 57), (36, 8), (60, 57))
        shape("poly", cone)
        for y0, y1 in ((24, 33), (43, 52)):
            a, b = (y0 - 8) * 24 / 49.0, (y1 - 8) * 24 / 49.0
            shape("poly", ((36 - a, y0), (36 + a, y0), (36 + b, y1), (36 - b, y1)), 0, 0)
        shape("oval", (29, 2, 43, 16))
        cord_(((52, 45), (62, 34), (60, 22)))
        fuse = ((60, 22), (60, 22))

    shape("box", (16, 56, 56, 80), 0, 0, r=10)  # visor
    for x in (24, 40):
        if c in (0, 2):                         # open eyes, with a glint
            d.ellipse(q((x, 61, x + 8, 74)), fill=255)
            d.ellipse(q((x + 4, 63, x + 7, 67)), fill=0)
        else:                                   # happy ones
            d.line(q((x - 1, 71, x + 4, 63, x + 9, 71)), fill=255, width=4 * k, joint="curve")

    def down(v):
        return v.resize((BOT_W, BOT_H), Image.BOX).point(lambda p: 255 if p >= 128 else 0)

    ink, solid = down(im), down(mask)
    out = Image.merge("RGBA", (ink, ink, ink, solid))
    return out, fuse[-1]


def title(size):
    w, h = size
    img = Image.new("RGBA", size, BK)
    stars(ImageDraw.Draw(img), w, h, 12, 150)
    img = floor(logo(img))
    d = ImageDraw.Draw(img)
    ground = 305                                  # one ground line for all four
    cast = ((1, 3), (0, 76), (2, 364), (3, 437))
    for colour, x in cast:
        d.ellipse([x + 6, ground - 8, x + 66, ground + 4], fill=BK)     # their shadows
    for colour, x in cast:
        bot, (sx, sy) = big_bot(colour)
        top = ground - BOT_H
        rim = bot.getchannel("A").filter(ImageFilter.MaxFilter(5))     # a black gap to the floor
        img.paste(Image.new("RGBA", bot.size, BK), (x, top), rim)
        img.alpha_composite(bot, (x, top))
        sparkle(ImageDraw.Draw(img), x + int(sx), top + int(sy), 13)
    return img


def backdrop(size):
    """For the lobby and the scores: nearly black, decoration at the corners."""
    w, h = size
    img = Image.new("RGBA", size, BK)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    for y in range(12, h, 24):
        for x in range(12, w, 24):
            d.point((x, y), fill=WH)
    bomb = se_art.bombs().crop((0, 0, 24, 24))
    for pts in (((0, 58), (22, 46), (16, 20), (44, 24), (56, 8)),
                ((511, 66), (482, 56), (492, 30), (462, 18), (444, 26)),
                ((0, 250), (30, 262), (20, 290), (52, 282), (70, 296)),
                ((511, 244), (490, 270), (466, 258), (458, 292), (436, 284))):
        cord(d, pts, 3)
        sparkle(d, pts[2][0], pts[2][1], 8)
        x, y = pts[-1]
        paste(img, bomb, int(x) - 12, int(y) - 8)
    return img
