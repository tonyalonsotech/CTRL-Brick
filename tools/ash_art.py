#!/usr/bin/env python3
"""The ASHEVILLE skin's drawing (the user's look, from CTRL DJ: its tools/gen_dj_art.py; shared by the CTRL plugins that ship the
ASHEVILLE skin, a copy in each). A library: the plugin's tools/gen_ash_art.py calls it and says what to draw and where.

  square(word, t, w, h)   CTRL DJ's square button: a dark face with its word inside in a thick rounded frame; t 0 = unlit (a dim
                          frame, grey letters) .. 1 = lit (a lavender-white frame, white letters)
  title_bar(word, on, w, h)   a bank's title bar used as a button (CTRL Giant): off = black with white letters, on = the light grey
                          bar with black letters (the user's spec)
  faceplate(panels, ...)  a page: the user's dark brushed background picture, each bank (x, w, title) black brushed metal with rounded
                          corners, a light grey border and, if it has a title, a light grey title bar (the layout writes the title)
  menu_field(w, h), menu_list(w, h)   a menu's closed field (the unlit button with a small down arrow) and its open list's panel
  recolour(path)          a picture in the house purple, made dark grey (an affine colour map: every blend of the colours it fixes
                          maps as the blend of their maps; cyan, amber and white are kept)
Drawn 4x larger and scaled down. Deterministic.

Two palettes (use(name)): "asheville" (above) and "manager" (2026-11-27, the user's request: CTRL Manager's colours, the website's:
flat, no brushed metal: the page its dark blue, the banks (2026-11-29) the user's dark blue brushed picture art/src/mgr_bank_bg.png
fitted to each bank, with a muted-purple border and title bar, white titles;
buttons flat and rounded, unlit the dimmed purple with grey-blue letters, lit the Manager purple with white letters; recolour() maps
the house purple to the Manager's colours). Its knobs are tools/mgr_knob.py's. use() sets this module's colour names, so callers
read them after it (A.FACE, A.TEXT_ON, ...).
"""
import os
import random

from PIL import Image, ImageDraw, ImageFont

SS = 4
FRAME_ON = ("afb1ba", "e9e8f8", "cac8d3")       # a lit button's frame, outer edge / middle / inner edge (lavender white)
FRAME_OFF = ("3c3a46", "5a5868", "4a4856")      # the same, unlit
FACE = "1c1c1e"                                 # the button's face; ASHEVILLE's boxes and unselected options
TEXT_ON, TEXT_OFF = "ececf0", "8c8c94"
PLATE = "131315"                                # the banks: black faceplate, brushed
PANEL_EDGE = "d0d2cf"                           # a bank's border and its title bar (light grey)
TITLE_TEXT = "1c1c1e"                           # a title's letters on the bar (black); a selected option's letters
SEG_ON = "e9e8f8"                               # a selected option (light, as a lit button's frame)
PANEL_R, TITLE_H = 14, 30                       # the banks' corner radius, the title bar's height
PAGE_W, PAGE_H = 1280, 628
STYLE = "framed"                                # "framed": CTRL DJ's buttons, brushed plates; "flat": the Manager's
BG_FLAT = None                                  # "flat": the page's colour (no background picture)
RECOLOUR = ((0.8587279914231655, 0.331929246095288, -0.16575361880130304, -9.35710081126411),
            (0.1806782799974995, 0.6183459656316997, 0.20584890909351972, 4.402571706033316),
            (-0.15073407949761372, 0.34485087535695513, 0.8244023136200227, -8.28278546231372))

# (2026-11-27) the MANAGER palette: CTRL Manager's tools/palette.py (bg 0b121f, panel 111927, panel-alt 1a2332, deep 0f1724, purple
# b44be1, purple-soft d28cf0, muted a4b1cd, border 4b2869, dimmed button 3e2359)
_HOUSE_TO_MGR = (("220023", "0f1724"), ("220023", "0f1724"), ("1d001e", "0b121f"), ("331434", "1a2332"), ("5a2360", "4b2869"),
                 ("8a52e8", "b44be1"), ("ffffff", "ffffff"), ("000000", "000000"),
                 ("67dfff", "d28cf0"), ("4a83b3", "6e3f93"))   # house colour -> Manager colour (the wells twice: most of every display
                                                               # is well; the displays' cyan curve and its fill to the purples)


