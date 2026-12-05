/* brick_dsp.h -- CTRL Brick's sound: a loudness maximizer after the user's spec (docs/source/brick.pdf, "Multi-Stage Dynamics &
 * Harmonic Saturation Engine"), tuned for the user's rule: driven as hard as it goes, the output must stay clean.
 *
 *   in (after INPUT) -> 25 Hz high-pass -> drive (BRICK: 0..+30 dB) -> COLOR pre-emphasis (high shelf + presence bell)
 *     -> compressor (lookahead; BRICK sets its ratio, 1:1 .. 50:1) -> 4x oversampled soft clipper (linear below its knee)
 *     -> COLOR de-emphasis (half of the boost taken back) -> OUTPUT -> lookahead brickwall limiter (-0.3 dBFS) -> out
 *
 * Where it differs from the spec, for a clean sound (measured in tests/test_engine.c):
 *   - the compressor comes after the COLOR boost and measures what the clipper will get, so it keeps steady sound under the clipper's
 *     knee: at full BRICK a steady tone comes out with ~0.01 % distortion. COLOR lets steady sound sit up to 1 dB over the knee:
 *     that is its saturation (under 1 % on a sine at full COLOR), and the shelf's partial de-emphasis its brightness;
 *   - two envelopes (1.0.4, for more loudness: the user asked for 8-12 dB): a slow one (100 ms attack, 25 ms hold, 60 ms release)
 *     holds steady sound under the clipper's knee and never moves within a cycle (down to 40 Hz); a fast one with lookahead only
 *     catches what goes more than TRANS_DB (9 dB, scaled by BRICK) over, so short hits (a kick's attack, a snare) go into the
 *     oversampled clipper and are shaved there instead of turning the mix down; both recover quickly (25 / 60 ms);
 *   - with BRICK past 41 bricks, a soft clip of the highs only (above 5 kHz, at 4x), stronger up to 55 (the user's spec);
 *   - the soft clipper is linear below its knee (spec eq. 8) and only rounds the tips of what gets past the compressor; its
 *     asymmetry (even harmonics) is small, and the DC it makes is taken out of its own residue;
 *   - OUTPUT sits before the limiter: the engine's output is 16-bit, so gain after the ceiling would clip. Turned down it is a plain
 *     trim (the limiter does nothing), turned up it pushes the limiter.
 * With BRICK and COLOR at 0 and neither gain above 0 dB, the output is the input exactly (delayed by BRICK_LATENCY): a crossfade to
 * the dry signal, so Init leaves the sound untouched.
 *
 * Plain C11, no allocation after init (the struct is fixed size), double-precision filter state. */
#pragma once
#include "ctrl_common.h"

#define BRICK_CL 66                 /* compressor lookahead, samples (1.5 ms) */
#define BRICK_LM 44                 /* limiter lookahead, samples (1 ms) */
#define BRICK_H1 63                 /* the 2x half-band filter's taps (stage 1) */
#define BRICK_H2 23                 /* the 4x stage's */
#define BRICK_OS_LAT 37             /* the oversampler's delay, samples: (63-1)/2 + ((23-1)/2 + 1)/2 */
#define BRICK_LATENCY (BRICK_CL + BRICK_OS_LAT + BRICK_LM)
#define BRICK_CEIL 0.9661f          /* -0.3 dBFS */
#define BRICK_HL 64                 /* history length (power of two, > every filter's) */

typedef struct { float b[2 * BRICK_HL]; int p; } brick_hist_t;
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } brick_bq_t;

typedef struct {
    float fs;
    /* controls (targets) and their smoothing */
    ctrl_smooth_t brick, color, gout;
    float color_now;                /* the COLOR the EQ coefficients were made for */
    int coef_count;
    ctrl_xfade_t wet;
    /* stages, per channel */
    brick_bq_t hpf[2], pre_shelf[2], pre_bell[2], post_shelf[2], post_bell[2];
    float cl_buf[2][128]; int cl_pos;                          /* compressor lookahead */
    float gr_fast, gr_slow; int hold, hold_s;                          /* compressor gain reduction (dB, <= 0) */
    brick_hist_t up1[2], up2[2], dn1e[2], dn1o[2], dn2e[2], dn2o[2];
    float os_z[2];                                             /* the 2x stream's one-sample delay (keeps the latency whole) */
    double dc[2];                                              /* the clipper residue's DC */
    float hi_lp[2], hi_lp2[2], a_hi;                                      /* the highs' soft clip: the lows under it (one pole at 4x) */
    ctrl_smooth_t hiclip;                                      /* its amount, 0..1 */
    float lm_buf[2][64]; float lm_req[64]; int lm_pos;         /* limiter lookahead: audio, needed gain */
    float lm_env; int lm_hold;
    float mq_v[64]; int mq_t[64]; int mq_head, mq_tail, mq_now;    /* the running minimum of the needed gain (a monotonic queue) */
    float drive_b, drive;                                      /* the drive gain, made again only when BRICK moves */
    double lm_box[64]; double lm_sum; int lm_box_pos;
    float dry[2][256]; int dry_pos;                            /* the dry signal, delayed as the wet one */
    /* coefficient tables */
    float e1[BRICK_H1 / 2 + 1], d1[BRICK_H1 / 2 + 1];         /* stage 1: interpolator (x2) and decimator taps (even taps) */
    float e2[BRICK_H2 / 2 + 1], d2[BRICK_H2 / 2 + 1];
    double a_dc;
    /* readouts for tests */
    float last_gr_db;               /* the compressor's reduction, last sample */
    unsigned long safety;           /* samples the last-resort clamp touched (should stay 0) */
} brick_dsp_t;

void brick_init(brick_dsp_t *s, float fs);
void brick_reset(brick_dsp_t *s);
/* brick01: the BRICK knob 0..1 (drive 0..+30 dB); color01: 0..1; out_db: OUTPUT in dB (<= -96 = silence); in_db: INPUT in dB,
 * only to know whether the dry path may be used (the input gain itself is applied before brick_process) */
void brick_set(brick_dsp_t *s, float brick01, float color01, float out_db, float in_db);
/* the highs' soft clip, 0 (off) .. 1 (BRICK 55): plugin.c sets it from the brick count (over 41) */
void brick_set_hiclip(brick_dsp_t *s, float amount01);
/* settle every control at its target (a load: no glide from the defaults) */
void brick_settle(brick_dsp_t *s);
void brick_process(brick_dsp_t *s, float *l, float *r, int n);
