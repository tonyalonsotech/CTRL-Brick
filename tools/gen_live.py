#!/usr/bin/env python3
"""The live waveform's data (1.2.1, the user's spec 2026-12-09): what the plugin's screen overlay (src/live/, from CTRL Wave) needs
to paint the BRICK page's waveform between the rainbow and everything in front of it.

    tools/gen_live.py           write src/live/live_geom.h, live_mask.h, live_data.h and art/tag_a.png, tag_b.png
    tools/gen_live.py --check   exit 1 if any of them is out of date

The overlay copies its picture (the rainbow at the current COLOR shade, the waveform, the BRICK knob's body) into the screen
inside the live area (tools/gen_layout.py LIVE_*), except where the MPC draws something in front of it. That cut-out is worked
out here from layout.conf's BRICK page and the art: every picture's alpha over all its frames (the midground's pillars and floor,
the tick ring, the names, the values, the small knobs, the tags), except the two rainbow layers and the big knob's body
(inside BODY_R of its centre), which the overlay draws itself, turning smoothly with the knob (the user: only the ring follows the
bricks); of the big knob's pictures only the ticks are cut out (the overlay draws the body's shadow too). The MPC's own count-stepped knob pictures stay underneath, shown whenever the overlay pauses (a popup, another page).

  live_geom.h  the live area, the tags, the colours (overlay.cpp, brick_live.cpp, through theme.h)
  live_mask.h  the cut-out as runs per row, and the probe points (overlay.cpp)
  live_data.h  the rainbow's small picture, the knob cap (2x, premultiplied) and its light, shade and shadow maps (brick_live.cpp)
"""
import os
import re
import shlex
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import brick_knobs as K  # noqa: E402
import gen_brick_art as GA  # noqa: E402
import gen_layout as G  # noqa: E402
import palette as P  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIVE = os.path.join(ROOT, "src", "live")
ART = os.path.join(ROOT, "art")
SKIP = ("bg_a", "bg_b")                    # behind the waveform
SKIP_FILES = ("rainbow.png",)              # 1.3.1: the rainbow, one still picture behind the waveform
WATCH_KEYS = ("bigknob_", "kv_", "anim_", "in_gain", "color", "out_gain")   # pictures the MPC redraws as they change
WATCH_PER_BOX = 8
BODY_R = 121                               # the knob body the overlay draws (the ticks start at r 122)
KS = G.BIG / K.BIG                         # the knob on the page / as drawn (1.3.4 test: half)
BODY_PX, SHADOW_PX = round(BODY_R * KS), round(140 * KS)   # on the page
SHADOW_R = 140                             # ... and its shadow, round it up to here (between the ticks, which stay the MPC's)
CAP_SS = 2                                 # the cap's supersampling in live_data.h
ALPHA_MIN = 8                              # a picture's pixel at least this opaque is in front of the waveform
MID_ALPHA_MIN = 32                         # the midground's: fainter smudges in its art (one stood above the floor right of the
                                           # BRICK value, 1.2.7) are painted over, not cut out
PROBES, PROBE_CLEAR = 320, 4               # probe points, each this far from anything in front


def rgb_int(h):
    return int(h, 16)


def tag_strip(reversed_):
    cell, w, h = G.TAG_CELL, G.TAG_W, G.TAG_H
    sw = [P.rgb(c) for c in G.TAG_SWATCH]
    b1, b0 = P.rgb(G.TAG_BIT1), P.rgb(G.TAG_BIT0)
    out = Image.new("RGBA", (w, h * 64))
    d = ImageDraw.Draw(out)
    for inst in range(64):
        ones = 0
        for k in range(12):
            if k < 4:
                c = sw[3 - k] if reversed_ else sw[k]
            elif k < 10:
                one = (inst >> (9 - k)) & 1
                ones += one
                c = b1 if one else b0
            elif k == 10:
                c = b1 if ones & 1 else b0
            else:
                c = sw[3] if reversed_ else sw[0]
            d.rectangle((k * cell, inst * h, k * cell + cell - 1, inst * h + h - 1), fill=c + (255,))
    return out


