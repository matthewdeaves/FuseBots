"""The pieces of the menus, the score cards and the panel, as models: a
workshop with a bench, enamel signs, crates, drawers and a lit fuse.

  blender -b -P tools/art/ui/ui.py -- OUTDIR [NAME PREFIX,... [OVER]]

Each picture is rendered two pixels to the unit; the unit is a pixel of the
colour Macs, so the renders are the SDL size and cut.sh halves them."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *  # noqa: E402,F403

ARGS = sys.argv[sys.argv.index("--") + 1:]
STATES = ("rest", "chosen", "pressed", "off")


# ---- the workshop ----------------------------------------------------------

BENCH_Y = 206           # where the bench top meets the wall


def wall(w, h):
    for j in range(8):
        for i in range(21):
            t = (i * 7 + j * 5) % 3
            box(i * 32 - 16 + .8, j * 32 - 8 + .8, i * 32 + 16 - .8, j * 32 + 24 - .8, -30, -22 - t * .4,
                mat(("39456e", "354068", "3c4872")[t]), 2.2)
    box(-4, -4, w + 4, BENCH_Y + 4, -34, -27, mat("0c1022"))


def hang(x, y):
    """The hook a tool hangs from."""
    disc(x, y, 3, -22, -17, mat(STEEL, "metal"), 16, .8)


def tools():
    """Kept close to the wall's own tone: robots stand before them. They hang
    whole between the cards' plate, which ends at 92, and the lobby's crates,
    which begin at 150."""
    iron, grip = mat("6a7698", "metal"), mat("4a3a4c", "wood", "y", .25)
    x, y = 160, 101                                 # a hammer
    hang(x, y - 2)
    slab([(x - 14, y - 2), (x + 7, y - 2), (x + 13, y + 1), (x + 7, y + 8), (x - 14, y + 8)], -20, -10, iron, 1.6)
    box(x - 3.2, y + 6, x + 3.2, y + 45, -18, -11, grip, 2.4)
    x, y = 480, 97                                  # a spanner
    hang(x, y + 2)
    for v, k in ((y + 3, 1), (y + 45, -1)):
        pts = [(x + 10 * math.cos(math.radians(a)), v + k * 8.6 * math.sin(math.radians(a))) for a in range(-50, 231, 20)]
        slab((pts + [(x - 3.6, v - k * 6.4), (x - 3, v + k * .7), (x + 3, v + k * .7), (x + 3.6, v - k * 6.4)])[::k], -19, -12, iron, 1.2)
    box(x - 3.8, y + 10, x + 3.8, y + 38, -19, -13, iron, 1.6)
    x, y = 320, 116                                 # a coil of fuse
    hang(x, y - 15)
    for r in (17, 13, 9):
        fuse([(x + r * math.cos(math.tau * i / 40), y + r * math.sin(math.tau * i / 40)) for i in range(41)],
             -17 + (17 - r) * .3, 2.2, 6, "7c7484", "4c4860")
    fuse([(p.x, p.y) for p in smooth([(x + 16, y + 4, 0), (x + 19, y + 13, 0), (x + 13, y + 20, 0), (x + 17, y + 29, 0)])],
         -16, 1.9, 6, "7c7484", "4c4860")


def shade(x):
    """A lamp over a seat, and its pool of light on the wall."""
    iron = mat("44507c", "metal")
    tube([(x, -6, 0), (x, 8, 0)], 1.4, mat("20263e"))
    slab([(x - 7, 6), (x + 7, 6), (x + 22, 24), (x - 22, 24)], -10, 10, iron, 3)
    ball(x, 25, 2, 6, mat("ffe6a4", glow=2.2), 1, 1.3, .8)
    lamp(x, 44, 30, 110000, "ffc880", 8)
    lamp(x, 104, 60, 190000, "ffc880", 14)


def boards(x0, y0, x1, y1, z, high, h, depth=.35, seed=1):
    r = random.Random(seed)
    y = y0
    while y < y1:
        x = x0 - r.randrange(160)
        while x < x1:
            e = x + r.randrange(200, 340)
            box(max(x, x0 - 4) + .6, y + .6, min(e, x1 + 4) - .6, min(y + high, y1 + 4) - .6, z - 8, z + r.random() * .5,
                mat(h, "wood", "x", depth), 1.6)
            x = e
        y += high
    box(x0 - 4, y0, x1 + 4, y1 + 4, z - 14, z - 6, mat("120a06"))


def shop(w, h):
    wall(w, h)
    tools()
    for i in range(4):
        shade(80 + 160 * i)
    boards(-4, BENCH_Y + 12, w + 4, h, -10, 34, "4a2c18", .3, 3)
    box(-4, BENCH_Y - 4, w + 4, BENCH_Y + 12, -20, 12, mat(WOOD, "wood", "x", .35), 3)       # the bench's edge
    box(-4, BENCH_Y + 12, w + 4, BENCH_Y + 15, -10, -2, mat(BENCH_DARK))
    for x in (9, w - 9):                                                                    # its steel corners
        box(x - 12, BENCH_Y - 5, x + 12, BENCH_Y + 13, -10, 13.5, mat(STEEL, "metal"), 1.5)
        screw(x, BENCH_Y + 4, 14, 3, STEEL_LIGHT)


# ---- signs, plates, buttons --------------------------------------------------

def board(w, h):
    """The sign over a screen: dark blue enamel in a steel frame."""
    round_box(1, 1, w - 1, h - 1, 6, -6, 0, mat(STEEL, "metal"), 1.6)
    round_box(4, 4, w - 4, h - 4, 4, -4, .6, mat(STEEL_DARK, "metal"), .8)
    round_box(6, 6, w - 6, h - 6, 4, -4, 1.6, mat(NAVY, "enamel"), 1.4)
    box(15, 7, w - 15, h - 7, -4, 1.8, mat("202e6c", "flat"))
    for x in (11, w - 11):
        for y in (11, h - 11):
            bolt(x, y, 2, 2.0)


def around(x0, y0, x1, y1, r):
    """Clockwise round a box from the middle of its left side."""
    pts = [(x0, (y0 + y1) / 2), (x0, y0 + r)]
    for cx, cy, a in ((x0 + r, y0 + r, 180), (x1 - r, y0 + r, 270), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90)):
        pts += [(cx + r * math.cos(math.radians(a + i * 18)), cy + r * math.sin(math.radians(a + i * 18)))
                for i in range(6)]
    return pts + [(x0, (y0 + y1) / 2)]


def corners(w, h, d):
    """Where a frame's screws go: in its corners, the only parts of it that
    are never repeated (Ui_Frame)."""
    return [(x, y) for x in (d, w - d) for y in (d, h - d)]


def button(state):
    """Enamel on steel. Chosen, a fuse lies round it (the spark at its end is
    a piece of its own); pressed, it is sunk and dark; off, the enamel is gone."""
    def build(w, h):
        m = 4
        if state == "pressed":
            round_box(m - 1, m - 1, w - m + 1, h - m + 1, 5, -8, -3, mat(STEEL_DARK, "metal"), 1)
            round_box(m + 3, m + 3, w - m - 3, h - m - 3, 3, -6, -2.6, mat("a85e08", "enamel"), .6)
            box(m + 9.5, m + 5, w - m - 9.5, h - m - 5, -4, -2.2, mat("a85e08", "flat"))
            for x, y in corners(w, h, m + 5.6):
                screw(x, y, -2.4, 1.5, STEEL_DARK)
            return
        round_box(m - 1, m - 1, w - m + 1, h - m + 1, 5, -8, -2, mat(STEEL_DARK if state == "off" else STEEL, "metal"), 1.6)
        face = {"rest": CREAM, "chosen": YELLOW, "off": "78819c"}[state]
        round_box(m + 1.5, m + 1.5, w - m - 1.5, h - m - 1.5, 4, -4, 1, mat(face, "enamel" if state != "off" else "metal"), 1.6)
        box(m + 9.5, m + 4, w - m - 9.5, h - m - 4, -4, 1.3, mat(face, "flat"))       # calm: words stand here
        for x, y in corners(w, h, m + 5.2):
            screw(x, y, 1.2, 1.7, STEEL_DARK if state == "off" else BRASS)
        if state == "chosen":
            fuse(around(2.8, 2.8, w - 2.8, h - 2.8, 6), 2, 2.1, 8)
    return build


def drawer(state):
    """A setting: the front of a drawer in the bench. The value stands in a
    label holder of its own (ui-value)."""
    def build(w, h):
        m = 3
        face = {"rest": "d09a58", "chosen": "ffd24a", "pressed": "8a5626", "off": "80603c"}[state]
        sunk = state == "pressed"
        round_box(0, 0, w, h, 4, -12, -9, mat("140a06"), 0)
        top = -5 if sunk else 0
        box(m, m, w - m, h - m, -10, top - 1.5, mat({"rest": WOOD_DARK, "chosen": YELLOW_DARK, "pressed": "502c10",
                                                    "off": "4c3420"}[state], "wood", "x", .2), 1.8)
        box(m + 3, m + 3, w - m - 3, h - m - 3, -8, top, mat(face), 1.2)
        box(m + 5, m + 5, w - m - 5, h - m - 5, -8, top + .3, mat(face, "flat"))
        if state == "chosen":
            fuse(around(2.8, 2.8, w - 2.8, h - 2.8, 5), 3, 2.1, 8)
    return build


def value(state):
    """The window with a setting's value: a card in a steel holder."""
    def build(w, h):
        box(0, 0, w, h, -6, 0, mat("6a7288" if state == "off" else STEEL, "metal"), 1.2)
        box(2, 2, w - 2, h - 2, -4, .4, mat(INK))
        box(3, 3, w - 3, h - 3, -3, .8, mat({"rest": "fff6dc", "off": "a89878"}[state], "flat"))
    return build


