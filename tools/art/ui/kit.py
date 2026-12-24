"""What the menu pieces are modelled with: materials, shapes, camera and light.
One unit is one pixel of the colour Macs; x right, y down, z towards the eye.
The light comes from the upper left, as in scene.py. Used by ui.py."""
import math
import os
import random

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "sources", "lato", "Lato-Black.ttf")
RND = random.Random(5)
MATS = {}

# the colours of scene.py: the crate, the bomb's band and cap, the title's cord
WOOD, WOOD_DARK, WOOD_LIGHT = "c28a45", "8a5626", "e0ac66"
BENCH, BENCH_DARK = "6b4020", "2c180c"
STEEL, STEEL_DARK, STEEL_LIGHT = "8f9ab8", "4c5672", "d4dcee"
BRASS, CORD, CORD_DARK = "d8a030", "eccf94", "9a6a30"
NAVY, NAVY_LIGHT, NIGHT = "1a2a66", "3a56b0", "141a34"
CREAM, CREAM_DARK, YELLOW, YELLOW_DARK = "fff0c8", "c8ac74", "ffc61a", "c07808"
INK = "161022"
RED, GREEN = "d8382c", "2f9d50"


def linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def rgba(h, k=1.0):
    return tuple(min(1.0, linear(int(h[i:i + 2], 16) / 255.0) * k) for i in (0, 2, 4)) + (1,)


def mat(h, kind="plain", along="x", depth=.35, glow=0.0):
    """plain, or enamel, metal, wood (with its grain) or flat (no light on it)."""
    key = (h, kind, along, depth, glow, RND.randrange(6) if kind == "wood" else 0)
    if key in MATS:
        return MATS[key]
    m = bpy.data.materials.new("m")
    m.use_nodes = True
    nt = m.node_tree
    new, link = nt.nodes.new, nt.links.new
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = rgba(h)
    b.inputs["Roughness"].default_value = {"enamel": .28, "metal": .34}.get(kind, .7)
    b.inputs["Specular IOR Level"].default_value = .45 if kind == "enamel" else .2
    MATS[key] = m
    if kind == "flat" or glow:
        b.inputs["Emission Color"].default_value = rgba(h)
        b.inputs["Emission Strength"].default_value = glow or 1.0
        if kind == "flat" or glow >= 1:         # its own light alone
            b.inputs["Base Color"].default_value = (0, 0, 0, 1)
            b.inputs["Specular IOR Level"].default_value = 0
    if kind == "metal":
        b.inputs["Metallic"].default_value = .5
    if kind != "wood":
        return m
    geo, vm = new("ShaderNodeNewGeometry"), new("ShaderNodeMapping")
    link(geo.outputs["Position"], vm.inputs["Vector"])
    vm.inputs["Location"].default_value = (RND.random() * 900, RND.random() * 900, 0)
    vm.inputs["Scale"].default_value = (.05, 1, .3) if along == "x" else (1, .05, .3)
    noise = new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = .34
    noise.inputs["Detail"].default_value = 4
    link(vm.outputs[0], noise.inputs["Vector"])
    ramp = new("ShaderNodeValToRGB")
    lo, hi = ramp.color_ramp.elements[0], ramp.color_ramp.elements[1]
    lo.position, hi.position = .33, .67
    lo.color, hi.color = rgba(h, 1 - depth), rgba(h, 1 + depth * .8)
    link(noise.outputs["Fac"], ramp.inputs["Fac"])
    link(ramp.outputs["Color"], b.inputs["Base Color"])
    bump = new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = .4
    bump.inputs["Distance"].default_value = 1.2
    link(noise.outputs["Fac"], bump.inputs["Height"])
    link(bump.outputs[0], b.inputs["Normal"])
    return m


def mesh(verts, faces, m, bevel=0.0, smooth=False):
    me = bpy.data.meshes.new("p")
    me.from_pydata([(x, -y, z) for x, y, z in verts], [], faces)
    me.materials.append(m if hasattr(m, "node_tree") else mat(m))
    me.validate()
    ob = bpy.data.objects.new("p", me)
    bpy.context.scene.collection.objects.link(ob)
    if bevel:
        mod = ob.modifiers.new("b", "BEVEL")
        mod.width, mod.segments, mod.limit_method = bevel, 3, "ANGLE"
    for p in me.polygons:
        p.use_smooth = smooth
    return ob


