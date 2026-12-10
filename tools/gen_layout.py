#!/usr/bin/env python3
"""Generate layout.conf (the MPC touchscreen pages) and skin.css for CTRL Brick, and hold the pages' geometry (tools/gen_brick_art.py
draws the pictures from the same numbers).

    tools/gen_layout.py           write layout.conf and skin.css
    tools/gen_layout.py --check   exit 1 if either is out of date

CTRL Brick's pages are the user's own design (2026-12-04/05), in its own cartoon look:

  BRICK    (one Q-Link bank: INPUT, BRICK, OUTPUT, COLOR; 1.2.1: the live waveform behind the midground)
           far left the IN meter, far right the LUF meter (stereo pairs, their numbers under them); 1.3.5: one row on the floor,
           the character (tools/brick_anim.py), INPUT, the BRICK knob (one display strip, bigknob_a, and an invisible knob on it
           for touch and the Q-Link; the overlay draws its body), OUTPUT, COLOR, each small knob its own cartoon knob
  UTILITY  both meters at the far left; three banks as every CTRL plugin: UTILITY (left: its knobs and buttons, none yet), DSP
           (middle: DSP LOAD, DSP PEAK, OVERLOADS, BUILD, RESET PEAK), ABOUT (right: the name, credit and version; no SKIN menu)

Behind everything on both pages: the full rainbow, one still picture (rainbow.png; 1.3.1, the user: COLOR shows on its own knob,
white to yellow; 1.0.x-1.2.x had two layers bg_a / bg_b whose opacities followed COLOR, from the dark blue page). MPC draws it over the layout's own text, so every name, title and panel is a picture of its own (lbl_*,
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
# 1.3.5 (the user, 2026-12-10): one row at the bottom, left to right: the character, INPUT, BRICK (centred on the page), OUTPUT,
# COLOR; the small knobs' values end level with the character's bottom, the BRICK ring's top level with theirs; no BRICK title or number.
# The BRICK knob is half 1.3.2's size (1.3.4's test), its counts in ONE strip (two strips made the waveform blink, 1.3.3/1.3.4)
ANIM_BOTTOM = 25                                 # the character's bottom above the page's (1.2.1, the user; 1.2.2: 100 x 150)
ROW_BOTTOM = TOP + PAGE_H - ANIM_BOTTOM          # layout y where the row ends
BIG = 150                                        # the BRICK knob (drawn at tools/brick_knobs.py BIG, shown at this size)
BIG_TICK_R = 72                                  # its ticks' reach from the centre at this size (141 of 300, with the outline)
BIG_RING_TOP, SMALL_RING_TOP = 2, 1              # the rings' tops in their pictures (BIG square; the small knobs' 2R + 10)
BIG_CX = PAGE_W // 2                             # its centre's y: below, from the small knobs' (the rings' tops level, the user)
BIG_SPLIT = 56                                   # bigknob_a = counts 0..55 (frame 0 = nothing); bigknob_b is no longer shown
TOUCH_R = 59                                     # the touch knob over it: the largest a knob strip can be (128 frames, 16384 px)
# ---- the live waveform (1.2.1, the user's spec 2026-12-09): CTRL Wave's stereo waveform at 16 beats, painted on the MPC screen by
# the plugin (src/live/, CTRL Wave's overlay) between the rainbow and the midground: in the midground's window, its bottom LIVE_BOTTOM
# above the page's (the floor line). tools/gen_live.py cuts out every picture in front of it (src/live/live_data.h)
LIVE_X, LIVE_Y, LIVE_R, LIVE_BOTTOM = 88, 0, 1188, 120
LIVE_W, WAVE_H = LIVE_R - LIVE_X, PAGE_H - LIVE_BOTTOM - LIVE_Y
# 1.3.5 (the user: the BRICK knob low and still smooth): the overlay's area reaches down over the floor to take in the knob's body
# and shadow; there only the body's circle is the overlay's (tools/gen_live.py), the floor round it stays the MPC's
# the page marker strips the overlay finds the page by (96 x 3, 64 frames = the instance number): at the page's top left and bottom
# right corners, on the pillars' ends. Colours differ from CTRL Wave's and CTRL EQ's, so no plugin claims another's page
TAG_W, TAG_H, TAG_CELL = 96, 3, 8
TAG_A = (0, 0)
TAG_B = (PAGE_W - TAG_W, PAGE_H - TAG_H)
TAG_SWATCH = ("8a2fb0", "2fb08a", "b0802f", "2f4fb0")
TAG_BIT1, TAG_BIT0 = "f0e6d2", "1a0f05"
R = 45                                           # the small knobs: r=45 (tools/brick_knobs.py SMALL = 2R + 10)
NAME_DY, NAME_W, NAME_H = 63, 160, 36            # a knob's name, below the knob
VALUE_DY, VALUE_H = 94, 34                       # its value, below the name
KV_INT_W, KV_DEC_W, KV_PCT_W = 64, 78, 150       # a gain value: the whole dB right-aligned, ".1 dB" left-aligned after it
KV_PAD, RD_PAD = 6, 5                            # each text strip keeps this much clear for its outline: the pair overlaps by twice
KV_JOIN_DX, RD_JOIN_DX = -14, -8                 # where the two halves meet, from the centre (so "+3.0 dB" reads centred)
VALUE_INK_BOTTOM = 30                            # the value text's outline ends this far down its VALUE_H strip (art/kv_*.png)
KNOB_CY = ROW_BOTTOM - (VALUE_DY - VALUE_H // 2 + VALUE_INK_BOTTOM)   # so the values end level with the character
BIG_CY = KNOB_CY - (R + 5 - SMALL_RING_TOP) + (BIG // 2 - BIG_RING_TOP)   # the BRICK ring's top level with the small knobs'
LIVE_H = max(WAVE_H, (BIG_CY - TOP - LIVE_Y + BIG_TICK_R + 3) // 4 * 4)
# (key, name, picture, value strip, x), left to right; the Q-Links: INPUT, BRICK, OUTPUT, COLOR (the user, 1.3.5)
KNOB_PITCH, BIG_GAP = 180, 185                   # between the small knobs; the BRICK knob's centre to its neighbours'
SMALL = (("in_gain", "INPUT", "art/knob_input.png", "kv_in", BIG_CX - BIG_GAP),
         ("out_gain", "OUTPUT", "art/knob_output.png", "kv_out", BIG_CX + BIG_GAP),
         ("color", "COLOR", "art/knob_color.png", "kv_color", BIG_CX + BIG_GAP + KNOB_PITCH))
# the character, A.W x A.H, left of INPUT, its bottom at ROW_BOTTOM; one KNOB_PITCH from INPUT: the wall and the knob pictures are
# both ~100 px wide, so the gap to INPUT is OUTPUT's to COLOR (82 px; the user, 1.3.5)
ANIM_CX = BIG_CX - BIG_GAP - KNOB_PITCH
ANIM_CY = ROW_BOTTOM - A.H + A.H // 2

# ---- the meters: a stereo pair of bars, its name above, its dB number (the peak, held 1 s) below
BAR_W, BAR_H, BAR_CY, BAR_GAP = 24, 466, 402, 4  # tools/gen_brick_art.py meter()
METER_FRAMES = 21                                # CTRL_METER_FRAMES (src/ctrl/ctrl_meter.h)
MLBL_CY, MLBL_W, MLBL_H = 144, 76, 34
RD_CY, RD_INT_W, RD_DEC_W, RD_H = 668, 40, 36, 26
RD_INT_FRAMES, RD_DEC_FRAMES = 87, 11            # src/ctrl/ctrl_readout.h
MAIN_METERS = (("in", 38), ("out", PAGE_W - 38))
_IN_RIGHT = MAIN_METERS[0][1] + (BAR_W + BAR_GAP) // 2 + BAR_W // 2
_OUT_LEFT = MAIN_METERS[1][1] - (BAR_W + BAR_GAP) // 2 - BAR_W // 2
UT_METERS = (("in", 38), ("out", 114))
# 1.2.5 (the user): the BRICK page's OUT pair is a LUF meter, its number without "dB"; 1.2.6: a stereo pair, as the OUT one was
LUF_CX = MAIN_METERS[1][1]
LUF_JOIN_DX = 4                                  # the number's halves meet here (no " dB": the pair sits further right)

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
    L = []                                                            # 1.3.5: no BRICK title
    for key, name, strip, kv, cx in SMALL:
        L.append(("lbl_%s.png" % name.lower(), "BRICK", cx, KNOB_CY + NAME_DY, NAME_W, NAME_H))
    for tab, meters in (("BRICK", MAIN_METERS), ("UTILITY", UT_METERS)):
        for stem, cx in meters:
            name = "luf" if (tab, stem) == ("BRICK", "out") else stem
            L.append(("lbl_%s.png" % name, tab, cx, MLBL_CY, MLBL_W, MLBL_H))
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
    # 1.3.1 (the user): always the full rainbow, one still picture (1.0.x-1.2.x: two layers whose opacities followed COLOR)
    L = [strip(PAGE_W // 2, TOP + PAGE_H // 2, PAGE_W, PAGE_H, "lbl", "rainbow.png", tall(PAGE_W, PAGE_H, 2))]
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


def luf_meter():
    j = LUF_CX + LUF_JOIN_DX
    bars = [strip(LUF_CX + dx, BAR_CY, BAR_W, BAR_H, key, "meter.png", METER_FRAMES)
            for dx, key in ((-(BAR_W + BAR_GAP) // 2, "m_luf"), ((BAR_W + BAR_GAP) // 2, "m_luf_r"))]
    return bars + [strip(j - RD_INT_W // 2 + RD_PAD, RD_CY, RD_INT_W, RD_H, "luf_i", "rd_int.png", RD_INT_FRAMES),
            strip(j + RD_DEC_W // 2 - RD_PAD, RD_CY, RD_DEC_W, RD_H, "luf_d", "rd_dec_lu.png", RD_DEC_FRAMES)]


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
    L.append(strip(BIG_CX, BIG_CY, BIG, BIG, "bigknob_a", "bigknob_a.png", BIG_SPLIT + 1))   # one strip (1.3.4), no number
    L += pictures("BRICK")
    for key, name, art, kv, cx in SMALL:
        L += knob_value(cx, KNOB_CY + VALUE_DY, key, kv)
    L += meters(MAIN_METERS[:1]) + luf_meter()
    # the touchable knobs last, on top: no names or values of MPC's own (ns=0 vs=0), the pictures show them
    L.append('knob cx=%d cy=%d r=%d label="BRICK" key=brick strip=art/knob_touch.png frames=128 ns=0 vs=0' % (BIG_CX, BIG_CY, TOUCH_R))
    for key, name, art, kv, cx in SMALL:
        L.append('knob cx=%d cy=%d r=%d label="%s" key=%s strip=%s frames=128 ns=0 vs=0' % (cx, KNOB_CY, R, name, key, art))
    for (x, y), art in ((TAG_A, "tag_a.png"), (TAG_B, "tag_b.png")):   # the overlay's page markers, over everything
        L.append(strip(x + TAG_W // 2, TOP + y + TAG_H // 2, TAG_W, TAG_H, "tag", art, 64))
    L.append('qlinks "BRICK" = in_gain,brick,out_gain,color')        # 1.3.5 (the user): left to right as on the page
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
