# Changelog

## 1.2.0 (release, 2026-12-05)

A packaging release for the Open MPC catalog review: the sound and the controls are those of 1.1.0. Tested on MPC One (Gen2)
and Force, MPC OS 3.10.1.

- Packaged with mpc-vst-plugins' current `tools/release.py` (main at c74d1e8), so the zips carry the current `install.sh` and
  `uninstall.sh`: they install into `<drive>/VST2 Plugins` on MPC OS 3.10.1 and later (Gen 2 has no `/sdcard`), search external
  drives, cope with exFAT drives and support the MPC Sample.
- The AGPL-3.0 licence text (`LICENSE`) now ships in the plugin folder of both zips (`--extra LICENSE:LICENSE`).

## 1.1.0 (release, 2026-12-05)

The first release of CTRL Brick: 1.0.5 with the midground on the BRICK page only (not UTILITY). Tested on MPC One (Gen2) and Force,
MPC OS 3.10.1.

- `docs/preview.png` is the user's own screenshot: the Sounds tile (`art/tile.png`, `tools/preview_tile.py`), the catalog card and
  CTRL Manager's picture. `tools/gen_brick_art.py` no longer writes it (`--show DIR` draws the pages for a look).
- Description (Plugin Manager, catalog, CTRL Manager): "Maximum loudness. Zero unwanted distortion. CTRL Brick pushes your sound to
  the limit while preserving its clarity and character."

## 1.0.5 (development, 2026-12-05)

- UTILITY's left bank is MIX (the user's spec): DRY/WET (the untouched input, delayed to line up, against the effect; full wet at
  Init) and OUTPUT after everything (-inf to +12 dB, 0 dB at Init), on Q-Link bank A of the UTILITY page. New parameters appended:
  `dry_wet`, `post_out` and their value pictures.
- The user's midground (`docs/Midbg.png`: steel pillars and a concrete floor) over the rainbow and under everything else, on both
  pages.

## 1.0.4 (development, 2026-12-05)

- Louder (the user asked for 8 to 12 dB of loudness at full settings, aiming at -2 LUFS): short hits (a kick's attack, a snare) now
  go into the oversampled clipper and are shaved there instead of turning the whole mix down; the compressor's slow envelope holds
  its gain 25 ms (steady sound never moves within a cycle, so it stays clean) and both envelopes and the limiter recover faster. On
  the LUFS test beat (-15.5 LUFS, peaks -1 dBFS): -4.9 LUFS with every knob at maximum (+10.6 dB; 1.0.3: -6.2, +9.3), -5.6 at
  full BRICK alone; a steady tone at full BRICK 0.5 % distortion. -2 LUFS is not reachable cleanly: a full-scale sine is -3 LUFS,
  and even letting steady sound clip at 20 % distortion the test beat stops near -3.7.
- From 42 bricks, a soft clip of the highs only (above 5 kHz, at 4x oversampling), growing to 55 (the user's spec): a full-scale
  steady 5 kHz tone gets about 2.7 % at 55; 1 kHz is untouched.

## 1.0.3 (development, 2026-12-05)

- BRICK no longer stops at 53 turning up or at 2 turning down (1.0.2 on the device): MPC keeps its own value during a turn and stops
  sending at the end of its range, which left the knob up to 20 steps short. The one-step window is now 1 % (5 steps) and the engine
  counts the last 5 steps at each end as the end (0 with no drive, 55 with all of it).
- Each brick appears whole as the count rises (no fade); the poses change without in-betweens.
- No Q-Link ring on any page.
- ABOUT shows the user's logo (`docs/logo.png`).
- The BRICK knob is centred between the IN meter and the character, the INPUT / COLOR / OUTPUT column between the character and the
  OUT meter.

## 1.0.2 (development, 2026-12-05)

- Fixed from the user's 1.0.1 screenshot: the names showed twice and the wall as a thin column of every frame at once. MPC draws a
  display strip wider than it is tall as the whole picture shrunk into its box; every strip is now taller than wide (the names
  repeat, the brick rows and the top have blank frames after their own), and `tools/gen_layout.py` refuses a wider one.
- BRICK has 512 knob steps (the user's spec): a whole number 0..511 on the wire, so each Q-Link event or wheel click moves one step;
  the count rises one brick per 9.209 steps (55 at step 507), still shown as 0..55 with its lit ticks.

## 1.0.1 (development, 2026-12-05)

The first build of CTRL Brick (UID `ctbk`), the user's design (2026-12-04), started from PluginTemplate.

- Four knobs on one Q-Link bank: BRICK, INPUT, COLOR, OUTPUT. No MIX column: the user's pages, not the house columns.
- The sound (`src/engine/brick_dsp.c`), after the user's spec (`docs/source/brick.pdf`): 25 Hz high-pass, BRICK drive (0 to +30 dB),
  COLOR pre-emphasis, a lookahead compressor, a 4x oversampled soft clipper, COLOR de-emphasis, OUTPUT, a lookahead brickwall
  limiter at -0.3 dBFS. Tuned to stay clean at full drive (tests: a steady tone at full BRICK about 0.01 % distortion; about +6.7 dB
  louder on the test mix). Latency 147 samples (3.3 ms). Init passes the sound through untouched.
- The page (`tools/gen_brick_art.py`): the big BRICK knob after the user's example, one lit tick per brick (0 to 55, 30 in the
  middle); the user's character (art/src/frame1-3.png) behind a wall that grows a brick at a time with the count
  (`tools/brick_anim.py`: frame1 at 0, frame2 at 30, frame3 at 55); three mismatched, slightly broken cartoon knobs
  (`tools/brick_knobs.py`); the page from an extremely dark blue to a bright rainbow with COLOR.
- (2026-12-05, the user's changes before the first device build) Smoother: each brick fades in over two half steps; the user's six
  new standing poses (frame1_1..1_6, fitted to frame1's height and width) between frame1 and frame2, with a half dissolve before
  each change; the rainbow as two layers (about 70 shades instead of 12). IN meter far left and OUT meter far right on BRICK, cartoon
  bricks with a red clip border, their dB numbers under them. The values (BRICK as just the count) are outlined text right on the
  rainbow, no plates. The name and version moved to a new UTILITY page: both meters, UTILITY (empty for now), DSP (load, peak,
  overloads, build, RESET PEAK) and ABOUT.
