#!/usr/bin/env python3
"""The BETA skin's knob (2.3.0, the user's picture art/src/beta_knob.png: purple anodised aluminium, spun face, knurled edge, a white
line): art/knob_plain_strip.png, 128 frames of 78 x 78 without a dot ring (tools/gen_knob_dots.py then adds the rings, as before).

    tools/beta_knob.py [--check]

The knob's face does not turn with the value: as on a real knob the light stays where it is, and the spun face is concentric, so only
the white line moves. The line is lifted out of the picture (its pixels brighter than the face around them), the hole filled from the
same rings at another angle, and the line drawn back at each frame's angle: frame 0 at -135 degrees (7:30), frame 127 at +135 (4:30),
as the knob it replaces. When art/src/beta_knob_face.png is there (the user's own clean face, knobclean.png: beta_knob.png without the
line, framed the same, any size), it is the face and only the line is lifted out of beta_knob.png. The knob is 62 px across in its 78 px frame, centred, with a soft shadow below it (the old knob's size, so the
dot rings sit where they did). Deterministic.
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "src", "beta_knob.png")
FACE_SRC = os.path.join(ROOT, "art", "src", "beta_knob_face.png")   # optional: the user's clean face
OUT = os.path.join(ROOT, "art", "knob_plain_strip.png")
FRAMES, FW, BODY = 128, 78, 62          # frames, frame size, the knob's diameter in the frame
A0, A1 = -135.0, 135.0                  # the line's angle at the first and last frame (degrees from 12 o'clock, clockwise)
FILL_TURN = 90.0                        # the hole under the line is filled from the face this many degrees round, both ways
RING_STEP = 16                          # match_rings: the rings' width in source px
SOFTEN = 0.6                            # the face's blur before shrinking, in knob pixels


def measure(im):
    """The knob's centre and outer radius (its coloured pixels), and the line's angle (its white pixels' centroid)."""
    a = im.getchannel("A").point(lambda v: 255 if v > 128 else 0)
    x0, y0, x1, y1 = a.getbbox()
    cx, cy, r = (x0 + x1 - 1) / 2.0, (y0 + y1 - 1) / 2.0, (x1 - x0 + y1 - y0) / 4.0
    px = im.load()
    sx = sy = n = 0
    for y in range(int(cy - r), int(cy + r), 2):
        for x in range(int(cx - r), int(cx + r), 2):
            p = px[x, y]
            if p[3] > 200 and min(p[:3]) > 200 and math.hypot(x - cx, y - cy) < 0.92 * r:
                sx += x; sy += y; n += 1
    return cx, cy, r, math.degrees(math.atan2(sx / n - cx, -(sy / n - cy)))


def capsule(size, cx, cy, ang, r0, r1, half):
    """A mask: the bar from radius r0 to r1 at angle `ang` (degrees from 12 o'clock), `half` px either side of its middle line."""
    m = Image.new("L", size, 0)
    px = m.load()
    ux, uy = math.sin(math.radians(ang)), -math.cos(math.radians(ang))
    x0, y0, x1, y1 = cx + ux * r0, cy + uy * r0, cx + ux * r1, cy + uy * r1
    for y in range(int(min(y0, y1) - half - 2), int(max(y0, y1) + half + 3)):
        for x in range(int(min(x0, x1) - half - 2), int(max(x0, x1) + half + 3)):
            t = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2)))
            if math.hypot(x - (x0 + t * (x1 - x0)), y - (y0 + t * (y1 - y0))) <= half:
                px[x, y] = 255
    return m


def line_reach(im, cx, cy, r, ang):
    """The white line's inner and outer radius and its half width, from its white pixels near the angle `ang`."""
    px = im.load()
    ux, uy = math.sin(math.radians(ang)), -math.cos(math.radians(ang))
    along, across = [], []
    for y in range(int(cy - r), int(cy + r)):
        for x in range(int(cx - r), int(cx + r)):
            p = px[x, y]
            if p[3] > 200 and min(p[:3]) > 200 and math.hypot(x - cx, y - cy) < 0.92 * r:
                dx, dy = x - cx, y - cy
                along.append(dx * ux + dy * uy)
                across.append(abs(dx * uy - dy * ux))
    return min(along), max(along), max(across)