def plate(w, h):
    """A cream enamel name plate, screwed on."""
    round_box(0, 0, w, h, 3, -6, -1, mat(INK), 0)
    round_box(1, 1, w - 1, h - 1, 3, -4, .5, mat(BRASS, "metal"), .9)
    round_box(2.6, 2.6, w - 2.6, h - 2.6, 2, -3, 1, mat(CREAM, "flat"))


def tag(kind):
    """What lies over the field in play. For a tip, a night blue plate in a steel
    frame, a bolt in each corner; for the name over a robot's head, smaller and
    round, the same in brass."""
    def build(w, h):
        tip = kind == "tip"
        r = 3 if tip else 6
        round_box(0, 0, w, h, r, -6, -1, mat(INK), 0)
        round_box(.8, .8, w - .8, h - .8, r - .6, -4, .5, mat(STEEL if tip else BRASS, "metal"), .9)
        round_box(2.4, 2.4, w - 2.4, h - 2.4, r - 1.8, -3, .8, mat(INK))
        round_box(2.9, 2.9, w - 2.9, h - 2.9, r - 2, -3, 1, mat(NIGHT, "flat"))
        if tip:
            for x in (4.2, w - 4.2):
                for y in (4.2, h - 4.2):
                    ball(x, y, 1, 1.5, mat(STEEL_LIGHT, "metal"), .7)
    return build


