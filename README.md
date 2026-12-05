# CTRL Brick

An MPC plugin (MPC One, Live, X, Force: Gen 1 and Gen 2), built on [mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins):
a loudness maximizer with one big knob.

Maximum loudness. Zero unwanted distortion. CTRL Brick pushes your sound to the limit while preserving its clarity and character.

![CTRL Brick](docs/preview.png)

## The controls

Two pages: BRICK (the four knobs, one Q-Link bank: BRICK, INPUT, COLOR, OUTPUT on Q-Links 1 to 4) and UTILITY.

| Knob | Range | What it does |
|---|---|---|
| BRICK | 0 to 55 (the bricks in the wall): 512 knob steps, one brick per 9.209 of them; the last 5 steps at each end count as the end | Drive into the maximizer, 0 to +30 dB; the compressor's ratio rises with it (1:1 to 50:1) |
| INPUT | -inf to +24 dB, 0 dB at 0.70 | Level into the plugin |
| COLOR | 0 to 100 % | Brightness (a high shelf and a presence bell before the clipper, half of it taken back after) and a little saturation |
| OUTPUT | -inf to +12 dB, 0 dB at 0.80 | Output level. It sits before the limiter: down is a plain trim, up pushes the limiter (the output is 16-bit, so gain after the ceiling would clip) |

Init (everything at its default: BRICK 0, COLOR 0, both gains 0 dB) passes the sound through untouched, 3.3 ms later.

## The sound

`src/engine/brick_dsp.c`, after the spec in `docs/source/brick.pdf` (local only):

```
in -> INPUT -> 25 Hz high-pass -> BRICK drive -> COLOR boost -> lookahead compressor -> 4x oversampled soft clipper
   -> COLOR de-emphasis -> OUTPUT -> lookahead brickwall limiter (-0.3 dBFS) -> out
```

