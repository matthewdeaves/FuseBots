"""
reduce.py -- turn the supersampled renders into the three tiers.

  resources/gfx/sdl/*.bmp      64 px, 32-bit with alpha
  resources/gfx/colour/*.png   32 px, the shared 8-bit palette, magenta = clear
  resources/gfx/se/*.png       24 px, one bit (drawn by script: se_art.py, se_actors.py)

reduce.py makes them all, and a palette for the colour ones; reduce.py NAME...
only these sheets ("title" is one), in the palette there is, and --again all
of them so; reduce.py --se the Mac SE's; reduce.py --128 [MAP...] what is in
play, with these maps, at 128 px.
"""
import math
import os
import struct
import sys

import random

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

import flame
import se_art
import se_pics
import sparks
from common import (A, GFX, RENDERS, SHEET_ORDER, big_scale, blank_sheet, dilate, load_render, player_put, put,
                    resize)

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
    while width > 1:
        grown = Image.blend(grown, grown.filter(ImageFilter.MaxFilter(3)), min(1.0, width - 1))
        width -= 1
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


def shade_tile(floor, left=False, right=False):
    """The floor below a wall: its shadow lies along the top, begins and ends
    softly, at a side only where the next tile has none."""
    n = floor.width
    y, x = (np.mgrid[0:n, 0:n] + 0.5) / n
    edge = np.ones((n, n))
    if left:
        edge = np.minimum(edge, x / 0.4)
    if right:
        edge = np.minimum(edge, (1 - x) / 0.4)
    edge = np.clip(edge, 0, 1)
    edge = edge * edge * (3 - 2 * edge)
    down = np.clip((y - 0.10) / 0.52, 0, 1)
    dark = 0.38 * (1 - down * down * (3 - 2 * down)) * np.interp(y, (0, 0.10), (0.35, 1)) * edge
    a = np.asarray(floor.convert("RGBA")).astype(np.float32)
    a[..., :3] = a[..., :3] * (1 - dark)[..., None] + np.array((14, 18, 44)) * (dark * 0.5)[..., None]
    return Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8), "RGBA")


def contact_shadow(size, cx, cy, rx, ry, alpha):
    big = Image.new("L", (size[0] * 2, size[1] * 2), 0)
    ImageDraw.Draw(big).ellipse([(cx - rx) * 2, (cy - ry) * 2, (cx + rx) * 2, (cy + ry) * 2], fill=alpha)
    big = big.filter(ImageFilter.GaussianBlur(ry * 0.9)).resize(size, Image.BOX)
    out = Image.new("RGBA", size, (8, 6, 20, 0))
    out.putalpha(big)
    return out


CLEAR = (4, 5, 17, 18, 19)      # rendered without a floor (scene.py, tile_job)


def stand_on(floor, thing):
    """A pillar or crate on the floor of its map, with a soft shadow to the
    right that is gone before the cell ends: the next tile knows nothing of it."""
    n = floor.width
    a = np.asarray(thing.getchannel("A")).astype(np.float32) / 255.0
    cast = np.zeros((n, n), np.float32)
    for k in range(1, 5):
        d = max(1, int(round(n * 0.03 * k)))
        cast[d // 2:, d:] = np.maximum(cast[d // 2:, d:], a[:n - d // 2, :n - d] * (1.0 - 0.17 * k))
    y, x = (np.mgrid[0:n, 0:n] + 0.5) / n
    edge = np.clip(np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y)) / 0.09, 0, 1)
    dark = (cast * edge * edge * (3 - 2 * edge) * 0.42)[..., None]
    f = np.asarray(floor.convert("RGBA")).astype(np.float32).copy()
    f[..., :3] = f[..., :3] * (1 - dark) + np.array((14, 18, 44)) * dark * 0.5
    out = Image.fromarray(np.clip(f + 0.5, 0, 255).astype(np.uint8), "RGBA")
    out.alpha_composite(thing)
    return out


def wall(name, t):
    im = punch(resize(load_render(name), (t, t)), 1.1, 1.05, 60 if t >= 64 else 110)
    im.putalpha(255)
    return im


def rendered_life(t):
    """The second wall as it stirs, less what is the same as in the tile."""
    s = blank_sheet("life", t)
    for th in range(THEMES):
        still = np.asarray(wall("tile_%d_%d" % (th, A["ART_TILE_BORDER_B"]), t)).astype(int)
        for f in range(A["ART_LIFE_FRAMES"]):
            a = np.asarray(wall("stir_%d_%d" % (th, f + 1), t)).copy()
            other = np.abs(a.astype(int) - still)[..., :3].max(axis=2) > (12 if t >= 64 else 24)
            a[..., 3] = np.where(other, 255, 0)
            put(s, "life", t, f, th, Image.fromarray(a, "RGBA"))
    return s


