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

W, H = 24, 36
PAD = 8                     # working margin, cut off at the end
CW, CH = W + 2 * PAD, H + 2 * PAD
YY, XX = np.mgrid[0:CH, 0:CW]
X = XX - PAD + 0.5          # cell coordinates of pixel centres
Y = YY - PAD + 0.5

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
        self.paint(mask, True)
        ox, oy = int(round(origin[0])) + PAD, int(round(origin[1])) + PAD
        lx, ly = XX - ox, YY - oy         # pattern travels with the part
        if fill == "white":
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

    def image(self, invert=False, halo=True):
        ink = self.p > 0
        a = np.zeros((CH, CW, 4), np.uint8)
        black, white = self.p == 1, self.p == 2
        if invert:
            black, white = white, black
        a[black] = (0, 0, 0, 255)
        a[white] = (255, 255, 255, 255)
        if halo:
            ring = dilate(ink) & ~ink
            if invert:                    # the flash of the hit: a fat black rim
                ring = dilate(dilate(ink)) & ~ink
            a[ring] = (0, 0, 0, 255) if invert else (255, 255, 255, 255)
        return Image.fromarray(a[PAD:PAD + H, PAD:PAD + W], "RGBA")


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
        self.hands = "down"         # down, up, out
        self.swing = 0              # hand swing
        self.mood = "open"
        self.invert = False
        self.flick = 0              # which way the fuse sparks
        self.__dict__.update(kw)


# ------------------------------------------------------------------ parts

def foot(cv, x, y):
    m = superellipse(x, y - 2.0, 3.6, 2.4, 2.6)
    cv.part(m, "black", light=False)
    cv.paint(rect(x - 2, y - 3.6, x, y - 2.6), False)


def hand(cv, x, y, c):
    m = superellipse(x, y, 2.7, 2.7, 2.0)
    cv.part(m, "black" if c == RUSTY else "white", (x, y), light=(c != RUSTY))
    if c == RUSTY:
        cv.paint(rect(x - 1.5, y - 1.5, x - 0.5, y - 0.5), False)


def torso(cv, c, cx, top, p):
    m = polygon([(cx - 5, top), (cx + 5, top), (cx + 6.5, top + 8), (cx - 6.5, top + 8)])
    cv.part(m, FILL[c], (cx, top))
    cv.paint(rect(cx - 6, top + 5, cx + 6, top + 6) & erode(m), True)     # belt
    cv.paint(rect(cx - 6, top + 6, cx + 6, top + 7) & erode(m), False)
    if p.view == "front":
        cv.paint(rect(cx - 2, top + 2, cx + 2, top + 5, 1), True)         # chest lamp
        cv.paint(rect(cx - 1, top + 3, cx, top + 4), False)


def head_mask(c, cx, cy, a, b):
    if c == PIP:
        return superellipse(cx, cy, a, b, 2.3)
    if c == RUSTY:
        return rect(cx - a, cy - b, cx + a, cy + b, 3)
    if c == BOLT:
        return superellipse(cx, cy, a - 1, b, 3.6)
    return superellipse(cx, cy, a - 0.3, b - 0.3, 2.1)


def visor(cv, c, cx, cy, p, head):
    """Screen face with two glowing eyes."""
    if p.view == "back":
        cv.paint(rect(cx - 4, cy - 2, cx + 4, cy + 3, 1) & head, True)
        cv.paint(rect(cx - 3, cy - 1, cx + 3, cy + 2) & head, False)
        for k in (-2, 0, 2):
            cv.paint(rect(cx + k - 0.5, cy - 1, cx + k + 0.5, cy + 2) & head, True)
        return
    t = p.turn
    if p.view == "side":
        x0, x1 = cx - 1, cx + 9
        eyes = [(cx + 1, 3), (cx + 6, 2)]
    else:
        x0, x1 = cx - 8 + t, cx + 8 + t
        eyes = [(cx - 5 + t, 3), (cx + 2 + t, 3)]
    y0, y1 = cy - 3, cy + 4
    glass = rect(x0, y0, x1, y1, 2)
    inside = erode(head)
    if c in (RUSTY, BOLT, ZIG):           # a white bezel against a busy fill
        cv.paint(rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 2) & inside, False)
    cv.paint(glass & inside, True)
    ey = cy - 2
    for ex, ew in eyes:
        if p.mood == "open":
            cv.paint(rect(ex, ey, ex + ew, ey + 5) & inside, False)
            cv.paint(rect(ex + ew - 1, ey + 3, ex + ew, ey + 5) & inside, True)
        elif p.mood == "blink":
            cv.paint(rect(ex, ey + 2, ex + ew, ey + 3) & inside, False)
        elif p.mood == "happy":
            for k, dy in enumerate((2, 1, 2)[:ew]):
                cv.paint(rect(ex + k, ey + dy - 1, ex + k + 1, ey + dy + 2) & inside, False)
        else:                             # dead: a cross
            for k in range(3):
                cv.paint(rect(ex + k, ey + k + 1, ex + k + 1, ey + k + 2) & inside, False)
                cv.paint(rect(ex + 2 - k, ey + k + 1, ex + 3 - k, ey + k + 2) & inside, False)


