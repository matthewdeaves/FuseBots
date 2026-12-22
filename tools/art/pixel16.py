"""
The Mac SE tier: 16 pixel tiles, one bit, drawn by hand.

Characters in the maps: '#' black, 'o' white, '.' transparent, '+' the body
fill of that bot, 'e'/'E' left/right eye. In 1-bit the four bots differ by
silhouette and by fill: Pip white, Rusty black, Bolt grey check, Zig striped.
"""
import numpy as np
from PIL import Image

from common import A, blank_sheet, put

T = 16


def rows(text):
    return [r for r in text.strip().split("\n")]


# ---------------------------------------------------------------- heads (16x16)

PIP_FRONT = rows("""
................
......####......
.....#oo###.....
.....######.....
.......##.......
.....######.....
...##oooooo##...
..#oooooooooo#..
.#oooooooooooo#.
##o##########o##
##o##ee##EE##o##
##o##ee##EE##o##
##o##########o##
.#oooooooooooo#.
..##oooooooo##..
....########....
""")

PIP_BACK = rows("""
................
......####......
.....#oo###.....
.....######.....
.......##.......
.....######.....
...##oooooo##...
..#oooooooooo#..
.#oooooooooooo#.
##oooooooooooo##
##oooo####oooo##
##oooooooooooo##
##oooo####oooo##
.#oooooooooooo#.
..##oooooooo##..
....########....
""")

PIP_SIDE = rows("""
................
.....####.......
....#oo###......
....######......
......##........
.....######.....
...##oooooo##...
..#oooooooooo#..
.#oooooooooooo#.
.#oooo#########.
.#o##o##eee###..
.#o##o##eee###..
.#oooo#########.
.#oooooooooooo#.
..##oooooooo##..
....########....
""")

RUSTY_FRONT = rows("""
................
.##..........##.
.###........###.
.#o##......##o#.
.#oo##....##oo#.
.##############.
.##############.
################
##oooooooooooo##
#o############o#
#o###ee##EE###o#
#o###ee##EE###o#
#o############o#
##oooooooooooo##
################
.##############.
""")

RUSTY_BACK = rows("""
................
.##..........##.
.###........###.
.####......####.
.#####....#####.
.##############.
.##############.
################
################
################
######oooo######
################
######oooo######
################
################
.##############.
""")

RUSTY_SIDE = rows("""
................
...##.....##....
...###....###...
...####...####..
...#####..#####.
..#############.
..#############.
.###############
.#####oooooooooo
.####o#########o
.####o###eee###o
.####o###eee###o
.####o#########o
.#####oooooooooo
.###############
..#############.
""")

BOLT_FRONT = rows("""
................
................
.......##.......
......#oo#......
....########....
...#oooooooo#...
..############..
.##+#+#+#+#+##..
##+##########+##
#o#+########+#o#
#o###ee##EE###o#
#o###ee##EE###o#
#o############o#
##+#+#+#+#+#+###
.##+#+#+#+#+##..
...##########...
""")

BOLT_BACK = rows("""
................
................
.......##.......
......#oo#......
....########....
...#oooooooo#...
..############..
.##+#+#+#+#+##..
##+#+#+#+#+#+###
#o#+#+#+#+#+##o#
#o##+#+####+##o#
#o#+#+#+#+#+##o#
#o##+#+####+##o#
##+#+#+#+#+#+###
.##+#+#+#+#+##..
...##########...
""")

BOLT_SIDE = rows("""
................
................
.......##.......
......#oo#......
....########....
...#oooooooo#...
..############..
..#+#+#+#+#+##..
..#+##########..
..#+#####+#####.
..#####oo##eee#.
..####o##o#eee#.
..####o##o#####.
..#+###oo#+#+#..
..##+#+#+#+###..
...##########...
""")

