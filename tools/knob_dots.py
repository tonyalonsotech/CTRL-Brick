#!/usr/bin/env python3
"""The knobs' dot rings (the user's pictures, 2026-11-29): for every skin, a knob's value ring is a fixed scale of white dots round it,
the pointer alone showing the value. A library shared by the CTRL plugins (a copy in each, like tools/ash_art.py).

  art/src/knob_dots_ring.png     13 dots from 7 to 5 o'clock (every knob whose range starts at the left: LEVEL, a time)
  art/src/knob_dots_centre.png   the same with a short line at 12 o'clock for a centre-focused knob (an EQ band, a pan, COARSE)

  layer(kind, fw)        the ring ("ring" or "center") fitted to an fw x fw frame (the pictures' dots touch their square's edges, so the
                         ring sits where the knobs' old value rings did)
  dotted(strip, kind)    a knob strip (frames fw x fw, stacked) with that ring over every frame: from a ringless ("plain") strip
  strips(root, jobs, check)   tools/gen_knob_dots.py's work: for each (plain, ring, centre) in art/, the ring and centre strips
                         drawn from the plain one; returns the names out of date (check) or written
Deterministic.
"""
import os

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = {"ring": "knob_dots_ring.png", "center": "knob_dots_centre.png"}
_cache = {}


def layer(kind, fw):
    key = (kind, fw)
    if key not in _cache:
        src = Image.open(os.path.join(ROOT, "art", "src", SRC[kind])).convert("RGBA")
        _cache[key] = src.resize((fw, fw), Image.LANCZOS)
    return _cache[key]


def dotted(strip, kind):
    strip = strip.convert("RGBA")
    fw = strip.width
    ring = layer(kind, fw)
    out = strip.copy()
    for k in range(strip.height // fw):
        f = out.crop((0, k * fw, fw, k * fw + fw))
        f.alpha_composite(ring)
        out.paste(f, (0, k * fw))
    return out


def strips(root, jobs, check=False):
    done = []
    for plain, ring, centre in jobs:
        src = Image.open(os.path.join(root, "art", plain))
        for name, kind in ((ring, "ring"), (centre, "center")):
            im = dotted(src, kind)
            path = os.path.join(root, "art", name)
            if check:
                if not os.path.exists(path) or Image.open(path).convert("RGBA").tobytes() != im.tobytes():
                    done.append(name)
            else:
                im.save(path, optimize=False)
                done.append(name)
    return done
