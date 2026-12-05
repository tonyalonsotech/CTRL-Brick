#!/usr/bin/env python3
"""MPC's Sounds (instrument browser) tile, 270 x 110 (vst.json "tile": art/tile.png), from the plugin's docs/preview.png (the user's,
2026-12-02: "the relevant preview.png used for the sounds tile"): the whole picture fitted to the tile's height, over a blurred,
darkened copy of itself filling the sides. Shared by the CTRL plugins (a copy in each).

  python3 tools/preview_tile.py      writes art/tile.png
"""
import os
import sys

from PIL import Image, ImageEnhance, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 270, 110


def tile(root=ROOT):
    src = Image.open(os.path.join(root, "docs", "preview.png")).convert("RGBA")
    k = max(W / src.width, H / src.height)
    bg = src.resize((round(src.width * k), round(src.height * k)), Image.LANCZOS)
    x0, y0 = (bg.width - W) // 2, (bg.height - H) // 2
    bg = ImageEnhance.Brightness(bg.crop((x0, y0, x0 + W, y0 + H)).filter(ImageFilter.GaussianBlur(6))).enhance(0.45)
    k = min(W / src.width, H / src.height)
    fg = src.resize((round(src.width * k), round(src.height * k)), Image.LANCZOS)
    bg.alpha_composite(fg, ((W - fg.width) // 2, (H - fg.height) // 2))
    return bg


if __name__ == "__main__":
    out = os.path.join(ROOT, "art", "tile.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    tile().save(out, optimize=True)
    print("wrote", os.path.relpath(out, ROOT), file=sys.stderr)
