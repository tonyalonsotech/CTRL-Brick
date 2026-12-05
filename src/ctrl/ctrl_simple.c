#include "ctrl_simple.h"

/* ---- gain ---- */
void ctrl_gain_init(ctrl_gain_t *s, float fs) { ctrl_smooth_init(&s->g, fs, 5.0f, 1.0f); }
void ctrl_gain_set_db(ctrl_gain_t *s, float db) { ctrl_smooth_set(&s->g, ctrl_db_to_lin(db)); }
void ctrl_gain_process(ctrl_gain_t *s, float *l, float *r, int n)
{
    for (int i = 0; i < n; i++) {
        float g = ctrl_smooth_next(&s->g);
        l[i] *= g;
        r[i] *= g;
    }
}
void ctrl_gain_reset(ctrl_gain_t *s) { s->g.v = s->g.t; }

/* ---- phase ---- */
void ctrl_phase_init(ctrl_phase_t *s, float fs) { ctrl_smooth_init(&s->sign, fs, 0.7f, 1.0f); }
void ctrl_phase_set(ctrl_phase_t *s, int inverted) { ctrl_smooth_set(&s->sign, inverted ? -1.0f : 1.0f); }
void ctrl_phase_process(ctrl_phase_t *s, float *l, float *r, int n)
{
    for (int i = 0; i < n; i++) {
        float g = ctrl_smooth_next(&s->sign);
        l[i] *= g;
        r[i] *= g;
    }
}
void ctrl_phase_reset(ctrl_phase_t *s) { s->sign.v = s->sign.t; }

/* ---- width ---- */
void ctrl_width_init(ctrl_width_t *s, float fs) { ctrl_smooth_init(&s->w, fs, 5.0f, 1.0f); }
void ctrl_width_set(ctrl_width_t *s, float w) { ctrl_smooth_set(&s->w, ctrl_clampf(w, 0.0f, 1.0f)); }
void ctrl_width_process(ctrl_width_t *s, float *l, float *r, int n)
{
    for (int i = 0; i < n; i++) {
        float w = ctrl_smooth_next(&s->w);
        float m = 0.5f * (l[i] + r[i]);
        float d = 0.5f * (l[i] - r[i]) * w;
        l[i] = m + d;
        r[i] = m - d;
    }
}
void ctrl_width_reset(ctrl_width_t *s) { s->w.v = s->w.t; }

/* ---- balance ---- */
void ctrl_balance_init(ctrl_balance_t *s, float fs)
{
    ctrl_smooth_init(&s->gl, fs, 5.0f, 1.0f);
    ctrl_smooth_init(&s->gr, fs, 5.0f, 1.0f);
}
void ctrl_balance_set(ctrl_balance_t *s, float bal)
{
    bal = ctrl_clampf(bal, -1.0f, 1.0f);
    ctrl_smooth_set(&s->gl, bal > 0.0f ? 1.0f - bal : 1.0f);
    ctrl_smooth_set(&s->gr, bal < 0.0f ? 1.0f + bal : 1.0f);
}
void ctrl_balance_process(ctrl_balance_t *s, float *l, float *r, int n)
{
    for (int i = 0; i < n; i++) {
        l[i] *= ctrl_smooth_next(&s->gl);
        r[i] *= ctrl_smooth_next(&s->gr);
    }
}
void ctrl_balance_reset(ctrl_balance_t *s) { s->gl.v = s->gl.t; s->gr.v = s->gr.t; }
