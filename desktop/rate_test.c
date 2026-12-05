/* LOCAL ONLY (PluginTemplate/desktop): the VST2 build at the common host rates, loaded the way a host does (dlopen /
 * LoadLibrary). For each rate in 44100, 48000, 88200, 96000, 192000 (and 22050):
 * - effect: a mix of 20 tones (100 Hz to 15 kHz, never repeating within the test) through it at its Init, which leaves the sound
 *   untouched (house rule): the output must be the input delayed, within -60 dB, by the initialDelay it reports plus the
 *   engine's own delay (a look-ahead, which the MPC is not told of either), measured at 44100 Hz and scaled to each rate;
 * - instrument: note A4 (MIDI 69) at velocity 100: there must be sound, and its pitch must be 440 Hz at that rate (autocorrelation over
 *   the second half of one second), within 1 %; it is the engine's own A4 tuning, so a patch detuned by
 *   design shows its offset at every rate alike (the 44100 Hz line is the reference).
 * Usage: rate_test <binary> fx|synth|pt (pt: pt_engine.c, the layer's exact check: out = in delayed by the reported delay;
 * fx: a real effect, which may shape the sound at Init: at every rate clean and at the 44100 Hz level, within 1.5 dB). */
#ifdef _WIN32
#include <windows.h>
#define LIB_OPEN(p) LoadLibraryA(p)
#define LIB_SYM(m, n) ((void *)GetProcAddress(m, n))
typedef HMODULE lib_t;
#else
#include <dlfcn.h>
#define LIB_OPEN(p) dlopen(p, RTLD_NOW | RTLD_LOCAL)
#define LIB_SYM(m, n) dlsym(m, n)
typedef void *lib_t;
#endif
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef struct AEffect AEffect;
typedef intptr_t (*cb)(AEffect*,int32_t,int32_t,intptr_t,void*,float);
struct AEffect { int32_t magic; intptr_t (*d)(AEffect*,int32_t,int32_t,intptr_t,void*,float);
 void (*p)(AEffect*,float**,float**,int32_t); void (*setP)(AEffect*,int32_t,float); float (*getP)(AEffect*,int32_t);
 int32_t np,npar,ni,no,flags; intptr_t r1,r2; int32_t delay,b,c; float io; void*obj,*user; int32_t uid,ver;
 void (*pr)(AEffect*,float**,float**,int32_t); void*pdr; char f[56]; };
typedef struct { int32_t type,byteSize,deltaFrames,flags,noteLength,noteOffset; unsigned char m[4]; char x[4]; } ME;
typedef struct { int32_t n; intptr_t r; void *ev[2]; } EV;
static double ti[16];
static intptr_t host(AEffect*e,int32_t op,int32_t i,intptr_t v,void*p,float o){
    if (op == 1) return 2400;
    if (op == 7) { ti[4] = 120.0; ((int32_t *)&ti[8])[5] = 1 << 10; return (intptr_t)ti; }
    return 0;
}
static int fails, eng_delay, exact;
static double ref_gain;
#define PI 3.14159265358979

static void test_fx(AEffect *(*entry)(cb), double rate) {
    AEffect *a = entry(host);
    a->d(a, 0, 0, 0, 0, 0); a->d(a, 10, 0, 0, 0, (float)rate); a->d(a, 11, 0, 512, 0, 0); a->d(a, 12, 0, 1, 0, 0);
    int L = a->delay, N = (int)rate * 2, bs = 480;             /* two seconds in odd 480-frame blocks */
    float *x = calloc(N, 4), *y = calloc(N, 4), *y2 = calloc(N, 4);
    for (int j = 0; j < N; j++) {
        double v = 0; unsigned seed = 12345;
        for (int t = 0; t < 20; t++) { seed = seed * 1103515245u + 12345u; double f = 100 + (seed >> 8) % (unsigned)(fmin(15000, 0.4 * rate) - 100); seed = seed * 1103515245u + 12345u; v += sin(2 * PI * f * j / rate + (seed >> 8) % 628 / 100.0); }
        x[j] = (float)(0.03 * v);
    }
    for (int at = 0; at < N; at += bs) {
        int k = N - at < bs ? N - at : bs;
        float *in[2] = {x + at, x + at}, *out[2] = {y + at, y2 + at};
        a->pr(a, in, out, k);
    }
    int best = 0; double be = 1e30;                            /* the real delay: the best match within 0..2047 frames */
    for (int s = 0; s < 2048; s++) { double e2 = 0; for (int j = N / 2; j < N / 2 + 4000; j += 2) { double d = y[j] - x[j - s]; e2 += d * d; } if (e2 < be) { be = e2; best = s; } }
    if (rate == 44100) eng_delay = best - L;                   /* the engine's own, in engine frames */
    int want = L + (int)lround(eng_delay * rate / 44100.0);
    double err = 0, sig = 0;                                   /* the last second: out[j] against in[j - want] */
    for (int j = N / 2; j < N; j++) { double d = y[j] - x[j - want]; err += d * d; sig += x[j - want] * (double)x[j - want]; }
    double db = 10 * log10(err / sig + 1e-30);
    double so = 0, si = 0; int finite = 1;
    for (int j = N / 2; j < N; j++) { if (!isfinite(y[j])) finite = 0; so += y[j] * (double)y[j]; si += x[j] * (double)x[j]; }
    double gain = 10 * log10((so + 1e-30) / si);
    if (rate == 44100) ref_gain = gain;
    int ok;
    if (exact) {   /* the pass-through engine: exactly the input, delayed by what is reported */
        ok = db < -60 && abs(best - want) <= 1;
        printf("%s %6.0f Hz: reported delay %4d frames; measured %4d; output against the delayed input %.1f dB\n", ok ? "ok  " : "FAIL", rate, L, best, db);
    } else {       /* a real effect: clean, at the same level as at 44100 Hz */
        ok = finite && so > 0 && fabs(gain - ref_gain) < 1.5;
        printf("%s %6.0f Hz: reported delay %4d frames; level %+.2f dB (%+.2f against 44100 Hz)%s\n", ok ? "ok  " : "FAIL", rate, L, gain,
               gain - ref_gain, db < -40 ? "; passes the sound through" : "");
    }
    if (!ok) fails++;
    a->d(a, 12, 0, 0, 0, 0); a->d(a, 1, 0, 0, 0, 0);
    free(x); free(y); free(y2);
}

