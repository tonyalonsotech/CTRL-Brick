/* LOCAL ONLY (PluginTemplate/desktop, the desktop builds; 2026-12-01). Any host sample rate for the platform's VST2 wrapper.
 *
 * The engines run at 44100 Hz in 128-frame blocks, as on the MPC. vst2_wrap.c is compiled with -DVSTPluginMain=ctrl_inner_main
 * and this file puts its own AEffect in front of it:
 * - the wrapper is always run in whole 128-frame blocks (aligned: it adds no delay of its own; fed a DAW's other block sizes
 *   it would collect them and play one block late without telling the host);
 * - at any rate but 44100 Hz the audio goes through wrapper/resample.h (the same windowed-sinc converter as the platform's VST3
 *   build) to and from 44100 Hz; at 44100 Hz it is a plain copy.
 *   An effect reports the delay through initialDelay (hosts compensate it); an instrument renders ahead on demand and reports
 *   none. MIDI events reach the wrapper as they come (it applies them at its next block, as at 44100 Hz).
 * Everything else (parameters, names, state chunks, programs) is the wrapper's own: a preset saved on the MPC loads the same.
 * The wrapper's calls to the host are passed on with this AEffect in place of its own, so the host only ever sees this one. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include "resample.h"

typedef struct AEffect AEffect;
typedef intptr_t (*cb_t)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
struct AEffect {
    int32_t magic;
    intptr_t (*dispatcher)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
    void (*process)(AEffect *, float **, float **, int32_t);
    void (*setParameter)(AEffect *, int32_t, float);
    float (*getParameter)(AEffect *, int32_t);
    int32_t numPrograms, numParams, numInputs, numOutputs, flags;
    intptr_t resvd1, resvd2;
    int32_t initialDelay, realQualities, offQualities;
    float ioRatio;
    void *object, *user;
    int32_t uniqueID, version;
    void (*processReplacing)(AEffect *, float **, float **, int32_t);
    void *processDoubleReplacing;
    char future[56];
};
AEffect *ctrl_inner_main(cb_t master);

enum { effClose = 1, effSetSampleRate = 10, effMainsChanged = 12, audioMasterIOChanged = 13 };
#define BLK 128
#define ENG 44100.0

typedef struct {
    AEffect fx;                 /* what the host sees */
    AEffect *in;                /* the wrapper's */
    cb_t master;
    int is_fx;
    double rate;
    rs_t *rsi, *rso;            /* host -> engine (effect input), engine -> host (plain copies at 44100 Hz) */
    float cl[BLK], cr[BLK];     /* engine-rate input being collected (effect) */
    int cpos;
    float *of[2];               /* host-rate output waiting to go out */
    int olen, ocap;
    pthread_mutex_t lock;       /* a rate change against the audio thread */
} sh_t;

static pthread_mutex_t g_create = PTHREAD_MUTEX_INITIALIZER;
static sh_t *g_pending;         /* the instance being created: the wrapper may call the host before it is linked to it */

static intptr_t inner_cb(AEffect *e, int32_t op, int32_t i, intptr_t v, void *p, float o) {
    sh_t *s = e && e->user ? (sh_t *)e->user : g_pending;
    if (!s || !s->master) return 0;
    return s->master(&s->fx, op, i, v, p, o);
}

static void free_audio(sh_t *s) {
    if (s->rsi) { rs_free(s->rsi); free(s->rsi); s->rsi = NULL; }
    if (s->rso) { rs_free(s->rso); free(s->rso); s->rso = NULL; }
    free(s->of[0]); free(s->of[1]); s->of[0] = s->of[1] = NULL;
    s->olen = s->ocap = s->cpos = 0;
}

/* (re)build the converters for s->rate */
static void setup_audio(sh_t *s) {
    free_audio(s);
    s->fx.initialDelay = s->in->initialDelay;
    if (!(s->rate > 0)) s->rate = ENG;
    if (fabs(s->rate - ENG) < 0.5) s->rate = ENG;
    s->rso = malloc(sizeof *s->rso);
    if (!s->rso || !rs_init(s->rso, ENG, s->rate)) { free(s->rso); s->rso = NULL; return; }
    int lat = 0;
    if (s->is_fx) {
        s->rsi = malloc(sizeof *s->rsi);
        if (!s->rsi || !rs_init(s->rsi, s->rate, ENG)) { free_audio(s); return; }
        /* output frame m needs engine output up to m * 44100 / rate + rso.half: the input up to there, plus one whole engine
         * block (collected before it runs), plus rsi.half host frames (converted before it is collected) */
        double r = s->rate / ENG;
        lat = (int)ceil((BLK + s->rso->half) * r + s->rsi->half + 2);
        if (!s->rsi->half && !s->rso->half) lat = BLK;   /* 44100 Hz: exactly one engine block */
    }
    s->ocap = lat + 16384 + BLK * 16;
    s->of[0] = calloc(s->ocap, sizeof(float));
    s->of[1] = calloc(s->ocap, sizeof(float));
    if (!s->of[0] || !s->of[1]) { free_audio(s); return; }
    s->olen = lat;   /* silence first: the delay */
    s->fx.initialDelay = lat;
}

static void run_engine(sh_t *s, float *l, float *r) {   /* one 128-frame engine block, its output on to the host's rate */
    float ol[BLK], orr[BLK], *ins[2] = {l, r}, *outs[2] = {ol, orr};
    s->in->processReplacing(s->in, s->is_fx ? ins : NULL, outs, BLK);
    rs_push(s->rso, ol, orr, BLK);
    int room = s->ocap - s->olen;
    if (room > 0) s->olen += rs_pull(s->rso, s->of[0] + s->olen, s->of[1] + s->olen, room);
}

