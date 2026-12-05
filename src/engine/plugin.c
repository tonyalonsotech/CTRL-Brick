/* plugin.c -- the mpc_engine() glue: parameters in, DSP chain, meters out. It comes with the CTRL standard stages every effect
 * has (input gain, bass width, output, the IN/OUT meters); add the plugin's own stages between bass width and the output,
 * and keep the machinery (parameter table, "state" string, display_rev, meters).
 *
 * Contract (mpc-vst-plugins wrapper/engine.h): 44.1 kHz, interleaved int16 stereo, 128-frame blocks, an effect implements
 * process().
 *
 *   in -> Input Gain -> [IN meter] -> Bass Width (true bypass: bm_on) -> (the plugin's own stages) -> Output -> [OUT meter] -> out
 *
 * The meters are where CTRL MixBus has them: IN after the input gain (what the plugin works on), OUT at the very end.
 *
 * Presets and projects: the MPC saves the plugin through a "state" string served here (get_param("state") /
 * set_param("state", ...)): every sound parameter by KEY with an integer value, so a state saved by one version still loads in
 * a later one (unknown keys are skipped, missing keys take their default). The stock "Init" program comes from presets.json.
 *
 * Screen updates: MPC redraws plugin text only on a full UpdateDisplay, which this plugin does not send while meters run
 * (vst.json DISPLAY_REV_NO_UPDATE). The wrapper polls get_param("display_rev") every ~100 ms and redraws when it moved, so it is
 * bumped when a meter or readout frame changes, and when a switch or option changes (so a Q-Link turn shows on screen).
 *
 * Rules: no allocation, locking or I/O in process(); every stage works in float, only the final conversion clips to int16. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "engine.h"
#include "ctrl_common.h"
#include "ctrl_simple.h"
#include "ctrl_bassmono.h"
#include "ctrl_taper.h"
#include "ctrl_meter.h"
#include "ctrl_readout.h"

/* ---- parameter table, generated from the single .def ---- */
enum {
#define PRM(ID, key, name, kind, def, opts) P_##ID,
#include "params.def"
#undef PRM
    P_COUNT
};
typedef enum { K_OPT, K_KNOB, K_SW, K_METER } kind_t;
typedef struct { const char *key; kind_t kind; double def; const char *opts; } pdef_t;
static const pdef_t PDEF[P_COUNT] = {
#define PRM(ID, key, name, kind, def, opts) { key, K_##kind, def, opts },
#include "params.def"
#undef PRM
};

/* stages, in signal order: each has its own true-bypass crossfade (a stage with no switch stays on). Add the plugin's own
 * stages between S_BASS and S_OUT, and a case for each in apply(), reset_stage() and run_dsp(). */
enum { S_IN, S_BASS, S_OUT, S_COUNT };
#define BYPASS_FADE_MS 6.0f
enum { RD_IN, RD_OUT, RD_COUNT };          /* the dB numbers */
#define N_BAR_FRAMES 4                     /* m_in_l/r, m_out_l/r */
#define N_METER_FRAMES (N_BAR_FRAMES + 2 * RD_COUNT)

typedef struct {
    double v[P_COUNT];                     /* current value of every parameter (knob 0..1, or option index) */
    ctrl_gain_t gin, gout;                   /* input gain, output level (smoothed: a knob turn never steps) */
    ctrl_bassmono_t bass;
    ctrl_xfade_t xf[S_COUNT];
    int was_off[S_COUNT];
    ctrl_meter_t min, mout;
    ctrl_readout_t rd[RD_COUNT];
    int last_frame[N_METER_FRAMES];
    unsigned rev;                          /* display_rev */
} inst_t;

static int find_key(const char *key)
{
    for (int i = 0; i < P_COUNT; i++) if (!strcmp(PDEF[i].key, key)) return i;
    return -1;
}

static int opt_count(const pdef_t *p)
{
    int n = 1;
    for (const char *c = p->opts; *c; c++) if (*c == '|') n++;
    return n;
}

/* an option arrives as its INDEX in digits (the wrapper always sends that: wrapper/vst2_wrap.c norm_to_str) or, from anything else
 * (tests, a hand-written state), as its LABEL. Digits are an index FIRST: options labelled with numbers ("1".."8") would otherwise
 * shadow the indices (bus 2 arrives as "1", which is also the label of bus 1: fixed 2026-11-10, found on the device). */
static int opt_label_index(const pdef_t *p, const char *val)
{
    const char *s = p->opts;
    for (int i = 0; ; i++) {
        const char *e = strchr(s, '|');
        size_t len = e ? (size_t)(e - s) : strlen(s);
        if (strlen(val) == len && !strncasecmp(val, s, len)) return i;
        if (!e) break;
        s = e + 1;
    }
    return -1;
}

