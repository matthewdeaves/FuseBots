"""
scene.py -- every FuseBots model, built from code and rendered with Cycles (CPU).

  blender -b -P tools/art/scene.py -- OUTDIR [--ppt N] [--samples N] [--only PREFIX]

One world unit is one tile. Renders are RGBA PNGs at N pixels per tile (supersampled;
reduce.py makes the three tiers). The light comes from the top left of the screen.
"""
import bpy
import json
import math
import os
import random
import sys
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

ARGS = sys.argv[sys.argv.index("--") + 1:]
OUT = ARGS[0]


def opt(name, default):
    return ARGS[ARGS.index(name) + 1] if name in ARGS else default


PPT = int(opt("--ppt", "192"))
SAMPLES = int(opt("--samples", "24"))
ONLY = opt("--only", "")

TILE_TILT = math.radians(30)     # tiles: stretched back to square by reduce.py
ACTOR_TILT = math.radians(34)

# ---------------------------------------------------------------- basics

_mats = {}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mats.clear()


def srgb(c):
    return tuple((x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4) for x in c)


def hexc(h):
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def mat(colour, rough=0.55, metal=0.0, emit=0.0, noise=0.0, noise_scale=6.0):
    """A material from an sRGB hex colour, optionally mottled."""
    key = (colour, rough, metal, emit, noise, noise_scale)
    if key in _mats:
        return _mats[key]
    m = bpy.data.materials.new(colour)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    lin = srgb(hexc(colour)) + (1.0,)
    b.inputs["Base Color"].default_value = lin
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = lin
        b.inputs["Emission Strength"].default_value = emit
        b.inputs["Base Color"].default_value = (0, 0, 0, 1)
    if noise:
        tc = nt.nodes.new("ShaderNodeNewGeometry")
        tx = nt.nodes.new("ShaderNodeTexNoise")
        tx.inputs["Scale"].default_value = noise_scale
        tx.inputs["Detail"].default_value = 3.0
        nt.links.new(tc.outputs["Position"], tx.inputs["Vector"])
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.inputs["From Min"].default_value = 0.35
        mr.inputs["From Max"].default_value = 0.65
        mr.inputs["To Min"].default_value = 1.0 - noise
        mr.inputs["To Max"].default_value = 1.0 + noise
        nt.links.new(tx.outputs["Fac"], mr.inputs["Value"])
        mix = nt.nodes.new("ShaderNodeVectorMath")
        mix.operation = "SCALE"
        mix.inputs[0].default_value = lin[:3]
        nt.links.new(mr.outputs["Result"], mix.inputs["Scale"])
        nt.links.new(mix.outputs["Vector"], b.inputs["Base Color"])
    _mats[key] = m
    return m


def link(ob, parent=None):
    bpy.context.scene.collection.objects.link(ob)
    if parent:
        ob.parent = parent
    return ob


def mesh_obj(name, verts, faces, m, parent=None, smooth=False):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
    me.materials.append(m)
    return link(bpy.data.objects.new(name, me), parent)


def empty(loc=(0, 0, 0), parent=None):
    ob = bpy.data.objects.new("e", None)
    ob.location = loc
    return link(ob, parent)


def box(size, loc, m, bevel=0.0, parent=None, rot=(0, 0, 0)):
    sx, sy, sz = (s / 2.0 for s in size)
    v = [(x, y, z) for x in (-sx, sx) for y in (-sy, sy) for z in (-sz, sz)]
    f = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    ob = mesh_obj("box", v, f, m, parent)
    ob.location = loc
    ob.rotation_euler = rot
    if bevel:
        md = ob.modifiers.new("b", "BEVEL")
        md.width = bevel
        md.segments = 3
        for p in ob.data.polygons:
            p.use_smooth = True
    return ob


def lathe(profile, loc, m, seg=32, parent=None, smooth=True, scale=(1, 1, 1), rot=(0, 0, 0)):
    """Surface of revolution: profile is [(radius, z), ...] bottom to top."""
    verts, faces = [], []
    for r, z in profile:
        for i in range(seg):
            a = 2 * math.pi * i / seg
            verts.append((r * math.cos(a), r * math.sin(a), z))
    for j in range(len(profile) - 1):
        for i in range(seg):
            a = j * seg + i
            b = j * seg + (i + 1) % seg
            faces.append((a, b, b + seg, a + seg))
    ob = mesh_obj("lathe", verts, faces, m, parent, smooth)
    ob.location = loc
    ob.scale = scale
    ob.rotation_euler = rot
    return ob


def sphere(r, loc, m, scale=(1, 1, 1), parent=None, seg=32, rot=(0, 0, 0)):
    n = seg // 2
    prof = [(max(r * math.sin(math.pi * i / n), 1e-4), -r * math.cos(math.pi * i / n)) for i in range(n + 1)]
    return lathe(prof, loc, m, seg, parent, True, scale, rot)


def cyl(r, h, loc, m, parent=None, rot=(0, 0, 0), bevel=0.02, seg=32, r2=None, scale=(1, 1, 1)):
    r2 = r if r2 is None else r2
    b = min(bevel, h / 3.0, r / 3.0)
    prof = [(1e-4, -h / 2), (r - b, -h / 2), (r, -h / 2 + b), (r2, h / 2 - b),
            (max(r2 - b, 1e-4), h / 2), (1e-4, h / 2)]
    ob = lathe(prof, loc, m, seg, parent, True, scale, rot)
    md = ob.modifiers.new("e", "EDGE_SPLIT")
    md.split_angle = math.radians(50)
    return ob


def rod(a, b, r, m, parent=None):
    a, b = Vector(a), Vector(b)
    d = b - a
    ob = cyl(r, d.length, (a + b) / 2, m, parent, bevel=0.0, seg=12)
    ob.rotation_mode = "QUATERNION"
    ob.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(d.normalized())
    return ob


def rock(r, loc, m, jitter, seed, scale=(1, 1, 1), parent=None):
    """A lumpy faceted blob."""
    rnd = random.Random(seed)
    ob = sphere(r, loc, m, scale, parent, seg=14)
    for v in ob.data.vertices:
        v.co *= 1.0 + rnd.uniform(-jitter, jitter)
    for p in ob.data.polygons:
        p.use_smooth = False
    return ob


# ---------------------------------------------------------------- stage

SUNS = (((-0.60, 0.20, 0.72), 3.1, (1.0, 0.95, 0.86), 12),      # key: top left
        ((0.55, -0.75, 0.35), 0.8, (0.72, 0.82, 1.0), 30))      # cool front fill

def stage(w_units, h_units, look, tilt, res_w, res_h, transparent=True, exposure=0.0, ambient=0.55,
          lights=None):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = False   # the container build has no denoiser; supersampling covers it
    sc.cycles.max_bounces = 4
    sc.cycles.seed = 1
    sc.render.threads_mode = "FIXED"
    sc.render.threads = 2
    sc.render.film_transparent = transparent
    sc.render.resolution_x = res_w
    sc.render.resolution_y = res_h
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.exposure = exposure

    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.sensor_fit = "HORIZONTAL" if res_w >= res_h else "VERTICAL"
    cam.ortho_scale = w_units if res_w >= res_h else h_units
    ob = link(bpy.data.objects.new("cam", cam))
    ob.rotation_euler = (tilt, 0, 0)
    fwd = Vector((0, math.sin(tilt), -math.cos(tilt)))
    ob.location = Vector(look) - fwd * 20
    sc.camera = ob

    def sun(vec, strength, colour, angle):
        light = bpy.data.lights.new("s", "SUN")
        light.energy = strength
        light.color = colour
        light.angle = math.radians(angle)
        o = link(bpy.data.objects.new("s", light))
        o.rotation_mode = "QUATERNION"
        o.rotation_quaternion = Vector(vec).normalized().to_track_quat("Z", "Y")

    for vec, strength, colour, angle in lights or SUNS:
        sun(vec, strength, colour, angle)
    wd = bpy.data.worlds.new("w")
    sc.world = wd
    wd.use_nodes = True
    bg = wd.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.75, 0.80, 0.92, 1)
    bg.inputs["Strength"].default_value = ambient


def render(name):
    bpy.context.scene.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
    note_sparks(os.path.join(OUT, name + ".json"))


def note_sparks(path):
    """[x, y, r] of every fuse tip, as fractions of the picture (r of its width)."""
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    right = scene.camera.matrix_world.to_3x3() @ Vector((1, 0, 0))
    out = []
    for parent, point, radius in SPARKS:
        at = parent.matrix_world @ Vector(point)
        co = world_to_camera_view(scene, scene.camera, at)
        edge = world_to_camera_view(scene, scene.camera, at + right * radius * parent.matrix_world.median_scale)
        out.append([co.x, 1.0 - co.y, abs(edge.x - co.x)])
    with open(path, "w") as f:
        json.dump(out, f)


def job(name, fn):
    if ONLY and not any(name.startswith(p) for p in ONLY.split(",")):
        return
    reset()
    del SPARKS[:]
    fn()
    render(name)


# ---------------------------------------------------------------- characters
#
# Four little chatter bots. Each has its own silhouette, so they can be told
# apart with no colour at all:
#   0 Pip   (white)  egg head, one tall antenna with a ball
#   1 Rusty (red)    square head, two pointed ears
#   2 Bolt  (blue)   wide drum head, big side ear-cups and a flat cap
#   3 Zig   (yellow) round head under a tall cone hat with a bobble

SHELL = ["e9ebf2", "e0362c", "2f6fe8", "ffc61a"]
TRIM = ["8e9ab4", "7c1512", "16307e", "c8730a"]
ACCENT = ["ff7a1a", "ffd23a", "58e0ff", "e8402a"]


# In play the robots are only a tile wide, so they are built chunkier there than
# in the title and on the podium: a bigger head, a taller visor, bigger eyes and
# feet, and a camera low enough to look into the face. Set by actor() only.
BOLD = [False]
BOLD_HEAD = (1.17, 1.15, 1.12)


def face(head, c, mood, fy, fz, spread, tilt_back):
    """Visor and glowing eyes on the front (-y) of the head."""
    dark = mat("10162c", 0.12)
    glow = mat("7ff6ff", 0.4, emit=1.6)
    tall = 1.30 if BOLD[0] else 1.0
    big = 1.38 if BOLD[0] else 1.0          # the eyes, about their own middles
    if BOLD[0]:
        fz += 0.025
        fy -= 0.008
    sphere(1.0, (0, fy + 0.035, fz), mat(TRIM[c], 0.4), (spread * 2.05, 0.085, 0.175 * tall), head)
    sphere(1.0, (0, fy, fz), dark, (spread * 1.85, 0.08, 0.148 * tall), head)
    skull, level = head, fz
    for s in (-1, 1):
        x, y = s * spread * (0.90 if BOLD[0] else 0.82) + TWEAK.get("look", 0.0), fy - 0.078
        head = empty((x, y, level), skull)
        head.scale = (big, 1.0, big)
        x, y, fz = 0.0, 0.0, 0.0
        if mood == "dead":
            rod((x - 0.05, y, fz - 0.055), (x + 0.05, y, fz + 0.055), 0.017, glow, head)
            rod((x - 0.05, y, fz + 0.055), (x + 0.05, y, fz - 0.055), 0.017, glow, head)
        elif mood == "happy":
            rod((x - 0.055, y, fz - 0.035), (x, y, fz + 0.045), 0.02, glow, head)
            rod((x, y, fz + 0.045), (x + 0.055, y, fz - 0.035), 0.02, glow, head)
        elif mood == "sad":     # lids drooping outwards
            rod((x - s * 0.052, y, fz + 0.028), (x + s * 0.052, y, fz - 0.032), 0.019, glow, head)
            sphere(1.0, (x - s * 0.008, y + 0.012, fz - 0.046), glow, (0.028, 0.022, 0.030), head, seg=16)
        elif mood == "worried":     # wide open, and looking to the side
            at = TWEAK.get("look", 0.0)
            sphere(1.0, (x, y + 0.012, fz + 0.004), glow, (0.060, 0.024, 0.078), head, seg=20)
            sphere(1.0, (x + (0.018 if at > 0 else -0.018), y - 0.012, fz), dark, (0.026, 0.014, 0.034), head, seg=14)
        elif mood == "blink":
            rod((x - 0.052, y, fz - 0.012), (x + 0.052, y, fz - 0.012), 0.015, glow, head)
        else:
            sphere(1.0, (x, y + 0.012, fz), glow, (0.043, 0.024, 0.072), head, seg=16)


SPARKS = []             # (parent, point, radius): where this picture's fuses burn
TWEAK = {}              # one picture's own turn of ears or hat, and where the eyes look
FUSE = [1.0]            # how long the cords are, as a share of the usual


def fuse(points, parent, size=0.16):
    """A short brown cord through `points`. The flame at its end is not
    modelled: render() notes where it lands and sparks.py draws it."""
    cord, twist = mat("b06c22", 0.8), mat("5c3210", 0.8)
    root = Vector(points[0])
    points = [tuple(root + (Vector(p) - root) * FUSE[0]) for p in points]
    for i, (a, b) in enumerate(zip(points, points[1:])):
        rod(a, b, 0.052, cord if i % 2 == 0 else twist, parent)
        sphere(0.054, b, cord, parent=parent, seg=10)
    SPARKS.append((parent, points[-1], size * 0.95))