def slab(pts, z0, z1, m, bevel=0.0):
    """A flat shape, its corners given clockwise on the picture, from z0 up to z1."""
    n = len(pts)
    verts = [(x, y, z0) for x, y in pts] + [(x, y, z1) for x, y in pts]
    faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    faces += [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)]
    return mesh(verts, faces, m, bevel)


def box(x0, y0, x1, y1, z0, z1, m, bevel=0.0):
    return slab([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z0, z1, m, bevel)


def round_box(x0, y0, x1, y1, r, z0, z1, m, bevel=0.0):
    pts = []
    for cx, cy, a in ((x0 + r, y0 + r, 180), (x1 - r, y0 + r, 270), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90)):
        for i in range(7):
            t = math.radians(a + i * 15)
            pts.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return slab(pts, z0, z1, m, bevel)


def rim(x0, y0, x1, y1, w, z0, z1, m, bevel=0.0):
    """Four bars with mitred corners."""
    a, b, c, d = (x0, y0), (x1, y0), (x1, y1), (x0, y1)
    e, f, g, h = (x0 + w, y0 + w), (x1 - w, y0 + w), (x1 - w, y1 - w), (x0 + w, y1 - w)
    for q in ([a, b, f, e], [b, c, g, f], [c, d, h, g], [d, a, e, h]):
        slab(q, z0, z1, m, bevel)


def disc(x, y, r, z0, z1, m, n=28, bevel=0.0):
    return slab([(x + r * math.cos(math.tau * i / n), y + r * math.sin(math.tau * i / n)) for i in range(n)],
                z0, z1, m, bevel)


def ball(x, y, z, r, m, squash=1.0, wide=1.0, tall=1.0):
    n, k = 20, 12
    verts = [(x + r * wide * math.sin(math.pi * j / k) * math.cos(math.tau * i / n),
              y + r * tall * math.sin(math.pi * j / k) * math.sin(math.tau * i / n),
              z + r * squash * math.cos(math.pi * j / k)) for j in range(k + 1) for i in range(n)]
    faces = [(j * n + i, (j + 1) * n + i, (j + 1) * n + (i + 1) % n, j * n + (i + 1) % n)
             for j in range(k) for i in range(n)]
    return mesh(verts, faces, m, smooth=True)


def tube(pts, r, m, n=10):
    """A bent rod straight from point to point."""
    out = [Vector(p) for p in pts]
    verts, faces = [], []
    for i, q in enumerate(out):
        d = (out[min(i + 1, len(out) - 1)] - out[max(i - 1, 0)]).normalized()
        u = d.cross(Vector((0, 0, 1)))
        u = u.normalized() if u.length > 1e-4 else Vector((1, 0, 0))
        v = d.cross(u)
        verts += [tuple(q + (u * math.cos(math.tau * k / n) + v * math.sin(math.tau * k / n)) * r) for k in range(n)]
        if i:
            faces += [((i - 1) * n + k, i * n + k, i * n + (k + 1) % n, (i - 1) * n + (k + 1) % n) for k in range(n)]
    faces += [tuple(range(n)), tuple(range(len(verts) - 1, len(verts) - n - 1, -1))]
    return mesh(verts, faces, m, smooth=True)


def smooth(pts, steps=8):
    """A curve through the points."""
    out = []
    for i in range(len(pts) - 1):
        p = [Vector(pts[max(0, min(len(pts) - 1, i + k))]) for k in (-1, 0, 1, 2)]
        for s in range(steps):
            t = s / steps
            out.append(.5 * ((2 * p[1]) + (p[2] - p[0]) * t + (2 * p[0] - 5 * p[1] + 4 * p[2] - p[3]) * t * t
                             + (3 * p[1] - p[0] - 3 * p[2] + p[3]) * t ** 3))
    return out + [Vector(pts[-1])]


