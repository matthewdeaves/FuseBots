"""
effects.py -- fire, dust, smoke, chips, sparks, the marks on bombs and floor,
the trophy and the computer player, built with scene.py's pieces.

  blender -b -P tools/art/effects.py -- OUTDIR [--ppt N] [--samples N] [--only PREFIX]

All are seen straight on, a cell of one unit about the origin, x right, z up;
only the flame lies flat and is seen from above. reduce.py puts them together.
"""
import math
import os
import random
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flame
import scene as S
from common import A
from scene import box, cyl, lathe, mat, mesh_obj, prism, rock, rod, sphere

WHITE = "ffffff"
IRON = "2b3147"


def front(size=1.0, ambient=0.62):
    S.stage(size, size, (0, 0, 0), math.radians(90), S.PPT, S.PPT, ambient=ambient)


def lit(colour, rough=0.4, metal=0.0, emit=0.3):
    """A colour that takes the light and glows by itself as well; scene.mat()
    with emit gives a pure glow."""
    m = mat(colour, rough, metal).copy()
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Emission Color"].default_value = b.inputs["Base Color"].default_value
    b.inputs["Emission Strength"].default_value = emit
    return m


def spot(x, y, depth=0.0):
    """A place in the cell, x and y from its top left as in the sheets."""
    return x - 0.5, depth, 0.5 - y


# ---------------------------------------------------------------- flame

def ramp(d):
    """The colour of the fire at each depth, linear light."""
    at = [b[0] for b in flame.BANDS]
    out = np.stack([np.interp(d, at, [b[1][i] / 255.0 for b in flame.BANDS]) for i in range(3)], -1)
    return np.where(out <= 0.04045, out / 12.92, ((out + 0.055) / 1.055) ** 2.4)


# how hot each frame is: white as it bursts, deep orange as it dies
HEAT = (0.14, 0.02, -0.03, 0.0, -0.03, -0.01, -0.22)


def flame_job(piece, frame):
    def build():
        n, edge = 192, 0.125                    # a rim of the neighbours too, for the light
        c = np.linspace(-edge, 1 + edge, n + 1)
        x, y = np.meshgrid(c, c)
        d = flame.depth(piece, x, y, frame)
        across = np.maximum(flame.arm(x, y, frame), 0)
        down = np.maximum(flame.arm(y, x, frame), 0)
        share = across ** 4 / np.maximum(across ** 4 + down ** 4, 1e-6)
        wild = share * flame.lumps(x, y, frame) + (1 - share) * flame.lumps(y, x, frame)
        if piece in (2, 3, 4):
            wild = flame.lumps(y, x, frame)
        elif piece != 0:
            wild = flame.lumps(x, y, frame)
        body = np.clip(d, 0, 1)
        z = 0.24 * np.sin(body * math.pi / 2) + 0.055 * wild * np.minimum(1, body * 4)
        verts = np.stack([x - 0.5, 0.5 - y, z], -1).reshape(-1, 3)
        i = np.arange(n * (n + 1)).reshape(n, n + 1)[:, :-1].ravel()
        faces = np.stack([i, i + n + 1, i + n + 2, i + 1], -1)
        m = bpy.data.materials.new("fire")
        m.use_nodes = True
        nodes, links = m.node_tree.nodes, m.node_tree.links
        bsdf, paint = nodes["Principled BSDF"], nodes.new("ShaderNodeTexImage")
        place = nodes.new("ShaderNodeNewGeometry")
        fit = nodes.new("ShaderNodeMapping")
        fit.inputs["Location"].default_value = (0.5, 0.5, 0)
        fit.inputs["Scale"].default_value = (1 / (1 + 2 * edge), 1 / (1 + 2 * edge), 0)
        links.new(place.outputs["Position"], fit.inputs["Vector"])
        links.new(fit.outputs["Vector"], paint.inputs["Vector"])
        for socket in ("Base Color", "Emission Color"):
            links.new(paint.outputs["Color"], bsdf.inputs[socket])
        bsdf.inputs["Emission Strength"].default_value = 0.48
        bsdf.inputs["Roughness"].default_value = 0.5
        mesh_obj("fire", verts.tolist(), faces.tolist(), m, smooth=True)
        heat = ramp(np.clip(d * 0.95 + (wild - 0.5) * 0.42 * np.minimum(1, body * 5) + HEAT[frame], 0, 1))
        paint.image = bpy.data.images.new("heat", n + 1, n + 1, float_buffer=True, is_data=True)
        paint.image.pixels.foreach_set(np.dstack([heat, np.ones_like(d)])[::-1].astype(np.float32).ravel())
        paint.image.pack()
        paint.extension = "EXTEND"
        S.stage(1.0, 1.0, (0, 0, 0), 0.0, S.PPT, S.PPT, transparent=False, ambient=0.28)
    return build


