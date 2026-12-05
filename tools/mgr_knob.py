#!/usr/bin/env python3
"""The MANAGER skin's knobs (the user's request, 2026-11-27; the look approved from a prototype the same day): CTRL Manager's colours,
metal and slightly 3D. A library shared by the CTRL plugins (a copy in each, like tools/ash_art.py); tools/gen_ash_art.py calls it.

  strip(kind)   a 128-frame filmstrip of 78 x 78 frames (the house knob size, r = 35 in the layout), the pointer sweeping
                -135..+135 degrees. kind:
                  "ring"    the user's dot ring round it (2026-11-29; was a purple value ring: art/<skin>/knob_strip.png)
                  "plain"   no ring, only the pointer (knob_plain_strip.png)
                  "center"  the dot ring with a line at 12 o'clock, for a centre-focused knob (an EQ band, a pan:
                            knob_center_strip.png)

The knob: a brushed-steel cap tinted toward the Manager's muted blue-grey (MUTED), with an angular sheen; a dark gunmetal bevel lit
from the top left; a soft shadow down and to the right; a YELLOW pointer with a dark outline; the ring in the Manager PURPLE on a dim
track. The lighting is fixed, as on a real knob: only the pointer and the arc move. Drawn 4x larger and scaled down; deterministic
(a rerun is byte-identical).
"""
import math

from PIL import Image, ImageDraw, ImageFilter

FW, FRAMES, SS = 78, 128, 4
SWEEP = 270.0
TRACK = (38, 31, 58)          # the dim ring track (PURPLE far toward the Manager BG 0b121f)
PURPLE = (180, 75, 225)       # b44be1
PURPLE_SOFT = (210, 140, 240) # d28cf0: the arc's bright tip
YELLOW = (255, 210, 63)       # ffd23f
STEEL = (164, 177, 205)       # a4b1cd: the cap's tint
BEVEL = (120, 128, 150)       # the bevel's metal before lighting
GROOVE = (20, 24, 36)         # the thin groove between bevel and cap
RIM = (235, 240, 252)         # the cap's lit rim
RING_R, RING_W = 36.2, 3.4    # the ring's centre radius and width
BODY_R, CAP_R = 30.5, 25.0    # the bevel's outer radius, the cap's
LIGHT = (-0.6, -0.8)          # where the light comes from (unit vector, screen coordinates: top left)


def angle(k, n=FRAMES):
    """Frame k's pointer angle in degrees, clockwise from 12 o'clock."""
    return -SWEEP / 2 + SWEEP * k / (n - 1)


def _mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def _clamp(v):
    return min(255, max(0, round(v)))


def body():
    """The knob without ring or pointer (the same in every frame), with its shadow, FW x FW RGBA."""
    big = FW * SS
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    px = img.load()
    c = big / 2.0
    lx, ly = LIGHT
    la = math.atan2(ly, lx)
    for y in range(big):
        for x in range(big):
            dx, dy = (x + 0.5 - c) / SS, (y + 0.5 - c) / SS
            r = math.hypot(dx, dy)
            if r > BODY_R + 0.6:
                continue
            a = 1.0 if r <= BODY_R else max(0.0, BODY_R + 0.6 - r) / 0.6
            nd = (dx * lx + dy * ly) / max(r, 1e-6)          # facing the light (1) .. away (-1)
            if r > CAP_R:                                    # the bevel: convex, bright toward the light
                t = (r - CAP_R) / (BODY_R - CAP_R)
                shade = 0.42 + 0.30 * nd * (1 - 0.5 * t)
                col = tuple(_clamp(v * shade) for v in BEVEL)
                if r < CAP_R + 1.0:
                    col = _mix(col, GROOVE, 1.0 - (r - CAP_R))
            else:                                            # the cap: brushed steel
                th = math.atan2(dy, dx)
                sheen = 0.5 + 0.5 * math.cos(2 * (th - la))  # two bright lobes along the light
                dome = 1.0 - 0.18 * (r / CAP_R) ** 2
                brushed = 0.04 * math.sin(r * 5.3) + 0.03 * math.sin(r * 11.7 + 1.3)   # concentric brushing
                v = (0.50 + 0.38 * sheen + brushed) * dome
                v *= 1.0 + 0.10 * (dx * lx + dy * ly) / CAP_R  # a little darker toward the bottom right
                col = tuple(_clamp(STEEL[i] * v * 1.18) for i in range(3))
                if r > CAP_R - 1.0 and nd > 0:               # the rim catches the light on the upper left
                    col = _mix(col, RIM, 0.6 * nd * (r - (CAP_R - 1.0)))
            px[x, y] = col + (round(255 * a),)
    img = img.resize((FW, FW), Image.LANCZOS)
    C = FW / 2.0
    sh = Image.new("RGBA", (FW, FW), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse((C - BODY_R + 1.5, C - BODY_R + 2.5, C + BODY_R + 1.5, C + BODY_R + 2.5), fill=(0, 0, 0, 150))
    out = Image.new("RGBA", (FW, FW), (0, 0, 0, 0))
    out.alpha_composite(sh.filter(ImageFilter.GaussianBlur(2.2)))
    out.alpha_composite(img)
    return out


def _dot(d, c, r, w, deg, col):
    t = math.radians(deg)
    x, y = c + (r - w / 2) * math.sin(t), c - (r - w / 2) * math.cos(t)
    d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=col + (255,))


