/* test_engine.c -- the plugin through its real mpc_engine() interface (set_param / get_param / process), as the wrapper drives
 * it: defaults, parameter text, the "state" string MPC stores for presets and projects, the ON/OFF switch, meters and
 * display_rev, and the CTRL standard controls (input gain, bass width, output). Build/run: tests/run_tests.sh. Exit status 0 = all passed. Add a check for every parameter you add. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "ctrl_meter.h"
#include "ctrl_taper.h"

static int g_fail = 0, g_run = 0;
#define CHECK(cond, ...) do { g_run++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { const char *key; const char *kind; double def; } row_t;
static const row_t ROWS[] = {
#define PRM(ID, key, name, kind, def, opts) { key, #kind, def },
#include "params.def"
#undef PRM
};
#define NROWS ((int)(sizeof ROWS / sizeof ROWS[0]))

static const mpc_engine_t *E;
static void setp(void *i, const char *k, const char *v) { E->set_param(i, k, v); }
static void gets_(void *i, const char *k, char *b, int n) { b[0] = 0; E->get_param(i, k, b, n); }
static double getd(void *i, const char *k) { char b[64]; gets_(i, k, b, sizeof b); return atof(b); }

/* n frames of a stereo sine (`hz`, int16 peak `amp`; `anti` = right channel inverted, as an out-of-phase bass); returns the
 * output's peak over the last half of the run (after the gains have glided to their targets) */
static int run_sine(void *i, double amp, double hz, int anti, int frames)
{
    static long pos = 0;
    int16_t in[256], out[256];
    int peak = 0;
    for (int done = 0; done < frames; done += 128) {
        for (int k = 0; k < 128; k++, pos++) {
            int16_t x = (int16_t)lrint(amp * sin(2 * M_PI * hz * pos / 44100.0));
            in[2 * k] = x; in[2 * k + 1] = anti ? (int16_t)-x : x;
        }
        E->process(i, in, out, 128);
        if (done >= frames / 2) for (int k = 0; k < 256; k++) if (abs(out[k]) > peak) peak = abs(out[k]);
    }
    return peak;
}
#define run_tone(i, amp, frames) run_sine(i, amp, 1000.0, 0, frames)

int main(void)
{
    E = mpc_engine();
    CHECK(E && E->create && E->process && E->set_param && E->get_param, "engine table");
    void *s = E->create(NULL);
    char b[4096];
    const int SEC = 44100;

    printf("defaults\n");
    for (int k = 0; k < NROWS; k++)
        if (strcmp(ROWS[k].kind, "METER")) CHECK(fabs(getd(s, ROWS[k].key) - ROWS[k].def) < 1e-9, "%s default", ROWS[k].key);
    gets_(s, "in_gain_display", b, sizeof b); CHECK(!strcmp(b, "+0.0 dB"), "in_gain default reads +0.0 dB, got %s", b);
    gets_(s, "out_gain_display", b, sizeof b); CHECK(!strcmp(b, "+0.0 dB"), "out_gain default reads +0.0 dB, got %s", b);
    gets_(s, "bm_on_display", b, sizeof b); CHECK(!strcmp(b, "Off"), "bass width starts Off, got %s", b);
    gets_(s, "bm_freq_display", b, sizeof b); CHECK(strstr(b, "Hz") != NULL, "bass freq reads in Hz, got %s", b);

    printf("the standard chain\n");
    int p = run_tone(s, 10000, SEC / 2);
    CHECK(abs(p - 10000) <= 2, "Init is transparent: peak %d", p);
    p = run_sine(s, 10000, 50.0, 1, SEC);
    CHECK(p > 9900, "bass width off: an out-of-phase 50 Hz bass passes, peak %d", p);
    setp(s, "bm_on", "1");
    p = run_sine(s, 10000, 50.0, 1, SEC);
    CHECK(p < 1000, "bass width on: the out-of-phase bass is made mono (cancels), peak %d", p);
    p = run_sine(s, 10000, 5000.0, 1, SEC / 2);
    CHECK(p > 9500, "bass width on: highs keep their stereo, peak %d", p);
    setp(s, "bm_on", "0.3");                                 /* a switch below 0.5 is off */
    gets_(s, "bm_on_display", b, sizeof b); CHECK(!strcmp(b, "Off"), "switch at 0.3 reads Off, got %s", b);

    char v[32];
    snprintf(v, sizeof v, "%.6f", ctrl_taper_gain_n_from_db(-6.0f, CTRL_IN_N0, CTRL_IN_MAX_DB));
    setp(s, "in_gain", v);
    p = run_tone(s, 10000, SEC / 2);
    CHECK(abs(p - 5012) <= 30, "in gain -6 dB: peak %d", p);
    double in6 = getd(s, "m_in_l");
    setp(s, "in_gain", "0.7");
    snprintf(v, sizeof v, "%.6f", ctrl_taper_gain_n_from_db(-6.0f, CTRL_OUT_N0, CTRL_OUT_MAX_DB));
    setp(s, "out_gain", v);
    p = run_tone(s, 10000, SEC / 2);
    CHECK(abs(p - 5012) <= 30, "output -6 dB: peak %d", p);
    CHECK(getd(s, "m_in_l") > in6 && getd(s, "m_out_l") < getd(s, "m_in_l"), "IN meter after the input gain, OUT after the output");
    setp(s, "in_gain", "0");
    run_tone(s, 10000, SEC / 2);
    gets_(s, "in_gain_display", b, sizeof b); CHECK(!strcmp(b, "-inf dB"), "in gain at 0 reads -inf dB, got %s", b);
    CHECK(run_tone(s, 10000, SEC / 2) == 0, "in gain at 0 is silent");

    printf("state\n");
    setp(s, "in_gain", "0.25");
    setp(s, "bm_on", "1");
    int n = E->get_param(s, "state", b, sizeof b);
    CHECK(n > 0 && strstr(b, "in_gain=250000;") && strstr(b, "bm_on=1000000;") && !strstr(b, "m_in_l"), "state: %s", b);
    void *t = E->create(NULL);
    setp(t, "state", b);
    CHECK(fabs(getd(t, "in_gain") - 0.25) < 1e-6 && getd(t, "bm_on") == 1.0, "state round trip");
    setp(t, "state", "somebody-else:1;in_gain=1;");          /* not ours: ignored */
    CHECK(fabs(getd(t, "in_gain") - 0.25) < 1e-6, "a foreign state is ignored");
    char st[64]; snprintf(st, sizeof st, "%.*s", (int)(strchr(b, ';') - b + 1), b);
    strcat(st, "in_gain=500000;nosuch=3;");                  /* missing keys -> default, unknown keys skipped */
    setp(t, "state", st);
    CHECK(fabs(getd(t, "in_gain") - 0.5) < 1e-6 && getd(t, "bm_on") == 0.0, "partial state: %s", st);

    printf("display_rev\n");
    unsigned r0 = (unsigned)getd(t, "display_rev");
    run_tone(t, 10000, 4096);
    CHECK((unsigned)getd(t, "display_rev") != r0, "a moving meter bumps display_rev");
    CHECK(getd(t, "in_db_i") > 0.0 && getd(t, "out_db_i") > 0.0, "the dB readouts have a value");

    E->destroy(t);
    E->destroy(s);
    printf("%d checks, %d failed\n", g_run, g_fail);
    return g_fail != 0;
}