def rendered_tiles(t):
    s = blank_sheet("tiles", t)
    soft = t >= 64
    for th in range(THEMES):
        cells = {}
        for col in (0, 1, 3, 4, 5, *range(A["ART_TILE_BORDER_B"], A["ART_TILE_COLS"])):
            im = resize(load_render("tile_%d_%d" % (th, col)), (t, t))
            floor = col < 2 or col >= A["ART_TILE_FLOOR_C"]
            im = punch(im, 1.0 if floor else 1.1, 1.05, 30 if floor else (60 if soft else 110))
            cells[col] = stand_on(cells[0], im) if col in CLEAR else im
            cells[col].putalpha(255)
        cells[A["ART_TILE_FLOOR_SHADE"]] = shade_tile(cells[0])
        cells[A["ART_TILE_SHADE_L"]] = shade_tile(cells[0], left=True)
        cells[A["ART_TILE_SHADE_R"]] = shade_tile(cells[0], right=True)
        cells[A["ART_TILE_SHADE_LR"]] = shade_tile(cells[0], left=True, right=True)
        for col, im in cells.items():
            put(s, "tiles", t, col, th, im)
        for f in range(A["ART_CRUMBLE_FRAMES"]):
            im = resize(load_render("crumble_%d_%d" % (th, f)), (t, t))
            im = outline(punch(im), t / 64, strength=0.7) if soft else hard_outline(punch(im))
            put(s, "tiles", t, A["ART_TILE_CRUMBLE"] + f, th, im)
    return s


_fitted = {}


ACTOR_MARGIN = 0.35         # the render's margin all round, in cells (scene.py)


def actor_render(name):
    """(image, cell width, cell height, flames in the image's pixels)."""
    im = load_render(name)
    w = int(round(im.width / (1 + 2 * ACTOR_MARGIN)))
    flames = [(x * im.width, y * im.height, r * im.width) for x, y, r in sparks.load(name)]
    return im, w, w * 3 // 2, flames


def extent(name):
    """The box of the robot in a render, x from the middle. The flame is left
    out: making room for its every flicker cost all four their size."""
    im = load_render(name)
    b = im.getchannel("A").point(lambda v: 255 if v > 96 else 0).getbbox()
    return (b[0] - im.width / 2.0, b[1], b[2] - im.width / 2.0, b[3])


# Each a little stouter than it was modelled, to fill its tile: Pip, Rusty,
# Bolt (already the widest, with its ear cups) and Zig.
STOUT = (1.12, 1.12, 1.0, 1.16)


def fit_colour(c):
    """One size for every pose the bomber is whole and on its feet in (standing,
    walking, idling, dancing), so that it never shrinks between them; the death
    and the arrival, which throw things about, may be smaller if they must.
    Feet in the middle, moved only as far as the cell needs."""
    boxes = [extent("actor_%d_%02d" % (c, p)) for p in range(A["ART_POSES"])]
    _, w, h, _ = actor_render("actor_%d_00" % c)
    base = max(b[3] for b in boxes[:A["ART_POSE_IDLE"]])         # the feet, in the render
    base_cell = min(base - ACTOR_MARGIN * w, 0.97 * h)              # and in the cell

    def fit(b, stout):
        # nearly the whole cell: what is left is for the rim
        return min(0.875 * w / (stout * (b[2] - b[0])), 0.93 * h / (b[3] - b[1]))

    size = min([1.24] + [fit(boxes[p], STOUT[c]) for p in range(A["ART_POSE_DEATH"])])
    for p, b in enumerate(boxes):
        k = min(size, fit(b, 1.0))
        # a pose with its arms flung out gives up some stoutness, not height
        kx = min(k * STOUT[c], 0.875 * w / (b[2] - b[0]))
        dx = max(0.0, 0.063 * w - (w / 2 + kx * b[0])) - max(0.0, (w / 2 + kx * b[2]) - 0.937 * w)
        oy = base_cell - base * k
        oy += max(0.0, 0.045 * h - (oy + k * b[1])) - max(0.0, (oy + k * b[3]) - 0.99 * h)
        _fitted[c, p] = (k, kx, dx, oy)


def fitted_actor(c, pose):
    """A bomber placed in its cell: (image, flames as (x, y, r) in its pixels)."""
    if (c, pose) not in _fitted:
        fit_colour(c)
    return placed("actor_%d_%02d" % (c, pose), _fitted[c, pose])


