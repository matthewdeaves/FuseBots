"""
se_pics.py -- the Mac SE's title and backdrop, 512 x 312, built for one bit:
a black stage (the game draws white text with a black edge on it), pixel art
cast from the game's own sprites, and hard edges everywhere. The rectangle
ART_TITLE_FREE_* of artdefs.h is left black for the menu.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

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


def logo(img, w):
    d = ImageDraw.Draw(img)
    big = ImageFont.truetype(FONT, 66)
    mid = ImageFont.truetype(FONT, 46)

    def mask(text, font, at, grow=0):
        m = Image.new("L", img.size, 0)
        md = ImageDraw.Draw(m)
        md.fontmode = "1"
        md.text(at, text, font=font, fill=255, anchor="mm", stroke_width=grow, stroke_fill=255)
        return np.asarray(m) > 127

    a = np.asarray(img).copy()
    at = (w // 2, 40)
    for dy in range(8, 0, -1):               # a solid block shadow, dotted
        a[mask("BOMBER", big, (at[0] + dy, at[1] + dy), 4)] = BK
        if dy == 8:
            yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]
            a[mask("BOMBER", big, (at[0] + dy, at[1] + dy), 3) & ((xx + yy) % 2 == 0)] = WH
    a[mask("BOMBER", big, at, 5)] = WH       # white rim, black gap, white face
    a[mask("BOMBER", big, at, 3)] = BK
    face = mask("BOMBER", big, at)
    a[face] = WH
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    a[face & (yy > at[1] + 9) & (xx % 2 == 0) & (yy % 2 == 0)] = BK
    img.paste(Image.fromarray(a, "RGBA"))

    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    d.rounded_rectangle([w // 2 - 86, 68, w // 2 + 106, 118], 14, fill=WH, outline=BK, width=3)
    d.polygon([(w // 2 - 62, 114), (w // 2 - 34, 114), (w // 2 - 78, 130)], fill=WH)
    d.text((w // 2 + 10, 94), "TALK", font=mid, fill=BK, anchor="mm")


def title(size):
    w, h = size
    img = Image.new("RGBA", size, BK)
    d = ImageDraw.Draw(img)
    stars(d, w, h, 12, 150)
    logo(img, w)
    # the black outlines of the sprites need a light ground, as in the game:
    # a patch of the garden arena each side, edged with its hedge
    tiles = se_art.tiles()
    for x0 in (0, 368):
        for x in range(x0, x0 + 144, 24):
            for y in range(h - 144, h - 24, 24):
                col = A["ART_TILE_FLOOR_A"] if (x // 24 + y // 24) % 2 else A["ART_TILE_FLOOR_B"]
                paste(img, tiles.crop((col * 24, 0, col * 24 + 24, 24)), x, y)
            paste(img, tiles.crop((A["ART_TILE_BORDER"] * 24, 0, A["ART_TILE_BORDER"] * 24 + 24, 24)), x, h - 24)
    d = ImageDraw.Draw(img)
    for x0, x1 in ((0, 143), (368, 511)):
        d.line([x0, h - 146, x1, h - 146], fill=WH, width=2)
    down = 7                                      # standing, facing down
    cast = ((1, 0, 172, down), (0, 68, 190, A["ART_POSE_WIN"] + 1),
            (2, 372, 190, down), (3, 440, 172, A["ART_POSE_WIN"] + 3))
    for colour, x, y, pose in cast:
        paste(img, scale3(se_actors.pose_image(colour, pose)), x, y)
    # each bomb sits in a comic burst, or its outline would vanish into the sky
    bombs = se_art.bombs()
    d = ImageDraw.Draw(img)
    for frame, x, y in ((0, 14, 34), (3, 426, 34)):
        cx, cy = x + 36, y + 38
        pts = []
        for k in range(24):
            r = 46 if k % 2 == 0 else 37
            a = k * np.pi / 12 + 0.13
            pts.append((cx + r * np.cos(a), cy + r * np.sin(a)))
        d.polygon(pts, fill=WH)
        paste(img, scale3(bombs.crop((frame * 24, 0, frame * 24 + 24, 24))), x, y)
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
    for x, y, s, flip in ((10, 10, 52, False), (456, 14, 40, True), (14, 262, 40, False), (442, 252, 56, True)):
        bh = s * 3 // 5
        d.rounded_rectangle([x, y, x + s, y + bh], 8, fill=BK, outline=WH, width=2)
        tx = x + s - 14 if flip else x + 8
        d.polygon([(tx, y + bh - 1), (tx + 7, y + bh - 1), (tx + (9 if flip else -2), y + bh + 9)], fill=WH)
        for k in range(3):
            cx = x + s * (k + 1) // 4
            d.rectangle([cx - 2, y + bh // 2 - 2, cx + 1, y + bh // 2 + 1], fill=WH)
    bomb = se_art.bombs().crop((0, 0, 24, 24))
    for x, y in ((74, 8), (414, 280), (8, 140), (482, 148)):
        paste(img, bomb, x, y)
    return img
