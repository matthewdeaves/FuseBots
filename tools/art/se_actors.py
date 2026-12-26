"""
The Mac SE bombers: 24 x 36, one bit, built at final size.

A bomber is a stack of small parts (feet, torso, hands, head, loose part).
Each part is a pixel mask with its own black outline, so the parts stay
separate without any grey. A white halo goes round the lot. The four differ by
outline (antenna, ears, headphones, cone) and by body fill (white, black, dots,
stripes). Poses move, squash and stretch the parts and let the loose part lag.
"""
import numpy as np
from PIL import Image

from common import A, blank_sheet, dilate, put

W, H = 24, 36               # the cell in design units, whatever the scale
MARGIN = 8                  # working margin, cut off at the end


def set_scale(s):
    """Pixels per design unit: 1 for the game sheet, 2 for the big robots.
    Shapes are given in design units, so they are drawn smooth at either size."""
    global S, PAD, CW, CH, YY, XX, X, Y
    S = s
    PAD = MARGIN * s
    CW, CH = W * s + 2 * PAD, H * s + 2 * PAD
    YY, XX = np.mgrid[0:CH, 0:CW]
    X = (XX - PAD + 0.5) / float(s)     # cell coordinates of pixel centres
    Y = (YY - PAD + 0.5) / float(s)


set_scale(1)

PIP, RUSTY, BOLT, ZIG = range(4)


def superellipse(cx, cy, a, b, n):
    return (np.abs((X - cx) / a) ** n + np.abs((Y - cy) / b) ** n) <= 1.0


def rect(x0, y0, x1, y1, cut=0):
    """Pixels x0..x1-1, y0..y1-1 with the corners cut."""
    m = (X > x0) & (X < x1) & (Y > y0) & (Y < y1)
    if cut:
        dx = np.minimum(X - x0, x1 - X)
        dy = np.minimum(Y - y0, y1 - Y)
        m &= (dx + dy) > cut
    return m