ZIG_FRONT = rows("""
.......##.......
......#oo#......
.......##.......
......####......
......#oo#......
.....######.....
.....#oooo#.....
....########....
.##############.
..#oooooooooo#..
.#o##########o#.
.#o#ee####EE#o#.
.#o#ee####EE#o#.
.#o##########o#.
..#oooooooooo#..
...##########...
""")

ZIG_BACK = rows("""
.......##.......
......#oo#......
.......##.......
......####......
......#oo#......
.....######.....
.....#oooo#.....
....########....
.##############.
..#oooooooooo#..
.#oooooooooooo#.
.#oooooooooooo#.
.#ooo######ooo#.
.#oooooooooooo#.
..#oooooooooo#..
...##########...
""")

ZIG_SIDE = rows("""
.......##.......
......#oo#......
.......##.......
......####......
......#oo#......
.....######.....
.....#oooo#.....
....########....
.##############.
..#oooooooooo#..
.#oooo#########.
.#oooo##eee###..
.#oooo##eee###..
.#oooo#########.
..#oooooooooo#..
...##########...
""")

HEADS = [
    (PIP_FRONT, PIP_BACK, PIP_SIDE),
    (RUSTY_FRONT, RUSTY_BACK, RUSTY_SIDE),
    (BOLT_FRONT, BOLT_BACK, BOLT_SIDE),
    (ZIG_FRONT, ZIG_BACK, ZIG_SIDE),
]


def fill_at(c, x, y):
    if c == 0:
        return "o"
    if c == 1:
        return "#"
    if c == 2:
        return "#" if (x + y) % 2 else "o"
    return "#" if y % 2 == 0 else "o"


class Canvas:
    def __init__(self, w, h):
        self.p = [["."] * w for _ in range(h)]
        self.w, self.h = w, h

    def set(self, x, y, v):
        if 0 <= x < self.w and 0 <= y < self.h and v != ".":
            self.p[y][x] = v

    def stamp(self, art, x0, y0, c=0, mood="open", flip=False):
        for y, line in enumerate(art):
            w = len(line)
            for x, ch in enumerate(line):
                if ch in "eE":
                    ch = self._eye(art, x, y, ch, mood)
                elif ch == "+":
                    ch = fill_at(c, x, y)
                self.set(x0 + (w - 1 - x if flip else x), y0 + y, ch)

    def _eye(self, art, x, y, ch, mood):
        top = y == 0 or art[y - 1][x] != ch
        left = x == 0 or art[y][x - 1] != ch
        if mood == "dead":      # > <
            lead = (ch == "e") == top
            return "o" if left == lead else "#"
        if mood == "happy":
            return "o" if top else "#"
        return "o"

    def image(self, halo=True):
        h, w = self.h, self.w
        a = np.zeros((h, w, 4), np.uint8)
        for y in range(h):
            for x in range(w):
                ch = self.p[y][x]
                if ch == "#":
                    a[y, x] = (0, 0, 0, 255)
                elif ch == "o":
                    a[y, x] = (255, 255, 255, 255)
        if halo:        # a white edge keeps black outlines readable on busy tiles
            from common import dilate
            ink = a[..., 3] > 0
            ring = dilate(ink) & ~ink
            a[ring] = (255, 255, 255, 255)
        return Image.fromarray(a, "RGBA")


