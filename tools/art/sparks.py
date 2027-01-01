"""The flame on a fuse, put on at each tier's own size.

scene.py models only the cord and writes down, next to each render, where the
tip lands: [x, y, r] as fractions of the image (r of its width). On the modern
tier it is one of the sparks modelled in effects.py, another for every seed, so
that it flickers instead of turning. At 32 pixels a tile it is seven pixels
across and is set pixel by pixel."""
import json
import math
import os
import random

from PIL import Image

from common import RENDERS, load_render, resize

WHITE, YELLOW, ORANGE = (255, 255, 248), (255, 214, 48), (255, 118, 8)
REACH = 1.45                # nothing is drawn further than this many radii out


def load(name):
    path = os.path.join(RENDERS, name + ".json")
    if not os.path.exists(path):
        return []
    with open(path) as f:
        return json.load(f)


def _loose(rng):
    return [(rng.uniform(-2.7, -0.45), rng.uniform(1.15, REACH)) for _ in range(rng.randint(1, 2))]


def soft(img, x, y, r, seed):
    """The modern tier: one of effects.py's sparks over a soft halo."""
    rng = random.Random(seed)
    side = int(math.ceil(r * 2.4)) * 2 + 2
    left, top = int(round(x)) - side // 2, int(round(y)) - side // 2
    ox, oy = x - left, y - top
    halo = Image.new("L", (side, side), 0)
    px = halo.load()
    for j in range(side):
        for i in range(side):
            d = math.hypot(i + 0.5 - ox, j + 0.5 - oy) / (1.15 * r)
            px[i, j] = int(105 * math.exp(-d * d)) if d < 2.0 else 0
    under = Image.new("RGBA", (side, side), (255, 140, 24, 0))
    under.putalpha(halo)
    size = max(4, int(round(3 * r)))            # the render is three radii wide
    flame = resize(load_render("spark_%d" % (rng.randrange(8))), (size, size))
    if rng.random() < 0.5:
        flame = flame.transpose(Image.FLIP_LEFT_RIGHT)
    under.alpha_composite(flame, (max(0, int(round(ox - size / 2.0))), max(0, int(round(oy - size / 2.0)))))
    img.alpha_composite(under, (max(0, left), max(0, top)), (max(0, -left), max(0, -top)))
    return img


def pixel(img, x, y, seed, n=1):
    """Colour classic: a 3x3 white core (5x5 on the big robots) and single
    pixel rays, hard edged."""
    rng = random.Random(seed)
    cx, cy = int(x), int(y)

    def dot(i, j, colour):                  # never on the cell's side or top edge
        if 1 <= i < img.width - 1 and 1 <= j < img.height:
            img.putpixel((i, j), colour + (255,))

    ways = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]
    for k in rng.sample(range(8), rng.randint(5, 6)):
        dx, dy = ways[k]
        diagonal = dx != 0 and dy != 0
        length = rng.randint(2 if not diagonal else 1, 2 if diagonal or dy > 0 else 3) * n
        start = n if diagonal else n + 1
        for s in range(length):
            dot(cx + dx * (start + s), cy + dy * (start + s), YELLOW if s < n else ORANGE)
    for j in range(-n, n + 1):
        for i in range(-n, n + 1):
            if n == 1 or abs(i) + abs(j) < 2 * n:
                dot(cx + i, cy + j, WHITE)
    for a, _ in _loose(rng)[:1]:
        dot(cx + int(round(4.6 * n * math.cos(a))), cy + int(round(4.6 * n * math.sin(a))), YELLOW)
    return img
