"""
Flame pieces, computed rather than rendered so that they join without a seam:
every edge that touches a neighbour has the same cross-section, because the
ripple along an arm repeats exactly once per tile.
"""
import numpy as np
from PIL import Image

from common import A, blank_sheet, put

# half width of an arm (tiles), per animation frame: burst, burn loop, die
WIDTH = [0.20, 0.36, 0.44, 0.39, 0.43, 0.38, 0.36, 0.34]
# depth thresholds (0 = outer edge, 1 = middle) and their colours
BANDS = [(0.00, (196, 30, 10)), (0.14, (242, 84, 8)), (0.34, (255, 152, 12)),
         (0.54, (255, 214, 40)), (0.76, (255, 250, 190))]
# the two dying frames: the same outline, so the deadly tile stays covered,
# turning to smoke with a fading core
SMOKE = [[(0.00, (84, 60, 66)), (0.14, (128, 96, 96)), (0.40, (172, 140, 134)),
          (0.62, (240, 120, 30)), (0.84, (255, 200, 80))],
         [(0.00, (90, 86, 104)), (0.14, (126, 122, 140)), (0.40, (160, 156, 174)),
          (0.70, (192, 188, 204))]]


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
    tip = [0.66, 0.82, 0.93, 0.89, 0.92, 0.86, 0.84, 0.80][frame]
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
    die = frame - A["ART_FLAME_DIE"]
    for level, col in (SMOKE[die] if die >= 0 else BANDS):
        rgba[d > level] = col + (255,)
    if soft:
        # a faint glow outside the outer band, for the tier with real alpha
        glow = np.clip((d + 0.35) / 0.35, 0, 1) * (d <= 0)
        rgba[d <= 0, :3] = (255, 110, 20) if die < 0 else (90, 70, 80)
        rgba[d <= 0, 3] = (glow * 110)[d <= 0]
    img = rgba.reshape(t, ss, t, ss, 4)
    alpha = img[..., 3].mean((1, 3))
    rgb = (img[..., :3] * img[..., 3:]).mean((1, 3)) / np.maximum(alpha[..., None], 1e-3) * 1.0
    out = np.dstack([rgb, alpha])
    if not soft:
        out[..., 3] = np.where(alpha >= 128, 255, 0)
    return Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGBA")


def sheet(t, mode):
    s = blank_sheet("flame", t)
    for f in range(A["ART_FLAME_FRAMES"]):
        for p in range(A["ART_FLAME_PIECES"]):
            c = colour_cell(p, f, t, soft=(mode == "soft"))
            put(s, "flame", t, p, f, c)
    return s
