"""
se_pics.py -- the Mac SE's title, 512 x 312, built for one bit:
a black stage (the game draws white text with a black edge on it), pixel art
cast from the game's own sprites, and hard edges everywhere. The rectangle
ART_TITLE_FREE_* of artdefs.h is left black for the menu.
"""
import os

import numpy as np
from PIL import ImageFilter, Image, ImageDraw, ImageFont

import se_actors
import se_art
from common import A

FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sources", "lato", "Lato-Black.ttf")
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
    word, font, gap = "FUSEBOTS", ImageFont.truetype(FONT, 64), 4
    ends = np.cumsum([0] + [font.getlength(ch) + gap for ch in word])
    yy, xx = np.mgrid[0:img.size[1], 0:img.size[0]]

    def mask(at, grow=0):
        m = Image.new("L", img.size, 0)
        md = ImageDraw.Draw(m)
        md.fontmode = "1"
        for ch, x in zip(word, ends):        # apart, so that no rim runs into the next letter
            md.text((at[0] - (ends[-1] - gap) / 2 + x, at[1]), ch, font=font, fill=255, anchor="lm", stroke_width=grow,
                    stroke_fill=255)
        return np.asarray(m) > 127

    img = glow(img, 466, 78, 62, 62, 0.75)
    a = np.asarray(img).copy()
    at = (214, 50)
    stone = (yy >= 76) & (xx > 28) & (xx < 76)      # the one behind the F: there the shadow looks like a hole
    a[mask(at, 6) & stone] = BK
    for dy in range(8, 0, -1):               # a solid block shadow, dotted
        a[mask((at[0] + dy, at[1] + dy), 4) & ~stone] = BK
        if dy == 8:
            a[mask((at[0] + dy, at[1] + dy), 3) & ~stone & ((xx + yy) % 2 == 0)] = WH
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


HORIZON = 76


