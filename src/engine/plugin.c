/* plugin.c -- the mpc_engine() glue for CTRL Brick: parameters in, the sound (brick_dsp.c), the page's pictures out.
 *
 * Contract (mpc-vst-plugins wrapper/engine.h): 44.1 kHz, interleaved int16 stereo, 128-frame blocks, an effect implements process().
 *
 *   in -> INPUT -> brick_dsp (high-pass, BRICK drive + compressor, COLOR, oversampled clipper, OUTPUT, brickwall limiter) -> out
 *
 * The pages (tools/gen_layout.py) are pictures that follow display parameters: the background follows COLOR (bg_a, bg_b: two
 * rainbow layers whose opacities combine, bg_frames()), the big BRICK knob and the character follow the BRICK knob in half-brick
 * steps (bigknob_a/b, anim_*: each brick fades in over two steps), the knob values are pictures too (kv_*), and the IN / OUT meters
 * and their dB numbers follow the sound (m_*, *_db_*). The count runs 0..BRICKS over the knob, MID at its middle (frame2 of the
 * user's animation: seven full rows), so the two halves of the knob move at slightly different rates. These tables must match
 * tools/brick_anim.py and tools/gen_layout.py (tests/run_tests.sh checks it).
 * The UTILITY page's DSP bank: DSP LOAD, DSP PEAK, OVERLOADS, BUILD and RESET PEAK, as CTRL MultiBand's.
 *
 * Presets and projects: the MPC saves the plugin through a "state" string served here (get_param("state") /
 * set_param("state", ...)): every sound parameter by KEY with an integer value, so a state saved by one version still loads in
 * a later one (unknown keys are skipped, missing keys take their default). The stock "Init" program comes from presets.json.
 *
 * Screen updates: the wrapper polls get_param("display_rev") every ~100 ms and redraws when it moved (vst.json
 * DISPLAY_REV_NO_UPDATE), so it is bumped whenever one of the pictures' frames changes.
 *
 * Rules: no allocation, locking or I/O in process(); every stage works in float, only the final conversion clips to int16. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "engine.h"
#include "ctrl_common.h"
#include "ctrl_simple.h"
#include "ctrl_taper.h"
#include "ctrl_meter.h"
#include "loudness.h"
#include "ctrl_readout.h"
#include "brick_dsp.h"
#include "version.h"                       /* PLUGIN_VERSION_TEXT, for BUILD */
#include "brick_live.h"                    /* 1.2.1: the live waveform on the MPC screen (src/live/) */
#include <time.h>
#if defined(__aarch64__)
#define BUILD_GEN "GEN 2"                  /* the aarch64 build: MPC Gen 2 */
#elif defined(__arm__)
#define BUILD_GEN "GEN 1"                  /* the armv7 build: MPC Gen 1 */
#else
#define BUILD_GEN "DESKTOP"                /* a host test build */
#endif

#define BRICKS 55
#define MID 30
#define STEPS 1                            /* steps per brick: each brick appears whole (1.0.1-1.0.2: 2, a fade) */
#define ROWS 13
static const int ROW_N[ROWS] = { 4, 5, 4, 5, 4, 4, 4, 5, 4, 4, 4, 4, 4 };
static const int POSE_AT[7] = { 0, 4, 9, 13, 17, 21, 26 };   /* the count each standing pose starts at */
#define POSES 7
#define TWEEN0 8                           /* anim_pose's frames: 1..7 the standing poses, then frame2 (in-betweens only with STEPS 2) */
#define SCARED 8
#define ROW_FRAMES 14                      /* every anim_row strip: its own 2n + 1 frames, then blanks (MPC draws a strip wider than */
#define TOP_FRAMES 4                       /* tall as the whole picture shrunk: tools/brick_anim.py pads them) */
#define BIG_SPLIT 56                       /* 1.3.4 TEST (one strip): bigknob_a = counts 0..55; normally 28 (a: 0..27, b: 28..55); frame 0 = nothing */
#define BG_A_FRAMES 8
#define BG_B_FRAMES 10
#define BG_R 0.605963                      /* tools/gen_layout.py BG_R: 0.03^(1/7) */
#define KV_PCT_FRAMES 101
#define HICLIP_FROM 41                     /* the highs' soft clip starts past this many bricks */

