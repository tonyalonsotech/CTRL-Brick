#!/usr/bin/env python3
"""The OGRE skin's knobs (CTRL Ogre's own skin, the user's pictures 2026-11-29): a dark knurled cap in a thick silver ring lit from
the top left, a white pointer from the rim to near the centre; (1.0.2, the user) a scale of line markers round it, the knob drawn at KNOB_K of the
frame so they fit. A library: tools/gen_ash_art.py calls strip().

  strip(kind)   a 128-frame filmstrip of 78 x 78 frames (the house knob size, r = 35), the pointer sweeping -135..+135 degrees.
                kind "ring" or "plain": the tick ring; "center": the same, its 12 o'clock tick longer (a centre-focused knob).
Drawn 4x larger and scaled down; deterministic.
"""
import math

from PIL import Image, ImageDraw, ImageFilter

FW, FRAMES, SS = 78, 128, 4
SWEEP = 270.0
def angle(k, n=FRAMES):
    return -SWEEP / 2 + SWEEP * k / (n - 1)


RING_R0, RING_R1 = 29.5, 36.5               # the silver ring (inner, outer)
CAP_R, KNURL = 29.0, 20                      # the dark cap and its knurled edge's ridges


def _ring():
    """The silver ring round the cap: light at the top left, darker toward the bottom right; a thin dark line at each edge."""
    big = FW * SS
    c = big / 2.0
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))   # a soft shadow down and right
    ImageDraw.Draw(sh).ellipse((c - RING_R1 * SS + 2 * SS, c - RING_R1 * SS + 3 * SS, c + RING_R1 * SS + 2 * SS, c + RING_R1 * SS + 3 * SS),
                               fill=(0, 0, 0, 150))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(2 * SS)))
    px = img.load()
    for y in range(big):
        for x in range(big):
            dx, dy = (x + 0.5 - c) / SS, (y + 0.5 - c) / SS
            r = math.hypot(dx, dy)
            if r < RING_R0 - 0.5 or r > RING_R1 + 0.5:
                continue
            lit = 0.5 + 0.5 * (-(dx * 0.6 + dy * 0.8) / max(r, 1e-6))     # 1 at the top left, 0 at the bottom right
            u = (r - RING_R0) / (RING_R1 - RING_R0)                         # across the band: brighter in its middle
            v = 120 + 120 * lit - 40 * abs(u - 0.45)
            if r > RING_R1 - 0.9 or r < RING_R0 + 0.6:
                v *= 0.55                                                    # its edges
            a = 255 if RING_R0 <= r <= RING_R1 else int(255 * (1 - min(abs(r - RING_R0), abs(r - RING_R1)) * 2))
            g = max(0, min(255, int(v)))
            px[x, y] = (g, g, g + 3, max(0, min(255, a)))
    return img


_BAND = None


def _band():
    """The cap's outer band's pixels (x, y, angle, light 0..1), once."""
    global _BAND
    if _BAND is None:
        big = FW * SS
        c = big / 2.0
        _BAND = []
        for y in range(big):
            for x in range(big):
                dx, dy = (x + 0.5 - c) / SS, (y + 0.5 - c) / SS
                r = math.hypot(dx, dy)
                if CAP_R - 4.0 <= r <= CAP_R:
                    _BAND.append((x, y, math.atan2(dx, -dy), 0.5 + 0.5 * (-(dx * 0.6 + dy * 0.8) / r)))
    return _BAND


