/* loudness.h -- CTRL Brick's LUF meter (1.2.5, the user, 2026-12-09): loudness after ITU-R BS.1770 (K-weighting, the mean
 * square of both channels, -0.691 + 10 log10), ungated, in the two windows of EBU R 128's meters:
 *   momentary   the last 400 ms (the bars: one per channel since 1.2.6, each its own K-weighted mean square)
 *   short-term  the last 3 s    (the number under them: both channels, as the standard sums them)
 * Both move every 100 ms: the signal's K-weighted energy is summed in 100 ms blocks, and the windows are the last 4 and 30 blocks.
 *
 * K-weighting: the spec's two biquads (a high shelf of about +4 dB above 1.5 kHz, a high-pass near 38 Hz), given in BS.1770 for
 * 48 kHz and designed here for any rate from their analogue prototypes (the same parameters that reproduce the spec's 48 kHz
 * coefficients). Allocation-free; the audio thread only. */
#pragma once
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LUF_BLOCK_S   0.1
#define LUF_M_BLOCKS  4                    /* 400 ms */
#define LUF_S_BLOCKS  30                   /* 3 s */
#define LUF_FLOOR     (-1000.0f)           /* silence */

typedef struct { double b0, b1, b2, a1, a2, z1, z2; } luf_bq_t;
typedef struct {
    luf_bq_t shelf[2], hp[2];
    double acc[2];                         /* this block's sum of squares per channel */
    int in_block, block_len;
    double blocks[2][LUF_S_BLOCKS];        /* mean square per block and channel, newest at pos - 1 */
    int pos, filled;
    float momentary, short_term;           /* LUFS, both channels; LUF_FLOOR when silent */
    float momentary_ch[2];                 /* LUFS of each channel alone */
} luf_t;

static inline void luf_coefs(luf_t *m, double fs)
{
    /* stage 1: the high shelf */
    const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
    double K = tan(M_PI * f0 / fs), Vh = pow(10.0, G / 20.0), Vb = pow(Vh, 0.4996667741545416);
    double a0 = 1.0 + K / Q + K * K;
    luf_bq_t s = {(Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                  2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0, 0, 0};
    /* stage 2: the high-pass (RLB) */
    const double f1 = 38.13547087602444, Q1 = 0.5003270373238773;
    K = tan(M_PI * f1 / fs);
    a0 = 1.0 + K / Q1 + K * K;
    luf_bq_t h = {1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q1 + K * K) / a0, 0, 0};
    for (int c = 0; c < 2; c++) { m->shelf[c] = s; m->hp[c] = h; }
}

static inline void luf_init(luf_t *m, double fs)
{
    luf_coefs(m, fs);
    m->acc[0] = m->acc[1] = 0.0;
    m->in_block = 0;
    m->block_len = (int)lround(fs * LUF_BLOCK_S);
    for (int i = 0; i < LUF_S_BLOCKS; i++) m->blocks[0][i] = m->blocks[1][i] = 0.0;
    m->pos = m->filled = 0;
    m->momentary = m->short_term = m->momentary_ch[0] = m->momentary_ch[1] = LUF_FLOOR;
}

static inline double luf_bq(luf_bq_t *f, double x)       /* transposed direct form II */
{
    double y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

static inline float luf_of(double ms) { return ms > 1e-12 ? (float)(-0.691 + 10.0 * log10(ms)) : LUF_FLOOR; }

static inline void luf_windows(luf_t *m)
{
    double sm[2] = {0.0, 0.0}, ss = 0.0;
    for (int k = 0; k < LUF_S_BLOCKS && k < m->filled; k++) {
        const int j = (m->pos - 1 - k + LUF_S_BLOCKS) % LUF_S_BLOCKS;
        for (int c = 0; c < 2; c++) {
            if (k < LUF_M_BLOCKS) sm[c] += m->blocks[c][j];
            ss += m->blocks[c][j];
        }
    }
    /* the windows count missing blocks as silence, as a meter starting up */
    m->momentary = luf_of((sm[0] + sm[1]) / LUF_M_BLOCKS);
    m->momentary_ch[0] = luf_of(sm[0] / LUF_M_BLOCKS);
    m->momentary_ch[1] = luf_of(sm[1] / LUF_M_BLOCKS);
    m->short_term = luf_of(ss / LUF_S_BLOCKS);
}

/* one host block of planar samples */
static inline void luf_push(luf_t *m, const float *l, const float *r, int n)
{
    for (int i = 0; i < n; i++) {
        double a = luf_bq(&m->hp[0], luf_bq(&m->shelf[0], l[i]));
        double b = luf_bq(&m->hp[1], luf_bq(&m->shelf[1], r[i]));
        m->acc[0] += a * a;
        m->acc[1] += b * b;
        if (++m->in_block >= m->block_len) {
            m->blocks[0][m->pos] = m->acc[0] / m->block_len;
            m->blocks[1][m->pos] = m->acc[1] / m->block_len;
            m->pos = (m->pos + 1) % LUF_S_BLOCKS;
            if (m->filled < LUF_S_BLOCKS) m->filled++;
            m->acc[0] = m->acc[1] = 0.0;
            m->in_block = 0;
            luf_windows(m);
        }
    }
    /* denormals: the filters ring down toward zero in silence */
    for (int c = 0; c < 2; c++) {
        if (fabs(m->shelf[c].z1) < 1e-25) m->shelf[c].z1 = 0.0;
        if (fabs(m->shelf[c].z2) < 1e-25) m->shelf[c].z2 = 0.0;
        if (fabs(m->hp[c].z1) < 1e-25) m->hp[c].z1 = 0.0;
        if (fabs(m->hp[c].z2) < 1e-25) m->hp[c].z2 = 0.0;
    }
}
