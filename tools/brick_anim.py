#!/usr/bin/env python3
"""CTRL Brick's character animation, cut from the user's pictures (art/src/, 1024 x 1536 on green): frame1 and frame1_1..1_6 (the
builder standing, smug to worried), frame2 (scared, hands on the head) and frame3 (only the hard hat and hands over the wall).

The wall grows one brick at a time in front of the character (each brick appears whole: the user, 2026-12-05), so the BRICK knob
gives a step 0..BRICKS (STEPS = 1 per brick); the engine (src/engine/plugin.c pictures()) turns it into one frame per layer, and the page stacks
the layers, back to front:

  pose     art/anim_pose.png   frames: 0 nothing, 1..7 the standing poses (frame1, frame1_1 .. frame1_6, spread over 0..MID-1
                               bricks: POSE_AT), 8 scared. (With STEPS = 2, 1.0.1-1.0.2: 8..13 in-betweens, a half dissolve of each
                               standing pose into the next on the half step before the change, and 14 scared.) (frame2: only above its wall, which the brick rows always cover then)
  rows     art/anim_row01..13  one strip per brick row, bottom row first; frame j = the row's first j bricks (blank
                               frames after: ROW_FRAMES). The bricks are frame3's wall. Row 13 (the top) is row 11's bricks one
                               row higher: frame3's own top row has the hands over it, so it only comes in with the last brick (top)
  top      art/anim_top.png    frames: 0 nothing, 1 frame3 above row 12 (the top row, the hard hat, the hands): the last brick

So 0 bricks is frame1, MID (7 full rows, the knob's middle) frame2 over frame3's wall, and BRICKS frame3.
The standing poses are scaled and moved to frame1's height, top and body centre (POSE_FIT), so a change of pose does not jump; the
user's frame1_1..1_6 are drawn wider than frame1 (head and chest 18..38 % wider at the same height), so each is also narrowed to
frame1's head and chest width (POSE_WIDTHS), so none looks stretched.
Everything is cut AFTER scaling to the page size, on whole pixels, so the layers tile with no seams.
"""
import os
import sys

from PIL import Image, ImageChops, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "src")
W, H = 100, 150                       # on the page: 1/4 of 1.2.0's 400 x 600 (the user, 2026-12-09: 1/8, then twice that; the pictures are 1024 x 1536)
S = W / 1024.0

# frame3's brick rows, bottom row first: the y of each row's top outline (the band of a row runs from its top outline down to the
# next row's, so the mortar under a brick is that brick's), and the x where each brick's right outline ends (the joints)
ROW_TOP = [1413, 1316, 1220, 1123, 1026, 930, 833, 735, 639, 541, 444, 346]
JOINTS = [
    [322, 518, 719], [215, 422, 622, 825], [323, 518, 719], [214, 422, 620, 824], [324, 519, 719], [215, 421, 619],
    [323, 520, 719], [215, 423, 619, 824], [323, 519, 720], [219, 424, 620], [326, 522, 720], [223, 424, 626],
]
ROWS = len(ROW_TOP) + 1               # + row 13, a copy of row 11
COPY_OF = 10                          # row 13 = row 11 (index 10)
FRAME2_CUT = 857                      # frame2's character ends here (its own wall starts)
FADE = 0.5                            # a brick's half step: this opaque

BRICKS_IN = [len(j) + 1 for j in JOINTS] + [len(JOINTS[COPY_OF]) + 1]
BRICKS = sum(BRICKS_IN)               # 55
MID = sum(BRICKS_IN[:7])              # 30: frame2 = seven full rows
STEPS = 1                             # steps per brick (1.0.1-1.0.2: 2, each brick faded in over two)
# MPC draws a display strip wider than it is tall as the whole picture shrunk into the box, not frame by frame (found on the
# device, 2026-12-05): every strip must be taller than wide, so the row and top strips get blank frames after their own
ROW_FRAMES = 14                       # every row strip (its own n + 1 frames, then blanks: the 9 px rows need 14 to stay taller than 100 px)
TOP_FRAMES = 4                        # the top strip (2, then blanks)
STANDING = ["frame1.png"] + ["frame1_%d.png" % i for i in range(1, 7)]
POSE_AT = [round(MID * k / len(STANDING)) for k in range(len(STANDING))]   # the count each standing pose starts at
TWEEN0 = len(STANDING) + 1            # pose frame of the first in-between
TWEENS = STEPS == 2                   # in-betweens only with half steps: a whole count held on one would show a ghost
SCARED = TWEEN0 + (len(STANDING) - 1 if TWEENS else 0)   # pose frame of frame2
# frame1's measured top, bottom and body centre (x, below the chest) in its own 1024 x 1536 picture: the poses are fitted to these
POSE_FIT = (9, 1514, 515)
# frame1's width across the head (15 % down from its top) and the chest (35 %): the poses are narrowed to these
POSE_WIDTHS = (480, 392)


