"""
The shape of the flame, and its sheets. effects.py models each piece in Blender
over depth() below, so that they join without a seam: every edge that touches a
neighbour has the same cross-section, because the ripple along an arm repeats
exactly once per tile. The same depth cuts the pictures out: what is drawn is
what kills.
"""
import numpy as np
from PIL import Image

from common import A, blank_sheet, load_render, put

# half width of an arm (tiles), per animation frame: burst, burn loop, die.
# It kills from the first to the last, so none is much thinner than another.
WIDTH = [0.40, 0.42, 0.44, 0.39, 0.43, 0.40, 0.38]
# the ramp from the outer edge (0) to the middle (1): kept exact in the palette
BANDS = [(0.00, (196, 30, 10)), (0.14, (242, 84, 8)), (0.34, (255, 152, 12)),
         (0.54, (255, 214, 40)), (0.76, (255, 250, 190))]


def ripple(u, frame):
    p = frame * 1.7
    return (0.085 * np.sin(2 * np.pi * u * 2 + p) + 0.055 * np.sin(2 * np.pi * u * 3 - p * 1.3)
            + 0.04 * np.sin(2 * np.pi * u * 5 + p * 2.1))


def lumps(u, v, frame):
    """Tongues of fire in it, 0 to 1: like ripple(), once per tile along u."""
    p, w = frame * 1.7, np.sqrt((v - 0.5) ** 2 + 0.004)
    a = np.sin(2 * np.pi * (u * 2 - 1.5 * w + 0.12 * np.sin(2 * np.pi * u + v * 9 + p)) + p * 1.9)
    b = np.sin(2 * np.pi * (u * 3 + 1.1 * w) - p * 2.3 + v * 13)
    return 0.5 + 0.3 * a + 0.2 * b


def arm_width(x, y, frame):
    return WIDTH[frame] * (1.0 + ripple(x, frame) + 0.5 * ripple(x + y * 0.5, frame + 2) * (np.abs(y - 0.5) > 0.12))


def arm(x, y, frame):
    """Depth of a horizontal arm; above 0 is inside."""
    return 1.0 - np.abs(y - 0.5) / arm_width(x, y, frame)


def end_right(x, y, frame, along=None):
    """An arm coming in from the left and ending in a rounded, licking tip.
    along: where in the tile it is, if x is counted from the other side."""
    along = x if along is None else along
    tip = [0.84, 0.88, 0.93, 0.89, 0.92, 0.87, 0.86][frame]
    start = 0.45
    k = np.clip((x - start) / (tip - start), 0, None)
    lick = 0.09 * np.sin((y - 0.5) * 28 + frame * 2.0) * k
    taper = np.sqrt(np.clip(1.0 - np.clip(k + lick, 0, None) ** 2, 0, 1))
    w = arm_width(along, y, frame) * taper
    return np.where(w > 1e-3, 1.0 - np.abs(y - 0.5) / np.maximum(w, 1e-3), -1.0)


def centre(x, y, frame):
    d = np.maximum(arm(x, y, frame), arm(y, x, frame))
    r = np.hypot(x - 0.5, y - 0.5)
    ang = np.arctan2(y - 0.5, x - 0.5)
    rad = min(0.47, WIDTH[frame] * 1.22) * (1.0 + 0.08 * np.sin(ang * 8 + frame * 2.2))
    # the bulb fades out before the tile edge, so the edges stay those of an arm
    fade = np.clip((0.5 - np.maximum(np.abs(x - 0.5), np.abs(y - 0.5))) / 0.14, 0, 1)
    fade = fade * fade * (3 - 2 * fade)         # and with no crease
    bulb = (1.0 - r / rad) * 1.35
    return np.where(fade > 0, np.maximum(d, bulb * fade + d * (1 - fade)), d)


def depth(piece, x, y, frame):
    if piece == A["ART_FLAME_CENTRE"]:
        return centre(x, y, frame)
    if piece == A["ART_FLAME_H"]:
        return arm(x, y, frame)
    if piece == A["ART_FLAME_V"]:
        return arm(y, x, frame)
    if piece == A["ART_FLAME_END_R"]:
        return end_right(x, y, frame)
    if piece == A["ART_FLAME_END_L"]:
        return end_right(1 - x, y, frame, x)
    if piece == A["ART_FLAME_END_D"]:
        return end_right(y, x, frame)
    return end_right(1 - y, x, frame, y)


def grid(n):
    c = (np.arange(n) + 0.5) / n
    return np.meshgrid(c, c)


def cell_alpha(piece, frame, n, ss=4):
    """How much of each of n x n pixels the flame covers, and its depth there."""
    x, y = grid(n * ss)
    d = depth(piece, x, y, frame).reshape(n, ss, n, ss)
    return (d > 0).mean((1, 3)), d.mean((1, 3))


def room(piece, n):
    """1, and to 0 at the sides that no other piece goes on from: the glow is
    gone before the cell ends."""
    k = [np.clip((0.5 - np.abs(c - 0.5)) / 0.16, 0, 1) for c in grid(n)]
    k = [c * c * (3 - 2 * c) for c in k]
    if piece == A["ART_FLAME_CENTRE"]:
        return np.maximum(*k)
    return k[0] if piece in (A["ART_FLAME_V"], A["ART_FLAME_END_U"], A["ART_FLAME_END_D"]) else k[1]


def finished(piece, frame, t, picture):
    """One cell: effects.py's picture, cut along the outline that kills."""
    k = picture.width // t
    if picture.width % t:           # 128 from a render of 192
        k += 1
        picture = picture.resize((t * k, t * k), Image.LANCZOS)
    rgb = np.asarray(picture.convert("RGB")).astype(np.float32).reshape(t, k, t, k, 3)
    cover = cell_alpha(piece, frame, t * k, 2)[0].reshape(t, k, t, k)
    alpha = cover.mean((1, 3))
    out = np.zeros((t, t, 4), np.float32)
    # averaged in a box, not a wider filter: a cell must not look past its edge
    out[..., :3] = (rgb * cover[..., None]).sum((1, 3)) / np.maximum(cover.sum((1, 3)), 1e-3)[..., None]
    if t < 64:
        out[..., 3] = np.where(alpha >= 0.5, 255, 0)
        return Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGBA")
    # a faint glow outside, for the tier with real alpha
    d = cell_alpha(piece, frame, t)[1]
    glow = np.clip((d + 0.35) / 0.35, 0, 1) * 110 / 255 * room(piece, t)
    a = alpha + glow * (1 - alpha)
    out[..., :3] = (out[..., :3] * alpha[..., None] + np.array((255, 110, 20)) * (glow * (1 - alpha))[..., None]) / np.maximum(a, 1e-3)[..., None]
    out[..., 3] = a * 255
    return Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGBA")


def sheet(t):
    s = blank_sheet("flame", t)
    for f in range(A["ART_FLAME_FRAMES"]):
        for p in range(A["ART_FLAME_PIECES"]):
            put(s, "flame", t, p, f, finished(p, f, t, load_render("flame_%d_%d" % (p, f))))
    return s
