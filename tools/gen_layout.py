#!/usr/bin/env python3
"""Generate layout.conf (the MPC touchscreen pages) and skin.css (the renderer's colours) so every coordinate and colour lives
in one place. The house style, from CTRL MixBus:

    tools/gen_layout.py           write layout.conf and skin.css
    tools/gen_layout.py --check   exit 1 if either is out of date

Rules every page follows:
  * up to three columns of controls stacked VERTICALLY, because the Q-Links are a vertical column of four: one column on the
    screen = one Q-Link bank (A, B, C), top control = Q-Link 1 ... fourth = Q-Link 4 (the page's `qlinks` line);
  * every ON/OFF switch is a TAP toggle, touchscreen only (house style since 2026-11-10): a tap turns it on or off, it is never on
    a Q-Link (its place in the page's `qlinks` line is "-"); since 2026-11-12 a rounded square button reading ON: on = the stage
    processes (bright, white letters), off = bypassed (dimmed), art/switch_*.png (tools/gen_switch_art.py); its parameter
    is a SW ("_on") in src/engine/params.def;
  * the IN and OUT meters stand side by side at the far LEFT (meters()), so both stay visible while MPC's Q-Link overlay covers
    the right of the screen, with their dB numbers under them;
  * column titles are centred over the controls, with no line under them (skin.css hides the renderer's frame rule); knobs are the filmstrips in art/ (r=35: the strips' 78 px frames at their own
    size); a knob with no value ring (balance, pan) uses KNOB_PLAIN;
  * control NAMES are the page's own text (knob(), switch(): ns=0 and a text line), saying only what the control does ("THRESHOLD");
    MPC's own name label would show the VST parameter's name ("Comp Thresh"), which stays the parameter's name for MPC's Q-Link and
    automation lists and the OLED screens (house rule since 2026-11-11, from CTRL Giant);
  * colours: tools/palette.py, written here as the theme_* lines and skin.css (art_css=).
Page pictures: with PAGE_ART empty (the template's start), the layout draws the column boxes and titles itself. For the look of
CTRL MixBus's pages (shadowed panels, titles baked in), draw art/page_<tab>.png, 1280 x 628 each, from the examples in docs/style/,
and list them in PAGE_ART: the layout then draws no boxes or titles of its own.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import palette as P  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "layout.conf")
CSS = os.path.join(ROOT, "skin.css")

# plugin area: x 0..1280, y 86..714 (tools/shadow_skin.py: Y_OFF = 86, H = 628)
TOP, BOT = 86, 714
METER_W, METER_H, METER_S_H = 36, 540, 520      # must equal tools/gen_meter_strip.py
METER_CY = 392                                  # 122..662: the "IN"/"OUT" label above, the dB number below
READOUT_INT_W, READOUT_DEC_W, READOUT_H = 44, 42, 22   # must equal tools/gen_readout_strip.py
READOUT_INT_FRAMES, READOUT_DEC_FRAMES = 87, 11        # src/ctrl/ctrl_readout.h
READOUT_CY = 682                                # under the full-height meters
STRIP_FRAMES = 21                               # CTRL_METER_FRAMES (src/ctrl/ctrl_meter.h)

COL_W, COL_Y, COL_H = 336, 96, 608
COL_X_METERS = (200, 552, 904)                  # a page with meters(): they take x 12..182 at the left
COL_X_PLAIN = (120, 472, 824)                   # a page without side meters: the three columns centred
BODY_Y = 144                                    # below the frame title rule
TITLE_CY = COL_Y + 20                           # a column title, centred on the column
PAGE_ART = {}                                   # e.g. {"MAIN": "art/page_main.png"}: see the docstring
R = 35                                          # knob radius: 2R + 8 = 78, the size of the knob strips' frames
KNOB_STRIP = "art/knob_strip.png"               # the house knob (value ring), 128 frames
KNOB_FRAMES = 128
SW_W, SW_H = 60, 60                             # a switch (tap toggle) picture = tools/gen_switch_art.py W, H; its name below it
SW_CY = 30                                      # its centre below the top of its place in a column (where the old slider's was)
# control names are the page's own text, placed and sized as MPC's own name label was (mpc-vst-plugins shadow_skin.py: the knob's
# name box starts KNOB_NAME_Y below the knob box's top, NAME_H tall, 17 px; a switch's NAME_H box 4 px below the picture, 15 px)
NAME_H, KNOB_NAME_Y, KNOB_NAME_PX = 20, 2 * R + 5 + 2, 17
SW_NAME_DY, SW_NAME_PX = SW_H // 2 + 4 + NAME_H // 2, 15
ART_LABEL = "ff00ff"                            # the label magenta of the page pictures (docs/style/), for text drawn over them
KNOB_PLAIN = "art/knob_plain_strip.png"         # the house knob without the value ring (balance, pan), 128 frames
KNOB_CENTER = "art/knob_center_strip.png"       # the house knob with a centre-origin ring (an EQ band, a pan): a dot at 12 o'clock,
                                                # an arc growing left or right of it (tools/gen_knob_dots.py: since 2026-11-29 the user's dot ring, a line at 12 o'clock), 128 frames

# side meters: IN pair, then OUT pair, at the far left
IN_CX, OUT_CX = 50, 144                         # pair centres; bars 20 px either side


def theme():
    """The renderer's colour variables (tools/html_art.py THEME; shadow_skin.py's Python-drawn parts read the same lines)."""
    t = {"bg": P.BG, "panel": P.BG, "line": P.BORDER, "ink": P.TEXT, "ink_dim": P.TEXT, "ink_faint": P.TEXT,
         "accent": P.TEXT, "accent_hi": P.TEXT, "knob_face": P.KNOB, "knob_ring": P.GRID, "knob_dot": P.POINTER,
         "lcd": P.OPTION, "box": P.OPTION, "seg_active": P.BTN_ON, "seg_inactive": P.BTN_OFF, "seg_active_tx": P.BTN_ON_TEXT,
         "btn_on": P.BTN_PRESS}   # (the flat, rounded buttons and menus of 2026-11-12: tools/palette.py BTN_*, OPTION)
    # (2026-11-13, house style from CTRL Giant) MPC rings the Q-Link column in use: one rectangle per column; tools/skin_post.py
    # sizes them (tools/qlink_rings.py)
    return ["theme_%s=%s" % kv for kv in t.items()] + ["art_css=skin.css", "qlink_bounds=column"]


def css():
    return ("/* generated by tools/gen_layout.py from tools/palette.py -- edit those, not this file.\n"
            " * Loaded after the renderer's default.css (layout art_css=): colours the parts the theme_* lines do not reach. */\n"
            ".slider-well { fill: #%s; stroke: #%s; stroke-width: 1; }\n"
            ".slider-fill { fill: #%s; }\n"
            ".slider-thumb { fill: #%s; stroke: #%s; stroke-width: 1.5; }\n"
            ".knob-pointer, .knob-arc { stroke: #%s; }\n"
            ".text { fill: #%s; }\n"
            ".frame-rule { display: none; }\n"
            "/* buttons and menus (the user's calls, 2026-11-12, from CTRL Giant): flat, no sheen or shadow; every button rounded; a button\n"
            " * not selected (fill BTN_OFF) has slightly darker letters, a selected one and a trigger button white letters; a menu's\n"
            " * options OPTION on the panel's BG, set apart by the gaps, the panel outlined; a closed menu (and a readout) a rounded\n"
            " * dark box, no border */\n"
            ":root { --sheen: 0; --shadow: none; }\n"
            ".seg-sheen, .button-sheen { display: none; }\n"
            ".seg-bg { rx: %dpx; ry: %dpx; }\n"
            ".seg[style*=\"--fill:#%s\"] .seg-tx { fill: #%s; }\n"
            ".button-tx { fill: #%s; }\n"
            ".tile { fill: #%s; }\n"
            ".tile-border { stroke: #%s; }\n"
            ".box { stroke: none; rx: %dpx; ry: %dpx; }\n") % (P.WELL, P.BORDER, P.KNOB, P.KNOB, P.POINTER, P.POINTER, P.TEXT,
                                                                P.BTN_RADIUS, P.BTN_RADIUS, P.BTN_OFF, P.BTN_OFF_TEXT, P.BTN_ON_TEXT, P.BG,
                                                                P.BORDER, P.BTN_RADIUS, P.BTN_RADIUS)


def tab(name):
    """A page header and, with PAGE_ART, its background picture (drawn first, so everything else is on top of it)."""
    L = ["[tab %s]" % name]
    if PAGE_ART:
        L.append("art file=%s fit=stretch" % PAGE_ART[name])
    return L


def label(cx, cy, text):
    """Static text, unless the page picture already has it."""
    return [] if PAGE_ART else ['text cx=%d cy=%d label="%s"' % (cx, cy, text)]


def frame(x, title):
    """A column box; its title is a separate centred text line (the renderer draws frame titles left-aligned).
    Nothing with PAGE_ART: the page picture has the boxes and titles."""
    if PAGE_ART:
        return []
    L = ['frame x=%d y=%d w=%d h=%d title=""' % (x, COL_Y, COL_W, COL_H)]
    if title:
        L.append('text cx=%d cy=%d label="%s" size=2 weight=700 spacing=1' % (x + COL_W // 2, TITLE_CY, title))
    return L


def knob(cx, cy, key, label, strip=KNOB_STRIP, when=None):
    """A knob and its name. The name is the page's own text, not MPC's (ns=0): MPC's name label shows the VST parameter's name
    ("Comp Thresh"), the page shows only what the knob does ("THRESHOLD"), as CTRL Giant does (house rule, 2026-11-11). The
    parameter keeps its full name for MPC's Q-Link and automation lists and the OLED screens. vy= keeps the value box where it
    was under MPC's name. when=: the name follows the knob's mode."""
    wh = " when=%s" % when if when else ""
    return ['knob cx=%d cy=%d r=%d label="%s" key=%s strip=%s frames=%d ns=0 vy=%d%s' % (cx, cy, R, label, key, strip, KNOB_FRAMES,
                                                                                       NAME_H + 2, wh),
            'text cx=%d cy=%d label="%s" size=%g weight=600%s' % (cx, cy - (2 * R + 10) // 2 + KNOB_NAME_Y + NAME_H // 2, label,
                                                                   KNOB_NAME_PX / 10, wh)]


def switch(cx, top, key, label, when=None):
    """An ON/OFF switch: a tap toggle (touchscreen only: leave its place in the page's qlinks line as "-"), its name the page's
    own text, as knob()'s."""
    wh = " when=%s" % when if when else ""
    cy = top + SW_CY
    return ['toggle cx=%d cy=%d w=%d h=%d label="%s" key=%s img=art/switch_off.png img_on=art/switch_on.png ns=0%s' % (
        cx, cy, SW_W, SW_H, label, key, wh),
            'text cx=%d cy=%d label="%s" size=%g weight=600%s' % (cx, cy + SW_NAME_DY, label, SW_NAME_PX / 10, wh)]


def readout(cx, cy, key):
    """The dB number centred on cx: the whole-dB strip (right-aligned) and the tenth + "dB" strip (left-aligned) side by side."""
    left = cx - (READOUT_INT_W + READOUT_DEC_W) // 2
    return ["meter cx=%d cy=%d w=%d h=%d key=%s_db_i strip=art/readout_int.png frames=%d"
            % (left + READOUT_INT_W // 2, cy, READOUT_INT_W, READOUT_H, key, READOUT_INT_FRAMES),
            "meter cx=%d cy=%d w=%d h=%d key=%s_db_t strip=art/readout_dec.png frames=%d"
            % (left + READOUT_INT_W + READOUT_DEC_W // 2, cy, READOUT_DEC_W, READOUT_H, key, READOUT_DEC_FRAMES)]


def meters(inp="in"):
    """Input pair and output pair side by side at the far left, full height; their dB numbers below.
    inp: the input meter's key stem (params.def m_<inp>_l/r and <inp>_db_i/t): "in" by default; a page can show its own input
    tap instead (CTRL MixBus: "fin" on its FILTER page, the level that reaches the filters)."""
    L = []
    for pcx, keys in ((IN_CX, ("m_%s_l" % inp, "m_%s_r" % inp)), (OUT_CX, ("m_out_l", "m_out_r"))):
        for dx, key in zip((-20, 20), keys):
            L.append("meter cx=%d cy=%d w=%d h=%d key=%s strip=art/meter.png frames=%d" % (pcx + dx, METER_CY, METER_W, METER_H, key, STRIP_FRAMES))
    # always drawn (the page pictures have no labels over these meters), in the pictures' label colour when there are pictures
    for cx, t in ((IN_CX, "IN"), (OUT_CX, "OUT")):
        L.append('text cx=%d cy=104 label="%s"%s' % (cx, t, " color=%s" % ART_LABEL if PAGE_ART else ""))
    L += readout(IN_CX, READOUT_CY, inp) + readout(OUT_CX, READOUT_CY, "out")
    return L


def stack(cx, placed):
    """placed: [(top, item)] with item ('knob', key, label[, strip]) | ('sw', key, label) | ('enum', key, sw, sh).
    A knob's touch box is 136 px tall (ring + name + value text), a switch's less: a pitch of 138 fits four in a
    column (even(BODY_Y, 138, ...))."""
    L = []
    for top, it in placed:
        if it[0] == "knob":
            L += knob(cx, top + 39, it[1], it[2], *it[3:])           # box = cy-39 .. cy+97
        elif it[0] == "sw":
            L += switch(cx, top, it[1], it[2])
        elif it[0] == "enum":
            L.append("enum_h cx=%d cy=%d sw=%d sh=%d key=%s" % (cx, top + it[3] // 2, it[2], it[3], it[1]))
    return L


def even(first_top, pitch, items):
    return list(zip([first_top + i * pitch for i in range(len(items))], items))


def build():
    L = ["# generated by tools/gen_layout.py -- edit that, not this file"] + theme()

    # ---------------------------------------------------------------- MAIN: the CTRL standard page
    # IN/OUT meters at the far left | the standard column (input gain, bass width, output) | the plugin's own two columns.
    cols = COL_X_METERS
    cxs = [x + COL_W // 2 for x in cols]
    L += tab("MAIN")
    L += frame(cols[0], "MIX")
    L += stack(cxs[0], even(BODY_Y, 138, [("knob", "in_gain", "IN GAIN"), ("knob", "bm_freq", "BASS FREQ"), ("sw", "bm_on", "BASS WIDTH ON/OFF"),
                                          ("knob", "out_gain", "OUTPUT")]))
    # the second and third columns are the plugin's own: up to four controls each (Q-Link banks B and C), e.g.
    #   L += stack(cxs[1], even(BODY_Y, 138, [("knob", "drive", "DRIVE"), ("sw", "drive_on", "DRIVE ON/OFF")]))
    # more controls than that go on a page of their own: L += tab("NAME") ... (COL_X_PLAIN without the side meters)
    L += frame(cols[1], "EFFECT")
    L += frame(cols[2], "EFFECT")
    L += meters()
    # the page's Q-Links, column by column (four per column, "-" = none): bank A = the standard column, B and C = the plugin's
    # a switch is touchscreen only: "-" in its place (here BASS WIDTH ON/OFF, Q-Link 3)
    L.append('qlinks "MAIN" = in_gain,bm_freq,-,out_gain,-,-,-,-,-,-,-,-')
    return "\n".join(narrow_popup(x) for x in L) + "\n"


POP_PAD = 6                                     # the renderer's padding round a menu's options (shadow_skin.py POP_PAD)


def narrow_popup(line):
    """A plain menu (no groups) opens no wider than its field (the user's call, 2026-11-12, from CTRL Giant): one column of options
    the field's width less the list's padding."""
    if not line.startswith("popup ") or " groups=" in line or " cw=" in line:
        return line
    w = int(re.search(r" w=(\d+)", line).group(1))
    return re.sub(r" cols=\d+", "", line) + " cw=%d cols=1" % (w - 2 * POP_PAD)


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
