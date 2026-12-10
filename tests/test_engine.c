/* test_engine.c -- CTRL Brick through its real mpc_engine() interface (set_param / get_param / process), as the wrapper drives it,
 * and its sound (brick_dsp.c) measured directly: Init leaves the sound untouched, the ceiling holds however hard it is driven, a
 * steady tone stays clean at full BRICK, it gets louder, knob moves do not click, and the pictures follow the knobs.
 * Build/run: tests/run_tests.sh. Exit status 0 = all passed. `tests/run_tests.sh fast` also prints the measurements. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "ctrl_taper.h"
#include "brick_dsp.h"
#include "version.h"
#include "loudness.h"

static int g_fail = 0, g_run = 0;
#define CHECK(cond, ...) do { g_run++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { const char *key; const char *kind; double def; } row_t;
static const row_t ROWS[] = {
#define PRM(ID, key, name, kind, def, opts) { key, #kind, def },
#include "params.def"
#undef PRM
};
#define NROWS ((int)(sizeof ROWS / sizeof ROWS[0]))
#define SEC 44100

static const mpc_engine_t *E;
static void setp(void *i, const char *k, const char *v) { E->set_param(i, k, v); }
static void setf(void *i, const char *k, double v) { char b[32]; snprintf(b, sizeof b, "%.6f", v); setp(i, k, b); }
static void gets_(void *i, const char *k, char *b, int n) { b[0] = 0; E->get_param(i, k, b, n); }
static double getd(void *i, const char *k) { char b[64]; gets_(i, k, b, sizeof b); return atof(b); }
static int frame(void *i, const char *k, int frames) { return (int)lround(getd(i, k) * (frames - 1)); }

static unsigned rng = 12345;
static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (double)(rng >> 8) / 16777216.0 * 2.0 - 1.0; }

/* a mix to maximize: kick, snare, a bass line, hats; peaks near -1 dBFS */
static void music(float *l, float *r, int n, double gain)
{
    double bp = 0, kp = 0, lp = 0;
    for (int i = 0; i < n; i++) {
        double t = (double)i / SEC, beat = fmod(t, 0.5), bar = fmod(t, 1.0);
        double kick = exp(-beat * 18.0) * sin(2 * M_PI * (50.0 + 90.0 * exp(-beat * 40.0)) * beat) * 0.75;
        double sn = (bar > 0.5 && bar < 0.7) ? exp(-(bar - 0.5) * 25.0) * rnd() * 0.45 : 0.0;
        double hat = exp(-fmod(t, 0.125) * 80.0) * rnd() * 0.12;
        double f = (fmod(t, 2.0) < 1.0) ? 55.0 : 73.4;
        bp += f / SEC; kp += 0.0;
        double saw = 2.0 * (bp - floor(bp)) - 1.0;
        lp += 0.05 * (saw - lp);                       /* a dull bass */
        double bass = lp * 0.5;
        double pad = 0.08 * (sin(2 * M_PI * 440.0 * t) + sin(2 * M_PI * 554.4 * t + 1) + sin(2 * M_PI * 659.3 * t + 2));
        double m = (kick + sn + hat + bass + pad) * gain * 0.6;
        l[i] = (float)m; r[i] = (float)(m * 0.97 + 0.03 * hat);
    }
}

static double rms(const float *x, int n) { double a = 0; for (int i = 0; i < n; i++) a += (double)x[i] * x[i]; return sqrt(a / n); }
static double peak(const float *x, int n) { double p = 0; for (int i = 0; i < n; i++) if (fabs(x[i]) > p) p = fabs(x[i]); return p; }

/* a steady sine through the dsp at these settings; returns the distortion (residual after fitting the sine, all harmonics and
 * noise) relative to the sine, in percent, over the last second */
static double thd(float brick, float color, float out_db, double hz, double amp, double *out_rms)
{
    static brick_dsp_t d;
    brick_init(&d, SEC);
    brick_set(&d, brick, color, out_db, 0.0f);
    brick_settle(&d);
    int n = 3 * SEC;
    static float l[3 * SEC], r[3 * SEC];
    for (int i = 0; i < n; i++) l[i] = r[i] = (float)(amp * sin(2 * M_PI * hz * i / SEC));
    for (int i = 0; i < n; i += 128) brick_process(&d, l + i, r + i, n - i < 128 ? n - i : 128);
    const float *y = l + 2 * SEC;
    double ss = 0, sc = 0, c2 = 0, s2 = 0, cs = 0;
    for (int i = 0; i < SEC; i++) {
        double ph = 2 * M_PI * hz * (i + 2 * SEC) / SEC, sv = sin(ph), cv = cos(ph);
        ss += y[i] * sv; sc += y[i] * cv; s2 += sv * sv; c2 += cv * cv; cs += sv * cv;
    }
    double a = ss / s2, b = sc / c2, res = 0, fund = 0;
    for (int i = 0; i < SEC; i++) {
        double ph = 2 * M_PI * hz * (i + 2 * SEC) / SEC, f = a * sin(ph) + b * cos(ph);
        fund += f * f; res += (y[i] - f) * (y[i] - f);
    }
    if (out_rms) *out_rms = rms(y, SEC);
    return 100.0 * sqrt(res / fund);
}

