/* LOCAL ONLY (PluginTemplate/desktop): a pass-through engine for rate_test (the rate layer's exact check): out = in. */
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static void *create(const char *d) { (void)d; return calloc(1, 16); }
static void destroy(void *i) { free(i); }
static void midi(void *i, const uint8_t *m, int n) { (void)i; (void)m; (void)n; }
static void set_param(void *i, const char *k, const char *v) { (void)i; (void)k; (void)v; }
static int get_param(void *i, const char *k, char *b, int n) { (void)i; (void)k; (void)b; (void)n; return 0; }
static void render(void *i, int16_t *out, int frames) { (void)i; memset(out, 0, sizeof(int16_t) * 2 * frames); }
static void process(void *i, const int16_t *in, int16_t *out, int frames) { (void)i; memcpy(out, in, sizeof(int16_t) * 2 * frames); }
static const mpc_engine_t E = {create, destroy, midi, set_param, get_param, render, process};
const mpc_engine_t *mpc_engine(void) { return &E; }