def polygon(pts):
    inside = np.zeros((CH, CW), bool)
    n = len(pts)
    for i in range(n):
        (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
        if y0 == y1:
            continue
        cross = ((y0 > Y) != (y1 > Y)) & (X < (x1 - x0) * (Y - y0) / float(y1 - y0) + x0)
        inside ^= cross
    return inside


def line(x0, y0, x1, y1, width=2.0):
    dx, dy = x1 - x0, y1 - y0
    t = np.clip(((X - x0) * dx + (Y - y0) * dy) / max(1e-6, dx * dx + dy * dy), 0, 1)
    return np.hypot(X - x0 - t * dx, Y - y0 - t * dy) <= width / 2.0


def erode(m):
    out = m.copy()
    out[1:] &= m[:-1]
    out[:-1] &= m[1:]
    out[:, 1:] &= m[:, :-1]
    out[:, :-1] &= m[:, 1:]
    return out


def shift(m, dx, dy):
    return np.roll(np.roll(m, dy, 0), dx, 1)


class Layers:
    """0 nothing, 1 black, 2 white."""

    def __init__(self):
        self.p = np.zeros((CH, CW), np.uint8)

    def paint(self, mask, black):
        self.p[mask] = 1 if black else 2

    def part(self, mask, fill="white", origin=(12, 18), light=True):
        inner = erode(mask)
        if S > 1:
            inner = erode(inner)
        self.paint(mask, True)
        ox, oy = int(round(origin[0] * S)) + PAD, int(round(origin[1] * S)) + PAD
        lx, ly = XX - ox, YY - oy         # pattern travels with the part
        if S > 1:
            self.shaded(inner, fill, lx, ly, light)
        elif fill == "white":
            self.paint(inner, False)
            if light:                     # weight under and to the right
                self.paint(inner & ~(shift(inner, -1, -1)), True)
        elif fill == "black":
            if light:                     # a lit edge up and to the left
                core = erode(inner)
                rim = inner & ~core
                self.paint(rim & ~shift(inner, -2, -2) & shift(inner, 1, 1), False)
                self.paint(inner & shift(inner, 3, 3) & ~shift(inner, 4, 4) & (ly < 0) & (lx < 0), False)
        elif fill == "dots":
            self.paint(inner, False)
            self.paint(inner & (lx % 3 < 2) & (ly % 3 < 2), True)
            if light:
                self.paint(inner & ~shift(inner, 1, 1), False)
        elif fill == "stripes":
            self.paint(inner, False)
            self.paint(inner & (ly % 6 >= 3), True)
            if light:
                self.paint(inner & ~(shift(inner, -1, -1)), True)

    def shaded(self, inner, fill, lx, ly, light):
        """The big robots: light from the top left, three steps of dither."""
        half = (XX + YY) % 2 == 0
        quarter = (XX % 2 == 0) & (YY % 2 == 0)
        rows, cols = np.nonzero(inner)
        deep = 1 + (len(rows) > 0 and min(np.ptp(rows), np.ptp(cols)) > 12)

        def side(n):                  # the band along the lower right edge
            return inner & ~shift(inner, -n, -n)

        def lit(n):                   # and along the upper left one
            return inner & ~shift(inner, n, n)

        if fill == "black":
            self.paint(inner, True)
            if light:
                self.paint(lit(3 * deep) & ~lit(1), False)
                self.paint(lit(5 * deep) & ~lit(3 * deep) & half & (lx + ly < 0), False)
                self.paint(side(2) & ~side(1) & quarter, False)
            return
        self.paint(inner, False)
        if fill == "dots":
            self.paint(inner & (XX % 3 == 0) & (YY % 3 == 0), True)
            self.paint(inner & (XX % 3 == 1) & (YY % 3 == 1), True)
        elif fill == "stripes":
            self.paint(inner & (ly % 12 >= 6), True)
            self.paint(inner & (ly % 12 == 8) & lit(5) & ~lit(2), False)
        if not light:
            return
        if fill == "dots":
            self.paint(side(4 * deep) & half, True)
            self.paint(side(2), True)
            self.paint(lit(3 * deep), False)
        else:
            self.paint(side(5 * deep) & quarter, True)
            self.paint(side(3 * deep) & half, True)
            self.paint(side(1), True)

    def thicken(self):
        """A second black line round the whole silhouette: the robots must be
        the heaviest things on the field."""
        ink = self.p > 0
        black = self.p == 1
        ring = dilate(black) & ~ink
        ring[PAD + 31 * S:] = False       # the feet stay two feet
        ring[:PAD + 1] = ring[:, :PAD + 1] = ring[:, PAD + W * S - 1:] = False
        self.p[ring] = 1

    def fit(self):
        """Move a pose that pokes out of the cell back in, one pixel clear of
        the sides and the top (the white halo may be cut, the ink may not)."""
        ys, xs = np.nonzero(self.p == 1)
        if not len(xs):
            return
        low, high = PAD + 1, PAD + W * S - 2
        dx = max(0, low - xs.min()) - max(0, xs.max() - high)
        dy = max(0, low - ys.min())
        if dx or dy:
            self.p = np.roll(np.roll(self.p, int(dy), 0), int(dx), 1)

    def image(self, invert=False, halo=True, thick=True):
        if not invert:
            self.fit()
            if thick:
                self.thicken()
        ink = self.p > 0
        a = np.zeros((CH, CW, 4), np.uint8)
        black, white = self.p == 1, self.p == 2
        if invert:
            black, white = white, black
        a[black] = (0, 0, 0, 255)
        a[white] = (255, 255, 255, 255)
        if halo:
            ring = (dilate(dilate(ink)) if S > 1 else dilate(ink)) & ~ink
            if invert:                    # the flash of the hit: a fat black rim
                ring = dilate(dilate(ink)) & ~ink
            a[ring] = (0, 0, 0, 255) if invert else (255, 255, 255, 255)
        out = a[PAD:PAD + H * S, PAD:PAD + W * S].copy()
        if invert:                        # the flash is rim too: trim it at the edges
            out[:S, :] = out[:, :S] = out[:, -S:] = 0
        return Image.fromarray(out, "RGBA")


FILL = ["white", "black", "dots", "stripes"]


class Pose(object):
    def __init__(self, **kw):
        self.view = "front"         # front, back, side
        self.flip = False
        self.dy = 0                 # head and torso height change
        self.sq = 0                 # squash (+) or stretch (-) in pixels
        self.hx = 0                 # head sideways
        self.turn = 0               # face sideways (looking round)
        self.lag = (0, 0)           # loose part
        self.feet = ((0, 0), (0, 0))  # (dx, lift) for left and right
        self.hands = "down"         # down, up, out; limp, apart, clap; or two places,
                                    # from the middle of the head, in front of all
        self.hdy = 0                # the head alone, down
        self.swing = 0              # hand swing
        self.ears = (0, 0)          # Rusty's, left and right: how far a tip hangs
        self.mood = "open"
        self.invert = False
        self.flick = 0              # which way the fuse sparks
        self.__dict__.update(kw)


# ------------------------------------------------------------------ parts

def foot(cv, x, y):
    cv.paint(superellipse(x, y - 1.8, 3.2, 2.0, 2.6), True)


def hand(cv, x, y, c):
    m = superellipse(x, y, 2.3, 2.3, 2.0)
    cv.part(m, "black" if c == RUSTY else "white", (x, y), light=False)


def torso(cv, c, cx, top, p):
    """Small, one fill, no trimmings: the head is what is looked at."""
    m = polygon([(cx - 4.5, top), (cx + 4.5, top), (cx + 5.5, top + 7), (cx - 5.5, top + 7)])
    cv.part(m, FILL[c], (cx, top), light=S > 1)


def head_mask(c, cx, cy, a, b):
    if c == PIP:
        return superellipse(cx, cy, a - 0.3, b, 2.2)
    if c == RUSTY:
        return rect(cx - a, cy - b, cx + a, cy + b, 2)
    if c == BOLT:
        return superellipse(cx, cy + 0.5, a - 1, b - 0.5, 3.6)
    return superellipse(cx, cy + 0.5, a - 1.0, b - 0.5, 2.4)


def eye(cv, ex, ey, ew, mood, left, inside, ink=False):
    """One eye, 5 rows high from ey, drawn in white on the dark face."""
    def mark(m):
        cv.paint(m & inside, ink)

    if mood == "sad":                     # lids drooping outwards
        hi, lo = ey + 1.0, ey + 3.4
        mark(polygon([(ex, lo if left else hi), (ex + ew, hi if left else lo),
                      (ex + ew, ey + 5.0), (ex, ey + 5.0)]))
    elif mood == "open":
        mark(rect(ex, ey, ex + ew, ey + 5, 1 if ew > 3 else 0))
        cv.paint(rect(ex + ew - 2, ey + 2, ex + ew - 1, ey + 4) & inside, not ink)
    elif mood == "blink":
        mark(rect(ex, ey + 2, ex + ew, ey + 4))
    elif mood == "happy":
        for k, dy in enumerate((2, 1, 1, 2)[:ew] if ew > 3 else (2, 1, 2)[:ew]):
            mark(rect(ex + k, ey + dy - 1, ex + k + 1, ey + dy + 2))
    else:                                 # dead: a cross
        for k in range(4):
            mark(rect(ex + k, ey + k + 0.5, ex + k + 1, ey + k + 1.5))
            mark(rect(ex + 3 - k, ey + k + 0.5, ex + 4 - k, ey + k + 1.5))


def visor(cv, c, cx, cy, p, head):
    """A large dark face with two big eyes."""
    inside = erode(head)
    if p.view == "back":                  # a vent, so the back reads as a back
        if c == BOLT:                     # two thick vents
            for k in (-1, 3):
                cv.paint(rect(cx - 4, cy + k - 1, cx + 4, cy + k + 1, 0) & inside, True)
            return
        for k in (-2, 1, 4):
            cv.paint(rect(cx - 4, cy + k - 1, cx + 4, cy + k, 0) & inside, c != RUSTY)
        return
    t = p.turn
    if p.view == "side":
        x0, x1 = cx - 2, cx + 9
        eyes = [(cx - 1, 3), (cx + 4, 3)]
    else:
        x0, x1 = cx - 7 + t, cx + 7 + t
        eyes = [(cx - 5 + t, 4), (cx + 1 + t, 4)]
    y0, y1 = cy - 3, cy + 5
    glass = rect(x0, y0, x1, y1, 2)
    if c == RUSTY:                        # a white bezel against the black
        cv.paint(rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 2) & inside, False)
    cv.paint(glass & inside, True)
    ey = cy - 2
    for ex, ew in eyes:
        eye(cv, ex, ey, ew, p.mood, ex < cx, inside)