# ---------------------------------------------------------------- show effects

SMOKE = (("a49eb2", "686274"), ("847a70", "4a4448"), ("f4faff", "b4d0e8"))


def ball(x, y, r, m, depth=0.0):
    if r > 0.004:
        sphere(r, spot(x, y, depth), m, seg=20)


def star(x, y, r, m, points=4, inner=0.28, turn=0.0):
    pts = []
    for k in range(points * 2):
        a, s = turn + k * math.pi / points, r if k % 2 == 0 else r * inner
        pts.append((x - 0.5 + s * math.cos(a), 0.5 - y + s * math.sin(a)))
    prism(pts, -0.02, 0.02, m, bevel=r * 0.08)


def dust(f, u, _theme):
    warm, pale = mat("d6c8b0", 0.9), mat("f0e6d2", 0.9)
    for side in (-1, 1):
        for j in range(3):
            r = (0.12 - 0.02 * j) * (0.6 + 0.9 * u) * (1.0 - 0.6 * u * u)
            ball(0.5 + side * (0.10 + (0.16 + 0.07 * j) * u), 0.84 - 0.05 * j - 0.10 * u * j, r,
                 pale if j == 1 else warm, -0.05 * j)


def sparkle(f, u, _theme):
    gold, white = mat("ffd84a", 0.3, emit=0.8), mat(WHITE, 0.3, emit=1.0)
    for j in range(7):
        a, rr = j * math.tau / 7 + 0.3, 0.12 + 0.32 * u
        star(0.5 + rr * math.cos(a), 0.5 + rr * math.sin(a) - 0.06 * u,
             (0.13 if j % 2 else 0.09) * (1.0 - 0.7 * u), gold if j % 2 else white, turn=u * 1.2)
    if f < 2:
        star(0.5, 0.5, 0.22 - 0.06 * f, white, 8, 0.55)


def smoke(f, u, theme):
    light, dark = (mat(c, 0.95) for c in SMOKE[theme])
    for j in range(5):
        r = (0.17 - 0.012 * j) * (0.75 + 0.5 * u) * (1.0 - 0.75 * u * u)
        ball(0.5 + (j - 2) * 0.14 + 0.05 * math.sin(j * 2.1 + f), 0.64 - 0.36 * u - 0.10 * (j % 2), r,
             light if j % 2 else dark, 0.06 * (j % 2))
    for j in range(3):                          # small ones that curl away on top
        ball(0.36 + 0.14 * j, 0.50 - 0.40 * u - 0.05 * (j % 2), 0.085 * (1.0 - u) + 0.015, light, -0.08)


def chips(f, u, theme):
    rnd = random.Random(40 + theme)
    for j in range(8):
        a, v = -math.pi * (0.08 + 0.84 * (j + rnd.random()) / 8), 0.30 + 0.22 * rnd.random()
        x = 0.5 + math.cos(a) * v * u * 1.3 + 0.10 * math.cos(a)
        y = 0.60 + math.sin(a) * v * u * 1.6 + 0.62 * u * u + 0.08 * math.sin(a)
        s = (0.075 + 0.04 * rnd.random()) * (1.0 - 0.5 * u)
        x, y = min(max(x, s + 0.03), 0.97 - s), min(max(y, s + 0.03), 0.97 - s)
        m = mat(S.CHUNK[theme][j % 3], 0.25 if theme == 2 else 0.55)
        turn = (rnd.random() * 3 + u * 4, rnd.random() * 3, rnd.random() * 3 - u * 5)
        if theme == 0:
            box((s * 2.4, s * 0.8, s * 0.6), spot(x, y), m, 0.006, rot=turn)
        elif theme == 1:
            box((s * 1.7, s * 1.4, s * 0.3), spot(x, y), m, 0.006, rot=turn)
        else:
            rock(s * 0.95, spot(x, y), m, 0.3, j)