def _cap(deg):
    """The dark cap, its knurled edge and the white pointer, turned to deg (clockwise from 12 o'clock)."""
    big = FW * SS
    c = big / 2.0
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rot = math.radians(deg)
    pts = []
    for i in range(360):
        t = math.radians(i)
        rr = CAP_R - 1.5 * (0.5 + 0.5 * math.cos(KNURL * (t - rot)))         # the ridges turn with the knob
        pts.append((c + rr * SS * math.sin(t), c - rr * SS * math.cos(t)))
    d.polygon(pts, fill=(26, 26, 27, 255))
    # (the user: knurled) the cap's outer band, its ridges shaded light and dark in turn (lit from the top left), turning with it
    px = img.load()
    for (x, y, t, lit) in _band():
        ridge = 0.5 + 0.5 * math.cos(KNURL * (t - rot))
        g = int(20 + 34 * ridge * (0.55 + 0.45 * lit))
        if px[x, y][3]:
            px[x, y] = (g, g, g + 1, 255)
    face = CAP_R - 4.0
    for i in range(30):                                                      # the face (the user: darker), a faint top-left light
        k = i / 29.0
        r = face * (1 - 0.65 * k)
        g = int(24 + 9 * k)
        off = 3.0 * k
        d.ellipse((c - r * SS - off * SS, c - r * SS - off * SS, c + r * SS - off * SS, c + r * SS - off * SS), fill=(g, g, g, 255))
    img = img.filter(ImageFilter.GaussianBlur(0.5 * SS))
    d = ImageDraw.Draw(img)
    p0 = (c + 6.0 * SS * math.sin(rot), c - 6.0 * SS * math.cos(rot))
    p1 = (c + (CAP_R + 1.5) * SS * math.sin(rot), c - (CAP_R + 1.5) * SS * math.cos(rot))   # (the user) just past the knurl
    d.line([p0, p1], fill=(70, 70, 72, 255), width=int(4.6 * SS))           # a dark edge round the pointer
    d.line([p0, p1], fill=(248, 248, 248, 255), width=int(3.2 * SS))
    for p in (p0,):
        d.ellipse((p[0] - 1.6 * SS, p[1] - 1.6 * SS, p[0] + 1.6 * SS, p[1] + 1.6 * SS), fill=(248, 248, 248, 255))
    return img


def _pointer_shadow(deg):
    """(the user) the pointer's soft shadow where it crosses onto the silver ring: a dark blurred line down and right of it (drawn
    under the cap, so it shows on the ring only)."""
    big = FW * SS
    c = big / 2.0
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    a = math.radians(deg)
    dx, dy = 1.0 * SS, 1.4 * SS
    p0 = (c + (CAP_R - 3.0) * SS * math.sin(a) + dx, c - (CAP_R - 3.0) * SS * math.cos(a) + dy)
    p1 = (c + (CAP_R + 3.2) * SS * math.sin(a) + dx, c - (CAP_R + 3.2) * SS * math.cos(a) + dy)
    ImageDraw.Draw(img).line([p0, p1], fill=(0, 0, 0, 150), width=int(4.0 * SS))
    return img.filter(ImageFilter.GaussianBlur(1.1 * SS))


KNOB_K = 0.86                                # the knob's size in its frame (the markers round it)
TICKS, TICK_R0, TICK_R1, TICK_W = 11, 34.0, 38.2, 1.7   # the markers: how many (7 to 5 o'clock), from / to radius, width (px)
TICK_COL = (200, 200, 204, 255)


def _ticks(kind):
    """The markers round the knob: TICKS lines evenly over the sweep; "center": the 12 o'clock one longer (a centre-focused knob)."""
    big = FW * SS
    c = big / 2.0
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for i in range(TICKS):
        a = math.radians(-SWEEP / 2 + SWEEP * i / (TICKS - 1))
        r0 = TICK_R0 - (2.6 if kind == "center" and i == TICKS // 2 else 0.0)
        p0 = (c + r0 * SS * math.sin(a), c - r0 * SS * math.cos(a))
        p1 = (c + TICK_R1 * SS * math.sin(a), c - TICK_R1 * SS * math.cos(a))
        d.line([p0, p1], fill=TICK_COL, width=int(TICK_W * SS))
    return img.resize((FW, FW), Image.LANCZOS)


_BODY = None


def strip(kind="ring"):
    """kind "ring" or "plain": the markers; "center": the 12 o'clock marker longer."""
    global _BODY
    if _BODY is None:
        _BODY = _ring()
    ticks = _ticks("center" if kind == "center" else "ring")
    kw = round(FW * KNOB_K)
    out = Image.new("RGBA", (FW, FW * FRAMES), (0, 0, 0, 0))
    for k in range(FRAMES):
        f = _BODY.copy()
        f.alpha_composite(_pointer_shadow(angle(k)))
        cap = _cap(angle(k))
        f.alpha_composite(cap)
        fr = ticks.copy()
        fr.alpha_composite(f.resize((kw, kw), Image.LANCZOS), ((FW - kw) // 2, (FW - kw) // 2))
        out.paste(fr, (0, k * FW))
    return out


if __name__ == "__main__":
    import sys
    pv = Image.new("RGBA", (5 * FW + 20, 2 * FW + 20), (16, 16, 18, 255))
    for row, kind in enumerate(("ring", "center")):
        s = strip(kind)
        for i, k in enumerate((0, 32, 64, 96, 127)):
            pv.alpha_composite(s.crop((0, k * FW, FW, k * FW + FW)), (4 + i * (FW + 3), 10 + row * FW))
    pv.save(sys.argv[1] if len(sys.argv) > 1 else "ogre_knob_preview.png")