static void render(sh_t *s, float **in, float **out, int32_t n, int acc) {
    if (n > 4096 && s->rso) {   /* an offline render's big blocks: in pieces, so the converters' buffers never overflow */
        for (int32_t at = 0; at < n; at += 4096) {
            int32_t k = n - at < 4096 ? n - at : 4096;
            float *pi[2] = {in && in[0] ? in[0] + at : NULL, in && in[1] ? in[1] + at : NULL};
            float *po[2] = {out && out[0] ? out[0] + at : NULL, out && out[1] ? out[1] + at : NULL};
            render(s, pi, po, k, acc);
        }
        return;
    }
    pthread_mutex_lock(&s->lock);
    if (!s->rso) {   /* no buffers (out of memory): the wrapper as it is */
        pthread_mutex_unlock(&s->lock);
        if (acc) s->in->process(s->in, in, out, n); else s->in->processReplacing(s->in, in, out, n);
        return;
    }
    if (s->is_fx) {
        const float *il = in && in[0] ? in[0] : NULL, *ir = in && in[1] ? in[1] : NULL;
        int from = 0;
        while (from < n) {
            int k = n - from, room = rs_room(s->rsi);
            if (k > room) k = room;
            rs_push(s->rsi, il ? il + from : NULL, ir ? ir + from : NULL, k);
            from += k;
            for (;;) {
                s->cpos += rs_pull(s->rsi, s->cl + s->cpos, s->cr + s->cpos, BLK - s->cpos);
                if (s->cpos < BLK) break;
                run_engine(s, s->cl, s->cr);
                s->cpos = 0;
            }
        }
    } else {
        while (s->olen < n) {
            int before = s->olen;
            run_engine(s, NULL, NULL);
            if (s->olen == before && s->olen + BLK >= s->ocap) break;   /* cannot happen; never spin */
        }
    }
    int m = n < s->olen ? n : s->olen;   /* m < n only if the delay estimate were short: silence then, never garbage */
    for (int c = 0; c < 2; c++) {
        if (!out || !out[c]) continue;
        if (acc) for (int j = 0; j < m; j++) out[c][j] += s->of[c][j];
        else { memcpy(out[c], s->of[c], sizeof(float) * m); memset(out[c] + m, 0, sizeof(float) * (n - m)); }
    }
    s->olen -= m;
    memmove(s->of[0], s->of[0] + m, sizeof(float) * s->olen);
    memmove(s->of[1], s->of[1] + m, sizeof(float) * s->olen);
    pthread_mutex_unlock(&s->lock);
}

static void proc_rep(AEffect *e, float **in, float **out, int32_t n) { render(e->object, in, out, n, 0); }
static void proc_acc(AEffect *e, float **in, float **out, int32_t n) { render(e->object, in, out, n, 1); }
static void set_p(AEffect *e, int32_t i, float v) { sh_t *s = e->object; s->in->setParameter(s->in, i, v); }
static float get_p(AEffect *e, int32_t i) { sh_t *s = e->object; return s->in->getParameter(s->in, i); }

static intptr_t disp(AEffect *e, int32_t op, int32_t i, intptr_t v, void *p, float o) {
    sh_t *s = e->object;
    if (op == effClose) {
        intptr_t r = s->in->dispatcher(s->in, op, i, v, p, o);   /* the wrapper frees itself */
        pthread_mutex_lock(&s->lock); free_audio(s); pthread_mutex_unlock(&s->lock);
        pthread_mutex_destroy(&s->lock);
        free(s);
        return r;
    }
    intptr_t r = s->in->dispatcher(s->in, op, i, v, p, o);
    if (op == effSetSampleRate || (op == effMainsChanged && v)) {
        int old = s->fx.initialDelay;
        if (op == effSetSampleRate) s->rate = o;
        pthread_mutex_lock(&s->lock); setup_audio(s); pthread_mutex_unlock(&s->lock);
        if (s->fx.initialDelay != old && s->master) s->master(&s->fx, audioMasterIOChanged, 0, 0, 0, 0);
        if (op == effSetSampleRate) r = 1;
    }
    return r;
}

#if defined(_WIN32)
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
EXPORT AEffect *VSTPluginMain(cb_t master) {
    sh_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->master = master;
    s->fx.magic = 0x56737450;   /* 'VstP', before the wrapper may call the host with it */
    s->fx.object = s;
    pthread_mutex_init(&s->lock, NULL);
    pthread_mutex_lock(&g_create);
    g_pending = s;
    s->in = ctrl_inner_main(inner_cb);
    if (s->in) s->in->user = s;
    g_pending = NULL;
    pthread_mutex_unlock(&g_create);
    if (!s->in) { pthread_mutex_destroy(&s->lock); free(s); return NULL; }
    AEffect *a = s->in;
    s->is_fx = a->numInputs >= 2;
    s->fx.dispatcher = disp;
    s->fx.process = proc_acc;
    s->fx.setParameter = set_p;
    s->fx.getParameter = get_p;
    s->fx.processReplacing = proc_rep;
    s->fx.numPrograms = a->numPrograms; s->fx.numParams = a->numParams;
    s->fx.numInputs = a->numInputs; s->fx.numOutputs = a->numOutputs;
    s->fx.flags = a->flags;
    s->fx.initialDelay = a->initialDelay;
    s->fx.ioRatio = a->ioRatio ? a->ioRatio : 1.0f;
    s->fx.uniqueID = a->uniqueID; s->fx.version = a->version;
    s->rate = ENG;
    setup_audio(s);   /* a host that never sets the rate gets 44100 Hz */
    return &s->fx;
}
