"""
mock.py -- compose a game screen for each tier from the FINISHED sheets, the
way a renderer would, so the art can be judged in place. Writes notes/art/.
"""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import icon_art
import resources
from common import GFX, ROOT, artdefs, player_cell

OUT = os.path.join(ROOT, "notes", "art")
def level():
    """A 15 x 13 arena: border, pillars, blocks, clear corners."""
    rng = np.random.RandomState(7)
    g = np.full((13, 15), ".", dtype="<U1")
    g[0, :] = g[-1, :] = "B"
    g[:, 0] = g[:, -1] = "B"
    g[2:-1:2, 2:-1:2] = "P"
    for r in range(1, 12):
        for c in range(1, 14):
            if g[r, c] == "." and rng.rand() < 0.55:
                g[r, c] = "X"
    for r, c in ((1, 1), (1, 2), (2, 1), (1, 13), (1, 12), (2, 13), (11, 1), (10, 1), (11, 2),
                 (11, 13), (10, 13), (11, 12), (5, 3), (5, 4), (5, 5), (5, 6), (5, 7), (4, 5),
                 (3, 5), (6, 5), (7, 5), (9, 7), (9, 8), (9, 9), (7, 11), (7, 10), (3, 9), (9, 3),
                 (11, 5), (11, 6), (11, 7), (11, 8), (11, 9), (11, 10), (11, 11)):
        g[r, c] = "."
    return g


class Tier:
    def __init__(self, sub, t):
        self.t = t
        self.sub = sub
        self.sheets = {}
        for n in ("tiles", "players", "bombs", "flame", "powerups", "icons", "fx", "shield", "marks"):
            if sub == "sdl":
                im = Image.open(os.path.join(GFX, "sdl", n + ".bmp")).convert("RGBA")
            else:
                im = Image.open(os.path.join(GFX, sub, n + ".png")).convert("RGBA")
                if sub == "colour":
                    a = np.array(im)
                    key = (a[..., 0] == 255) & (a[..., 1] == 0) & (a[..., 2] == 255)
                    a[key] = 0
                    im = Image.fromarray(a, "RGBA")
            self.sheets[n] = im

    def cell(self, sheet, col, row, h=None):
        t = self.t
        h = h or t
        return self.sheets[sheet].crop((col * t, row * h, (col + 1) * t, (row + 1) * h))


def tile_for(d, g, r, c):
    """Which picture a place shows: more of a kind by the place alone, and a
    shadow that goes on only into the next floor's own."""
    pick = (r * 7 + c * 5 + r * c) % 5
    if g[r, c] == "B":
        right, end = c == 14, c in (0, 14)
        if r in (0, 12) and end:
            return d["ART_TILE_CORNER_TL" if r == 0 else "ART_TILE_CORNER_BL"] + right
        if r == 0:
            return d["ART_TILE_BORDER_B" if c in (1, 4, 6, 10, 12) else "ART_TILE_BORDER"]
        return d["ART_TILE_BOTTOM"] + (pick == 2) if r == 12 else d["ART_TILE_SIDE_L"] + right + 2 * (pick == 2)
    if g[r, c] == "P":
        return d["ART_TILE_PILLAR_B"] if pick in (1, 3) else d["ART_TILE_PILLAR"]
    if g[r, c] == "X":
        return (d["ART_TILE_BLOCK"], d["ART_TILE_BLOCK_B"], d["ART_TILE_BLOCK"], d["ART_TILE_BLOCK_C"], d["ART_TILE_BLOCK_B"])[pick]
    if g[r - 1, c] not in "BPX":
        return d["ART_TILE_FLOOR_" + "ACDABCAD"[((c * 51 ^ r * 54) * 3841 >> 9) % 8]]
    left, right = (g[r, c + k] in "BPX" or g[r - 1, c + k] not in "BPX" for k in (-1, 1))
    return d["ART_TILE_SHADE_LR" if left and right else "ART_TILE_SHADE_L" if left else
             "ART_TILE_SHADE_R" if right else "ART_TILE_FLOOR_SHADE"]