def overlay(kind, k):
    """Frame k's ring and pointer, FW x FW RGBA."""
    big = FW * SS
    lay = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    c = big / 2.0
    r, w = RING_R * SS, RING_W * SS
    box = (c - r, c - r, c + r, c + r)
    a = angle(k)
    lo_end, hi_end = -SWEEP / 2, SWEEP / 2
    if kind != "plain":
        # PIL angles: 0 = 3 o'clock, clockwise; ours: 0 = 12 o'clock, clockwise
        d.arc(box, lo_end - 90, hi_end - 90, fill=TRACK + (255,), width=round(w))
        _dot(d, c, r, w, lo_end, TRACK)
        _dot(d, c, r, w, hi_end, TRACK)
        if kind == "ring":
            lo, hi = lo_end, a
        else:
            lo, hi = (0.0, a) if a >= 0 else (a, 0.0)
        if kind == "center" and abs(a) < 1.5:                # at the middle: the dot alone, a little larger than the line
            _dot(d, c, r, w * 1.25, 0.0, PURPLE_SOFT)
        elif kind == "center" or k:
            d.arc(box, lo - 90, hi - 90, fill=PURPLE + (255,), width=round(w))
            _dot(d, c, r, w, lo, PURPLE)
            _dot(d, c, r, w, hi, PURPLE)
            _dot(d, c, r, w, a, PURPLE_SOFT)                 # the bright tip where the knob points
    # the pointer: yellow, from near the centre to the cap's edge, outlined dark so it reads on the bright steel
    t = math.radians(a)
    r0, r1 = 9.0 * SS, (CAP_R - 2.2) * SS
    p0 = (c + r0 * math.sin(t), c - r0 * math.cos(t))
    p1 = (c + r1 * math.sin(t), c - r1 * math.cos(t))
    d.line([p0, p1], fill=(20, 22, 32, 200), width=round(4.6 * SS))
    d.line([p0, p1], fill=YELLOW + (255,), width=round(2.8 * SS))
    for p in (p0, p1):
        d.ellipse((p[0] - 1.4 * SS, p[1] - 1.4 * SS, p[0] + 1.4 * SS, p[1] + 1.4 * SS), fill=YELLOW + (255,))
    return lay.resize((FW, FW), Image.LANCZOS)


_BODY = None


def strip(kind="ring"):
    """(2026-11-29, the user) "ring" and "center" are the plain knob with the user's dot rings (tools/knob_dots.py): white dots round
    the knob, the centre one with a line at 12 o'clock; only the pointer moves. (The purple value arcs of overlay() are no longer
    drawn.)"""
    global _BODY
    if _BODY is None:
        _BODY = body()
    out = Image.new("RGBA", (FW, FW * FRAMES), (0, 0, 0, 0))
    for k in range(FRAMES):
        f = _BODY.copy()
        f.alpha_composite(overlay("plain", k))
        out.paste(f, (0, k * FW))
    if kind == "plain":
        return out
    import knob_dots
    return knob_dots.dotted(out, kind)


if __name__ == "__main__":   # a preview: tools/mgr_knob.py out.png
    import sys
    bg = (11, 18, 31, 255)
    pv = Image.new("RGBA", (5 * FW + 20, 3 * FW + 20), bg)
    for row, kind in enumerate(("ring", "plain", "center")):
        s = strip(kind)
        for i, k in enumerate((0, 32, 64, 96, 127)):
            pv.alpha_composite(s.crop((0, k * FW, FW, k * FW + FW)), (4 + i * (FW + 3), 10 + row * FW))
    pv.save(sys.argv[1] if len(sys.argv) > 1 else "mgr_knob_preview.png")
