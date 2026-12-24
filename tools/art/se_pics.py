"""
se_pics.py -- the Mac SE's title and backdrop, 512 x 312, built for one bit:
a black stage (the game draws white text with a black edge on it), pixel art
cast from the game's own sprites, and hard edges everywhere. The rectangle
ART_TITLE_FREE_* of artdefs.h is left black for the menu.
"""
import numpy as np
from PIL import ImageFilter, Image, ImageDraw, ImageFont

import se_actors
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


def title(size):
    w, h = size
    img = Image.new("RGBA", size, BK)
    stars(ImageDraw.Draw(img), w, h, 12, 150)
    img = floor(logo(img))
    d = ImageDraw.Draw(img)
    ground = 305                                  # one ground line for all four
    cast = ((1, 3, 3), (0, 76, 0), (2, 364, 0), (3, 437, 3))       # colour, x, podium column
    for _, x, _ in cast:
        d.ellipse([x + 6, ground - 8, x + 66, ground + 4], fill=BK)     # their shadows
    for colour, x, col in cast:
        bot = se_actors.podium_image(colour, col, 3)
        top = ground - bot.getbbox()[3] + 1
        rim = bot.getchannel("A").filter(ImageFilter.MaxFilter(5))      # a black gap to the floor
        img.paste(Image.new("RGBA", bot.size, BK), (x, top), rim)
        img.alpha_composite(bot, (x, top))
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