def make_head(c, mood, parent, lag=(0.0, 0.0, 0.0)):
    """Head group with its origin at the neck. lag = (sideways, backwards, up)
    trails the loose parts (antenna, ears, cups, cone) behind the movement."""
    ls, lb, lz = lag
    head = empty((0, 0, 0), parent)
    if BOLD[0]:
        head.scale = BOLD_HEAD
    shell = mat(SHELL[c], 0.34)
    trim = mat(TRIM[c], 0.4)
    accent = mat(ACCENT[c], 0.3)
    metal = mat("9aa3b5", 0.3, 0.8)
    if c == 0:
        sphere(1.0, (0, 0, 0.34), shell, (0.36, 0.33, 0.36), head)
        face(head, c, mood, -0.295, 0.31, 0.155, 0)
        cyl(0.075, 0.07, (0, 0, 0.70), trim, head)
        tip = (ls * 0.9, lb * 0.9, 0.98 + lz * 1.6)
        rod((0, 0, 0.70), (ls * 0.3, lb * 0.3, 0.84 + lz * 0.6), 0.028, metal, head)
        rod((ls * 0.3, lb * 0.3, 0.84 + lz * 0.6), tip, 0.028, metal, head)
        sphere(0.095, (tip[0], tip[1], tip[2] + 0.03), accent, parent=head)
        for s in (-1, 1):
            cyl(0.085, 0.07, (s * 0.355, 0, 0.30), trim, head, rot=(0, math.pi / 2, 0))
        fuse([(0.16, -0.02, 0.60), (0.24 + ls, lb * 0.5, 0.85 + lz), (0.28 + ls * 1.6, lb, 1.04 + lz * 1.5)], head)
    elif c == 1:
        box((0.68, 0.56, 0.56), (0, 0, 0.32), shell, 0.16, head)
        face(head, c, mood, -0.265, 0.30, 0.16, 0)
        for s in (-1, 1):
            splay = s * 0.36 + ls * 2.2 - s * lz * 3.5 + s * TWEAK.get("ears", (0, 0))[s > 0]
            lathe([(0.17, 0.0), (0.12, 0.13), (0.015, 0.36)], (s * 0.22, 0.02, 0.54), shell,
                  4, head, False, (1, 0.6, 1), (-lb * 2.5, splay, 0))
            lathe([(0.085, 0.0), (0.008, 0.20)], (s * 0.225, -0.068, 0.60), mat("ffb0a0", 0.5),
                  4, head, False, (1, 0.3, 1), (-lb * 2.5, splay, 0))
        box((0.16, 0.05, 0.05), (0, -0.265, 0.09), trim, 0.015, head)
        fuse([(0.0, 0.0, 0.58), (-0.05 + ls, lb * 0.5, 0.92 + lz), (0.05 + ls * 1.6, lb, 1.18 + lz * 1.5)], head)
    elif c == 2:
        cyl(0.33, 0.42, (0, 0, 0.27), shell, head, bevel=0.11)
        face(head, c, mood, -0.29, 0.27, 0.15, 0)
        cyl(0.34, 0.09, (0, 0, 0.50), trim, head, bevel=0.03)
        sphere(0.20, (0, 0, 0.52), shell, (1, 1, 0.55), head)
        cz = 0.30 + lz * 0.8
        # in play they swing out as he sinks; seen near, they slide down along the head
        out = 0.43 + max(0.0, -lz) * 0.5 if BOLD[0] else 0.45 - max(0.0, -lz) * 0.4
        for s in (-1, 1):
            cyl(0.21, 0.15, (s * out, lb * 0.4, cz), trim, head, rot=(0, math.pi / 2, 0), bevel=0.05)
            cyl(0.11, 0.05, (s * (out + 0.08), lb * 0.4, cz), accent, head, rot=(0, math.pi / 2, 0))
        top = 0.84 + lz * 0.5
        band = [(out * math.cos(i * math.pi / 10), lb * 0.4, cz + (top - cz) * math.sin(i * math.pi / 10) ** 0.8)
                for i in range(11)]
        for i in range(10):
            rod(band[i], band[i + 1], 0.055, trim, head)
            sphere(0.055, band[i + 1], trim, parent=head, seg=10)
        fuse([(0.0, lb * 0.4, top), (0.07 + ls, lb * 0.5, 0.97 + lz), (0.19 + ls * 1.6, lb, 1.05 + lz * 1.5)], head)
    else:
        sphere(1.0, (0, 0, 0.29), shell, (0.34, 0.32, 0.30), head)
        face(head, c, mood, -0.29, 0.27, 0.148, 0)
        hat = empty((0, 0.02, 0.50), head)
        hat.rotation_euler = (math.radians(-8) - lb * 2.0 + TWEAK.get("tip", 0.0), ls * 2.2 + TWEAK.get("hat", 0.0), 0)
        hat.scale = (1.0 - lz * 0.5, 1.0 - lz * 0.5, 1.0 + lz * 0.6)   # felt, not rubber
        if BOLD[0]:     # a squatter cone: the tall one cost the whole robot its size
            hat.scale = (hat.scale[0] * 1.08, hat.scale[1] * 1.08, hat.scale[2] * 0.97)
        # yellow from every side: red only in a ribbon, a ring and the bobble
        cyl(0.40, 0.06, (0, 0, 0.0), shell, hat, bevel=0.02)
        prof = [(0.252, 0.0), (0.232, 0.055), (0.135, 0.265), (0.108, 0.335), (0.035, 0.50)]
        cols = [accent, shell, accent, shell]
        for i in range(4):
            lathe(prof[i:i + 2], (0, 0, 0.02), cols[i], 28, hat)
        sphere(0.11, (0, 0, 0.56), accent, parent=hat)
        # out to the side more than up: the hat is already the top of the cell
        fuse([(0.04, 0, 0.57), (0.21 + ls, lb * 0.5, 0.665 + lz * 0.5), (0.33 + ls * 1.6, lb, 0.66 + lz * 0.6)], hat, 0.14)
    return head


def make_bot(c, facing=0.0, step=0, mood="open", arms="down", lift=0.0, squash=1.0,
             lean=0.0, headoff=(0, 0, 0), headrot=(0, 0, 0), loc=(0, 0, 0),
             feet=None, bob=None, lag=(0.0, 0.0, 0.0), swing=None):
    root = empty(loc)
    root.rotation_euler = (0, 0, facing)
    root.scale = (1.0 + (1.0 - squash) * 0.6, 1.0 + (1.0 - squash) * 0.6, squash)
    shell = mat(SHELL[c], 0.34)
    trim = mat(TRIM[c], 0.4)
    foot = mat("2a3044", 0.45)
    lf = step == 1
    rf = step == 2
    for i, (s, fwd, back) in enumerate(((-1, rf, lf), (1, lf, rf))):
        y = -0.11 if fwd else (0.11 if back else -0.015)
        z = 0.085 + (0.085 if fwd else 0.0) + lift
        if feet:
            y, z = feet[i][0], 0.085 + feet[i][1] + lift
        sphere(1.0, (s * (0.19 if BOLD[0] else 0.165), y, z), foot,
               (0.15, 0.19, 0.10) if BOLD[0] else (0.125, 0.17, 0.09), root)
    if bob is None:
        bob = 0.03 if step else 0.0
    body = empty((0, 0, lift + bob), root)
    body.rotation_euler = (0, lean, 0)
    cyl(0.215, 0.26, (0, 0, 0.27), shell, body, bevel=0.09, r2=0.175)
    cyl(0.222, 0.055, (0, 0, 0.20), trim, body, bevel=0.015)
    sphere(0.055, (0, -0.185, 0.30), mat(ACCENT[c], 0.3, emit=0.8), (1, 0.6, 1), body)
    for s in (-1, 1):
        if arms == "up":
            hand = (s * 0.35, -0.02, 0.70)
        elif arms == "out":
            hand = (s * 0.37, -0.02, 0.36)
        elif arms == "limp":
            hand = (s * 0.27, -0.07, 0.13)
        elif arms == "apart":           # about to clap
            hand = (s * 0.37, -0.22, 0.43)
        elif arms == "clap":
            hand = (s * 0.086, -0.36, 0.38)
        elif isinstance(arms, tuple):   # each where the pose wants it: left, right
            hand = arms[s > 0]
        else:
            sw = 0.0
            if step:
                sw = 0.14 if (step == 1) == (s < 0) else -0.14
            if swing is not None:
                sw = swing * -s
            hand = (s * 0.31, -sw, 0.22 + abs(sw) * 0.4)
        rod((s * 0.17, 0, 0.36), hand, 0.045, foot, body)
        sphere(0.082 if arms not in ("apart", "clap") else 0.095, hand, shell, parent=body)
    if arms == "clap":                      # the smack
        spark = mat("ffe25a", 0.4, emit=1.4)
        for a in (-1.75, -1.3, 1.3, 1.75):
            d = Vector((math.sin(a), 0, math.cos(a)))
            at = Vector((0, -0.42, 0.33))
            rod(at + d * 0.25, at + d * 0.36, 0.022, spark, body)
    neck = empty((headoff[0], headoff[1], 0.38 + headoff[2]), body)
    neck.rotation_euler = headrot
    make_head(c, mood, neck, lag)
    return root


BOLD_TILT = math.radians(55)     # the camera of the robots in play (90 is level)
BOLD_FUSE = 0.68                 # shorter cords, so the flame does not cost size

FACING = {1: math.pi, 2: 0.0, 3: -0.88, 4: 0.88}   # up down left right; 3/4 profiles keep one eye in view

ACTOR_W = 1.0
ACTOR_H = 1.5
# actors are rendered with a wide margin, so that no pose is cut off in the render;
# reduce.py fits each one back into the cell
ACTOR_MARGIN = 0.35         # tiles, all round (reduce.py has the same number)


def actor_stage():
    # bottom of the cell is just in front of the feet (ground point y = -0.22)
    w, h = ACTOR_W + 2 * ACTOR_MARGIN, ACTOR_H + 2 * ACTOR_MARGIN
    v_bottom = -0.235 * math.cos(BOLD_TILT) - ACTOR_MARGIN
    look_v = v_bottom + h / 2.0
    look = (0, look_v * math.cos(BOLD_TILT), look_v * math.sin(BOLD_TILT))
    stage(w, h, look, BOLD_TILT, int(PPT * w), int(PPT * h), ambient=0.6)


def puffs(seed, n, spread, z, r):
    rnd = random.Random(seed)
    for i in range(n):
        a = 2 * math.pi * i / n + rnd.uniform(-0.3, 0.3)
        sphere(r * rnd.uniform(0.7, 1.2), (spread * math.cos(a), spread * math.sin(a) * 0.6,
                                           z + rnd.uniform(-0.08, 0.12)), mat("c9ccd8", 0.9))


# one walk cycle: (left foot y, lift), (right foot y, lift), body bob, squash, arm swing, lag up
ART_POSE_IDLE = 28
WALK = [
    ((-0.13, 0.00), (0.13, 0.02), 0.000, 1.00, 0.15, 0.000),     # contact
    ((-0.07, 0.00), (0.10, 0.09), -0.030, 0.92, 0.09, 0.050),    # down: squash
    ((0.00, 0.00), (-0.03, 0.14), 0.040, 1.06, 0.00, -0.055),    # pass: stretch
    ((0.13, 0.02), (-0.13, 0.00), 0.000, 1.00, -0.15, 0.000),
    ((0.10, 0.09), (-0.07, 0.00), -0.030, 0.92, -0.09, 0.050),
    ((-0.03, 0.14), (0.00, 0.00), 0.040, 1.06, 0.00, -0.055),
]
# the loose parts swing from side to side half a beat behind the feet
WALK_SWAY = [0.030, 0.055, 0.020, -0.030, -0.055, -0.020]


def actor(c, pose):
    def build():
        BOLD[0], FUSE[0] = True, BOLD_FUSE
        try:
            actor_stage()
            pose_bot()
        finally:
            BOLD[0], FUSE[0] = False, 1.0

    def pose_bot():
        if pose < ART_POSE_IDLE:
            d, f = pose // 7 + 1, pose % 7
            if f == 0:
                make_bot(c, FACING[d])
                return
            lf, rf, bob, sq, sw, lz = WALK[f - 1]
            make_bot(c, FACING[d], 0, squash=sq, feet=(lf, rf), bob=bob, swing=sw,
                     lag=(WALK_SWAY[f - 1], 0.035, -lz))
        elif pose < 32:
            k = pose - 28
            if k == 0:      # breathe out
                make_bot(c, 0.0, 0, squash=0.95, lag=(0, 0, 0.03))
            elif k == 1:    # blink
                make_bot(c, 0.0, 0, "blink")
            elif k == 2:    # look left
                make_bot(c, 0.0, 0, headrot=(0, -0.10, -0.55), lag=(0.05, 0, 0))
            else:           # look right
                make_bot(c, 0.0, 0, headrot=(0, 0.10, 0.55), lag=(-0.05, 0, 0))
        elif pose < 40:
            fit = empty()
            fit.scale = (0.94, 0.94, 0.94)
            before = set(bpy.context.scene.collection.objects)
            death(c, pose - 32)
            for ob in set(bpy.context.scene.collection.objects) - before:
                if ob.parent is None:
                    ob.parent = fit
        elif pose < 46:     # win dance: crouch, leap, hang, land, kick left, kick right
            k = pose - 40
            kw = [dict(squash=0.82, lag=(0, 0, 0.07), arms="out"),
                  dict(squash=1.12, lift=0.09, lag=(0, 0, -0.08), arms="up"),
                  dict(squash=1.02, lift=0.20, lag=(0.02, 0, 0.0), arms="up", feet=((-0.10, 0.07), (-0.10, 0.07))),
                  dict(squash=0.86, lag=(0, 0, 0.08), arms="up"),
                  dict(lean=-0.22, lag=(0.09, 0, -0.02), arms="up", feet=((0, 0), (-0.06, 0.17)), headrot=(0, -0.2, 0)),
                  dict(lean=0.22, lag=(-0.09, 0, -0.02), arms="up", feet=((-0.06, 0.17), (0, 0)), headrot=(0, 0.2, 0))][k]
            make_bot(c, 0.0, 0, "happy", kw.pop("arms"), **kw)
        else:               # spawn: a spark, a stretch, a squash, settle
            k = pose - 46
            if k == 0:
                puffs(3, 7, 0.20, 0.16, 0.10)
                r = make_bot(c, 0.0, 0, "happy")
                r.scale = (0.42, 0.42, 0.55)
            elif k == 1:
                r = make_bot(c, 0.0, 0, "open", "up", squash=1.22, lift=0.08, lag=(0, 0, -0.09))
                if c == 3:      # his hat would leave the picture
                    r.scale = (0.86, 0.86, 0.86)
                puffs(4, 6, 0.28, 0.06, 0.055)
            elif k == 2:
                make_bot(c, 0.0, 0, "blink", "out", squash=0.76, lag=(0, 0, 0.10))
            else:
                make_bot(c, 0.0, 0, "happy", "out", squash=1.05, lag=(0, 0, -0.04))
    return build


