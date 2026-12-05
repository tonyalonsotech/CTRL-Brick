#!/usr/bin/env python3
"""Draw the knob strips with the user's dot rings (2026-11-29; it replaces tools/gen_knob_center.py's value rings) from the ringless
("plain") strips in art/, for the skins whose knobs are pictures (the house knob of BETA, ASHEVILLE's knobs from CTRL DJ's knobs/):

    tools/gen_knob_dots.py [--check]

  <plain>  ->  <ring> (tools/knob_dots.py "ring": every knob whose range starts at the left)
               <centre> ("center": a centre-focused knob: an EQ band, a pan, a balance, COARSE)
for each of JOBS whose plain strip is here. The MANAGER skin's knobs are drawn with the same rings by tools/mgr_knob.py.
Deterministic.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import knob_dots  # noqa: E402

ROOT = knob_dots.ROOT
JOBS = (("knob_plain_strip.png", "knob_strip.png", "knob_center_strip.png"),                  # BETA (the house knob)
        ("ash/knob_plain_strip.png", "ash/knob_strip.png", "ash/knob_center_strip.png"),      # ASHEVILLE
        ("knob_dj_plain_strip.png", "knob_dj_strip.png", "knob_dj_center_strip.png"),         # ASHEVILLE (CTRL DJ's names)
        ("knob_ash_plain_strip.png", "knob_ash_strip.png", "knob_ash_center_strip.png"))      # ASHEVILLE (CTRL MultiBand's names)


def main():
    check = "--check" in sys.argv
    jobs = [j for j in JOBS if os.path.exists(os.path.join(ROOT, "art", j[0]))]
    names = knob_dots.strips(ROOT, jobs, check)
    if check:
        if names:
            sys.exit("%s out of date (run tools/gen_knob_dots.py)" % ", ".join(names))
        print("the dotted knob strips are up to date")
    else:
        print("wrote %s" % ", ".join("art/" + n for n in names))


if __name__ == "__main__":
    main()