def key_green(im):
    """frame on green -> RGBA: alpha from how much greener than red/blue a pixel is; the green spill taken out of the edges
    (green is never more than the larger of red and blue: the character and the bricks have no green in them)."""
    r, g, b = im.convert("RGB").split()
    rb = ImageChops.lighter(r, b)
    green = ImageChops.subtract(g, rb)                                  # 0 on the art, ~220 on the background
    a = green.point(lambda v: 255 if v < 40 else 0 if v > 150 else int(255 * (150 - v) / 110))
    g = ImageChops.darker(g, rb)
    return Image.merge("RGBA", (r, g, b, a))


def despeckle(im):
    """drop the stray specks the keying leaves in the green (a mask opened by 7 px, grown back by 15 px, keeps the character's edges)"""
    a = im.split()[3]
    solid = a.point(lambda v: 255 if v > 128 else 0).filter(ImageFilter.MinFilter(7)).filter(ImageFilter.MaxFilter(7))
    keep = solid.filter(ImageFilter.MaxFilter(15))
    im.putalpha(ImageChops.multiply(a, keep))
    return im


def measure(im):
    """(top, bottom, body centre x) of a keyed standing pose"""
    a = im.split()[3].point(lambda v: 1 if v > 128 else 0)
    w, h = a.size
    px = a.load()
    rows = [sum(px[x, y] for x in range(0, w, 2)) for y in range(h)]
    ys = [y for y in range(h) if rows[y] > 15]
    top, bot = ys[0], ys[-1]
    s = n = 0
    for y in range(top + 600, bot - 200, 3):
        for x in range(0, w, 2):
            if px[x, y]:
                s += x
                n += 1
    return top, bot, s / n


def widths(im, top, bot):
    """the character's width across the head and the chest (as POSE_WIDTHS)"""
    a = im.split()[3].point(lambda v: 255 if v > 128 else 0)
    out = []
    for f in (0.15, 0.35):
        y = int(top + (bot - top) * f)
        xs = [x for x in range(0, a.width, 2) if a.getpixel((x, y))]
        out.append(xs[-1] - xs[0])
    return out


def fit(im):
    """scale and move a standing pose onto frame1's height, top, body centre and head and chest width"""
    top, bot, cx = measure(im)
    ft, fb, fcx = POSE_FIT
    ky = (fb - ft) / float(bot - top)
    kx = sum(t / float(w) for t, w in zip(POSE_WIDTHS, widths(im, top, bot))) / len(POSE_WIDTHS)
    big = im.resize((round(im.width * kx), round(im.height * ky)), Image.LANCZOS)
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    out.paste(big, (round(fcx - cx * kx), round(ft - top * ky)), big)
    return out


def dissolve(a, b, t=0.5):
    """a half dissolve of two poses (premultiplied, so no dark fringe where only one of them is)"""
    return Image.blend(a.convert("RGBa"), b.convert("RGBa"), t).convert("RGBA")


def load(name):
    return key_green(Image.open(os.path.join(SRC, name)))


def small(im):
    return im.resize((W, H), Image.LANCZOS)


def sy(y):
    return int(round(y * S))


def bands():
    """(top, bottom) on the page of every row band, bottom row first; row 13 sits on row 12 with row 11's height."""
    tops = [sy(t - 2) for t in ROW_TOP]
    out = []
    for k, t in enumerate(tops):
        out.append((t, H if k == 0 else tops[k - 1]))
    h11 = out[COPY_OF][1] - out[COPY_OF][0]
    out.append((out[-1][0] - h11, out[-1][0]))
    return out


def faded(im, k):
    out = im.copy()
    out.putalpha(im.split()[3].point(lambda v: int(v * k)))
    return out


def build():
    """{file name: list of frames (PIL RGBA)} for every layer; each layer's frames share one size."""
    blank = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    poses = [blank]
    for i, name in enumerate(STANDING):
        im = despeckle(load(name))
        poses.append(small(im if i == 0 else fit(im)))
    f2 = load("frame2.png")
    f2.paste((0, 0, 0, 0), (0, FRAME2_CUT, f2.width, f2.height))
    scared = small(f2)
    if TWEENS:
        poses += [dissolve(poses[1 + k], poses[2 + k]) for k in range(len(STANDING) - 1)]
    poses.append(scared)
    out = {"anim_pose.png": poses}
    wall = small(load("frame3.png"))

    bs = bands()
    for k in range(ROWS):
        src_k = COPY_OF if k == ROWS - 1 else k
        t, b = bs[src_k]
        band = wall.crop((0, t, W, b))
        cuts = [0] + [int(round(x * S)) for x in JOINTS[src_k]] + [W]
        frames = []
        for j in range(len(cuts)):                                     # j bricks: 0 .. all, and each with the next half in
            f = Image.new("RGBA", band.size, (0, 0, 0, 0))
            if j:
                f.paste(band.crop((0, 0, cuts[j], band.height)), (0, 0))
            frames.append(f)
            if STEPS == 2 and j + 1 < len(cuts):
                g = f.copy()
                g.alpha_composite(faded(band.crop((cuts[j], 0, cuts[j + 1], band.height)), FADE), (cuts[j], 0))
                frames.append(g)
        frames += [Image.new("RGBA", band.size, (0, 0, 0, 0))] * (ROW_FRAMES - len(frames))
        out["anim_row%02d.png" % (k + 1)] = frames
    top_h = bs[len(ROW_TOP) - 1][0]                                   # down to where row 12's band starts
    out["anim_top.png"] = [Image.new("RGBA", (W, top_h), (0, 0, 0, 0)), wall.crop((0, 0, W, top_h))] + \
        [Image.new("RGBA", (W, top_h), (0, 0, 0, 0))] * (TOP_FRAMES - 2)
    return out