def steel(w, h):
    """A steel plate with a dark window for lines of words."""
    round_box(0, 0, w, h, 5, -8, 0, mat("66718f", "metal"), 1.8)
    for x in (6, w - 6):
        for y in (6, h - 6):
            bolt(x, y, .4, 2.0)
    rim(10, 3, w - 10, h - 3, 1.2, -4, .8, mat(STEEL_LIGHT, "metal"), .4)
    box(11, 4, w - 11, h - 4, -4, .6, mat(NIGHT, "flat"))


def clipped(pts, x0, y0, x1, y1):
    """The part of a shape that is inside the box."""
    for axis, line, sign in ((0, x0, 1), (0, x1, -1), (1, y0, 1), (1, y1, -1)):
        out = []
        for a, b in zip(pts, pts[1:] + pts[:1]):
            da, db = sign * (a[axis] - line), sign * (b[axis] - line)
            if da >= 0:
                out.append(a)
            if (da < 0) != (db < 0):
                t = da / (da - db)
                out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
        pts = out
        if not pts:
            break
    return pts


def hazard(w, h):
    """The frame of a question: yellow and black stripes, 16 to the repeat.
    Any size: a stripe that meets a corner is cut there, not left out."""
    round_box(0, 0, w, h, 3, -8, -1, mat(INK), 0)
    n, d = 8, 7                                     # a stripe's width, and how far it leans
    for side, length in ((0, w), (1, h), (2, w), (3, h)):
        bar = ((1.5, 1.5, w - 1.5, 8.5), (1.5, 1.5, 8.5, h - 1.5), (1.5, h - 8.5, w - 1.5, h - 1.5),
               (w - 8.5, 1.5, w - 1.5, h - 1.5))[side]
        for i in range(-2, int(length) // (2 * n) + 2):
            a = i * 2 * n
            pts = [(a, 0), (a + n, 0), (a + n - d, 7), (a - d, 7)]                      # along, across
            if side % 2 == 0:
                pts = [(p, bar[1] + q) for p, q in pts]
            else:
                pts = [(bar[0] + q, p) for p, q in pts][::-1]
            pts = clipped(pts, *bar)
            if len(pts) > 2:
                slab(pts, -3, 0, mat(YELLOW, "enamel"), .3)
    for x in (6, w - 6):
        for y in (6, h - 6):
            box(x - 5, y - 5, x + 5, y + 5, -3, .6, mat(STEEL, "metal"), 1)
            bolt(x, y, 1, 2.0)
    box(9.5, 9.5, w - 9.5, h - 9.5, -3, .4, mat(NIGHT, "flat"))


def key(w, h):
    """A key of the keyboard."""
    round_box(0, 0, w, h, 3, -6, -3, mat("70665a"), 0)
    round_box(.5, 0, w - .5, h - 2, 3, -5, 0, mat("d8ccb0"), 1.2)
    round_box(2.5, 1.5, w - 2.5, h - 4.5, 2, -3, .4, mat("fff6dc", "flat"))


# ---- where the robots stand -----------------------------------------------------

def crate(w, h):
    """A crate with a lid: the middle repeats, so it may be any height."""
    box(5, 6, w - 5, h, -14, -8, mat(WOOD_DARK, "wood", "x", .3))
    y = 10
    while y < h - 1:                                # planks of 16
        box(6, y + .6, w - 6, y + 15.4, -10, -4, mat(WOOD, "wood", "x", .3), 1.4)
        y += 16
    for x in (13, w - 13):                          # posts
        box(x - 8, 8, x + 8, h, -8, -.5, mat(WOOD_DARK, "wood", "y", .25), 1.4)
    for x in (13, w - 13):
        for y in range(17, h, 16):
            disc(x, y, 1.9, -2, .6, mat(STEEL_LIGHT, "metal"), 12, .5)
    box(1, 8, w - 1, 12, -9, .2, mat("3a2010"))     # the lid's shadow
    box(0, 0, w, 10, -12, 8, mat("dca45a", "wood", "x", .3), 1.8)
    box(1, 0, w - 1, 3.4, 0, 9, mat("f4cc8c", "wood", "x", .2), 1)


def rays(w, h):
    """The light behind a winner: brass blades round the rim of a lamp, as the
    workshop would make a sun."""
    cx, cy, n = w / 2, h * .56, 16
    for i in range(n):
        a = math.tau * (i + .5) / n
        c, s = math.cos(a), math.sin(a)
        long, half = w * (.50 if i % 2 else .42), 8.5 if i % 2 else 7
        ridge, foot = 7 if i % 2 else 5, w * .20

        def at(r, side, z, c=c, s=s):
            return cx + r * c - side * s, cy + r * s + side * c, z
        # a blade with a ridge: one side takes the light, the other the shade
        mesh([at(foot, -half, -6), at(long, -1.2, -6), at(long, 1.2, -6), at(foot, half, -6),
              at(foot, 0, ridge), at(long, 0, -4)],
             [(0, 1, 5, 4), (4, 5, 2, 3), (1, 2, 5), (0, 4, 3)], mat("ffb82a" if i % 2 else "d88420", "metal"))
    disc(cx, cy, w * .265, -4, 5, mat(BRASS, "metal"), 64, 2.5)
    disc(cx, cy, w * .235, 0, 6, mat("7a4612"), 64, 1)
    for i in range(n):
        a = math.tau * i / n
        ball(cx + w * .25 * math.cos(a), cy + w * .25 * math.sin(a), 5, 2, mat("fff0c0", "metal"), .7)
    disc(cx, cy, w * .222, 0, 9, mat("ffd860", glow=.4), 72, 5)


def bunting(w, h):
    """Flags in the four robots' colours, for the match: the flat colour that
    the panel writes their names in, so that 256 colours hold it without specks,
    with a darker hem at the cord."""
    colours = (("e9ebf2", "a8b0c8"), ("f0483c", "a82820"), ("4886ff", "2a58c0"), ("ffc61a", "c88410"))
    k = 0
    for x0, x1 in ((-10, w / 2), (w / 2, w + 10)):
        def y(x, x0=x0, x1=x1):
            t = (x - x0) / (x1 - x0)
            return 6 + 84 * t * (1 - t) * .8
        fuse([(x0 + (x1 - x0) * i / 24, y(x0 + (x1 - x0) * i / 24)) for i in range(25)], 0, 1.6, 8)
        n = 9
        for i in range(n):
            x = x0 + (x1 - x0) * (i + .5) / n
            slope = (y(x + 1) - y(x - 1)) / 2
            a, b, tip = (x - 13, y(x - 13) + 1), (x + 13, y(x + 13) + 1), (x - slope * 6, y(x) + 28)
            face, hem = colours[k % 4]
            slab([a, b, tip], -3, -1.4, mat(face, "flat"))
            slab([a, b, (b[0] - 2.4, b[1] + 4.6), (a[0] + 2.4, a[1] + 4.6)], -2, -1.2, mat(hem, "flat"))
            # the half that turns away from the light
            slab([(tip[0], tip[1]), (x, y(x) + 5.6), (b[0] - 2.8, b[1] + 5.2)], -2, -1.3,
                 mat({"e9ebf2": "ccd2e2", "f0483c": "d03a30", "4886ff": "3a72e6", "ffc61a": "eaa814"}[face], "flat"))
            k += 1


# ---- the panel beside the field ----------------------------------------------------

HEAD_H, SLOT_H = 88, 82         # Hud_Layout for 32 pixel tiles


def panel(w, h):
    box(0, 0, w, h, -10, -2, mat("5c6788", "metal"))
    top = 0
    for i in range(5):
        high = HEAD_H if not i else SLOT_H
        round_box(1, top + 1, w - 1, top + high - 1, 4, -4, 0, mat("7482a6", "metal"), 1.6)
        round_box(4.5, top + 4.5, w - 4.5, top + high - 4.5, 3, -3, .3, mat("2c3450"))
        box(6, top + 6, w - 6, top + high - 6, -2, .5, mat(NIGHT, "flat"))
        for x in (5, w - 5):
            for y in (top + 5, top + high - 5):
                bolt(x, y, .6, 2.2)
        top += high


# ---- letters, signs, small things --------------------------------------------------

SET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!():'-.,"
CELL_W, CELL_H = 28, 28


def letters(w, h):
    """The title's letters: gold on a dark red edge."""
    gold = mat("ffbe08", glow=.0)
    b = gold.node_tree.nodes["Principled BSDF"]
    b.inputs["Emission Color"].default_value = rgba("ffbe08")
    b.inputs["Emission Strength"].default_value = .35
    edge = mat("8c1d12")
    for i, c in enumerate(SET):
        x, y = i % 11 * CELL_W, i // 11 * CELL_H
        # Close behind: any further and it fills the openings of A, R and W. It is
        # wider by its bevel, for a grown outline crosses itself in the W.
        words(c, x + 1.9, y + 21.7, 27, 0, edge, 2, .85)
        a = words(c, x + 2.6, y + 21, 27, 5, gold, 1.5, .4, -.1)
        a.location.y += 0


def sign(name):
    return lambda _w, _h: picture(name)


def picture(name):
    """The signs beside the settings, 24 x 24; drawn about their middle."""
    steel_m, ink, white = mat(STEEL_LIGHT, "metal"), mat(INK), mat("fff6dc", "enamel")
    red, gold, blue = mat(RED, "enamel"), mat(YELLOW, "enamel"), mat("2f6fe8", "enamel")

    def bot(x, y, k, body, z=0):
        round_box(x - 8 * k, y - 6 * k, x + 8 * k, y + 7 * k, 4 * k, z - 4, z, body, 1.2)
        round_box(x - 6 * k, y - 3 * k, x + 6 * k, y + 3.6 * k, 2.4 * k, z - 1, z + 1, ink, .5)
        for s in (-1, 1):
            ball(x + s * 2.8 * k, y + .3 * k, z + 1, 1.5 * k, mat("7ff6ff", glow=1.4), .5, .8, 1.2)
        tube([(x, y - 6 * k, z - 1), (x, y - 9 * k, z - 1)], .9 * k, steel_m)
        ball(x, y - 10 * k, z, 1.9 * k, red)

    def robot():
        bot(12, 14, 1.15, white)

    def players():
        bot(8, 11, .8, red, -4)
        bot(16, 15.5, .86, blue, 6)

    def volume():
        slab([(3, 9), (7, 9), (13, 3.5), (13, 20.5), (7, 15), (3, 15)], -3, 2, white, 1)
        for r in (4.5, 8.5):
            tube([(13.5 + r * math.cos(a * .1), 12 + r * math.sin(a * .1), 1) for a in range(-8, 9)], 1.15, gold)

    def bots():
        round_box(4, 7, 20, 20, 3, -4, 0, steel_m, 1.2)
        for x in (8.5, 15.5):
            disc(x, 12.5, 2.4, -1, 1, mat("7ff6ff", glow=1.2), 16)
        box(8, 16.2, 16, 17.8, -1, 1, ink)
        tube([(12, 7, -1), (12, 3.5, -1)], 1, steel_m)
        ball(12, 3.4, 0, 2, gold)

    def skill():
        for i, c in enumerate((mat(GREEN, "enamel"), gold, red)):
            box(3 + i * 6.4, 16 - i * 5.4, 8 + i * 6.4, 21, -3, 1, c, 1)

    def wins():
        slab([(6, 3), (18, 3), (17, 10), (13.6, 13.4), (13.6, 17), (17, 19), (17, 21), (7, 21), (7, 19), (10.4, 17),
              (10.4, 13.4), (7, 10)], -3, 2, gold, 1)
        for s in (-1, 1):
            tube([(12 + s * 6, 5, 0), (12 + s * 9.4, 5.6, 0), (12 + s * 9, 9.6, 0), (12 + s * 5, 11, 0)], 1.1, gold)

    def chart():
        for i in range(3):
            slab([(2 + i * 6.7, 4 + (i % 2) * 2.4), (8.4 + i * 6.7, 6.4 - (i % 2) * 2.4),
                  (8.4 + i * 6.7, 20.4 - (i % 2) * 2.4), (2 + i * 6.7, 18 + (i % 2) * 2.4)], -3, 1,
                 mat(("5fae45", "7a88a8", "a4e4f4")[i], "enamel"), .5)
        for x0, y0, x1, y1 in ((9, 9, 14, 14), (14, 9, 9, 14)):
            tube([(x0, y0, 3), (x1, y1, 3)], 1.2, red)

    def start():                    # a longer blast from the first bomb on
        for k, z, m in ((1, -1, mat("ff5a1c", "enamel")), (.52, 1.4, mat("ffe25a", glow=.7))):
            pts = [(9, 1), (12, 6), (13, 9), (15, 7.4), (16.4, 13), (14.4, 19), (9, 21.6), (3.6, 19), (1.8, 13), (4, 7.6), (6, 10)]
            slab([(9 + (x - 9) * k, 19.6 + (y - 19.6) * k) for x, y in pts], -3, z, m, .7 * k)
        a, b = 1.6, 4.6
        slab([(18.4 + x, 6.4 + y) for x, y in ((-a, -b), (a, -b), (a, -a), (b, -a), (b, a), (a, a), (a, b), (-a, b), (-a, a),
                                               (-b, a), (-b, -a), (-a, -a))], -1, 3, white, .5)

    {"start": start, "robot": robot, "players": players, "volume": volume, "bots": bots, "skill": skill, "wins": wins,
     "chart": chart}[name]()


SIGNS = ("robot", "players", "volume", "bots", "skill", "wins", "chart", "start")


def mark(name):
    return lambda _w, _h: small(name)


def small(name):
    """What a player holds, and what the score card counts: 16 x 16."""
    ink, white = mat(INK), mat("fff6dc", "enamel")

    def shield():
        pts = [(2, 2.4), (8, 1), (14, 2.4), (13.4, 9), (8, 15), (2.6, 9)]
        slab(pts, -3, 0, mat(STEEL_LIGHT, "metal"), .8)
        slab([(8 + (x - 8) * .66, 7.4 + (y - 7.4) * .66) for x, y in pts], -1, 1.5, mat("2f86f0", "enamel"), .6)

    def arrow():
        slab([(1, 6), (8, 6), (8, 2), (15, 8), (8, 14), (8, 10), (1, 10)], -3, 1, mat("ff9a30", "enamel"), .8)

    def boot():
        slab([(4, 1), (10, 1), (10, 7), (14.4, 9.4), (15, 12), (3.4, 12)], -3, 1, mat("ffb21c", "enamel"), .9)
        box(3, 12, 15.4, 14.6, -3, 1.4, white, .6)
        box(3.4, 1, 10.6, 3.4, -2, 1.8, white, .6)

    def bang():
        pts = []
        for i in range(16):
            r = 7.6 if i % 2 else 4.2
            pts.append((8 + r * math.sin(math.tau * i / 16), 8 - r * math.cos(math.tau * i / 16)))
        slab(pts, -3, 0, mat("ff5a1c", "enamel"), .3)
        slab([(8 + (x - 8) * .55, 8 + (y - 8) * .55) for x, y in pts], -1, 1.4, mat("ffe25a", glow=.9), .2)

    def crated():
        box(1.4, 1.4, 14.6, 14.6, -3, 0, mat("8a5626"), .8)
        box(4, 4, 12, 12, -1, .6, mat("d89c50"))
        tube([(3, 13, 1), (13, 3, 1)], 1.3, mat("8a5626"), 6)

    def clock():
        disc(8, 8, 7.2, -3, 0, mat(BRASS, "metal"), 24, .8)
        disc(8, 8, 5.4, -1, .6, white, 24)
        tube([(8, 4.2, 1.2), (8, 8, 1.2), (11, 9.6, 1.2)], .9, ink, 6)

    def lot():
        round_box(1.6, 1.6, 14.4, 14.4, 2.4, -3, 0, white, 1)
        for x, y in ((5, 5), (11, 5), (8, 8), (5, 11), (11, 11)):
            disc(x, y, 1.3, -1, .6, ink, 12)

    def tick():
        disc(8, 8, 7.4, -3, 0, mat(GREEN, "enamel"), 24, .8)
        tube([(4.4, 8.4, 1), (7, 11, 1), (12, 5, 1)], 1.3, white, 8)

    def wait():
        disc(8, 8, 7.4, -3, 0, mat("7c86a4", "enamel"), 24, .8)
        for x in (4.6, 8, 11.4):
            disc(x, 8, 1.3, -1, .8, white, 12)

    def mute():
        slab([(1, 5.6), (4, 5.6), (8, 2), (8, 14), (4, 10.4), (1, 10.4)], -3, 1, white, .7)
        for x0, x1 in ((10, 15), (15, 10)):
            tube([(x0, 5.4, 1), (x1, 10.6, 1)], 1.2, mat("ff563e", glow=.6), 6)

    {"shield": shield, "arrow": arrow, "boot": boot, "bang": bang, "crate": crated, "clock": clock, "lot": lot,
     "tick": tick, "wait": wait, "mute": mute}[name]()


MARKS = ("shield", "arrow", "boot", "bang", "crate", "clock", "lot", "tick", "wait", "mute")


def cross(w, h):
    """Over the portrait of one who is out: two strips of red tape, stuck on."""
    d = w * .40
    for z, k in ((0, 1), (2.4, -1)):
        c, s = math.cos(k * math.pi / 4), math.sin(k * math.pi / 4)
        for half, up, m in ((3.4, 0, mat("5c100c")), (2.3, 1, mat("ff5038", "enamel", glow=.12))):
            pts = [(-d, -half), (d, -half), (d, half), (-d, half)]
            slab([(w / 2 + p * c - q * s, h / 2 + p * s + q * c) for p, q in pts], z - 1.5, z + up, m, .5)


def spark(k):
    """The burning end of the fuse round what is chosen."""
    def build(w, h):
        c = w / 2
        hot, mid = mat("fff6c0", glow=2), mat("ff8a10", glow=1.3)
        for i in range(8):
            a = math.tau * (i + .5 * k) / 8 + .2
            r = c * (.96 if (i + k) % 2 else .66)
            d = .22
            slab([(c + 3 * math.cos(a - 1.2), c + 3 * math.sin(a - 1.2)), (c + r * math.cos(a), c + r * math.sin(a)),
                  (c + 3 * math.cos(a + 1.2), c + 3 * math.sin(a + 1.2))], 0, 1, mid)
            slab([(c + 2 * math.cos(a - 1.2), c + 2 * math.sin(a - 1.2)), (c + r * .7 * math.cos(a + d * 0), c + r * .7 * math.sin(a)),
                  (c + 2 * math.cos(a + 1.2), c + 2 * math.sin(a + 1.2))], 1, 2, mat("ffd84a", glow=1.6))
        disc(c, c, 4.2, 2, 3, hot, 20)
    return build


def falling(w, h):
    """The mark on the tile that the next wall takes: a hazard frame, and an
    arrow down into it. Light on dark, so it is found without colour."""
    n = 8
    box(0, 0, w, h, -3, 0, mat(INK, "flat"))
    for i in range(0, w, n):
        if i // n % 2:
            continue
        for pts in ([(i + 1, 1), (i + 6, 1), (i + 9, 5), (i + 4, 5)], [(w - i - 1, h - 1), (w - i - 6, h - 1), (w - i - 9, h - 5), (w - i - 4, h - 5)],
                    [(1, h - i - 1), (1, h - i - 6), (5, h - i - 9), (5, h - i - 4)], [(w - 1, i + 1), (w - 1, i + 6), (w - 5, i + 9), (w - 5, i + 4)]):
            slab(pts, -1, 1, mat(YELLOW, "enamel"), .2)
    for x0, y0, x1, y1, tone in ((0, 0, w, 1, "7c7698"), (0, 0, 1, h, "7c7698"), (1, h - 1, w, h, "000000"), (w - 1, 1, w, h, "000000")):
        box(x0, y0, x1, y1, 1, 2.4, mat(tone, "flat"))         # an edge: a plate, not a hole
    c = w / 2
    for grow, z, m in ((1.8, 0, mat(INK)), (0, 2, mat("fff6dc", "flat"))):
        slab([(c - 3.4 - grow, 8 - grow), (c + 3.4 + grow, 8 - grow), (c + 3.4 + grow, 14 - grow * .4), (c + 8 + grow * 1.6, 14 - grow * .4),
              (c, 24 + grow * 1.3), (c - 8 - grow * 1.6, 14 - grow * .4), (c - 3.4 - grow, 14 - grow * .4)], z, z + 1, m)


PAPER = 12               # a cell


def paper(w, h):
    """Slips that tumble, a row for each robot's colour: a wide one from the
    front to its edge in four turns, then a narrow one."""
    for row, h0 in enumerate(("f4f6ff", "f0483c", "4886ff", "ffc61a")):
        for col in range(8):
            wide, tall = ((7.8, 8.6), (4.4, 9.6))[col // 4]
            turn, cx, cy = math.radians((8, 38, 56, 70)[col % 4]), PAPER * (col + .5), PAPER * (row + .5)
            tilt, verts, n = math.radians((-14, 9, 24, -20, 12, -8, -26, 16)[col]), [], 8
            for j in range(n + 1):
                v = j / n - .5
                a = turn + .5 * v                           # it curls from one end to the other
                for u in (-.5, 0, .5):
                    x, y = u * wide * math.cos(a) + .7 * math.cos(v * 3), v * tall
                    verts.append((cx + x * math.cos(tilt) - y * math.sin(tilt), cy + x * math.sin(tilt) + y * math.cos(tilt),
                                  3 + u * wide * math.sin(a) + 2.2 * math.cos(v * 3)))
            mesh(verts, [(j * 3 + k, j * 3 + k + 3, j * 3 + k + 4, j * 3 + k + 1) for j in range(n) for k in (0, 1)], mat(h0), smooth=True)


# ---- the list ------------------------------------------------------------------------

def main():
    out = ARGS[0]
    want = ARGS[1].split(",") if len(ARGS) > 1 and ARGS[1] else [""]
    over = int(ARGS[2]) if len(ARGS) > 2 else 2     # 1: quick, for the colour Macs only
    jobs = [("board", 72, 72, board, {}), ("plate", 40, 40, plate, {}),
            ("steel", 72, 56, steel, {}), ("hazard", 64, 64, hazard, {}), ("key", 24, 18, key, {}),
            ("crate", 144, 64, crate, {}), ("rays", 192, 192, rays, {}), ("letters", 11 * CELL_W, 4 * CELL_H, letters, {}),
            ("falling", 32, 32, falling, {}),
            ("cross", 32, 32, cross, {}), ("hazard-head", 158, 86, hazard, {})]
    jobs += [("button-" + s, 72, 36, button(s), {}) for s in STATES]
    jobs += [("drawer-" + s, 72, 38, drawer(s), {}) for s in STATES]
    jobs += [("tag-" + s, 32, 20, tag(s), {}) for s in ("tip", "name")]
    jobs += [("value-" + s, 24, 24, value(s), {}) for s in ("rest", "off")]
    jobs += [("sign-" + s, 24, 24, sign(s), {}) for s in SIGNS]
    jobs += [("mark-" + s, 16, 16, mark(s), {}) for s in MARKS]
    jobs += [("spark-%d" % k, 24, 24, spark(k), {}) for k in (0, 1)]
    jobs += [("panel", 160, 416, panel, {}), ("bunting", 640, 64, bunting, {}),
             ("paper", 8 * PAPER, 4 * PAPER, paper, {}),
             ("shop", 640, 416, shop, dict(sun=1.5, fill=.42, samples=48, clear=False))]
    for name, w, h, build, more in jobs:
        if any(name.startswith(p) for p in want):
            shoot(os.path.join(out, name + ".png"), w, h, build, over=over, **more)


main()