static double parse_value(const pdef_t *p, const char *val)
{
    if (p->kind == K_OPT) {
        const char *c = val + (val[0] == '-');
        int digits = *c != 0;
        for (; *c; c++) if (*c < '0' || *c > '9') digits = 0;
        if (digits) {
            int n = atoi(val), top = opt_count(p) - 1;
            return n < 0 ? 0 : n > top ? top : n;
        }
        int li = opt_label_index(p, val);
        return li >= 0 ? li : p->def;
    }
    if (p->kind == K_SW) {
        if (!strcasecmp(val, "on") || !strcasecmp(val, "true")) return 1.0;
        if (!strcasecmp(val, "off") || !strcasecmp(val, "false")) return 0.0;
    }
    double d = atof(val);
    return d < 0.0 ? 0.0 : d > 1.0 ? 1.0 : d;
}

static int on(const inst_t *s, int id) { return s->v[id] >= 0.5; }

/* push parameter `id`'s value into the DSP */
static void apply(inst_t *s, int id)
{
    switch (id) {
    case P_IN_GAIN: ctrl_gain_set_db(&s->gin, ctrl_taper_gain_db((float)s->v[P_IN_GAIN], CTRL_IN_N0, CTRL_IN_MAX_DB)); break;
    case P_BM_ON: ctrl_xfade_set(&s->xf[S_BASS], on(s, P_BM_ON)); break;
    case P_BM_FREQ: ctrl_bassmono_set_freq(&s->bass, ctrl_taper_bass_hz((float)s->v[P_BM_FREQ])); break;
    case P_OUT_GAIN: ctrl_gain_set_db(&s->gout, ctrl_taper_gain_db((float)s->v[P_OUT_GAIN], CTRL_OUT_N0, CTRL_OUT_MAX_DB)); break;
    default: break;   /* meters */
    }
}

static void reset_stage(inst_t *s, int st)
{
    switch (st) {
    case S_IN: ctrl_gain_reset(&s->gin); break;
    case S_BASS: ctrl_bassmono_reset(&s->bass); break;
    case S_OUT: ctrl_gain_reset(&s->gout); break;
    }
}

static void run_dsp(inst_t *s, int st, float *l, float *r, int n)
{
    switch (st) {
    case S_IN: ctrl_gain_process(&s->gin, l, r, n); break;
    case S_BASS: ctrl_bassmono_process(&s->bass, l, r, n); break;
    case S_OUT: ctrl_gain_process(&s->gout, l, r, n); break;
    }
}

/* One stage with a TRUE bypass: fully off = not run at all (state cleared, so it re-enters clean); fully on = run in place; in
 * between = run on a copy and crossfade dry/wet per sample, so switching never clicks. */
static void run_stage(inst_t *s, int st, float *l, float *r, int n)
{
    ctrl_xfade_t *x = &s->xf[st];
    if (ctrl_xfade_off(x)) {
        if (!s->was_off[st]) { reset_stage(s, st); s->was_off[st] = 1; }
        return;
    }
    s->was_off[st] = 0;
    if (ctrl_xfade_on(x)) { run_dsp(s, st, l, r, n); return; }
    float dl[CTRL_BLOCK], dr[CTRL_BLOCK];
    memcpy(dl, l, (size_t)n * sizeof(float));
    memcpy(dr, r, (size_t)n * sizeof(float));
    run_dsp(s, st, l, r, n);
    for (int i = 0; i < n; i++) {
        float m = ctrl_xfade_next(x);
        l[i] = dl[i] + m * (l[i] - dl[i]);
        r[i] = dr[i] + m * (r[i] - dr[i]);
    }
}

/* ---------------------------------------------------------------------------------------------------------- */
static void *create(const char *data_dir)
{
    (void)data_dir;                        /* the plugin keeps no files: the MPC stores presets and projects */
    inst_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    for (int i = 0; i < P_COUNT; i++) s->v[i] = PDEF[i].def;
    ctrl_gain_init(&s->gin, CTRL_FS); ctrl_gain_init(&s->gout, CTRL_FS); ctrl_bassmono_init(&s->bass, CTRL_FS);
    ctrl_meter_init(&s->min, CTRL_FS); ctrl_meter_init(&s->mout, CTRL_FS);
    for (int i = 0; i < RD_COUNT; i++) ctrl_readout_init(&s->rd[i], CTRL_FS);
    for (int i = 0; i < S_COUNT; i++) ctrl_xfade_init(&s->xf[i], CTRL_FS, BYPASS_FADE_MS, 1.0f);
    for (int i = 0; i < P_COUNT; i++) apply(s, i);
    /* start settled at the stored values: no ramp from defaults at load */
    for (int i = 0; i < S_COUNT; i++) { s->xf[i].mix = s->xf[i].target; s->was_off[i] = ctrl_xfade_off(&s->xf[i]); reset_stage(s, i); }
    for (int i = 0; i < N_METER_FRAMES; i++) s->last_frame[i] = -1;
    return s;
}