# ---- moods: a robot left standing, and one beside a lit bomb (artdefs.h ART_MOOD_*)

DOWN = (0.31, 0.0, 0.22)                    # a hand at rest


def hands(left=DOWN, right=DOWN):
    return ((-left[0], left[1], left[2]), right)


# Four frames for each: Pip scratches his head, Rusty twitches an ear, Bolt
# nods to his music, Zig's hat slips over his eyes and he pushes it back.
FIDGET = (
    ((dict(arms=hands(right=(0.50, -0.22, 0.66)), headrot=(0, 0.10, 0), lag=(-0.03, 0, 0)), {}),
     (dict(arms=hands(right=(0.52, -0.22, 0.86)), headrot=(0, 0.15, 0), lag=(0.05, 0, 0)), dict(look=0.02)),
     (dict(arms=hands(right=(0.51, -0.22, 0.72)), headrot=(0, 0.13, 0), lag=(-0.06, 0, 0), mood="blink"), {}),
     (dict(arms=hands(right=(0.52, -0.22, 0.86)), headrot=(0, 0.10, 0), lag=(0.05, 0, 0)), dict(look=0.02))),
    ((dict(headrot=(0, -0.06, -0.18)), dict(ears=(0, 0.55), look=0.02)),
     (dict(headrot=(0, -0.08, -0.24)), dict(ears=(0, -0.20), look=0.02)),
     (dict(headrot=(0, 0.06, 0.18)), dict(ears=(0.55, 0), look=-0.02)),
     (dict(headrot=(0, 0.08, 0.24), mood="blink"), dict(ears=(-0.20, 0)))),
    ((dict(arms=hands((0.36, -0.10, 0.34), (0.36, -0.10, 0.34)), lean=0.10, headrot=(0.11, 0.10, 0), mood="happy", squash=0.95), {}),
     (dict(arms=hands((0.38, -0.06, 0.46), (0.33, -0.10, 0.30)), lean=0.03, headrot=(-0.06, 0.03, 0), mood="happy", bob=0.03), {}),
     (dict(arms=hands((0.36, -0.10, 0.34), (0.36, -0.10, 0.34)), lean=-0.10, headrot=(0.11, -0.10, 0), mood="happy", squash=0.95), {}),
     (dict(arms=hands((0.33, -0.10, 0.30), (0.38, -0.06, 0.46)), lean=-0.03, headrot=(-0.06, -0.03, 0), mood="happy", bob=0.03), {})),
    ((dict(headrot=(0.05, 0.05, 0)), dict(hat=0.16, tip=0.16)),
     (dict(headrot=(0.08, 0.06, 0), mood="blink", arms="out"), dict(hat=0.24, tip=0.22)),
     (dict(arms=hands((0.42, -0.18, 0.86), (0.42, -0.18, 0.86))), dict(hat=0.08, tip=0.12)),
     (dict(arms=hands((0.44, -0.12, 0.94), (0.44, -0.12, 0.94)), mood="happy"), dict(hat=0.0, tip=-0.06))),
)


def mood(c, col):
    """Columns 0..3 the fidget, 4 and 5 worried: hands at the mouth, and eyes
    that go from one side to the other, so it suits a bomb on any side."""
    def build():
        BOLD[0], FUSE[0] = True, BOLD_FUSE
        try:
            actor_stage()
            if col < 4:
                pose, tweak = FIDGET[c][col]
            else:
                s = -1 if col == 4 else 1
                near = (0.11, -0.42, 0.40)
                pose = dict(mood="worried", squash=0.90, lean=-0.05 * s, headoff=(0.015 * s, 0, 0),
                            headrot=(0.04, -0.05 * s, 0), arms=hands(near, near), lag=(0.02 * s, 0, -0.03))
                tweak = dict(look=0.035 * s)
            TWEAK.update(tweak)
            make_bot(c, 0.0, 0, **pose)
        finally:
            BOLD[0], FUSE[0] = False, 1.0
            TWEAK.clear()
    return build


# ---- the podium: face on, at the robot's own height (artdefs.h ART_BIG_*)

PODIUM_W = 1.18             # the cell, in tiles of the models' world
PODIUM_H = 1.77
PODIUM_FUSE = 0.6           # shorter cords, so the flame stays in the cell
PODIUM_FLOOR = -0.045       # the bottom of the cell, just under the soles
PODIUM_TILT = math.radians(86)
PODIUM_SUNS = (((-0.55, -0.50, 0.66), 2.7, (1.0, 0.95, 0.86), 14),     # stage key
               ((0.70, -0.65, 0.15), 0.8, (0.72, 0.82, 1.0), 30),      # cool fill
               ((0.40, 0.70, 0.60), 2.4, (0.80, 0.88, 1.0), 8))        # rim from behind


def podium_stage():
    mid = PODIUM_FLOOR + PODIUM_H / 2.0
    stage(PODIUM_W, PODIUM_H, (0, 0, mid / math.sin(PODIUM_TILT)), PODIUM_TILT,
          int(PPT * PODIUM_W), int(PPT * PODIUM_H), ambient=0.55, lights=PODIUM_SUNS)


HAPPY = dict(mood="happy", arms="up")
SLUMP = dict(mood="sad", arms="limp", squash=0.93, headoff=(0.0, -0.02, -0.035),
             headrot=(0.20, -0.08, 0.0), lag=(0.045, -0.03, -0.09))
# one per column of the sheet
PODIUM = (
    dict(),                                                             # rest
    dict(mood="blink"),
    dict(squash=0.95, lag=(0.0, 0.0, 0.035)),                           # breathe
    dict(HAPPY, arms="out", squash=0.83, lag=(0.0, 0.0, 0.07)),         # crouch
    dict(HAPPY, squash=1.05, lift=0.05, lag=(0.0, 0.0, -0.05)),         # rise
    dict(HAPPY, squash=1.0, lift=0.09, lag=(0.02, 0.0, 0.0), feet=((-0.08, 0.05), (-0.08, 0.05))),
    dict(HAPPY, squash=0.89, lag=(0.0, 0.0, 0.08)),                     # land
    SLUMP,
    dict(SLUMP, mood="blink", squash=0.87, headoff=(0.0, -0.03, -0.06),  # sigh
         headrot=(0.29, -0.10, 0.0), lag=(0.055, -0.03, -0.11)),
    dict(arms="apart", headrot=(0.0, -0.09, 0.0), lag=(0.03, 0.0, 0.0)),        # clap: hands apart
    dict(arms="clap", mood="happy", squash=0.95, headrot=(0.04, 0.07, 0.0), lag=(-0.03, 0.0, 0.02)),
)


def podium(c, col):
    def build():
        podium_stage()
        FUSE[0] = PODIUM_FUSE
        try:
            make_bot(c, **PODIUM[col])
        finally:
            FUSE[0] = 1.0
    return build


def finer(build):
    def run():
        global PPT
        PPT *= 2
        try:
            build()
        finally:
            PPT //= 2
    return run


def death(c, k):
    """Eight frames: hit, squash, the head springs off, flies, falls, and
    bounces to rest in a heap of spare parts."""
    if k == 0:
        make_bot(c, 0.0, 0, "dead", "out", lift=0.05, lean=0.22, headrot=(0, 0.25, 0), lag=(-0.09, 0, 0.05))
    elif k == 1:
        make_bot(c, 0.0, 0, "dead", "out", squash=0.66, lag=(0, 0, 0.11))
    elif k == 2:
        make_bot(c, 0.0, 1, "dead", "up", squash=1.14, headoff=(0.0, -0.03, 0.20),
                 headrot=(0.25, -0.45, 0.2), lag=(0.07, 0, -0.08))
    else:
        t = k - 3
        drop = [0.42, 0.20, -0.30, -0.19, -0.30][t]
        # on its side it is widest: the hat and the fuse must stay in the cell
        holder = empty((-0.19 if t == 0 else 0.0, -0.04, 0.34 + drop))
        holder.rotation_euler = [(0.5, 1.5, 0.4), (0.4, 2.5, 0.3), (0.1, 0.25, 0.1), (0.1, -0.05, 0.05),
                                 (0.1, 0.12, 0.0)][t]
        sc = [0.82, 0.83, 0.82, 0.80, 0.78][t]
        squash = [1.0, 1.0, 0.70, 1.05, 1.0][t]
        holder.scale = (sc * (2 - squash), sc * (2 - squash), sc * squash)
        make_head(c, "dead", holder, lag=(0.0, 0, [-0.06, -0.08, 0.11, -0.04, 0.0][t]))
        rnd = random.Random(40 + c)
        spread = [0.16, 0.20, 0.25, 0.26, 0.26][t]
        for i, col in enumerate([SHELL[c], "2a3044", TRIM[c], "2a3044", "9aa3b5"]):
            a = 2 * math.pi * i / 5 + 0.5
            z = [0.34, 0.30, 0.10, 0.09, 0.06][t] + rnd.uniform(0, [0.22, 0.16, 0.03, 0.08, 0.02][t])
            box((0.11, 0.09, 0.08), (spread * math.cos(a) * 1.15, spread * math.sin(a) * 0.55, z),
                mat(col, 0.4), 0.025, rot=(rnd.random() * 3, rnd.random() * 3, rnd.random() * 3))
        puffs(7 + t, [7, 7, 7, 5, 3][t], [0.22, 0.25, 0.28, 0.29, 0.30][t],
              [0.30, 0.24, 0.14, 0.11, 0.08][t], [0.13, 0.11, 0.10, 0.07, 0.045][t])


# ---------------------------------------------------------------- tiles
THEMES = ["garden", "factory", "ice"]


def tile_stage(clear=False):
    stage(1.0, math.cos(TILE_TILT), (0, 0, 0), TILE_TILT, PPT,
          int(round(PPT * math.cos(TILE_TILT))), transparent=clear, ambient=0.62)


def plane(m, z=0.0, size=3.0):
    s = size / 2
    mesh_obj("pl", [(-s, -s, z), (s, -s, z), (s, s, z), (-s, s, z)], [(0, 1, 2, 3)], m)


def floor(theme, variant):
    """Calm ground: detail stays low in contrast so actors stand out."""
    rnd = random.Random(theme * 10 + variant)
    if theme == 0:
        plane(mat("5f9e45", 0.95, noise=0.16, noise_scale=7))
        blade = mat("74b552", 0.9)
        for _ in range((16, 16, 11, 7)[variant]):
            x, y = rnd.uniform(-0.4, 0.4), rnd.uniform(-0.4, 0.4)
            for j in (-1, 0, 1):
                rod((x, y, 0), (x + j * 0.028 + rnd.uniform(-0.01, 0.01), y + 0.02, 0.06), 0.008, blade)
        if variant == 1:
            for x, y in ((-0.22, 0.2), (0.25, -0.18)):
                for k in range(5):
                    a = k * 2 * math.pi / 5
                    sphere(0.022, (x + 0.028 * math.cos(a), y + 0.028 * math.sin(a), 0.02), mat("d9e8c0", 0.7), seg=10)
                sphere(0.018, (x, y, 0.035), mat("f2c230", 0.7), seg=10)
        if variant == 3:     # clover
            for x, y in ((0.20, 0.17), (0.27, 0.10), (0.16, 0.07)):
                for k in range(3):
                    a = k * math.tau / 3 + x * 9
                    sphere(0.024, (x + 0.024 * math.cos(a), y + 0.024 * math.sin(a), 0.01), mat("4f9440", 0.8), (1, 1, 0.5), seg=10)
    elif theme == 1:
        base = "6c7486"
        plane(mat("3c4252", 0.6), -0.02)
        box((0.97, 0.97, 0.04), (0, 0, -0.02), mat(base, 0.5, 0.35, noise=0.07, noise_scale=3), 0.015)
        for sx in (-1, 1):
            for sy in (-1, 1):
                sphere(0.032, (sx * 0.40, sy * 0.40, 0.0), mat("8992a6", 0.35, 0.6), (1, 1, 0.6), seg=12)
        if variant == 1:
            for i in range(-1, 2):
                for j in range(-1, 2):
                    box((0.17, 0.06, 0.012), (i * 0.23, j * 0.23, 0.004), mat("757e93", 0.45, 0.4),
                        rot=(0, 0, math.pi / 4 if (i + j) % 2 else -math.pi / 4))
        if variant == 2:     # two plates, one beside the other
            box((0.02, 0.97, 0.012), (-0.12, 0, 0), mat("4a5264", 0.6))
            for y in (-0.40, 0.40):
                for x in (-0.19, -0.05):
                    sphere(0.026, (x, y, 0.0), mat("8992a6", 0.35, 0.6), (1, 1, 0.6), seg=12)
        if variant == 3:     # scratched
            for x, y, ln in ((-0.12, 0.10, 0.20), (-0.05, 0.05, 0.13), (0.10, -0.20, 0.11)):
                rod((x, y, -0.001), (x + ln, y + ln * 0.35, -0.001), 0.005, mat("828b9f", 0.4, 0.5))
    else:
        base = "a9cfe8"
        plane(mat(base, 0.22, noise=0.09, noise_scale=3.2))
        streak = mat("d2ecfa", 0.2)
        for _ in range((3, 4, 2, 1)[variant]):
            x, y = rnd.uniform(-0.3, 0.3), rnd.uniform(-0.3, 0.3)
            ln = rnd.uniform(0.08, 0.2)
            rod((x, y, 0.0), (x + ln, y + ln * 0.8, 0.0), 0.007, streak)
        if variant == 3:     # a hair crack
            for a, b in (((-0.30, -0.16), (-0.13, -0.04)), ((-0.13, -0.04), (0.05, 0.01)), ((0.05, 0.01), (0.20, 0.19)), ((0.05, 0.01), (0.10, -0.12))):
                rod((*a, 0.0), (*b, 0.0), 0.005, mat("84b2d2", 0.3))
        if variant == 1:
            for _ in range(10):
                sphere(rnd.uniform(0.008, 0.018), (rnd.uniform(-.4, .4), rnd.uniform(-.4, .4), 0), mat("eef8ff", 0.5), seg=8)