def fitted_mood(c, col):
    """A mood stands where the resting robot stood, at its size."""
    fitted_actor(c, A["ART_POSE_IDLE"])
    name = "mood_%d_%d" % (c, col)
    k, kx, _, oy = _fitted[c, A["ART_POSE_IDLE"]]
    b = extent(name)
    _, w, h, _ = actor_render(name)
    kx = min(kx, 0.875 * w / (b[2] - b[0]))
    dx = max(0.0, 0.063 * w - (w / 2 + kx * b[0])) - max(0.0, (w / 2 + kx * b[2]) - 0.937 * w)
    oy += max(0.0, 0.045 * h - (oy + k * b[1]))
    return placed(name, (k, kx, dx, oy))


def placed(name, fit):
    k, kx, dx, oy = fit
    src, w, h, flames = actor_render(name)
    big = resize(src, (int(round(src.width * kx)), int(round(src.height * k))))
    left, top = int(round((w - big.width) / 2.0 + dx)), int(round(oy))
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.paste(big, (left, top))
    # a flame that would leave the cell burns at its edge instead
    edge = w / 16.0             # clear of the cell's sides and top
    return out, [(min(max(left + x * kx, r * k + edge), w - r * k - edge), min(max(top + y * k, 1.6 * r * k + edge), h - 1.4 * r * k), r * k)
                 for x, y, r in flames]


def burn(im, flames, fitted, seed, soft, n=1):
    """The flames of a fitted pose, drawn on the finished cell of that pose."""
    for x, y, r in flames:
        x, y, r = x * im.width / fitted.width, y * im.height / fitted.height, r * im.width / fitted.width
        if soft:
            sparks.soft(im, x, y, r, seed)
        else:
            sparks.pixel(im, x, y, seed, n)
    return im