static void destroy(void *inst) { free(inst); }
static void midi(void *inst, const uint8_t *msg, int len) { (void)inst; (void)msg; (void)len; }

/* ---- the "state" string (the wrapper stores it as the plugin's chunk: MPC projects and presets) ----
 *   ctrl_brick:1;in_gain=700000;bm_freq=400000;bm_on=0;...
 * Knobs and switches in millionths (0..1000000), options their index: integers only, so the text is the same under any locale.
 * Bump the tag only for a change old states cannot be read as (and keep reading the old one). */
#define STATE_TAG "ctrl_brick:1;"

static int state_write(const inst_t *s, char *buf, int cap)
{
    int n = snprintf(buf, (size_t)cap, "%s", STATE_TAG);
    for (int i = 0; i < P_COUNT && n >= 0 && n < cap; i++) {
        if (PDEF[i].kind == K_METER) continue;
        long val = PDEF[i].kind == K_OPT ? (long)s->v[i] : lround(s->v[i] * 1000000.0);
        n += snprintf(buf + n, (size_t)(cap - n), "%s=%ld;", PDEF[i].key, val);
    }
    return n >= 0 && n < cap ? n : 0;      /* 0 = did not fit: report failure rather than a cut-off state */
}

static void state_read(inst_t *s, const char *text)
{
    if (strncmp(text, STATE_TAG, strlen(STATE_TAG)) != 0) return;   /* not ours: leave everything alone */
    double nv[P_COUNT];
    for (int i = 0; i < P_COUNT; i++) nv[i] = PDEF[i].def;
    const char *p = text + strlen(STATE_TAG);
    while (*p) {
        const char *eq = strchr(p, '='), *end = strchr(p, ';');
        if (!end) end = p + strlen(p);
        if (eq && eq < end) {
            char key[40];
            size_t kl = (size_t)(eq - p);
            if (kl < sizeof key) {
                memcpy(key, p, kl); key[kl] = 0;
                int id = find_key(key);
                if (id >= 0 && PDEF[id].kind != K_METER) {
                    long val = strtol(eq + 1, NULL, 10);
                    if (PDEF[id].kind == K_OPT) { int top = opt_count(&PDEF[id]) - 1; nv[id] = val < 0 ? 0 : val > top ? top : (double)val; }
                    else nv[id] = val < 0 ? 0.0 : val > 1000000 ? 1.0 : (double)val / 1000000.0;
                }
            }
        }
        p = *end ? end + 1 : end;
    }
    for (int i = 0; i < P_COUNT; i++) if (PDEF[i].kind != K_METER) s->v[i] = nv[i];   /* assign all, then apply all */
    for (int i = 0; i < P_COUNT; i++) if (PDEF[i].kind != K_METER) apply(s, i);
    s->rev++;
}

static void set_param(void *inst, const char *key, const char *val)
{
    inst_t *s = inst;
    if (!strcmp(key, "state")) { state_read(s, val); return; }
    int id = find_key(key);
    if (id < 0 || PDEF[id].kind == K_METER) return;
    double old = s->v[id];
    s->v[id] = parse_value(&PDEF[id], val);
    apply(s, id);
    /* an option list: report a real change (display_rev), so a Q-Link turn shows on screen; not the host's echo of it */
    if (PDEF[id].kind == K_OPT && s->v[id] != old) s->rev++;
}

/* the on-screen value text of a knob or switch ("<key>_display") */
static int fmt(const inst_t *s, int id, char *buf, int len)
{
    float n = (float)s->v[id];
    switch (id) {
    case P_IN_GAIN: return ctrl_fmt_gain(buf, len, ctrl_taper_gain_db(n, CTRL_IN_N0, CTRL_IN_MAX_DB));
    case P_BM_FREQ: return ctrl_fmt_hz(buf, len, ctrl_taper_bass_hz(n));
    case P_OUT_GAIN: return ctrl_fmt_gain(buf, len, ctrl_taper_gain_db(n, CTRL_OUT_N0, CTRL_OUT_MAX_DB));
    default:
        if (PDEF[id].kind == K_SW) return snprintf(buf, (size_t)len, "%s", on(s, id) ? "On" : "Off");
        return snprintf(buf, (size_t)len, "%.2f", s->v[id]);
    }
}