# A solid tile: top face 0.75 deep at the back, front face 0.433 high, so the
# two together exactly fill the cell.
TOP_H = 0.433
FRONT_Y = -0.5
BACK_Y = 0.25
MID_Y = (FRONT_Y + BACK_Y) / 2


GREENS = ["2f6b31", "3a7d36", "48903c", "2b6030"]


def hedge(seed):
    """A clipped hedge from left to right. The leaves that cross a cell's left
    or right edge are the same in every hedge, so no seam shows there."""
    box((2.0, 0.75, 0.36), (0, MID_Y, 0.18), mat("23512a", 0.9, noise=0.3, noise_scale=14), 0.09)
    for own in (True, False):
        rnd = random.Random(seed if own else 99)
        for i in range(90 if own else 24):
            x = rnd.uniform(-0.42, 0.42) if own else rnd.uniform(-0.09, 0.09)
            if i % 3:
                y, z = rnd.uniform(FRONT_Y + 0.05, BACK_Y - 0.02), rnd.uniform(0.33, 0.39)
            else:
                y, z = FRONT_Y + 0.04, rnd.uniform(0.05, 0.36)
            size, green = rnd.uniform(0.045, 0.085), mat(rnd.choice(GREENS), 0.85)
            for at in ((x,) if own else (x - 0.5, x + 0.5)):
                rock(size, (at, y, z), green, 0.25, i, (1, 1, 0.75))


BRICKS = ["9c4a34", "8a3f2e", "a8563a"]
BRICKS_LIT = ["633024", "572920", "6b3728"]      # at the right, where the light falls on them: as dark as at the left
ICE_BRICKS = ["6fa6d2", "7db4da"]
PIPE_Y, PIPE_Z = MID_Y - 0.02, 0.50


def front(theme):
    """Body and front of the wall, without what lies on it."""
    box((1.04, 0.70, 0.40), (0, MID_Y + 0.025, 0.20), mat(*(("3a2b2a", 0.9) if theme == 1 else ("3c6c9c", 0.4))))
    if theme == 1:       # bricks
        for row in range(3):
            off = 0.25 if row % 2 else 0.0
            for i in range(-2, 3):
                box((0.47, 0.06, 0.112), (i * 0.5 + off, FRONT_Y + 0.02, 0.07 + row * 0.13),
                    mat(BRICKS[(i + row) % 3], 0.85, noise=0.12, noise_scale=12), 0.012)
    else:                # packed ice
        for row in range(2):
            off = 0.25 if row else 0.0
            for i in range(-2, 3):
                box((0.475, 0.09, 0.19), (i * 0.5 + off, FRONT_Y + 0.035, 0.10 + row * 0.205),
                    mat(ICE_BRICKS[(i + row) % 2], 0.25, noise=0.1, noise_scale=5), 0.035)


def cap(theme, x0, x1, y0, y1):
    """A steel plate, or a slab of snow, on top of the wall."""
    size, at = (x1 - x0, y1 - y0), ((x0 + x1) / 2, (y0 + y1) / 2)
    if theme == 1:
        box((*size, 0.07), (*at, 0.425), mat("525a6c", 0.45, 0.5), 0.022)
    else:
        box((*size, 0.09), (*at, 0.43), mat("d4ecfb", 0.55, noise=0.06), 0.04)


def pipe():
    return mat("2f9a8c", 0.3, 0.6)


def clamp():
    return mat("c9a04a", 0.3, 0.8)


def border(theme):
    if theme == 0:
        hedge(100)
        for x, y in ((-0.22, -0.05), (0.27, 0.12)):
            sphere(0.035, (x, y, 0.44), mat("f4e9ff", 0.6), seg=10)
        return
    front(theme)
    for i in range(-2, 3):
        cap(theme, i * 0.5 + (0.0075 if theme == 1 else 0.01), i * 0.5 + (0.4925 if theme == 1 else 0.49), -0.485, 0.245)
    if theme == 1:       # a pipe on the brick wall
        cyl(0.085, 1.1, (0, PIPE_Y, PIPE_Z), pipe(), rot=(0, math.pi / 2, 0))
        for x in (-0.25, 0.25):
            cyl(0.115, 0.09, (x, PIPE_Y, PIPE_Z), clamp(), rot=(0, math.pi / 2, 0))


# The same walls running down the sides (artdefs.h, ART_TILE_SIDE_L and on).
# Straight from the front one never sees the inner face of such a wall, only
# its top: so its foot stands out towards the field, course by course, and a
# strip of floor is left beside it. u is measured from the middle of the cell
# out to the window's edge, s is -1 for the wall on the left and 1 on the right.
INNER = -0.22           # where the top ends
PIPE_U = 0.13


def side_half(theme, s, y, seed, foot=False):
    """Half a cell of it, from y - 0.25 to y + 0.25; or only the bricks of its
    foot, of which every other course reaches half a brick further."""
    rnd = random.Random(seed)

    def at(u, v, z):
        return (s * u, y + v, z)

    if theme == 0:
        box((0.80, 0.52, 0.36), at(0.18, 0, 0.18), mat("23512a", 0.9, noise=0.3, noise_scale=14), 0.09)
        box((0.20, 0.52, 0.20), at(-0.26, 0, 0.10), mat("23512a", 0.9, noise=0.3, noise_scale=14), 0.06)
        for i in range(62):
            v = rnd.uniform(-0.25, 0.25)
            if i % 3:
                p = at(rnd.uniform(INNER + 0.02, 0.5), v, rnd.uniform(0.33, 0.39))
            else:        # down the inner side
                k = rnd.uniform(0, 1)
                p = at(INNER - 0.14 * k, v, 0.33 - 0.27 * k)
            rock(rnd.uniform(0.045, 0.085), p, mat(rnd.choice(GREENS), 0.85), 0.25, i, (1, 1, 0.75))
        return
    if not foot:
        body = mat("3a2b2a", 0.9) if theme == 1 else mat("3c6c9c", 0.4)
        box((0.80, 0.50, 0.40), at(0.20, 0, 0.20), body)
        x = sorted((s * INNER, s * 0.60))
        gap = 0.0075 if theme == 1 else 0.01
        cap(theme, x[0], x[1], y - 0.25 + gap, y + 0.25 - gap)
        if theme == 1:
            cyl(0.085, 0.50, at(PIPE_U, 0, PIPE_Z), pipe(), rot=(math.pi / 2, 0, 0), bevel=0.0)
    k = int(round(y * 2))
    if theme == 1:
        for row in range(3):                 # the lowest stands out farthest
            u = INNER + 0.05 - 0.07 * (3 - row)
            box((0.20, 0.47, 0.112), at(u + 0.10, 0 if row % 2 else 0.25, 0.07 + row * 0.12),
                mat((BRICKS_LIT if s > 0 else BRICKS)[(k + row) % 2 + (row == 1)], 0.85, noise=0.12, noise_scale=12), 0.012)
    else:
        for row in range(2):
            u = INNER - 0.09 * (2 - row)
            box((0.24, 0.475, 0.19), at(u + 0.12, 0 if row else 0.25, 0.10 + row * 0.19),
                mat(ICE_BRICKS[(k + row) % 2], 0.25, noise=0.1, noise_scale=5), 0.035)


def side_clamp(s, y):
    cyl(0.115, 0.09, (s * PIPE_U, y, PIPE_Z), clamp(), rot=(math.pi / 2, 0, 0))


def side(theme, s, second=False):
    """One cell of the wall down a side; the cells above and below are there
    too, so that light and leaves go on over the edge."""
    for k in range(-3, 4):
        side_half(theme, s, k * 0.5, 300 + theme * 10 + k % 2)
        if theme == 1:
            side_clamp(s, k * 0.5 + 0.25)
    if second:
        extra(theme, s * PIPE_U, -0.15)


def extra(theme, x, y):
    """What the second of a kind has: nothing that stirs, and no flower."""
    if theme == 0:       # young shoots
        for i in range(11):
            a = i * 2.4
            rock(0.055, (x + 0.021 * i ** 0.9 * math.cos(a), y + 0.021 * i ** 0.9 * math.sin(a), 0.44), mat("5aa648" if i % 3 else "79bd58", 0.85),
                 0.25, i, (1, 1, 0.8))
    elif theme == 1:     # a gauge
        cyl(0.15, 0.10, (x, y, 0.57), mat("8992a6", 0.3, 0.8))
        cyl(0.115, 0.02, (x, y, 0.625), mat("f4f6fa", 0.6))
        rod((x, y, 0.645), (x + 0.055, y + 0.065, 0.645), 0.016, mat("c8301c", 0.5))
        sphere(0.024, (x, y, 0.645), mat("22252e", 0.5), seg=10)
    else:                # two splinters of ice, smaller than those at the top
        for dx, dy, size, h, tilt in ((-0.07, 0.0, 0.085, 0.27, -0.3), (0.06, 0.03, 0.10, 0.36, 0.1), (0.06, -0.09, 0.06, 0.16, 0.3)):
            lathe([(size, 0), (size * 0.9, h * 0.6), (0.001, h)], (x + dx, y + dy, 0.42), mat("58c4e8", 0.12), 6,
                  rot=(0.25, tilt, 0), smooth=False)


def bottom(theme, second=False):
    """The wall along the bottom, as at the top but without flowers."""
    if theme == 0:
        hedge(140)
    else:
        border(theme)
    if second:
        extra(theme, 0.0, PIPE_Y)


def corner(theme, s, top):
    """Where a side (s) meets the wall at the top or at the bottom."""
    halves = (-2.0, -1.5, -1.0) if top else (0.5, 1.0, 1.5)
    if theme == 0:
        hedge(150 + 2 * top + (s > 0))
        halves = (-1.5, -1.0, -0.75) if top else halves
    for y in halves:
        side_half(theme, s, y, 300 + theme * 10 + int(y * 2) % 2)
    if theme == 0:
        return
    front(theme)
    long = sorted((s * INNER, s * 0.60))
    y0 = -0.745 if top else -0.485
    if not top:
        side_half(theme, s, 0.0, 0, foot=True)
    else:                                # the side's foot, up to the front wall
        side_half(theme, s, -0.5, 0, foot=True)
    cap(theme, long[0], long[1], y0, 0.245)
    rest = sorted((s * (INNER - 0.01), -s * 0.60))
    cap(theme, rest[0], rest[1], -0.485, 0.245)
    if theme != 1:
        return
    # the pipe goes round the corner
    r, turn = 0.14, 1 if top else -1
    x, y = s * (PIPE_U - r), PIPE_Y - turn * r
    ring = [(x + s * r * math.sin(a), y + turn * r * math.cos(a), PIPE_Z) for a in (i * math.pi / 16 for i in range(9))]
    for a, b in zip(ring, ring[1:]):
        rod(a, b, 0.085, pipe())
    for p in ring[1:-1]:
        sphere(0.085, p, pipe(), seg=16)
    rod((x, PIPE_Y, PIPE_Z), (-s * 0.6, PIPE_Y, PIPE_Z), 0.085, pipe())
    rod((s * PIPE_U, y, PIPE_Z), (s * PIPE_U, -1.3 if top else 1.3, PIPE_Z), 0.085, pipe())
    cyl(0.115, 0.09, (-s * 0.25, PIPE_Y, PIPE_Z), clamp(), rot=(0, math.pi / 2, 0))
    side_clamp(s, -0.75 if top else 0.25)


