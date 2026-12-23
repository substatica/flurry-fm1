/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's sky: the falling weather, the ground and the wind, and the notes they make. Portable C, no hardware: the
 * PC tests run it. app.c draws it (SKY) and feeds its events to the engine (dsp/engine.h). */
#pragma once
#include <stdint.h>
#include "dsp/engine.h"

#define SKY_W 240
#define SKY_H 176                        /* the sky's rows on the screen; the ground lies along the bottom */
#define SKY_GROUND (SKY_H - 6)           /* the bare ground's top: the snow piles up from here */
#define SKY_FLAKES 96
#define SKY_BG 96                        /* far, small, silent flakes, for depth (SKY_FAR_N[] of them shown) */
#define SKY_FX 24
#define DRIFT_MAX 10.0f                  /* px: a covering of snow, not a bank (new snow adds less as it nears this) */
#define DRIFT_SETTLE 6.0f                /* px: snow deeper than this settles back toward it, slowly */

enum { W_POWDER, W_FLURRY, W_WET, W_GRAUPEL, W_SLEET, W_HAIL, W_FREEZE, W_RAIN, W_ICEFOG, W_BLIZZARD, W_SQUALL, W_DUST,
       W_N };
enum { L_FLAKE, L_CLUMP, L_PELLET, L_STREAK, L_BALL };
enum { FX_PUFF, FX_RIPPLE, FX_GLINT, FX_SPLASH };
enum { R_QUARTER, R_EIGHTH, R_GALLOP, R_SHAKE, R_N };
#define NSCALES 12
#define NWIND_STOPS 5
#define NPROGS 9                         /* CHORDS: OFF, RANDOM, then the chord progressions */
#define PROG_RANDOM 1u                   /* no progression: each note alone or a random chord on it, half and half */
#define NCHANGES 4                       /* bars a chord lasts: 1, 2, 4, 8 */

extern const char *const WEATHER_NAME[W_N];
extern const uint8_t SKY_FAR_N[W_N];      /* the far flakes each weather shows: a blizzard's many, silent */
extern const char *const SCALE_NAME[NSCALES];
extern const char *const WIND_STOP_NAME[NWIND_STOPS];
extern const char *const RHYTHM_NAME[R_N];
extern const char *const PROG_NAME[NPROGS];   /* the chords as degrees of the scale, "1-5-6-4" */
extern const char *const CHORD_NAME[7];       /* a chord by its root's degree: I .. VII */
extern const uint8_t CHANGE_BARS[NCHANGES];

typedef struct {
    uint8_t weather, root, scale, rhythm, playing;
    float bpm;                           /* 40..180 */
    float amount, wind;                  /* 0..1 */
    float bells, steps, chimes;          /* 0..1: the percussion (0: off) */
    uint8_t prog, change;                /* the chord progression (0: off, the whole scale) and CHANGE_BARS' index */
    float push;                          /* 0..1: a gust by hand (ALGO), over the wind's own */
    float root_bass;                     /* 0..1: with CHORDS on, each chord's root in the bass as it begins (0: none) */
    uint8_t bass;                        /* the bass sound for it (EDIT's BASS: 0..NBASS-1) */
} sky_cfg_t;

typedef struct {
    uint8_t on, look, size, committed, bounces_left, bouncing, vel, silent;
    float x, vx;                         /* px, px/s of its own */
    float sway_amp, sway_ph, sway_rate;  /* px, turns, turns/s */
    uint32_t t0, t1;                     /* spawned and lands, steps x 4096 */
    uint32_t tc;                         /* committed (its note sent) */
    float cx, lx;                        /* x then, and where it lands */
    float bounce_h, bounce_dx;
    float dx, dy;                        /* drawn here (dx: the streak's slant) */
    float draw_x, draw_y;
} flake_t;

typedef struct {
    float x, y, speed;
} bg_t;

typedef struct {
    uint8_t on, type;
    float x, y, age, life;
} fx_t;

typedef struct {
    flake_t f[SKY_FLAKES];
    bg_t bg[SKY_BG];
    fx_t fx[SKY_FX];
    float drift[SKY_W];                  /* the snow's height, px */
    uint8_t ice[SKY_W];                  /* the glaze, 0..255 */
    float wind_px;                       /* the wind now, px/s (+ blows right) */
    float gust;                          /* 0..1 */
    uint32_t spawned, landed, notes, silent, percs, emit_fails;
    uint32_t chorded, dyads;             /* the landings that played a chord, of them the two-note ones (RANDOM's) */
    uint32_t dr_next, dr_seen, dr_moves; /* no progression: the drone's next change (step), the landings since its
                                          * last, how many times it moved */
    uint8_t dr_pick, dr_pc;              /* a landing's note picked among them (semitones above the key's root); the
                                          * drone's now */
    uint32_t last_step;
    uint32_t prog_t0;                    /* the bar the progression began on (PLAY), in steps */
    int8_t chord;                        /* the chord now: its root's degree 0..6 in the progression, -1: none */
    uint8_t started;
} sky_t;
extern sky_t SKY;

typedef int (*sky_emit_fn)(const eng_ev_t *e);
void sky_init(uint32_t seed);
/* one frame: now from eng_clock_q12, dt seconds since the last; events go out through emit */
void sky_step(uint32_t now_q12, float dt, const sky_cfg_t *cfg, sky_emit_fn emit);
void sky_clear(void);                    /* the falling weather gone (the ground stays) */
int sky_note_at(const sky_cfg_t *cfg, float x);   /* the note a landing at x plays now, -1 off the screen */
int sky_chord_at(const sky_cfg_t *cfg, uint32_t step);   /* the chord's root degree (0..6) at a step, -1: none */
int sky_chord_has(const sky_cfg_t *cfg, uint32_t step, int note);
uint8_t sky_triad(const sky_cfg_t *cfg, int note);   /* the key's own triad on a note (ENG_CHORD), for the keys */
uint8_t sky_chord_random(const sky_cfg_t *cfg, int note);
int sky_scale_snap(uint32_t scale, uint32_t root, int note);   /* the scale's note nearest (a tie: the lower) */
int sky_scale_step(uint32_t scale, uint32_t root, int w);      /* the scale's w-th note up from the root at C3..B3 */   /* CHORDS RANDOM: 0 (the note alone) or a chord on it */
int sky_drone_pc(const sky_cfg_t *cfg);   /* the drone's note now, semitones above the key's root: the chord's root,
                                           * or with no progression a snow note, every 4 or 8 bars */
int sky_chord_pc(const sky_cfg_t *cfg, int chord);   /* the chord's root, semitones above the key's (0: no chord) */   /* 1: note is in that step's chord (or no chord) */
float sky_sps(float bpm);                /* samples per step */
float sky_muffle(void);                  /* 0..1, from the drifts */
float sky_wind_mean(float wind);         /* px/s at a WIND setting, before the gusts */
