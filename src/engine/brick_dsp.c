/* brick_dsp.c -- see brick_dsp.h */
#include <string.h>
#include "brick_dsp.h"

/* ---- tuning ---- */
#ifndef DRIVE_MAX_DB
#define DRIVE_MAX_DB 30.0f          /* spec: Fatness drive 0..+30 dB */
#endif
#ifndef HPF_HZ
#define HPF_HZ 25.0                 /* spec A: input high-pass */
#endif
#ifndef COMP_T_DB
#define COMP_T_DB (-2.2f)          /* compressor threshold, after the drive (peaks): steady sound stays under the clipper's knee */
#endif
#ifndef TRANS_DB
#define TRANS_DB 9.0f               /* the fast envelope's threshold this much higher: transients up to it reach the clipper */
#endif
#ifndef COMP_KNEE_DB
#define COMP_KNEE_DB 12.0f
#endif
#ifndef COMP_R_MAX
#define COMP_R_MAX 50.0f            /* ratio 1:1 (BRICK 0) .. 50:1 (BRICK 1): a lookahead leveler */
#endif
#ifndef COMP_ATT_MS
#define COMP_ATT_MS 1.0f
#endif
#ifndef COMP_HOLD_MS
#define COMP_HOLD_MS 14.0f
#endif
#ifndef COMP_REL_MS
#define COMP_REL_MS 25.0f
#endif
#ifndef COMP_SLOW_ATT_MS
#define COMP_SLOW_ATT_MS 100.0f    /* 1.0.4: 30 (transients now go to the clipper, not into the gain) */
#endif
#ifndef COMP_SLOW_REL_MS
#define COMP_SLOW_REL_MS 60.0f     /* 1.0.4: 400 (with its hold, steady sound still never moves within a cycle) */
#endif
#ifndef COMP_SLOW_HOLD_MS
#define COMP_SLOW_HOLD_MS 25.0f     /* the slow envelope holds its gain this long (longer than a 40 Hz cycle): steady sound stays put */
#endif
#ifndef COLOR_PUSH_DB
#define COLOR_PUSH_DB 1.0f          /* COLOR 1 lets steady sound sit this much higher, over the clipper's knee: a little saturation */
#endif
#ifndef SAT_CEIL
#define SAT_CEIL 0.95f              /* the clipper's top (-0.45 dBFS) */
#endif
#ifndef SAT_KNEE
#define SAT_KNEE 0.90f              /* linear below 0.90 * SAT_CEIL (-1.4 dBFS) */
#endif
#ifndef SAT_ASYM
#define SAT_ASYM 0.06f              /* the negative half's knee this much lower at BRICK 1: a little even-order colour */
#endif
#ifndef SHELF_HZ
#define SHELF_HZ 3000.0
#endif
#ifndef SHELF_DB
#define SHELF_DB 8.0                /* COLOR 1: +8 dB into the clipper ... */
#endif
#ifndef BELL_HZ
#define BELL_HZ 1500.0
#endif
#ifndef BELL_Q
#define BELL_Q 0.7
#endif
#ifndef BELL_DB
#define BELL_DB 3.0
#endif
#ifndef DEEMPH
#define DEEMPH 0.5                  /* ... half of it taken back after: +4 dB shelf, +1.5 dB bell left */
#endif
#ifndef LIM_HOLD_MS
#define LIM_HOLD_MS 25.0f
#endif
#ifndef LIM_REL_MS
#define LIM_REL_MS 50.0f
#endif
#ifndef HICLIP_HZ
#define HICLIP_HZ 5000.0            /* the highs' soft clip (BRICK over 41): what is above this (two poles, at 4x) */
#endif
#ifndef HICLIP_T0
#define HICLIP_T0 0.45f             /* its threshold (of the highs' own amplitude) as it starts ... */
#endif
#ifndef HICLIP_T1
#define HICLIP_T1 0.30f             /* ... and at BRICK 55 */
#endif
#ifndef WET_FADE_MS
#define WET_FADE_MS 20.0f
#endif