def fuse(pts, z, r=2.0, period=8.0, light=CORD, dark=CORD_DARK):
    """The twisted cord of the title, laid along the points (x, y). Its twist
    repeats every `period`, so a frame's middle can be repeated too."""
    walk, at = [], 0.0
    for a, b in zip(pts, pts[1:]):
        a, b = Vector(a), Vector(b)
        n = max(1, int((b - a).length))
        for i in range(n):
            walk.append((a + (b - a) * i / n, (b - a).normalized(), at + (b - a).length * i / n))
        at += (b - a).length
    walk.append((Vector(pts[-1]), walk[-1][1], at))
    for k, h in ((0.0, light), (math.pi, dark)):
        line = []
        for q, d, s in walk:
            w = math.tau * s / period + k
            off = math.sin(w) * r * .5
            line.append((q.x - d.y * off, q.y + d.x * off, z + math.cos(w) * r * .5))
        tube(line, r * .72, mat(h), 8)


def bolt(x, y, z, r=3.0, h=STEEL_LIGHT):
    disc(x, y, r + 1, z - 2, z + .4, mat(STEEL_DARK, "metal"))
    ball(x, y, z + .2, r, mat(h, "metal"), .7)


def screw(x, y, z, r=2.4, h=BRASS, turn=.6):
    disc(x, y, r, z - 2, z + .8, mat(h, "metal"), 20, .4)
    dx, dy = r * .8 * math.cos(turn), r * .8 * math.sin(turn)
    tube([(x - dx, y - dy, z + .9), (x + dx, y + dy, z + .9)], .45, mat(INK), 6)


def words(text, x, y, size, z, m, depth=2.0, bevel=.4, grow=0.0):
    """Lato Black, standing on the plate; x is the left of the ink, y the
    foot of the letters. Returns the object."""
    cu = bpy.data.curves.new("t", "FONT")
    cu.body = text
    cu.font = bpy.data.fonts.load(FONT, check_existing=True)
    cu.size = size
    cu.extrude = depth
    cu.bevel_depth = bevel
    cu.offset = grow
    cu.materials.append(m)
    ob = bpy.data.objects.new("t", cu)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = (x, -y, z)
    bpy.context.view_layer.update()
    ob.location.x += x - min((ob.matrix_world @ Vector(c)).x for c in ob.bound_box)
    return ob


def lamp(x, y, z, power, h="ffbe6e", size=10):
    light = bpy.data.lights.new("lamp", "POINT")
    light.energy = power
    light.color = rgba(h)[:3]
    light.shadow_soft_size = size
    ob = bpy.data.objects.new("lamp", light)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = (x, -y, z)


def shoot(path, w, h, build, samples=40, over=2, sun=2.9, fill=.55, clear=True):
    """Render build(w, h), `over` pixels to the unit, as path."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MATS.clear()
    RND.seed(5)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.use_denoising = False
    sc.cycles.use_adaptive_sampling = False
    sc.cycles.seed = 1
    sc.cycles.samples = samples
    sc.cycles.max_bounces = 3
    sc.cycles.filter_width = 1.1
    sc.render.threads_mode = "FIXED"
    sc.render.threads = 2
    sc.render.dither_intensity = 0
    sc.render.film_transparent = clear
    sc.render.resolution_x, sc.render.resolution_y = w * over, h * over
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = max(w, h)
    cam.clip_end = 2000
    eye = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(eye)
    sc.camera = eye
    eye.location = (w / 2, -h / 2, 900)
    if sun:
        light = bpy.data.lights.new("sun", "SUN")
        light.energy = sun
        light.angle = math.radians(12)
        light.color = (1, .95, .86)
        ob = bpy.data.objects.new("sun", light)
        sc.collection.objects.link(ob)
        ob.rotation_mode = "QUATERNION"
        ob.rotation_quaternion = Vector((-.55, .6, .66)).normalized().to_track_quat("Z", "Y")
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (.80, .86, 1, 1)
    bg.inputs["Strength"].default_value = fill
    sc.world = world
    build(w, h)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