def loose_behind(cv, c, cx, cy, a, b, p):
    """The parts that stick out from behind the head."""
    lx, ly = p.lag
    top = cy - b
    if c == RUSTY:                        # two big solid ears
        for s in (-1, 1):
            if p.view == "side":
                base = cx + (-4 if s < 0 else 4)
                tip = (base - 2 + lx, top - 6 + ly)
            else:
                base = cx + s * 5.5
                hang = p.ears[s > 0]
                tip = (cx + s * (8.5 + hang * 0.35) + lx * 0.3, top - 6 + ly + hang)
            ear = polygon([(base - 4.5, top + 5), tip, (base + 4.5, top + 5)])
            cv.part(ear, "black", light=False)
    elif c == BOLT:                       # a heavy band over the top
        band = superellipse(cx + lx * 0.4, cy + ly * 0.5, a + 0.8, b + 3.0, 2.8) & \
            ~superellipse(cx + lx * 0.4, cy + ly * 0.5, a - 1.8, b + 0.5, 2.8) & (Y < cy)
        cv.paint(band, True)


def loose_front(cv, c, cx, cy, a, b, p):
    lx, ly = p.lag
    if c == BOLT:                         # and two solid cups
        sides = (-1, 1) if p.view != "side" else (-1,)
        for s in sides:
            px = cx + s * (a - 0.4) if p.view != "side" else cx - 5
            half = 1.7 if p.view != "side" else 2.5
            px = min(max(px, 4.0), 20.0)      # whole inside the cell, swaying too
            cup = rect(px - half, cy - 4 + ly, px + half, cy + 5 + ly, 1)
            cv.paint(dilate(cup), False)
            cv.paint(cup, True)


