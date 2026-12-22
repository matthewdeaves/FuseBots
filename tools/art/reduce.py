"""
reduce.py -- turn the supersampled renders into the three tiers.

  resources/gfx/sdl/*.bmp      64 px, 32-bit with alpha
  resources/gfx/colour/*.png   32 px, the shared 8-bit palette, magenta = clear
  resources/gfx/se/*.png       16 px, one bit (hand drawn, see pixel16.py)
"""
import os
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

import flame
import pixel16
from common import (A, GFX, SHEET_ORDER, SHEETS, blank_sheet, cell, dilate, load_render, put, resize)

MAGENTA = (255, 0, 255)
INK = (22, 16, 34)
THEMES = 3

# colours the game draws text and shapes with; kept exact in the palette
UI = {
    "white": (255, 255, 255), "dim": (140, 148, 184), "accent": (255, 204, 34), "warn": (255, 86, 62),
    "p_white": (233, 235, 242), "p_red": (240, 72, 60), "p_blue": (72, 134, 255), "p_yellow": (255, 198, 26),
    "panel": (20, 26, 52), "panel_edge": (74, 92, 156),
}


def outline(img, width, colour=INK, strength=1.0):
    """A soft dark rim around the silhouette (the tier with real alpha)."""
    a = img.getchannel("A")
    grown = a.filter(ImageFilter.MaxFilter(3))
    if width > 1:
        grown = Image.blend(grown, grown.filter(ImageFilter.MaxFilter(3)), min(1.0, width - 1))
    grown = grown.filter(ImageFilter.GaussianBlur(0.5))
    base = Image.new("RGBA", img.size, colour + (0,))
    base.putalpha(grown.point(lambda v: int(min(255, v * 1.15) * strength)))
    base.alpha_composite(img)
    return base


def hard_outline(img, colour=INK):
    """Binary transparency with a one pixel rim (colour classic)."""
    a = np.asarray(img).copy()
    solid = a[..., 3] >= 120
    ring = dilate(solid) & ~solid
    a[..., 3] = np.where(solid | ring, 255, 0)
    a[ring, :3] = colour
    return Image.fromarray(a, "RGBA")


def punch(img, contrast=1.12, colour=1.12, sharp=80):
    a = img.getchannel("A")
    rgb = img.convert("RGB")
    rgb = ImageEnhance.Contrast(rgb).enhance(contrast)
    rgb = ImageEnhance.Color(rgb).enhance(colour)
    rgb = rgb.filter(ImageFilter.UnsharpMask(radius=0.8, percent=sharp, threshold=1))
    out = rgb.convert("RGBA")
    out.putalpha(a)
    return out


def shade_tile(floor):
    """Floor lying below something solid: darker towards the top and left."""
    a = np.asarray(floor).astype(np.float32)
    t = a.shape[0]
    y, x = np.mgrid[0:t, 0:t] / float(t)
    k = 1.0 - 0.38 * np.clip((0.46 - y) / 0.46, 0, 1) ** 0.8 - 0.10 * np.clip((0.2 - x) / 0.2, 0, 1)
    a[..., :3] *= k[..., None]
    return Image.fromarray((a + 0.5).astype(np.uint8), "RGBA")


def contact_shadow(size, cx, cy, rx, ry, alpha):
    big = Image.new("L", (size[0] * 2, size[1] * 2), 0)
    ImageDraw.Draw(big).ellipse([(cx - rx) * 2, (cy - ry) * 2, (cx + rx) * 2, (cy + ry) * 2], fill=alpha)
    big = big.filter(ImageFilter.GaussianBlur(ry * 0.9)).resize(size, Image.BOX)
    out = Image.new("RGBA", size, (8, 6, 20, 0))
    out.putalpha(big)
    return out


def rendered_tiles(t):
    s = blank_sheet("tiles", t)
    soft = t >= 64
    for th in range(THEMES):
        cells = {}
        for col in (0, 1, 3, 4, 5):
            im = resize(load_render("tile_%d_%d" % (th, col)), (t, t))
            im.putalpha(255)
            floor = col < 2
            cells[col] = punch(im, 1.0 if floor else 1.1, 1.05, 30 if floor else (60 if soft else 110))
        cells[2] = shade_tile(cells[0])
        for col, im in cells.items():
            put(s, "tiles", t, col, th, im)
        for f in range(4):
            im = resize(load_render("crumble_%d_%d" % (th, f)), (t, t))
            im = outline(punch(im), 1.0, strength=0.7) if soft else hard_outline(punch(im))
            put(s, "tiles", t, A["ART_TILE_CRUMBLE"] + f, th, im)
    return s


_fitted = {}