/* ---- small helpers ---- */
static inline void h_push(brick_hist_t *h, float x)
{
    h->p = (h->p + 1) & (BRICK_HL - 1);
    h->b[h->p] = h->b[h->p + BRICK_HL] = x;
}
static inline float h_at(const brick_hist_t *h, int k) { return h->b[h->p - k + BRICK_HL]; }   /* k samples ago */
static inline float h_dot(const brick_hist_t *h, const float *c, int n)
{
    const float *x = h->b + h->p + BRICK_HL;
    float a = 0.0f;
    for (int j = 0; j < n; j++) a += c[j] * x[-j];
    return a;
}

static inline double bq_tick(brick_bq_t *q, double x)
{
    double y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}

/* RBJ cookbook; coefficients only (the state z1/z2 is kept) */
static void bq_set(brick_bq_t *q, double b0, double b1, double b2, double a0, double a1, double a2)
{
    q->b0 = b0 / a0; q->b1 = b1 / a0; q->b2 = b2 / a0; q->a1 = a1 / a0; q->a2 = a2 / a0;
}
static void bq_hpf(brick_bq_t *q, double fs, double f, double Q)
{
    double w = 2 * CTRL_PI * f / fs, c = cos(w), al = sin(w) / (2 * Q);
    bq_set(q, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
static void bq_shelf(brick_bq_t *q, double fs, double f, double db)
{
    double A = pow(10.0, db / 40.0), w = 2 * CTRL_PI * f / fs, c = cos(w), s = sin(w);
    double al = s / 2 * sqrt(2.0), sa = 2 * sqrt(A) * al;          /* shelf slope 1 */
    bq_set(q, A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
           (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
}
static void bq_bell(brick_bq_t *q, double fs, double f, double Q, double db)
{
    double A = pow(10.0, db / 40.0), w = 2 * CTRL_PI * f / fs, c = cos(w), al = sin(w) / (2 * Q);
    bq_set(q, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}

/* a half-band low-pass (odd length n = 4m + 3, centre c odd): windowed sinc, Kaiser beta 8. Its even taps are returned (the odd
 * ones are 0 except the centre, 0.5), scaled so they sum to 0.5 (unity gain at DC) */
static double bessel_i0(double x)
{
    double s = 1.0, t = 1.0;
    for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
    return s;
}
static void halfband(int n, float *even)
{
    int c = (n - 1) / 2;
    double beta = 8.0, sum = 0.0, h[128];
    for (int i = 0; i < n; i++) {
        double k = i - c, r = k / c;
        double sinc = k == 0 ? 0.5 : sin(CTRL_PI * k / 2) / (CTRL_PI * k);
        h[i] = sinc * bessel_i0(beta * sqrt(1 - r * r)) / bessel_i0(beta);
    }
    for (int j = 0; 2 * j < n; j++) sum += h[2 * j];
    for (int j = 0; 2 * j < n; j++) even[j] = (float)(h[2 * j] * 0.5 / sum);
}

static void set_color_coefs(brick_dsp_t *s, float c)
{
    for (int ch = 0; ch < 2; ch++) {
        bq_shelf(&s->pre_shelf[ch], s->fs, SHELF_HZ, SHELF_DB * c);
        bq_bell(&s->pre_bell[ch], s->fs, BELL_HZ, BELL_Q, BELL_DB * c);
        bq_shelf(&s->post_shelf[ch], s->fs, SHELF_HZ, -SHELF_DB * DEEMPH * c);
        bq_bell(&s->post_bell[ch], s->fs, BELL_HZ, BELL_Q, -BELL_DB * DEEMPH * c);
    }
    s->color_now = c;
}

void brick_init(brick_dsp_t *s, float fs)
{
    memset(s, 0, sizeof *s);
    s->fs = fs;
    ctrl_smooth_init(&s->brick, fs, 25.0f, 0.0f);
    ctrl_smooth_init(&s->color, fs, 25.0f, 0.0f);
    ctrl_smooth_init(&s->gout, fs, 20.0f, 1.0f);
    ctrl_xfade_init(&s->wet, fs, WET_FADE_MS, 0.0f);
    float e[BRICK_H1 / 2 + 1];
    halfband(BRICK_H1, e);
    for (int j = 0; j <= BRICK_H1 / 2; j++) { s->d1[j] = e[j]; s->e1[j] = 2.0f * e[j]; }
    halfband(BRICK_H2, e);
    for (int j = 0; j <= BRICK_H2 / 2; j++) { s->d2[j] = e[j]; s->e2[j] = 2.0f * e[j]; }
    s->a_dc = 1.0 - exp(-2.0 * CTRL_PI * 10.0 / (4.0 * fs));      /* the residue's DC: a 10 Hz one-pole, at 4x */
    s->a_hi = (float)(1.0 - exp(-2.0 * CTRL_PI * HICLIP_HZ / (4.0 * fs)));
    ctrl_smooth_init(&s->hiclip, fs, 25.0f, 0.0f);
    for (int ch = 0; ch < 2; ch++) bq_hpf(&s->hpf[ch], fs, HPF_HZ, sqrt(0.5));
    set_color_coefs(s, 0.0f);
    brick_reset(s);
}

void brick_reset(brick_dsp_t *s)
{
    for (int ch = 0; ch < 2; ch++) {
        brick_bq_t *q[] = { &s->hpf[ch], &s->pre_shelf[ch], &s->pre_bell[ch], &s->post_shelf[ch], &s->post_bell[ch] };
        for (int k = 0; k < 5; k++) q[k]->z1 = q[k]->z2 = 0.0;
        memset(&s->up1[ch], 0, sizeof s->up1[ch]); memset(&s->up2[ch], 0, sizeof s->up2[ch]);
        memset(&s->dn1e[ch], 0, sizeof s->dn1e[ch]); memset(&s->dn1o[ch], 0, sizeof s->dn1o[ch]);
        memset(&s->dn2e[ch], 0, sizeof s->dn2e[ch]); memset(&s->dn2o[ch], 0, sizeof s->dn2o[ch]);
        s->os_z[ch] = 0.0f; s->dc[ch] = 0.0; s->hi_lp[ch] = s->hi_lp2[ch] = 0.0f;
    }
    memset(s->cl_buf, 0, sizeof s->cl_buf); s->cl_pos = 0;
    memset(s->lm_buf, 0, sizeof s->lm_buf);
    for (int i = 0; i < 64; i++) { s->lm_req[i] = 1.0f; s->lm_box[i] = 1.0; }
    s->lm_sum = BRICK_LM + 1; s->lm_pos = s->lm_box_pos = 0; s->lm_env = 1.0f; s->lm_hold = 0;
    memset(s->dry, 0, sizeof s->dry); s->dry_pos = 0;
    s->gr_fast = s->gr_slow = 0.0f; s->hold = s->hold_s = 0;
    s->mq_head = s->mq_tail = s->mq_now = 0;
    s->drive_b = -1.0f;
}

void brick_set(brick_dsp_t *s, float brick01, float color01, float out_db, float in_db)
{
    ctrl_smooth_set(&s->brick, ctrl_clampf(brick01, 0.0f, 1.0f));
    ctrl_smooth_set(&s->color, ctrl_clampf(color01, 0.0f, 1.0f));
    ctrl_smooth_set(&s->gout, ctrl_db_to_lin(out_db));
    /* the dry path only where it is exactly what the wet one would do: nothing to drive, colour or limit */
    ctrl_xfade_set(&s->wet, brick01 > 0.0f || color01 > 0.0f || out_db > 0.0f || in_db > 0.0f);
}

void brick_set_hiclip(brick_dsp_t *s, float amount01) { ctrl_smooth_set(&s->hiclip, ctrl_clampf(amount01, 0.0f, 1.0f)); }

void brick_settle(brick_dsp_t *s)
{
    s->hiclip.v = s->hiclip.t;
    s->brick.v = s->brick.t; s->color.v = s->color.t; s->gout.v = s->gout.t;
    s->wet.mix = s->wet.target;
    set_color_coefs(s, (float)s->color.v);
}

/* the clipper: linear up to the knee, then a tanh curve that never passes ceil (spec eq. 8), knee kn on the negative half */
static inline float clip(float u, float kn)
{
    float x = u * (1.0f / SAT_CEIL);
    if (x > SAT_KNEE) x = SAT_KNEE + (1.0f - SAT_KNEE) * tanhf((x - SAT_KNEE) / (1.0f - SAT_KNEE));
    else if (x < -kn) x = -(kn + (1.0f - kn) * tanhf((-x - kn) / (1.0f - kn)));
    return x * SAT_CEIL;
}

/* one 4x sample through the clipper, its residue's DC removed (below the knee the residue is 0: the signal passes untouched).
 * Before it, with BRICK over 41 bricks (hc > 0), the highs' soft clip: what is above HICLIP_HZ rounded by a tanh whose threshold
 * falls from HICLIP_T0 to HICLIP_T1, blended in by hc (the user's spec, 2026-12-05) */
static inline float shape(brick_dsp_t *s, int ch, float u, float kn, float hc)
{
    s->hi_lp[ch] += s->a_hi * (u - s->hi_lp[ch]);                /* two one-pole high-passes: the highs */
    float h1 = u - s->hi_lp[ch];
    s->hi_lp2[ch] += s->a_hi * (h1 - s->hi_lp2[ch]);
    if (hc > 0.0f) {
        float h = h1 - s->hi_lp2[ch], t = HICLIP_T0 + (HICLIP_T1 - HICLIP_T0) * hc;
        u += hc * (t * tanhf(h / t) - h);
    }
    float r = clip(u, kn) - u;
    s->dc[ch] += s->a_dc * (r - s->dc[ch]);
    return u + (r - (float)s->dc[ch]);
}

/* one base-rate sample of one channel through the 4x oversampled clipper; returns it BRICK_OS_LAT samples later */
static float oversample(brick_dsp_t *s, int ch, float x, float kn, float hc)
{
    float a[2];
    /* 2x interpolation: the even output is the even taps' sum, the odd one the input delayed to the centre */
    h_push(&s->up1[ch], x);
    a[0] = h_dot(&s->up1[ch], s->e1, BRICK_H1 / 2 + 1);
    a[1] = h_at(&s->up1[ch], (BRICK_H1 / 2 - 1) / 2);
    float b2[2];
    for (int m = 0; m < 2; m++) {
        float v = s->os_z[ch]; s->os_z[ch] = a[m];             /* one sample of delay at 2x */
        h_push(&s->up2[ch], v);
        float q0 = h_dot(&s->up2[ch], s->e2, BRICK_H2 / 2 + 1);
        float q1 = h_at(&s->up2[ch], (BRICK_H2 / 2 - 1) / 2);
        q0 = shape(s, ch, q0, kn, hc);
        q1 = shape(s, ch, q1, kn, hc);
        /* 4x -> 2x */
        h_push(&s->dn2e[ch], q0);
        b2[m] = h_dot(&s->dn2e[ch], s->d2, BRICK_H2 / 2 + 1) + 0.5f * h_at(&s->dn2o[ch], (BRICK_H2 / 2 + 1) / 2 - 1);
        h_push(&s->dn2o[ch], q1);
    }
    /* 2x -> 1x */
    h_push(&s->dn1e[ch], b2[0]);
    float y = h_dot(&s->dn1e[ch], s->d1, BRICK_H1 / 2 + 1) + 0.5f * h_at(&s->dn1o[ch], (BRICK_H1 / 2 + 1) / 2 - 1);
    h_push(&s->dn1o[ch], b2[1]);
    return y;
}

/* the compressor's gain (dB, <= 0) for a level `over` dB above its threshold: a soft knee, then 1/R - 1 (slope) */
static inline float comp_curve(float over, float slope)
{
    if (2.0f * over <= -COMP_KNEE_DB) return 0.0f;
    if (2.0f * over < COMP_KNEE_DB) { float o = over + 0.5f * COMP_KNEE_DB; return slope * o * o / (2.0f * COMP_KNEE_DB); }
    return slope * over;
}

void brick_process(brick_dsp_t *s, float *l, float *r, int n)
{
    const float fs = s->fs;
    const float aA = expf(-1.0f / (0.001f * COMP_ATT_MS * fs)), aR = expf(-1.0f / (0.001f * COMP_REL_MS * fs));
    const float sA = expf(-1.0f / (0.001f * COMP_SLOW_ATT_MS * fs)), sR = expf(-1.0f / (0.001f * COMP_SLOW_REL_MS * fs));
    const int shold_n = (int)(0.001f * COMP_SLOW_HOLD_MS * fs);
    const int hold_n = (int)(0.001f * COMP_HOLD_MS * fs), lhold_n = (int)(0.001f * LIM_HOLD_MS * fs);
    const float lR = 1.0f - expf(-1.0f / (0.001f * LIM_REL_MS * fs));
    for (int i = 0; i < n; i++) {
        float b = ctrl_smooth_next(&s->brick);
        float c = ctrl_smooth_next(&s->color);
        float go = ctrl_smooth_next(&s->gout);
        float mix = ctrl_xfade_next(&s->wet);
        float hc = ctrl_smooth_next(&s->hiclip);
        if (c != s->color_now && (++s->coef_count >= CTRL_COEF_INTERVAL || ctrl_smooth_settled(&s->color))) {
            s->coef_count = 0;
            set_color_coefs(s, c);
        }
        if (b != s->drive_b) { s->drive_b = b; s->drive = powf(10.0f, DRIVE_MAX_DB * b / 20.0f); }
        float drive = s->drive;
        float slope = 1.0f / (1.0f + (COMP_R_MAX - 1.0f) * b) - 1.0f;   /* 1/R - 1 */
        float kn = SAT_KNEE * (1.0f - SAT_ASYM * b);
        float in[2] = { l[i], r[i] }, x[2];

        /* the dry signal, delayed as the wet one */
        s->dry_pos = (s->dry_pos + 1) & 255;
        s->dry[0][s->dry_pos] = in[0]; s->dry[1][s->dry_pos] = in[1];
        int dp = (s->dry_pos - BRICK_LATENCY) & 255;
        float dry[2] = { s->dry[0][dp], s->dry[1][dp] };

        /* high-pass, drive, COLOR in (before the compressor's detector: it keeps what reaches the clipper under its knee) */
        for (int ch = 0; ch < 2; ch++) {
            float v = (float)bq_tick(&s->hpf[ch], in[ch]) * drive;
            x[ch] = (float)bq_tick(&s->pre_bell[ch], bq_tick(&s->pre_shelf[ch], v));
        }

        /* compressor: detect now, act on the signal BRICK_CL samples later */
        float pk = fmaxf(fabsf(x[0]), fabsf(x[1]));
        float lev = 20.0f * log10f(pk + 1e-9f), over = lev - (COMP_T_DB + COLOR_PUSH_DB * c);
        float gt = comp_curve(over, slope), gtf = comp_curve(over - TRANS_DB * b, slope);
        if (gtf < s->gr_fast) { s->gr_fast = aA * s->gr_fast + (1.0f - aA) * gtf; s->hold = hold_n; }
        else if (s->hold > 0) s->hold--;
        else s->gr_fast = aR * s->gr_fast + (1.0f - aR) * gtf;
        if (gt < s->gr_slow) { s->gr_slow = sA * (s->gr_slow - gt) + gt; s->hold_s = shold_n; }
        else if (s->hold_s > 0) s->hold_s--;
        else s->gr_slow = sR * (s->gr_slow - gt) + gt;
        float gr = fminf(s->gr_fast, s->gr_slow);
        s->last_gr_db = gr;
        float g = powf(10.0f, gr / 20.0f);
        s->cl_pos = (s->cl_pos + 1) & 127;
        int cp = (s->cl_pos - BRICK_CL) & 127;
        float y[2];
        for (int ch = 0; ch < 2; ch++) {
            s->cl_buf[ch][s->cl_pos] = x[ch];
            float v = s->cl_buf[ch][cp] * g;
            /* clipper, COLOR back out, OUTPUT */
            v = oversample(s, ch, v, kn, hc);
            v = (float)bq_tick(&s->post_bell[ch], bq_tick(&s->post_shelf[ch], v));
            y[ch] = v * go;
        }

        /* limiter: the gain each sample needs, its minimum over the lookahead, held then released, averaged over the lookahead so
         * it is fully down when the peak comes out of the delay */
        float p = fmaxf(fabsf(y[0]), fabsf(y[1]));
        float req = p > BRICK_CEIL ? BRICK_CEIL / p : 1.0f;
        s->lm_pos = (s->lm_pos + 1) & 63;
        s->lm_req[s->lm_pos] = req;
        s->lm_buf[0][s->lm_pos] = y[0]; s->lm_buf[1][s->lm_pos] = y[1];
        /* the minimum over the last BRICK_LM + 1 samples: a queue of rising values, the oldest dropped as it leaves the window */
        s->mq_now++;
        while (s->mq_tail != s->mq_head && s->mq_v[(s->mq_tail - 1) & 63] >= req) s->mq_tail--;
        s->mq_v[s->mq_tail & 63] = req; s->mq_t[s->mq_tail & 63] = s->mq_now; s->mq_tail++;
        while (s->mq_now - s->mq_t[s->mq_head & 63] > BRICK_LM) s->mq_head++;
        float h = s->mq_v[s->mq_head & 63];
        if (h < s->lm_env) { s->lm_env = h; s->lm_hold = lhold_n; }
        else if (s->lm_hold > 0) s->lm_hold--;
        else s->lm_env += lR * (h - s->lm_env);
        s->lm_box_pos = (s->lm_box_pos + 1) & 63;
        s->lm_sum += (double)s->lm_env - s->lm_box[(s->lm_box_pos - (BRICK_LM + 1)) & 63];
        s->lm_box[s->lm_box_pos] = s->lm_env;
        if (s->lm_box_pos == 0) {                                   /* re-add now and then: no rounding drift */
            double t = 0.0;
            for (int k = 0; k <= BRICK_LM; k++) t += s->lm_box[(s->lm_box_pos - k) & 63];
            s->lm_sum = t;
        }
        float lg = (float)(s->lm_sum / (BRICK_LM + 1));
        int op = (s->lm_pos - BRICK_LM) & 63;
        for (int ch = 0; ch < 2; ch++) {
            float v = s->lm_buf[ch][op] * lg;
            if (fabsf(v) > BRICK_CEIL) {                             /* last resort: never expected to act beyond rounding */
                if (fabsf(v) > BRICK_CEIL * 1.0001f) s->safety++;
                v = v > 0.0f ? BRICK_CEIL : -BRICK_CEIL;
            }
            y[ch] = v;
        }
        l[i] = mix >= 1.0f ? y[0] : dry[0] * go + mix * (y[0] - dry[0] * go);
        r[i] = mix >= 1.0f ? y[1] : dry[1] * go + mix * (y[1] - dry[1] * go);
    }
}
