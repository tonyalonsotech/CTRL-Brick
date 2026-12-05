#!/usr/bin/env python3
"""The MANAGER skin's meters, bars and dB numbers (the user, 2026-11-27: "meters and dB readouts recoloured to match"). A library shared
by the CTRL plugins (a copy in each); the plugin's tools/gen_layout.py calls sync() and rewrite().

  sync(root, mgr_dir, check)   for every meter / bar / dB-number / envelope strip in <root>/art/ (NAMES), its MANAGER copy in mgr_dir
                               (art/mgr/, or art/ with an "mgr_" prefix): the house well and unlit colours become CTRL Manager's deep
                               blue and panel blue, a lit green segment the Manager purple, amber its yellow; red (the top segments,
                               the clip border) stays red, as a warning. dB numbers: their letters white (alpha kept). Envelope
                               displays: tools/ash_art.py's "manager" colour map. Returns the names out of date (check) or written.
  rewrite(text, prefix)        a MANAGER layout with those strips pointed at the copies (prefix "art/mgr/" or "art/mgr_").
Deterministic.
"""
import os
import re

from PIL import Image

NAMES = re.compile(r"^(meter[a-z0-9_]*|hbar_[a-z0-9_]*|readout_(?:int|dec)|env_(?:atk|rel)_\d+)\.png$")
STRIP = re.compile(r"strip=art/((?:meter[a-z0-9_]*|hbar_[a-z0-9_]*|readout_(?:int|dec)|env_(?:atk|rel)_\d+)\.png)")
METER_MAP = {(0x22, 0x00, 0x23): (0x0f, 0x17, 0x24),   # the well -> the Manager's deep panel blue
             (0x4e, 0x1a, 0x52): (0x1a, 0x23, 0x32),   # an unlit segment -> its panel blue
             (0x46, 0xc8, 0x6e): (0xb4, 0x4b, 0xe1),   # green -> the Manager purple
             (0xe8, 0xaa, 0x32): (0xff, 0xd2, 0x3f)}   # amber -> the Manager yellow (red e24638 and the clip border ff0000 stay)


# (2026-11-29, CTRL Ogre's OGRE skin) the same in greys: the well and unlit segments dark grey, the lit colours kept
OGRE_MAP = {(0x22, 0x00, 0x23): (0x10, 0x10, 0x12), (0x4e, 0x1a, 0x52): (0x2a, 0x2a, 0x2e)}


def meter(im, cmap=None):
    im = im.convert("RGBA")
    cmap = METER_MAP if cmap is None else cmap
    im.putdata([cmap.get(p[:3], p[:3]) + (p[3],) for p in im.getdata()])
    return im


def readout(im):
    im = im.convert("RGBA")
    im.putdata([(255, 255, 255, p[3]) for p in im.getdata()])
    return im


def picture(path, cmap=None):
    name = os.path.basename(path)
    im = Image.open(path)
    if name.startswith("readout_"):
        return readout(im)
    if name.startswith("env_") and cmap in (None, OGRE_MAP):   # (2026-11-29: OGRE's too) the envelope pictures in the skin's palette
        import ash_art as A
        A.use("manager" if cmap is None else "ogre")
        out = A.recolour(path)
        A.use("asheville")
        return out
    if cmap is not None:
        return meter(im, cmap)
    return meter(im)


def sync(root, mgr_dir, check=False, prefix="", cmap=None):
    art = os.path.join(root, "art")
    done = []
    os.makedirs(mgr_dir, exist_ok=True)
    for name in sorted(os.listdir(art)):
        if not NAMES.match(name):
            continue
        if cmap is not None and cmap is not OGRE_MAP and name.startswith("env_"):
            continue
        im = picture(os.path.join(art, name), cmap)
        out = os.path.join(mgr_dir, prefix + name)
        if check:
            if not os.path.exists(out) or Image.open(out).convert("RGBA").tobytes() != im.tobytes():
                done.append(prefix + name)
        else:
            im.save(out, optimize=False)
            done.append(prefix + name)
    return done


def rewrite(text, prefix):
    return STRIP.sub(lambda m: "strip=" + prefix + m.group(1), text)