def head(cv, c, cx, cy, p):
    a, b = min(9.8, 9.2 + p.sq * 0.4), 7.4 - p.sq * 0.5
    loose_behind(cv, c, cx, cy, a, b, p)
    m = head_mask(c, cx, cy, a, b)
    cv.part(m, FILL[c] if c in (PIP, RUSTY) else "white", (cx, cy), light=S > 1)
    visor(cv, c, cx, cy, p, m)
    loose_front(cv, c, cx, cy, a, b, p)
    topper(cv, c, cx, cy - b, p)


def topper(cv, c, cx, top, p):
    """What is on top of the head, the fuse's spark in it: one plain shape
    each, so the four are told apart by it."""
    lx, ly = p.lag
    k = p.flick % 2
    if c == PIP:                          # a big ball on a stalk
        x = cx + max(-2.5, min(2.5, lx * 0.9))
        y = max(5.0, top - 6 + ly * 0.7)
        cv.paint(line(cx, top + 1, x, y, 1.6), True)
        r = 3.2 if k else 2.7
        cv.paint(superellipse(x, y, r, r, 2.0), True)
        cv.paint(rect(x - 2, y - 2, x, y, 0), False)
        fuse(cv, cx + 4, top + 1, x - cx, k)
    elif c == RUSTY:                      # the ears, and the fuse between them
        fuse(cv, cx, top + 1, lx * 0.4, k, up=True)
    elif c == BOLT:                       # a small one on the band
        x = cx + lx * 0.4
        fuse(cv, x, top - 1, 0, k)
    elif c == ZIG:                        # a tall cone, banded, the spark its tip
        # one height in every pose, however high the head: it is felt, no spyglass
        base_y = top + 3.0
        tip = (cx + max(-2.0, min(2.0, lx * 0.8)), base_y - 10.0)
        cone = polygon([(cx - 7, base_y), (tip[0] - 1.0, tip[1]), (tip[0] + 1.0, tip[1]),
                        (cx + 7, base_y)])
        cv.paint(dilate(cone), False)
        cv.part(cone, "white", (cx, top), light=False)
        mid = (tip[1] + base_y) / 2.0
        cv.paint(cone & (Y > mid - 1.5) & (Y < mid + 1.5), True)
        cv.paint(rect(cx - 9, base_y - 1, cx + 9, base_y + 1.5, 1), True)
        spark(cv, tip[0], tip[1], 0)     # a pom: the same ball in every pose
        fuse(cv, tip[0] + 3, tip[1] + 4, 0, k)


SPARKS = [                     # '#' black: a solid ball, then a star
    [".###.", "#####", "#####", "#####", ".###."],
    ["..#..", "#####", ".###.", "#####", "..#.."],
]
SMALL_SPARKS = [[".#.", "###", ".#."], ["#.#", ".#.", "#.#"]]