/* the LUF meter (src/engine/loudness.h) against ITU-R BS.1770: the spec's 48 kHz K-weighting coefficients, and a 997 Hz sine
 * in both channels reading its peak level in LUFS (the reference the standard is built on) */
static void test_loudness(void)
{
    printf("loudness (BS.1770)\n");
    static luf_t m;
    luf_init(&m, 48000.0);
    CHECK(fabs(m.shelf[0].b0 - 1.53512485958697) < 1e-9 && fabs(m.shelf[0].b1 + 2.69169618940638) < 1e-9 &&
          fabs(m.shelf[0].b2 - 1.19839281085285) < 1e-9 && fabs(m.shelf[0].a1 + 1.69065929318241) < 1e-9 &&
          fabs(m.shelf[0].a2 - 0.73248077421585) < 1e-9, "48 kHz shelf = the spec's (b0 %.14f)", m.shelf[0].b0);
    CHECK(fabs(m.hp[0].a1 + 1.99004745483398) < 1e-9 && fabs(m.hp[0].a2 - 0.99007225036621) < 1e-9,
          "48 kHz high-pass = the spec's (a1 %.14f a2 %.14f)", m.hp[0].a1, m.hp[0].a2);
    const double fss[2] = {44100.0, 48000.0};
    for (int q = 0; q < 2; q++) {
        for (int lev = -20; lev <= -10; lev += 10) {
            luf_init(&m, fss[q]);
            float l[441], r[441];
            double ph = 0, a = pow(10.0, lev / 20.0);
            for (int b = 0; b < 400; b++) {                     /* 4 s at 441-frame blocks */
                for (int i = 0; i < 441; i++) { l[i] = r[i] = (float)(a * sin(ph)); ph += 2 * M_PI * 997.0 / fss[q]; }
                luf_push(&m, l, r, 441);
            }
            CHECK(fabs(m.momentary - lev) < 0.1 && fabs(m.short_term - lev) < 0.1,
                  "%.0f Hz: 997 Hz at %d dBFS reads %.2f / %.2f LUFS", fss[q], lev, m.momentary, m.short_term);
        }
    }
    {   /* left only: the left bar reads the tone (-20 dBFS peak in one channel: -23.0 LUFS), the right one silence, the sum the left */
        luf_init(&m, 44100.0);
        float l[441], z0[441] = {0};
        double ph = 0;
        for (int b = 0; b < 400; b++) {
            for (int i = 0; i < 441; i++) { l[i] = (float)(0.1 * sin(ph)); ph += 2 * M_PI * 997.0 / 44100.0; }
            luf_push(&m, l, z0, 441);
        }
        CHECK(fabs(m.momentary_ch[0] - (-23.01)) < 0.1 && m.momentary_ch[1] == LUF_FLOOR && fabs(m.momentary - m.momentary_ch[0]) < 0.01,
              "left only: L %.2f R %.2f both %.2f LUFS", m.momentary_ch[0], m.momentary_ch[1], m.momentary);
    }
    luf_init(&m, 44100.0);
    float z[441] = {0};
    for (int b = 0; b < 50; b++) luf_push(&m, z, z, 441);
    CHECK(m.momentary == LUF_FLOOR && m.short_term == LUF_FLOOR, "silence reads -inf");
}

