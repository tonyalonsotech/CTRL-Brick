# Changelog

## 1.4.0 (release, 2026-12-10)

The 1.3.6 test build as a release: the BRICK page redesigned round a live waveform, and a loudness meter. The sound is that of
1.2.0, and no parameter was renamed, moved or removed, so saved projects and presets load as before. Tested on MPC One (Gen2),
MPC OS 3.10.1.

- **Live waveform** (1.2.1-1.3.2): CTRL Brick's output, left over right, 16 beats across at the project tempo, with beat and bar
  lines, painted on the MPC screen by the plugin behind the steel pillars, the floor and the knobs. It pauses while a menu or popup
  covers the page.
- **One row of controls on the floor** (1.3.5, 1.3.6): the builder, INPUT, BRICK (centred), OUTPUT, COLOR. Q-Link bank A follows
  the row: INPUT, BRICK, OUTPUT, COLOR (was BRICK, INPUT, COLOR, OUTPUT). The BRICK knob is smaller, turns smoothly and shows the
  count on its ring and on the wall (no number); the small knobs have no backgrounds.
- **LUF meter** (1.2.5, 1.2.6): on the BRICK page the OUT pair is a stereo loudness meter (ITU-R BS.1770, K-weighted): the bars show
  each channel's momentary loudness (400 ms) from -40 to 0 LUFS, the number both channels' short-term loudness (3 s). UTILITY keeps
  the OUT meter.
- **COLOR** (1.3.1): the page is always the full rainbow; the COLOR knob itself turns from white to yellow.
- **The builder** is smaller, on the floor (1.2.1, 1.2.2).
- Packaged with mpc-vst-plugins' current `main` (43bf04b) tools; the licence text ships in both zips.

## 1.3.6 (test build, 2026-12-10)

1.3.4 (the BRICK knob at half size in one strip) stopped the blinking (the user, on the MPC). The BRICK page is laid out anew
around the smaller knob (the user's design). 1.3.5 was built with the first draft of this row and never handed over. The parameters are unchanged (saved projects and presets load as before); the sound
is that of 1.2.0.

- **One row along the floor**, left to right: the character, INPUT, BRICK (centred), OUTPUT, COLOR. The small knobs' values end
  level with the character's bottom; the BRICK ring's top is level with the small knobs' ring tops; the gap from the wall to
  INPUT is OUTPUT's to COLOR (82 px: the character one knob pitch left of INPUT). No BRICK title or number (`kv_brick` and `bigknob_b` stay
  as parameters, no longer shown; their art is gone).
- **Q-Links follow the row**: INPUT, BRICK, OUTPUT, COLOR.
- **The BRICK knob turns smoothly on the floor too**: the overlay's area (`kGraphH` 592) now reaches below the waveform (`kWaveH`
  508) round the knob; there only the circle of the knob's body and shadow is the overlay's (the midground is cut open there,
  `tools/gen_live.py`), and its still picture has the midground over the rainbow in that square (`live_data.h` `kFloor`).
- The half-size, one-strip knob of 1.3.4 is now the design (`tools/gen_layout.py` `BIG` 150, `BIG_SPLIT` 56); the test switches
  are gone.
- Overlay test: the knob box follows the knob; the repaint test looks for a 200 x 200 square with no watch point in it.

## 1.3.4 (TEST build, 2026-12-10)

1.3.3 (BRICK as a small knob under the waveform) stopped the blinking (the user, on the MPC). This test asks whether the big
knob's two strips are the cause: `tools/gen_layout.py` `BRICK_TEST = "half"` puts the big knob back in its place at half size
(150 px), all its counts in ONE strip (`bigknob_a`, 57 frames, 150 x 8550; `BIG_SPLIT` 56 in gen_layout and plugin.c), its body
and shadow drawn by the overlay at half size too (`kBodyR` 60). No BRICK title or number. `BRICK_TEST = None` (and `BIG_SPLIT` 28
in plugin.c) brings back the normal page; `"small"` is 1.3.3's test. The engine test follows plugin.c's `BIG_SPLIT`.
The sound is that of 1.2.0.

## 1.3.3 (TEST build, 2026-12-10)

A test of the user's: is the big BRICK knob over the waveform what makes it blink while BRICK turns? 1.3.2 with the BRICK page
changed (`tools/gen_layout.py` `SMALL_BRICK_TEST`, `False` brings the big knob back): BRICK is a plain small knob (OUTPUT's
picture, r=45) in the floor strip under the waveform, at the big knob's x; no BRICK title, number, tick ring, body or shadow
(the overlay draws no knob: `live_geom.h` `kDrawBody`). Nothing of the knob is in the waveform's area. The sound is that of 1.2.0.

