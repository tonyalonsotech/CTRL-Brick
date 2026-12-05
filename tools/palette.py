"""CTRL Brick's colours, in one place (its own look, the user's design 2026-12-04: not the house purple). tools/gen_layout.py writes
them as the layout's theme_* lines, tools/gen_brick_art.py draws the page pictures with them."""

DARK = "050a20"        # the page with COLOR all the way down: an extremely dark blue
TEXT = "ffffff"        # names and values
INK = "0c0a12"         # the cartoon outlines (= tools/brick_knobs.py INK)
PLATE = "0d1236"       # the dark plates the values sit on (readable over the rainbow)
# the rainbow with COLOR all the way up: a diagonal gradient through these, left to right
RAINBOW = ["ff2d55", "ff8a1a", "ffd21a", "3ddc5a", "1ec8ff", "4a6bff", "b04cff", "ff3fbf"]


def rgb(hexstr):
    return tuple(int(hexstr[i:i + 2], 16) for i in (0, 2, 4))
