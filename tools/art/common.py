"""Paths, the sheet layout (read from include/artdefs.h) and small image helpers."""
import os
import re

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RENDERS = os.path.join(ROOT, "tools", "art", "out", "render")
GFX = os.path.join(ROOT, "resources", "gfx")
SFX = os.path.join(ROOT, "resources", "sfx")


def artdefs():
    text = open(os.path.join(ROOT, "include", "artdefs.h")).read()
    return {m.group(1): int(m.group(2))
            for m in re.finditer(r"#define[ \t]+(ART_\w+)[ \t]+\(?(-?\d+)\b", text)}


A = artdefs()
TILE_COLS = A["ART_TILE_COLS"]
THEMES = A["ART_THEMES"]
POSES = A["ART_POSES"]
COLOURS = A["ART_COLOURS"]

# name -> (cell width, cell height) in tiles, columns, rows
SHEETS = {
    "tiles": (1, 1.0, TILE_COLS, THEMES),
    "players": (1, 1.5, A["ART_POSE_COLS"], COLOURS * A["ART_POSE_ROWS"]),
    "bombs": (1, 1.0, A["ART_BOMB_FRAMES"], 1),
    "flame": (1, 1.0, A["ART_FLAME_PIECES"], A["ART_FLAME_FRAMES"]),
    "powerups": (1, 1.0, A["ART_POWER_TYPES"], A["ART_POWER_FRAMES"]),
    "icons": (1, 1.0, A["ART_ICONS"], 1),
    "fx": (1, 1.0, A["ART_FX_FRAMES"], A["ART_FX_ROWS"]),
    "shield": (1, 1.5, A["ART_SHIELD_FRAMES"], 1),
    "bigbots": (1, 1.5, A["ART_BIG_COLS"], COLOURS),       # times big_scale()
    "life": (1, 1.0, A["ART_LIFE_FRAMES"], THEMES),
    "moods": (1, 1.5, A["ART_MOOD_COLS"], COLOURS),
    "marks": (1, 1.0, 2 * A["ART_MARK_SIZES"] + 4, COLOURS),
}
# the order is the game's sheet number; fx and shield came later and take the
# next free resource ids (resources.py)
SHEET_ORDER = ["tiles", "players", "bombs", "flame", "powerups", "icons", "fx", "shield", "marks"]


def player_put(sheet, t, colour, pose, cell):
    put(sheet, "players", t, pose % A["ART_POSE_COLS"],
        colour * A["ART_POSE_ROWS"] + pose // A["ART_POSE_COLS"], cell)


def player_cell(sheet, t, colour, pose):
    return cell(sheet, "players", t, pose % A["ART_POSE_COLS"],
                colour * A["ART_POSE_ROWS"] + pose // A["ART_POSE_COLS"])


def big_scale(t):
    return A["ART_BIG_SCALE_SDL"] if t >= 64 else A["ART_BIG_SCALE_CLASSIC"]


def cell_size(name, t):
    w, h, _, _ = SHEETS[name]
    if name == "bigbots":
        t *= big_scale(t)
    return w * t, int(h * t)


def sheet_rows(name, t):
    """The Mac SE (24 px tiles) holds only the rows it draws."""
    if t == 24 and name == "flame":
        return A["ART_SE_FLAME_ROWS"]
    if t == 24 and name == "fx":
        return A["ART_SE_FX_ROWS"]
    return SHEETS[name][3]


def blank_sheet(name, t):
    cw, ch = cell_size(name, t)
    cols, rows = SHEETS[name][2], sheet_rows(name, t)
    return Image.new("RGBA", (cw * cols, ch * rows), (0, 0, 0, 0))


def put(sheet, name, t, col, row, cell):
    cw, ch = cell_size(name, t)
    assert cell.size == (cw, ch), (name, cell.size, (cw, ch))
    sheet.paste(cell.convert("RGBA"), (col * cw, row * ch))


def cell(sheet, name, t, col, row):
    cw, ch = cell_size(name, t)
    return sheet.crop((col * cw, row * ch, (col + 1) * cw, (row + 1) * ch))


def load_render(name):
    return Image.open(os.path.join(RENDERS, name + ".png")).convert("RGBA")


def resize(img, size):
    """Resize with premultiplied alpha, so edges do not pick up dark fringes."""
    a = np.asarray(img.convert("RGBA")).astype(np.float32) / 255.0
    a[..., :3] *= a[..., 3:]
    chans = [np.asarray(Image.fromarray(a[..., i], mode="F").resize(size, Image.LANCZOS))
             for i in range(4)]
    out = np.clip(np.stack(chans, axis=-1), 0, 1)
    al = out[..., 3:]
    out[..., :3] = np.where(al > 1e-3, out[..., :3] / np.maximum(al, 1e-3), 0)
    return Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")


def dilate(mask, diagonal=False):
    m = np.pad(mask, 1)
    out = m[1:-1, 1:-1] | m[:-2, 1:-1] | m[2:, 1:-1] | m[1:-1, :-2] | m[1:-1, 2:]
    if diagonal:
        out |= m[:-2, :-2] | m[:-2, 2:] | m[2:, :-2] | m[2:, 2:]
    return out