def fuse(cv, x, y, lean, k, up=False):
    """The cord from (x, y), a pixel wide, up to the right or straight up, and
    what burns at its end."""
    y = max(7.0, y)
    x = np.floor(min(x + max(-1.5, min(1.5, lean)), W - 6.0))
    for n in range(3):
        at = x + (0 if up else n)
        cv.paint(rect(at, np.floor(y) - n - 1, at + 1, np.floor(y) - n), True)
    spark(cv, x + (0.5 if up else 3.5), np.floor(y) - 4.5, k, small=True)


def spark(cv, x, y, k, small=False):
    """A small solid shape, never dithered."""
    art = (SMALL_SPARKS if small else SPARKS)[k]
    r = len(art) / 2.0
    x0, y0 = np.floor(x - r + 0.5), np.floor(y - r + 0.5)     # whole pixels, or nothing shows
    ink = np.zeros((CH, CW), bool)
    for j, row in enumerate(art):
        for i, ch in enumerate(row):
            if ch == "#":
                ink |= rect(x0 + i, y0 + j, x0 + 1 + i, y0 + 1 + j)
    cv.paint(ink, True)


def too_high(cv):
    """By how much, in design units, the ink pokes out of the cell's top."""
    ys = np.nonzero((cv.p == 1).any(axis=1))[0]
    return max(0, PAD + 1 - ys.min()) / float(S) if len(ys) else 0


def figure(c, p):
    """The robot in this pose. One too tall for the cell (Zig in his hat) rises
    less, on feet that stay on the ground: moved down whole, he lost them."""
    cv, low = standing(c, p), 0
    while too_high(cv):
        low += too_high(cv)
        cv = standing(c, Pose(**dict(p.__dict__, dy=p.dy + low)))
    return cv


def standing(c, p):
    cv = Layers()
    ground = 35
    cx = 12
    bottom = ground - 3 + p.dy
    cy = ground - 14.0 + p.dy + p.sq * 0.5
    lf, rf = p.feet
    side = p.view == "side"
    fx = (12 - 1, 12 + 1) if side else (12 - 4.0, 12 + 4.0)
    for (dx, lift), bx in zip((lf, rf), fx):
        foot(cv, bx + dx, ground - lift)
    torso(cv, c, cx, bottom - 7 + p.sq * 0.5, p)
    hy = bottom - 3
    if p.hands == "up":
        hands = [(3.6, cy - 5), (20.4, cy - 5)]
    elif p.hands == "out":
        hands = [(3.8, hy - 2), (20.2, hy - 2)]
    elif not isinstance(p.hands, str):
        hands = [(cx + p.hx + x, cy + p.hdy + y) for x, y in p.hands]
    elif p.hands == "limp":
        hands = [(5.0, hy + 1.0), (19.0, hy + 1.0)]
    elif p.hands == "apart":
        hands = [(5.2, hy - 0.5), (18.8, hy - 0.5)]
    elif p.hands == "clap":
        hands = [(9.5, hy - 0.5), (14.5, hy - 0.5)]
    elif side:
        hands = [(12 + p.swing * 1.5, hy - 0.5)]
    else:
        hands = [(5.0, hy + p.swing * 0.7), (19.0, hy - p.swing * 0.7)]
    if p.hands == "up":                   # arms first, the head covers their roots
        for (x, y), s in zip(hands, (-1, 1)):
            cv.paint(line(12 + s * 5, bottom - 5, x, y, 3.0), True)
    head(cv, c, cx + p.hx, cy + p.hdy, p)
    front = p.hands in ("apart", "clap") or not isinstance(p.hands, str)
    for (x, y), s in zip(hands, (-1, 1)):
        if not isinstance(p.hands, str):  # on the head or beside it
            cv.paint(superellipse(x, y, 3.0, 3.0, 2.0), False)
        elif front:                       # arms and a white rim, to part them from the body
            cv.paint(line(12 + s * 6, bottom - 5, x, y, 3.4), False)
            cv.paint(line(12 + s * 6, bottom - 5, x, y, 2.0), True)
            cv.paint(superellipse(x, y, 3.8, 3.8, 2.0), False)
        hand(cv, x, y, c)
    if p.hands == "clap":                 # the smack, beside the hands and off the face
        for x0, y0, x1, y1 in ((2.4, hy - 2.6, 4.4, hy - 1.4), (2.4, hy + 2.4, 4.4, hy + 1.2),
                               (21.6, hy - 2.6, 19.6, hy - 1.4), (21.6, hy + 2.4, 19.6, hy + 1.2)):
            mark = line(x0, y0, x1, y1, 1.1)
            cv.paint(dilate(mark), False)
            cv.paint(mark, True)
    if p.flip:
        # mirror the shape, then keep the lamp on the left by shifting nothing
        cv.p = cv.p[:, ::-1]
    return cv


