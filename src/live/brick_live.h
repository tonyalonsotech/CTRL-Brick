/* brick_live.h -- CTRL Brick's live waveform (1.2.1, the user's spec 2026-12-09), for the C engine (src/engine/plugin.c).
 *
 * CTRL Wave's stereo waveform at 16 beats, painted by the plugin straight onto the MPC screen (src/live/overlay.cpp) between the
 * BRICK page's rainbow and everything in front of it (tools/gen_live.py's cut-out), with the BRICK knob's body drawn on it
 * turning smoothly. The audio thread only feeds it; the overlay's own threads draw and copy. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

typedef struct brick_live_t brick_live_t;

brick_live_t *brick_live_create(void);          /* NULL when out of memory */
void brick_live_destroy(brick_live_t *b);
int brick_live_instance(const brick_live_t *b);  /* 0..63: the page markers' frame (tag = instance / 63); -1 = none */
/* the picture's settings: the rainbow layers' frames (COLOR), and the BRICK knob 0..1 (its body's angle) */
void brick_live_view(brick_live_t *b, int bg_a_frame, int bg_b_frame, double knob01);
/* the display parameters' current frames (the engine's table, indexed by parameter): the overlay cuts the character, the wall
 * and the knob values out of the waveform by the frame each shows (1.2.2), not by every frame it could show */
void brick_live_frames(brick_live_t *b, const int *frames, int count);
void brick_live_song_pos(brick_live_t *b, double ppq, double bpm, int playing);   /* once per host block, before process */
void brick_live_process(brick_live_t *b, const float *l, const float *r, int frames);

#ifdef __cplusplus
}
#endif