def _fit_affine(pairs):
    """The affine colour map (3 rows of r, g, b, offset) closest to the pairs, by least squares (its 4 x 4 normal equations)."""
    X = [rgb(a) + (1,) for a, _ in pairs]
    rows = []
    for ch in range(3):
        y = [rgb(b)[ch] for _, b in pairs]
        M = [[sum(x[i] * x[j] for x in X) for j in range(4)] + [sum(x[i] * v for x, v in zip(X, y))] for i in range(4)]
        for c in range(4):                                  # Gauss-Jordan, partial pivoting
            p = max(range(c, 4), key=lambda r: abs(M[r][c]))
            M[c], M[p] = M[p], M[c]
            for r in range(4):
                if r != c:
                    f = M[r][c] / M[c][c]
                    M[r] = [a - f * b for a, b in zip(M[r], M[c])]
        rows.append(tuple(M[i][4] / M[i][i] for i in range(4)))
    return tuple(rows)


THEMES = {
    "asheville": dict(FRAME_ON=FRAME_ON, FRAME_OFF=FRAME_OFF, FACE=FACE, TEXT_ON=TEXT_ON, TEXT_OFF=TEXT_OFF, PLATE=PLATE,
                      PANEL_EDGE=PANEL_EDGE, TITLE_TEXT=TITLE_TEXT, SEG_ON=SEG_ON, STYLE="framed", BG_FLAT=None, RECOLOUR=RECOLOUR,
                      BTN_OFF="1c1c1e", BTN_ON="e9e8f8", TITLE_OFF="0a0a0b", TITLE_OFF_TEXT="ffffff", LIST_EDGE=FRAME_OFF[1],
                      FIELD="1c1c1e", FIELD_EDGE=None, PANEL_R=14, EDGE_W=2, TITLE_BAR=True),
    "manager": dict(FRAME_ON=("b44be1",) * 3, FRAME_OFF=("4b2869",) * 3, FACE="1a2332", TEXT_ON="ffffff", TEXT_OFF="a4b1cd",
                    PLATE="111927", PANEL_EDGE="3e2359", TITLE_TEXT="ffffff", SEG_ON="b44be1", STYLE="flat", BG_FLAT="0b121f",
                    RECOLOUR=None, BTN_OFF="3e2359", BTN_ON="b44be1", TITLE_OFF="1a2332", TITLE_OFF_TEXT="a4b1cd",
                    LIST_EDGE="4b2869", FIELD="0f1724", FIELD_EDGE="4b2869", PANEL_R=14, EDGE_W=2, TITLE_BAR=True,
                    BANK_TEX="mgr_bank_bg.png",
                    # (2026-11-30, CTRL MixBus 2.3.0: the user) OGRE's framed on/off buttons in the Manager's colours
                    SWITCH_FRAMED=(("8a3bb0", "c870f0", "a654d0"), ("2c1a40", "4b2869", "3a2154"), "0f1724")),
    # (2026-11-29, CTRL Ogre's own skin, the user's picture) OGRE: ASHEVILLE's framed look in black -- the banks the user's brushed
    # black picture (art/src/ogre_bank_bg.png, BANK_TEX) with a light border and title bar, the page black
    "ogre": dict(FRAME_ON=FRAME_ON, FRAME_OFF=FRAME_OFF, FACE="161618", TEXT_ON=TEXT_ON, TEXT_OFF=TEXT_OFF, PLATE="101012",
                 PANEL_EDGE="c8c8cc", TITLE_TEXT="0a0a0b", SEG_ON=SEG_ON, STYLE="framed", BG_FLAT="060607", RECOLOUR=RECOLOUR,
                 BTN_OFF="1c1c1e", BTN_ON="e9e8f8", TITLE_OFF="0a0a0b", TITLE_OFF_TEXT="ffffff", LIST_EDGE=FRAME_OFF[1],
                 FIELD="161618", FIELD_EDGE=None, PANEL_R=10, EDGE_W=2, TITLE_BAR=True, BANK_TEX="ogre_bank_bg.png", PAGE_TEX="ogre_page_bg.png",
                 TITLE_TAB=True, INNER_SHADOW=True),
    # (2026-11-28, CTRL DJ 1.1.4) BETA, the house purple, for a plugin whose BETA is drawn here (CTRL DJ's): the page 570059, the banks
    # 33033c in a thin light grey line, near-square corners, no title bar (the layout writes the titles in the house pink), flat
    # buttons BTN_OFF / BTN_ON with the house letters, a closed menu a dark box with no border (tools/palette.py)
    "beta": dict(FRAME_ON=("8a52e8",) * 3, FRAME_OFF=("d6d6d6",) * 3, FACE="2a002b", TEXT_ON="ffffff", TEXT_OFF="c9b6d0",
                 PLATE="33033c", PANEL_EDGE="d6d6d6", SEG_ON="8a52e8", STYLE="flat", BG_FLAT="570059",
                 RECOLOUR=((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0)), BTN_OFF="58217e", BTN_ON="8a52e8", TITLE_OFF="2a002b",
                 TITLE_OFF_TEXT="c9b6d0", LIST_EDGE="d6d6d6", FIELD="2a002b", FIELD_EDGE=None, PANEL_R=0, EDGE_W=1, TITLE_BAR=False,
                 # (2026-11-30, CTRL MixBus 2.3.0: the user's pictures and picks) the user's city workshop behind the banks, graded to plum;
                 # the banks the grain of the user's brushed metal in a deep plum (hue 285, the knob's purple much darker), a slight shadow
                 # inside the border, a soft one outside; the titles magenta; OGRE's framed on/off buttons in the knob's purple
                 PAGE_TEX="beta_page_bg.png", BANK_GRAIN="beta_bank_bg.png", BOX_SHADOWS=True, TITLE_TEXT="ff0bff", TITLE_ON_TEXT="ffffff",
                 PAGE_GRADE=(((6, 2, 8), (34, 9, 42), (84, 24, 103), (160, 70, 190), (236, 190, 246)), 0.20, 0.80),
                 BANK_COLOURS=((20, 6, 25), (50, 15, 62), (84, 24, 103), (134, 39, 165)),
                 SWITCH_FRAMED=(("8e44b0", "d08af5", "b064dc"), ("3a1846", "5e2a72", "4a2058"), "1a0820")),
}
EDGE_W, TITLE_BAR = 2, True
TITLE_TAB = False  # (2026-11-29, OGRE: the user's picture) a titled bank: a band across its top and a slanted tab in its middle for the title
TAB_W, TAB_SLANT, TAB_BAND = 180, 12, 6   # the tab's width at its foot, its sides' slant, the band's height (inside the border)
INNER_SHADOW = False   # (2026-11-29, OGRE: the user) a soft shadow just inside a bank's border and tab, so they sit into the picture
PAGE_TEX = None   # (2026-11-29, OGRE: the user's ogrebackground.png) a picture in art/src/ behind all the banks (the page)
BANK_TEX = None   # (2026-11-29) a picture in art/src/ filling every bank (MANAGER: the user's managerskinbg), fitted to each bank
# (2026-11-30, CTRL MixBus 2.3.0's BETA, for every plugin) PAGE_GRADE (ramp, keep, dim): the page picture's lightness through ramp, keep
# of its own colour mixed back, then dim as bright; BANK_GRAIN: a picture in art/src/ whose fine grain alone (smoothed along the brush)
# fills each bank, coloured from BANK_COLOURS (dark .. light) under a soft light from the top; BOX_SHADOWS: a slight shadow inside each
# bank's border and a soft one outside it; SWITCH_FRAMED (ring on, ring off, face): the on/off buttons framed (switch())
PAGE_GRADE = BANK_GRAIN = BOX_SHADOWS = SWITCH_FRAMED = BANK_COLOURS = None
TITLE_ON_TEXT = None   # (2026-11-30) a lit title switch's letters (title_bar()), else TITLE_TEXT (BETA: white on the purple bar)
GRAIN_SHEEN, GRAIN_GAIN, GRAIN_BRUSH = (104, 66), 2.8, 14
INNER_SH, OUTER_SH = (5, 2, 150), (3, 9, 150)   # (offset down, blur, darkness)
BTN_OFF, BTN_ON, TITLE_OFF, TITLE_OFF_TEXT, LIST_EDGE, FIELD, FIELD_EDGE = "1c1c1e", "e9e8f8", "0a0a0b", "ffffff", FRAME_OFF[1], "1c1c1e", None
THEME = "asheville"


