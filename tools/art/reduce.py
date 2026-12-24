"""
reduce.py -- turn the supersampled renders into the three tiers.

  resources/gfx/sdl/*.bmp      64 px, 32-bit with alpha
  resources/gfx/colour/*.png   32 px, the shared 8-bit palette, magenta = clear
  resources/gfx/se/*.png       24 px, one bit (drawn by script: se_art.py, se_actors.py)
"""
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
from common import (A, GFX, SHEET_ORDER, big_scale, blank_sheet, dilate, load_render, player_put, put,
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
        for f in range(A["ART_CRUMBLE_FRAMES"]):
            im = resize(load_render("crumble_%d_%d" % (th, f)), (t, t))
            im = outline(punch(im), 1.0, strength=0.7) if soft else hard_outline(punch(im))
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
    k, kx, dx, oy = _fitted[c, pose]
    src, w, h, flames = actor_render("actor_%d_%02d" % (c, pose))
    big = resize(src, (int(round(src.width * kx)), int(round(src.height * k))))
    left, top = int(round((w - big.width) / 2.0 + dx)), int(round(oy))
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.paste(big, (left, top))
    # a flame that would leave the cell burns at its edge instead
    edge = w / 16.0             # clear of the cell's sides and top
    return out, [(min(max(left + x * kx, r * k + edge), w - r * k - edge), max(top + y * k, 1.6 * r * k + edge), r * k)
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
                im = outline(punch(im, 1.08, 1.08, 50), 1.4)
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


def rendered_shield(t):
    """SDL keeps the soft glass. Colour classic has no translucency: only what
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


def flat_icon(kind, t):
    """The trophy and the computer player: flat, bold shapes on a 24-unit grid,
    which stay readable at the size the panels draw them."""
    n = t * 8
    im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    u = n / 24.0
    ink = (24, 18, 40, 255)

    def q(*v):
        return [c * u for c in v]

    def rect(x0, y0, x1, y1, col, r=0.6):
        d.rounded_rectangle(q(x0, y0, x1, y1), radius=r * u, fill=col)

    def poly(pts, col):
        d.polygon([(x * u, y * u) for x, y in pts], fill=col)

    if kind == "trophy":
        gold, light, dark = (248, 184, 32, 255), (255, 232, 130, 255), (188, 116, 16, 255)
        for x0, a0, a1 in ((1.5, 60, 290), (14.0, 250, 120)):
            d.arc(q(x0, 3.0, x0 + 8.5, 11.5), a0, a1, fill=gold, width=int(2.2 * u))
        poly([(5.5, 3), (18.5, 3), (17.6, 9), (15, 12.6), (13, 13.6), (11, 13.6), (9, 12.6), (6.4, 9)], gold)
        poly([(14.5, 4), (18.3, 4), (17.4, 9), (14.6, 12.4)], dark)
        rect(4.5, 1.5, 19.5, 4.2, light, 1.0)
        rect(7.6, 5.0, 9.6, 10.4, light, 1.0)
        rect(10.4, 13, 13.6, 17.4, dark, 0.2)
        rect(10.4, 13, 12.0, 17.4, gold, 0.2)
        rect(7.0, 16.8, 17.0, 19.2, gold)
        rect(5.0, 18.8, 19.0, 22.6, (120, 66, 30, 255), 0.8)
        rect(9.0, 20.0, 15.0, 21.4, light, 0.3)
    else:                       # a robot head with an antenna
        shell, shade = (232, 240, 255, 255), (150, 168, 210, 255)
        rect(10.9, 3.5, 13.1, 8, shade, 0.2)
        d.ellipse(q(9.2, 0.8, 14.8, 6.4), fill=(255, 92, 60, 255))
        for x in (1.2, 19.3):
            rect(x, 11, x + 3.5, 17.5, (255, 196, 48, 255), 1.0)
        rect(3.6, 7, 20.4, 22.4, shell, 3.5)
        rect(3.6, 19, 20.4, 22.4, shade, 2.0)
        for x in (6.0, 13.2):
            d.ellipse(q(x, 10.2, x + 4.8, 15.4), fill=ink)
            d.ellipse(q(x + 1.0, 11.0, x + 2.6, 12.6), fill=(90, 230, 255, 255))
        rect(8, 17, 16, 18.8, ink, 0.6)
    im = resize(im, (t, t))
    return outline(im, 1.4) if t >= 64 else hard_outline(im)


def rendered_icons(t):
    s = blank_sheet("icons", t)
    for i in range(A["ART_ICONS"]):
        if i < A["ART_COLOURS"]:
            im = portrait(i, t)
        elif i in (A["ART_ICON_TROPHY"], A["ART_ICON_BOT"]):
            im = flat_icon("trophy" if i == A["ART_ICON_TROPHY"] else "bot", t)
        else:
            im = finish(resize(load_render("icon_%d" % i), (t, t)), t)
        put(s, "icons", t, i, 0, im)
    return s


# (light, dark) of a theme's smoke and chips: garden, factory, ice
SMOKE_COLOURS = (((164, 158, 178), (104, 98, 116)), ((132, 122, 112), (62, 56, 58)),
                 ((244, 250, 255), (180, 208, 232)))
CHIP_COLOURS = (((226, 164, 92), (150, 96, 52)), ((88, 190, 140), (36, 104, 80)),
                ((214, 248, 255), (78, 196, 224)))


# effects are flat shapes, drawn at four times the size and averaged down
def fx_frame(kind, f, n, theme=0):
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    u = f / (A["ART_FX_FRAMES"] - 1.0)
    rng = np.random.RandomState(40 + kind)

    def disc(x, y, r, col):
        if r > 0.004:
            d.ellipse([(x - r) * n, (y - r) * n, (x + r) * n, (y + r) * n], fill=col)

    fade = int(255 * min(1.0, 1.6 - 1.45 * u))
    if kind == A["ART_FX_DUST"]:
        for side in (-1, 1):
            for j in range(3):
                x = 0.5 + side * (0.10 + (0.16 + 0.07 * j) * u)
                y = 0.84 - 0.05 * j - 0.10 * u * j
                r = (0.11 - 0.02 * j) * (0.55 + 0.9 * u) * (1.0 - 0.6 * u * u)
                disc(x, y, r, (214, 200, 176, fade))
                disc(x - 0.02, y - 0.02, r * 0.62, (244, 236, 218, fade))
    elif kind == A["ART_FX_PICKUP"]:
        for j in range(7):
            a = j * 2 * np.pi / 7 + 0.3
            rr = 0.10 + 0.34 * u
            x, y = 0.5 + rr * np.cos(a), 0.5 + rr * np.sin(a) - 0.08 * u
            s = (0.11 if j % 2 else 0.075) * (1.0 - 0.75 * u)
            pts = []
            for k in range(8):
                ss = s if k % 2 == 0 else s * 0.28
                pts.append(((x + ss * np.cos(k * np.pi / 4)) * n, (y + ss * np.sin(k * np.pi / 4)) * n))
            d.polygon(pts, fill=(255, 230, 90, fade) if j % 2 else (255, 255, 255, fade))
        if f < 2:
            disc(0.5, 0.5, 0.13 - 0.05 * f, (255, 255, 236, 230))
    elif kind == A["ART_FX_SMOKE"]:
        for j in range(5):
            x = 0.5 + (j - 2) * 0.14 + 0.05 * np.sin(j * 2.1 + f)
            y = 0.62 - 0.36 * u - 0.10 * (j % 2)
            r = (0.17 - 0.012 * j) * (0.75 + 0.5 * u) * (1.0 - 0.75 * u * u)
            al = int(225 * (1.0 - 0.7 * u))
            light, dark = SMOKE_COLOURS[theme]
            disc(x, y, r, dark + (al,))
            disc(x - 0.03, y - 0.03, r * 0.65, light + (al,))
    else:
        for j in range(8):
            a = -np.pi * (0.08 + 0.84 * rng.rand())
            v = 0.30 + 0.22 * rng.rand()
            x = 0.5 + np.cos(a) * v * u * 1.3
            y = 0.62 + np.sin(a) * v * u * 1.6 + 0.62 * u * u
            s = (0.055 + 0.04 * rng.rand()) * (1.0 - 0.5 * u)
            spin = rng.rand() * 6 + u * (6 if j % 2 else -6)
            pts = [((x + s * (1 + 0.4 * (k % 2)) * np.cos(spin + k * np.pi / 2)) * n,
                    (y + s * (1 + 0.4 * (k % 2)) * np.sin(spin + k * np.pi / 2)) * n) for k in range(4)]
            d.polygon(pts, fill=CHIP_COLOURS[theme][0 if j % 2 else 1] + (fade,))
    return img


def rendered_fx(t):
    s = blank_sheet("fx", t)
    rows = [(A["ART_FX_DUST"], 0), (A["ART_FX_PICKUP"], 0)]
    rows += [(A[k], theme) for k in ("ART_FX_SMOKE", "ART_FX_CHIPS")
             for theme in range(A["ART_THEMES"])]
    for row, (k, theme) in enumerate(rows):
        for f in range(A["ART_FX_FRAMES"]):
            im = resize(fx_frame(k, f, t * 4, theme), (t, t))
            if t < 64:
                im = hard_outline(im, (70, 54, 60))
            put(s, "fx", t, f, row, im)
    return s


def rendered_sheets(t):
    return {
        "tiles": rendered_tiles(t),
        "players": rendered_players(t),
        "bombs": rendered_bombs(t),
        "flame": flame.sheet(t, "soft" if t >= 64 else "hard"),
        "powerups": rendered_powerups(t),
        "icons": rendered_icons(t),
        "fx": rendered_fx(t),
        "shield": rendered_shield(t),
        "bigbots": rendered_bigbots(t),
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


def players_only():
    """The robots in play alone, in the palette the other colour sheets already
    have (with the shield that goes round them), so that nothing else changes."""
    write_bmp(os.path.join(GFX, "sdl", "players.bmp"), rendered_players(64))
    write_bmp(os.path.join(GFX, "sdl", "shield.bmp"), rendered_shield(64))
    path = os.path.join(GFX, "colour", "players.png")
    raw = Image.open(path).getpalette()
    raw += [0] * (768 - len(raw))
    palette = [tuple(raw[i:i + 3]) for i in range(0, 768, 3)]
    to_indexed(rendered_players(32), palette).save(path)
    to_indexed(rendered_shield(32), palette).save(os.path.join(GFX, "colour", "shield.png"))


def main():
    for sub in ("sdl", "colour", "se"):
        os.makedirs(os.path.join(GFX, sub), exist_ok=True)

    title = dusk(load_render("title"))
    for i, (x, y, r) in enumerate(sparks.load("title")):
        sparks.soft(title, x * title.width, y * title.height, r * title.width, 5 + i)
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

    se = se_art.sheets()
    for name, img in se.items():
        img.save(os.path.join(GFX, "se", name + ".png"), optimize=True)
    size = (A["ART_SE_WIN_W"], A["ART_SE_WIN_H"])
    se_pics.title(size).save(os.path.join(GFX, "se", "title.png"), optimize=True)
    se_pics.backdrop(size).save(os.path.join(GFX, "se", "backdrop.png"), optimize=True)


if __name__ == "__main__":
    players_only() if sys.argv[1:] == ["--players"] else main()