def pillar(theme):
    rnd = random.Random(200 + theme)
    if theme == 0:       # mossy stone block
        box((0.94, 0.72, 0.42), (0, MID_Y, 0.21), mat("8d8f94", 0.85, noise=0.18, noise_scale=8), 0.09)
        box((0.62, 0.46, 0.07), (0, MID_Y, 0.43), mat("a6a8ac", 0.8, noise=0.14, noise_scale=10), 0.035)
        for i in range(16):
            x = rnd.uniform(-0.45, -0.2) if i < 11 else rnd.uniform(0.2, 0.42)
            rock(rnd.uniform(0.035, 0.07), (x, rnd.uniform(-0.48, -0.28), rnd.uniform(0.37, 0.43) if i % 2 else rnd.uniform(0.3, 0.42)),
                 mat("5c8a3a", 0.95), 0.3, i, (1, 1, 0.55))
    elif theme == 1:     # riveted steel column with hazard front
        box((0.90, 0.70, 0.40), (0, MID_Y, 0.20), mat("8c95a8", 0.38, 0.65), 0.07)
        box((0.66, 0.46, 0.06), (0, MID_Y, 0.41), mat("aab3c6", 0.32, 0.7), 0.025)
        box((0.82, 0.03, 0.22), (0, FRONT_Y + 0.012, 0.19), mat("f2bc18", 0.5), 0.006)
        for i in range(-2, 3):
            mesh_obj("stripe", [(i * 0.18 - 0.07, FRONT_Y - 0.006, 0.085), (i * 0.18 + 0.01, FRONT_Y - 0.006, 0.085),
                                (i * 0.18 + 0.08, FRONT_Y - 0.006, 0.295), (i * 0.18 + 0.0, FRONT_Y - 0.006, 0.295)],
                     [(0, 1, 2, 3)], mat("22252e", 0.6))
        for sx in (-1, 1):
            for sy in (-1, 1):
                sphere(0.04, (sx * 0.37, MID_Y + sy * 0.27, 0.40), mat("c3cad8", 0.3, 0.8), (1, 1, 0.6), seg=12)
    else:                # dark rock under snow
        rock(0.47, (0, MID_Y, 0.14), mat("4a5874", 0.7, noise=0.15), 0.13, 5, (1.05, 0.82, 0.8))
        box((0.9, 0.68, 0.24), (0, MID_Y, 0.12), mat("404c68", 0.75), 0.09)
        rock(0.36, (-0.02, MID_Y + 0.03, 0.42), mat("eef7ff", 0.6), 0.09, 9, (1.12, 0.85, 0.42))
        for i, x in enumerate((-0.31, -0.11, 0.17, 0.33)):
            sphere(0.075, (x, FRONT_Y + 0.13, 0.36), mat("e4f2fd", 0.6), (1, 0.8, 1.15 + 0.3 * (i % 2)), seg=14)


def block_parts(theme):
    """The breakable block as a list of (object) so crumble can scatter it."""
    obs = []
    if theme == 0:       # wooden crate with a cross brace
        wood = mat("c28a45", 0.7, noise=0.18, noise_scale=10)
        frame = mat("8a5626", 0.65, noise=0.15, noise_scale=12)
        W, D, H = 0.86, 0.66, 0.38
        obs.append(box((W - 0.05, D - 0.05, H - 0.04), (0, MID_Y, H / 2), wood, 0.02))
        for y in (MID_Y - D / 2 + 0.05, MID_Y + D / 2 - 0.05):
            obs.append(box((W, 0.11, 0.07), (0, y, H), frame, 0.015))
        for x in (-W / 2 + 0.06, W / 2 - 0.06):
            obs.append(box((0.12, D, 0.07), (x, MID_Y, H + 0.006), frame, 0.015))
        ang = math.atan2(D - 0.18, W - 0.2)
        obs.append(box((math.hypot(W - 0.2, D - 0.18), 0.095, 0.05), (0, MID_Y, H), frame, 0.012, rot=(0, 0, ang)))
        obs.append(box((W, 0.04, 0.08), (0, MID_Y - D / 2, H - 0.04), frame, 0.01))
        obs.append(box((W, 0.04, 0.07), (0, MID_Y - D / 2, 0.05), frame, 0.01))
        for x in (-W / 2 + 0.05, W / 2 - 0.05):
            obs.append(box((0.1, 0.04, H), (x, MID_Y - D / 2, H / 2), frame, 0.01))
    elif theme == 1:     # green drum: orange is the flame's and the hot bomb's
        paint = mat("2f9d78", 0.42, 0.2)
        rim = mat("17604a", 0.4, 0.4)
        obs.append(cyl(0.355, 0.42, (0, MID_Y, 0.21), paint, bevel=0.03))
        for z in (0.09, 0.30, 0.43):
            obs.append(cyl(0.375, 0.05, (0, MID_Y, z), rim, bevel=0.015))
        obs.append(cyl(0.30, 0.03, (0, MID_Y, 0.445), paint, bevel=0.01))
        obs.append(cyl(0.085, 0.04, (-0.11, MID_Y + 0.09, 0.47), mat("30343e", 0.4, 0.6)))
        obs.append(box((0.30, 0.07, 0.03), (0.04, MID_Y - 0.08, 0.465), mat("dfe8ee", 0.5), 0.008, rot=(0, 0, 0.6)))
    else:                # snowy crystal cube of ice
        ice = mat("58d0e6", 0.12, noise=0.12, noise_scale=4)
        obs.append(box((0.82, 0.64, 0.38), (0, MID_Y, 0.20), ice, 0.11))
        obs.append(box((0.56, 0.40, 0.04), (0, MID_Y, 0.40), mat("a4ecf6", 0.1), 0.018))
        white = mat("f4fdff", 0.3)
        obs.append(rod((-0.24, MID_Y - 0.02, 0.428), (-0.05, MID_Y + 0.15, 0.428), 0.022, white))
        obs.append(rod((-0.23, MID_Y - 0.13, 0.428), (-0.16, MID_Y - 0.07, 0.428), 0.02, white))
        obs.append(rod((0.05, MID_Y - 0.12, 0.428), (0.22, MID_Y + 0.02, 0.428), 0.012, mat("2a8fae", 0.3)))
        obs.append(rod((0.22, MID_Y + 0.02, 0.428), (0.17, MID_Y + 0.14, 0.428), 0.012, mat("2a8fae", 0.3)))
    return obs


# What stirs on the second wall (artdefs.h, ART_LIFE_*): 0 is the tile itself,
# 1 to 3 the frames that follow, round and round.
STIR = [0]


def border_b(theme):
    """The same wall, with something of its own now and then."""
    border(theme)
    stir = STIR[0]
    sway = (0.0, 1.0, 0.0, -1.0)[stir]
    if theme == 0:       # red berries and one tall sprig
        for i, (x, y) in enumerate(((-0.30, -0.12), (-0.24, -0.05), (0.10, 0.10), (0.17, 0.05), (0.33, -0.16))):
            lean = sway * (0.055 if i % 2 else 0.04)
            sphere(0.042, (x + lean, y + (0.03 if stir == 2 else 0.0), 0.43), mat("d8402c" if i % 2 else "ef5a3a", 0.35), seg=12)
        for i in range(9):
            rock(0.05, (-0.05 + 0.03 * math.sin(i * 2.4) + sway * 0.0125 * i, -0.18 + 0.03 * math.cos(i * 2.4), 0.42 + i * 0.012),
                 mat("5aa648", 0.85), 0.25, i, (1, 1, 0.8))
    elif theme == 1:     # a valve wheel on the pipe
        y, z = MID_Y - 0.02, 0.62
        cyl(0.035, 0.14, (0, y, 0.58), mat("8992a6", 0.3, 0.8))
        wheel = mat("d8402c", 0.35, 0.2)
        turned = [math.tau * (i + stir) / 16 for i in range(17)]     # four turns bring the next spoke round
        ring = [(0.15 * math.cos(a), y + 0.15 * math.sin(a), z) for a in turned]
        for a, b in zip(ring, ring[1:]):
            rod(a, b, 0.028, wheel)
        for i in range(0, 16, 4):
            rod((0, y, z), ring[i], 0.022, wheel)
        sphere(0.05, (0, y, z), mat("f2bc18", 0.4), seg=14)
        steam = mat("f6f9ff", 0.9, emit=1.3)     # out of the clamp
        for dx, dy, r in ((), ((0.01, 0.10, 0.045), (0.05, 0.14, 0.035)),
                          ((0.02, 0.15, 0.06), (0.08, 0.20, 0.05), (-0.03, 0.22, 0.04)),
                          ((0.05, 0.25, 0.045), (0.12, 0.29, 0.03)))[stir]:
            sphere(r, (0.25 + dx, y + dy, 0.62), steam, seg=14)
    else:                # crystals grow through it
        # a light goes from one to the next
        for i, (x, y, r, h, tilt) in enumerate(((-0.13, 0.02, 0.085, 0.30, -0.35), (0.02, 0.05, 0.11, 0.42, 0.0), (0.16, 0.00, 0.08, 0.28, 0.4),
                                                (0.06, -0.09, 0.06, 0.18, 0.2))):
            ice = mat("8df0ff", 0.12, emit=0.75) if i == stir - 1 else mat("58c4e8", 0.12)
            lathe([(r, 0), (r * 0.9, h * 0.6), (0.001, h)], (x, MID_Y + y, 0.40), ice, 6,
                  rot=(0.25, tilt, 0), smooth=False)
        for i, x in enumerate((-0.36, -0.12, 0.12, 0.40)):
            lathe([(0.001, -0.17 - 0.05 * (i % 2)), (0.034, 0.0)], (x, FRONT_Y - 0.02, 0.36), mat("d8f2ff", 0.15), 12)


def pillar_b(theme):
    rnd = random.Random(210 + theme)
    if theme == 0:       # the stone in two courses, cracked, with a tuft on it
        for x, w in ((-0.245, 0.43), (0.245, 0.43)):
            box((w, 0.70, 0.21), (x, MID_Y, 0.105), mat("85878c", 0.85, noise=0.18, noise_scale=8), 0.05)
        box((0.90, 0.68, 0.22), (0, MID_Y, 0.31), mat("94969b", 0.85, noise=0.18, noise_scale=8), 0.07)
        crack = mat("55575e", 0.9)
        pts = [(-0.30, MID_Y + 0.22), (-0.12, MID_Y + 0.10), (-0.16, MID_Y - 0.03), (0.04, MID_Y - 0.14), (0.02, MID_Y - 0.31)]
        for a, b in zip(pts, pts[1:]):
            rod((*a, 0.418), (*b, 0.418), 0.014, crack)
        for i in range(14):
            rock(rnd.uniform(0.035, 0.065), (rnd.uniform(0.18, 0.42), rnd.uniform(-0.16, 0.10), rnd.uniform(0.38, 0.43)),
                 mat("5c8a3a", 0.95), 0.3, i, (1, 1, 0.6))
        for x, y in ((0.25, 0.02), (0.36, -0.08)):
            for k in range(5):
                a = k * math.tau / 5
                sphere(0.026, (x + 0.034 * math.cos(a), y + 0.034 * math.sin(a), 0.47), mat("f4f0ff", 0.7), seg=10)
            sphere(0.022, (x, y, 0.485), mat("f2c230", 0.7), seg=10)
    elif theme == 1:     # a column with a fan under a grille
        box((0.90, 0.70, 0.40), (0, MID_Y, 0.20), mat("8c95a8", 0.38, 0.65), 0.07)
        cyl(0.27, 0.05, (0, MID_Y, 0.40), mat("aab3c6", 0.32, 0.7), scale=(1.1, 1, 1))
        cyl(0.22, 0.03, (0, MID_Y, 0.425), mat("20242e", 0.6), scale=(1.1, 1, 1))
        for i in range(4):
            box((0.20, 0.085, 0.02), (0.10 * math.cos(i * math.pi / 2 + 0.5), MID_Y + 0.10 * math.sin(i * math.pi / 2 + 0.5), 0.445),
                mat("5f687c", 0.35, 0.6), 0.008, rot=(0.25, 0, i * math.pi / 2 + 0.5))
        sphere(0.05, (0, MID_Y, 0.45), mat("f2bc18", 0.4), seg=14)
        box((0.82, 0.03, 0.22), (0, FRONT_Y + 0.012, 0.19), mat("3a4152", 0.5), 0.006)
        for x in (-0.27, -0.09, 0.09, 0.27):
            box((0.09, 0.02, 0.15), (x, FRONT_Y - 0.004, 0.19), mat("7ff6ff", 0.4, emit=0.5 if x < 0 else 0.15), 0.01)
    else:                # a taller rock with two humps of snow
        rock(0.45, (0.02, MID_Y, 0.14), mat("4a5874", 0.7, noise=0.15), 0.14, 15, (1.08, 0.82, 0.8))
        box((0.9, 0.68, 0.24), (0, MID_Y, 0.12), mat("404c68", 0.75), 0.09)
        rock(0.26, (-0.19, MID_Y + 0.03, 0.40), mat("eef7ff", 0.6), 0.09, 19, (1.0, 0.95, 0.55))
        rock(0.22, (0.22, MID_Y - 0.02, 0.38), mat("e4f1fc", 0.6), 0.09, 29, (1.0, 0.95, 0.50))