def match_rings(im, filled, inner, outer, cx, cy):
    """`filled` with each ring (RING_STEP px wide round the centre) scaled, channel by channel, so that next to the bar (inside `outer`,
    outside `inner`) it is as bright as `im` there."""
    o, f = im.convert("RGB").load(), filled.convert("RGB").load()
    ip, op = inner.load(), outer.load()
    w, h = im.size
    sums = {}
    for y in range(0, h, 2):
        for x in range(0, w, 2):
            if op[x, y] and ip[x, y] < 8:
                k = int(math.hypot(x - cx, y - cy) // RING_STEP)
                t = sums.setdefault(k, [0.0] * 6)
                for c in range(3):
                    t[c] += o[x, y][c]; t[3 + c] += f[x, y][c]
    gain = {k: tuple(t[c] / max(1.0, t[3 + c]) for c in range(3)) for k, t in sums.items()}
    out = filled.copy()
    q = out.load()
    for y in range(h):
        for x in range(w):
            if ip[x, y]:
                g = gain.get(int(math.hypot(x - cx, y - cy) // RING_STEP))
                if g:
                    p = q[x, y]
                    q[x, y] = (min(255, round(p[0] * g[0])), min(255, round(p[1] * g[1])), min(255, round(p[2] * g[2])), p[3])
    return out


def split(im, cx, cy, r, ang):
    """(face, line): the face with the line taken out and filled in, and the line alone (white, its own soft alpha). The line is the
    bar its white pixels span (line_reach), grown 6 px for its soft edge; its alpha is how white each pixel is (the face is purple,
    the line white: its smallest channel tells them apart)."""
    r0, r1, half = line_reach(im, cx, cy, r, ang)
    bar = capsule(im.size, cx, cy, ang, r0 - 6, r1 + 6, half + 6)
    feather = capsule(im.size, cx, cy, ang, r0 - 24, r1 + 10, half + 26).filter(ImageFilter.GaussianBlur(6))   # (the slot's lighter rim too)
    # the same rings a quarter turn either way, averaged (their copies of the line stay well away from the bar), then each ring of
    # them matched in brightness to the face just beside the bar (the light is not the same all round)
    filled = Image.blend(im.rotate(FILL_TURN, Image.BICUBIC, center=(cx, cy)), im.rotate(-FILL_TURN, Image.BICUBIC, center=(cx, cy)), 0.5)
    filled = match_rings(im, filled, feather, capsule(im.size, cx, cy, ang, r0 - 40, r1 + 30, half + 46), cx, cy)
    face = Image.composite(filled, im, feather)
    lo = Image.eval(im.convert("RGB").split()[1], lambda v: max(0, min(255, round(255 * (v - 165) / 50.0))))   # green: the face up to 160, the line 215+
    alpha = ImageChops.multiply(lo, bar)
    line = Image.new("RGBA", im.size, (250, 250, 252, 0))
    line.putalpha(alpha)
    return face, line


def strip():
    src = Image.open(SRC).convert("RGBA")
    cx, cy, r, ang0 = measure(src)
    face, line = split(src, cx, cy, r, ang0)
    if os.path.exists(FACE_SRC):   # (the user's clean face: beta_knob.png's framing at any size; its outline is beta_knob.png's)
        face = Image.open(FACE_SRC).convert("RGB").resize(src.size, Image.LANCZOS).convert("RGBA")
        face.putalpha(src.getchannel("A"))
    side = int(math.ceil(r)) + 2
    box = (round(cx) - side, round(cy) - side, round(cx) + side, round(cy) + side)
    face, line = face.crop(box), line.crop(box)
    c = (side, side)                                                    # the knob's centre in the crop
    k = BODY / (2.0 * r)
    size = round(face.width * k)
    shadow_a = face.getchannel("A").resize((size, size), Image.LANCZOS)
    out = Image.new("RGBA", (FW, FW * FRAMES), (0, 0, 0, 0))
    off = (FW - size) // 2
    sh = Image.new("RGBA", (FW, FW), (0, 0, 0, 0))
    sh.paste(Image.new("RGBA", (size, size), (0, 0, 0, 255)), (off, off + 2), shadow_a.point(lambda v: v * 115 // 255))
    sh = sh.filter(ImageFilter.GaussianBlur(1.6))
    for i in range(FRAMES):
        a = A0 + (A1 - A0) * i / (FRAMES - 1)
        big = face.copy()
        big.alpha_composite(line.rotate(-(a - ang0), Image.BICUBIC, center=c))   # PIL turns counter-clockwise
        # (the picture is ~14 x the knob: its fine spun grooves are softened first, so they shrink to a smooth sheen, not speckle)
        small = big.filter(ImageFilter.GaussianBlur(SOFTEN / k / 2.0)).resize((size, size), Image.LANCZOS)
        fr = sh.copy()
        fr.alpha_composite(small, (off, off))
        out.paste(fr, (0, i * FW))
    return out


def main():
    im = strip()
    if "--check" in sys.argv:
        if not os.path.exists(OUT) or Image.open(OUT).convert("RGBA").tobytes() != im.tobytes():
            sys.exit("art/knob_plain_strip.png out of date (run tools/beta_knob.py, then tools/gen_knob_dots.py)")
        print("art/knob_plain_strip.png up to date")
        return
    im.save(OUT, optimize=False)
    print("wrote art/knob_plain_strip.png (%d frames of %d x %d)" % (FRAMES, FW, FW))


if __name__ == "__main__":
    main()