static double ref_hz;
static void test_synth(AEffect *(*entry)(cb), double rate) {
    AEffect *a = entry(host);
    a->d(a, 0, 0, 0, 0, 0); a->d(a, 10, 0, 0, 0, (float)rate); a->d(a, 11, 0, 512, 0, 0); a->d(a, 12, 0, 1, 0, 0);
    int N = (int)rate, bs = 512;
    float *y = calloc(N, 4), *y2 = calloc(N, 4);
    ME on = {1, sizeof(ME), 0, 0, 0, 0, {0x90, 69, 100, 0}, {0}};
    EV ev = {1, 0, {&on, 0}};
    a->d(a, 25, 0, 0, &ev, 0);
    for (int at = 0; at < N; at += bs) { int k = N - at < bs ? N - at : bs; float *out[2] = {y + at, y2 + at}; a->pr(a, NULL, out, k); }
    /* pitch by autocorrelation over the second half (zero crossings miscount on a rich, chorused sound): the first lag, between
     * 60 and 2000 Hz and past the first lobe, whose correlation comes within 10 % of the best, refined by a parabola through its neighbours */
    double pk = 0;
    for (int j = N / 2; j < N; j++) if (fabs(y[j]) > pk) pk = fabs(y[j]);
    int lo = (int)(rate / 2000), hi = (int)(rate / 60), W = N / 4;
    double *ac = calloc(hi + 2, sizeof(double)), best = 0;
    for (int lag = lo - 1; lag <= hi + 1; lag++) {
        double c = 0, e1 = 0, e2 = 0;
        for (int j = N / 2; j < N / 2 + W; j++) { c += y[j] * (double)y[j + lag]; e1 += y[j] * (double)y[j]; e2 += y[j + lag] * (double)y[j + lag]; }
        ac[lag] = c / sqrt(e1 * e2 + 1e-30);
        if (lag >= lo && lag <= hi && ac[lag] > best) best = ac[lag];
    }
    double hz = 0;
    int from = lo;   /* past the correlation's first lobe (around lag 0), so a ripple on it is never taken for the period */
    while (from <= hi && ac[from] > 0) from++;
    for (int lag = from; lag <= hi; lag++)
        if (ac[lag] >= 0.9 * best && ac[lag] >= ac[lag - 1] && ac[lag] >= ac[lag + 1]) {
            double d = ac[lag - 1] - 2 * ac[lag] + ac[lag + 1], off = d != 0 ? 0.5 * (ac[lag - 1] - ac[lag + 1]) / d : 0;
            hz = rate / (lag + off);
            break;
        }
    free(ac);
    if (!ref_hz) ref_hz = hz;
    int ok = pk > 0.001 && hz > 0 && fabs(hz / ref_hz - 1) < 0.01;
    printf("%s %6.0f Hz: A4 sounds (peak %.3f), %.2f Hz (%+.2f %% against 44100 Hz)\n", ok ? "ok  " : "FAIL", rate, pk, hz, (hz / ref_hz - 1) * 100);
    if (!ok) fails++;
    a->d(a, 12, 0, 0, 0, 0); a->d(a, 1, 0, 0, 0, 0);
    free(y); free(y2);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <binary> fx|synth\n", argv[0]); return 2; }
    lib_t m = LIB_OPEN(argv[1]);
    if (!m) { printf("FAIL load %s\n", argv[1]); return 1; }
    AEffect *(*entry)(cb) = (AEffect *(*)(cb))LIB_SYM(m, "VSTPluginMain");
    if (!entry) { printf("FAIL no VSTPluginMain\n"); return 1; }
    const double rates[] = {44100, 48000, 88200, 96000, 192000, 22050};
    exact = !strcmp(argv[2], "pt");
    for (int i = 0; i < 6; i++) { if (strcmp(argv[2], "synth")) test_fx(entry, rates[i]); else test_synth(entry, rates[i]); }
    printf("%s\n", fails ? "RATES FAILED" : "RATES PASSED");
    return fails ? 1 : 0;
}