static int get_param(void *inst, const char *key, char *buf, int buf_len)
{
    inst_t *s = inst;
    if (buf_len <= 0) return 0;
    if (!strcmp(key, "display_rev")) return snprintf(buf, (size_t)buf_len, "%u", s->rev);
    if (!strcmp(key, "state")) return state_write(s, buf, buf_len);
    size_t kl = strlen(key);
    if (kl > 8 && !strcmp(key + kl - 8, "_display")) {
        char base[40];
        if (kl - 8 >= sizeof base) return 0;
        memcpy(base, key, kl - 8); base[kl - 8] = 0;
        int id = find_key(base);
        if (id < 0 || (PDEF[id].kind != K_KNOB && PDEF[id].kind != K_SW)) return 0;
        return fmt(s, id, buf, buf_len);
    }
    int id = find_key(key);
    if (id < 0) return 0;
    switch (PDEF[id].kind) {
    case K_OPT: return snprintf(buf, (size_t)buf_len, "%d", (int)s->v[id]);
    case K_KNOB: case K_SW: return snprintf(buf, (size_t)buf_len, "%g", s->v[id]);
    case K_METER: {
        double v;
        switch (id) {
        case P_M_IN_L: case P_M_IN_R: v = ctrl_meter_value01(&s->min, id == P_M_IN_R); break;
        case P_M_OUT_L: case P_M_OUT_R: v = ctrl_meter_value01(&s->mout, id == P_M_OUT_R); break;
        case P_IN_DB_I: case P_IN_DB_T: case P_OUT_DB_I: case P_OUT_DB_T: {
            int rd = (id - P_IN_DB_I) / 2;
            v = ((id - P_IN_DB_I) & 1) ? ctrl_readout_dec01(s->rd[rd].held_db) : ctrl_readout_int01(s->rd[rd].held_db);
            break;
        }
        default: v = 0.0; break;
        }
        return snprintf(buf, (size_t)buf_len, "%.4f", v);
    }
    }
    return 0;
}

static void render(void *inst, int16_t *out_lr, int frames)
{
    (void)inst;                            /* an effect: no sound of its own */
    memset(out_lr, 0, (size_t)frames * 2 * sizeof(int16_t));
}

static int16_t to_i16(float x)
{
    float v = x * 32768.0f;
    if (!(v > -32768.0f)) return -32768;   /* also catches NaN */
    if (v > 32767.0f) return 32767;
    return (int16_t)lrintf(v);
}

static void meter(ctrl_meter_t *m, ctrl_readout_t *rd, const float *l, const float *r, int n)
{
    ctrl_meter_push(m, l, r, n);
    ctrl_readout_push(rd, ctrl_readout_lin_db(ctrl_block_peak(l, r, n)), n);
}

static void process(void *inst, const int16_t *in_lr, int16_t *out_lr, int frames)
{
    inst_t *s = inst;
    float l[CTRL_BLOCK], r[CTRL_BLOCK];
    while (frames > 0) {
        int n = frames > CTRL_BLOCK ? CTRL_BLOCK : frames;
        for (int i = 0; i < n; i++) { l[i] = (float)in_lr[2 * i] * (1.0f / 32768.0f); r[i] = (float)in_lr[2 * i + 1] * (1.0f / 32768.0f); }
        for (int st = 0; st < S_COUNT; st++) {
            run_stage(s, st, l, r, n);
            if (st == S_IN) meter(&s->min, &s->rd[RD_IN], l, r, n);     /* IN: after the input gain */
        }
        meter(&s->mout, &s->rd[RD_OUT], l, r, n);                       /* OUT: the plugin's output */
        for (int i = 0; i < n; i++) { out_lr[2 * i] = to_i16(l[i]); out_lr[2 * i + 1] = to_i16(r[i]); }

        /* tell the wrapper when a meter's or a readout's filmstrip frame moved */
        const int top = CTRL_METER_FRAMES - 1;
        int f[N_METER_FRAMES] = {
            (int)lroundf(ctrl_meter_value01(&s->min, 0) * top), (int)lroundf(ctrl_meter_value01(&s->min, 1) * top),
            (int)lroundf(ctrl_meter_value01(&s->mout, 0) * top), (int)lroundf(ctrl_meter_value01(&s->mout, 1) * top) };
        for (int k = 0; k < RD_COUNT; k++) ctrl_readout_frames(s->rd[k].held_db, &f[N_BAR_FRAMES + 2 * k], &f[N_BAR_FRAMES + 1 + 2 * k]);
        for (int i = 0; i < N_METER_FRAMES; i++) if (f[i] != s->last_frame[i]) { s->last_frame[i] = f[i]; s->rev++; }

        in_lr += 2 * n; out_lr += 2 * n; frames -= n;
    }
}

static const mpc_engine_t ENGINE = { create, destroy, midi, set_param, get_param, render, process, NULL };
const mpc_engine_t *mpc_engine(void) { return &ENGINE; }