def block_b(theme):
    """Another crate, drum and ice block, in the same colours: what may break."""
    if theme == 0:       # boards side by side under two battens
        wood, frame = mat("c28a45", 0.7, noise=0.18, noise_scale=10), mat("8a5626", 0.65, noise=0.15, noise_scale=12)
        for i in range(5):
            box((0.155, 0.64, 0.38), (-0.34 + i * 0.17, MID_Y, 0.19), wood, 0.014)
        for y in (MID_Y - 0.19, MID_Y + 0.19):
            box((0.88, 0.12, 0.06), (0, y, 0.40), frame, 0.015)
            for x in (-0.34, 0.0, 0.34):
                sphere(0.024, (x, y, 0.43), mat("e8d0a0", 0.4, 0.5), seg=10)
        for z in (0.06, 0.32):
            box((0.88, 0.04, 0.08), (0, MID_Y - 0.33, z), frame, 0.01)
    elif theme == 1:     # the drum with a yellow band and three ribs on its lid
        paint, rim = mat("2f9d78", 0.42, 0.2), mat("17604a", 0.4, 0.4)
        cyl(0.355, 0.42, (0, MID_Y, 0.21), paint, bevel=0.03)
        for z in (0.05, 0.43):
            cyl(0.375, 0.05, (0, MID_Y, z), rim, bevel=0.015)
        cyl(0.362, 0.15, (0, MID_Y, 0.23), mat("e8c23a", 0.4, 0.2), bevel=0.01)
        cyl(0.30, 0.03, (0, MID_Y, 0.445), paint, bevel=0.01)
        for a in (0.6, 2.7, 4.8):
            box((0.20, 0.07, 0.03), (0.13 * math.cos(a), MID_Y + 0.13 * math.sin(a), 0.465), rim, 0.01, rot=(0, 0, a))
        cyl(0.06, 0.05, (0, MID_Y, 0.475), mat("30343e", 0.4, 0.6))
    else:                # ice with a bubble trail frozen in
        box((0.82, 0.64, 0.38), (0, MID_Y, 0.20), mat("58d0e6", 0.12, noise=0.12, noise_scale=4), 0.11)
        box((0.56, 0.40, 0.04), (0, MID_Y, 0.40), mat("a4ecf6", 0.1), 0.018)
        for x, y, r in ((-0.15, -0.09, 0.05), (-0.03, 0.0, 0.034), (0.07, -0.06, 0.026), (0.13, 0.08, 0.042), (0.02, 0.12, 0.02)):
            sphere(r, (x, MID_Y + y, 0.425), mat("f4fdff", 0.2), (1, 1, 0.4), seg=14)


def block_c(theme):
    if theme == 0:       # boards that lie, under two upright battens; no iron: it is no stronger
        wood, frame = mat("c28a45", 0.7, noise=0.18, noise_scale=10), mat("8a5626", 0.65, noise=0.15, noise_scale=12)
        for i in range(4):
            box((0.84, 0.155, 0.38), (0, MID_Y - 0.255 + i * 0.17, 0.19), wood, 0.014)
        for x in (-0.25, 0.25):
            box((0.13, 0.68, 0.06), (x, MID_Y, 0.40), frame, 0.015)
            box((0.13, 0.04, 0.37), (x, MID_Y - 0.335, 0.19), frame, 0.01)
            for y in (-0.25, 0.0, 0.25):
                sphere(0.024, (x, MID_Y + y, 0.43), mat("e8d0a0", 0.4, 0.5), seg=10)
    elif theme == 1:     # two small drums and a can, strapped
        paint, rim = mat("2f9d78", 0.42, 0.2), mat("17604a", 0.4, 0.4)
        for x, y, r, h in ((-0.20, MID_Y + 0.05, 0.215, 0.42), (0.21, MID_Y + 0.07, 0.205, 0.36), (0.05, MID_Y - 0.20, 0.17, 0.26)):
            cyl(r, h, (x, y, h / 2), paint, bevel=0.02)
            for z in (0.05, h - 0.02):
                cyl(r + 0.018, 0.045, (x, y, z), rim, bevel=0.012)
            cyl(r * 0.28, 0.03, (x + 0.05, y + 0.03, h + 0.012), mat("30343e", 0.4, 0.6))
            box((r * 0.7, 0.05, 0.02), (x - 0.03, y - 0.06, h + 0.01), mat("dfe8ee", 0.5), 0.006, rot=(0, 0, 0.5))
    else:                # a heap of three cubes frozen together
        ice, top = mat("58d0e6", 0.12, noise=0.12, noise_scale=4), mat("a4ecf6", 0.1)
        for x, y, s, h, a in ((-0.19, MID_Y + 0.08, 0.40, 0.40, 0.12), (0.21, MID_Y + 0.03, 0.38, 0.32, -0.16), (0.0, MID_Y - 0.17, 0.33, 0.24, 0.3)):
            box((s, s * 0.95, h), (x, y, h / 2), ice, 0.06, rot=(0, 0, a))
            box((s * 0.66, s * 0.6, 0.03), (x, y, h + 0.005), top, 0.012, rot=(0, 0, a))
            rod((x - 0.09, y - 0.02, h + 0.03), (x + 0.0, y + 0.07, h + 0.03), 0.014, mat("f4fdff", 0.3))


CHUNK = [["c28a45", "8a5626", "d9a35c"], ["2f9d78", "17604a", "58be8c"], ["58d0e6", "a4ecf6", "f4fdff"]]


