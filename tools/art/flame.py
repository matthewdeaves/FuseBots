"""
Flame pieces, computed rather than rendered so that they join without a seam:
every edge that touches a neighbour has the same cross-section, because the
ripple along an arm repeats exactly once per tile.
"""
import numpy as np
from PIL import Image

from common import A, blank_sheet, put

# half width of an arm (tiles), per animation frame
WIDTH = [0.30, 0.43, 0.39, 0.25]
# depth thresholds (0 = outer edge, 1 = middle) and their colours
BANDS = [(0.00, (196, 30, 10)), (0.14, (242, 84, 8)), (0.34, (255, 152, 12)),
         (0.54, (255, 214, 40)), (0.76, (255, 250, 190))]


def ripple(u, frame):
    p = frame * 1.7
    return (0.085 * np.sin(2 * np.pi * u * 2 + p) + 0.055 * np.sin(2 * np.pi * u * 3 - p * 1.3)
            + 0.04 * np.sin(2 * np.pi * u * 5 + p * 2.1))


def arm(x, y, frame):
    """Depth of a horizontal arm; above 0 is inside."""
    w = WIDTH[frame] * (1.0 + ripple(x, frame) + 0.5 * ripple(x + y * 0.5, frame + 2) * (np.abs(y - 0.5) > 0.12))
    return 1.0 - np.abs(y - 0.5) / w


def end_right(x, y, frame):
    """An arm coming in from the left and ending in a rounded, licking tip."""
    body = arm(x, y, frame)
    tip = [0.72, 0.93, 0.90, 0.68][frame]
    start = 0.45
    k = np.clip((x - start) / (tip - start), 0, None)
    lick = 0.09 * np.sin((y - 0.5) * 28 + frame * 2.0) * k
    taper = np.sqrt(np.clip(1.0 - np.clip(k + lick, 0, None) ** 2, 0, 1))
    w = WIDTH[frame] * (1.0 + ripple(x, frame)) * taper
    return np.where(w > 1e-3, 1.0 - np.abs(y - 0.5) / np.maximum(w, 1e-3), -1.0)


def centre(x, y, frame):
    d = np.maximum(arm(x, y, frame), arm(y, x, frame))
    r = np.hypot(x - 0.5, y - 0.5)
    ang = np.arctan2(y - 0.5, x - 0.5)
    rad = min(0.47, WIDTH[frame] * 1.22) * (1.0 + 0.08 * np.sin(ang * 8 + frame * 2.2))
    # the bulb fades out before the tile edge, so the edges stay those of an arm
    fade = np.clip((0.5 - np.maximum(np.abs(x - 0.5), np.abs(y - 0.5))) / 0.06, 0, 1)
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
        return end_right(1 - x, y, frame)
    if piece == A["ART_FLAME_END_D"]:
        return end_right(y, x, frame)
    return end_right(1 - y, x, frame)


def grid(n):
    c = (np.arange(n) + 0.5) / n
    return np.meshgrid(c, c)


def colour_cell(piece, frame, t, ss=4, soft=False):
    x, y = grid(t * ss)
    d = depth(piece, x, y, frame)
    rgba = np.zeros((t * ss, t * ss, 4), np.float32)
    for level, col in BANDS:
        rgba[d > level] = col + (255,)
    if soft:
        # a faint glow outside the outer band, for the tier with real alpha
        glow = np.clip((d + 0.35) / 0.35, 0, 1) * (d <= 0)
        rgba[d <= 0, :3] = (255, 110, 20)
        rgba[d <= 0, 3] = (glow * 110)[d <= 0]
    img = rgba.reshape(t, ss, t, ss, 4)
    alpha = img[..., 3].mean((1, 3))
    rgb = (img[..., :3] * img[..., 3:]).mean((1, 3)) / np.maximum(alpha[..., None], 1e-3) * 1.0
    out = np.dstack([rgb, alpha])
    if not soft:
        out[..., 3] = np.where(alpha >= 128, 255, 0)
    return Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGBA")


def mono_cell(piece, frame, t):
    """1-bit: black rim, white body, a dotted middle ring and a white heart."""
    x, y = grid(t)
    d = depth(piece, x, y, frame)
    inside = d > 0.02
    yy, xx = np.mgrid[0:t, 0:t]
    black = inside & (d <= 0.30)
    black |= (d > 0.42) & (d <= 0.66) & (((xx + yy + frame) % 2) == 0)
    out = np.zeros((t, t, 4), np.uint8)
    out[inside] = (255, 255, 255, 255)
    out[black] = (0, 0, 0, 255)
    return Image.fromarray(out, "RGBA")


def sheet(t, mode):
    s = blank_sheet("flame", t)
    for f in range(A["ART_FLAME_FRAMES"]):
        for p in range(A["ART_FLAME_PIECES"]):
            if mode == "mono":
                c = mono_cell(p, f, t)
            else:
                c = colour_cell(p, f, t, soft=(mode == "soft"))
            put(s, "flame", t, p, f, c)
    return s
