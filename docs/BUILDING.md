# Building CTRL Brick from source

The user manual is README.md. This file is for building and releasing the plugin from this repository.

## Building

```
python3 tools/gen_params.py && python3 tools/gen_brick_art.py && python3 tools/gen_layout.py && python3 tools/gen_live.py
tests/run_tests.sh
tests/run_tests.sh overlay
tools/build_device.sh
```

`tools/gen_live.py` writes the live waveform's data (`src/live/live_*.h`: the area, the cut-out of everything in front of the
waveform, the knob body) from `layout.conf` and the art, so run it after any change to the BRICK page. The live waveform's code
(`src/live/`) is C++ (gnu++11), from CTRL Wave.

Needs Docker (with QEMU binfmt for arm32/arm64) and Python 3 with Pillow. The mpc-vst-plugins checkout is found as
`../mpc-vst-plugins` (or set `MPC_VST_PLUGINS`), pinned to upstream 20f91bf for the build. Release zips are packaged with upstream's current `main` (set `MPC_VST_PLUGINS` to a checkout of it when running `tools/make_release.sh`; 1.4.0 used 43bf04b), so they carry the current installer templates.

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