def fitted_actor(c, pose):
    """The render of a bomber, enlarged about its feet to fill the cell. Each
    character has one size for walking; a wide pose takes what still fits."""
    if not _fitted:
        def box(cc, pp):
            return load_render("actor_%d_%02d" % (cc, pp)).getchannel("A").point(
                lambda v: 255 if v > 96 else 0).getbbox()

        for cc in range(4):
            boxes = {pp: box(cc, pp) for pp in range(20)}
            w, h = load_render("actor_%d_00" % cc).size
            foot = max(boxes[pp][3] for pp in range(12))

            def fit(b):
                half = max(w / 2 - b[0], b[2] - w / 2)
                return min(0.47 * w / half, (foot - 0.02 * h) / max(1, foot - b[1]))

            walk = min(1.24, min(fit(boxes[pp]) for pp in range(12)))
            for pp in range(20):
                _fitted[cc, pp] = (min(walk, fit(boxes[pp])), foot)
    k, foot = _fitted[c, pose]
    src = load_render("actor_%d_%02d" % (c, pose))
    w, h = src.size
    big = resize(src, (int(round(w * k)), int(round(h * k))))
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ox, oy = int(round((w - big.width) / 2.0)), int(round(foot - foot * k))
    out.paste(big, (ox, oy))
    return out