def rendered_players(t):
    s = blank_sheet("players", t)
    size = (t, t * 3 // 2)
    for c in range(A["ART_COLOURS"]):
        for p in range(A["ART_POSES"]):
            fitted, flames = fitted_actor(c, p)
            im = resize(fitted, size)
            if t >= 64:
                im = outline(punch(im, 1.08, 1.08, 50), 1.4 * t / 64)
                # the contact shadow shrinks while a dancer is off the floor
                box = im.getchannel("A").point(lambda v: 255 if v > 96 else 0).getbbox()
                lift = 1.0
                if A["ART_POSE_WIN"] <= p < A["ART_POSE_SPAWN"]:
                    lift = max(0.6, 1.0 - max(0, size[1] - t * 0.12 - box[3]) / (t * 0.5))
                if not (p == A["ART_POSE_SPAWN"]):
                    shadow = contact_shadow(size, t * 0.5, size[1] - t * 0.14, t * 0.33 * lift, t * 0.12 * lift, 120)
                    shadow.alpha_composite(im)
                    im = shadow
            else:
                im = hard_outline(punch(im, 1.18, 1.2, 140))
            burn(im, flames, fitted, 97 * c + p, t >= 64)
            player_put(s, t, c, p, im)
    return s


def rendered_moods(t):
    s = blank_sheet("moods", t)
    size = (t, t * 3 // 2)
    for c in range(A["ART_COLOURS"]):
        for col in range(A["ART_MOOD_COLS"]):
            fitted, flames = fitted_mood(c, col)
            im = resize(fitted, size)
            if t >= 64:
                im = outline(punch(im, 1.08, 1.08, 50), 1.4 * t / 64)
                shadow = contact_shadow(size, t * 0.5, size[1] - t * 0.14, t * 0.33, t * 0.12, 120)
                shadow.alpha_composite(im)
                im = shadow
            else:
                im = hard_outline(punch(im, 1.18, 1.2, 140))
            put(s, "moods", t, col, c, burn(im, flames, fitted, 31 * c + col, t >= 64))
    return s


BIG_FIT = 0.93      # every podium render shrunk alike: room for the flames


def rendered_bigbots(t):
    """The podium's robots, face on. The render is the cell, so every column
    is at one size and stands on one floor: nothing is fitted."""
    s = blank_sheet("bigbots", t)
    bt = t * big_scale(t)
    size = (bt, bt * 3 // 2)
    for c in range(A["ART_COLOURS"]):
        for col in range(A["ART_BIG_COLS"]):
            name = "big_%d_%02d" % (c, col)
            src = load_render(name)
            w, h = int(src.width * BIG_FIT), int(src.height * BIG_FIT)
            left, top = (src.width - w) // 2, src.height - h
            flames = [(left + x * w, top + y * h, r * w) for x, y, r in sparks.load(name)]
            fitted = Image.new("RGBA", src.size)
            fitted.paste(src.resize((w, h), Image.LANCZOS), (left, top))
            src = fitted
            im = resize(src, size)
            box = im.getchannel("A").point(lambda v: 255 if v > 96 else 0).getbbox()
            if t >= 64:
                im = outline(punch(im, 1.06, 1.08, 40), 2.0)
                # the contact shadow shrinks while the winner is off the floor
                lift = max(0.55, 1.0 - max(0, size[1] - bt * 0.06 - box[3]) / (bt * 0.3))
                shadow = contact_shadow(size, bt * 0.5, size[1] - bt * 0.05, bt * 0.36 * lift,
                                        bt * 0.06 * lift, 130)
                shadow.alpha_composite(im)
                im = shadow
            else:
                im = hard_outline(punch(im, 1.12, 1.15, 100))
            burn(im, flames, src, 97 * c + col, t >= 64, 2)
            put(s, "bigbots", t, col, c, im)
    return s


def finish(im, t, width=1.4):
    if t >= 64:
        return outline(punch(im, 1.08, 1.08, 50), width)
    return hard_outline(punch(im, 1.18, 1.2, 140))


def on_shadow(t, im, lift=0.0):
    sh = contact_shadow((t, t), t * 0.5, t * 0.86, t * (0.30 - lift), t * (0.10 - lift / 3), 110)
    sh.alpha_composite(im)
    return sh


def rendered_bombs(t):
    s = blank_sheet("bombs", t)
    for f in range(A["ART_BOMB_FRAMES"]):
        im = finish(resize(load_render("bomb_%d" % f), (t, t)), t)
        put(s, "bombs", t, f, 0, on_shadow(t, im) if t >= 64 else im)
    return s


def rendered_powerups(t):
    """A badge that bobs (moved in the supersampled image) with a glint that
    sweeps across it in the second half of the loop."""
    s = blank_sheet("powerups", t)
    n = A["ART_POWER_FRAMES"]
    for k in range(A["ART_POWER_TYPES"]):
        for f in range(n):
            src = load_render("power_%d_%d" % (k, f))
            w, h = src.size
            bob = 0.5 - 0.5 * np.cos(2 * np.pi * f / n)
            big = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            big.paste(src, (0, int(round((0.025 - 0.07 * bob) * h))))
            if f >= n // 2:
                a = np.asarray(big).astype(np.float32)
                yy, xx = np.mgrid[0:h, 0:w]
                pos = (0.55, 1.0, 1.45)[f - n // 2] * w
                band = np.clip(1.0 - np.abs(xx + yy - pos) / (0.11 * w), 0, 1)
                band *= (a[..., 3] > 200)
                a[..., :3] += (255 - a[..., :3]) * (0.75 * band)[..., None]
                big = Image.fromarray((a + 0.5).astype(np.uint8), "RGBA")
            im = finish(resize(big, (t, t)), t)
            put(s, "powerups", t, k, f, on_shadow(t, im, 0.05 * bob) if t >= 64 else im)
    return s


def inked(im):
    """A thin dark line outside what is solid in the glass, as everything else
    has that stands on the field: blue alone is pale on ice, dark on stone."""
    solid = im.getchannel("A").point(lambda v: 255 if v > 150 else 0)
    line = Image.new("RGBA", im.size, INK + (0,))
    line.putalpha(solid.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(0.4)).point(lambda v: int(v * 0.85)))
    line.alpha_composite(im)
    return line


def rendered_shield(t):
    """SDL keeps the soft glass within a solid rim. Colour classic has no translucency: only what
    is bright or dense in the render stays, as a thin solid rim and glint."""
    s = blank_sheet("shield", t)
    size = (t, t * 3 // 2)
    # The bubble is drawn a little taller than it was rendered, and higher, so
    # that it still goes round the robot from ears to feet.
    wide, high = t, int(round(t * 1.5 * 1.13))
    at = (int(round((t - wide) / 2.0)), int(round(t * 25.5 / 32.0 - high * 27.0 / 48.0)))
    for f in range(A["ART_SHIELD_FRAMES"]):
        im = Image.new("RGBA", size, (0, 0, 0, 0))
        im.paste(resize(load_render("shield_%d" % f), (wide, high)), at)
        if t < 64:
            a = np.asarray(im).astype(np.float32)
            solid = a[..., 3] >= 92
            bright = a[..., 0] > 190
            out = np.zeros(a.shape, np.uint8)
            out[solid] = (64, 190, 240, 255)
            out[solid & bright] = (236, 252, 255, 255)
            im = Image.fromarray(out, "RGBA")
        else:
            im = inked(im)
        put(s, "shield", t, f, 0, im)
    return s


def portrait(c, t):
    """The head and its flame, cropped so that all of both fills the square."""
    src = load_render("icon_%d" % c)
    flames = [(x * src.width, y * src.height, r * src.width) for x, y, r in sparks.load("icon_%d" % c)]
    box = list(src.getchannel("A").point(lambda v: 255 if v > 96 else 0).getbbox())
    for x, y, r in flames:
        reach = 1.45 * r
        box = [min(box[0], x - reach), min(box[1], y - reach), max(box[2], x + reach), max(box[3], y + reach)]
    side = max(box[2] - box[0], box[3] - box[1]) * (1.08 if t >= 64 else 1.12)
    left = int(round((box[0] + box[2] - side) / 2.0))
    top = int(round((box[1] + box[3] - side) / 2.0))
    n = int(round(side))
    fitted = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    fitted.paste(src, (-left, -top))
    im = finish(resize(fitted, (t, t)), t)
    return burn(im, [(x - left, y - top, r) for x, y, r in flames], fitted, 11 + c, t >= 64)


def rendered_icons(t):
    s = blank_sheet("icons", t)
    for i in range(A["ART_ICONS"]):
        if i < A["ART_COLOURS"]:
            im = portrait(i, t)
        else:
            im = finish(resize(load_render("icon_%d" % i), (t, t)), t)
        put(s, "icons", t, i, 0, im)
    return s


def rendered_fx(t):
    s = blank_sheet("fx", t)
    for row in range(A["ART_FX_ROWS"]):
        for f in range(A["ART_FX_FRAMES"]):
            im = punch(resize(load_render("fx_%d_%d" % (row, f)), (t, t)), 1.06, 1.05, 50)
            if t >= 64:                 # it thins out as it goes
                fade = min(1.0, 1.55 - 1.15 * f / (A["ART_FX_FRAMES"] - 1.0))
                im = outline(im, 1.0, (54, 42, 52), 0.5)
                im.putalpha(im.getchannel("A").point(lambda v, k=fade: int(v * k)))
            else:
                im = hard_outline(im, (70, 54, 60))
            put(s, "fx", t, f, row, im)
    return s


def mark(look, colour, t):
    """One mark, out of its parts: a bomb's reach, what pierces, whose it is."""
    sizes = A["ART_MARK_SIZES"]
    if look >= 2 * sizes:
        name = ("scorch", "puff", "out_%d" % colour, "coming")[look - 2 * sizes]
        return finish(resize(load_render("mark_" + name), (t, t)), t, 1.2)
    names = ["rivets_%d" % colour]
    names += ["reach_%d" % (look % sizes)] if look % sizes else []
    names += ["arrow"] if look >= sizes else []
    out = Image.new("RGBA", (t, t), (0, 0, 0, 0))
    for name in names:
        out.alpha_composite(finish(resize(load_render("mark_" + name), (t, t)), t, 1.2))
    return out


def rendered_marks(t):
    s = blank_sheet("marks", t)
    for c in range(A["ART_COLOURS"]):
        for look in range(2 * A["ART_MARK_SIZES"] + 4):
            put(s, "marks", t, look, c, mark(look, c, t))
    return s


MAKE = {"tiles": rendered_tiles, "players": rendered_players, "bombs": rendered_bombs, "flame": flame.sheet,
        "powerups": rendered_powerups, "icons": rendered_icons, "fx": rendered_fx, "shield": rendered_shield,
        "bigbots": rendered_bigbots, "marks": rendered_marks, "moods": rendered_moods, "life": rendered_life}


def rendered_sheets(t):
    return {name: make(t) for name, make in MAKE.items()}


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


KEEP = 8.0              # how much worse than the nearest the colour to the left may be


def diffuse(img, palette):
    """Floyd-Steinberg to the shared palette, for the title. A dot stays with
    the colour to its left where that is nearly as good: the error is carried on
    all the same, and the rows pack to three quarters of the size."""
    want = np.asarray(img.convert("RGB")).tolist()
    h, w = len(want), len(want[0])
    flat = np.array(palette, float)
    flat[1] = 9e9                                               # the key
    colours, weigh = flat.tolist(), (2.0, 4.0, 3.0)
    idx, near = np.zeros((h, w), np.uint8), {}
    err = [[0.0] * 3 for _ in range(w + 2)]

    def off(v, i):
        return math.sqrt(sum(k * (a - b) ** 2 for k, a, b in zip(weigh, v, colours[i])))

    for y in range(h):
        below, last = [[0.0] * 3 for _ in range(w + 2)], None
        for x in range(w):
            v = [a + e for a, e in zip(want[y][x], err[x + 1])]
            key = tuple(int(a) >> 2 for a in v)
            if key not in near:
                near[key] = int((((flat - v) ** 2) * weigh).sum(axis=1).argmin())
            best = near[key]
            if last is not None and last != best and off(v, last) < off(v, best) + KEEP:
                best = last
            idx[y, x] = last = best
            for c in range(3):
                left = (v[c] - colours[best][c]) * 0.85         # less than all: no worms
                err[x + 2][c] += left * 7 / 16
                below[x][c] += left * 3 / 16
                below[x + 1][c] += left * 5 / 16
                below[x + 2][c] += left / 16
        err = below
    out = Image.fromarray(idx, "P")
    out.putpalette([v for c in palette for v in c])
    return out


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


def dusk(field):
    """The sky behind the title's garden: deep blue to a warm horizon, stars,
    and a soft light behind the logo."""
    w, h = field.size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    at = yy / h
    stops = ((0.0, (14, 16, 48)), (0.11, (40, 34, 96)), (0.19, (110, 62, 128)), (0.245, (236, 128, 100)),
             (1.0, (236, 128, 100)))
    sky = np.zeros((h, w, 3), np.float32)
    for k in range(3):
        sky[..., k] = np.interp(at, [s[0] for s in stops], [s[1][k] for s in stops])
    glow = np.exp(-(((xx - 0.45 * w) / (0.36 * w)) ** 2 + ((yy - 0.14 * h) / (0.13 * h)) ** 2))
    sky += glow[..., None] * (np.array((150, 100, 90), np.float32) * 0.75)
    img = Image.fromarray(np.clip(sky, 0, 255).astype(np.uint8), "RGB")
    d = ImageDraw.Draw(img, "RGBA")
    rnd = random.Random(9)
    u = w / 640.0
    for _ in range(90):
        x, y = rnd.uniform(0, w), rnd.uniform(0, 0.17 * h) ** 1.0
        r = u * rnd.choice((0.5, 0.7, 0.7, 1.0, 1.5))
        a = int(255 * max(0.25, 1.0 - y / (0.2 * h)))
        d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 244, 220, a))
    img = img.convert("RGBA")
    img.alpha_composite(field)
    return img


def title_field(change=None):
    """The title as modelled; with a change, the robots' parts rendered again
    (scene.py, TITLE_LIFE) are laid over it."""
    field = load_render("title")
    flames = sparks.load("title")
    for who in range(4) if change else ():
        name = "life_%s_%d" % (change, who)
        part = load_render(name)
        box = part.getbbox()
        field.paste(part.crop(box), box)
        flames[who] = sparks.load(name)[who]
    pic = dusk(field)
    for i, (x, y, r) in enumerate(flames):
        sparks.soft(pic, x * pic.width, y * pic.height, r * pic.width, 5 + i)
    return pic


def cells(pic, name):
    """The four robots' cells out of a title, side by side."""
    w, h = A[name + "_W"], A[name + "_H"]
    out = Image.new(pic.mode, (4 * w, h))
    if pic.mode == "P":
        out.putpalette(pic.getpalette())
    for k in range(4):
        x, y = A["%s_X%d" % (name, k)], A["%s_Y%d" % (name, k)]
        out.paste(pic.crop((x, y, x + w, y + h)), (k * w, 0))
    return out


def small_title(change=None):
    return punch(resize(title_field(change), (640, 416)), 1.06, 1.08, 70).convert("RGB")


def breath():
    """SDL's robots breathe on the title: a row for each frame."""
    rows = [cells(resize(title_field("breath%d" % f), (1280, 832)).convert("RGB"), "ART_TITLE_BREATH_SDL")
            for f in range(A["ART_TITLE_BREATHS"])]
    both = Image.new("RGB", (rows[0].width, len(rows) * rows[0].height))
    for f, row in enumerate(rows):
        both.paste(row, (0, f * row.height))
    both.save(os.path.join(GFX, "sdl", "titlebreath.bmp"))


# the tufts of ART_TITLE_WIND_SDL: the middle of each one's foot, in the window
TUFTS = ((18, 690), (8, 703), (22, 701), (24, 709), (41, 701), (55, 692),
         (142, 695), (110, 706), (104, 711), (155, 716), (403, 702), (392, 708), (399, 709),
         (910, 696), (912, 708), (901, 721), (932, 725), (1137, 697), (1115, 708), (1126, 725), (1157, 727), (1125, 733),
         (1177, 666), (1183, 674), (1208, 660))


def wind():
    """The grass and the stars of SDL's title, out of the title: blades lean
    from the foot up, the ground behind them stays."""
    title = np.asarray(Image.open(os.path.join(GFX, "sdl", "title.bmp")).convert("RGB")).astype(float)
    n, w, h = (A["ART_TITLE_WIND_SDL_" + k] for k in ("COUNT", "W", "H"))
    m, sw, sh = (A["ART_TITLE_STAR_SDL_" + k] for k in ("COUNT", "W", "H"))
    out = Image.new("RGB", (max(n * w, m * sw), 2 * h + 2 * sh))
    high, tall = title.shape[:2]
    yy, xx = np.mgrid[0:high, 0:tall].astype(float)
    for f, tip in enumerate((2.5, 5.0)):
        lean = np.zeros((high, tall))
        for x, y in TUFTS:
            up = np.clip((y + 1 - yy) / 11.0, 0, None)
            side = np.clip((11 - np.abs(xx - x - tip * up / 2)) / 4.0, 0, 1)
            lean = np.maximum(lean, tip * np.minimum(up, 1) ** 1.3 * side * np.clip((1.7 - up) / 0.5, 0, 1))
        for k in range(n):          # still at a cell's edge, so that no seam shows
            x, y = A["ART_TITLE_WIND_SDL_X%d" % k], A["ART_TITLE_WIND_SDL_Y%d" % k]
            cx, cy = np.mgrid[0:h, 0:w][::-1]
            edge = np.minimum(np.minimum(cx, w - 1 - cx), np.minimum(cy, h - 1 - cy))
            lean[y:y + h, x:x + w] *= np.clip(edge / 5.0, 0, 1)
        x0 = np.clip(xx - lean, 0, tall - 1.001)
        a, r = x0.astype(int), (x0 % 1)[..., None]
        rows = yy.astype(int)
        blown = Image.fromarray(np.clip(title[rows, a] * (1 - r) + title[rows, a + 1] * r + 0.5, 0, 255).astype(np.uint8))
        for k in range(n):
            x, y = A["ART_TITLE_WIND_SDL_X%d" % k], A["ART_TITLE_WIND_SDL_Y%d" % k]
            out.paste(blown.crop((x, y, x + w, y + h)), (k * w, f * h))
    for k in range(m):
        x, y = A["ART_TITLE_STAR_SDL_X%d" % k], A["ART_TITLE_STAR_SDL_Y%d" % k]
        cell = title[y:y + sh, x:x + sw]
        sky = np.median(cell.reshape(-1, 3), axis=0)
        dy, dx = np.abs(np.mgrid[0:sh, 0:sw] - np.array([sh // 2, sw // 2])[:, None, None])
        far = np.maximum(dx, dy)
        rays = np.where(np.minimum(dx, dy) == 0, np.clip(1 - far / 7.0, 0, 1), 0) + np.where((dx == 1) & (dy == 1), 0.5, 0)
        glow = np.clip(rays + 0.22 * np.clip(1 - np.hypot(dx, dy) / 7, 0, 1), 0, 1)[..., None]
        near = np.clip((7.5 - np.hypot(dx, dy)) / 2, 0, 1)[..., None]
        for f, pic in enumerate((cell + (np.array([255, 250, 235.0]) - cell) * glow, cell + (sky - cell) * 0.65 * near)):
            out.paste(Image.fromarray(np.clip(pic + 0.5, 0, 255).astype(np.uint8)), (k * sw, 2 * h + f * sh))
    out.save(os.path.join(GFX, "sdl", "titlewind.bmp"))


def titles(palette):
    """The title, and what its robots do on it."""
    def save(change, name, cut):
        pic = resize(title_field(change), (1280, 832)).convert("RGB")
        (cells(pic, cut) if cut else pic).save(os.path.join(GFX, "sdl", name + ".bmp"))

    save(None, "title", None)
    save("blink", "titlelife", "ART_TITLE_LIFE_SDL")
    breath()
    wind()
    diffuse(small_title(), palette).save(os.path.join(GFX, "colour", "title.png"))
    cells(diffuse(small_title("blink"), palette), "ART_TITLE_LIFE_COLOUR").save(os.path.join(GFX, "colour", "titlelife.png"))


def some(names):
    """These sheets alone, in the palette the other colour sheets already have,
    so that nothing else changes. Their renders are enough for it. The last step
    of build.sh makes every sheet so, in the palette as the menus left it: the
    same command gives the same file at any time."""
    raw = Image.open(os.path.join(GFX, "colour", "players.png")).getpalette()
    raw += [0] * (768 - len(raw))
    palette = [tuple(raw[i:i + 3]) for i in range(0, 768, 3)]
    for name in names:
        if name == "title":
            titles(palette)
            continue
        if name == "titlebreath":
            breath()
            continue
        if name == "titlewind":     # out of the title there is
            wind()
            continue
        soft, hard = os.path.join(GFX, "sdl", name + ".bmp"), os.path.join(GFX, "colour", name + ".png")
        sdl, col = MAKE[name](64), to_indexed(MAKE[name](32), palette, 10.0 if name in ("tiles", "life") else 0.0)
        if name == "tiles":         # the falling mark is a piece of the menus' (ui/): it stays
            x = A["ART_TILE_FALLING"]
            sdl.paste(Image.open(soft).convert("RGBA").crop((x * 64, 0, x * 64 + 64, THEMES * 64)), (x * 64, 0))
            col.paste(Image.open(hard).crop((x * 32, 0, x * 32 + 32, THEMES * 32)), (x * 32, 0))
        write_bmp(soft, sdl)
        col.save(hard)


def fewer(img, bits=6):
    """The same picture packed smaller: this many bits a colour and for the
    alpha (with 4 a soft shadow shows rings), nothing where nothing is seen."""
    a = np.asarray(img.convert("RGBA")).astype(int)
    top = (1 << bits) - 1
    a = (a * top + 127) // 255 * 255 // top
    a[a[..., 3] == 0] = 0
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def folded(sheet, cell, across):
    """A sheet's cells one after the other in rows of `across`."""
    (w, h), cols = cell, sheet.width // cell[0]
    n = cols * (sheet.height // h)
    out = Image.new("RGBA", (across * w, -(-n // across) * h))
    for k in range(n):
        x, y = k % cols * w, k // cols * h
        out.paste(sheet.crop((x, y, x + w, y + h)), (k % across * w, k // across * h))
    return out


def big_set(maps):
    """128 pixels a cell for large screens, from the same renders. No sheet is
    wider or higher than 2048: one a map, one a robot (artdefs.h, ART_128_*)."""
    t = 128
    where = os.path.join(GFX, "sdl128")
    os.makedirs(where, exist_ok=True)

    def save(name, img, cell, across):
        write_bmp(os.path.join(where, name + ".bmp"), fewer(folded(img, cell, across)))

    # laid out as at 64 (the podium's robots, the title and the menus have no larger one)
    for name in ("flame", "moods", "bombs", "powerups", "shield", "fx", "marks", "life", "icons"):
        img = MAKE[name](t)
        assert max(img.size) <= 2048, name
        write_bmp(os.path.join(where, name + ".bmp"), fewer(img))
    tiles, bots = rendered_tiles(t), rendered_players(t)
    # the mark on the next wall to fall: ui.sh render tools/art/out/ui128 falling 4
    mark = Image.open(os.path.join(os.path.dirname(RENDERS), "ui128", "render", "falling.png")).convert("RGBA")
    for m in range(THEMES):
        tiles.paste(mark, (A["ART_TILE_FALLING"] * t, m * t))
    for m in maps:
        save("tiles%d" % m, tiles.crop((0, m * t, tiles.width, m * t + t)), (t, t), A["ART_128_TILES_ACROSS"])
    high = A["ART_POSE_ROWS"] * t * 3 // 2
    for c in range(A["ART_COLOURS"]):
        save("players%d" % c, bots.crop((0, c * high, bots.width, c * high + high)), (t, t * 3 // 2), A["ART_128_POSES_ACROSS"])


def se_sheets():
    for name, img in se_art.sheets().items():
        img.save(os.path.join(GFX, "se", name + ".png"), optimize=True)
    se_art.off_signs()
    se_art.off_maps()
    se_art.empty_cup()
    se_art.gifts()
    se_art.tags()
    window = (A["ART_SE_WIN_W"], A["ART_SE_WIN_H"])
    se_pics.title(window).save(os.path.join(GFX, "se", "title.png"), optimize=True)
    se_pics.title_life(window).save(os.path.join(GFX, "se", "titlelife.png"), optimize=True)


def main():
    for sub in ("sdl", "colour", "se"):
        os.makedirs(os.path.join(GFX, sub), exist_ok=True)

    sdl = rendered_sheets(64)
    for name, img in sdl.items():
        write_bmp(os.path.join(GFX, "sdl", name + ".bmp"), img)

    col = rendered_sheets(32)
    pic = small_title()
    palette = make_palette(col, [pic])
    for name, img in col.items():
        to_indexed(img, palette, 10.0 if name in ("tiles", "life") else 0.0).save(os.path.join(GFX, "colour", name + ".png"))
    titles(palette)

    se_sheets()


if __name__ == "__main__":
    if sys.argv[1:] == ["--se"]:
        se_sheets()
    elif sys.argv[1:2] == ["--128"]:
        big_set([int(m) for m in sys.argv[2:]] or range(THEMES))
    elif sys.argv[1:] == ["--again"]:
        some(list(MAKE) + ["title"])
    elif sys.argv[1:]:
        some(sys.argv[1:])
    else:
        main()