## 1.3.2 (test build, 2026-12-09)

The user's notes on 1.3.1 on the MPC: the COLOR blinking is gone; while BRICK turns (Q-Link, the knob or a touch) and audio
plays, the whole waveform, or its right side, vanishes for a split second. Its diagnose file showed nothing drawn over. Since
1.3.1 the MPC's page is the same rainbow as the overlay's background, so the probe and watch points, mostly on plain rainbow,
read the same whether the waveform is there or the MPC has repainted the area: a repaint went unseen until the next copy. With
no audio the waveform is only its faint centre lines, so the loss hardly shows. The sound is that of 1.2.0.

- **The waveform's own pixels are watched**: 110 points on the lanes' centre lines (drawn in every column, never the plain
  rainbow; every 20 px across, both lanes, those under the MPC's pictures in front left out) are checked every millisecond; a
  change is copied over at once, counted in `ctrl-brick-diagnose.txt` ("waveform drawn over without a flip"), the first 12
  logged with the stretch (x range, lanes) and the time after the refresh.
- The millisecond check also runs while a newer picture waits for the next refresh (it used to wait for it: up to ~16 ms
  without the waveform).
- Overlay test: the fake MPC, idle, repaints a 200 px stretch of the page with no watch point in it; the waveform is back
  within 6 ms.

## 1.3.1 (test build, 2026-12-09)

The user's notes on 1.2.9 on the MPC: blinking while BRICK turns is worse; COLOR changes behaviour. Its diagnose file: the
output thread got real-time priority, flips seen late fell to 36 of 3930, none drawn over at the probes; so the blinking is
not the copy's timing. The probes keep clear of every picture the MPC redraws as it changes (the knobs, the values, the
character), so a box the MPC redraws straight into the shown buffer, without a flip, went unseen until the next copy (up to
~30 ms). The sound is that of 1.2.0.

- **Boxes redrawn without a flip are painted again at once**: 95 watch points (`tools/gen_live.py`, `live_mask.h` `kWatch`) inside
  the boxes of the BRICK knob, the small knobs, the values and the character, where the overlay always paints, are checked every
  millisecond against its last copy; a change is copied over at once and counted in `ctrl-brick-diagnose.txt` ("boxes redrawn
  without a flip"), the first few logged with their place and time after the refresh. Overlay test: the fake MPC, idle,
  redraws the knob's box into the shown buffer; the waveform is back within 6 ms.
- **COLOR (the user)**: the page is always the full rainbow, one still picture (`art/rainbow.png`; the two COLOR-driven layers
  `bg_a.png`, `bg_b.png` are gone, their parameters stay unused); the COLOR knob's cap turns from white at 0 % to yellow at 100 %
  over its filmstrip. The sound of COLOR is unchanged. No COLOR step redraws the page or the overlay's rainbow any more.

## 1.2.9 (test build, 2026-12-09)

The user's notes on 1.2.8 on the MPC: the waveform flickers only while BRICK or COLOR turns. Its diagnose file: the knob's
body now 6.5 ms a draw, cut-out changes 2.4 ms, flips answered in 0.58 ms, but 63 of 2924 flips seen late and once 35 ms
without a look (two flips can pass unseen: a whole refresh without the waveform). The sound is that of 1.2.0.

- **The output thread runs real-time while the page shows** (SCHED_FIFO at the lowest priority: above every ordinary thread,
  the MPC's drawing included, below its audio; it sleeps between looks and copies ~0.5 ms a refresh, ~5 % of a core), so a
  busy moment no longer keeps it from a flip. Refused: nice -8 as before; the diagnose log says which. `CTBK_NO_RT` turns it off.
- **COLOR steps cost far less**: the rainbow at a new shade is one multiply and shift a channel (dark + t (rainbow - dark)), not
  two rounded blends with divisions; the probe's predicted rainbow uses the same formula.
- **The knob's body** skips the colour divisions on its fully opaque pixels (most of it).

## 1.2.8 (test build, 2026-12-09)

The user's notes on 1.2.7 on the MPC: less blinking; when BRICK turns with audio playing mostly the whole waveform flickers
(sometimes only its right side); a 30 x 40 px shadow sticks up over the waveform right of the BRICK value. The sound is that of
1.2.0.

- **The BRICK knob's body is drawn about 16 times cheaper**: at every BRICK change the render thread drew the turned body from
  4 samples of the 2x cap per pixel (4 bilinear taps, 4 channels, a sine and cosine each): tens of ms on the MPC, holding the
  CPU the copy after each flip needs, so whole refreshes went out without the waveform while BRICK turned. Now one bilinear
  sample of a body-size cap (the 2x cap averaged once) per pixel, stepped along each row, inside the body's circle only.
  `ctrl-brick-diagnose.txt` gives the body's drawing time.
- **No shadow over the waveform right of the BRICK value**: the midground art has a faint smudge there (about 5 % opaque), which
  the cut-out kept out of the waveform. The midground's pixels under 12 % opacity are now painted over.

## 1.2.7 (test build, 2026-12-09)

The user's notes on 1.2.6 on the MPC: the waveform blinks only while BRICK turns with audio playing. Its diagnose file: render
8.6 ms (5.3 ms of it turning the picture), flips answered in 0.56 ms, none late, 99 % seen within 1 ms of their refresh; no
pauses. The sound is that of 1.2.0.

- **A changing cut-out costs little**: while BRICK turns, the character, the wall and the BRICK value change frames, so the
  cut-out changes; 1.2.6 then worked out its runs pixel by pixel across the turned picture (the slow pattern 1.2.6 removed from
  every frame). Now the cut-out is turned like the picture (16 rows at a time) and its runs found row by row; once per cut-out,
  shared by the three pictures in flight.
- **Drawn over without a flip**: the overlay checks once a refresh (1.2.6: every 50 ms) that its picture is still on screen,
  and copies it again at once if the MPC drew over it without flipping.
- `ctrl-brick-diagnose.txt`: the cut-out changes and their cost, how often the picture was drawn over without a flip, and how
  often a few probes (fewer than the pause needs) were off, with the first few of each in the log.

## 1.2.6 (test build, 2026-12-09)

The user's notes on 1.2.5 on the MPC: the LUF meter should be stereo; the waveform still blinks. Its diagnose file: flips
answered in 0.40 ms (none late), but the render took 21.2 ms, 15.9 ms of it preparing the changed pixels, and about 4 % of flips
were seen 1..9 ms after their refresh (the output thread waiting for a CPU the render thread held). The sound is that of 1.2.0.

- **The render thread no longer looks for changed pixels**: the per-pixel test (changed or not) was the cost, its branches
  unpredictable on a noisy waveform. It now turns the whole picture into the shown buffer's order in one pass without tests (as
  the copy of 1.2.3 and before did, about 2 ms), and the cut-out's runs in that order are worked out only when the cut-out changes
  (`liveMaskGen`). Every copy (after a flip, and new pictures between flips) is then one block per run. The diagnose file gives
  the turning time.
- **LUF meter in stereo**: two bars, as the OUT pair, each its channel's momentary loudness (its own K-weighted mean square, as
  the standard weighs each channel); the number stays the short-term loudness of both. New parameter appended: `m_luf_r` (`m_luf`
  is the left bar). Host test: a tone in the left channel only lights the left bar.

