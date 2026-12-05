/* ctrl_bassmono.h -- bass mono below an adjustable crossover.
 *
 * Each channel is split with a Linkwitz-Riley 4th-order crossover (two cascaded Butterworth sections per branch),
 * the two LOW bands are summed to mono, and the HIGH bands stay stereo:  out = mono(low) + high.
 * LR4 low + high sum to an all-pass, so a mono-compatible signal passes with a flat magnitude at every crossover
 * frequency, and the split is phase-aligned (no notch where the bands meet). */
#pragma once
#include "ctrl_common.h"

typedef struct {
    float fs;
    ctrl_smooth_t freq;               /* smoothed crossover, Hz (smoothed in log domain by the caller's value) */
    ctrl_svf_t lp[2][2], hp[2][2];    /* [channel][cascade stage] */
    ctrl_svf_c_t co;
    double g_cache, k;
    int count;
} ctrl_bassmono_t;

void ctrl_bassmono_init(ctrl_bassmono_t *s, float fs);
void ctrl_bassmono_set_freq(ctrl_bassmono_t *s, float hz);
void ctrl_bassmono_process(ctrl_bassmono_t *s, float *l, float *r, int n);
void ctrl_bassmono_reset(ctrl_bassmono_t *s);