def crumble(theme, frame):
    rnd = random.Random(300 + theme)
    spread = [0.01, 0.08, 0.18, 0.28, 0.35, 0.40][frame]
    size = [0.29, 0.26, 0.21, 0.16, 0.11, 0.07][frame]
    height = [0.20, 0.23, 0.30, 0.24, 0.11, 0.03][frame]
    cells = [(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    for n, (i, j) in enumerate(cells):
        jx, jy = rnd.uniform(-0.05, 0.05), rnd.uniform(-0.05, 0.05)
        p = (i * (0.2 + spread * 0.55) + jx, -0.05 + j * (0.17 + spread * 0.45) + jy,
             height * rnd.uniform(0.4, 1.4))
        s = size * rnd.uniform(0.75, 1.2)
        m = mat(CHUNK[theme][n % 3], 0.3 if theme == 2 else 0.6)
        rot = (rnd.uniform(-1.2, 1.2) * (frame + 1) * 0.4, rnd.uniform(-1.2, 1.2) * (frame + 1) * 0.4, rnd.uniform(0, 3))
        if theme == 0:
            box((s * 1.3, s * 0.55, s * 0.45), p, m, 0.012, rot=rot)
        elif theme == 1:
            box((s * 1.1, s * 0.95, s * 0.22), p, m, 0.012, rot=rot)
        else:
            rock(s * 0.7, p, m, 0.3, n)
    if 0 < frame < 5:
        puffs(11 + frame, 7, 0.16 + spread * 0.55, 0.10, [0, 0.10, 0.11, 0.08, 0.05][frame])


def tile_job(theme, col):
    def build():
        # Pillars and crates stand clear: a shadow cast here would end in a hard
        # line where the next tile begins. reduce.py lays them on their floor.
        tile_stage(clear=col in (4, 5, 17, 18, 19))
        if col < 2 or col >= 30:
            floor(theme, col if col < 2 else col - 28)
            return
        if col in (3, 16) or col >= 20:
            floor(theme, 0)
        {3: border, 4: pillar, 5: block_parts,
         16: border_b, 17: pillar_b, 18: block_b, 19: block_c,
         20: lambda t: side(t, -1), 21: lambda t: side(t, 1),
         22: lambda t: side(t, -1, True), 23: lambda t: side(t, 1, True),
         24: lambda t: corner(t, -1, True), 25: lambda t: corner(t, 1, True),
         26: lambda t: corner(t, -1, False), 27: lambda t: corner(t, 1, False),
         28: bottom, 29: lambda t: bottom(t, True)}[col](theme)
    return build


def stir_job(theme, frame):
    def build():
        STIR[0] = frame
        try:
            tile_job(theme, 16)()
        finally:
            STIR[0] = 0
    return build


def keep_in(obs, margin=0.075):
    """Move each piece in until all of it is in the picture: nothing is cut at
    a cell's edge. The camera is one unit wide and looks straight along y."""
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    for ob in obs:
        at = [world_to_camera_view(scene, scene.camera, ob.matrix_world @ Vector(c)) for c in ob.bound_box]
        move = []
        for axis in (0, 1):
            low, high = min(v[axis] for v in at), max(v[axis] for v in at)
            move.append(max(0.0, margin - low) - max(0.0, high - (1.0 - margin)))
        ob.location.x += move[0]
        ob.location.y += move[1]


def crumble_job(theme, frame):
    def build():
        stage(1.0, math.cos(TILE_TILT), (0, 0, 0), TILE_TILT, PPT,
              int(round(PPT * math.cos(TILE_TILT))), ambient=0.62)
        crumble(theme, frame)
        keep_in([o for o in bpy.context.scene.objects if o.type == "MESH"])
    return build


# ---------------------------------------------------------------- bombs, power-ups, icons

def obj_stage(w=1.0, look_z=0.34, res=None, ambient=0.6):
    stage(w, w, (0, 0, look_z), ACTOR_TILT, res or PPT, res or PPT, ambient=ambient)


def make_bomb(frame, loc=(0, 0, 0), scale=1.0, spark=True):
    """A squat riveted 'word bomb': band, brass cap, curled fuse with a spark."""
    root = empty(loc)
    # frames 0..5 pulse, 6 and 7 are the red hot flashes before the blast
    pulse = [1.0, 1.05, 1.10, 1.12, 1.06, 0.97, 1.13, 1.20][frame]
    root.scale = (scale, scale, scale)
    g = empty((0, 0, 0), root)
    g.scale = (pulse, pulse, 2.0 - pulse)
    shell = mat(["2b3350", "2e3452", "333558", "3a3458", "333558", "2e3452", "b8262e", "ff6a30"][frame],
                0.22, 0.35, emit=[0, 0, 0, 0, 0, 0, 0.25, 0.6][frame])
    sphere(0.34, (0, 0, 0.34), shell, (1, 1, 0.94), g)
    cyl(0.343, 0.07, (0, 0, 0.30), mat("8f9ab8", 0.3, 0.8), g, bevel=0.02)
    for k in range(8):
        a = k * math.pi / 4 + 0.39
        sphere(0.024, (0.343 * math.cos(a), 0.343 * math.sin(a), 0.30), mat("e8ecf8", 0.3, 0.8), parent=g, seg=10)
    cyl(0.115, 0.11, (0.04, 0, 0.68), mat("d8a030", 0.3, 0.9), g)
    pts = [(0.04, 0, 0.72), (0.06, -0.01, 0.82), (0.12, -0.02, 0.85), (0.17, -0.03, 0.82)]
    for a, b in zip(pts, pts[1:]):
        rod(a, b, 0.028, mat("d9c7a0", 0.8), g)
    tip = Vector(pts[-1])
    if not spark:
        return
    rnd = random.Random(frame)
    hot = mat("fff2a0", 0.5, emit=4.0)
    mid = mat("ff8a10", 0.5, emit=2.5)
    r = [0.09, 0.12, 0.14, 0.11, 0.13, 0.11, 0.15, 0.16][frame]
    sphere(r * 0.45, tip, hot, parent=g, seg=12)
    for k in range(7):
        a = k * 2 * math.pi / 7 + frame * 0.45
        d = Vector((math.cos(a), -0.3, math.sin(a)))
        rod(tip, tip + d * r * rnd.uniform(0.8, 1.15), 0.016, mid if k % 2 else hot, g)


def bomb_job(frame):
    def build():
        obj_stage(1.0, 0.40)
        make_bomb(frame)
    return build


def symbol_flame(root, s=1.0):
    prof = [(0.001, -0.20), (0.13, -0.17), (0.20, -0.05), (0.17, 0.07), (0.09, 0.17), (0.001, 0.32)]
    lathe([(r * s, z * s) for r, z in prof], (0, -0.02, 0), mat("ff4a12", 0.4, emit=1.0), 28, root, scale=(1, 0.55, 1))
    lathe([(r * 0.62 * s, z * 0.62 * s) for r, z in prof], (0.01, -0.13, -0.055 * s),
          mat("ffd21c", 0.4, emit=1.2), 28, root, scale=(1, 0.55, 1))


def prism(pts, y0, y1, m, parent=None, bevel=0.0):
    """A flat shape in the x/z plane, extruded from y0 (near) to y1."""
    n = len(pts)
    v = [(x, y0, z) for x, z in pts] + [(x, y1, z) for x, z in pts]
    f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    f += [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)]
    ob = mesh_obj("prism", v, f, m, parent)
    if bevel:
        mod = ob.modifiers.new("b", "BEVEL")
        mod.width = bevel
        mod.segments = 2
    return ob


BADGE = ["b8321e", "24408e", "1d7a44", "0c7f99", "6c2ea6", "c23b7c"]


def power_symbol(sym, kind, frame):
    """The emblem of a badge, facing -y; it moves through six frames."""
    beat = math.sin(2 * math.pi * frame / 6.0)
    white = mat("ffffff", 0.4, emit=0.9)
    if kind == 0:         # a flame that licks
        root = empty((0, 0, 0), sym)
        root.scale = (1.0 - 0.07 * beat, 1.0, 1.0 + 0.10 * beat)
        root.rotation_euler = (0, 0.10 * math.sin(4 * math.pi * frame / 6.0), 0)
        # two tongues and a yellow heart: a flame, not a drop
        outer = [(0.03, 0.30), (0.07, 0.15), (0.14, 0.10), (0.15, 0.19), (0.23, 0.04), (0.21, -0.13),
                 (0.10, -0.25), (-0.09, -0.25), (-0.21, -0.14), (-0.23, 0.02), (-0.17, 0.19),
                 (-0.11, 0.07), (-0.07, 0.17)]
        inner = [(0.04, 0.09), (0.07, -0.01), (0.12, -0.06), (0.11, -0.16), (0.05, -0.23),
                 (-0.06, -0.23), (-0.12, -0.15), (-0.10, -0.03), (-0.05, -0.08)]
        prism(outer, -0.07, 0.04, mat("ff5a14", 0.4, emit=1.0), root, 0.02)
        prism(inner, -0.11, -0.06, mat("ffd21c", 0.4, emit=1.2), root, 0.012)
    elif kind == 1:       # a bomb and a plus
        sphere(0.185, (-0.05, 0, -0.05), mat("12162a", 0.18, 0.4), parent=sym)
        sphere(0.045, (-0.11, -0.17, 0.02), white, parent=sym, seg=10)
        cyl(0.065, 0.07, (0.04, 0, 0.13), mat("d8a030", 0.3, 0.9), sym, rot=(0, 0.6, 0))
        tip = (0.12, -0.05, 0.22)
        rod((0.06, 0, 0.16), tip, 0.022, mat("d9c7a0", 0.8), sym)
        r = [0.085, 0.055, 0.10, 0.065, 0.095, 0.05][frame]
        for k in range(6):
            a = k * math.pi / 3 + frame * 0.5
            rod(tip, (tip[0] + r * math.cos(a), -0.09, tip[2] + r * math.sin(a)), 0.014,
                mat("fff2a0" if k % 2 else "ff9a10", 0.5, emit=2.5), sym)
        g = 1.0 + 0.16 * max(0.0, beat)
        box((0.21 * g, 0.07, 0.07), (0.15, -0.17, -0.13), white, 0.012, sym)
        box((0.07, 0.07, 0.21 * g), (0.15, -0.17, -0.13), white, 0.012, sym)
    elif kind == 2:       # a bolt with speed lines
        k = 1.0 + 0.07 * beat
        bolt = [(0.09, 0.28), (-0.15, -0.02), (0.00, -0.02), (-0.08, -0.28), (0.20, 0.06), (0.04, 0.06), (0.17, 0.28)]
        prism([(x * k + 0.03, z * k) for x, z in bolt], -0.08, 0.04, mat("ffe63a", 0.35, emit=0.9), sym, 0.012)
        for j, z in enumerate((0.12, -0.06)):
            x = -0.24 - 0.035 * ((frame + 3 * j) % 6) / 5.0
            box((0.14, 0.04, 0.038), (x, -0.06, z), white, 0.012, sym)
    elif kind == 3:       # a crest shield
        outer = [(-0.23, 0.22), (-0.08, 0.215), (0.0, 0.26), (0.08, 0.215), (0.23, 0.22), (0.215, 0.0),
                 (0.13, -0.17), (0.0, -0.27), (-0.13, -0.17), (-0.215, 0.0)]
        root = empty((0, 0, 0), sym)
        root.rotation_euler = (0, 0, 0.28 * beat)
        prism(outer, -0.05, 0.05, mat("e9eef8", 0.22, 0.75), root, 0.025)
        prism([(x * 0.74, z * 0.74) for x, z in outer], -0.095, -0.04, mat("2e6fe0", 0.3), root, 0.02)
        prism([(-0.035, 0.12), (0.035, 0.12), (0.035, 0.035), (0.12, 0.035), (0.12, -0.035), (0.035, -0.035),
               (0.035, -0.13), (-0.035, -0.13), (-0.035, -0.035), (-0.12, -0.035), (-0.12, 0.035),
               (-0.035, 0.035)], -0.13, -0.08, mat("ffe27a", 0.3, emit=0.6), root, 0.008)
    elif kind == 5:       # kick: a boot that swings, and what it leaves behind
        root = empty((0, 0, 0), sym)
        root.rotation_euler = (0, -0.16 * beat, 0)
        boot = [(-0.13, 0.27), (0.06, 0.27), (0.07, 0.04), (0.20, 0.00), (0.27, -0.08), (0.27, -0.16),
                (-0.14, -0.16)]
        prism(boot, -0.09, 0.05, mat("ffd21c", 0.35, emit=0.7), root, 0.02)
        prism([(-0.15, -0.16), (0.28, -0.16), (0.28, -0.23), (-0.15, -0.23)], -0.12, 0.05, white, root, 0.01)
        box((0.24, 0.06, 0.075), (-0.035, -0.10, 0.235), white, 0.015, root)
        for j, z in enumerate((0.10, 0.0, -0.10)):
            x = -0.25 - 0.035 * ((frame + 2 * j) % 6) / 5.0
            box((0.10, 0.04, 0.035), (x, -0.06, z), white, 0.012, sym)
    else:                 # pierce: an arrow punching through a crate
        jolt = [0.0, 0.01, 0.035, 0.05, 0.02, 0.0][frame]
        wood, dk = mat("d69a50", 0.6), mat("7d4c22", 0.7)
        for s, shape in ((1, [(-0.11, 0.035), (-0.03, 0.075), (0.02, 0.045), (0.07, 0.085), (0.11, 0.06),
                              (0.11, 0.24), (-0.11, 0.24)]),
                         (-1, [(-0.11, -0.24), (0.11, -0.24), (0.11, -0.05), (0.05, -0.085), (0.0, -0.045),
                               (-0.06, -0.08), (-0.11, -0.04)])):
            prism([(x, z + s * jolt) for x, z in shape], -0.04, 0.05, wood, sym, 0.015)
            box((0.24, 0.05, 0.045), (0, -0.055, s * (0.20 + jolt)), dk, 0.008, sym)
        push = [-0.05, -0.02, 0.03, 0.055, 0.02, -0.02][frame]
        steel = mat("f4f8ff", 0.25, 0.3, emit=0.35)
        box((0.40, 0.07, 0.07), (-0.07 + push, -0.11, 0), steel, 0.01, sym)
        prism([(0.10 + push, 0.14), (0.30 + push, 0.0), (0.10 + push, -0.14), (0.14 + push, 0.0)],
              -0.16, -0.07, mat("ffe63a", 0.3, emit=0.7), sym, 0.012)
        for s in (-1, 1):
            prism([(-0.27 + push, 0.0), (-0.33 + push, s * 0.10), (-0.24 + push, s * 0.10),
                   (-0.17 + push, 0.0)], -0.14, -0.08, mat("ff6a50", 0.4, emit=0.4), sym, 0.006)


def power_job(kind, frame):
    def build():
        obj_stage(1.0, 0.36)
        root = empty((0, 0, 0.05))
        rim = mat("ffe27a" if frame in (3, 4) else "f0b93a", 0.25, 0.7)
        # a tilted badge, so it reads as "take me" and never as a wall
        badge = empty((0, 0.02, 0.36), root)
        badge.rotation_euler = (ACTOR_TILT, 0, 0)
        box((0.80, 0.80, 0.12), (0, 0, -0.07), rim, 0.16, badge)
        box((0.66, 0.66, 0.12), (0, 0, -0.035), mat(BADGE[kind], 0.4), 0.13, badge)
        sym = empty((0, 0, 0.10), badge)
        sym.rotation_euler = (-math.pi / 2, 0, 0)
        power_symbol(sym, kind, frame)
    return build


SHIELD_FRAMES = 11


def bubble_mat(strength):
    """Glass seen only where the surface turns away: a rim, not a fill."""
    key = ("bubble", strength)
    if key in _mats:
        return _mats[key]
    m = bpy.data.materials.new("bubble")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.remove(nt.nodes["Principled BSDF"])
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.5
    pw = nt.nodes.new("ShaderNodeMath")
    pw.operation = "POWER"
    pw.inputs[1].default_value = 3.0
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY_ADD"
    mul.inputs[1].default_value = strength
    mul.inputs[2].default_value = 0.07 * strength
    mix = nt.nodes.new("ShaderNodeMixShader")
    clear = nt.nodes.new("ShaderNodeBsdfTransparent")
    glow = nt.nodes.new("ShaderNodeEmission")
    glow.inputs["Color"].default_value = srgb(hexc("7fe8ff")) + (1.0,)
    out = nt.nodes["Material Output"]
    nt.links.new(lw.outputs["Facing"], pw.inputs[0])
    nt.links.new(pw.outputs[0], mul.inputs[0])
    nt.links.new(mul.outputs[0], mix.inputs["Fac"])
    nt.links.new(clear.outputs[0], mix.inputs[1])
    nt.links.new(glow.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs["Surface"])
    _mats[key] = m
    return m


def shield_job(frame):
    """The bubble, seen straight on, filling a player cell: six frames of loop
    with a glint going round, then five of it breaking."""
    def build():
        stage(1.0, 1.5, (0, 0, 0), math.radians(90), PPT, PPT * 3 // 2, ambient=0.6)
        cz = -0.09                      # the bubble's middle in the cell
        rx, rz = 0.45, 0.60

        def on(a, k=1.0, y=-0.30):
            return Vector((rx * k * math.cos(a), y, cz + rz * k * math.sin(a)))

        def arc(a0, a1, k, r, m, n=10):
            for i in range(n):
                t = (i + 0.5) / n
                thick = r * (0.35 + 0.65 * math.sin(math.pi * t))
                rod(on(a0 + (a1 - a0) * i / n, k), on(a0 + (a1 - a0) * (i + 1) / n, k), thick, m)

        def twinkle(p, r, m):
            for dx, dz in ((1, 0), (0, 1)):
                rod(p - Vector((dx * r, 0, dz * r)), p + Vector((dx * r, 0, dz * r)), r * 0.16, m)
            sphere(r * 0.3, p, m, seg=8)

        white = mat("ffffff", 0.4, emit=2.0)
        cyan = mat("a8f4ff", 0.4, emit=1.3)

        def rim(k):
            """A solid edge: glass alone was lost on the ice."""
            for i in range(72):
                rod(on(i * math.tau / 72, k), on((i + 1.2) * math.tau / 72, k), 0.021, mat("48c4f6", 0.4, emit=1.0))

        if frame < 6:
            breathe = 1.0 + 0.015 * math.sin(2 * math.pi * frame / 6.0)
            rim(0.95 * breathe)
            sphere(1.0, (0, 0, cz), bubble_mat(1.0), (rx * breathe, 0.3, rz * breathe), seg=64)
            a = math.radians(135) - frame * 2 * math.pi / 6
            arc(a - 0.45, a + 0.45, 0.91 * breathe, 0.024, white)
            arc(a + math.pi - 0.2, a + math.pi + 0.2, 0.91 * breathe, 0.014, cyan, 6)
            for j, (b, k) in enumerate(((0.5, 0.96), (2.6, 0.98), (4.3, 0.97))):
                r = [0.0, 0.03, 0.055, 0.035, 0.0, 0.0][(frame + 2 * j) % 6]
                if r:
                    twinkle(on(b, k, -0.32), r, white)
            return
        k = frame - 6
        rnd = random.Random(91)
        if k == 0:
            sphere(1.0, (0, 0, cz), bubble_mat(1.3), (rx * 0.99, 0.3, rz * 1.02), seg=64)
            rim(0.95)
            hit = Vector((-0.17, -0.34, cz + 0.23))
            for a in (0.3, 1.5, 2.6, 3.7, 4.6, 5.5):
                p = hit
                end = on(a, 0.95, -0.33)
                for i in range(1, 4):
                    q = hit.lerp(end, i / 3.0) + Vector((rnd.uniform(-0.05, 0.05), 0, rnd.uniform(-0.05, 0.05)))
                    if i == 3:
                        q = end
                    rod(p, q, 0.018 - 0.004 * i, white)
                    p = q
            twinkle(hit + Vector((0, -0.03, 0)), 0.13, white)
            return
        grow = [1.0, 1.06, 1.12, 1.17, 1.20][k]
        span = [0.0, 0.62, 0.45, 0.27, 0.12][k]
        for i in range(9):
            a = i * 2 * math.pi / 9 + 0.25 + rnd.uniform(-0.15, 0.15)
            gg = min(grow, 1.0 / max(abs(math.cos(a)) * rx / 0.42, 0.001))
            zz = -0.05 * (k - 1) * (k - 1) * 0.35
            c = on(a, gg * rnd.uniform(0.93, 1.02)) + Vector((0, 0, zz))
            reach = 0.455 - span * 0.28             # reduce.py crops past these
            c.x, c.z = max(-reach, min(reach, c.x)), max(-0.60, min(0.50, c.z))
            if k < 4:           # a curved piece of the shell, tumbling
                tang = Vector((-rx * math.sin(a), 0, rz * math.cos(a))).normalized()
                out = Vector((math.cos(a), 0, math.sin(a)))
                turn = (k - 1) * rnd.uniform(-0.6, 0.6)
                t2 = tang * math.cos(turn) + out * math.sin(turn)
                p0, p1 = c - t2 * span * 0.24, c + t2 * span * 0.24
                p2 = c - out * span * 0.20 * (1 if i % 2 else 0.6)
                mesh_obj("shard", [p0, c + out * span * 0.05, p1, p2], [(0, 1, 2, 3)], mat("8feaff", 0.4, emit=0.8))
                rod(p0, c + out * span * 0.05, 0.010, white)
                rod(c + out * span * 0.05, p1, 0.010, white)
            if k >= 2 and (i + k) % 2 == 0 or k == 4:
                twinkle(c + Vector((0, -0.05, 0)), [0, 0, 0.05, 0.055, 0.04][k], white)
    return build


def portrait_job(c):
    def build():
        look_z = [0.86, 0.80, 0.74, 0.84][c]
        width = [1.14, 1.12, 1.18, 1.20][c]
        # room to spare all round: reduce.py crops to the head and its flame
        stage(width * 1.6, width * 1.6, (0, 0, look_z + 0.12), math.radians(68),
              PPT * 3 // 2, PPT * 3 // 2, ambient=0.65)
        root = empty((0, 0, 0.38))
        make_head(c, "open", root)
    return build


def icon_job(i):
    def build():            # ready: a tick
        obj_stage(1.0, 0.40)
        g = empty((0, 0, 0.40))
        g.rotation_euler = (ACTOR_TILT, 0, 0)
        cyl(0.43, 0.12, (0, 0, -0.08), mat("20a048", 0.4), g, bevel=0.05)
        w = mat("ffffff", 0.4, emit=0.8)
        rod((-0.23, 0.01, 0.04), (-0.06, -0.17, 0.04), 0.07, w, g)
        rod((-0.06, -0.17, 0.04), (0.25, 0.17, 0.04), 0.07, w, g)
        for p in ((-0.23, 0.01), (-0.06, -0.17), (0.25, 0.17)):
            sphere(0.07, (p[0], p[1], 0.04), w, parent=g)
    return build


# ---------------------------------------------------------------- title

# Lato Black, as in the menus (tools/art/sources/lato, OFL.txt)
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sources", "lato", "Lato-Black.ttf")


def letter(ch, x, z, y, size, tall, face_mat, edge_mat):
    """One letter with its left side at x, standing on z; returns its width.
    The edge is the same outline with a round bevel: growing the outline itself
    crosses it over in an S, and the fill then has holes. In the notch of a B
    the bevel meets itself, so the edge gets one new skin round all of it."""
    out = []
    for m, extr, bevel, dy in ((face_mat, 0.10, 0.016, 0.0), (edge_mat, 0.06, 0.066, 0.12)):
        cu = bpy.data.curves.new("t", "FONT")
        cu.body = ch
        cu.font = bpy.data.fonts.load(FONT, check_existing=True)
        cu.size = size
        cu.resolution_u = 16
        cu.extrude = extr
        cu.bevel_depth = bevel
        cu.bevel_resolution = 4
        cu.materials.append(m)
        ob = link(bpy.data.objects.new("t", cu))
        ob.rotation_euler = (math.pi / 2, 0, 0)
        ob.scale = (1, tall, 1)
        ob.location = (x, y + dy, z)
        bpy.context.view_layer.update()
        out.append(ob)
    # by the edge, so that every gap between two letters is the same
    left, right = (f(v[0] for v in out[1].bound_box) for f in (min, max))
    ob = out[1]
    skin = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    out[1] = link(bpy.data.objects.new("edge", skin))
    out[1].matrix_world = ob.matrix_world.copy()
    bpy.data.objects.remove(ob)
    m = out[1].modifiers.new("skin", "REMESH")
    m.mode, m.voxel_size, m.use_smooth_shade = "VOXEL", 0.010, True
    bpy.context.view_layer.update()
    for ob in out:
        ob.location.x -= left
    return right - left


def appicon():
    """Pip, arms wide, behind a lit bomb: the face of the application."""
    stage(1.98, 1.98, (0, 0, 0.76), math.radians(72), 1024, 1024, ambient=0.7)
    make_bot(0, 0.12, 0, "open", "out", loc=(-0.06, 0.1, 0.02))
    make_bomb(2, (0.30, -0.45, 0.02), 0.78, spark=False)
    # the warm flame on the bomb's fuse too, drawn by resources.py
    bpy.context.view_layer.update()
    pulse = 1.10
    tip = (0.30 + 0.22 * 0.78 * pulse, -0.48, 0.02 + 0.83 * 0.78 * (2.0 - pulse))
    SPARKS.append((empty((0, 0, 0)), tip, 0.13))


def small_icon(size):
    """The Finder's 32 and 16 pixel icons, seen straight on and laid out as the
    black and white ones are (icon_art.py): Pip's head beside a lit bomb, or
    alone. resources.py cuts them out with the same outline. In pixels from the
    top left; what burns is put on at the final size."""
    n = float(size)
    stage(1.0, 1.0, (0, 0, 0), math.radians(90), 1024, 1024, ambient=0.75)

    def at(x, y, depth=0.0):
        return (x / n - 0.5, depth, 0.5 - y / n)

    shell, ball = mat(SHELL[0], 0.34), mat("ff7010", 0.5, emit=0.75)
    cx, cy, rx, ry, bx, by, br = (10.5, 15.4, 10.6, 9.6, 12.0, 3.2, 3.4) if size == 32 else (6.8, 9.8, 7.0, 6.2, 5.4, 1.9, 2.1)
    if size == 32:              # his shoulders, and the lamp on his chest
        box((13.0 / n, 0.2, 9.0 / n), at(11.0, 28.5, 0.05), shell, 0.06)
        sphere(2.0 / n, at(12.2, 28.2, -0.08), ball)
    rod(at(cx + 0.5, cy - ry + 1, 0), at(bx, by, 0), 0.8 / n, mat("9aa3b5", 0.3, 0.8))
    sphere(br / n, at(bx, by, 0), ball)
    skull = empty(at(cx, cy))
    sphere(1.0, (0, 0, 0), shell, (rx / n, 0.22, ry / n), skull)
    look = empty((0, 0, 0), skull)
    k = rx / n / 0.36
    look.scale = (k, 1.0, k)
    BOLD[0] = True
    face(look, 0, "open", -0.21, -0.035, 0.150, 0)
    BOLD[0] = False
    if size == 16:
        rod(at(10.6, 5.2, -0.1), at(12.6, 2.6, -0.1), 0.9 / n, mat("b06c22", 0.8))
        return
    dark = mat("2b3350", 0.22, 0.35)
    sphere(8.0 / n, at(23.0, 24.6, -0.30), dark)
    cyl(2.9 / n, 3.4 / n, at(24.4, 17.4, -0.30), mat("d8a030", 0.3, 0.9))
    rod(at(24.6, 15.4, -0.30), at(27.2, 11.2, -0.30), 1.1 / n, mat("b06c22", 0.8))


def tile_field(cols, rows, hole, seed, y0=0.0):
    """The game's own garden, behind the title: bright grass, mossy stones and
    braced crates."""
    rnd = random.Random(seed)
    grass = [mat("5f9e45", 0.95, noise=0.16, noise_scale=7), mat("528c3c", 0.95, noise=0.16, noise_scale=7)]
    blade = mat("74b552", 0.9)
    edge = y0 + rows - 0.5
    mesh_obj("ground", [(-cols / 2 - 1, y0 - 0.5, -0.11), (cols / 2 + 1, y0 - 0.5, -0.11),
                        (cols / 2 + 1, edge, -0.11), (-cols / 2 - 1, edge, -0.11)],
             [(0, 1, 2, 3)], mat("3c6e30", 0.95))
    for i in range(-cols // 2, cols // 2 + 1):
        for j in range(rows):
            box((1.0, 1.0, 0.1), (i, y0 + j, -0.05), grass[(i + j) % 2])       # no gaps: they were black lines
            for _ in range(5):
                x, y = i + rnd.uniform(-0.4, 0.4), y0 + j + rnd.uniform(-0.4, 0.4)
                for k in (-1, 0, 1):
                    rod((x, y, 0), (x + k * 0.028, y + 0.02, 0.06), 0.008, blade)
            if hole(i, j):
                continue
            if i % 2 == 0 and j % 2 == 0:
                thing = pillar
            elif rnd.random() < 0.34:
                thing = block_parts
            else:
                continue
            before = set(bpy.data.objects)
            thing(0)
            for ob in set(bpy.data.objects) - before:       # built about one cell
                ob.location += Vector((i, y0 + j - MID_Y, 0.0))


Y_LOGO = 2.3
LOGO_X, LOGO_GAP = -4.24, 0.025


# two bots each side; the middle of the lower half stays empty, because the menu
# is drawn there (ART_TITLE_FREE_* in artdefs.h): colour, x, y, turn, pose
CAST = ((1, -4.25, -0.10, 0.42, dict(step=1)),
        (0, -2.85, -0.95, 0.24, dict(arms="up", mood="happy")),
        (2, 2.85, -0.95, -0.24, dict(step=2)),
        (3, 4.20, -0.10, -0.42, dict(mood="happy", arms="out", lift=0.12)))


def title(change=None, who=None):
    """The title, or again with one change to the pose of all four, of which only
    the part round robot `who` is rendered: reduce.py cuts its cell from there."""
    tilt = math.radians(62)
    look = (0, 0.6, 1.55)
    stage(10.0, 6.5, look, tilt, 1280 if PPT < 150 else 1920, 832 if PPT < 150 else 1248,
          transparent=True, ambient=0.72)        # reduce.py paints the sky
    bpy.context.scene.cycles.samples = max(SAMPLES, 32)
    tile_field(16, 11, lambda i, j: j < 5 or (abs(i) < 4 and j < 7), 4, y0=-3.4)
    for c, x, y, rz, pose in CAST:
        r = make_bot(c, rz, loc=(x, y, 0.0), **dict(pose, **(change or {})))
        r.scale = (1.4, 1.4, 1.4)
    logo()
    if who is None:
        return
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    c, x, y = CAST[who][:3]
    mid = world_to_camera_view(scene, scene.camera, Vector((x, y, 1.0)))
    rd = scene.render
    rd.use_border = True
    rd.border_min_x, rd.border_max_x = max(0.0, mid.x - 0.13), min(1.0, mid.x + 0.13)
    rd.border_min_y, rd.border_max_y = max(0.0, mid.y - 0.21), min(1.0, mid.y + 0.21)


# what the title's robots do while nobody plays
TITLE_LIFE = (("blink", dict(mood="blink")),
              ("breath0", dict(squash=0.985, headoff=(0, 0, -0.010), lag=(0.0, 0.0, 0.012))),
              ("breath1", dict(squash=0.965, headoff=(0, 0, -0.022), lag=(0.0, 0.0, 0.026))))


def rope(pts, r, m):
    """A smooth cord through the points."""
    cu = bpy.data.curves.new("rope", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = r
    cu.bevel_resolution = 6
    cu.resolution_u = 32
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    cu.materials.append(m)
    return link(bpy.data.objects.new("rope", cu))


def logo():
    """FUSEBOTS on one line, a lit fuse running out of the S to a bomb."""
    Y, z = Y_LOGO, 2.90
    face_a = mat("ffbc00", 0.3)
    face_b = mat("ffffff", 0.3)
    for m, lift in ((face_a, 0.34), (face_b, 0.30)):  # lit from within a little:
        b = m.node_tree.nodes["Principled BSDF"]      # the brightest thing on screen
        b.inputs["Emission Color"].default_value = b.inputs["Base Color"].default_value
        b.inputs["Emission Strength"].default_value = lift
    edge, x = mat("8c1d12", 0.5), LOGO_X
    for i, ch in enumerate("FUSEBOTS"):
        x += letter(ch, x, z - 0.72, Y, 1.80, 1.15, face_a if i < 4 else face_b, edge) + LOGO_GAP
    # the bomb, and the fuse that leads to it: it ends at the tip of the bomb's
    # own fuse, so the spark there is the one burning both
    bx, bz, size = 4.02, 1.98, 1.55
    make_bomb(1, (bx, Y - 0.15, bz), size, spark=False)
    tip = (bx + 0.22 * size, Y - 0.2, bz + 0.85 * size)
    cord = mat("e2c58a", 0.8)
    rope([(2.55, Y + 0.05, z + 0.50), (3.05, Y - 0.05, z + 1.02), (3.55, Y - 0.1, z + 0.72),
          (3.95, Y - 0.12, z + 0.98), (4.45, Y - 0.15, z + 0.90), tip], 0.052, cord)
    # the same flame as the robots', drawn by reduce.py
    SPARKS.append((empty((0, 0, 0)), (tip[0], tip[1] - 0.1, tip[2]), 0.30))


# ----------------------------------------------------------------

def main():
    os.makedirs(OUT, exist_ok=True)
    for t in range(3):
        for col in (0, 1, 3, 4, 5, *range(16, 32)):
            job("tile_%d_%d" % (t, col), tile_job(t, col))
        for f in range(6):
            job("crumble_%d_%d" % (t, f), crumble_job(t, f))
        for f in (1, 2, 3):
            job("stir_%d_%d" % (t, f), stir_job(t, f))
    for c in range(4):
        for p in range(50):
            job("actor_%d_%02d" % (c, p), actor(c, p))
        for col in range(6):
            job("mood_%d_%d" % (c, col), mood(c, col))
    for c in range(4):            # the lobby and score screens: the same poses, twice as fine
        for col in range(len(PODIUM)):
            job("big_%d_%02d" % (c, col), finer(podium(c, col)))
    for f in range(8):
        job("bomb_%d" % f, bomb_job(f))
    for k in range(6):
        for f in range(6):
            job("power_%d_%d" % (k, f), power_job(k, f))
    for f in range(SHIELD_FRAMES):
        job("shield_%d" % f, shield_job(f))
    for c in range(4):
        job("icon_%d" % c, portrait_job(c))
    job("icon_6", icon_job(6))       # the trophy and the computer player: effects.py
    job("appicon", appicon)
    for size in (32, 16):
        job("small_%d" % size, lambda size=size: small_icon(size))
    for name, change in TITLE_LIFE:
        for who in range(4):
            job("life_%s_%d" % (name, who), lambda change=change, who=who: title(change, who))
    job("title", title)


if __name__ == "__main__":
    main()
