#!/usr/bin/env python3
"""Draw every picture of CTRL Brick's pages into art/ (Pillow only), and docs/preview.png.

    tools/gen_brick_art.py              draw them (about a minute)
    tools/gen_brick_art.py --check      exit 1 if art/ is out of date (art/brick_art.stamp: a hash of the generators, the user's
                                        pictures in art/src/ and the version in vst.json, which the ABOUT panel shows)
    tools/gen_brick_art.py --show DIR   also draw both pages as MPC would show them, at a few settings, into DIR (to look at)

  art/bg_a.png, bg_b.png      the rainbow, two full-page layers over the dark blue page; their opacities (frames) come from COLOR
                              (tools/gen_layout.py BG_*, src/engine/plugin.c bg_frames())
  art/lbl_*.png, panel_*.png  every name, title and panel (2 identical frames: pictures sit over the rainbow layers)
  art/kv_*.png                the knob values, outlined white text right on the rainbow (no box)
  art/meter.png               the cartoon meter: a stack of 20 little bricks, green to red, the top one with a red clip border
  art/rd_int.png, rd_dec.png  the dB numbers under the meters (src/ctrl/ctrl_readout.h frames)
  art/btn_reset.png           RESET PEAK
  art/anim_*.png              the character (tools/brick_anim.py)
  art/bigknob_a/b.png         the BRICK knob, one picture per brick count, frame 0 of each strip = nothing (tools/brick_knobs.py)
  art/knob_touch.png          the touch knob over it: nothing to see
  art/knob_input/color/output.png   the right-hand knobs, 128 frames
docs/preview.png is the user's screenshot, not drawn here (--show draws the pages for a look).
"""
import colorsys
import hashlib
import json
import os
import re
import shlex
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import brick_anim as A  # noqa: E402
import brick_knobs as K  # noqa: E402
import font_path  # noqa: E402
import gen_layout as G  # noqa: E402
import palette as P  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "art")
STAMP = os.path.join(ART, "brick_art.stamp")
GENERATORS = ["tools/gen_brick_art.py", "tools/brick_anim.py", "tools/brick_knobs.py", "tools/gen_layout.py", "tools/palette.py"]
SOURCES = ["art/src/%s" % n for n in A.STANDING + ["frame2.png", "frame3.png"]] + ["docs/logo.png", "docs/Midbg.png"]
SS = 4                                    # pictures with outlines are drawn this much larger, then scaled down
WHITE, INK = P.rgb(P.TEXT), P.rgb(P.INK)
SEG_LIT = [P.rgb("3ddc5a")] * 13 + [P.rgb("ffd21a")] * 4 + [P.rgb("ff2d55")] * 3     # -60..-21, -21..-9, -9..0 dB
SEG_OFF = (30, 36, 84)
CLIP = P.rgb("ff2d55")


