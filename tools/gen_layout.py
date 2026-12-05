#!/usr/bin/env python3
"""Generate layout.conf (the MPC touchscreen pages) and skin.css for CTRL Brick, and hold the pages' geometry (tools/gen_brick_art.py
draws the pictures from the same numbers).

    tools/gen_layout.py           write layout.conf and skin.css
    tools/gen_layout.py --check   exit 1 if either is out of date

CTRL Brick's pages are the user's own design (2026-12-04/05), in its own cartoon look:

  BRICK    (one Q-Link bank: BRICK, INPUT, COLOR, OUTPUT)
           far left the IN meter, far right the OUT meter (stereo pairs, their dB numbers under them); the big BRICK knob (two
           display strips, bigknob_a/b, and an invisible knob on them for touch and the Q-Link), the character in the middle
           (tools/brick_anim.py), INPUT, COLOR and OUTPUT stacked on the right, each its own cartoon knob
  UTILITY  both meters at the far left; three banks as every CTRL plugin: UTILITY (left: its knobs and buttons, none yet), DSP
           (middle: DSP LOAD, DSP PEAK, OVERLOADS, BUILD, RESET PEAK), ABOUT (right: the name, credit and version; no SKIN menu)

Behind everything on both pages: the dark blue page, then two full-page rainbow layers (bg_a, bg_b) whose opacities the engine sets
from COLOR: together ~70 shades from the dark blue to the bright rainbow out of BG_A_FRAMES + BG_B_FRAMES pictures (plugin.c
bg_frames()). MPC draws those layers over the layout's own text, so every name, title and panel is a picture of its own (lbl_*,
panel_*: two identical frames on the "lbl" parameter, always 0) placed after them, and every knob value is a picture strip the
engine sets (kv_*), outlined white text right on the rainbow.

Draw order is file order.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import palette as P  # noqa: E402
import brick_anim as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "layout.conf")
CSS = os.path.join(ROOT, "skin.css")

QLINK_RINGS = False                              # no Q-Link ring on any page, to keep the pages clean (the user, 2026-12-05):
                                                 # tools/skin_post.py skips qlink_rings.py
# plugin area: x 0..1280, y 86..714 (tools/shadow_skin.py: Y_OFF = 86, H = 628); the pictures' y = layout y - TOP
TOP, PAGE_W, PAGE_H = 86, 1280, 628
# the background: layer A's opacity 1 - BG_R^i (i < BG_A_FRAMES - 1; the last frame opaque), layer B's 1 - BG_R^(j / BG_B_FRAMES):
# together 1 - BG_R^(i + j / BG_B_FRAMES), steps of under 5 % (src/engine/plugin.c bg_frames())
BG_A_FRAMES, BG_B_FRAMES = 8, 10
BG_R = round(0.03 ** (1.0 / (BG_A_FRAMES - 1)), 6)

# ---- the BRICK page
# the knobs stand centred between the meters and the character (the user, 2026-12-05): frame1's character spans CHAR_X of the
# animation picture (A.W wide, measured); the IN pair's bars end at x 64, the OUT pair's start at 1216 (MAIN_METERS, BAR_*)
CHAR_X = (53, 347)
BIG_CY, BIG = 392, 300                           # the BRICK knob (tools/brick_knobs.py BIG)
BIG_TITLE_CY = 196
BIG_VALUE_CY, BIG_VALUE_W, BIG_VALUE_H = 586, 240, 48
BIG_SPLIT = 28                                   # bigknob_a = counts 0..27, bigknob_b = 28..55 (frame 0 of each = nothing)
TOUCH_R = 59                                     # the touch knob over it: the largest a knob strip can be (128 frames, 16384 px)
ANIM_CX, ANIM_CY = 640, 400                      # the character, A.W x A.H
R = 45                                           # the right-hand knobs: r=45 (tools/brick_knobs.py SMALL = 2R + 10)
KNOB_CYS = (178, 388, 598)
NAME_DY, NAME_W, NAME_H = 63, 160, 36            # a knob's name, below the knob
VALUE_DY, VALUE_H = 94, 34                       # its value, below the name
KV_INT_W, KV_DEC_W, KV_PCT_W = 64, 78, 150       # a gain value: the whole dB right-aligned, ".1 dB" left-aligned after it
KV_PAD, RD_PAD = 6, 5                            # each text strip keeps this much clear for its outline: the pair overlaps by twice
KV_JOIN_DX, RD_JOIN_DX = -14, -8                 # where the two halves meet, from the centre (so "+3.0 dB" reads centred)
RIGHT = (("in_gain", "INPUT", "art/knob_input.png", "kv_in"), ("color", "COLOR", "art/knob_color.png", "kv_color"),
         ("out_gain", "OUTPUT", "art/knob_output.png", "kv_out"))

# ---- the meters: a stereo pair of bars, its name above, its dB number (the peak, held 1 s) below
BAR_W, BAR_H, BAR_CY, BAR_GAP = 24, 466, 402, 4  # tools/gen_brick_art.py meter()
METER_FRAMES = 21                                # CTRL_METER_FRAMES (src/ctrl/ctrl_meter.h)
MLBL_CY, MLBL_W, MLBL_H = 144, 76, 34
RD_CY, RD_INT_W, RD_DEC_W, RD_H = 668, 40, 36, 26
RD_INT_FRAMES, RD_DEC_FRAMES = 87, 11            # src/ctrl/ctrl_readout.h
MAIN_METERS = (("in", 38), ("out", PAGE_W - 38))
_IN_RIGHT = MAIN_METERS[0][1] + (BAR_W + BAR_GAP) // 2 + BAR_W // 2
_OUT_LEFT = MAIN_METERS[1][1] - (BAR_W + BAR_GAP) // 2 - BAR_W // 2
BIG_CX = (_IN_RIGHT + ANIM_CX - A.W // 2 + CHAR_X[0]) // 2
KNOB_CX = (ANIM_CX - A.W // 2 + CHAR_X[1] + _OUT_LEFT) // 2
UT_METERS = (("in", 38), ("out", 114))

# ---- the UTILITY page: three banks
BANK_X, BANK_W, BANK_GAP, BANK_Y, BANK_H = 166, 362, 10, 100, 608
BANKS = ("MIX", "DSP", "ABOUT")                  # (1.0.5: the left bank MIX, the user's spec)
MIX_KNOBS = (("dry_wet", "DRY/WET", "art/knob_input.png", "kv_mix"), ("post_out", "OUTPUT", "art/knob_output.png", "kv_pout"))
MIX_CYS = (232, 482)
DSP_NAMES = (("DSP LOAD", "dsp_load"), ("DSP PEAK", "dsp_peak"), ("OVERLOADS", "overloads"), ("BUILD", "build"))
DSP_NAME_CY0, DSP_PITCH, DSP_FIELD_DY, DSP_FIELD_W, DSP_FIELD_H = 178, 104, 38, 250, 40
RESET_CY, RESET_W, RESET_H = 640, 170, 44


def bank_x(i):
    return BANK_X + i * (BANK_W + BANK_GAP)


def bank_cx(i):
    return bank_x(i) + BANK_W // 2


def labels():
    """every static picture: (file, tab, cx, cy, w, h) -- tools/gen_brick_art.py draws them, by file name"""
    L = [("lbl_brick.png", "BRICK", BIG_CX, BIG_TITLE_CY, 220, 70)]
    for cy, (key, name, strip, kv) in zip(KNOB_CYS, RIGHT):
        L.append(("lbl_%s.png" % name.lower(), "BRICK", KNOB_CX, cy + NAME_DY, NAME_W, NAME_H))
    for tab, meters in (("BRICK", MAIN_METERS), ("UTILITY", UT_METERS)):
        for stem, cx in meters:
            L.append(("lbl_%s.png" % stem, tab, cx, MLBL_CY, MLBL_W, MLBL_H))
    for i, b in enumerate(BANKS):
        L.append(("panel_%s.png" % b.lower(), "UTILITY", bank_cx(i), BANK_Y + BANK_H // 2, BANK_W, BANK_H))
    for cy, (key, name, art, kv) in zip(MIX_CYS, MIX_KNOBS):                # after the panels: on them
        L.append(("lbl_%s.png" % name.lower().replace("/", ""), "UTILITY", bank_cx(0), cy + NAME_DY, NAME_W, NAME_H))
    return L


def theme():
    t = {"bg": P.DARK, "panel": P.DARK, "line": P.INK, "ink": P.TEXT, "ink_dim": P.TEXT, "ink_faint": P.TEXT,
         "accent": P.TEXT, "accent_hi": P.TEXT, "knob_face": P.DARK, "knob_ring": P.DARK, "knob_dot": P.TEXT,
         "lcd": P.PLATE, "box": P.PLATE, "seg_active": P.PLATE, "seg_inactive": P.PLATE, "seg_active_tx": P.TEXT,
         "btn_on": P.PLATE}
    # no qlink_bounds=column: the BRICK page has one Q-Link bank, whose ring would go round the whole page
    return ["theme_%s=%s" % kv for kv in t.items()] + ["art_css=skin.css"]


def css():
    return ("/* generated by tools/gen_layout.py from tools/palette.py -- edit those, not this file. */\n"
            ".text { fill: #%s; }\n"
            ".frame-rule { display: none; }\n"
            ":root { --sheen: 0; --shadow: none; }\n"
            ".box { stroke: none; fill: none; }\n") % P.TEXT


def tall(w, h, frames):
    """frames enough for a strip of w x h frames to be taller than wide (MPC draws a wider strip whole, shrunk into its box)"""
    return max(frames, -(-w * 21 // (h * 20)))


def strip(cx, cy, w, h, key, art, frames):
    if h * frames <= w:
        sys.exit("layout: %s's strip is %d x %d: MPC needs a display strip taller than wide (add frames)" % (art, w, h * frames))
    return "meter cx=%d cy=%d w=%d h=%d key=%s strip=art/%s frames=%d" % (cx, cy, w, h, key, art, frames)


def background(mid=False):
    """the rainbow's two layers; on the BRICK page only (the user, 1.1.0), the user's midground (docs/Midbg.png: the steel pillars
    and the floor) over them, under the rest"""
    L = [strip(PAGE_W // 2, TOP + PAGE_H // 2, PAGE_W, PAGE_H, "bg_a", "bg_a.png", BG_A_FRAMES),
         strip(PAGE_W // 2, TOP + PAGE_H // 2, PAGE_W, PAGE_H, "bg_b", "bg_b.png", BG_B_FRAMES)]
    if mid:
        L.append(strip(PAGE_W // 2, TOP + PAGE_H // 2, PAGE_W, PAGE_H, "lbl", "midbg.png", tall(PAGE_W, PAGE_H, 2)))
    return L


def pictures(tab):
    return [strip(cx, cy, w, h, "lbl", f, tall(w, h, 2)) for f, t, cx, cy, w, h in labels() if t == tab]


def meters(pairs):
    L = []
    for stem, cx in pairs:
        for dx, ch in ((-(BAR_W + BAR_GAP) // 2, "l"), ((BAR_W + BAR_GAP) // 2, "r")):
            L.append(strip(cx + dx, BAR_CY, BAR_W, BAR_H, "m_%s_%s" % (stem, ch), "meter.png", METER_FRAMES))
        j = cx + RD_JOIN_DX
        L.append(strip(j - RD_INT_W // 2 + RD_PAD, RD_CY, RD_INT_W, RD_H, "%s_db_i" % stem, "rd_int.png", RD_INT_FRAMES))
        L.append(strip(j + RD_DEC_W // 2 - RD_PAD, RD_CY, RD_DEC_W, RD_H, "%s_db_t" % stem, "rd_dec.png", RD_DEC_FRAMES))
    return L


def knob_value(cx, vy, key, kv):
    """a knob's value pictures: a percentage, or a gain (whole dB + ".1 dB")"""
    if key in ("color", "dry_wet"):
        return [strip(cx, vy, KV_PCT_W, VALUE_H, kv, "kv_pct.png", 101)]
    j = cx + KV_JOIN_DX
    return [strip(j - KV_INT_W // 2 + KV_PAD, vy, KV_INT_W, VALUE_H, kv + "_i", "kv_int.png", RD_INT_FRAMES),
            strip(j + KV_DEC_W // 2 - KV_PAD, vy, KV_DEC_W, VALUE_H, kv + "_d", "kv_dec.png", RD_DEC_FRAMES)]


def page_brick():
    L = ["[tab BRICK]"] + background(mid=True)
    x0, y0 = ANIM_CX - A.W // 2, ANIM_CY - A.H // 2
    for name, x, y, w, h, n in A.layer_boxes():
        L.append(strip(x0 + x + w // 2, y0 + y + h // 2, w, h, name[:-4], name, n))
    for k in ("a", "b"):
        L.append(strip(BIG_CX, BIG_CY, BIG, BIG, "bigknob_" + k, "bigknob_%s.png" % k, BIG_SPLIT + 1))
    L += pictures("BRICK")
    L.append(strip(BIG_CX, BIG_VALUE_CY, BIG_VALUE_W, BIG_VALUE_H, "kv_brick", "kv_brick.png", A.BRICKS + 1))
    for cy, (key, name, art, kv) in zip(KNOB_CYS, RIGHT):
        L += knob_value(KNOB_CX, cy + VALUE_DY, key, kv)
    L += meters(MAIN_METERS)
    # the touchable knobs last, on top: no names or values of MPC's own (ns=0 vs=0), the pictures show them
    L.append('knob cx=%d cy=%d r=%d label="BRICK" key=brick strip=art/knob_touch.png frames=128 ns=0 vs=0' % (BIG_CX, BIG_CY, TOUCH_R))
    for cy, (key, name, art, kv) in zip(KNOB_CYS, RIGHT):
        L.append('knob cx=%d cy=%d r=%d label="%s" key=%s strip=%s frames=128 ns=0 vs=0' % (KNOB_CX, cy, R, name, key, art))
    L.append('qlinks "BRICK" = brick,in_gain,color,out_gain')
    return L


def page_utility():
    L = ["[tab UTILITY]"] + background() + pictures("UTILITY") + meters(UT_METERS)
    for cy, (key, name, art, kv) in zip(MIX_CYS, MIX_KNOBS):                  # MIX: DRY/WET, OUTPUT (Q-Link bank A)
        L += knob_value(bank_cx(0), cy + VALUE_DY, key, kv)
        L.append('knob cx=%d cy=%d r=%d label="%s" key=%s strip=%s frames=128 ns=0 vs=0' % (bank_cx(0), cy, R, name, key, art))
    cx = bank_cx(1)
    for i, (name, key) in enumerate(DSP_NAMES):
        L.append('readout cx=%d cy=%d w=%d h=%d label="%s" key=%s box=0 tsize=24 tcolor=%s' % (
            cx, DSP_NAME_CY0 + i * DSP_PITCH + DSP_FIELD_DY, DSP_FIELD_W, DSP_FIELD_H, name, key, P.TEXT))
    # RESET PEAK: one look (the house two-look rule: a trigger has no pressed picture)
    L.append('button cx=%d cy=%d w=%d h=%d label="" key=diag_rst img=art/btn_reset.png img_on=art/btn_reset.png' % (
        cx, RESET_CY, RESET_W, RESET_H))
    L.append('qlinks "UTILITY" = dry_wet,post_out,-,-,-,-,-,-,-,-,-,-')
    return L


def build():
    L = ["# generated by tools/gen_layout.py -- edit that, not this file"] + theme()
    L += page_brick() + page_utility()
    return "\n".join(L) + "\n"


def main():
    outs = {OUT: build(), CSS: css()}
    if "--check" in sys.argv:
        bad = [os.path.basename(p) for p, t in outs.items() if not os.path.exists(p) or open(p, encoding="utf-8").read() != t]
        if bad:
            sys.exit("%s out of date (run tools/gen_layout.py)" % ", ".join(bad))
        print("layout.conf, skin.css up to date")
        return
    for p, t in outs.items():
        open(p, "w", encoding="utf-8", newline="\n").write(t)
    print("wrote layout.conf, skin.css")


if __name__ == "__main__":
    main()