def body(cv, c, y0, arms, step, side, flip):
    """Torso, arms and feet; y0 is the neck row (16 in the standing pose)."""
    def px(x, y, v):
        cv.set(15 - x if flip else x, y, v)

    top = y0
    for y in range(top, top + 5):
        for x in range(5, 11):
            edge = x in (5, 10) or y == top + 4
            px(x, y, "#" if edge else fill_at(c, x, y))
    for x in (7, 8):
        px(x, top + 1, "o")
        px(x, top + 2, "o" if c == 1 else "#")

    def hand(x, y):
        for dx in range(3):
            for dy in range(3):
                if (dx, dy) not in ((0, 0), (2, 0), (0, 2), (2, 2)):
                    px(x + dx, y + dy, "#")
        px(x + 1, y + 1, "o")

    if arms == "up":
        hand(2, top - 2), hand(11, top - 2)
        px(4, top + 1, "#"), px(11, top + 1, "#")
    elif arms == "out":
        hand(1, top), hand(12, top)
        px(4, top + 1, "#"), px(11, top + 1, "#")
    elif side:
        sx = {0: 6, 1: 9, 2: 3}[step]
        hand(sx, top + 1)
    else:
        hand(2, top + (0 if step == 2 else 1)), hand(11, top + (0 if step == 1 else 1))

    def foot(x, y, w=4):
        for dx in range(w):
            if 0 < dx < w - 1:
                px(x + dx, y - 1, "#")
            px(x + dx, y, "#")

    ground = 23
    if side:
        if step == 0:
            foot(5, ground, 5), foot(7, ground, 5)
        elif step == 1:
            foot(2, ground - 1), foot(10, ground)
        else:
            foot(5, ground), foot(8, ground - 1)
    else:
        foot(3, ground - (2 if step == 1 else 0)), foot(9, ground - (2 if step == 2 else 0))


def puff(cv, x, y):
    for line, dy in ((".##.", 0), ("#oo#", 1), ("#oo#", 2), (".##.", 3)):
        for dx, ch in enumerate(line):
            cv.set(x + dx, y + dy, ch)


def player_cell(c, pose):
    front, back, side = HEADS[c]
    cv = Canvas(16, 24)
    if pose < 12:
        d, step = pose // 3 + 1, pose % 3
        bob = -1 if step else 0
        is_side = d in (3, 4)
        head = {1: back, 2: front, 3: side, 4: side}[d]
        body(cv, c, 16 + bob, "down", step, is_side, d == 3)
        cv.stamp(head, 0, 1 + bob, c, flip=(d == 3))
    elif pose >= 18:
        k = pose - 18
        body(cv, c, 16 - k, "up", 0, False, False)
        cv.stamp(front, 0, 1 - k, c, "happy")
    else:
        k = pose - 12
        if k == 0:
            body(cv, c, 16, "out", 0, False, False)
            cv.stamp(front, 1, 0, c, "dead")
        elif k == 1:
            body(cv, c, 19, "out", 0, False, False)
            cv.stamp(front, 0, 5, c, "dead")
        elif k == 2:
            body(cv, c, 18, "up", 0, False, False)
            cv.stamp(front, -1, -1, c, "dead")
        elif k == 3:
            cv.stamp(front, 0, 7, c, "dead")
            puff(cv, 0, 19), puff(cv, 12, 18), puff(cv, 6, 20), puff(cv, 0, 6), puff(cv, 12, 4)
        elif k == 4:
            cv.stamp(front, 0, 8, c, "dead")
            puff(cv, 0, 4), puff(cv, 12, 2), puff(cv, 1, 20), puff(cv, 11, 20)
        else:
            cv.stamp(front, 0, 8, c, "dead")
            for x, y in ((0, 22), (1, 22), (1, 23), (14, 21), (14, 22), (13, 22), (2, 7), (13, 6)):
                cv.set(x, y, "#")
    return cv.image()


# ---------------------------------------------------------------- tiles


def tile_array():
    return np.full((T, T), 255, np.uint8)


def img_from(a, alpha=None):
    out = np.zeros(a.shape + (4,), np.uint8)
    out[..., :3] = a[..., None]
    out[..., 3] = 255 if alpha is None else alpha
    return Image.fromarray(out, "RGBA")


def paint(a, art, x0=0, y0=0):
    for y, line in enumerate(art):
        for x, ch in enumerate(line):
            if ch != "." and 0 <= y0 + y < a.shape[0] and 0 <= x0 + x < a.shape[1]:
                a[y0 + y, x0 + x] = 0 if ch == "#" else 255