def rendered_players(t):
    s = blank_sheet("players", t)
    size = (t, t * 3 // 2)
    for c in range(4):
        for p in range(20):
            im = resize(fitted_actor(c, p), size)
            if t >= 64:
                im = outline(punch(im, 1.08, 1.08, 50), 1.4)
                lift = 1.0 if p != A["ART_POSE_WIN"] + 1 else 0.7
                shadow = contact_shadow(size, t * 0.5, size[1] - t * 0.14, t * 0.33 * lift, t * 0.12 * lift, 120)
                shadow.alpha_composite(im)
                im = shadow
            else:
                im = hard_outline(punch(im, 1.18, 1.2, 140))
            put(s, "players", t, p, c, im)
    return s


def rendered_row(t, name, names, width=1.4, shadow=False):
    """bombs, powerups and icons: names[row][col] are render names."""
    s = blank_sheet(name, t)
    for r, line in enumerate(names):
        for c, n in enumerate(line):
            im = resize(load_render(n), (t, t))
            if t >= 64:
                im = outline(punch(im, 1.08, 1.08, 50), width)
                if shadow:
                    sh = contact_shadow((t, t), t * 0.5, t * 0.86, t * 0.30, t * 0.10, 110)
                    sh.alpha_composite(im)
                    im = sh
            else:
                im = hard_outline(punch(im, 1.18, 1.2, 140))
            put(s, name, t, c, r, im)
    return s


def rendered_sheets(t):
    return {
        "tiles": rendered_tiles(t),
        "players": rendered_players(t),
        "bombs": rendered_row(t, "bombs", [["bomb_%d" % f for f in range(4)]], shadow=True),
        "flame": flame.sheet(t, "soft" if t >= 64 else "hard"),
        "powerups": rendered_row(t, "powerups", [["power_%d_%d" % (k, f) for k in range(3)] for f in range(2)], shadow=True),
        "icons": rendered_row(t, "icons", [["icon_%d" % i for i in range(8)]]),
    }


# ---------------------------------------------------------------- shared palette

def kmeans(pixels, k, iterations=14, seed=3):
    rng = np.random.RandomState(seed)
    weight = np.array([0.55, 0.77, 0.34], np.float32)   # rough perceptual weighting
    p = pixels.astype(np.float32) * weight
    uniq = np.unique(pixels, axis=0).astype(np.float32) * weight
    centres = uniq[rng.choice(len(uniq), k, replace=len(uniq) < k)]
    for _ in range(iterations):
        lab = nearest(p, centres)
        n = np.bincount(lab, minlength=k)
        new = np.stack([np.bincount(lab, weights=p[:, i], minlength=k) for i in range(3)], axis=1)
        live = n > 0
        centres[live] = new[live] / n[live, None]
        dead = np.where(~live)[0]
        if len(dead):
            err = ((p - centres[lab]) ** 2).sum(1)
            centres[dead] = p[np.argsort(err)[-len(dead):]]
    return np.clip(centres / weight + 0.5, 0, 255).astype(np.uint8)


def nearest(p, centres):
    out = np.empty(len(p), np.int64)
    c2 = (centres ** 2).sum(1)
    for i in range(0, len(p), 20000):
        q = p[i:i + 20000]
        out[i:i + 20000] = np.argmin(c2 - 2 * q.dot(centres.T), axis=1)
    return out


def make_palette(sheets, pictures):
    fixed = [tuple(c) for c in UI.values() if c != (255, 255, 255)]
    fixed += [col for _, col in flame.BANDS] + [INK]
    samples = []
    for name in SHEET_ORDER:
        a = np.asarray(sheets[name]).reshape(-1, 4)
        px = a[a[:, 3] > 128, :3]
        # every sheet gets a similar say, however many cells it has
        rng = np.random.RandomState(1)
        samples.append(px[rng.choice(len(px), 12000)])
    for pic in pictures:
        px = np.asarray(pic.convert("RGB")).reshape(-1, 3)
        samples.append(px[::7])
    free = 256 - 3 - len(fixed)
    centres = kmeans(np.concatenate(samples), free)
    body = [tuple(int(v) for v in c) for c in centres] + [tuple(c) for c in fixed]
    seen, out = {(255, 255, 255), (0, 0, 0), MAGENTA}, []
    for c in sorted(body, key=lambda c: -(c[0] * 3 + c[1] * 6 + c[2])):
        if abs(c[0] - 255) + c[1] + abs(c[2] - 255) < 90:    # never near the key
            continue
        if c not in seen:
            seen.add(c)
            out.append(c)
    while len(out) < 253:                                    # spare slots: greys
        v = 8 + len(out) % 240
        out.append((v, v, v))
    return [(255, 255, 255), MAGENTA] + out[:253] + [(0, 0, 0)]


def to_indexed(img, palette, dither=0.0):
    """Map to the palette. Transparent pixels become index 1, nothing else may."""
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = a.shape[:2]
    rgb = a[..., :3].copy()
    if dither:
        bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.47
        rgb += np.tile(bayer, (h // 4 + 1, w // 4 + 1))[:h, :w, None] * dither
    weight = np.array([0.55, 0.77, 0.34], np.float32)
    pal = np.array(palette, np.float32) * weight
    pal[1] = 1e6
    idx = nearest(np.clip(rgb, 0, 255).reshape(-1, 3) * weight, pal).reshape(h, w)
    idx[a[..., 3] < 128] = 1
    out = Image.fromarray(idx.astype(np.uint8), "P")
    out.putpalette([v for c in palette for v in c])
    return out


def diffuse(img, palette):
    """Floyd-Steinberg to the shared palette, for the two full pictures."""
    pal = Image.new("P", (1, 1))
    flat = list(palette)
    flat[1] = (0, 0, 0)
    pal.putpalette([v for c in flat for v in c])
    q = img.convert("RGB").quantize(palette=pal, dither=Image.FLOYDSTEINBERG)
    q.putpalette([v for c in palette for v in c])
    idx = np.asarray(q).copy()
    idx[idx == 1] = 255
    out = Image.fromarray(idx, "P")
    out.putpalette([v for c in palette for v in c])
    return out


# ---------------------------------------------------------------- 1-bit pictures

def atkinson(grey):
    """The classic Macintosh dither: crisp, keeps blacks black and whites white."""
    g = np.asarray(grey, np.float32).copy()
    h, w = g.shape
    for y in range(h):
        for x in range(w):
            old = g[y, x]
            new = 255.0 if old >= 128 else 0.0
            g[y, x] = new
            e = (old - new) / 8.0
            for dx, dy in ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2)):
                if 0 <= x + dx < w and 0 <= y + dy < h:
                    g[y + dy, x + dx] += e
    return Image.fromarray(np.clip(g, 0, 255).astype(np.uint8), "L")


def se_title():
    """Built for one bit: black stage, a large outlined logo, dithered cast."""
    from PIL import ImageFont
    w, h = 320, 208
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    font = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    for x in range(4, w, 16):
        for y in range(4, h, 16):
            d.point((x, y), fill=255)
    big = ImageFont.truetype(font, 46)
    mid = ImageFont.truetype(font, 34)
    d.text((w // 2, 30), "BOMBER", font=big, fill=0, anchor="mm", stroke_width=5, stroke_fill=0)
    d.text((w // 2, 30), "BOMBER", font=big, fill=255, anchor="mm", stroke_width=2, stroke_fill=255)
    d.text((w // 2, 30), "BOMBER", font=big, fill=0, anchor="mm")
    # speech bubble
    d.rounded_rectangle([104, 58, 232, 104], 12, fill=255)
    d.polygon([(124, 100), (148, 100), (112, 118)], fill=255)
    d.text((168, 81), "TALK", font=mid, fill=0, anchor="mm")
    # the cast is the game's own pixel art, enlarged: at this size a dithered
    # render loses every face
    def epx(im):
        """Double a sprite, smoothing the diagonals (the EPX rule)."""
        p = np.asarray(im)
        key = np.pad((p[..., 0] > 127).astype(np.int8) + 2 * (p[..., 3] > 127), 1, mode="edge")
        px = np.pad(p, ((1, 1), (1, 1), (0, 0)), mode="edge")
        out = np.repeat(np.repeat(p, 2, 0), 2, 1).copy()
        up, down = key[:-2, 1:-1], key[2:, 1:-1]
        left, right = key[1:-1, :-2], key[1:-1, 2:]
        for dy, dx, v, h, ov, oh, src in (
                (0, 0, up, left, down, right, px[:-2, 1:-1]), (0, 1, up, right, down, left, px[:-2, 1:-1]),
                (1, 0, down, left, up, right, px[2:, 1:-1]), (1, 1, down, right, up, left, px[2:, 1:-1])):
            take = (v == h) & (v != ov) & (h != oh)
            out[dy::2, dx::2][take] = src[take]
        return Image.fromarray(out, "RGBA")

    players = pixel16.players()
    for c, x, pose in ((1, 34, 3), (0, 97, 18), (2, 223, 3), (3, 286, 18)):
        im = epx(epx(players.crop((pose * 16, c * 24, pose * 16 + 16, c * 24 + 24))))
        img.paste(im.convert("L"), (x - 32, 108), im.getchannel("A"))
    bomb = epx(pixel16.bombs().crop((32, 0, 48, 16)))
    img.paste(bomb.convert("L"), (144, 172), bomb.getchannel("A"))
    return img.point(lambda v: 255 if v >= 128 else 0)


def se_backdrop():
    """Nearly black, so white text reads anywhere; a few bubbles at the edges."""
    w, h = 320, 208
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    for x in range(8, w, 16):
        for y in range(8, h, 16):
            d.point((x, y), fill=255)
    for x, y, s in ((6, 6, 30), (286, 8, 24), (8, 180, 22), (278, 176, 32)):
        d.rounded_rectangle([x, y, x + s, y + s * 0.6], 5, outline=255, fill=0)
        d.polygon([(x + 6, y + s * 0.6), (x + 12, y + s * 0.6), (x + 3, y + s * 0.6 + 7)], fill=255)
        for k in range(3):
            cx = x + s * (0.28 + 0.22 * k)
            d.rectangle([cx - 1, y + s * 0.3 - 1, cx, y + s * 0.3], fill=255)
    return img


# ---------------------------------------------------------------- output

def write_bmp(path, img):
    """32-bit BGRA with a V4 header, so the alpha mask is explicit."""
    a = np.asarray(img.convert("RGBA"))
    h, w = a.shape[:2]
    data = a[::-1, :, [2, 1, 0, 3]].tobytes()
    head = struct.pack("<IiiHHIIiiII", 108, w, h, 1, 32, 3, len(data), 2835, 2835, 0, 0)
    head += struct.pack("<IIII", 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    head += struct.pack("<I", 0x73524742) + b"\0" * 48
    with open(path, "wb") as f:
        f.write(struct.pack("<2sIHHI", b"BM", 14 + len(head) + len(data), 0, 0, 14 + len(head)))
        f.write(head + data)


def main():
    for sub in ("sdl", "colour", "se"):
        os.makedirs(os.path.join(GFX, sub), exist_ok=True)

    title = load_render("title")
    back = load_render("backdrop")

    sdl = rendered_sheets(64)
    for name, img in sdl.items():
        write_bmp(os.path.join(GFX, "sdl", name + ".bmp"), img)
    for name, img in (("title", title), ("backdrop", back)):
        resize(img, (1280, 832)).convert("RGB").save(os.path.join(GFX, "sdl", name + ".bmp"))

    col = rendered_sheets(32)
    pics = {"title": punch(resize(title, (640, 416)), 1.06, 1.08, 70).convert("RGB"),
            "backdrop": resize(back, (640, 416)).convert("RGB")}
    palette = make_palette(col, pics.values())
    for name, img in col.items():
        to_indexed(img, palette, 10.0 if name == "tiles" else 0.0).save(os.path.join(GFX, "colour", name + ".png"))
    for name, img in pics.items():
        diffuse(img, palette).save(os.path.join(GFX, "colour", name + ".png"))

    se = {"tiles": pixel16.tiles(), "players": pixel16.players(), "bombs": pixel16.bombs(),
          "flame": flame.sheet(16, "mono"), "powerups": pixel16.powerups(), "icons": pixel16.icons()}
    for name, img in se.items():
        img.save(os.path.join(GFX, "se", name + ".png"), optimize=True)
    se_title().convert("RGBA").save(os.path.join(GFX, "se", "title.png"), optimize=True)
    se_backdrop().convert("RGBA").save(os.path.join(GFX, "se", "backdrop.png"), optimize=True)


if __name__ == "__main__":
    main()