def screen(tier, theme):
    d = artdefs()
    t = tier.t
    g = level()
    img = Image.new("RGBA", (15 * t + panel_width(tier), 13 * t), (255, 255, 255, 255) if tier.sub == "se" else (16, 18, 40, 255))

    def put(cell, x, y):
        img.alpha_composite(cell, (int(x), int(y)))

    for r in range(13):
        for c in range(15):
            x, y = c * t, r * t
            put(tier.cell("tiles", tile_for(d, g, r, c), theme), x, y)
    # a blast with its centre at (5, 5)
    pieces = [(5, 5, 0), (4, 5, 1), (3, 5, 5), (6, 5, 1), (7, 5, 6), (5, 4, 2), (5, 3, 3), (5, 6, 2), (5, 7, 4)]
    for c, r, p in pieces:
        se = tier.sub == "se"
        put(tier.cell("flame", p, d["ART_SE_FLAME_ROWS"] - 1 if se else d["ART_FLAME_BURN"] + 1), c * t, r * t)
    for k, (c, r) in enumerate(((3, 9), (9, 7))):
        put(tier.cell("tiles", d["ART_TILE_CRUMBLE"] + 1 + 2 * k, theme), c * t, r * t)
    put(tier.cell("bombs", 0, 0), 8 * t, 9 * t)
    put(tier.cell("bombs", d["ART_BOMB_HOT"], 0), 11 * t, 7 * t)
    sizes = d["ART_MARK_SIZES"]
    put(tier.cell("marks", 1, 2), 8 * t, 9 * t)
    put(tier.cell("marks", sizes + 2, 1), 11 * t, 7 * t)
    for k, (c, r) in enumerate(((12, 3), (1, 7), (6, 0), (3, 1))):      # scorch, near miss, one who is out, a crate to come
        put(tier.cell("marks", 2 * sizes + k, 3), c * t, r * t)
    for k in range(d["ART_POWER_TYPES"]):
        put(tier.cell("powerups", k, k % 2 * 3), (6 + k) * t, 11 * t)
    if tier.sub == "se":
        put(tier.cell("fx", 2, d["ART_SE_FX_ROW_CHIPS"] + theme), 13 * t, 11 * t)
        put(tier.cell("fx", 2, 0), 3 * t, 7 * t)
    else:
        put(tier.cell("fx", 2, d["ART_FX_ROW_CHIPS"] + theme), 13 * t, 11 * t)
        put(tier.cell("fx", 2, d["ART_FX_PICKUP"]), 3 * t, 7 * t)
    # bombers: (colour, pose, x, y)
    actors = [(0, 7, 1, 1), (1, 17, 12.6, 1),
              (2, 3, 1.4, 11), (3, 24, 13, 11), (2, d["ART_POSE_WIN"] + 1, 9, 3)]
    ch = t * 3 // 2
    for colour, pose, c, r in sorted(actors, key=lambda a: a[3]):
        put(player_cell(tier.sheets["players"], t, colour, pose), c * t, r * t - (ch - t))
    # two shielded bombers: one steady, one as it breaks
    for c, r, f in ((1.4, 11, 0), (13, 11, d["ART_SHIELD_BREAK"] + 1), (9, 3, 2)):
        put(tier.cell("shield", f, 0, ch), c * t, r * t - (ch - t))
    panel(tier, img, 15 * t)
    return img


def panel_width(tier):
    return artdefs()["ART_SE_PANEL_W"] if tier.sub == "se" else 5 * tier.t