def floor(theme, variant):
    a = tile_array()
    if theme == 0:
        spots = [(3, 4), (11, 11)] if variant == 0 else [(10, 3), (4, 11)]
        for x, y in spots:
            paint(a, ["#.#", ".#."], x, y)
    elif theme == 1:
        for x, y in ((1, 1), (14, 1), (1, 14), (14, 14)):
            a[y, x] = 0
        if variant:
            paint(a, [".#.", "#.#", ".#."], 6, 6)
    else:
        if variant == 0:
            paint(a, ["...#", "..#.", ".#.."], 8, 3)
            a[11, 3] = a[10, 4] = 0
        else:
            paint(a, ["..#", ".#.", "#.."], 3, 8)
            a[4, 11] = 0
    return a


GARDEN_BORDER = rows("""
################
##o###o####o####
#o#o#o#o##o#o###
##o###o####o###o
################
####o#####o###o#
o##o#o##o#o#o###
####o####o###o##
################
##o####o####o###
#o#o##o#o##o#o##
##o####o####o###
################
###o###o###o####
################
################
""")

FACTORY_BORDER = rows("""
################
#oooooo##oooooo#
#o#####o#o#####o
################
oooooooooooooooo
################
o###############
o###############
o###############
oooooooooooooooo
#######o########
#######o########
#######o########
oooooooooooooooo
o###############
o###############
""")

ICE_BORDER = rows("""
################
#oooooo##oooooo#
#ooooooo#ooooooo
#oooooooooooooo#
################
#o#o#o#o#o#o#o#o
################
ooooooo#oooooooo
o#o#o#o#o#o#o#o#
oo#o#o#o##o#o#o#
o#o#o#o#o#o#o#o#
################
oo#oooooooooo#oo
o#o#o#o##o#o#o#o
oo#o#o#o#o#o#o#o
################
""")

GARDEN_PILLAR = rows("""
..############..
.#oooooooooooo#.
#oooooooooooooo#
#ooo########ooo#
#ooo#oooooo#ooo#
#ooo#oooooo#ooo#
#ooo########ooo#
#oooooooooooooo#
#o##oooooooooo##
################
###o###o###o###o
##o###o###o###o#
###o###o###o###o
##o###o###o###o#
.##############.
................
""")

FACTORY_PILLAR = rows("""
################
#oooooooooooooo#
#o#oooooooooo#o#
#oooooooooooooo#
#ooo########ooo#
#ooo########ooo#
#oooooooooooooo#
#o#oooooooooo#o#
#oooooooooooooo#
################
#oo###ooo###ooo#
#o###ooo###ooo##
####ooo###ooo###
###ooo###ooo####
################
................
""")

ICE_PILLAR = rows("""
.....######.....
...##oooooo##...
..#oooooooooo#..
.#oooooooooooo#.
#oooooooooooooo#
#oooooooooooooo#
#o##oooo###ooo##
###o#oo#o#o#o#o#
#o##o##o###o####
################
####o########o##
###o###o####o###
################
.##############.
..############..
................
""")

CRATE = rows("""
################
#oooooooooooooo#
#o############o#
#o#oooooooo##o#.
#o#ooooooo###o#.
#o#oooooo###o#o#
#o#ooooo###oo#o#
#o#oooo###ooo#o#
#o#ooo###oooo#o#
#o#oo###ooooo#o#
#o############o#
################
#o#o#o#o#o#o#o##
##o#o#o#o#o#o#o#
################
................
""")

DRUM = rows("""
....########....
..##oooooooo##..
.#oooooooo##ooo#
.##oooooooooo##.
.#o##########o#.
.##############.
.#oooooooooooo#.
.#oo##oo##oo###.
.#o##oo##oo##o#.
.###oo##oo##oo#.
.#oooooooooooo#.
.##############.
.#oooooooooooo#.
..############..
....########....
................
""")

