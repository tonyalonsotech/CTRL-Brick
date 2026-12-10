# CTRL Brick

(docs/preview.png)


# CTRL BRICK

**Plugin Documentation**

*User Manual | Version 1.4.0*

**Maximum loudness. Zero unwanted distortion.**

CTRL Brick pushes your sound to the limit while preserving its character. It is a simple-to-use loudness maximizer for MPC standalone hardware.

- **BRICK:** Drive the maximizer from 0 to +30 dB while its compression ratio rises with the knob.
- **COLOR:** Add brightness and a little saturation.
- **INPUT:** Set the level pre-effect.
- **OUTPUT:** Set the audio level pushing into the final limiter.
- **UTILITY DRY/WET:** Set dry/wet blend.
- **UTILITY OUTPUT:** Set final output level after the limiter.

CTRL Brick runs on all Gen 1 and Gen 2 MPCs and Forces.


## Installation

> **Requirements:** Your MPC must be running **MPC OS 3.10.1** or later. In Menu → Preferences → Enhancements, turn on **Enable Enhancements** and **External Plugin Support**.

### Install with CTRL Manager

Your MPC must be connected to the internet to browse the plugin catalog.

1. Save your currently open MPC project.
2. Open **CTRL Manager** on the MPC and select the **PLUGINS** tab.
3. Find **CTRL Brick**, tap **Install**, then tap **APPLY**.
4. Tap **OK, RESTART** and let the MPC restart to finish installation.

### Install manually

1. Download the ZIP for your device generation:
   - [**Gen 2**]: MPC One, MPC Live, MPC X and Akai Force Gen 2 devices.
   - [**Gen 1**]: MPC One, MPC Live, MPC X and Akai Force Gen 1 devices.
2. Extract the ZIP. It contains the **CTRL - VST - CTRL Brick** plugin folder.
3. Connect your MPC to your computer and put the MPC into **Controller Mode**.
4. On the **MPC User** drive, create **VST2 Plugins** in the root if it does not already exist.
5. Copy the **CTRL - VST - CTRL Brick** folder into **VST2 Plugins**. Copy the folder itself, not only its contents.
6. Safely eject the drive, and return the MPC to Standalone Mode.

### Load CTRL Brick

1. Open the **Mixer** and choose the channel you want to process.
2. Tap an empty insert slot.
3. Select **CTRL Brick** under **External Plugins**.

---

## Signal Flow

**Audio Signal Chain:**

`INPUT` → `25 Hz High-Pass` → `BRICK Drive` → `COLOR` → `Lookahead Compressor` → `4x Soft Clipper` → `COLOR De-emphasis` → `OUTPUT` → `Brickwall Limiter`

1. **Input:** The INPUT knob sets the level entering CTRL Brick.
2. **High-pass:** A 25 Hz filter removes very low subsonic content.
3. **Maximizing:** BRICK drive and a lookahead compressor build loudness. COLOR adds pre-emphasis before the clipper.
4. **Clipping and de-emphasis:** A 4x oversampled soft clipper shaves short peaks. COLOR's de-emphasis follows it.
5. **Output and ceiling:** The OUTPUT knob is before the final lookahead limiter. The limiter holds a -0.3 dBFS ceiling.

---

## BRICK

The main page shows a live waveform of your sound across the top. The controls sit in one row along the floor: the builder, INPUT, BRICK in the centre, OUTPUT and COLOR. The IN meter sits at the left edge and the LUF loudness meter at the right.

### Live Waveform

- The waveform shows CTRL Brick's output, left channel above right, scrolling from right to left.
- 16 beats fit across the screen at your project tempo. Faint lines mark the beats and the bars (counted in 4/4).
- The colour shows where the energy is: red for lows, green for mids, blue for highs.
- The waveform runs behind the steel pillars, the floor and every knob.
- It pauses while a menu or popup covers the page, and comes back when it closes.

### Builder

The builder adds one brick to the wall for every brick on the BRICK knob, and gets more worried as the wall grows.

### Meters

- **IN:** Stereo level after the INPUT control.
- **LUF:** Loudness of the plugin output (ITU-R BS.1770, in LUFS). The two bars show the left and right channels over the last 400 ms, from -40 to 0 LUFS. The number under them shows both channels together over the last 3 seconds, the figure to read when you set a master's level.

The Utility tab still has the stereo OUT meter.

### Controls

| Control | Range | What it does |
|---|---|---|
| INPUT | -∞ to +24 dB | Sets the level entering the plugin. |
| BRICK | 0 to 55 bricks | Drives the maximizer from 0 to +30 dB. The compressor ratio rises with it from 1:1 to 50:1. The knob turns smoothly; its ring lights one tick per brick, about every 9 knob steps. The wall shows the count. |
| OUTPUT | -∞ to +12 dB | Sets the level before the limiter. Turning it down is a trim. Turning it up pushes the limiter harder. |
| COLOR | 0% to 100% | Adjusts brightness with a high shelf and presence bell before the clipper, plus a little saturation. The knob turns from white to yellow as you turn it up. |

---

## Utility Tab

The Utility tab keeps the IN and OUT meters at the left, followed by MIX, DSP and ABOUT banks.

### MIX

- **DRY/WET:** Blends the delayed, unprocessed input with the maximized signal.
- **OUTPUT:** Sets a final output level after the maximizer and limiter.

### DSP

- **DSP LOAD:** Current processing load.
- **DSP PEAK:** Highest recorded DSP load.
- **OVERLOADS:** Number of audio blocks that exceeded their processing time.
- **BUILD:** Plugin version and device-generation build.
- **RESET PEAK:** Resets the peak and overload readings.

### ABOUT

Shows the CTRL Brick logo, the creator credit and the plugin version.

---

## How It Sounds

CTRL Brick is tuned to keep steady sound below the clipper's knee while letting brief transients pass into the oversampled clipper. That is where much of the added loudness comes from, without making the whole signal pump on every waveform cycle.

- The compressor uses a slow envelope: 100 ms attack, 25 ms hold and 60 ms release.
- From 42 bricks upward, a soft clipper works on high frequencies above 5 kHz, increasing through 55.
- The final brickwall limiter holds the ceiling at -0.3 dBFS, including with high INPUT and OUTPUT settings.

---

## Q-Link Quick Reference

| Page | Q-Link Bank A (1-4) |
|---|---|
| BRICK | INPUT, BRICK, OUTPUT, COLOR |
| UTILITY | DRY/WET, OUTPUT |


## Licence

AGPL-3.0-only (`LICENSE`, also inside each release zip). The source of every release is this repository at its tag; build steps are in [docs/BUILDING.md](docs/BUILDING.md).