def use(name):
    """Draw in palette name ("asheville", "manager", "ogre", "beta") from now on."""
    global THEME
    t = dict(THEMES[name])
    t.setdefault("BANK_TEX", None)
    t.setdefault("PAGE_TEX", None)
    t.setdefault("TITLE_TAB", False)
    t.setdefault("INNER_SHADOW", False)
    for k in ("PAGE_GRADE", "BANK_GRAIN", "BOX_SHADOWS", "SWITCH_FRAMED", "BANK_COLOURS", "TITLE_ON_TEXT"):
        t.setdefault(k, None)
    if t["RECOLOUR"] is None:
        t["RECOLOUR"] = _fit_affine(_HOUSE_TO_MGR)
    globals().update(t)
    THEME = name


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def lerp(a, b, t):
    a, b = (rgb(a) if isinstance(a, str) else a), (rgb(b) if isinstance(b, str) else b)
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def _font(font_path, px):
    return ImageFont.truetype(font_path("TitilliumWeb-Bold.ttf"), px)


def square(word, t, w, h, font_path, px=None, framed=None):
    """A button, w x h, t 0 (off) .. 1 (on). In the palette's STYLE, or (framed, CTRL MixBus 2.3.0: the user, OGRE's on/off buttons in
    another skin's colours) the framed look with framed = (frame_on, frame_off, face): three ring colours each, outer / middle / inner."""
    global FRAME_ON, FRAME_OFF, FACE
    if framed:
        keep = FRAME_ON, FRAME_OFF, FACE, STYLE
        FRAME_ON, FRAME_OFF, FACE = framed
        globals()["STYLE"] = "framed"
        try:
            return square(word, t, w, h, font_path, px)
        finally:
            FRAME_ON, FRAME_OFF, FACE = keep[:3]
            globals()["STYLE"] = keep[3]
    W, H = w * SS, h * SS
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if STYLE == "flat":   # the Manager's button: flat and rounded, the dimmed purple .. the purple, grey-blue .. white letters
        d.rounded_rectangle((0, 0, W - 1, H - 1), 8 * SS, fill=lerp(BTN_OFF, BTN_ON, t) + (255,))
        if word:
            lines = word.split("\n")
            px = px or (15 if len(lines) == 1 and len(word) <= 4 else 12)
            d.multiline_text((W / 2, H / 2 + SS), word, font=_font(font_path, px * SS), fill=lerp(TEXT_OFF, TEXT_ON, t) + (255,),
                             anchor="mm", align="center", spacing=-2 * SS)
        return im.resize((w, h), Image.LANCZOS)
    r = 10 * SS
    rings = [lerp(a, b, t) for a, b in zip(FRAME_OFF, FRAME_ON)]
    d.rounded_rectangle((0, 0, W - 1, H - 1), r, fill=(18, 18, 20, 255))
    for inset, c in zip((1.0, 2.5, 4.5), rings):
        k = int(inset * SS)
        d.rounded_rectangle((k, k, W - 1 - k, H - 1 - k), r - k // 2, fill=c + (255,))
    k = int(6.5 * SS)
    d.rounded_rectangle((k, k, W - 1 - k, H - 1 - k), max(SS, r - k), fill=rgb(FACE) + (255,))
    if word:
        lines = word.split("\n")
        px = px or (15 if len(lines) == 1 and len(word) <= 4 else 12)
        d.multiline_text((W / 2, H / 2 + SS), word, font=_font(font_path, px * SS), fill=lerp(TEXT_OFF, TEXT_ON, t) + (255,),
                         anchor="mm", align="center", spacing=-2 * SS)
    return im.resize((w, h), Image.LANCZOS)


def fit_px(word, w, font_path, start=14, pad=10):
    """(2026-11-30) the largest letter size, up to start, at which word fits inside a framed button w wide (its ring and pad clear)."""
    for px in range(start, 8, -1):
        if _font(font_path, px).getlength(word) <= w - 2 * pad:
            return px
    return 9


def switch(word, t, w, h, font_path, px=None):
    """An on/off button: square(), framed (SWITCH_FRAMED) in the palettes that have it (BETA, MANAGER)."""
    return square(word, t, w, h, font_path, px, framed=SWITCH_FRAMED)


def _lut(ramp):
    out = []
    for c in range(3):
        for v in range(256):
            t = v / 255.0 * (len(ramp) - 1)
            i = min(int(t), len(ramp) - 2)
            f = t - i
            out.append(round(ramp[i][c] + (ramp[i + 1][c] - ramp[i][c]) * f))
    return out


def _grade(im):
    ramp, keep, dim = PAGE_GRADE
    lum = im.convert("L")
    tinted = Image.merge("RGB", (lum, lum, lum)).point(_lut(ramp))
    return Image.blend(tinted, im.convert("RGB"), keep).point(lambda v: round(v * dim))


def brushed(w, h):
    """BANK_GRAIN's fine grain, smoothed along the brush, coloured from BANK_COLOURS under a soft light from the top: a w x h bank face."""
    from PIL import ImageChops, ImageFilter
    lum = bank_texture(w, h, BANK_GRAIN).convert("L")
    detail = ImageChops.subtract(lum, lum.filter(ImageFilter.GaussianBlur(24)), 1.0, 128)
    grain = detail.resize((max(1, w // GRAIN_BRUSH), h), Image.BOX).resize((w, h), Image.BICUBIC)
    grain = Image.blend(grain, detail.filter(ImageFilter.GaussianBlur(0.6)), 0.25)
    val = Image.new("L", (w, h))
    gp, vp = grain.load(), val.load()
    for y in range(h):
        light = GRAIN_SHEEN[0] + (GRAIN_SHEEN[1] - GRAIN_SHEEN[0]) * y / max(1, h - 1)
        for x in range(w):
            vp[x, y] = max(0, min(255, round(light + GRAIN_GAIN * (gp[x, y] - 128))))
    return Image.merge("RGB", (val, val, val)).point(_lut(BANK_COLOURS))


def tab_poly(cx, w_bank, h, scale=1):
    """TITLE_TAB's tab (x relative to the bank's left, cx its centre), in pixels * scale: the band's foot to h, the foot TAB_W wide
    (at most the bank's width less 40), the sides slanting TAB_SLANT outward to the band."""
    tw = min(TAB_W, w_bank - 40) / 2.0
    b = TAB_BAND
    return [((cx - tw - TAB_SLANT) * scale, b * scale), ((cx - tw) * scale, h * scale), ((cx + tw) * scale, h * scale),
            ((cx + tw + TAB_SLANT) * scale, b * scale)]


def title_bar(word, on, w, h, font_path, px=18, top_round=True):
    """A bank's title bar as a button: on = light grey with black letters, off = black with white letters (the user's spec).
    TITLE_TAB (OGRE): the band across the bank's top and the tab, see-through elsewhere; on = the light tab, dark letters; off = a dark
    tab outlined in the light grey, light letters."""
    W, H = w * SS, h * SS
    if TITLE_TAB:
        im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        edge = rgb(PANEL_EDGE) + (255,)
        # (the band itself is the bank picture's, its corners rounded with the bank's: a square one here stuck out past them)
        poly = tab_poly(w / 2.0, w + 4, h, SS)
        d.polygon(poly, fill=edge)
        if not on:
            inner = [(poly[0][0] + 3 * SS, poly[0][1]), (poly[1][0] + 2 * SS, poly[1][1] - 2 * SS), (poly[2][0] - 2 * SS, poly[2][1] - 2 * SS),
                     (poly[3][0] - 3 * SS, poly[3][1])]
            d.polygon(inner, fill=rgb("1c1c1f") + (255,))
        d.text((W / 2, (TAB_BAND + (h - TAB_BAND) / 2) * SS), word, font=_font(font_path, px * SS),
               fill=(rgb(TITLE_TEXT) if on else rgb("e8e8ec")) + (255,), anchor="mm")
        return im.resize((w, h), Image.LANCZOS)
    fill = rgb(PANEL_EDGE if THEME == "asheville" else BTN_ON) if on else rgb(TITLE_OFF)
    r = PANEL_R * SS
    im = Image.new("RGBA", (W, H + (r if top_round else 0)), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if top_round:                                           # the top corners rounded as the bank's, the bottom square
        d.rounded_rectangle((0, 0, W - 1, H - 1 + r), r, fill=fill + (255,))
        im = im.crop((0, 0, W, H))
        d = ImageDraw.Draw(im)
    else:
        d.rectangle((0, 0, W - 1, H - 1), fill=fill + (255,))
    d.text((W / 2, H / 2 + SS), word, font=_font(font_path, px * SS), fill=(rgb(TITLE_ON_TEXT or TITLE_TEXT) if on else rgb(TITLE_OFF_TEXT))
           + (255,), anchor="mm")
    return im.resize((w, h), Image.LANCZOS)


def menu_field(w, h, font_path):
    if STYLE == "flat":   # the Manager's field: its deep panel blue, outlined in the border purple
        big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        ImageDraw.Draw(big).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), 8 * SS, fill=rgb(FIELD) + (255,),
                                              outline=rgb(FIELD_EDGE) + (255,) if FIELD_EDGE else None, width=2 * SS)
        im = big.resize((w, h), Image.LANCZOS)
    else:
        im = square("", 0.0, w, h, font_path)
    d = ImageDraw.Draw(im)
    x, y = w - 18, h // 2
    d.polygon([(x - 6, y - 3), (x + 6, y - 3), (x, y + 4)], fill=rgb(TEXT_ON) + (255,))
    return im


def menu_list(w, h):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), 8 * SS, fill=rgb(PLATE) + (255,),
                                         outline=rgb(LIST_EDGE) + (255,), width=2 * SS)
    return im.resize((w, h), Image.LANCZOS)


def background(src_path, W=PAGE_W, H=PAGE_H):
    if PAGE_TEX:
        src_path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "art", "src", PAGE_TEX)
    elif BG_FLAT:   # the Manager's page: one flat colour
        return Image.new("RGBA", (W, H), rgb(BG_FLAT) + (255,))
    src = Image.open(src_path).convert("RGB")
    k = max(W / src.width, H / src.height)
    im = src.resize((max(W, round(src.width * k)), max(H, round(src.height * k))), Image.LANCZOS)
    x, y = (im.width - W) // 2, (im.height - H) // 2
    im = im.crop((x, y, x + W, y + H))
    return (_grade(im) if PAGE_GRADE else im).convert("RGBA")