ICE_CUBE = rows("""
..############..
.#oooooooooooo#.
#oo##ooooooooo##
#o##oooooooooo#.
#o#oooooooooooo#
#oooooooo#ooooo#
#ooooooo#oooooo#
#ooooooo#oooooo#
#oooooooo##oooo#
#oooooooooo#ooo#
################
#o#o#o#o#o#o#o##
##o#o#o#o#o#o#o#
.##############.
................
................
""")

BORDERS = [GARDEN_BORDER, FACTORY_BORDER, ICE_BORDER]
PILLARS = [GARDEN_PILLAR, FACTORY_PILLAR, ICE_PILLAR]
BLOCKS = [CRATE, DRUM, ICE_CUBE]


def crumble(theme, frame):
    """Chunks of the block flying apart, over a transparent ground."""
    src = tile_array()
    alpha = np.zeros((T, T), np.uint8)
    spread = [0, 2, 4, 5][frame]
    size = [6, 5, 3, 2][frame]
    centres = [(4, 4), (11, 4), (4, 11), (11, 11)] + ([(8, 8)] if frame else [])
    for i, (cx, cy) in enumerate(centres):
        ox = (cx - 8) * spread // 4
        oy = (cy - 8) * spread // 4 + (i % 2)
        x0 = max(1, min(T - size - 1, cx + ox - size // 2))
        y0 = max(1, min(T - size - 1, cy + oy - size // 2))
        for y in range(y0, y0 + size):
            for x in range(x0, x0 + size):
                edge = x in (x0, x0 + size - 1) or y in (y0, y0 + size - 1)
                tex = [(x + y) % 3 == 0, (y % 3) == 1, x - x0 == y - y0][theme]
                src[y, x] = 0 if edge or (tex and frame < 3) else 255
                alpha[y, x] = 255
    from common import dilate
    ring = dilate(alpha > 0) & (alpha == 0)
    alpha[ring] = 255
    src[ring] = 255
    return img_from(src, alpha)


def tiles():
    s = blank_sheet("tiles", T)
    for th in range(3):
        fa = floor(th, 0)
        put(s, "tiles", T, A["ART_TILE_FLOOR_A"], th, img_from(fa))
        put(s, "tiles", T, A["ART_TILE_FLOOR_B"], th, img_from(floor(th, 1)))
        shade = fa.copy()
        for y in range(4):
            for x in range(T):
                if (x + 2 * y) % 4 == 0 or (y == 0 and x % 2 == 0):
                    shade[y, x] = 0
        put(s, "tiles", T, A["ART_TILE_FLOOR_SHADE"], th, img_from(shade))
        put(s, "tiles", T, A["ART_TILE_BORDER"], th, solid(BORDERS[th], fa))
        put(s, "tiles", T, A["ART_TILE_PILLAR"], th, solid(PILLARS[th], fa))
        put(s, "tiles", T, A["ART_TILE_BLOCK"], th, solid(BLOCKS[th], fa))
        for f in range(4):
            put(s, "tiles", T, A["ART_TILE_CRUMBLE"] + f, th, crumble(th, f))
    return s


def solid(art, ground):
    a = ground.copy()
    paint(a, art)
    return img_from(a)


# ---------------------------------------------------------------- bombs, power-ups, icons

BOMB = [rows(t) for t in ("""
................
................
..........o#....
.........#.#.#..
..........###...
.......#####....
.....#########..
....##oo######..
...##o#########.
...##o#########.
...############.
...#o#o#o#o#o#..
....##########..
.....########...
.......####.....
................
""", """
................
.........#.#.#..
..........###...
.........##o###.
..........###...
.......####.#...
....##########..
...##oo########.
..##oo#########.
..##o##########.
..#############.
..##o#o#o#o#o##.
...############.
....##########..
......######....
................
""", """
..........#.....
.......#..#..#..
........#.#.#...
.........#o#....
.......###ooo##.
....####.#o#....
...#########....
.##oo##########.
.##o###########.
###o############
################
##o#o#o#o#o#o###
.##############.
..############..
....########....
................
""", """
................
..........#..#..
...........##...
.........##o##..
..........##....
.......####.#...
.....#########..
...##oo########.
..##o##########.
..##o##########.
..#############.
..##o#o#o#o#o##.
...############.
....##########..
......######....
................
""")]

BADGE = rows("""
..############..
.#oooooooooooo#.
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
#oooooooooooooo#
.#oooooooooooo#.
..############..
...##########...
""")

SYMBOLS = [rows("""
......#.....
.....##.....
.....###....
..#.####....
.##.#####...
.########.#.
####oo######
###oooo#####
###oooooo###
.##oooooo##.
..##oooo##..
....####....
"""), rows("""
.........#..
........#...
....####....
..#######...
.##oo####...
.#o######...
.########...
.#######.#..
..#####..#..
...###.#####
.........#..
.........#..
"""), rows("""
.......####.
......####..
.....####...
....####....
...########.
..########..
.....###....
....###.....
...###......
...##.......
..##........
..#.........
""")]

TROPHY = rows("""
................
..############..
###oooooooooo###
#.#o#oooooooo#.#
#.#o#oooooooo#.#
.##o#oooooooo##.
...#o#oooooo#...
....#oooooo#....
.....##oo##.....
......#oo#......
......#oo#......
.....######.....
....#oooooo#....
....########....
................
................
""")

BOT_ICON = rows("""
.......##.......
.......##.......
.......##.......
...##########...
...#oooooooo#...
####o##oo##o####
...#o##oo##o#...
####oooooooo####
...#oooooooo#...
####o######o####
...#oooooooo#...
...##########...
.....##..##.....
....###..###....
................
................
""")

TICK = rows("""
................
.....######.....
...##########...
..###########o..
.###########oo#.
.##########oo##.
###o######oo####
###oo####oo#####
####oo##oo######
#####oooo#######
.#####oo#######.
.##############.
..############..
...##########...
.....######.....
................
""")

NET = rows("""
................
......####......
.....#oooo#.....
.....#oooo#.....
......####......
......#..#......
.....#....#.....
.....#....#.....
....#......#....
..####....####..
.#oooo####oooo#.
.#oooo####oooo#.
..####....####..
................
................
................
""")


def cell_from(art, halo=True):
    cv = Canvas(16, 16)
    cv.stamp(art, 0, 0)
    return cv.image(halo)


def bombs():
    s = blank_sheet("bombs", T)
    for f in range(4):
        put(s, "bombs", T, f, 0, cell_from(BOMB[f]))
    return s


def powerups():
    s = blank_sheet("powerups", T)
    for k in range(3):
        for f in range(2):
            cv = Canvas(16, 16)
            cv.stamp(BADGE, 0, 0)
            cv.stamp(SYMBOLS[k], 2, 2)
            if f:           # second frame: the badge face inverts
                for y in range(1, 14):
                    for x in range(1, 15):
                        if cv.p[y][x] in "#o":
                            cv.p[y][x] = "o" if cv.p[y][x] == "#" else "#"
            put(s, "powerups", T, k, f, cv.image(halo=False))
    return s


def icons():
    s = blank_sheet("icons", T)
    for c in range(4):
        cv = Canvas(16, 16)
        cv.stamp(HEADS[c][0], 0, 0, c)
        put(s, "icons", T, c, 0, cv.image())
    for i, art in ((A["ART_ICON_TROPHY"], TROPHY), (A["ART_ICON_BOT"], BOT_ICON),
                   (A["ART_ICON_READY"], TICK), (A["ART_ICON_NET"], NET)):
        put(s, "icons", T, i, 0, cell_from(art))
    return s


def players():
    s = blank_sheet("players", T)
    for c in range(4):
        for p in range(20):
            put(s, "players", T, p, c, player_cell(c, p))
    return s