Tuned for clean loudness (1.0.4). A slow envelope (100 ms attack, 25 ms hold, 60 ms release) keeps steady sound under the
clipper's knee and never moves within a cycle, so a steady tone at full BRICK comes out with about 0.5 % distortion; short hits
(a kick's attack, a snare) go past it into the 4x oversampled clipper and are shaved there, which is where most of the loudness
comes from. From 42 bricks a soft clip of the highs only (above 5 kHz) joins in, stronger up to 55. On a test beat at -15.5 LUFS
(peaks -1 dBFS) every knob at maximum gives -4.9 LUFS (+10.6 dB), full BRICK alone -5.6. The brickwall limiter holds the ceiling
(tested with +24 dB of input and +12 dB of OUTPUT). Latency: 147 samples (3.3 ms).

## The pages

The user's design (2026-12-04/05), its own cartoon look, not the house columns. `tools/gen_layout.py` places it;
`tools/gen_brick_art.py` draws every picture into `art/` (Pillow only, under a minute; `--check` compares a stamp of the generators,
the source pictures and the version; `--show DIR` draws both pages as MPC shows them).

**BRICK**

- **Far left and far right:** the IN meter (after INPUT) and the OUT meter (the plugin's output), stereo pairs of little bricks,
  green to red, the top one with a red clip border; the peak in dB (held 1 s) under each.
- **Left:** centred between the IN meter and the character (frame1's width: `gen_layout.py` `CHAR_X`), the big BRICK knob, after the user's example (`art/src/bigknob_example.png`): one tick per brick, lit up to the count,
  the count under it. It is two display strips (`art/bigknob_a/b.png`: MPC draws a strip up to about 12288 px tall). An invisible
  knob (r=59, the largest a knob strip can be) lies on its centre for touch and the Q-Link.
- **Middle:** the character (`tools/brick_anim.py`), cut from the user's pictures `art/src/frame1.png`, `frame1_1..1_6.png`,
  `frame2.png`, `frame3.png`. A wall grows in front of the builder a whole brick at a time: frame1 and the six
  standing poses (smug to worried) up to 29 bricks, frame2 (scared) at 30 (seven full rows), frame3 at 55. The
  standing poses are fitted to frame1's height, position and head and chest width (the user's frame1_1..1_6 are drawn wider). It is layered: the pose, one strip per
  brick row (bottom first), and the top (frame3's hat and hands), each a display strip the engine sets (`plugin.c` `pictures()`;
  `brick_anim.py --check-c` checks that both agree).
- **Right:** centred between the character and the OUT meter, INPUT, COLOR and OUTPUT, each a different cartoon knob, a little broken (`tools/brick_knobs.py`), its name and value
  under it.
- **Behind everything:** the user's midground (`docs/Midbg.png`, steel pillars and a concrete floor; the BRICK page only) over the rainbow;
  under it, an extremely dark blue page (COLOR 0) under two full-page rainbow layers whose opacities the engine sets
  from COLOR (8 + 10 pictures giving about 70 shades, under 5 % apart, up to the full rainbow). MPC draws those layers over the
  layout's own text, so every name, title and value is a picture of its own: outlined white text right on the rainbow.

**UTILITY:** both meters at the far left, then the three CTRL banks: MIX (DRY/WET, full wet at Init, and OUTPUT after everything, 0 dB at Init: Q-Link bank A), DSP (DSP LOAD,
DSP PEAK, OVERLOADS, BUILD, RESET PEAK, as CTRL MultiBand's), ABOUT (the user's `docs/logo.png`, the name, the credit and the version: drawn from
`vst.json`, so the art's stamp changes with it). No SKIN menu: the plugin is its own look.

No Q-Link ring on any page, to keep them clean (`gen_layout.py` `QLINK_RINGS = False`: `tools/skin_post.py` skips
`qlink_rings.py`).

BRICK moves in 512 steps (the user's spec): on the wire it is a whole number 0..511 (`tools/gen_params.py` `STEPPED`: the wrapper's
`"display": "int"` with `"nudge_pct": 1`), so each Q-Link event is one step; a fast spin or a drag sets it outright. MPC keeps its
own value during a turn and stops sending at the end of its range, which can leave the knob up to 5 steps short of an end (1.0.2,
with 4 %: 20 steps, stuck at 53 and at 2), so the engine counts the last 5 steps at each end as that end (0 and no drive, 55 and all
of it). One brick per 9.209 steps, each appearing whole.

Every display strip is taller than it is wide: MPC draws a wider strip as the whole picture shrunk into its box (found on the
device with 1.0.1: the names doubled, the wall a thin column). The names repeat their picture, the brick rows and the top have
blank frames after their own (`brick_anim.py` `ROW_FRAMES`, `TOP_FRAMES`), and `gen_layout.py` refuses a wider strip.

The page redraws at most ten times a second (the platform polls the engine's display every 100 ms), so a fast knob turn skips
steps; a slow one shows every brick and every shade.

The pictures cost about 125 MB of the MPC's RAM when the plugin loads (the two rainbow layers are about 58 MB of it):
`tools/mpc_mem.sh` measures it.

## Building

```
python3 tools/gen_params.py && python3 tools/gen_layout.py && python3 tools/gen_brick_art.py
tests/run_tests.sh
tools/build_device.sh
```

Needs Docker (with QEMU binfmt for arm32/arm64) and Python 3 with Pillow. The mpc-vst-plugins checkout is found as
`../mpc-vst-plugins` (or set `MPC_VST_PLUGINS`), pinned to upstream 20f91bf.

## Releasing

1. Set `"version"` in `vst.json` (`major*1000 + minor*100 + patch*10`: 2100 = 2.1.0). A new plugin starts at 1.0.1 (`"version": 1010`).
   Test builds go up in the third digit (2.0.1, 2.0.2, ...); a release goes up in the second and resets the third (2.1.0, 2.2.0, ...)
   (the user's rule, 2026-11-13). Add a `CHANGELOG.md` entry.
2. `tools/build_device.sh`, then `tools/make_release.sh`: it writes both zips to `dist/` and points the catalog screenshot at the
   new tag. If you have a CPU bench result, put it in `build/bench.txt` first (Gen 1 device only). It also makes the MPC OS 3.10.1
   parts (`tools/vst2_zips.py`): the plugin folder's `plugin.json` gets `"format": "vst2"`, each zip is checked with upstream's
   `catalog_check.py --catalog`, and the folder-only zips `<Name>-<ver>-Gen2.zip` / `-Gen1.zip` are written. On MPC OS 3.10.1
   or later the user copies that folder into `<drive>/VST2 Plugins/` (Preferences > Enhancements: Enable Enhancements and
   External Plugin Support on); the internal drive's folder needs an MPC restart, a USB stick or SD card does not.
   MPC's Sounds tile (the user's rule, 2026-12-02) is `docs/preview.png`: add `"tile": "art/tile.png"` to `vst.json` and run
   `python3 tools/preview_tile.py` (it fits the whole picture to the 270 x 110 tile) whenever the preview changes, before building.
3. Commit `docs/preview.png` and the rest, tag `v<version>`, and publish the GitHub release with both zips (and the two
   folder-only zips, for 3.10.1 users installing by hand).
4. Add `tested.json` entries for the devices you tested this version on. A Gen 2 device name must contain "Gen2", e.g.
   `{ "version": "2.0.0", "device": "MPC One (Gen2)", "firmware": "3.10", "date": "2026-11-09" }`
   (on MPC OS 3.10.1: `"firmware": "3.10.1"`).
5. First release only: open a PR to open-mpc/mpc-vst-plugins adding `catalog/<id>.json` as `catalog/plugins/<id>.json`.
   Later releases: a PR with the new screenshot tag.

## Licence

AGPL-3.0-only (`LICENSE`), like CTRL MixBus. To use another licence, change `LICENSE`, `catalog/<id>.json` and
`tools/make_release.sh` `--license` together.