def ground(img):
    """The garden by night: the arena's squares run back to a hedge on the
    horizon, lit under each pair and black in the middle, where the menu is."""
    w, h = img.size
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    depth = 3200.0 / (yy - HORIZON + 26.0).clip(20, None)          # how far off
    across = (xx - 256.0) * depth / 620.0
    check = (np.floor(depth / 3.4) + np.floor(across / 1.45)).astype(int) % 2
    light = np.where(check == 0, 0.075, 0.0)
    for cx, cy in ((76, 268), (436, 264)):
        r = np.hypot((xx - cx) / 100.0, (yy - cy) / 44.0)
        light = np.maximum(light, np.where(check == 0, 1.0, 0.66) * np.clip(1.1 * (1.0 - r * r), 0, 0.6))
    # fading out well before the menu, so that nothing has a straight edge
    near = np.clip(np.maximum(150.0 - xx, xx - 362.0) / 60.0, 0, 1)
    above = np.clip((124.0 - yy) / 24.0, 0, 1)
    light *= np.maximum(near * near * (3 - 2 * near), above)
    light[yy < HORIZON + 4] = 0
    img = dither(img, light)
    d = ImageDraw.Draw(img)
    rnd = np.random.RandomState(5)
    crest = [(0, HORIZON)] + [(x, HORIZON - 7 - 3 * (x // 8 % 2) - int(rnd.randint(0, 3))) for x in range(0, w + 8, 8)]
    d.polygon(crest + [(w, HORIZON)], fill=BK)
    d.line(crest[1:], fill=WH)
    for x in range(3, w, 6):                            # leaves
        d.line([x, HORIZON - 4 + x // 6 % 2 * 3, x + 2, HORIZON - 4 + x // 6 % 2 * 3], fill=WH)
    d.line([0, HORIZON + 2, w, HORIZON + 2], fill=WH)
    for _ in range(70):                                 # tufts of grass
        x, y = int(rnd.randint(4, w - 4)), int(rnd.randint(HORIZON + 14, h - 4))
        if 132 < x < 380 and y > 114:
            continue
        for dx in (-2, 0, 2):
            d.line([x, y, x + dx, y - (4 if dx == 0 else 3)], fill=WH)
    return img


def stone(img, x, y, s):
    """One of the arena's stones, its foot at y, s wide: the top white, the
    front in half light, moss at the edge."""
    d = ImageDraw.Draw(img)
    top, high = int(s * 0.34), int(s * 0.40)
    y0 = y - top - high
    d.rounded_rectangle([x - 2, y0 - 2, x + s + 2, y + 2], 5, fill=BK)
    d.rounded_rectangle([x, y0, x + s, y], 4, fill=WH)
    d.rounded_rectangle([x + 5, y0 + 3, x + s - 5, y0 + top - 3], 2, outline=BK)
    a = np.asarray(img).copy()
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    front = (xx > x) & (xx < x + s) & (yy > y0 + top) & (yy < y - 1)
    a[front & ((xx + yy) % 2 == 0)] = BK
    img = Image.fromarray(a, "RGBA")
    d = ImageDraw.Draw(img)
    d.line([x + 1, y0 + top, x + s - 1, y0 + top], fill=BK)
    for u, v, r in ((3, 1, 3), (8, 3, 3), (4, 6, 2), (s - 4, 0, 3), (s - 9, 2, 2)):          # moss
        u, v = x + u, y0 + top + v
        d.ellipse([u - r, v - r, u + r, v + r], fill=BK)
        d.line([u - 1, v - 1, u, v - 1], fill=WH)
    return img


def crate(img, x, y, s):
    """One of its crates: light boards, a frame and a brace."""
    d = ImageDraw.Draw(img)
    top, high = int(s * 0.30), int(s * 0.46)
    y0 = y - top - high
    d.rectangle([x - 2, y0 - 2, x + s + 2, y + 2], fill=BK)
    d.rectangle([x, y0, x + s, y], fill=WH)
    d.rectangle([x + 4, y0 + 3, x + s - 4, y0 + top - 3], outline=BK)
    d.line([x + 5, y0 + top - 4, x + s - 5, y0 + 4], fill=BK, width=2)
    m = y0 + top
    d.rectangle([x, m, x + s, m + 1], fill=BK)
    for k in (1, 2):                                    # boards
        v = m + 2 + k * (y - m - 2) // 3
        d.line([x, v, x + s, v], fill=BK)
    for u in (x + 5, x + s - 5):
        d.line([u, m, u, y], fill=BK)
    for u in (x + 2, x + s - 2):
        for v in (m + 5, y - 4):
            d.point((u, v), fill=BK)
    return img


# Who stands where and does what, as on the colour title (scene.py, CAST):
# robot, left, the feet, how far off the ground, pose.
CAST = ((1, 2, 262, 0, se_actors.Pose(feet=((-1, 0), (1, 2)), swing=1, hx=1)),
        (0, 76, 286, 0, se_actors.Pose(mood="happy", hands="up", lag=(1, 0))),
        (2, 364, 282, 0, se_actors.Pose(feet=((0, 3), (0, 0)), swing=-2, hx=-1)),
        (3, 437, 250, 12, se_actors.Pose(mood="happy", hands="out", dy=-2, feet=((-2, 2), (2, 4)), lag=(-1, 1))))
# stones and crates, the farthest first: what, left, foot, width
THINGS = ((crate, -14, 106, 40), (stone, 30, 106, 42), (crate, 384, 114, 42), (stone, 24, 140, 46),
          (stone, 128, 130, 44), (stone, 234, 130, 44), (stone, 334, 130, 44), (crate, 486, 150, 46),
          (stone, 28, 188, 50), (crate, 62, 216, 50), (stone, 432, 188, 50))


def title(size, **change):
    """The picture; or with a change to all four robots."""
    w, h = size
    img = Image.new("RGBA", size, BK)
    stars(ImageDraw.Draw(img), w, HORIZON - 6, 12, 60)
    img = ground(img)
    for what, x, y, s in THINGS:
        img = what(img, x, y, s)
    img = logo(img)
    d = ImageDraw.Draw(img)
    for _, x, feet, high, _ in CAST:                    # their shadows
        d.ellipse([x + 8 + high // 2, feet - 7, x + 64 - high // 2, feet + 5], fill=BK)
    for colour, x, feet, high, pose in CAST:
        bot = se_actors.fine_image(colour, pose, 3, **change)
        top = feet - high - bot.getbbox()[3] + 1
        rim = bot.getchannel("A").filter(ImageFilter.MaxFilter(5))      # a black gap to the ground
        img.paste(Image.new("RGBA", bot.size, BK), (x, top), rim)
        img.alpha_composite(bot, (x, top))
    return img


def title_life(size):
    """Their eyes shut: a cell a robot, left to right, to copy over the title."""
    shut = title(size, mood="blink")
    w, h = A["ART_TITLE_LIFE_SE_W"], A["ART_TITLE_LIFE_SE_H"]
    out = Image.new("RGBA", (4 * w, h))
    for k in range(4):
        x, y = A["ART_TITLE_LIFE_SE_X%d" % k], A["ART_TITLE_LIFE_SE_Y%d" % k]
        out.paste(shut.crop((x, y, x + w, y + h)), (k * w, 0))
    return out