def panel(tier, img, x0):
    t = tier.t
    dr = ImageDraw.Draw(img)
    se = tier.sub == "se"
    ink = (0, 0, 0, 255) if se else (245, 245, 255, 255)
    accent = ink if se else (255, 204, 51, 255)
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", max(8, t * 9 // 16))
    dr.fontmode = "1" if se else "L"
    dr.line([(x0, 0), (x0, 13 * t)], fill=ink, width=max(1, t // 16))
    dr.text((x0 + t // 2, t // 4), "ROUND 2", font=font, fill=accent)
    for i, name in enumerate(("Pip", "Rusty", "Bolt", "Zig")):
        y = int((1.3 + i * 1.6) * t)
        img.alpha_composite(tier.cell("icons", i, 0), (x0 + t // 3, y))
        dr.text((x0 + t * 3 // 2 + 2, y), name, font=font, fill=ink)
        for k in range(3 - i % 3):
            img.alpha_composite(tier.cell("icons", 4, 0), (x0 + t * 7 // 2 + k * t * 3 // 8, y))
    for k, icon in enumerate((5, 6)):
        img.alpha_composite(tier.cell("icons", icon, 0), (x0 + t // 2 + k * t * 3 // 2, int(8.2 * t)))
    for k in range(6):
        img.alpha_composite(tier.cell("powerups", k, 0), (x0 + t // 4 + (k % 3) * t * 3 // 2,
                                                          int((10 + k // 3 * 1.2) * t)))


def contact(sub):
    """Every finished sheet of a tier but the two full screens, on one page."""
    parts = []
    for n in ("tiles", "players", "bigbots", "bombs", "flame", "powerups", "shield", "icons", "fx", "marks") \
            + (() if sub == "se" else ("moods",)):
        raw = Image.open(os.path.join(GFX, sub, n + (".bmp" if sub == "sdl" else ".png")))
        im = raw.convert("RGBA")
        if sub == "colour":              # index 1 is transparent
            im.putalpha(raw.point(lambda v: 0 if v == 1 else 255, "L"))
        if sub == "sdl":                 # half size keeps the page small
            im = im.resize((im.width // 2, im.height // 2), Image.LANCZOS)
        parts.append((n, im))
    w = max(im.width for _, im in parts) + 16
    page = Image.new("RGB", (w, sum(im.height + 24 for _, im in parts) + 8), (112, 120, 144))
    draw = ImageDraw.Draw(page)
    y = 8
    for n, im in parts:
        draw.text((8, y), n, fill=(255, 255, 255))
        page.paste(im, (8, y + 14), im)
        y += im.height + 24
    page.save(os.path.join(OUT, "contact_%s.png" % sub), optimize=True)


def small_icon(rows, inverted=False):
    """One black and white drawing of icon_art.py, or as it looks selected."""
    ink = {"#": (0, 0, 0), "-": (255, 255, 255)}
    out = Image.new("RGBA", (len(rows), len(rows)), (0, 0, 0, 0))
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == ".":
                continue
            c = ink[ch]
            if inverted:
                c = tuple(255 - v for v in c)
            out.putpixel((x, y), c + (255,))
    return out


def icons():
    """The Finder icons at 8x, then at 1x and 2x on white, grey and purple:
    black and white, the same selected, colour; 32 pixels then 16."""
    master = Image.open(os.path.join(GFX, "icons", "FuseBots-512.png")).convert("RGBA")
    items = []
    for size in (32, 16):
        mono = getattr(icon_art, "MONO_%d" % size)
        items += [small_icon(mono), small_icon(mono, True), Image.fromarray(resources.small_rgba(size), "RGBA")]
    grounds = ((255, 255, 255), (128, 128, 128), (102, 51, 153))
    sheet = Image.new("RGB", (1240, 580), (176, 176, 184))
    x = 10
    for i, im in enumerate(items):
        big = im.resize((im.width * 8, im.height * 8), Image.NEAREST)
        sheet.paste(grounds[0], (x, 10, x + big.width, 10 + big.height))
        sheet.paste(big, (x, 10), big)
        x += big.width + 8
    for row, ground in enumerate(grounds):
        y = 280 + row * 84
        sheet.paste(ground, (10, y, 900, y + 76))
        x = 20
        for im in items:
            sheet.paste(im, (x, y + 6), im)
            two = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
            sheet.paste(two, (x + im.width + 10, y + 6), two)
            x += im.width * 3 + 42
    big = master.resize((256, 256), Image.LANCZOS)
    sheet.paste(big, (940, 280), big)
    sheet.save(os.path.join(OUT, "icons.png"), optimize=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    for sub, t in (("sdl", 64), ("colour", 32), ("se", 24)):
        contact(sub)
        tier = Tier(sub, t)
        for theme, name in enumerate(("garden", "factory", "ice")):
            screen(tier, theme).convert("RGB").save(os.path.join(OUT, "mock_%s_%s.png" % (sub, name)), optimize=True)
    icons()


if __name__ == "__main__":
    main()
