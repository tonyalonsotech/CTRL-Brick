#!/usr/bin/env python3
"""CTRL Brick's knobs, cartoon style (thick black outlines, flat colours, one highlight), each a little broken (chips, cracks,
tape), drawn 4x larger and scaled down.

  big()          the BRICK knob after the user's example (art/src/bigknob_example.png): a navy knob with a knurled rim, a yellow
                 ring and a yellow pointer, inside a ring of one tick per brick; the ticks up to the count are lit. One picture
                 per brick count (0..BRICKS), split over two strips (the device draws strips up to ~12288 px tall)
  small(style)   the three right-hand knobs, all different: "input" a pink knurled knob with a snapped tooth, "color" a yellow
                 dome with a bite out of it and a strip of tape, "output" an orange pointer knob with a chipped tip on a cracked
                 base. 128 frames of the knob's r=45 picture (100 x 100), as the house knobs
The rotating part of a knob is drawn once at 12 o'clock and turned; the highlight stays at the top left.
"""
import math
import random

from PIL import Image, ImageDraw, ImageFilter, ImageChops

SS = 4
INK = (12, 10, 18, 255)
TURN = 135.0                                  # degrees each side of 12 o'clock


def pol(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def cap_line(d, p0, p1, w, fill, outline=INK, ow=None):
    """a rounded bar with a black outline"""
    ow = SS * 3 if ow is None else ow
    for col, ww in ((outline, w + 2 * ow), (fill, w)):
        if col is None:
            continue
        d.line([p0, p1], fill=col, width=int(ww))
        for p in (p0, p1):
            d.ellipse([p[0] - ww / 2, p[1] - ww / 2, p[0] + ww / 2, p[1] + ww / 2], fill=col)


def disc(d, cx, cy, r, fill, ow=SS * 3):
    d.ellipse([cx - r - ow, cy - r - ow, cx + r + ow, cy + r + ow], fill=INK)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fill)


def crack(d, pts, w=SS * 2.2):
    d.line(pts, fill=INK, width=int(w), joint="curve")


def bite(img, cx, cy, poly_pts, ow=SS * 3):
    """cut a chip out of a drawn layer: clear the polygon, and outline its edge in black where it meets the knob"""
    a = img.split()[3]
    hole = Image.new("L", img.size, 0)
    ImageDraw.Draw(hole).polygon(poly_pts, fill=255)
    edge = hole.filter(ImageFilter.MaxFilter(int(ow) * 2 + 1))
    ring = ImageChops.subtract(edge, hole)
    ring = ImageChops.multiply(ring, a)
    ink = Image.new("RGBA", img.size, INK)
    img.paste(ink, (0, 0), ring)
    img.putalpha(ImageChops.subtract(img.split()[3], hole))


def shade(layer, cx, cy, r, hi=95, lo=80):
    """a highlight at the top left and a shade at the bottom right, inside the layer's own shape"""
    n = layer.size[0]
    light = Image.new("L", layer.size, 0)
    dl = ImageDraw.Draw(light)
    dl.ellipse([cx - r * 0.95, cy - r * 0.95, cx + r * 0.55, cy + r * 0.55], fill=hi)
    dl.ellipse([cx - r * 0.75, cy - r * 0.62, cx + r * 0.95, cy + r * 1.0], fill=0)
    light = light.filter(ImageFilter.GaussianBlur(n / 120))
    dark = Image.new("L", layer.size, 0)
    dd = ImageDraw.Draw(dark)
    dd.ellipse([cx - r * 1.05, cy - r * 1.05, cx + r * 1.05, cy + r * 1.05], fill=lo)
    dd.ellipse([cx - r * 1.25, cy - r * 1.3, cx + r * 0.75, cy + r * 0.72], fill=0)
    dark = dark.filter(ImageFilter.GaussianBlur(n / 100))
    a = layer.split()[3]
    # keep the black outlines black: only shade the coloured parts
    rgb = layer.convert("RGB")
    lum = rgb.convert("L").point(lambda v: 0 if v < 40 else 255)
    m = ImageChops.multiply(a, lum)
    out = layer.copy()
    out.paste(Image.new("RGBA", layer.size, (255, 255, 255, 255)), (0, 0), ImageChops.multiply(light, m))
    out.paste(Image.new("RGBA", layer.size, (10, 5, 30, 255)), (0, 0), ImageChops.multiply(dark, m))
    out.putalpha(a)
    return out