# the rows of the sheet: ART_FX_ROW_*
FX = [(dust, 0), (sparkle, 0)] + [(smoke, t) for t in range(3)] + [(chips, t) for t in range(3)]


def fx_job(row, f):
    def build():
        front()
        fn, theme = FX[row]
        fn(f, f / (A["ART_FX_FRAMES"] - 1.0), theme)
    return build


# ---------------------------------------------------------------- the end of a fuse

SPARKS = 8


def spark_job(k):
    """A white-hot bead in uneven rays, two units wide for a radius of 1: it is
    laid on every burning fuse. The longest rays point up."""
    def build():
        front(3.0, 0.4)
        rnd = random.Random(500 + k)
        orange, yellow = mat("ff760a", 0.5, emit=1.6), mat("ffd630", 0.5, emit=2.2)
        n = 5 + k % 3
        turn = rnd.uniform(0, math.tau)
        for i in range(n):
            a = turn + math.tau * (i + rnd.uniform(-0.28, 0.28)) / n
            reach = rnd.uniform(0.85, 1.35) * (1.0 if math.sin(a) > -0.3 else 0.7)
            for m, share, r, y in ((orange, 1.0, 0.24, 0.0), (yellow, 0.66, 0.16, -0.25)):
                lathe([(r, 0.0), (r * 0.62, reach * share * 0.45), (0.001, reach * share)], (0, y, 0), m, 10,
                      rot=(0, math.pi / 2 - a, 0))
        for _ in range(1 + k % 2):
            a, far = rnd.uniform(0.45, 2.7), rnd.uniform(1.15, 1.35)
            sphere(0.12, (far * math.cos(a), 0, far * math.sin(a)), yellow, seg=10)
        sphere(0.52, (0, 0.05, 0), orange, seg=20)
        sphere(0.42, (0, -0.3, 0), yellow, seg=20)
        sphere(0.30, (0, -0.7, 0), mat("fffff4", 0.4, emit=2.5), seg=20)
    return build


# ---------------------------------------------------------------- marks

def rivets(colour, y=0.905, small=1.0):
    """An iron plate with a stud for each place of the owner's colour."""
    n, step = colour + 1, 0.19 * small
    x, _, z = spot(0.5, y)
    box((n * step + 0.03, 0.06, step + 0.01), (x, 0, z), mat(IRON, 0.35, 0.6), 0.03)
    stud = lit(S.SHELL[colour], 0.25, emit=0.25)
    for i in range(n):
        sphere(step * 0.36, (x + (i - (n - 1) / 2.0) * step, -0.04, z), stud, (1, 0.7, 1), seg=18)


def band(y):
    """A yellow strap round the bomb, bent as it bends."""
    yellow = lit("ffd21c", 0.3)
    pts = [spot(0.24 + 0.052 * i, y + 0.045 * math.sin(math.pi * i / 10.0), -0.10) for i in range(11)]
    for a, b in zip(pts, pts[1:]):
        rod(a, b, 0.042, yellow)
    for p in pts:
        sphere(0.042, p, yellow, seg=12)


def arrow():
    """What pierces: the steel arrow of its power-up, with a head on either
    side, for the fire goes both ways."""
    steel, tip = lit("eef4ff", 0.3), lit("ffe63a", 0.3, emit=0.4)
    for s in (-1, 1):
        x, _, z = spot(0.5 + s * 0.485, 0.54)
        head = [(x, z), (x - s * 0.25, z + 0.165), (x - s * 0.19, z), (x - s * 0.25, z - 0.165)]
        prism(head[::s], -0.16, -0.06, tip, bevel=0.012)
        box((0.10, 0.05, 0.07), (x - s * 0.24, -0.08, z), steel, 0.01)