def loose_behind(cv, c, cx, cy, a, b, p):
    """The parts that stick out from behind the head."""
    lx, ly = p.lag
    top = cy - b
    if c == RUSTY:
        for s in (-1, 1):
            if p.view == "side":
                base = cx + (-4 if s < 0 else 4)
                tip = (base - 2 + lx, top - 8 + ly)
            else:
                base = cx + s * 6
                tip = (cx + s * 10.5 + lx, top - 8 + ly - (lx * s > 1))
            ear = polygon([(base - 4.2, top + 4), tip, (base + 4.2, top + 4)])
            cv.part(ear, "black")
            if p.view != "back":
                cv.paint(polygon([(base - 1.6, top + 2), ((tip[0] + base) / 2.0, top - 4 + ly / 2.0),
                                  (base + 1.6, top + 2)]), False)
    elif c == PIP:
        tip = (cx + lx * 1.5, top - 6 + ly)
        stalk = line(cx, top + 1, cx + lx * 0.4, top - 3 + ly * 0.5, 2.0) | \
            line(cx + lx * 0.4, top - 3 + ly * 0.5, tip[0], tip[1], 2.0)
        cv.paint(stalk, True)
        ball = superellipse(tip[0], tip[1], 3.6, 3.6, 2.0)
        cv.part(ball, "black", tip, light=False)
        cv.paint(rect(tip[0] - 2, tip[1] - 2, tip[0], tip[1]), False)
    elif c == BOLT:
        band = superellipse(cx + lx * 0.5, cy - 1 + ly, a + 0.6, b + 2.6, 2.4) & \
            ~superellipse(cx + lx * 0.5, cy - 1 + ly, a - 2.2, b - 0.2, 2.4) & (Y < cy)
        cv.part(band, "white", light=False)
        cv.part(rect(cx - 2 + lx, top - 5 + ly, cx + 2 + lx, top - 1 + ly, 1), "black", light=False)
    else:
        pass


def loose_front(cv, c, cx, cy, a, b, p):
    lx, ly = p.lag
    top = cy - b
    if c == BOLT:
        sides = (-1, 1) if p.view != "side" else (-1,)
        for s in sides:
            px = cx + s * (a - 0.5) if p.view != "side" else cx - 6
            cup = rect(px - 3, cy - 5 + ly, px + 3, cy + 5 + ly, 2)
            cv.part(cup, "white", (px, cy))
            cv.part(rect(px - 1.5, cy - 2 + ly, px + 1.5, cy + 2 + ly), "black", light=False)
    elif c == ZIG:
        tip = (cx + lx * 1.6, top - 9 + ly)
        base_y = top + 3.5
        cone = polygon([(cx - 7, base_y), tip, (cx + 7, base_y)])
        cv.part(cone, "white", (cx, top))
        rows = np.floor((Y - base_y - 1.0) / 3.0).astype(int) % 2 == 1
        cv.paint(erode(cone) & rows, True)
        cv.part(rect(cx - 8.5, base_y - 1.5, cx + 8.5, base_y + 1.5, 1), "white", light=False)
        ball = superellipse(tip[0], tip[1], 2.6, 2.6, 2.0)
        cv.part(ball, "white", tip, light=False)
    elif c == PIP:
        sides = (-1, 1) if p.view != "side" else (-1,)
        for s in sides:
            px = cx + s * (a - 0.2) if p.view != "side" else cx - 5
            cv.part(rect(px - 2, cy - 3, px + 2, cy + 3, 1), "white", (px, cy))


def head(cv, c, cx, cy, p):
    a, b = 9.6 + p.sq * 0.5, 7.6 - p.sq * 0.5
    loose_behind(cv, c, cx, cy, a, b, p)
    m = head_mask(c, cx, cy, a, b)
    cv.part(m, FILL[c], (cx, cy))
    visor(cv, c, cx, cy, p, m)
    loose_front(cv, c, cx, cy, a, b, p)
    fuse(cv, c, cx, cy - b, p)


