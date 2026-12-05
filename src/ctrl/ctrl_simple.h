/* ctrl_simple.h -- the four small stages: input/output gain, phase invert, stereo width, balance.
 * Each is an independent struct with init / set / process / reset; each smooths its own control so a moving knob
 * never steps (rule 4). `ctrl_gain_t` serves both the input gain (-inf..+24 dB) and the output level (-inf..+12 dB):
 * the range lives in the parameter taper (ctrl_taper.h), not here. */
#pragma once
#include "ctrl_common.h"

typedef struct { ctrl_smooth_t g; } ctrl_gain_t;
void ctrl_gain_init(ctrl_gain_t *s, float fs);
void ctrl_gain_set_db(ctrl_gain_t *s, float db);            /* db <= -96 means -infinity */
void ctrl_gain_process(ctrl_gain_t *s, float *l, float *r, int n);
void ctrl_gain_reset(ctrl_gain_t *s);

/* Phase invert: ONE switch, both channels together. The sign is smoothed (about 2 ms) so flipping it mid-note does
 * not click; it passes through zero rather than jumping. */
typedef struct { ctrl_smooth_t sign; } ctrl_phase_t;
void ctrl_phase_init(ctrl_phase_t *s, float fs);
void ctrl_phase_set(ctrl_phase_t *s, int inverted);
void ctrl_phase_process(ctrl_phase_t *s, float *l, float *r, int n);
void ctrl_phase_reset(ctrl_phase_t *s);

/* Stereo width by mid/side: M = (L+R)/2, S = (L-R)/2, L = M + w*S, R = M - w*S. w = 1 is the untouched signal, w = 0
 * is mono (L = R = M). Mid is never scaled, so a centred (mono-compatible) signal keeps its level at every width;
 * only uncorrelated content loses level as it narrows, which is the audible meaning of "narrower". */
typedef struct { ctrl_smooth_t w; } ctrl_width_t;
void ctrl_width_init(ctrl_width_t *s, float fs);
void ctrl_width_set(ctrl_width_t *s, float width01);        /* 0 = mono .. 1 = normal */
void ctrl_width_process(ctrl_width_t *s, float *l, float *r, int n);
void ctrl_width_reset(ctrl_width_t *s);

/* Balance: -1 = full left .. 0 = centre .. +1 = full right. The opposite channel is attenuated linearly toward
 * silence; the near channel is never boosted, so centre is exactly unity (no level change in the neutral position). */
typedef struct { ctrl_smooth_t gl, gr; } ctrl_balance_t;
void ctrl_balance_init(ctrl_balance_t *s, float fs);
void ctrl_balance_set(ctrl_balance_t *s, float bal);
void ctrl_balance_process(ctrl_balance_t *s, float *l, float *r, int n);
void ctrl_balance_reset(ctrl_balance_t *s);