def scorch():
    """Where the fire of your own bomb will end: chalk on a burnt patch."""
    rnd = random.Random(5)
    burnt, chalk = mat("1c1a24", 0.95), lit("fdf8ea", 0.8)
    for a in (math.pi / 4, -math.pi / 4):
        box((0.68, 0.02, 0.20), (0, 0.05, 0), burnt, 0.04, rot=(0, a, 0))
        for i in range(9):
            t = -0.26 + 0.065 * i
            rock(0.052 + rnd.uniform(-0.004, 0.006), (t * math.cos(a), -0.03, -t * math.sin(a)), chalk, 0.12, i, (1.1, 0.5, 1.0))


def near_miss():
    """Dust kicked up by one who only just got away."""
    pale, warm = mat("f4eee2", 0.9), mat("d8ccb8", 0.9)
    # all of it, and its rim, inside the cell
    for x, y, r in ((0.23, 0.70, 0.15), (0.76, 0.73, 0.16), (0.50, 0.80, 0.11), (0.12, 0.82, 0.06), (0.88, 0.85, 0.05),
                    (0.35, 0.80, 0.09), (0.64, 0.82, 0.08)):
        ball(x, y, r, pale if r > 0.11 else warm, 0.0 if r > 0.11 else 0.08)


def ghost(colour):
    """Who is out and goes round the rim: the spark of that robot, with its
    face, in its own colour."""
    shell = lit(S.SHELL[colour], 0.3)
    glow = mat("fff0a8", 0.4, emit=1.2)
    x, _, z = spot(0.5, 0.42)
    for i in range(8):
        a = i * math.tau / 8 + math.pi / 8
        for m, reach, r, y in ((glow, 0.40, 0.085, 0.06), (shell, 0.33, 0.12, 0.0)):
            lathe([(r, 0.0), (r * 0.7, reach * 0.55), (0.001, reach)], (x, y, z), m, 14, rot=(0, math.pi / 2 - a, 0))
    sphere(0.215, (x, 0, z), shell, seg=28)
    sphere(1.0, (x, -0.16, z), mat("10162c", 0.12), (0.17, 0.08, 0.105), seg=24)
    for s in (-1, 1):
        sphere(1.0, (x + s * 0.068, -0.235, z), mat("7ff6ff", 0.4, emit=1.6), (0.030, 0.02, 0.055), seg=14)
    rivets(colour, 0.925, 0.78)


def coming():
    """A crate is about to stand here: its corners, and a chalk line between."""
    line, corner = lit("fdf8ea", 0.6), lit("d89c50", 0.6)
    for s in (-1, 1):
        box((0.70, 0.03, 0.055), (0, 0, s * 0.36), line, 0.01)
        box((0.055, 0.03, 0.70), (s * 0.36, 0, 0), line, 0.01)
        for t in (-1, 1):
            box((0.23, 0.06, 0.10), (s * 0.305, -0.03, t * 0.37), corner, 0.015)
            box((0.10, 0.06, 0.23), (s * 0.37, -0.035, t * 0.305), corner, 0.015)
            sphere(0.024, (s * 0.37, -0.075, t * 0.37), mat("fff0d0", 0.4, 0.4), seg=10)


def mark_job(build_it):
    def build():
        front()
        build_it()
    return build


# ---------------------------------------------------------------- icons