/* ---- parameter table, generated from the single .def ---- */
enum {
#define PRM(ID, key, name, kind, def, opts) P_##ID,
#include "params.def"
#undef PRM
    P_COUNT
};
typedef enum { K_OPT, K_KNOB, K_SW, K_METER, K_READ, K_TRIG } kind_t;
typedef struct { const char *key; kind_t kind; double def; const char *opts; } pdef_t;
static const pdef_t PDEF[P_COUNT] = {
#define PRM(ID, key, name, kind, def, opts) { key, K_##kind, def, opts },
#include "params.def"
#undef PRM
};

typedef struct {
    double v[P_COUNT];                     /* current value of every parameter (knob 0..1) */
    ctrl_gain_t gin;                       /* INPUT (smoothed: a knob turn never steps) */
    ctrl_gain_t gpost;                     /* MIX bank OUTPUT, after everything */
    ctrl_smooth_t wet;                     /* MIX bank DRY/WET, 0..1 */
    float dry[2][256]; int dry_pos;        /* the untouched input, delayed by BRICK_LATENCY to line up with the effect */
    brick_dsp_t dsp;
    int frame[P_COUNT];                    /* the display parameters' current frames */
    unsigned rev;                          /* display_rev */
    luf_t luf;                             /* the BRICK page's LUF meter: the output's loudness */
    ctrl_meter_t min, mout;                /* IN (after INPUT) and OUT */
    ctrl_readout_t rd_in, rd_out;
    double load_us;                        /* DSP LOAD: this plugin's time a 128-frame block, smoothed */
    int load_frames, load_shown, peak_shown;   /* tenths of a %; the text moves at most twice a second */
    unsigned overloads;
    brick_live_t *live;                    /* the live waveform (NULL: none, the page shows without it) */
} inst_t;

static int no_state(int id) { return PDEF[id].kind == K_METER || PDEF[id].kind == K_READ || PDEF[id].kind == K_TRIG; }

/* The BRICK knob (the user's spec, 2026-12-05): 512 steps on the wire (0..BRICK_TOP, one per Q-Link event: tools/gen_params.py
 * STEPPED), one brick per BRICK_PER knob steps, so 55 at step 507; v (0..1) = step / BRICK_TOP inside. Its picture step
 * 0..STEPS * BRICKS (half bricks): */
#define BRICK_TOP 511
#define BRICK_PER 9.209
#define BRICK_END 5                        /* the last steps at each end count as the end: MPC can leave the knob that far short of it
                                              (it keeps its own value in a turn and stops sending at its end; gen_params nudge_pct 1) */
static int brick_knob_step(double v) { return (int)lround(v * BRICK_TOP); }
static int brick_step(double v)
{
    int k = brick_knob_step(v);
    if (k >= BRICK_TOP - BRICK_END) return STEPS * BRICKS;
    int h = (int)floor(k * STEPS / BRICK_PER + 1e-9);
    return h > STEPS * BRICKS ? STEPS * BRICKS : h;
}
/* the drive the sound gets, 0..1: nothing in the bottom BRICK_END steps, all of it in the top ones */
static float brick_drive01(double v)
{
    int k = brick_knob_step(v);
    if (k <= BRICK_END) return 0.0f;
    if (k >= BRICK_TOP - BRICK_END) return 1.0f;
    return (float)(k - BRICK_END) / (BRICK_TOP - 2 * BRICK_END);
}
static int brick_count(double v) { return brick_step(v) / STEPS; }