def drop_shadow(layer, dx, dy, blur, alpha=130):
    a = layer.split()[3].point(lambda v: v * alpha // 255)
    sh = Image.new("RGBA", layer.size, (0, 0, 10, 0))
    sh.putalpha(a)
    sh = ImageChops.offset(sh, int(dx), int(dy)).filter(ImageFilter.GaussianBlur(blur))
    out = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    out.alpha_composite(sh)
    out.alpha_composite(layer)
    return out


def turned(cap, deg):
    return cap.rotate(-deg, resample=Image.BICUBIC, center=(cap.size[0] / 2, cap.size[1] / 2))


# ---------------------------------------------------------------------------------------------------- the BRICK knob
BIG = 300
TICKS = 55                                    # one tick per brick (tools/brick_anim.py BRICKS)


def big_ticks(n_ticks, lit):
    n = BIG * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rnd = random.Random(7)
    for i in range(n_ticks):
        a = -TURN + 2 * TURN * (i + 0.5) / n_ticks
        a += rnd.uniform(-0.9, 0.9)                     # hand drawn: not quite even
        r0 = (122 + rnd.uniform(-1.5, 1.5)) * SS
        r1 = (141 + rnd.uniform(-3, 1)) * SS
        if i in (13, 41):                               # two snapped ticks
            r1 = (132 + rnd.uniform(-1, 1)) * SS
        fill = (255, 202, 24, 255) if i < lit else (233, 218, 211, 255)
        cap_line(d, pol(c, c, r0, a), pol(c, c, r1, a), 5.5 * SS, fill, ow=SS * 2)
    return img


def big_cap():
    n = BIG * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    disc(d, c, c, 100 * SS, (38, 54, 112, 255), ow=SS * 4)
    # knurled rim: dimples round the edge
    for i in range(40):
        a = i * 9.0
        x, y = pol(c, c, 92 * SS, a)
        d.ellipse([x - 3.2 * SS, y - 3.2 * SS, x + 3.2 * SS, y + 3.2 * SS], fill=(24, 34, 78, 255))
    disc(d, c, c, 82 * SS, (50, 70, 140, 255), ow=SS * 3)
    # the yellow ring
    d.ellipse([c - 74 * SS, c - 74 * SS, c + 74 * SS, c + 74 * SS], fill=INK)
    d.ellipse([c - 70 * SS, c - 70 * SS, c + 70 * SS, c + 70 * SS], fill=(255, 196, 20, 255))
    d.ellipse([c - 61 * SS, c - 61 * SS, c + 61 * SS, c + 61 * SS], fill=INK)
    d.ellipse([c - 58 * SS, c - 58 * SS, c + 58 * SS, c + 58 * SS], fill=(50, 70, 140, 255))
    # the pointer, from the ring out past the rim
    cap_line(d, pol(c, c, 64 * SS, 0), pol(c, c, 113 * SS, 0), 10 * SS, (255, 196, 20, 255), ow=SS * 3)
    # broken: cracks across the face
    crack(d, [pol(c, c, 100 * SS, 118), pol(c, c, 80 * SS, 112), pol(c, c, 66 * SS, 121), pol(c, c, 44 * SS, 109),
              pol(c, c, 30 * SS, 122)])
    crack(d, [pol(c, c, 66 * SS, 121), pol(c, c, 50 * SS, 140), pol(c, c, 42 * SS, 133)])
    crack(d, [pol(c, c, 100 * SS, 248), pol(c, c, 88 * SS, 243), pol(c, c, 80 * SS, 252)])
    # and a chip out of the rim
    bite(img, c, c, [pol(c, c, 112 * SS, 196), pol(c, c, 96 * SS, 199), pol(c, c, 92 * SS, 207), pol(c, c, 97 * SS, 216),
                     pol(c, c, 112 * SS, 220)], ow=SS * 4)
    return img


def big(count_max, size=BIG):
    """count_max + 1 pictures of size x size (drawn at BIG): the count 0..count_max"""
    n = BIG * SS
    c = n / 2
    cap = big_cap()
    out = []
    for k in range(count_max + 1):
        deg = -TURN + 2 * TURN * k / count_max
        body = shade(turned(cap, deg), c, c, 100 * SS, hi=80, lo=90)
        body = drop_shadow(body, 5 * SS, 8 * SS, 6 * SS)
        f = big_ticks(count_max, k)
        f.alpha_composite(body)
        out.append(f.resize((size, size), Image.LANCZOS))
    return out


# ---------------------------------------------------------------------------------------------------- the small knobs
SMALL = 100                    # r = 45: 2r + 10


def small_ticks(style):
    n = SMALL * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rnd = random.Random({"input": 1, "color": 2, "output": 3}[style])
    for i in range(11):
        a = -TURN + 2 * TURN * i / 10 + rnd.uniform(-1.5, 1.5)
        if style == "input":                            # dots
            x, y = pol(c, c, 44 * SS, a)
            rr = (3.6 if i in (0, 10) else 2.6) * SS
            d.ellipse([x - rr - 2 * SS, y - rr - 2 * SS, x + rr + 2 * SS, y + rr + 2 * SS], fill=INK)
            d.ellipse([x - rr, y - rr, x + rr, y + rr], fill=(255, 255, 255, 255))
        elif style == "color":                          # dashes
            cap_line(d, pol(c, c, 41 * SS, a), pol(c, c, 47 * SS, a), 2.6 * SS, (255, 255, 255, 255), ow=SS * 1.6)
        else:                                           # wedges
            p = [pol(c, c, 48 * SS, a - 4.8), pol(c, c, 48 * SS, a + 4.8), pol(c, c, 40.5 * SS, a)]
            d.polygon(p, fill=(255, 255, 255, 255), outline=INK, width=int(SS * 1.6))
    return img


def gear(cx, cy, r_out, r_in, teeth, skip=()):
    pts = []
    steps = teeth * 16
    for i in range(steps):
        a = 360.0 * i / steps
        t = (i % 16) / 16.0
        tooth = i // 16
        bump = 0.5 + 0.5 * math.cos(2 * math.pi * t)       # round bumps
        r = r_in + (r_out - r_in) * (0 if tooth in skip else bump)
        pts.append(pol(cx, cy, r, a))
    return pts


def cap_input():
    n = SMALL * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    g_out = gear(c, c, 36 * SS + 3 * SS, 31 * SS + 3 * SS, 14, skip=(9,))
    d.polygon(g_out, fill=INK)
    d.polygon(gear(c, c, 36 * SS, 31 * SS, 14, skip=(9,)), fill=(255, 79, 184, 255))
    disc(d, c, c, 23 * SS, (255, 132, 206, 255), ow=SS * 2.5)
    cap_line(d, pol(c, c, 7 * SS, 0), pol(c, c, 21 * SS, 0), 5 * SS, (255, 255, 255, 255), ow=SS * 2.2)
    crack(d, [pol(c, c, 33 * SS, 126), pol(c, c, 26 * SS, 133), pol(c, c, 21 * SS, 124), pol(c, c, 14 * SS, 138)], SS * 1.8)
    return img, 36 * SS


def _mix(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b)) + (255,)