def fuse(cv, c, cx, top, p):
    """A cord out of the top of the head and a spark that flickers and sways."""
    lx, ly = p.lag
    if c == PIP:
        pts = [(cx + 4, top + 1), (cx + 6.5, top - 3), (cx + 8 + lx * 0.5, top - 4.5 + ly * 0.5)]
    elif c == RUSTY:
        pts = [(cx, top + 1), (cx - 1, top - 3), (cx + lx, top - 6 + ly * 0.5)]
    elif c == BOLT:
        pts = [(cx + 1, top - 3), (cx + 2, top - 6), (cx + 5 + lx, top - 7 + ly * 0.5)]
    else:
        tx, ty = cx + lx * 1.6, top - 9 + ly
        pts = [(tx + 1.5, ty), (tx + 4, ty - 1), (tx + 6 + lx * 0.5, ty + 1.5)]
    sx = min(max(pts[-1][0], 3.0), W - 4.0)
    sy = max(pts[-1][1], 3.5)
    pts[-1] = (sx, sy)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        cv.paint(line(x0, y0, x1, y1, 3.6), False)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        cv.paint(line(x0, y0, x1, y1, 1.8), True)
    spark(cv, int(sx) + 0.5, int(sy) + 0.5, p.flick % 3)


SPARKS = [                     # '#' black, 'o' white, '.' as it is
    ["...#...", "..#o#..", "###o###", "#ooooo#", "###o###", "..#o#..", "...#..."],
    ["##...##", "#o#.#o#", ".#o#o#.", "..#o#..", ".#o#o#.", "#o#.#o#", "##...##"],
    ["..###..", ".#ooo#.", "#oo#oo#", "#o###o#", "#oo#oo#", ".#ooo#.", "..###.."],
]


def spark(cv, x, y, k):
    """A solid star on a white patch, so it never turns to noise."""
    cv.paint(superellipse(x, y, 3.2, 3.2, 1.3), False)
    for j, row in enumerate(SPARKS[k]):
        for i, ch in enumerate(row):
            if ch != ".":
                cv.paint(rect(x - 3.5 + i, y - 3.5 + j, x - 2.5 + i, y - 2.5 + j), ch == "#")


def figure(c, p):
    cv = Layers()
    ground = 35
    cx = 12
    bottom = ground - 3 + p.dy
    cy = ground - 15.5 + p.dy + p.sq * 0.5
    lf, rf = p.feet
    side = p.view == "side"
    fx = (12 - 1, 12 + 1) if side else (12 - 4.8, 12 + 4.8)
    for (dx, lift), bx in zip((lf, rf), fx):
        foot(cv, bx + dx, ground - lift)
    torso(cv, c, cx, bottom - 9 + p.sq * 0.5, p)
    hy = bottom - 6
    if p.hands == "up":
        hands = [(3, cy - 4), (21, cy - 4)]
    elif p.hands == "out":
        hands = [(2.5, hy - 2), (21.5, hy - 2)]
    elif side:
        hands = [(12 + p.swing * 1.5, hy + 0.5)]
    else:
        hands = [(4.5, hy + p.swing), (19.5, hy - p.swing)]
    if p.hands == "up":                   # arms first, the head covers their roots
        for (x, y), s in zip(hands, (-1, 1)):
            cv.paint(line(12 + s * 5, bottom - 7, x, y, 3.0), True)
    head(cv, c, cx + p.hx, cy, p)
    for x, y in hands:
        hand(cv, x, y, c)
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
    Pose(turn=-3, hx=-1, lag=(2, 0)),
    Pose(turn=3, hx=1, lag=(-2, 0)),
]

WIN = [
    Pose(mood="happy", sq=4, hands="out", lag=(0, -3), feet=((-1, 0), (1, 0))),
    Pose(mood="happy", sq=-3, dy=-3, hands="up", lag=(0, 2), feet=((1, 2), (-1, 2))),
    Pose(mood="happy", dy=-4, hands="up", lag=(1, 0), feet=((-2, 5), (2, 5))),
    Pose(mood="happy", sq=2, hands="up", lag=(0, -3)),
    Pose(mood="happy", hx=-2, hands="up", lag=(3, 0), feet=((0, 0), (3, 5))),
    Pose(mood="happy", hx=2, hands="up", lag=(-3, 0), feet=((-3, 5), (0, 0))),
]


def poof(cv, x, y, r):
    cv.part(superellipse(x, y, r, r, 2.0), "white", (x, y), light=(r > 2.5))