def bank_texture(w, h, name=None):
    """BANK_TEX (or name) scaled to cover a w x h bank (its middle kept), RGB."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = Image.open(os.path.join(root, "art", "src", name or BANK_TEX)).convert("RGB")
    k = max(w / src.width, h / src.height)
    im = src.resize((max(w, round(src.width * k)), max(h, round(src.height * k))), Image.LANCZOS)
    x, y = (im.width - w) // 2, (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))


def faceplate(panels, bg_path, panel_y, panel_h):
    """panels: (x, w, title) in page coordinates; panel_y, panel_h: the banks' top (page y, i.e. layout y less 86) and height.
    A panel may also be (x, w, title, y, h) for a bank of its own height."""
    W, H = PAGE_W, PAGE_H
    page = background(bg_path)
    rnd = random.Random(2026)
    sw, sh = W // 16, H
    streak = Image.new("L", (sw, sh))
    streak.putdata([128 + int(rnd.gauss(0, 5)) for _ in range(sw * sh)])
    streak = streak.resize((W, H), Image.BILINEAR)
    grain = Image.new("L", (W, H))
    grain.putdata([128 + int(rnd.gauss(0, 3)) for _ in range(W * H)])
    base = rgb(PLATE)
    if STYLE == "flat":   # the Manager's banks: flat panel blue, no brushing
        streak = grain = Image.new("L", (W, H), 128)
    plate = Image.merge("RGB", [Image.eval(Image.blend(streak, grain, 0.5), lambda v, b=b: max(0, min(255, b + (v - 128))))
                                for b in base])
    edge, r, th, e = rgb(PANEL_EDGE), PANEL_R, TITLE_H, EDGE_W
    if BOX_SHADOWS:   # the soft shadow outside every bank, under them all
        from PIL import ImageFilter
        dy, blur, dark = OUTER_SH
        sh = Image.new("L", (W, H), 0)
        for p in panels:
            x, w = p[0], p[1]
            y, h = (p[3], p[4]) if len(p) > 3 else (panel_y, panel_h)
            ImageDraw.Draw(sh).rectangle((x, y + dy, x + w - 1, y + h - 1 + dy), fill=dark)
        page.paste(Image.new("RGBA", (W, H), (0, 0, 0, 255)), (0, 0), sh.filter(ImageFilter.GaussianBlur(blur)))
    for p in panels:
        x, w, title = p[:3]
        title = title if TITLE_BAR else ""   # (BETA: no title bar; the layout writes the title)
        y, h = (p[3], p[4]) if len(p) > 3 else (panel_y, panel_h)
        big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        ImageDraw.Draw(big).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), r * SS, fill=edge + (255,))
        mask = Image.new("L", (w * SS, h * SS), 0)
        md = ImageDraw.Draw(mask)
        if title and TITLE_TAB and title != "F":               # OGRE: the plate below the band, less the tab ("F": a full-width bar)
            md.rounded_rectangle((e * SS, (e + TAB_BAND) * SS, w * SS - 1 - e * SS, h * SS - 1 - e * SS), max(0, r - e) * SS, fill=255)
            md.rectangle((e * SS, (e + TAB_BAND) * SS, w * SS - 1 - e * SS, (e + TAB_BAND + r) * SS), fill=255)
            md.polygon([(x + e * SS, y + e * SS) for x, y in tab_poly(w / 2.0 - e, w, th - e, SS)], fill=0)
        else:
            md.rounded_rectangle((e * SS, (th if title else e) * SS, w * SS - 1 - e * SS, h * SS - 1 - e * SS), max(0, r - e) * SS, fill=255)
            if title:
                md.rectangle((e * SS, th * SS, w * SS - 1 - e * SS, (th + r) * SS), fill=255)
        panel = big.resize((w, h), Image.LANCZOS)
        fill = brushed(w, h) if BANK_GRAIN else bank_texture(w, h) if BANK_TEX else plate.crop((x, y, x + w, y + h))
        m = mask.resize((w, h), Image.LANCZOS)
        panel.paste(fill, (0, 0), m)
        if BOX_SHADOWS:   # the slight shadow inside the border: a dark frame moved down and blurred, seen only inside it
            from PIL import ImageFilter
            dy, blur, dark = INNER_SH
            fr = Image.new("L", (w + 4 * blur, h + 4 * blur), 255)
            ImageDraw.Draw(fr).rectangle((2 * blur + e, 2 * blur + e + dy, 2 * blur + w - 1 - e, 2 * blur + h - 1 - e + dy), fill=0)
            fr = fr.filter(ImageFilter.GaussianBlur(blur)).crop((2 * blur, 2 * blur, 2 * blur + w, 2 * blur + h))
            from PIL import ImageChops
            panel.paste(Image.new("RGBA", (w, h), (0, 0, 0, 255)), (0, 0), ImageChops.multiply(fr.point(lambda v: v * dark // 255), m))
        if INNER_SHADOW:                                   # dark where the plate meets the border, fading inward over a few px
            from PIL import ImageFilter, ImageChops
            out_ = Image.eval(m, lambda v: 255 - v).filter(ImageFilter.GaussianBlur(5))
            sh = ImageChops.multiply(out_, m).point(lambda v: min(255, int(v * 2.6)))
            panel.paste(Image.new("RGBA", (w, h), (0, 0, 0, 255)), (0, 0), sh.point(lambda v: v * 210 // 255))
        page.alpha_composite(panel, (x, y))
    return page.convert("RGB")


def recolour(path):
    im = Image.open(path).convert("RGBA")
    res = im.convert("RGB").convert("RGB", tuple(v for row in RECOLOUR for v in row)).convert("RGBA")
    res.putalpha(im.getchannel("A"))
    return res


def swap(im, pairs):
    """A copy of picture im with each exact colour of pairs ((house hex, new hex), ...) replaced, alpha kept: for pictures whose
    other colours must stay as they are (a meter's green, amber and red segments)."""
    im = im.convert("RGBA")
    m = {rgb(a): rgb(b) for a, b in pairs}
    im.putdata([m.get(p[:3], p[:3]) + (p[3],) for p in im.getdata()])
    return im


def save_all(outputs, out_dir, check):
    """outputs: {name: image}. Writes them (or, with check, lists the ones out of date); returns the bad names."""
    bad = []
    os.makedirs(out_dir, exist_ok=True)
    for name, im in outputs.items():
        path = os.path.join(out_dir, name)
        if check:
            if not os.path.exists(path) or Image.open(path).convert("RGBA").tobytes() != im.convert("RGBA").tobytes():
                bad.append(name)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        im.save(path, optimize=False)
    return bad