static int frames_of(int id)
{
    switch (id) {
    case P_BG_A: return BG_A_FRAMES;
    case P_BG_B: return BG_B_FRAMES;
    case P_LBL: return 2;
    case P_BIG_A: case P_BIG_B: return BIG_SPLIT + 1;
    case P_A_POSE: return SCARED + 1;
    case P_A_TOP: return TOP_FRAMES;
    case P_M_IN_L: case P_M_IN_R: case P_M_OUT_L: case P_M_OUT_R: case P_M_LUF: case P_M_LUF_R: return CTRL_METER_FRAMES;
    case P_LUF_I: return CTRL_READOUT_INT_FRAMES;
    case P_LUF_D: return CTRL_READOUT_DEC_FRAMES;
    case P_IN_DB_I: case P_OUT_DB_I: case P_KV_IN_I: case P_KV_OUT_I: return CTRL_READOUT_INT_FRAMES;
    case P_IN_DB_T: case P_OUT_DB_T: case P_KV_IN_D: case P_KV_OUT_D: return CTRL_READOUT_DEC_FRAMES;
    case P_KV_BRICK: return BRICKS + 1;
    case P_KV_COLOR: case P_KV_MIX: return KV_PCT_FRAMES;
    case P_KV_POUT_I: return CTRL_READOUT_INT_FRAMES;
    case P_KV_POUT_D: return CTRL_READOUT_DEC_FRAMES;
    case P_TAG: return 64;
    }
    return ROW_FRAMES;                     /* anim_row01..13 */
}

static float in_db(const inst_t *s) { return ctrl_taper_gain_db((float)s->v[P_IN_GAIN], CTRL_IN_N0, CTRL_IN_MAX_DB); }
static float out_db(const inst_t *s) { return ctrl_taper_gain_db((float)s->v[P_OUT_GAIN], CTRL_OUT_N0, CTRL_OUT_MAX_DB); }
static float post_db(const inst_t *s) { return ctrl_taper_gain_db((float)s->v[P_POST_OUT], CTRL_OUT_N0, CTRL_OUT_MAX_DB); }

static int set_frame(inst_t *s, int id, int f)
{
    if (f == s->frame[id]) return 0;
    s->frame[id] = f;
    s->rev++;
    return 1;
}

/* every knob-driven picture's frame (the rule of tools/brick_anim.py frames_for()); bumps display_rev when one moved */
static void pictures(inst_t *s)
{
    int step = brick_step(s->v[P_BRICK]), c = step / STEPS, half = step % STEPS;
    /* 1.3.1 (the user): the page is always the full rainbow (one still picture); COLOR shows on its own knob, white to yellow.
     * bg_a / bg_b stay as parameters (appended ones never go) but no picture follows them */
    const int fa = BG_A_FRAMES - 1, fb = 0;
    set_frame(s, P_BG_A, 0);
    set_frame(s, P_BG_B, 0);
    set_frame(s, P_LBL, 0);
    set_frame(s, P_BIG_A, c < BIG_SPLIT ? c + 1 : 0);
    set_frame(s, P_BIG_B, c < BIG_SPLIT ? 0 : c - BIG_SPLIT + 1);
    int k = 0;
    for (int i = 0; i < POSES; i++) if (POSE_AT[i] <= c) k = i;
    int pose = 1 + k;
    (void)half;
    set_frame(s, P_A_POSE, c >= BRICKS ? 0 : c >= MID ? SCARED : pose);
    int left = c;
    for (int k = 0; k < ROWS; k++) {
        int n = left < 0 ? 0 : left > ROW_N[k] ? ROW_N[k] : left;
        int f = STEPS * n + (half && left >= 0 && left < ROW_N[k] ? 1 : 0);    /* (STEPS 2: the next brick half in) */
        set_frame(s, P_A_ROW01 + k, (c >= BRICKS && k == ROWS - 1) ? 0 : f);  /* the top row comes in with the hands (anim_top) */
        left -= ROW_N[k];
    }
    set_frame(s, P_A_TOP, c >= BRICKS ? 1 : 0);
    /* the knob values */
    int fi, fd;
    set_frame(s, P_KV_BRICK, c);
    ctrl_readout_frames(in_db(s), &fi, &fd);
    set_frame(s, P_KV_IN_I, fi); set_frame(s, P_KV_IN_D, fd);
    ctrl_readout_frames(out_db(s), &fi, &fd);
    set_frame(s, P_KV_OUT_I, fi); set_frame(s, P_KV_OUT_D, fd);
    set_frame(s, P_KV_COLOR, (int)lround(s->v[P_COLOR] * (KV_PCT_FRAMES - 1)));
    ctrl_readout_frames(post_db(s), &fi, &fd);
    set_frame(s, P_KV_POUT_I, fi); set_frame(s, P_KV_POUT_D, fd);
    set_frame(s, P_KV_MIX, (int)lround(s->v[P_DRY_WET] * (KV_PCT_FRAMES - 1)));
    /* the live waveform: its page markers show this instance's number; its picture follows COLOR and the BRICK knob (the knob's
     * body turns with the knob itself, not the brick count: the user, 2026-12-09) */
    int id = brick_live_instance(s->live);
    set_frame(s, P_TAG, id < 0 ? 0 : id);
    brick_live_view(s->live, fa, fb, s->v[P_BRICK]);
    brick_live_frames(s->live, s->frame, P_COUNT);
}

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
    if (p == &PDEF[P_BRICK]) {                                     /* a step 0..BRICK_TOP */
        double d = floor(atof(val) + 0.5) / BRICK_TOP;
        return d < 0.0 ? 0.0 : d > 1.0 ? 1.0 : d;
    }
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