int main(int argc, char **argv)
{
    test_loudness();
    int verbose = argc > 1 && argv[1][0];
    E = mpc_engine();
    CHECK(E && E->create && E->process && E->set_param && E->get_param, "engine table");
    void *s = E->create(NULL);
    char b[4096];

    printf("defaults\n");
    for (int k = 0; k < NROWS; k++)
        if (strcmp(ROWS[k].kind, "METER")) CHECK(fabs(getd(s, ROWS[k].key) - ROWS[k].def) < 1e-9, "%s default", ROWS[k].key);
    gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "0"), "brick reads 0, got %s", b);
    gets_(s, "in_gain_display", b, sizeof b); CHECK(!strcmp(b, "+0.0 dB"), "input reads +0.0 dB, got %s", b);
    gets_(s, "color_display", b, sizeof b); CHECK(strstr(b, "0") && strstr(b, "%"), "color reads a percentage, got %s", b);
    gets_(s, "out_gain_display", b, sizeof b); CHECK(!strcmp(b, "+0.0 dB"), "output reads +0.0 dB, got %s", b);

    printf("the live waveform's page markers\n");
    {
        void *u = E->create(NULL);
        int ts = frame(s, "tag", 64), tu = frame(u, "tag", 64);
        CHECK(ts != tu, "two instances, two page markers (%d, %d)", ts, tu);
        setp(u, "tag", "0.5");
        CHECK(frame(u, "tag", 64) == tu, "the host cannot move the marker");
        E->destroy(u);
    }
    CHECK(frame(s, "kv_in_i", 87) == 62 && frame(s, "kv_in_d", 11) == 0 && frame(s, "kv_out_i", 87) == 62, "the gain pictures read 0.0 dB");
    CHECK(frame(s, "in_db_i", 87) == 0 && frame(s, "in_db_t", 11) == 10, "the IN number reads -inf before any sound");

    printf("the brick count and the pictures (one brick per 9.209 knob steps)\n");
    enum { POSE_N = 9, SCARED = 8 };
    setp(s, "brick", "277"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "30"), "step 277 = 30, got %s", b);
    CHECK(frame(s, "anim_pose", POSE_N) == SCARED, "30 bricks: the scared pose");
    static const int ROW_N[7] = { 4, 5, 4, 5, 4, 4, 4 };
    for (int k = 1; k <= 7; k++) { char key[24]; snprintf(key, sizeof key, "anim_row%02d", k); CHECK(frame(s, key, 14) == ROW_N[k - 1], "30 bricks: row %d full", k); }
    CHECK(getd(s, "anim_row08") == 0.0, "30 bricks: row 8 empty");
#if BIG_SPLIT == 56   /* the 1.3.4 test: one strip, counts 0..55 */
    CHECK(frame(s, "bigknob_a", 57) == 31 && frame(s, "bigknob_b", 57) == 0, "30 bricks: the one strip, frame 31");
#else
    CHECK(frame(s, "bigknob_a", 29) == 0 && frame(s, "bigknob_b", 29) == 3, "30 bricks: the knob's second strip, frame 3");
#endif
    CHECK(frame(s, "kv_brick", 56) == 30, "30 bricks: the value picture");
    setp(s, "brick", "276"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "29"), "step 276 = 29, got %s", b);
    CHECK(frame(s, "anim_pose", POSE_N) == 7 && frame(s, "anim_row07", 14) == 3 && getd(s, "anim_row08") == 0.0,
          "29 bricks: the last standing pose, row 7 three bricks");
#if BIG_SPLIT == 56
    CHECK(frame(s, "bigknob_a", 57) == 30 && frame(s, "bigknob_b", 57) == 0, "29 bricks: the one strip, frame 30");
#else
    CHECK(frame(s, "bigknob_a", 29) == 0 && frame(s, "bigknob_b", 29) == 2, "29 bricks: knob strip b frame 2");