def version():
    v = json.load(open(os.path.join(ROOT, "vst.json")))["version"]
    return "%d.%d.%d" % (v // 1000, v // 100 % 10, v // 10 % 10)


def stamp():
    h = hashlib.sha256()
    for p in GENERATORS + SOURCES:
        h.update(p.encode())
        h.update(open(os.path.join(ROOT, p), "rb").read())
    h.update(version().encode())
    return "%s version %s\n" % (h.hexdigest()[:16], version())


def font(size, weight="Bold"):
    return ImageFont.truetype(font_path.font("TitilliumWeb-%s.ttf" % weight), int(size))


def outlined(d, xy, text, size, weight="Bold", stroke=4, fill=None, anchor="mm"):
    d.text(xy, text, font=font(size, weight), fill=fill or WHITE, anchor=anchor, stroke_width=stroke, stroke_fill=INK)


def text_pic(w, h, text, size, stroke=3, anchor="mm", weight="Bold", pad=0):
    """outlined white text, drawn SS x and scaled down: the outline stays smooth; pad = room kept for the outline at the aligned
    edge (gen_layout overlaps a number's two halves by it)"""
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    x = {"m": w * SS / 2, "r": (w - pad) * SS, "l": pad * SS}[anchor[0]]
    outlined(ImageDraw.Draw(im), (x, h * SS / 2), text, size * SS, weight=weight, stroke=stroke * SS, anchor=anchor)
    return im.resize((w, h), Image.LANCZOS)


def save(name, frames):
    K.strip(frames).save(os.path.join(ART, name), optimize=True)


# ------------------------------------------------------------------------------------------------ the background
def rainbow():
    """the bright end: a diagonal gradient through the palette's colours, a little lighter in the middle (rainbow_small() scaled
    up: the live waveform's overlay scales the same small picture, tools/gen_live.py)"""
    return rainbow_small().resize((G.PAGE_W, G.PAGE_H), Image.BICUBIC)


def rainbow_small():
    w, h = G.PAGE_W, G.PAGE_H
    small = Image.new("RGB", (w // 4, h // 4))
    px = small.load()
    cols = [P.rgb(c) for c in P.RAINBOW]
    for y in range(small.height):
        for x in range(small.width):
            t = (x / small.width) * 0.82 + (y / small.height) * 0.18
            f = t * (len(cols) - 1)
            i = min(int(f), len(cols) - 2)
            u = f - i
            c = [cols[i][k] + (cols[i + 1][k] - cols[i][k]) * u for k in range(3)]
            hh, ll, ss = colorsys.rgb_to_hls(*[v / 255 for v in c])
            dx, dy = x / small.width - 0.5, y / small.height - 0.5
            ll = min(0.85, ll + 0.08 * max(0.0, 1 - (dx * dx + dy * dy) * 5))
            px[x, y] = tuple(int(v * 255) for v in colorsys.hls_to_rgb(hh, ll, ss))
    return small


def bg_layers():
    """layer A frame i: opacity 1 - r^i (the last opaque); layer B frame j: 1 - r^(j / M). Over the dark page the rainbow shows
    1 - (1 - a)(1 - b) = 1 - r^(i + j / M)"""
    rb = rainbow()
    r, na, nb = G.BG_R, G.BG_A_FRAMES, G.BG_B_FRAMES

    def layer(alpha):
        f = rb.copy()
        f.putalpha(int(round(255 * alpha)))
        return f
    a = [layer(1.0 if i == na - 1 else 1 - r ** i) for i in range(na)]
    b = [layer(1 - r ** (j / nb)) for j in range(nb)]
    return a, b


# ------------------------------------------------------------------------------------------------ names and panels
def labels():
    pics = {}
    for f, tab, cx, cy, w, h in G.labels():
        if f.startswith("panel_"):
            continue
        word = {"drywet": "DRY/WET"}.get(f[4:-4], f[4:-4]).upper()
        size, stroke = {"BRICK": (52, 6), "IN": (26, 4), "OUT": (26, 4), "LUF": (26, 4)}.get(word, (26, 4))
        pics[f] = text_pic(w, h, word, size, stroke)
    return pics


def panel(i, title):
    """one UTILITY-page bank: a dark plate with a thick outline and a hard shadow, its title on a coloured tab"""
    w, h, sh = G.BANK_W, G.BANK_H, 7
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    o = 4 * SS
    d.rounded_rectangle([sh * SS, sh * SS, w * SS - 1, h * SS - 1], radius=26 * SS, fill=INK + (200,))
    d.rounded_rectangle([0, 0, (w - sh) * SS, (h - sh) * SS], radius=26 * SS, fill=INK)
    d.rounded_rectangle([o, o, (w - sh) * SS - o, (h - sh) * SS - o], radius=22 * SS, fill=P.rgb(P.PLATE) + (238,))
    tab = P.rgb(P.RAINBOW[(0, 2, 4)[i]])
    tw, tcx = 220, (w - sh) / 2
    d.rounded_rectangle([(tcx - tw / 2) * SS, 16 * SS, (tcx + tw / 2) * SS, 62 * SS], radius=23 * SS, fill=INK)
    d.rounded_rectangle([(tcx - tw / 2) * SS + o * .75, 16 * SS + o * .75, (tcx + tw / 2) * SS - o * .75, 62 * SS - o * .75],
                        radius=20 * SS, fill=tab)
    outlined(d, (tcx * SS, 39 * SS), title, 30 * SS, stroke=4 * SS)
    y = lambda v: (v - G.BANK_Y) * SS  # noqa: E731   layout y -> picture y
    xc = (G.bank_cx(i) - G.bank_x(i)) * SS
    if title == "DSP":
        for k, (name, key) in enumerate(G.DSP_NAMES):
            cy = G.DSP_NAME_CY0 + k * G.DSP_PITCH
            outlined(d, (xc, y(cy)), name, 22 * SS, stroke=3 * SS)
            fy, fw, fh = y(cy + G.DSP_FIELD_DY), G.DSP_FIELD_W * SS, G.DSP_FIELD_H * SS
            d.rounded_rectangle([xc - fw / 2, fy - fh / 2, xc + fw / 2, fy + fh / 2], radius=12 * SS, fill=INK)
            d.rounded_rectangle([xc - fw / 2 + 3 * SS, fy - fh / 2 + 3 * SS, xc + fw / 2 - 3 * SS, fy + fh / 2 - 3 * SS],
                                radius=9 * SS, fill=(6, 9, 28))
    elif title == "ABOUT":
        logo = head()
        lw = logo.width * SS
        im.alpha_composite(logo.resize((lw, logo.height * SS), Image.LANCZOS), (int(xc - lw / 2), 84 * SS))
        outlined(d, (xc, 350 * SS), "CTRL BRICK", 40 * SS, stroke=5 * SS)
        outlined(d, (xc, 412 * SS), "CREATED BY", 20 * SS, weight="SemiBold", stroke=3 * SS)
        outlined(d, (xc, 446 * SS), "TonyAlonso.Tech", 28 * SS, weight="SemiBold", stroke=4 * SS)
        outlined(d, (xc, 506 * SS), "VERSION " + version(), 24 * SS, weight="SemiBold", stroke=3 * SS)
    return im.resize((w, h), Image.LANCZOS)


def head():
    """ABOUT's logo: the user's docs/logo.png (2026-12-05), fitted to 240 x 230"""
    im = Image.open(os.path.join(ROOT, "docs", "logo.png")).convert("RGBA")
    im = im.crop(im.split()[3].getbbox())
    k = min(240 / im.width, 230 / im.height)
    return im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)


def head_from_frame1():
    """(1.0.1-1.0.2) the character's head and shoulders, from frame1"""
    im = A.despeckle(A.load("frame1.png"))
    box = im.split()[3].point(lambda v: 255 if v > 128 else 0).getbbox()
    top = box[1]
    crop = im.crop((box[0], top, box[2], top + int((box[3] - top) * 0.44)))
    crop = crop.crop(crop.split()[3].getbbox())
    fade = Image.linear_gradient("L").resize(crop.size)                 # 0 at the top .. 255 at the bottom
    fade = fade.point(lambda v: 255 if v < 165 else max(0, int(255 * (255 - v) / 90)))
    crop.putalpha(ImageChops.multiply(crop.split()[3], fade))
    k = min(240 / crop.width, 230 / crop.height)
    return crop.resize((round(crop.width * k), round(crop.height * k)), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------ live pictures
def int_text(i, plus=False):
    if i == 0:
        return "-inf"
    if i <= 61:
        return "-%d" % (61 - i)
    return ("+%d" if plus and i > 62 else "%d") % (i - 62)


def dec_text(j):
    return " dB" if j == G.RD_DEC_FRAMES - 1 else ".%d dB" % j


def value_strips():
    w, h = G.KV_INT_W, G.VALUE_H
    return {
        "kv_int.png": [text_pic(w, h, int_text(i, True), 24, 4, "rm", pad=G.KV_PAD) for i in range(G.RD_INT_FRAMES)],
        "kv_dec.png": [text_pic(G.KV_DEC_W, h, dec_text(j), 24, 4, "lm", pad=G.KV_PAD) for j in range(G.RD_DEC_FRAMES)],
        "kv_pct.png": [text_pic(G.KV_PCT_W, h, "%d %%" % p, 24, 4) for p in range(101)],
        "rd_int.png": [text_pic(G.RD_INT_W, G.RD_H, int_text(i), 17, 3, "rm", "SemiBold", G.RD_PAD) for i in range(G.RD_INT_FRAMES)],
        "rd_dec.png": [text_pic(G.RD_DEC_W, G.RD_H, dec_text(j), 15, 3, "lm", "SemiBold", G.RD_PAD) for j in range(G.RD_DEC_FRAMES)],
        "rd_dec_lu.png": [text_pic(G.RD_DEC_W, G.RD_H, "" if j == G.RD_DEC_FRAMES - 1 else ".%d" % j, 15, 3, "lm", "SemiBold",
                                   G.RD_PAD) for j in range(G.RD_DEC_FRAMES)],
    }


def meter_frames(w=None):
    """frame k: the bottom k bricks lit; the last frame's outline red (clip)"""
    w, h = w or G.BAR_W, G.BAR_H
    n = G.METER_FRAMES - 1
    out = []
    for k in range(n + 1):
        im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=7 * SS, fill=CLIP if k == n else INK)
        b = 3 * SS if k == n else 2 * SS
        d.rounded_rectangle([b, b, w * SS - 1 - b, h * SS - 1 - b], radius=5 * SS, fill=INK)
        pitch = (h - 6) / n
        for s in range(n):
            y1 = (h - 3 - s * pitch) * SS
            y0 = y1 - (pitch - 2) * SS
            wob = (1 if s % 2 else -1) * SS               # every other brick a pixel over, as a hand-stacked wall
            x0, x1 = 4 * SS + wob, (w - 4) * SS + wob
            lit = s < k
            col = SEG_LIT[s] if lit else SEG_OFF
            d.rounded_rectangle([x0, y0, x1, y1], radius=3 * SS, fill=col)
            if lit:                                       # a cartoon shine on its top left
                d.rounded_rectangle([x0 + 2 * SS, y0 + 2 * SS, x0 + 6 * SS, y0 + 5 * SS], radius=1.5 * SS,
                                    fill=(255, 255, 255, 170))
        out.append(im.resize((w, h), Image.LANCZOS))
    return out


def reset_button():
    w, h = G.RESET_W, G.RESET_H
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=h * SS / 2, fill=INK)
    d.rounded_rectangle([3 * SS, 3 * SS, w * SS - 1 - 3 * SS, h * SS - 1 - 3 * SS], radius=(h - 6) * SS / 2,
                        fill=P.rgb(P.RAINBOW[1]))
    outlined(d, (w * SS / 2, h * SS / 2), "RESET PEAK", 20 * SS, stroke=3 * SS)
    return im.resize((w, h), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------ previews
def show(tab, vals, text=None):
    """the page as MPC shows it: the layout's own lines drawn from art/, the parameters at vals (meter keys: frame; knob keys:
    0..1); text = {readout key: text} for the UTILITY readouts"""
    pic = Image.new("RGBA", (G.PAGE_W, G.PAGE_H), P.rgb(P.DARK) + (255,))
    vals = dict(vals, dry_wet=1.0, post_out=0.8, kv_mix=100, kv_pout_i=62, kv_pout_d=0)
    lines = G.page_brick() if tab == "BRICK" else G.page_utility()
    cache = {}
    d = ImageDraw.Draw(pic)
    for ln in lines:
        kind = ln.split(" ", 1)[0]
        if kind not in ("meter", "knob", "button", "readout"):
            continue
        w = dict(re.match(r"(\w+)=(.*)", t).groups() for t in shlex.split(ln)[1:] if "=" in t)
        cx, cy = int(w["cx"]), int(w["cy"]) - G.TOP
        if kind == "readout":
            d.text((cx, cy), (text or {}).get(w["key"], ""), font=font(24, "SemiBold"), fill=WHITE, anchor="mm")
            continue
        path = os.path.join(ROOT, w.get("strip") or w["img"])
        if path not in cache:
            cache[path] = Image.open(path).convert("RGBA")
        im = cache[path]
        n = int(w.get("frames", 1))
        fh = im.height // n
        if kind == "knob":
            f = round(vals.get(w["key"], 0) * (n - 1))
        else:
            f = int(vals.get(w["key"], 0))
        fr = im.crop((0, f * fh, im.width, (f + 1) * fh))
        if kind == "knob" and fr.width < 20:
            continue
        pic.alpha_composite(fr, (cx - fr.width // 2, cy - fr.height // 2))
    return pic.convert("RGB")


def settings(count, color, in_seg=14, out_seg=17):
    """the frames plugin.c would set for a brick count and a COLOR 0..1 (the same rules)"""
    u = 0 if color <= 0 else 1e9 if color >= 1 else __import__("math").log(1 - color) / __import__("math").log(G.BG_R)
    i = min(int(u), G.BG_A_FRAMES - 1)
    j = 0 if i == G.BG_A_FRAMES - 1 else min(round((u - i) * G.BG_B_FRAMES), G.BG_B_FRAMES - 1)
    v = {"bg_a": i, "bg_b": j, "kv_brick": count, "kv_color": round(color * 100), "kv_in_i": 65, "kv_in_d": 0,
         "kv_out_i": 62, "kv_out_d": 0, "brick": 0.5, "in_gain": 0.78, "color": color, "out_gain": 0.8,
         "in_db_i": 55, "in_db_t": 4, "out_db_i": 61, "out_db_t": 3}
    for k in ("l", "r"):
        v["m_in_" + k], v["m_out_" + k] = in_seg, out_seg
    for name, f in zip([b[0][:-4] for b in A.layer_boxes()], A.frames_for(count * A.STEPS)):
        v[name] = f
    if count < G.BIG_SPLIT:
        v["bigknob_a"] = count + 1
    else:
        v["bigknob_b"] = count - G.BIG_SPLIT + 1
    return v


def main():
    if "--check" in sys.argv:
        if not os.path.exists(STAMP) or open(STAMP).read() != stamp():
            sys.exit("art/ is out of date (run tools/gen_brick_art.py)")
        print("art/ up to date (%s)" % open(STAMP).read().strip())
        return
    # 1.3.1 (the user): the page is always the full rainbow, one still picture (COLOR shows on its own knob only)
    save("rainbow.png", [rainbow().convert("RGBA")] * G.tall(G.PAGE_W, G.PAGE_H, 2))
    for name, im in labels().items():
        save(name, [im] * G.tall(im.width, im.height, 2))
    mid = Image.open(os.path.join(ROOT, "docs", "Midbg.png")).convert("RGBA").resize((G.PAGE_W, G.PAGE_H), Image.LANCZOS)
    save("midbg.png", [mid] * G.tall(G.PAGE_W, G.PAGE_H, 2))
    for i, title in enumerate(G.BANKS):
        im = panel(i, title)
        save("panel_%s.png" % title.lower(), [im] * G.tall(im.width, im.height, 2))
    for name, frames in value_strips().items():
        save(name, frames)
    save("meter.png", meter_frames())
    reset_button().save(os.path.join(ART, "btn_reset.png"), optimize=True)
    for name, frames in A.build().items():
        save(name, frames)
    big = K.big(A.BRICKS, G.BIG)
    blank = Image.new("RGBA", (G.BIG, G.BIG), (0, 0, 0, 0))
    save("bigknob_a.png", [blank] + big[:G.BIG_SPLIT])
    save("knob_touch.png", [Image.new("RGBA", (8, 8), (0, 0, 0, 0))] * 128)
    for style in ("input", "color", "output"):
        save("knob_%s.png" % style, K.small(style))
    for stale in ("bg.png", "panel_utility.png", "kv_brick.png", "lbl_brick.png", "bigknob_b.png"):   # 1.3.5: no BRICK number,
                                                                                                  # title or second strip
        if os.path.exists(os.path.join(ART, stale)):
            os.remove(os.path.join(ART, stale))
    # docs/preview.png is the user's own screenshot (1.1.0: the Sounds tile, the catalog's and CTRL Manager's picture): never written
    open(STAMP, "w").write(stamp())
    print("wrote art/ (%d bricks, version %s)" % (A.BRICKS, version()))
    if "--show" in sys.argv:
        out = sys.argv[sys.argv.index("--show") + 1]
        for c, col in ((0, 0.0), (12, 0.25), (30, 0.6), (55, 1.0)):
            show("BRICK", settings(c, col)).save(os.path.join(out, "brick_%02d_%03d.png" % (c, col * 100)))
        show("UTILITY", settings(0, 0.6), {"dsp_load": "3.1 %", "dsp_peak": "6.8 %", "overloads": "0",
                                           "build": "1.0.1 Gen2"}).save(os.path.join(out, "utility.png"))


if __name__ == "__main__":
    main()