def star(cv, x, y, r):
    """A four-pointed sparkle with sharp arms."""
    m = (np.sqrt(np.abs(X - x) / r) + np.sqrt(np.abs(Y - y) / r)) <= 1.12
    cv.paint(dilate(m), True)
    cv.paint(m, False)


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
    """Death frames 3..7: the head tumbles down into a heap of parts."""
    cv = Layers()
    t = k - 3
    spread = [4, 6, 8, 9, 9][t]
    fall = [-6, -1, 6, 7, 7][t]
    pieces = [(12 - spread, 33 - [8, 5, 0, 0, 0][t], "hand"), (12 + spread, 33 - [10, 7, 1, 0, 0][t], "hand"),
              (12 - spread + 2, 34 - [2, 1, 0, 0, 0][t], "foot"), (12 + spread - 2, 34 - [3, 1, 0, 0, 0][t], "foot")]
    for x, y, what in pieces[2:]:
        foot(cv, x, y)
    torso_y = [23, 25, 27, 28, 28][t]
    cv.part(polygon([(8, torso_y), (16, torso_y - [3, 1, 0, 0, 0][t]), (18, torso_y + 6), (6, torso_y + 6)]),
            FILL[c], (12, torso_y))
    p = Pose(flick=k, mood="dead", sq=[0, 0, 5, -1, 1][t], lag=(0, [1, 2, -3, 1, 0][t]))
    h = Layers()
    head(h, c, 12, 18.5, p)
    q = h.p
    if t == 0:                            # still on its spring, lolling away
        q = np.roll(np.roll(q, -5, 0), 2, 1)
        zig = [(12, torso_y), (9, torso_y - 2), (16, torso_y - 4), (11, torso_y - 6), (14, torso_y - 8)]
        for (x0, y0), (x1, y1) in zip(zig, zig[1:]):
            cv.paint(line(x0, y0, x1, y1, 3.6), False)
            cv.paint(line(x0, y0, x1, y1, 1.8), True)
    elif t == 1:                          # off, and turning over
        q = _unsquare(np.rot90(_square(q), 2))
        q = np.roll(q, -2, 0)
    else:
        q = np.roll(q, fall + [0, 0, 1, 0, 0][t], 0)
    cv.p = np.where(q > 0, q, cv.p)
    for x, y, what in pieces[:2]:
        hand(cv, x, y - 1, c)
    if t < 4:
        for i, (x, y) in enumerate(((3, 30), (21, 29), (7, 12), (18, 11))):
            r = [4.2, 4.0, 3.6, 3.0][t] - (i > 1) * 0.6
            poof(cv, x - t * (x < 12) * 0.5, y - t, r)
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
                                  feet=((-1, 2), (1, 2)))).image(invert=True)
        if k == 1:
            return figure(c, Pose(flick=pose, mood="dead", hands="out", sq=5, lag=(0, -3))).image()
        if k == 2:
            cv = figure(c, Pose(flick=pose, mood="dead", hands="up", sq=-3, dy=-4, lag=(2, 2),
                                feet=((-2, 1), (2, 1))))
            return cv.image()
        return heap(c, k).image()
    if pose < A["ART_POSE_SPAWN"]:
        return figure(c, flicked(WIN[pose - A["ART_POSE_WIN"]], pose)).image()
    k = pose - A["ART_POSE_SPAWN"]
    if k == 0:
        cv = Layers()
        star(cv, 12, 24, 9)
        for x, y in ((5, 17), (19, 16), (4, 31), (20, 30)):
            star(cv, x, y, 3)
        return cv.image()
    if k == 1:
        cv = figure(c, Pose(flick=pose, sq=-4, dy=-3, hands="up", lag=(0, 2), feet=((1, 1), (-1, 1))))
        for x, y in ((2.5, 32), (21.5, 32)):
            poof(cv, x, y, 2.8)
        return cv.image()
    if k == 2:
        return figure(c, Pose(flick=pose, mood="blink", sq=6, hands="out", lag=(0, -3), feet=((-2, 0), (2, 0)))).image()
    return figure(c, Pose(flick=pose, mood="happy", sq=-1, hands="out", lag=(0, 1))).image()


def players():
    s = blank_sheet("players", W)
    for c in range(A["ART_COLOURS"]):
        for p in range(A["ART_POSES"]):
            put(s, "players", W, p % A["ART_POSE_COLS"], c * A["ART_POSE_ROWS"] + p // A["ART_POSE_COLS"],
                pose_image(c, p))
    return s