## 1.2.5 (test build, 2026-12-09)

The user's notes on 1.2.4 on the MPC: the waveform still blinks (with audio playing, no knob moving) and stutters now and then;
the BRICK page's OUT meter becomes a loudness meter. The 1.2.4 diagnose file: flips now answered in 0.31 ms (1 of 8065 late),
but the render took 14.8 ms (1.2.3: 1.7 ms), and about 370 flips were seen 1..15 ms after their refresh (the output thread
waiting for a CPU): with audio playing the MPC flips every refresh (the meters), so each of those is a frame partly without the
waveform. The sound is that of 1.2.0.

- **Preparing the changed pixels costs far less**: 1.2.4 read the picture, the cut-out and the rainbow column by column on the
  turned screen, a cache miss per pixel on the MPC's small caches. Now one sequential pass marks the changed pixels, and the
  buffer rows are gathered in bands of 16 (each read a cache line). The diagnose file gives the preparation time on its own.
- **LUF meter** on the BRICK page in place of the OUT pair (UTILITY keeps its OUT meter): the output's loudness after ITU-R
  BS.1770 (K-weighting, both channels, ungated; `src/engine/loudness.h`). The bar shows the momentary loudness (400 ms) from
  -40 to 0 LUFS in 2 LU bricks; the number under it the short-term loudness (3 s), without a unit; the label reads LUF. New
  parameters appended: `m_luf`, `luf_i`, `luf_d`. Host tests: the K-weighting equals the standard's 48 kHz coefficients, and a
  997 Hz sine in both channels reads its peak level in LUFS (within 0.1 LU, at 44.1 and 48 kHz).

## 1.2.4 (test build, 2026-12-09)

The user's 1.2.3 diagnose file (MPC One Gen2): no pauses, but 832 of 2479 flips answered over 4 ms late and 689 over 8 ms, the
copy itself up to 9.9 ms with the thread on the CPU (95 %): the copy into the screen slows down while the MPC redraws its page
(BRICK moving), and a late copy is a frame without the waveform. The sound is that of 1.2.0.