def brick_items():
    """(key, x, y, w, h, strip path, frames) of every picture on layout.conf's BRICK page, in page pixels"""
    out, tab = [], None
    for line in open(os.path.join(ROOT, "layout.conf"), encoding="utf-8"):
        line = line.strip()
        if line.startswith("[tab "):
            tab = line[5:-1]
            continue
        if tab != "BRICK" or not (line.startswith("meter ") or line.startswith("knob ")):
            continue
        kv = dict(t.split("=", 1) for t in shlex.split(line)[1:] if "=" in t)
        cx, cy, frames = int(kv["cx"]), int(kv["cy"]) - G.TOP, int(kv["frames"])
        path = os.path.join(ROOT, kv["strip"])
        if line.startswith("meter "):
            w, h = int(kv["w"]), int(kv["h"])
        else:                                                   # a knob: its filmstrip's square frames, centred
            with Image.open(path) as im:
                w = h = im.width
        out.append((kv["key"], cx - w // 2, cy - h // 2, w, h, path, frames))
    return out


def dynamic(key, x, y, w, h):
    """a picture whose frames the overlay follows (the character, the wall, the knob values): cut out frame by frame"""
    inside = x < G.LIVE_X + G.LIVE_W and x + w > G.LIVE_X and y < G.LIVE_Y + G.LIVE_H and y + h > G.LIVE_Y
    return inside and (key.startswith("anim_") or key.startswith("kv_"))


def frame_alphas(path, frames, w, h):
    im = Image.open(path).convert("RGBA")
    fh = im.height // frames
    out = []
    for f in range(frames):
        a = im.crop((0, f * fh, im.width, f * fh + fh)).split()[3]
        out.append(a if (a.width, a.height) == (w, h) else a.resize((w, h), Image.LANCZOS))
    return out


def param_index():
    """params.def's keys in order: the VST parameter index (the engine's frame table is indexed by it)"""
    keys = re.findall(r'^PRM\(\s*\w+\s*,\s*"([^"]+)"', open(os.path.join(ROOT, "src", "engine", "params.def")).read(), re.M)
    return {k: i for i, k in enumerate(keys)}


def dyn_layers():
    """(param index, x, y, w, h, [frame bitmaps as 0/1 bytes]) of every changing picture, clipped to the live area (its coords)"""
    idx = param_index()
    out = []
    for key, x, y, w, h, path, frames in brick_items():
        if key in SKIP or os.path.basename(path) in SKIP_FILES or not dynamic(key, x, y, w, h):
            continue
        x0, y0 = max(x, G.LIVE_X), max(y, G.LIVE_Y)
        x1, y1 = min(x + w, G.LIVE_X + G.LIVE_W), min(y + h, G.LIVE_Y + G.LIVE_H)
        bits = []
        for a in frame_alphas(path, frames, w, h):
            c = a.crop((x0 - x, y0 - y, x1 - x, y1 - y))
            bits.append([1 if v >= ALPHA_MIN else 0 for v in c.getdata()])
        out.append((idx[key], key, x0 - G.LIVE_X, y0 - G.LIVE_Y, x1 - x0, y1 - y0, bits))
    return out


def front_alpha(include_dynamic=True):
    """the page's alpha of everything in front of the waveform (all frames of every picture), and the body circle's mask;
    without the changing pictures (the overlay cuts those out frame by frame) when include_dynamic is False"""
    page = Image.new("L", (G.PAGE_W, G.PAGE_H), 0)
    for key, x, y, w, h, path, frames in brick_items():
        if key in SKIP or os.path.basename(path) in SKIP_FILES or (not include_dynamic and dynamic(key, x, y, w, h)):
            continue
        if key.startswith("bigknob_"):                          # the big knob: only its ticks (the overlay draws body and shadow)
            a = K.big_ticks(K.TICKS, K.TICKS).resize((K.BIG, K.BIG), Image.LANCZOS).split()[3]
        else:
            im = Image.open(path).convert("RGBA")
            fh = im.height // frames
            a = Image.new("L", (im.width, fh), 0)
            for f in range(frames):
                a = ImageChops.lighter(a, im.crop((0, f * fh, im.width, f * fh + fh)).split()[3])
            if os.path.basename(path) == "midbg.png":
                a = a.point(lambda v: v if v >= MID_ALPHA_MIN else 0)
                if (a.width, a.height) != (w, h):
                    a = a.resize((w, h), Image.LANCZOS)
                # 1.3.5: the BRICK knob stands on the floor; round its body and shadow the overlay paints (the floor is in its
                # still picture there, live_data.h kFloor), so the body turns smoothly below the floor line too
                bx, by = G.BIG_CX - x, G.BIG_CY - G.TOP - y
                ImageDraw.Draw(a).ellipse((bx - SHADOW_PX, by - SHADOW_PX, bx + SHADOW_PX, by + SHADOW_PX), fill=0)
        if (a.width, a.height) != (w, h):
            a = a.resize((w, h), Image.LANCZOS)
        tmp = Image.new("L", page.size, 0)
        tmp.paste(a, (x, y))
        page = ImageChops.lighter(page, tmp)
    body = Image.new("L", page.size, 0)                          # the probes keep clear of the body and its shadow
    bx, by = G.BIG_CX, G.BIG_CY - G.TOP
    ImageDraw.Draw(body).ellipse((bx - SHADOW_PX, by - SHADOW_PX, bx + SHADOW_PX, by + SHADOW_PX), fill=255)
    return page, body


def mask_and_probes():
    front, body = front_alpha()                                 # every frame of everything: the probes keep clear of it
    still, _ = front_alpha(False)                               # the cut-out that never changes
    box = (G.LIVE_X, G.LIVE_Y, G.LIVE_X + G.LIVE_W, G.LIVE_Y + G.LIVE_H)
    fa = front.crop(box).point(lambda v: 255 if v >= ALPHA_MIN else 0)
    ours = still.crop(box).point(lambda v: 0 if v >= ALPHA_MIN else 1)
    px = ours.load()
    runs = []
    for y in range(G.LIVE_H):
        row, x = [], 0
        while x < G.LIVE_W:
            if px[x, y]:
                x0 = x
                while x < G.LIVE_W and px[x, y]:
                    x += 1
                row.append((x0, x - x0))
            else:
                x += 1
        runs.append(row)
    # probes: on the waveform's own ground only, clear of everything the MPC draws there (and of the body: the MPC's own knob)
    busy = ImageChops.lighter(fa, body.crop(box)).filter(ImageFilter.MaxFilter(2 * PROBE_CLEAR + 1))
    bp = busy.load()
    cand = []
    for j in range(16):
        for i in range(48):
            x = 10 + i * (G.LIVE_W - 20) // 47
            y = 8 + j * (G.WAVE_H - 16) // 15
            if not bp[x, y]:
                cand.append((x, y))
    if len(cand) < PROBES:
        sys.exit("gen_live: only %d probe points clear of the controls (need %d)" % (len(cand), PROBES))
    probes = [cand[k * len(cand) // PROBES] for k in range(PROBES)]
    # watch points (1.3.1): inside the boxes of the pictures the MPC redraws as they change, where the overlay always paints; the
    # output thread checks them every millisecond, as the MPC may redraw a box straight into the shown buffer
    wp = fa.load()
    watch = []
    for key, x, y, w, h, path, frames in brick_items():
        if not key.startswith(WATCH_KEYS):
            continue
        x0, y0 = max(x, G.LIVE_X) - G.LIVE_X, max(y, G.LIVE_Y) - G.LIVE_Y
        x1, y1 = min(x + w, G.LIVE_X + G.LIVE_W) - G.LIVE_X, min(y + h, G.LIVE_Y + G.LIVE_H) - G.LIVE_Y
        if x1 - x0 < 8 or y1 - y0 < 8:
            continue
        got = []
        for j in range(1, 8):
            for i in range(1, 8):
                px_, py_ = x0 + i * (x1 - x0) // 8, y0 + j * (y1 - y0) // 8
                if not wp[px_, py_] and (px_, py_) not in watch and (px_, py_) not in got:
                    got.append((px_, py_))
        watch += [got[k * len(got) // WATCH_PER_BOX] for k in range(min(WATCH_PER_BOX, len(got)))]
    return runs, probes, sum(n for r in runs for _, n in r), watch


def body_data():
    """the knob cap (CAP_SS x, premultiplied RGBA, unturned), and the 1x light, shade and shadow maps of the BODY_R circle's box"""
    ss = K.SS
    cap4 = K.big_cap()                                          # 4x: BIG * SS square, the knob at its centre
    n = cap4.size[0]
    c = n / 2
    side4 = 2 * BODY_R * ss
    box4 = (int(c - BODY_R * ss), int(c - BODY_R * ss), int(c - BODY_R * ss) + side4, int(c - BODY_R * ss) + side4)
    side = 2 * BODY_PX
    cap = cap4.crop(box4).resize((side * CAP_SS, side * CAP_SS), Image.LANCZOS)
    pm = cap.convert("RGBa")
    # brick_knobs.shade(layer, c, c, 100 * SS, hi=80, lo=90): its light and shade masks (they do not turn with the knob)
    r = 100 * ss
    light = Image.new("L", (n, n), 0)
    dl = ImageDraw.Draw(light)
    dl.ellipse([c - r * 0.95, c - r * 0.95, c + r * 0.55, c + r * 0.55], fill=80)
    dl.ellipse([c - r * 0.75, c - r * 0.62, c + r * 0.95, c + r * 1.0], fill=0)
    light = light.filter(ImageFilter.GaussianBlur(n / 120))
    dark = Image.new("L", (n, n), 0)
    dd = ImageDraw.Draw(dark)
    dd.ellipse([c - r * 1.05, c - r * 1.05, c + r * 1.05, c + r * 1.05], fill=90)
    dd.ellipse([c - r * 1.25, c - r * 1.3, c + r * 0.75, c + r * 0.72], fill=0)
    dark = dark.filter(ImageFilter.GaussianBlur(n / 100))
    # brick_knobs.drop_shadow(body, 5 * SS, 8 * SS, 6 * SS): the cap's shadow (its chip turns, the shadow barely changes)
    a = cap4.split()[3].point(lambda v: v * 130 // 255)
    sh = ImageChops.offset(a, 5 * ss, 8 * ss).filter(ImageFilter.GaussianBlur(6 * ss))
    maps = [m.crop(box4).resize((side, side), Image.LANCZOS) for m in (light, dark)]
    sb = int(c - SHADOW_R * ss)
    maps.append(sh.crop((sb, sb, sb + 2 * SHADOW_R * ss, sb + 2 * SHADOW_R * ss)).resize((2 * SHADOW_PX, 2 * SHADOW_PX), Image.LANCZOS))
    return side, pm, maps


def carray(name, ctype, vals, per=32):
    lines = []
    for i in range(0, len(vals), per):
        lines.append(",".join(str(v) for v in vals[i:i + per]))
    return "static const %s %s[%d] = {\n%s};\n" % (ctype, name, len(vals), ",\n".join(lines))


def geom_h():
    sw = ", ".join("0x%s" % c for c in G.TAG_SWATCH)
    bx, by = G.BIG_CX - G.LIVE_X, G.BIG_CY - G.TOP - G.LIVE_Y
    return """// generated by tools/gen_live.py from tools/gen_layout.py -- edit those, not this file.
// The live waveform's area on the BRICK page (page pixels: 1280 x 628; layout y = page y + 86), its page markers and colours.
#pragma once
#include <cstdint>

namespace ctbk {
namespace theme {

constexpr int kPageW = %d, kPageH = %d;
constexpr int kGraphX = %d, kGraphY = %d;               // the live area's top left on the page
constexpr int kGraphW = %d, kGraphH = %d;              // right edge %d: at or left of 1264 (scanned first on the turned screen)
constexpr int kWaveH = %d;                             // the waveform's own height (1.3.5: the area goes on down round the BRICK knob)

// page markers: 12 cells of 8 x 3 px (4 swatches, 6 id bits MSB first, even parity, a guard swatch), A swatches 0123, B 3210
constexpr int kTagW = %d, kTagH = %d, kTagCell = %d;
constexpr int kTagAX = %d, kTagAY = %d;                // relative to the live area's top left
constexpr int kTagBX = %d, kTagBY = %d;
constexpr uint32_t kTagSwatch[4] = {%s};
constexpr uint32_t kTagBit1 = 0x%s;
constexpr uint32_t kTagBit0 = 0x%s;
constexpr int kTagTolerance = 8;  // per channel

constexpr uint32_t kDark = 0x%s;                    // the page with COLOR all the way down
constexpr uint32_t kInk = 0x%s;                     // the cartoon outlines
// the rainbow layers (tools/gen_layout.py BG_*): layer A frame i is 1 - BG_R^i opaque (the last frame fully), B frame j 1 - BG_R^(j / %d)
constexpr int kBgAFrames = %d, kBgBFrames = %d;
constexpr double kBgR = %r;
// the BRICK knob's body, drawn by the overlay (relative to the live area)
constexpr int kBodyCX = %d, kBodyCY = %d, kBodyR = %d, kCapSS = %d;
constexpr double kTurn = %r;                           // degrees each side of 12 o'clock

}  // namespace theme
}  // namespace ctbk
""" % (G.PAGE_W, G.PAGE_H, G.LIVE_X, G.LIVE_Y, G.LIVE_W, G.LIVE_H, G.LIVE_R, G.WAVE_H,
       G.TAG_W, G.TAG_H, G.TAG_CELL, G.TAG_A[0] - G.LIVE_X, G.TAG_A[1] - G.LIVE_Y, G.TAG_B[0] - G.LIVE_X, G.TAG_B[1] - G.LIVE_Y,
       sw, G.TAG_BIT1, G.TAG_BIT0, P.DARK, P.INK, G.BG_B_FRAMES, G.BG_A_FRAMES, G.BG_B_FRAMES, G.BG_R,
       bx, by, BODY_PX, CAP_SS, K.TURN)


def dyn_c(layers):
    rows, blob = [], []
    for pidx, key, x, y, w, h, bits in layers:
        rows.append("    {%d, %d, %d, %d, %d, %d, %d},  // %s" % (pidx, x, y, w, h, len(bits), len(blob), key))
        for b in bits:
            packed = [0] * ((len(b) + 7) // 8)
            for i, v in enumerate(b):
                if v:
                    packed[i >> 3] |= 1 << (i & 7)
            blob += packed
    return ("// the changing pictures in front of the waveform, cut out by the frame the engine shows (brick_live.cpp): the engine's\n"
            "// parameter, the box in the live area, the frames, where its bitmaps start in kDynBits (one per frame, w * h bits, LSB\n"
            "// first, each frame's bitmap starting on a byte)\n"
            "struct DynLayer { int param, x, y, w, h, frames, at; };\n"
            "constexpr int kDynLayers = %d;\n" % len(layers)
            + "static const DynLayer kDyn[%d] = {\n%s\n};\n" % (len(layers), "\n".join(rows))
            + carray("kDynBits", "uint8_t", blob))


def mask_h(runs, probes, ours, layers, watch):
    flat = []
    for row in runs:
        flat.append(len(row))
        for x0, n in row:
            flat += [x0, n]
    pts = [v for p in probes for v in p]
    return ("// generated by tools/gen_live.py -- do not edit.\n"
            "// The live area's cut-out: for every row, the number of runs the overlay paints, then each run's x and length\n"
            "// (%d of %d pixels; the rest is the MPC's: pictures in front of the waveform). Then the probe points (x, y).\n"
            "#pragma once\n#include <cstdint>\n\nnamespace ctbk {\nnamespace live {\n\n" % (ours, G.LIVE_W * G.LIVE_H)
            + carray("kMaskRuns", "uint16_t", flat) + "constexpr int kProbes = %d;\n" % len(probes)
            + carray("kProbePts", "uint16_t", pts) + dyn_c(layers)
            + "// watch points (x, y): in the boxes of pictures the MPC redraws, where the overlay always paints\n"
            + "constexpr int kWatch = %d;\n" % len(watch) + carray("kWatchPts", "uint16_t", [v for p in watch for v in p])
            + "\n}  // namespace live\n}  // namespace ctbk\n")


def floor_patch():
    """the midground (straight RGBA) in the square round the BRICK knob's shadow circle: the overlay lays it over its rainbow
    there, so its still picture is the page the MPC shows round the knob (1.3.5: the knob stands on the floor)"""
    im = Image.open(os.path.join(ART, "midbg.png")).convert("RGBA")
    im = im.crop((0, 0, G.PAGE_W, G.PAGE_H))
    side = 2 * SHADOW_PX + 2
    x0, y0 = G.BIG_CX - SHADOW_PX - 1, G.BIG_CY - G.TOP - SHADOW_PX - 1
    return x0 - G.LIVE_X, y0 - G.LIVE_Y, side, im.crop((x0, y0, x0 + side, y0 + side))


def data_h():
    small = GA.rainbow_small()
    rb = list(small.tobytes())
    side, pm, (light, dark, sh) = body_data()
    fx, fy, fside, floor = floor_patch()
    return ("// generated by tools/gen_live.py -- do not edit. Included by brick_live.cpp only.\n"
            "#pragma once\n#include <cstdint>\n\nnamespace ctbk {\nnamespace live {\n\n"
            "// the rainbow's small picture (RGB): scaled up (bicubic) to the page, as tools/gen_brick_art.py rainbow()\n"
            "constexpr int kRainbowW = %d, kRainbowH = %d;\n" % small.size
            + carray("kRainbow", "uint8_t", rb)
            + "// the midground round the BRICK knob (straight RGBA, kFloorSide square at kFloorX, kFloorY of the live area): laid\n"
            + "// over the rainbow in the still picture (1.3.5: the knob on the floor)\n"
            + "constexpr int kFloorX = %d, kFloorY = %d, kFloorSide = %d;\n" % (fx, fy, fside)
            + carray("kFloor", "uint8_t", list(floor.tobytes()))
            + "// the BRICK knob's cap, unturned: kCapSide x kCapSide premultiplied RGBA (theme::kCapSS x the page)\n"
            + "constexpr int kCapSide = %d;\n" % (side * CAP_SS)
            + carray("kCap", "uint8_t", list(pm.tobytes()))
            + "// the cap's light and shade (they stay put as it turns): kMapSide square, as the body\n"
            + "constexpr int kMapSide = %d;\n" % side
            + carray("kLight", "uint8_t", list(light.tobytes()))
            + carray("kShade", "uint8_t", list(dark.tobytes()))
            + "// its shadow (colour 00000a), kShadowSide square round the same centre\n"
            + "constexpr int kShadowSide = %d;\n" % sh.size[0]
            + carray("kShadow", "uint8_t", list(sh.tobytes()))
            + "\n}  // namespace live\n}  // namespace ctbk\n")


def outputs():
    runs, probes, ours, watch = mask_and_probes()
    return {os.path.join(LIVE, "live_geom.h"): geom_h(), os.path.join(LIVE, "live_mask.h"): mask_h(runs, probes, ours, dyn_layers(), watch),
            os.path.join(LIVE, "live_data.h"): data_h()}, ours


def main():
    check = "--check" in sys.argv
    tags = {"tag_a.png": tag_strip(False), "tag_b.png": tag_strip(True)}
    if not check:                     # the tags first: the cut-out reads them
        for name, im in tags.items():
            im.save(os.path.join(ART, name), optimize=True)
    outs, ours = outputs()
    if check:
        bad = [os.path.basename(p) for p, t in outs.items() if not os.path.exists(p) or open(p, encoding="utf-8").read() != t]
        for name, im in tags.items():
            p = os.path.join(ART, name)
            if not os.path.exists(p) or Image.open(p).convert("RGBA").tobytes() != im.tobytes():
                bad.append(name)
        if bad:
            sys.exit("%s out of date (run tools/gen_live.py)" % ", ".join(bad))
        print("live waveform data up to date")
        return
    for p, t in outs.items():
        open(p, "w", encoding="utf-8", newline="\n").write(t)
    print("wrote src/live/live_geom.h, live_mask.h, live_data.h, art/tag_a.png, tag_b.png (%d of %d live pixels painted)"
          % (ours, G.LIVE_W * G.LIVE_H))


if __name__ == "__main__":
    main()
