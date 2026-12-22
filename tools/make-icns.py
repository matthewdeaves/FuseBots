#!/usr/bin/env python3
"""make-icns.py -- draw the BomberTalk icon and write resources/osx/BomberTalk.icns.

Writes the classic RLE members Mac OS X 10.3 reads (16, 32, 48, 128 px) and PNG
members for newer systems (256, 512). Needs Pillow; run from the repo root.
"""
import io
import struct
from PIL import Image, ImageDraw

N = 1024


def draw():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    edge = (14, 14, 24, 255)
    d.ellipse([96, 208, 848, 960], fill=edge)                     # bomb
    d.ellipse([132, 244, 812, 924], fill=(46, 50, 76, 255))
    d.ellipse([230, 330, 470, 540], fill=(120, 132, 180, 255))    # shine
    d.ellipse([262, 362, 390, 468], fill=(196, 206, 240, 255))
    cap = [(590, 250), (690, 130), (880, 320), (760, 420)]
    d.polygon(cap, fill=(150, 156, 176, 255))
    d.line(cap + cap[:1], fill=edge, width=32, joint="curve")
    d.line([(760, 200), (820, 110), (900, 120)], fill=(176, 130, 80, 255),
           width=40, joint="curve")
    for r, col in ((120, (255, 120, 24, 255)), (72, (255, 224, 90, 255))):
        pts = []
        for i, (x, y) in enumerate(((0, -1), (.28, -.28), (1, 0), (.28, .28),
                                    (0, 1), (-.28, .28), (-1, 0), (-.28, -.28))):
            pts.append((900 + x * r, 124 + y * r))
        d.polygon(pts, fill=col)
    return img


def rle(channel):
    """icns run-length format, literals only (valid, just not compact)."""
    out = bytearray()
    for i in range(0, len(channel), 128):
        chunk = channel[i:i + 128]
        out.append(len(chunk) - 1)
        out += chunk
    return bytes(out)


def main():
    art = draw()
    members = []
    for size, rgb, mask in ((16, b"is32", b"s8mk"), (32, b"il32", b"l8mk"),
                            (48, b"ih32", b"h8mk"), (128, b"it32", b"t8mk")):
        im = art.resize((size, size), Image.LANCZOS)
        r, g, b, a = (c.tobytes() for c in im.split())
        data = rle(r) + rle(g) + rle(b)
        if rgb == b"it32":
            data = b"\0\0\0\0" + data
        members.append((rgb, data))
        members.append((mask, a))
    for size, tag in ((256, b"ic08"), (512, b"ic09")):
        buf = io.BytesIO()
        art.resize((size, size), Image.LANCZOS).save(buf, "PNG", optimize=True)
        members.append((tag, buf.getvalue()))
    body = b"".join(t + struct.pack(">I", len(d) + 8) + d for t, d in members)
    with open("resources/osx/BomberTalk.icns", "wb") as f:
        f.write(b"icns" + struct.pack(">I", len(body) + 8) + body)


if __name__ == "__main__":
    main()