/* push the knobs into the sound and the pictures */
static void apply(inst_t *s)
{
    ctrl_gain_set_db(&s->gin, in_db(s));
    ctrl_gain_set_db(&s->gpost, post_db(s));
    ctrl_smooth_set(&s->wet, (float)s->v[P_DRY_WET]);
    brick_set(&s->dsp, brick_drive01(s->v[P_BRICK]), (float)s->v[P_COLOR], out_db(s), in_db(s));
    int c = brick_count(s->v[P_BRICK]);                     /* the highs' soft clip: from 42 bricks, full at 55 (the user, 2026-12-05) */
    brick_set_hiclip(&s->dsp, c > HICLIP_FROM ? (float)(c - HICLIP_FROM) / (BRICKS - HICLIP_FROM) : 0.0f);
    pictures(s);
}

/* ---------------------------------------------------------------------------------------------------------- */
static void *create(const char *data_dir)
{
    (void)data_dir;                        /* the plugin keeps no files: the MPC stores presets and projects */
    inst_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    for (int i = 0; i < P_COUNT; i++) s->v[i] = PDEF[i].def;
    ctrl_gain_init(&s->gin, CTRL_FS);
    ctrl_gain_init(&s->gpost, CTRL_FS);
    ctrl_smooth_init(&s->wet, CTRL_FS, 20.0f, 1.0f);
    brick_init(&s->dsp, CTRL_FS);
    for (int i = 0; i < P_COUNT; i++) s->frame[i] = 0;
    ctrl_meter_init(&s->min, CTRL_FS);
    ctrl_meter_init(&s->mout, CTRL_FS);
    ctrl_readout_init(&s->rd_in, CTRL_FS);
    ctrl_readout_init(&s->rd_out, CTRL_FS);
    s->frame[P_IN_DB_T] = s->frame[P_OUT_DB_T] = CTRL_READOUT_DEC_FRAMES - 1;   /* "-inf dB" until sound comes */
    s->frame[P_LUF_D] = CTRL_READOUT_DEC_FRAMES - 1;
    luf_init(&s->luf, CTRL_FS);
    s->live = brick_live_create();
    apply(s);
    ctrl_gain_reset(&s->gin);              /* start settled at the stored values: no ramp from defaults at load */
    ctrl_gain_reset(&s->gpost);
    s->wet.v = s->wet.t;
    brick_settle(&s->dsp);
    return s;
}

static void destroy(void *inst)
{
    inst_t *s = inst;
    if (s) brick_live_destroy(s->live);
    free(s);
}
static void midi(void *inst, const uint8_t *msg, int len) { (void)inst; (void)msg; (void)len; }