def layer_boxes():
    """(file, x, y, w, h, frames) of every layer inside the W x H picture, back to front (gen_layout.py places them)."""
    bs = bands()
    out = [("anim_pose.png", 0, 0, W, H, SCARED + 1)]
    for k in range(ROWS):
        t, b = bs[k]
        out.append(("anim_row%02d.png" % (k + 1), 0, t, W, b - t, ROW_FRAMES))
    out.append(("anim_top.png", 0, 0, W, bs[len(ROW_TOP) - 1][0], TOP_FRAMES))
    return out


def pose_for(count, half=0):
    """the pose frame at a count; at the count (with STEPS = 2: the half step) just before a change of pose, the in-between"""
    if count >= BRICKS:
        return 0
    if count >= MID:
        return SCARED
    k = max(k for k in range(len(STANDING)) if POSE_AT[k] <= count)
    if TWEENS and half and k + 1 < len(STANDING) and count + 1 == POSE_AT[k + 1]:
        return TWEEN0 + k
    return 1 + k


def frames_for(step):
    """The frame of every layer (layer_boxes() order) for a step 0..STEPS * BRICKS: the same rule as plugin.c pictures()."""
    count, half = divmod(step, STEPS)
    rows, left = [], count
    for k in range(ROWS):
        n = max(0, min(left, BRICKS_IN[k]))
        f = STEPS * n + (1 if half and 0 <= left < BRICKS_IN[k] else 0)
        rows.append(0 if count >= BRICKS and k == ROWS - 1 else f)
        left -= BRICKS_IN[k]
    return [pose_for(count, half)] + rows + [1 if count >= BRICKS else 0]


def compose(layers, step):
    """The W x H picture for a step (previews and tests)."""
    pic = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    for (name, x, y, w, h, n), f in zip(layer_boxes(), frames_for(step)):
        pic.alpha_composite(layers[name][f], (x, y))
    return pic


def check_c(path):
    """tests/run_tests.sh: src/engine/plugin.c's tables must be these (BRICKS, MID, ROW_N, POSE_AT) and tools/gen_layout.py's
    (BIG_SPLIT, BG_A_FRAMES, BG_B_FRAMES, BG_R)"""
    import re
    import gen_layout as G
    src = open(path, encoding="utf-8").read()
    want = {"BRICKS": BRICKS, "MID": MID, "TWEEN0": TWEEN0, "SCARED": SCARED, "ROW_FRAMES": ROW_FRAMES, "TOP_FRAMES": TOP_FRAMES, "BIG_SPLIT": G.BIG_SPLIT, "BG_A_FRAMES": G.BG_A_FRAMES, "BG_B_FRAMES": G.BG_B_FRAMES}
    bad = []
    for k, v in want.items():
        m = re.search(r"#define %s (\d+)" % k, src)
        if not m or int(m.group(1)) != v:
            bad.append("%s is %s in plugin.c, %d here" % (k, m.group(1) if m else "missing", v))
    for name, arr in (("ROW_N", BRICKS_IN), ("POSE_AT", POSE_AT)):
        m = re.search(r"%s\[\w*\] = \{([^}]*)\}" % name, src)
        got = [int(x) for x in m.group(1).split(",")] if m else None
        if got != arr:
            bad.append("%s is %s in plugin.c, %s here" % (name, got, arr))
    m = re.search(r"#define BG_R ([0-9.]+)", src)
    if not m or abs(float(m.group(1)) - G.BG_R) > 1e-9:
        bad.append("BG_R is %s in plugin.c, %r here" % (m.group(1) if m else "missing", G.BG_R))
    if bad:
        sys.exit("plugin.c and the art disagree: " + "; ".join(bad))
    print("plugin.c's picture tables match the art (%d bricks)" % BRICKS)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check-c"]:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        check_c(sys.argv[2])
        sys.exit(0)
    L = build()
    print("bricks %d, mid %d, rows %s, poses at %s" % (BRICKS, MID, BRICKS_IN, POSE_AT))
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    for st in range(0, STEPS * BRICKS + 1):
        bg = Image.new("RGBA", (W, H), (8, 12, 40, 255))
        bg.alpha_composite(compose(L, st))
        bg.save(os.path.join(out, "step_%03d.png" % st))