def cap_color(t=1.0):
    """t 0..1: the cap white at 0 %, yellow at 100 % (1.3.1, the user: COLOR shows on its own knob, not the page)"""
    n = SMALL * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    disc(d, c, c, 34 * SS, _mix((255, 255, 255), (255, 200, 20), t), ow=SS * 3)
    d.ellipse([c - 25 * SS, c - 25 * SS, c + 25 * SS, c + 25 * SS], outline=_mix((200, 200, 200), (214, 150, 0), t),
              width=int(2.5 * SS))
    cap_line(d, pol(c, c, 12 * SS, 0), pol(c, c, 31 * SS, 0), 4.5 * SS, INK, ow=0)
    # a strip of tape over a crack
    crack(d, [pol(c, c, 34 * SS, 228), pol(c, c, 24 * SS, 236), pol(c, c, 18 * SS, 226)], SS * 1.8)
    tape = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    td = ImageDraw.Draw(tape)
    tw, th = 30 * SS, 9 * SS
    box = [c - tw / 2, c - th / 2, c + tw / 2, c + th / 2]
    td.rounded_rectangle([box[0] - 2 * SS, box[1] - 2 * SS, box[2] + 2 * SS, box[3] + 2 * SS], radius=2 * SS, fill=INK)
    td.rounded_rectangle(box, radius=1.5 * SS, fill=(214, 212, 204, 255))
    for k in range(5):
        x = box[0] + (k + 0.6) * tw / 5.2
        td.line([(x, box[1] + 1.5 * SS), (x + 2 * SS, box[3] - 1.5 * SS)], fill=(186, 183, 172, 255), width=SS)
    tape = tape.rotate(-25, resample=Image.BICUBIC)
    tx, ty = pol(0, 0, 22 * SS, 232)
    img.alpha_composite(ImageChops.offset(tape, int(tx), int(ty)))
    bite(img, c, c, [pol(c, c, 40 * SS, 128), pol(c, c, 30 * SS, 131), pol(c, c, 27 * SS, 142), pol(c, c, 31 * SS, 152),
                     pol(c, c, 40 * SS, 156)])
    return img, 34 * SS