# ------------------------------------------------------------------ poses

#         dy  sq  lag-up  front lifts  side (dx, lift) x2       swing
WALK = [
    (0, 0, 0, (0, 1), ((5, 0), (-5, 1)), 1),        # contact
    (1, 2, -2, (0, 3), ((3, 0), (-4, 3)), 1),       # down
    (-2, -2, 2, (0, 4), ((0, 0), (-1, 5)), 0),      # pass
    (0, 0, 0, (1, 0), ((-5, 1), (5, 0)), -1),
    (1, 2, -2, (3, 0), ((-4, 3), (3, 0)), -1),
    (-2, -2, 2, (4, 0), ((-1, 5), (0, 0)), 0),
]
SWAY = [1, 2, 1, -1, -2, -1]


def walk_pose(d, f):
    view = {1: "back", 2: "front", 3: "side", 4: "side"}[d]
    if f is None:
        return Pose(view=view, flip=(d == 3))
    dy, sq, up, lifts, sfeet, swing = WALK[f]
    if view == "side":
        return Pose(view=view, flip=(d == 3), dy=dy, sq=sq, lag=(-2 - (f % 3 == 1), up),
                    feet=sfeet, swing=swing * 3)
    return Pose(view=view, dy=dy, sq=sq, lag=(SWAY[f], up), feet=((0, lifts[0]), (0, lifts[1])),
                swing=swing * 2)


IDLE = [
    Pose(sq=2, dy=0, lag=(0, -1)),
    Pose(mood="blink"),
    Pose(turn=-2, hx=-1, lag=(2, 0)),
    Pose(turn=2, hx=1, lag=(-2, 0)),
]

WIN = [
    Pose(mood="happy", sq=4, hands="out", lag=(0, -3), feet=((-1, 0), (1, 0))),
    Pose(mood="happy", sq=-3, dy=-3, hands="up", lag=(0, 2), feet=((1, 2), (-1, 2))),
    Pose(mood="happy", dy=-4, hands="up", lag=(1, 0), feet=((-2, 5), (2, 5))),
    Pose(mood="happy", sq=2, hands="up", lag=(0, -3)),
    Pose(mood="happy", hx=-1, hands="up", lag=(3, 0), feet=((0, 0), (3, 5))),
    Pose(mood="happy", hx=1, hands="up", lag=(-3, 0), feet=((-3, 5), (0, 0))),
]


def poof(cv, x, y, r):
    cv.part(superellipse(x, y, r, r, 2.0), "white", (x, y), light=(r > 2.5))


def tiny(cv, c):
    """The bomber no bigger than its puff of smoke: a head, two eyes, and what
    is on top."""
    x, y = 12, 26
    if c == PIP:
        cv.paint(rect(x - 0.5, y - 9, x + 0.5, y - 4), True)
        cv.paint(superellipse(x, y - 9, 2.2, 2.2, 2.0), True)
    elif c == RUSTY:
        for s in (-1, 1):
            cv.paint(polygon([(x + s * 5, y - 9), (x + s * 5, y - 2), (x, y - 3)]), True)
    elif c == ZIG:
        cv.part(polygon([(x - 5, y - 3), (x, y - 11), (x + 5, y - 3)]), "white", light=False)
        cv.paint(rect(x - 1, y - 12, x + 1, y - 9), True)
    cv.part(superellipse(x, y, 5.5, 4.6, 3.0), "black" if c == RUSTY else "white", light=False)
    if c == BOLT:
        cv.paint(superellipse(x, y - 3, 6.5, 3.2, 2.0) & (Y < y - 2), True)
        for s in (-1, 1):
            cv.paint(rect(x + s * 5.5 - 1.5, y - 2, x + s * 5.5 + 1.5, y + 3), True)
    for s in (-1, 1):
        cv.paint(rect(x + s * 2 - 1, y - 1, x + s * 2 + 1, y + 2), c != RUSTY)