def trophy():
    gold, deep = lit("ffc02a", 0.22, 0.35, 0.18), lit("d88a10", 0.3, 0.3, 0.1)
    lathe([(0.001, -0.02), (0.09, 0.0), (0.21, 0.10), (0.265, 0.24), (0.275, 0.40), (0.30, 0.42), (0.30, 0.455),
           (0.25, 0.455), (0.23, 0.40), (0.20, 0.24)], (0, 0, 0), gold, 40)
    cyl(0.235, 0.02, (0, 0, 0.40), deep)
    for s in (-1, 1):
        pts = [(s * (0.25 + 0.17 * math.sin(math.pi * i / 10.0)), 0.0, 0.36 - 0.026 * i) for i in range(11)]
        for a, b in zip(pts, pts[1:]):
            rod(a, b, 0.036, gold)
            sphere(0.036, b, gold, seg=12)
    lathe([(0.055, -0.20), (0.045, -0.12), (0.075, -0.02), (0.05, 0.01)], (0, 0, 0), deep, 24)
    sphere(0.075, (0, 0, -0.09), gold, (1, 1, 0.7))
    cyl(0.17, 0.06, (0, 0, -0.215), gold, r2=0.12)
    box((0.42, 0.34, 0.19), (0, 0, -0.335), mat("6e3c1c", 0.45), 0.035)
    box((0.22, 0.03, 0.085), (0, -0.175, -0.335), gold, 0.012)
    prism([(0.10 * math.sin(math.tau * i / 10) * (1 if i % 2 == 0 else 0.45),
            0.24 + 0.10 * math.cos(math.tau * i / 10) * (1 if i % 2 == 0 else 0.45)) for i in range(10)],
          -0.29, -0.22, mat("fff4c0", 0.3, emit=0.6), bevel=0.006)


def computer():
    """A plain grey robot's head, unlike the four: square, with a dish."""
    shell, trim = mat("e4ecfa", 0.34), mat("8b99ba", 0.35, 0.3)
    box((0.70, 0.40, 0.56), (0, 0, -0.10), shell, 0.13)
    box((0.60, 0.10, 0.09), (0, -0.16, -0.35), trim, 0.03)
    sphere(1.0, (0, -0.19, -0.05), mat("10162c", 0.12), (0.27, 0.07, 0.145))
    for s in (-1, 1):
        sphere(1.0, (s * 0.115, -0.265, -0.05), mat("7ff6ff", 0.4, emit=1.6), (0.048, 0.02, 0.066), seg=16)
        cyl(0.115, 0.10, (s * 0.38, 0, -0.08), mat("ffc62a", 0.35), rot=(0, math.pi / 2, 0), bevel=0.03)
    for i in range(3):
        box((0.045, 0.02, 0.05), ((i - 1) * 0.085, -0.205, -0.265), mat("2b3147", 0.4), 0.008)
    rod((0, 0, 0.16), (0, 0, 0.33), 0.032, trim)
    cyl(0.10, 0.05, (0, 0, 0.18), trim)
    sphere(0.095, (0, 0, 0.36), lit("ff5638", 0.3))


def icon(build_it):
    def build():
        S.stage(1.04, 1.04, (0, 0, 0), math.radians(78), S.PPT, S.PPT, ambient=0.7)
        build_it()
    return build


def main():
    os.makedirs(S.OUT, exist_ok=True)
    for p in range(A["ART_FLAME_PIECES"]):
        for f in range(A["ART_FLAME_FRAMES"]):
            S.job("flame_%d_%d" % (p, f), flame_job(p, f))
    for row in range(A["ART_FX_ROWS"]):
        for f in range(A["ART_FX_FRAMES"]):
            S.job("fx_%d_%d" % (row, f), fx_job(row, f))
    for k in range(SPARKS):
        S.job("spark_%d" % k, spark_job(k))
    for c in range(A["ART_COLOURS"]):
        S.job("mark_rivets_%d" % c, mark_job(lambda c=c: rivets(c)))
        S.job("mark_out_%d" % c, mark_job(lambda c=c: ghost(c)))
    S.job("mark_reach_1", mark_job(lambda: band(0.50)))
    S.job("mark_reach_2", mark_job(lambda: (band(0.40), band(0.62))))
    S.job("mark_arrow", mark_job(arrow))
    S.job("mark_scorch", mark_job(scorch))
    S.job("mark_puff", mark_job(near_miss))
    S.job("mark_coming", mark_job(coming))
    S.job("icon_4", icon(trophy))
    S.job("icon_5", icon(computer))


if __name__ == "__main__":
    main()