/* ---- the "state" string (the wrapper stores it as the plugin's chunk: MPC projects and presets) ----
 *   ctrl_brick:1;brick=0;in_gain=700000;color=0;out_gain=800000;
 * Knobs and switches in millionths (0..1000000), options their index: integers only, so the text is the same under any locale.
 * Bump the tag only for a change old states cannot be read as (and keep reading the old one). */
#define STATE_TAG "ctrl_brick:1;"

static int state_write(const inst_t *s, char *buf, int cap)
{
    int n = snprintf(buf, (size_t)cap, "%s", STATE_TAG);
    for (int i = 0; i < P_COUNT && n >= 0 && n < cap; i++) {
        if (no_state(i)) continue;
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
                if (id >= 0 && !no_state(id)) {
                    long val = strtol(eq + 1, NULL, 10);
                    if (PDEF[id].kind == K_OPT) { int top = opt_count(&PDEF[id]) - 1; nv[id] = val < 0 ? 0 : val > top ? top : (double)val; }
                    else nv[id] = val < 0 ? 0.0 : val > 1000000 ? 1.0 : (double)val / 1000000.0;
                }
            }
        }
        p = *end ? end + 1 : end;
    }
    for (int i = 0; i < P_COUNT; i++) if (!no_state(i)) s->v[i] = nv[i];   /* assign all, then apply */
    apply(s);
    s->rev++;
}

static void set_param(void *inst, const char *key, const char *val)
{
    inst_t *s = inst;
    if (!strcmp(key, "state")) { state_read(s, val); return; }
    int id = find_key(key);
    if (id < 0 || PDEF[id].kind == K_METER || PDEF[id].kind == K_READ) return;
    if (PDEF[id].kind == K_TRIG) {                                     /* RESET PEAK */
        if (atof(val) >= 0.5 && id == P_DIAG_RST) { s->peak_shown = s->load_shown; s->overloads = 0; s->rev++; }
        return;
    }
    s->v[id] = parse_value(&PDEF[id], val);
    apply(s);
}

/* the on-screen value text of a knob ("<key>_display") */
static int fmt(const inst_t *s, int id, char *buf, int len)
{
    float n = (float)s->v[id];
    switch (id) {
    case P_BRICK: return snprintf(buf, (size_t)len, "%d", brick_count(n));
    case P_IN_GAIN: return ctrl_fmt_gain(buf, len, in_db(s));
    case P_COLOR: return ctrl_fmt_percent(buf, len, n);
    case P_OUT_GAIN: return ctrl_fmt_gain(buf, len, out_db(s));
    case P_POST_OUT: return ctrl_fmt_gain(buf, len, post_db(s));
    case P_DRY_WET: return ctrl_fmt_percent(buf, len, n);
    default: return snprintf(buf, (size_t)len, "%.2f", s->v[id]);
    }
}