def loose_part(cv, c, x, y):
    """A piece of the bomber lying about after a death."""
    p = Pose()
    if c == PIP:
        cv.paint(line(x, y, x + 5, y - 2, 2.0), True)
        cv.part(superellipse(x + 6, y - 2, 2.6, 2.6, 2), "black", light=False)
    elif c == RUSTY:
        cv.part(polygon([(x - 1, y - 4), (x + 7, y), (x - 1, y + 2)]), "black")
    elif c == BOLT:
        cv.part(rect(x, y - 4, x + 6, y + 2, 2), "white", (x, y))
        cv.part(rect(x + 2, y - 2, x + 4, y), "black", light=False)
    else:
        cv.part(polygon([(x - 1, y + 2), (x + 8, y - 1), (x + 1, y - 5)]), "stripes", (x, y))
    return p


def heap(c, k):
    """Death frames 3..7, as in colour: the head flies off on its side, turns
    over, falls on its neck and comes to rest among the parts."""
    cv = Layers()
    t = k - 3
    spread = [4, 6, 7, 8, 8][t]
    pieces = [(12 - spread, 33 - [2, 5, 0, 0, 0][t], "hand"), (12 + spread, 33 - [3, 7, 1, 0, 0][t], "hand"),
              (12 - spread + 2, 34 - [2, 1, 0, 0, 0][t], "foot"), (12 + spread - 2, 34 - [3, 1, 0, 0, 0][t], "foot")]
    for x, y, what in pieces[2:]:
        foot(cv, x, y)
    p = Pose(flick=k, mood="dead", sq=[5, 0, 5, -1, 1][t], lag=(0, [3, 2, -3, 1, 0][t]))
    h = Layers()
    head(h, c, 12, 18.5, p)
    q = h.p
    if t < 2:                             # off, on its side, then turning over
        q = _unsquare(np.rot90(_square(q), -1 - t))
        aside = -3 if c == ZIG else -1        # his hat points out of the cell
        q = np.roll(np.roll(q, [-2, 2][t], 0), [aside, 0][t], 1)
    else:
        q = np.roll(q, 7, 0)
    h.p = q
    foot_of_it = np.nonzero((q == 1).any(axis=1))[0].max() - (PAD + 34)
    # into the cell, the head alone: the feet lie on the ground
    q = np.roll(q, int(too_high(h) * S) - max(0, foot_of_it), 0)
    cv.p = np.where(q > 0, q, cv.p)
    for x, y, what in pieces[:2]:
        hand(cv, x, y - 1, c)
    if t < 4:
        for i, (x, y) in enumerate(((6, 30), (18, 29), (7, 12), (17, 11))[:2 if t == 0 else 4]):
            r = [4.2, 4.0, 3.6, 3.0][t] - (i > 1) * 0.6
            poof(cv, x, y - t, r)
    return cv


def _square(q):
    """Cut the head's square out of the canvas so it can be rotated."""
    cy, cx = int(18.5) + PAD, 12 + PAD
    r = 16
    out = np.zeros((2 * r, 2 * r), q.dtype)
    ys, xs = max(0, cy - r), max(0, cx - r)
    part = q[ys:cy + r, xs:cx + r]
    out[ys - (cy - r):ys - (cy - r) + part.shape[0], xs - (cx - r):xs - (cx - r) + part.shape[1]] = part
    return out


def _unsquare(s):
    cy, cx = int(18.5) + PAD, 12 + PAD
    r = 16
    out = np.zeros((CH + 2 * r, CW + 2 * r), s.dtype)
    out[cy:cy + 2 * r, cx:cx + 2 * r] = s
    return out[r:r + CH, r:r + CW]


def flicked(p, pose):
    p.flick = pose
    return p


# the podium's columns (artdefs.h ART_BIG_*), all seen face on
SLUMP = dict(mood="sad", hands="limp", sq=2, hdy=2, hx=-1, lag=(3, 3))
PODIUM = [
    Pose(),                                                     # rest
    IDLE[1],                                                    # blink
    IDLE[0],                                                    # breathe
] + WIN[:4] + [
    Pose(**SLUMP),
    Pose(**dict(SLUMP, mood="blink", sq=3, hdy=3, lag=(3, 4))),     # sigh
    Pose(hands="apart", hx=-1, lag=(1, 0)),
    Pose(hands="clap", mood="happy", sq=1, hx=1, lag=(-1, -1)),
]