def cap_output():
    n = SMALL * SS
    c = n / 2
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    disc(d, c, c, 30 * SS, (62, 62, 80, 255), ow=SS * 3)
    for i in range(24):                                  # grip lines on the base
        a = i * 15.0
        d.line([pol(c, c, 25 * SS, a), pol(c, c, 29 * SS, a)], fill=(40, 40, 54, 255), width=int(SS * 1.5))
    crack(d, [pol(c, c, 30 * SS, 200), pol(c, c, 24 * SS, 193), pol(c, c, 19 * SS, 204)], SS * 1.8)
    # the pointer: a long tapered head, its tip chipped
    head = [pol(c, c, 39 * SS, -8), pol(c, c, 39 * SS, 8), pol(c, c, 22 * SS, 48), pol(c, c, 23 * SS, 132),
            pol(c, c, 28 * SS, 163), pol(c, c, 28 * SS, 197), pol(c, c, 23 * SS, 228), pol(c, c, 22 * SS, 312)]
    d.polygon(head, fill=INK)
    inner = [pol(c, c, 35.5 * SS, -6), pol(c, c, 35.5 * SS, 6), pol(c, c, 19 * SS, 47), pol(c, c, 20 * SS, 133),
             pol(c, c, 24.5 * SS, 163), pol(c, c, 24.5 * SS, 197), pol(c, c, 20 * SS, 227), pol(c, c, 19 * SS, 313)]
    d.polygon(inner, fill=(255, 138, 26, 255))
    cap_line(d, pol(c, c, 9 * SS, 0), pol(c, c, 32 * SS, 0), 4 * SS, (255, 255, 255, 255), ow=0)
    disc(d, c, c, 6 * SS, (230, 110, 10, 255), ow=SS * 2)
    bite(img, c, c, [pol(c, c, 42 * SS, 3), pol(c, c, 34 * SS, 4), pol(c, c, 32 * SS, 11), pol(c, c, 42 * SS, 18)])
    return img, 33 * SS


def small(style):
    n = SMALL * SS
    c = n / 2
    cap, rr = {"input": cap_input, "color": cap_color, "output": cap_output}[style]()
    ticks = small_ticks(style)
    out = []
    for k in range(128):
        deg = -TURN + 2 * TURN * k / 127
        if style == "color":
            cap, rr = cap_color(k / 127)
        body = shade(turned(cap, deg), c, c, rr)       # no drop shadow: the waveform runs right up to the knob (the user, 2026-12-09)
        f = ticks.copy()
        f.alpha_composite(body)
        out.append(f.resize((SMALL, SMALL), Image.LANCZOS))
    return out


def strip(frames):
    w, h = frames[0].size
    s = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        s.paste(f, (0, i * h))
    return s