- **The copy after a flip writes only what differs from the MPC's own rainbow** (the waveform, its grid, the knob's body and
  shadow): the MPC has just drawn the rest. The render thread prepares those pixels in the shown buffer's own order
  (`PicturePack`: runs of buffer rows, each one block copy), so the output thread does no turning and no per-pixel tests. On the
  simulated turned screen a flip is now answered in 0.25 ms (1.2.3: 0.77 ms). New pictures between flips still go out whole.
- `ctrl-brick-diagnose.txt`: how many flips were answered this way, and the share of the area they wrote.

## 1.2.3 (test build, 2026-12-09)

The user's notes on 1.2.2 on the MPC (its diagnose file: no pauses, flips answered in 2 ms on average, up to 10.5 ms). The sound
is that of 1.2.0.

- **No rainbow patches by the character or behind the knob values.** The cut-out used to hold every frame each picture can show
  (every pose and wall step, every digit), so round the character and under the INPUT, COLOR and BRICK values the waveform left a
  patch of plain rainbow. Those pictures (the character, the wall rows over the waveform, the four values) are now cut out by the
  frame the engine shows (`tools/gen_live.py` writes each frame's bitmap, `live_mask.h` `kDyn`; `brick_live_frames()` from
  `plugin.c`), and for 350 ms after a change by the frame before as well, as the MPC shows a new frame up to ~100 ms later: the
  waveform never covers either. Until an instance's first picture the overlay keeps every frame cut out. The probes still keep
  clear of every frame.
- **Less blinking while BRICK moves.** The MPC redraws the whole page on every flip and the waveform is copied back right after;
  1.2.2 also asked for an extra waveform picture on every BRICK step (beyond the 30 a second), which competed with that copy. Gone.
  `ctrl-brick-diagnose.txt` now counts the flips answered over 4 and 8 ms after they were seen (a frame the waveform may miss).
- Overlay test: the shown character and value frames are never painted over.

## 1.2.2 (test build, 2026-12-09)

The user's notes on 1.2.1 on the MPC. The sound is that of 1.2.0.

- **The waveform no longer disappears when COLOR turns.** The overlay checks that the MPC still shows its page by comparing
  probe points with the rainbow; it compared them with the rainbow at the engine's COLOR, but the MPC redraws the page behind the
  knob (and blends in its own rounding), so while COLOR moved the probes failed and the waveform paused. The probe now reads the
  rainbow's shade off the screen itself (every COLOR shade is the full rainbow faded toward the dark page by one amount: the median
  over the probes) and checks each probe against that. The pause line in `ctrl-brick-diagnose.txt` names the pixel, the rainbow it
  expected there and the shade it read.
- **INPUT, COLOR and OUTPUT have no background**: their pictures lost their soft drop shadow, which the cut-out kept the waveform
  out of (a disc of plain rainbow round each knob). The waveform now runs right up to them. The UTILITY page's knobs share
  those pictures.
- **Character and wall twice as big** (100 x 150; 1.2.1: 50 x 75), still centred and 25 px above the page's bottom.

## 1.2.1 (test build, 2026-12-09)

The user's UI changes (`docs/UIupdates.md`). The sound is that of 1.2.0.

- **Live waveform** on the BRICK page: CTRL Wave's stereo waveform (L above R) at 16 beats, of the plugin's output, painted
  straight onto the MPC screen between the rainbow and the midground. It fills the midground's window (page x 88..1188), its bottom
  120 px above the page's (the floor line). The screen code is CTRL Wave's (`src/live/`, C++), with one change: the overlay paints
  through a cut-out (`tools/gen_live.py`), so everything the MPC draws in front of the waveform stays: the pillars and floor, the
  tick ring, the names, the values and the small knobs. Each lane is outlined in the cartoon ink; beats and bars are faint ink
  lines; bars count 4/4 from the song start. Two page markers (96 x 3, the instance number) sit at the page's top left and bottom
  right corners. New parameter appended: `tag`. The overlay writes `ctrl-brick-diagnose.txt` next to its library.
- **Character and wall at 1/8 size** (50 x 75), centred, 25 px above the page's bottom, on the floor. The brick-row strips have 14
  frames now (a 4 px row must stay taller than wide). The knobs keep their places.
- **The BRICK knob turns smoothly**: the overlay draws its body (and shadow) at the knob's exact position, up to 30 times a second;
  only the tick ring follows the brick count (0..55). When the live picture pauses (a popup over the page), the MPC's own
  count-stepped knob shows.
- Host tests: the engine with the live code linked in (83 checks); `tests/run_tests.sh overlay` runs the overlay against a
  simulated MPC display in all four rotations (the cut-out never painted over, popups respected).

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