/* the DSP bank's text */
static int fmt_read(const inst_t *s, int id, char *buf, int len)
{
    if (id == P_DSP_LOAD) return snprintf(buf, (size_t)len, "%.1f %%", (s->load_shown > 0 ? s->load_shown : 0) / 10.0);
    if (id == P_DSP_PEAK) return snprintf(buf, (size_t)len, "%.1f %%", s->peak_shown / 10.0);
    if (id == P_OVERLOADS) return snprintf(buf, (size_t)len, "%u", s->overloads);
    if (id == P_BUILD) return snprintf(buf, (size_t)len, "%s %s", PLUGIN_VERSION_TEXT, BUILD_GEN);
    return 0;
}
/* ... and a value that changes with it (MPC redraws a readout when its value moves) */
static double read_value(const inst_t *s, int id)
{
    if (id == P_DSP_LOAD) return ((s->load_shown > 0 ? s->load_shown : 0) % 1000) / 1000.0;
    if (id == P_DSP_PEAK) return (s->peak_shown % 1000) / 1000.0;
    if (id == P_OVERLOADS) return (s->overloads % 1000) / 1000.0;
    return 0.0;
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
        if (id >= 0 && PDEF[id].kind == K_READ) return fmt_read(s, id, buf, buf_len);
        if (id < 0 || (PDEF[id].kind != K_KNOB && PDEF[id].kind != K_SW)) return 0;
        return fmt(s, id, buf, buf_len);
    }
    int id = find_key(key);
    if (id < 0) return 0;
    switch (PDEF[id].kind) {
    case K_OPT: return snprintf(buf, (size_t)buf_len, "%d", (int)s->v[id]);
    case K_KNOB: case K_SW:
        if (id == P_BRICK) return snprintf(buf, (size_t)buf_len, "%d", brick_knob_step(s->v[id]));
        return snprintf(buf, (size_t)buf_len, "%g", s->v[id]);
    case K_READ: return snprintf(buf, (size_t)buf_len, "%.4f", read_value(s, id));
    case K_TRIG: return snprintf(buf, (size_t)buf_len, "0");
    case K_METER: return snprintf(buf, (size_t)buf_len, "%.4f", (double)s->frame[id] / (frames_of(id) - 1));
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

/* Denormals (tiny floats as the filters fall silent) are very slow on ARM: flushed to zero while the engine runs, the host's own
 * setting given back after (as CTRL MultiBand) */
#if defined(__x86_64__) || defined(__i386__)
#include <xmmintrin.h>
#endif
typedef unsigned long fpstate_t;
static fpstate_t flush_denormals(void)
{
#if defined(__aarch64__)
    unsigned long r; __asm__ volatile("mrs %0, fpcr" : "=r"(r)); __asm__ volatile("msr fpcr, %0" :: "r"(r | (1UL << 24))); return r;
#elif defined(__arm__) && defined(__ARM_FP)
    unsigned int r; __asm__ volatile("vmrs %0, fpscr" : "=r"(r)); __asm__ volatile("vmsr fpscr, %0" :: "r"(r | (1U << 24))); return r;
#elif defined(__x86_64__) || defined(__i386__)
    unsigned int r = _mm_getcsr(); _mm_setcsr(r | 0x8040); return r;
#else
    return 0;
#endif
}
static void restore_fp(fpstate_t r)
{
#if defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" :: "r"(r));
#elif defined(__arm__) && defined(__ARM_FP)
    unsigned int v = (unsigned int)r; __asm__ volatile("vmsr fpscr, %0" :: "r"(v));
#elif defined(__x86_64__) || defined(__i386__)
    _mm_setcsr((unsigned int)r);
#else
    (void)r;
#endif
}

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

/* DSP LOAD: this call's time against the length of the audio it made, smoothed; the text moves at most twice a second; OVERLOADS:
 * calls that took longer than their audio */
static void dsp_load(inst_t *s, double us, int frames)
{
    double block_us = frames * 1e6 / CTRL_FS;
    if (frames <= 0) return;
    s->load_us += 0.02 * (us / block_us * 2902.0 - s->load_us);     /* (in us of a 128-frame block, 2902 us) */
    if (us > block_us) { s->overloads++; s->rev++; }
    if ((s->load_frames += frames) >= (int)(CTRL_FS / 2)) {
        s->load_frames = 0;
        int shown = (int)lround(s->load_us / 2902.0 * 1000.0);
        if (shown != s->load_shown) { s->load_shown = shown; s->rev++; }
        if (shown > s->peak_shown) s->peak_shown = shown;
    }
}

/* a meter pair and its number after a block: frames into the display parameters (bumps display_rev when one moved) */
static void meter(inst_t *s, ctrl_meter_t *m, ctrl_readout_t *rd, int pl, int pi, const float *l, const float *r, int n)
{
    const int top = CTRL_METER_FRAMES - 1;
    ctrl_meter_push(m, l, r, n);
    ctrl_readout_push(rd, ctrl_readout_lin_db(ctrl_block_peak(l, r, n)), n);
    set_frame(s, pl, (int)lroundf(ctrl_meter_value01(m, 0) * top));
    set_frame(s, pl + 1, (int)lroundf(ctrl_meter_value01(m, 1) * top));
    int fi, fd;
    ctrl_readout_frames(rd->held_db, &fi, &fd);
    set_frame(s, pi, fi);
    set_frame(s, pi + 1, fd);
}

/* the LUF meter after a block: the bars (each channel's momentary, LUF_BAR_FLOOR..0 LUFS over the meter's segments) and its number (short-term) */
#define LUF_BAR_FLOOR (-40.0f)
static void loudness(inst_t *s, const float *l, const float *r, int n)
{
    luf_push(&s->luf, l, r, n);
    const int top = CTRL_METER_FRAMES - 1;
    for (int c = 0; c < 2; c++) {                                  /* the bars: each channel's momentary loudness */
        float f = (s->luf.momentary_ch[c] - LUF_BAR_FLOOR) / -LUF_BAR_FLOOR;
        set_frame(s, c ? P_M_LUF_R : P_M_LUF, f <= 0.0f ? 0 : f >= 1.0f ? top : (int)lroundf(f * top));
    }
    int fi, fd;
    ctrl_readout_frames(s->luf.short_term, &fi, &fd);
    set_frame(s, P_LUF_I, fi);
    set_frame(s, P_LUF_D, fd);
}

static void process(void *inst, const int16_t *in_lr, int16_t *out_lr, int frames)
{
    inst_t *s = inst;
    const double t0 = now_us();
    const int total = frames;
    fpstate_t fp = flush_denormals();
    float l[CTRL_BLOCK], r[CTRL_BLOCK];
    while (frames > 0) {
        int n = frames > CTRL_BLOCK ? CTRL_BLOCK : frames;
        for (int i = 0; i < n; i++) { l[i] = (float)in_lr[2 * i] * (1.0f / 32768.0f); r[i] = (float)in_lr[2 * i + 1] * (1.0f / 32768.0f); }
        float dl[CTRL_BLOCK], dr[CTRL_BLOCK];                           /* DRY/WET's dry side: the input, BRICK_LATENCY ago */
        for (int i = 0; i < n; i++) {
            s->dry_pos = (s->dry_pos + 1) & 255;
            s->dry[0][s->dry_pos] = l[i]; s->dry[1][s->dry_pos] = r[i];
            int dp = (s->dry_pos - BRICK_LATENCY) & 255;
            dl[i] = s->dry[0][dp]; dr[i] = s->dry[1][dp];
        }
        ctrl_gain_process(&s->gin, l, r, n);
        meter(s, &s->min, &s->rd_in, P_M_IN_L, P_IN_DB_I, l, r, n);       /* IN: after INPUT */
        brick_process(&s->dsp, l, r, n);
        if (!(s->wet.v == 1.0 && s->wet.t == 1.0))                     /* DRY/WET (full wet: untouched, bit for bit) */
            for (int i = 0; i < n; i++) { float w = ctrl_smooth_next(&s->wet); l[i] = dl[i] + w * (l[i] - dl[i]); r[i] = dr[i] + w * (r[i] - dr[i]); }
        ctrl_gain_process(&s->gpost, l, r, n);                          /* MIX OUTPUT: the last stage */
        meter(s, &s->mout, &s->rd_out, P_M_OUT_L, P_OUT_DB_I, l, r, n);   /* OUT: the plugin's output */
        loudness(s, l, r, n);                                           /* LUF: the same point */
        brick_live_process(s->live, l, r, n);                           /* the live waveform: the output, as heard */
        for (int i = 0; i < n; i++) { out_lr[2 * i] = to_i16(l[i]); out_lr[2 * i + 1] = to_i16(r[i]); }
        in_lr += 2 * n; out_lr += 2 * n; frames -= n;
    }
    restore_fp(fp);
    dsp_load(s, now_us() - t0, total);
}

/* HAS_SONG_POS: the host block's song position, for the live waveform's beats and bars */
static void song_pos(void *inst, double ppq, double bpm, int playing, int frames)
{
    inst_t *s = inst;
    (void)frames;
    brick_live_song_pos(s->live, ppq, bpm, playing);
}

static const mpc_engine_t ENGINE = { create, destroy, midi, set_param, get_param, render, process, song_pos };
const mpc_engine_t *mpc_engine(void) { return &ENGINE; }