def fine_image(c, pose, scale, flick=0, **change):
    """A pose finer than the game's own: twice for the big sheet, three times for
    the title, which so shows the very robots that are played."""
    set_scale(scale)
    try:
        return figure(c, flicked(Pose(**dict(pose.__dict__, **change)), flick)).image()
    finally:
        set_scale(1)


def podium_image(c, col):
    """A column of the big sheet."""
    return fine_image(c, PODIUM[col], 2, col)


def pose_image(c, pose):
    if pose < A["ART_POSE_IDLE"]:
        d, f = pose // 7 + 1, pose % 7
        return figure(c, flicked(walk_pose(d, None if f == 0 else f - 1), pose)).image()
    if pose < A["ART_POSE_DEATH"]:
        return figure(c, flicked(IDLE[pose - A["ART_POSE_IDLE"]], pose)).image()
    if pose < A["ART_POSE_WIN"]:
        k = pose - A["ART_POSE_DEATH"]
        if k == 0:
            return figure(c, Pose(flick=pose, mood="dead", hands="out", dy=-2, lag=(-3, -1),
                                  feet=((-1, 2), (1, 2)))).image(invert=True, thick=False)
        if k == 1:
            return figure(c, Pose(flick=pose, mood="dead", hands="out", sq=5, lag=(0, -3))).image(thick=False)
        if k == 2:
            cv = figure(c, Pose(flick=pose, mood="dead", hands="up", sq=-3, dy=-4, lag=(2, 2),
                                feet=((-2, 5), (2, 5))))
            return cv.image(thick=False)
        return heap(c, k).image(thick=False)
    if pose < A["ART_POSE_SPAWN"]:
        return figure(c, flicked(WIN[pose - A["ART_POSE_WIN"]], pose)).image()
    k = pose - A["ART_POSE_SPAWN"]
    if k == 0:
        cv = Layers()
        tiny(cv, c)
        for x, y, r in ((4.5, 31.4, 3.5), (19.5, 31.4, 3.5), (12, 32.5, 2.5)):
            poof(cv, x, y, r)
        return cv.image(thick=False)
    if k == 1:
        cv = figure(c, Pose(flick=pose, sq=-4, dy=-3, hands="up", lag=(0, 2), feet=((1, 4), (-1, 4))))
        for x, y in ((4.0, 32), (20.0, 32)):
            poof(cv, x, y, 2.8)
        return cv.image(thick=False)
    if k == 2:
        return figure(c, Pose(flick=pose, mood="blink", sq=6, hands="out", lag=(0, -3), feet=((-2, 0), (2, 0)))).image()
    return figure(c, Pose(flick=pose, mood="happy", sq=-1, hands="out", lag=(0, 1))).image()


# The SE's draw time follows the bytes a sprite covers, a byte to each 8 pixels
# of a row. These (colour, pose) cells have a ceiling; a sliver of halo goes.
CEILING = {(PIP, 41): 96, (ZIG, 35): 95}


def trim(img, ceiling):
    """Give up bytes that hold only halo, the fewest pixels first."""
    a = np.array(img)
    opaque = a[..., 3] > 0
    ink = opaque & (a[..., 0] == 0)
    spans = [(int(opaque[y, x:x + 8].sum()), y, x) for y in range(a.shape[0])
             for x in range(0, W, 8) if opaque[y, x:x + 8].any()]
    over = len(spans) - ceiling
    for _, y, x in sorted(spans):
        if over > 0 and not ink[y, x:x + 8].any():
            a[y, x:x + 8] = 0
            over -= 1
    assert over <= 0, "cannot trim to %d" % ceiling
    return Image.fromarray(a, "RGBA")


def floor_row(img):
    """The last row of a cell is mostly white halo under the feet, on the SE's
    white floor: nothing to see and a row to draw. Left out."""
    a = np.array(img)
    if not ((a[-1, :, 3] > 0) & (a[-1, :, 0] == 0)).any():
        a[-1] = 0
    return Image.fromarray(a, "RGBA")


def players():
    s = blank_sheet("players", W)
    for c in range(A["ART_COLOURS"]):
        for p in range(A["ART_POSES"]):
            img = pose_image(c, p)
            if (c, p) in CEILING:
                img = trim(img, CEILING[(c, p)])
            img = floor_row(img)
            put(s, "players", W, p % A["ART_POSE_COLS"], c * A["ART_POSE_ROWS"] + p // A["ART_POSE_COLS"],
                img)
    return s