#endif
    setp(s, "brick", "33");
    CHECK(frame(s, "anim_pose", POSE_N) == 1 && frame(s, "anim_row01", 14) == 3, "3 bricks: still frame1, three bricks");
    setp(s, "brick", "37");
    CHECK(frame(s, "anim_pose", POSE_N) == 2 && frame(s, "anim_row01", 14) == 4, "4 bricks: the second pose, row 1 full");
    setf(s, "brick", 0.0);
    CHECK(frame(s, "anim_pose", POSE_N) == 1 && getd(s, "anim_row01") == 0.0 && getd(s, "anim_top") == 0.0, "0 bricks: frame1");
    CHECK(frame(s, "bigknob_a", 29) == 1 && frame(s, "bigknob_b", 29) == 0, "0 bricks: knob strip a frame 1");
    setp(s, "brick", "505"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "54"), "step 505 = 54, got %s", b);
    setp(s, "brick", "506"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "55"), "step 506 = 55 (the top 5 steps count as the top), got %s", b);
    setp(s, "brick", "9"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "0"), "step 9 = 0, got %s", b);
    setp(s, "brick", "10"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "1"), "step 10 = 1 (9.209 steps a brick), got %s", b);
    setp(s, "brick", "511"); gets_(s, "brick_display", b, sizeof b); CHECK(!strcmp(b, "55") && getd(s, "brick") == 511.0, "top step 511 = 55, got %s", b);
    CHECK(frame(s, "anim_pose", POSE_N) == 0 && frame(s, "anim_top", 4) == 1 && getd(s, "anim_row13") == 0.0 && frame(s, "anim_row12", 14) == 4,
          "55 bricks: frame3 (the top layer, no pose, row 13 under it hidden)");
    setp(s, "brick", "498");
    CHECK(frame(s, "anim_pose", POSE_N) == SCARED && frame(s, "anim_row13", 14) == 3 && getd(s, "anim_top") == 0.0, "54 bricks: row 13 three");
    CHECK(frame(s, "kv_brick", 56) == 54, "54 bricks: the value picture");
    unsigned rev0 = (unsigned)getd(s, "display_rev");
    setf(s, "color", 1.0);                                      /* 1.3.1: the page stays the rainbow; COLOR shows on its knob */
    CHECK(frame(s, "bg_a", 8) == 0 && frame(s, "bg_b", 10) == 0 && frame(s, "kv_color", 101) == 100 &&
          (unsigned)getd(s, "display_rev") != rev0, "COLOR full: no background frames, the value picture moved");
    setf(s, "color", 0.5);
    CHECK(frame(s, "kv_color", 101) == 50, "COLOR 50 %%: the value picture");
    int last = -1, mono = 1;
    for (int k = 0; k <= 511; k++) { int c; setf(s, "brick", k); gets_(s, "brick_display", b, sizeof b); c = atoi(b); if (c < last) mono = 0; last = c; }
    CHECK(mono && last == 55, "the count only rises over the 512 steps");

    printf("meters\n");
    {
        setf(s, "brick", 0.0); setf(s, "color", 0.0);
        static int16_t in[2 * SEC / 2], out[2 * SEC / 2];
        for (int i = 0; i < SEC / 2; i++) in[2 * i] = in[2 * i + 1] = (int16_t)lrint(16384.0 * sin(2 * M_PI * 1000.0 * i / SEC));
        unsigned r0 = (unsigned)getd(s, "display_rev");
        E->process(s, in, out, SEC / 2);
        CHECK(frame(s, "m_in_l", 21) == 18 && frame(s, "m_in_r", 21) == 18, "IN at -6 dBFS: 18 of 20 bricks lit (%d)", frame(s, "m_in_l", 21));
        CHECK(frame(s, "in_db_i", 87) == 55 && frame(s, "in_db_t", 11) == 0, "IN number reads -6.0 dB");
        CHECK(frame(s, "m_out_l", 21) == 18 && frame(s, "out_db_i", 87) == 55, "OUT at Init: the same");
        CHECK((unsigned)getd(s, "display_rev") != r0, "the meters moved display_rev");
        gets_(s, "dsp_load_display", b, sizeof b); CHECK(strchr(b, '%') != NULL, "DSP LOAD reads %s", b);
        gets_(s, "build_display", b, sizeof b); CHECK(strstr(b, PLUGIN_VERSION_TEXT) != NULL, "BUILD reads %s", b);
        setp(s, "diag_rst", "1");
        gets_(s, "overloads_display", b, sizeof b); CHECK(!strcmp(b, "0"), "RESET PEAK clears OVERLOADS (%s)", b);
    }

    printf("state\n");
    setp(s, "brick", "153"); setf(s, "color", 0.6); setf(s, "in_gain", 0.75); setf(s, "out_gain", 0.7);
    gets_(s, "state", b, sizeof b);
    void *t = E->create(NULL);
    setp(t, "state", b);
    CHECK(getd(t, "brick") == 153.0 && fabs(getd(t, "color") - 0.6) < 1e-6 && fabs(getd(t, "in_gain") - 0.75) < 1e-6
          && fabs(getd(t, "out_gain") - 0.7) < 1e-6, "state round trip: %s", b);
    CHECK(frame(t, "anim_row04", 14) == frame(s, "anim_row04", 14), "state: the pictures follow");
    CHECK(!strstr(b, "kv_") && !strstr(b, "dsp_") && !strstr(b, "m_in") && !strstr(b, "diag"), "state: only the knobs");
    E->destroy(t);
    E->destroy(s);

    printf("Init leaves the sound untouched\n");
    s = E->create(NULL);
    {
        int n = SEC / 2;
        int16_t *in = calloc((size_t)n * 2, sizeof *in), *out = calloc((size_t)n * 2, sizeof *out);
        for (int i = 0; i < 2 * n; i++) in[i] = (int16_t)lrint(rnd() * 32000.0);
        for (int i = 0; i < n; i += 128) E->process(s, in + 2 * i, out + 2 * i, n - i < 128 ? n - i : 128);
        int bad = 0;
        for (int i = BRICK_LATENCY; i < n; i++)
            if (out[2 * i] != in[2 * (i - BRICK_LATENCY)] || out[2 * i + 1] != in[2 * (i - BRICK_LATENCY) + 1]) bad++;
        CHECK(bad == 0, "Init: the output is the input, %d samples later (%.1f ms), bit for bit: %d differ", BRICK_LATENCY,
              1000.0 * BRICK_LATENCY / SEC, bad);
        free(in); free(out);
    }
    E->destroy(s);

    printf("MIX: DRY/WET and OUTPUT\n");
    s = E->create(NULL);
    {
        int n = SEC;
        int16_t *in = calloc((size_t)n * 2, sizeof *in), *out = calloc((size_t)n * 2, sizeof *out);
        for (int i = 0; i < 2 * n; i++) in[i] = (int16_t)lrint(rnd() * 20000.0);
        setp(s, "brick", "511"); setf(s, "color", 1.0); setf(s, "dry_wet", 0.0);
        for (int i = 0; i < n; i += 128) E->process(s, in + 2 * i, out + 2 * i, n - i < 128 ? n - i : 128);
        int bad = 0;
        for (int i = n / 2; i < n; i++)
            if (out[2 * i] != in[2 * (i - BRICK_LATENCY)] || out[2 * i + 1] != in[2 * (i - BRICK_LATENCY) + 1]) bad++;
        CHECK(bad == 0, "DRY/WET fully dry, BRICK and COLOR full: the input, %d samples later, bit for bit: %d differ", BRICK_LATENCY, bad);
        gets_(s, "dry_wet_display", b, sizeof b); CHECK(strstr(b, "0") && strstr(b, "%"), "DRY/WET reads %s", b);
        setf(s, "dry_wet", 1.0); setf(s, "post_out", 0.0);
        for (int i = 0; i < n; i += 128) E->process(s, in + 2 * i, out + 2 * i, n - i < 128 ? n - i : 128);
        int loud = 0;
        for (int i = n / 2; i < 2 * n; i++) if (out[i]) loud++;
        CHECK(loud == 0, "OUTPUT at -inf: silence after everything (%d samples not)", loud);
        CHECK(frame(s, "kv_pout_i", 87) == 0 && frame(s, "kv_mix", 101) == 100, "MIX value pictures: -inf and 100 %%");
        setf(s, "post_out", 0.8); gets_(s, "post_out_display", b, sizeof b); CHECK(!strcmp(b, "+0.0 dB"), "OUTPUT reads %s", b);
        free(in); free(out);
    }
    E->destroy(s);

    printf("the ceiling holds\n");
    {
        static brick_dsp_t d;
        int n = 6 * SEC;
        static float l[6 * SEC], r[6 * SEC];
        const float drives[] = { 0.5f, 1.0f };
        const float outs[] = { 0.0f, 12.0f };
        for (int a = 0; a < 2; a++) for (int o = 0; o < 2; o++) {
            brick_init(&d, SEC);
            brick_set(&d, drives[a], 1.0f, outs[o], 24.0f);
            brick_settle(&d);
            music(l, r, n, 15.8);                                   /* INPUT +24 dB */
            for (int i = 0; i < n; i++) { if (i % 9000 < 3) l[i] = r[i] = (i & 1) ? 16.0f : -16.0f; }   /* and clicks */
            for (int i = 0; i < n; i += 128) brick_process(&d, l + i, r + i, n - i < 128 ? n - i : 128);
            double p = fmax(peak(l, n), peak(r, n));
            CHECK(p <= BRICK_CEIL + 1e-6 && d.safety == 0, "BRICK %.1f, OUTPUT +%g dB, INPUT +24 dB: peak %.4f (ceiling %.4f), "
                  "last-resort clamp %lu", drives[a], outs[o], p, BRICK_CEIL, d.safety);
        }
    }

    printf("a steady tone stays clean\n");
    {
        double o, t1 = thd(1.0f, 0.0f, 0.0f, 1000.0, 0.5, &o);
        if (verbose) printf("  thd: 1k full %.3f%%, ", t1);
        CHECK(t1 < 1.0, "BRICK full, 1 kHz at -6 dBFS: distortion %.3f %% (out %.1f dBFS rms)", t1, 20 * log10(o));
        double t2 = thd(1.0f, 0.0f, 0.0f, 60.0, 0.7, &o);
        CHECK(t2 < 1.0, "BRICK full, 60 Hz at -3 dBFS: distortion %.3f %% (out %.1f dBFS rms)", t2, 20 * log10(o));
        double t3 = thd(1.0f, 1.0f, 0.0f, 1000.0, 0.9, &o);
        CHECK(t3 < 1.5, "BRICK and COLOR full, 1 kHz at -1 dBFS: distortion %.3f %% (out %.1f dBFS rms)", t3, 20 * log10(o));
        double t4 = thd(0.5f, 0.0f, 0.0f, 100.0, 0.5, &o);
        CHECK(t4 < 0.5, "BRICK half, 100 Hz at -6 dBFS: distortion %.3f %%", t4);
        if (verbose) printf("60 Hz full %.3f%%, 1k+COLOR %.3f%%, 100 Hz half %.3f%%\n", t2, t3, t4);
        double t5 = thd(1.0f, 0.0f, 12.0f, 1000.0, 0.5, &o);
        CHECK(t5 < 1.0, "BRICK full, OUTPUT +12 dB (into the limiter), 1 kHz: distortion %.3f %%", t5);
    }

    printf("louder\n");
    {
        static brick_dsp_t d;
        int n = 8 * SEC;
        static float l[8 * SEC], r[8 * SEC], l0[8 * SEC];
        music(l0, r, n, 1.0);
        double in_rms = rms(l0 + 2 * SEC, 6 * SEC), in_pk = peak(l0, n), prev = -1e9;
        if (verbose) printf("  in: peak %.1f dBFS, rms %.1f dBFS\n", 20 * log10(in_pk), 20 * log10(in_rms));
        for (int k = 0; k <= 4; k++) {
            brick_init(&d, SEC);
            brick_set(&d, k / 4.0f, 0.0f, 0.0f, 0.0f);
            brick_settle(&d);
            music(l, r, n, 1.0);
            for (int i = 0; i < n; i += 128) brick_process(&d, l + i, r + i, n - i < 128 ? n - i : 128);
            double o = 20 * log10(rms(l + 2 * SEC, 6 * SEC)), pk = 20 * log10(peak(l, n));
            if (verbose) printf("  BRICK %.2f: rms %.1f dBFS (+%.1f dB), peak %.2f dBFS\n", k / 4.0, o, o - 20 * log10(in_rms), pk);
            CHECK(o >= prev - 0.05, "BRICK %.2f is at least as loud as the step before (%.1f vs %.1f)", k / 4.0, o, prev);
            if (k == 4) CHECK(o - 20 * log10(in_rms) > 7.0, "BRICK full: more than 7 dB louder (+%.1f dB)", o - 20 * log10(in_rms));
            prev = o;
        }
    }

    printf("knob moves do not click\n");
    {
        static brick_dsp_t d;
        int n = 4 * SEC;
        static float l[4 * SEC], r[4 * SEC];
        brick_init(&d, SEC);
        brick_set(&d, 0.0f, 0.0f, 0.0f, 0.0f);
        brick_settle(&d);
        for (int i = 0; i < n; i++) l[i] = r[i] = (float)(0.3 * sin(2 * M_PI * 220.0 * i / SEC));
        double worst = 0;
        float prevl = 0;
        for (int i = 0; i < n; i += 128) {
            double ph = (double)i / n;                             /* BRICK and COLOR jump around, the bypass comes and goes */
            int step = i / 4410;
            brick_set(&d, (step % 3 == 0) ? 0.0f : (float)fmod(ph * 7.3, 1.0), (step % 2) ? (float)fmod(ph * 3.1, 1.0) : 0.0f, 0.0f, 0.0f);
            int m = n - i < 128 ? n - i : 128;
            brick_process(&d, l + i, r + i, m);
            for (int k = 0; k < m; k++) { double dv = fabs(l[i + k] - prevl); if (i + k > BRICK_LATENCY + 4 && dv > worst) worst = dv; prevl = l[i + k]; }
        }
        CHECK(worst < 0.2, "the biggest step between two samples while the knobs jump: %.4f (a 220 Hz tone moves ~0.1 at most)", worst);
    }

    printf("%d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
