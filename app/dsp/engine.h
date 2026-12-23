/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's sound engine: portable C, no hardware, so the PC tests run the same code as the FM-1.
 *
 * The render owns the clock: it counts steps (a sixteenth note each) at the tempo and publishes where it is
 * (eng_clock_q12). The sky (app/sky.c) schedules each landing for a step a step ahead, so a note starts on the exact
 * sample its step begins, whatever the screen's frame rate. Events go from the main loop to the render through a
 * single-producer, single-consumer queue (eng_post); nothing in the render waits or allocates. */
#pragma once
#include <stdint.h>

#define ENG_SR 44100
#define ENG_VOICES 16
#define ENG_MAX_BLOCK 256u
#define ENG_REVERB_LEN 16384u            /* int16, the caller's (in the pool on the FM-1) */
#define ENG_NOW 0xFFFFFFFFu              /* an event's step: at once */

/* voice kinds: the twelve weathers' voices, in PRESET's order, the chimes, the bass sounds (EDIT's BASS), then the
 * lead's own sounds (EDIT's second page: LEAD) */
enum { VX_POWDER, VX_FLURRY, VX_WET, VX_GRAUPEL, VX_SLEET, VX_HAIL, VX_FREEZE, VX_RAIN,
       VX_ICEFOG, VX_BLIZZARD, VX_SQUALL, VX_DUST, VX_CHIME,
       VX_BASS_SUB, VX_BASS_WARM, VX_BASS_PLUCK, VX_BASS_FM, VX_BASS_BOWED, VX_CRUNCH, VX_N };
/* the drone's characters (ENV's DRONE), high to low */
enum { DR_SHIMMER, DR_HALO, DR_HOLLOW, DR_DEEP, DR_ABYSS, NDRONES };
#define VX_BASS0 VX_BASS_SUB
#define NBASS 5
/* whose a note is, for its level (P_LVL_*): an event's c carries it over the kind, ENG_KIND(kind, part) */
enum { PART_SNOW, PART_LEAD, PART_BASS, PART_N };
#define ENG_KIND(kind, part) ((uint8_t)((kind) | (part) << 6))
/* percussion */
enum { PERC_BELLS, PERC_STEP, PERC_CLICK, PERC_N };   /* CLICK: the looper's metronome (b level, c 1: a downbeat) */

enum {
    EV_NOTE,     /* a landing: a note, b velocity 1..127, c ENG_KIND (a kind alone: the snow's), f pan -1..1, at step;
                  * d a chord on it (or 0) */
    EV_KEY_ON,   /* a key: a note, b velocity, c ENG_KIND; held until EV_KEY_OFF */
    EV_KEY_OFF,  /* a note */
    EV_PERC,     /* a PERC_* kind, b velocity, f pan, at step */
    EV_PARAM,    /* a P_*, f value */
    EV_ALL_OFF,  /* every note released (a short fade) and every scheduled event dropped */
    EV_LOOP_ON,  /* the looper's note: as EV_KEY_ON, held until EV_LOOP_OFF, apart from the keys' (the same note too) */
    EV_LOOP_OFF, /* a note */
};
enum {
    P_SPS,       /* samples per step (the tempo) */
    P_SPACE,     /* 0..1: the reverb */
    P_WIND,      /* 0..1: the wind's speed, gusts in it: the bed's level (its square) and brightness follow it */
    P_WHISTLE,   /* 0..1: the whistle at the wind's top speed (it swells with the speed, squared) */
    P_WHISTLE_HZ,
    P_HISS,      /* 0..1: the rain's hiss */
    P_MUFFLE,    /* 0..1: the snow on the ground, a gentle low-pass */
    P_DETUNE,    /* 0..1: how far the wind pushes a note off pitch */
    P_BELLS,     /* 0..1: the sleigh bells' level */
    P_STEPS,     /* 0..1: the footsteps' level */
    P_LVL_SNOW,  /* gains, 1 at first: the landings and chimes, the lead keys, the bass keys (in PART_*'s order) */
    P_LVL_LEAD,
    P_LVL_BASS,
    P_FILTER,    /* -1..1: the instruments' filter (SELECT): below 0 a low-pass closing, above 0 a high-pass, 0 open */
    P_DRONE,     /* a DR_* character (as a float) */
    P_DRONE_LVL, /* 0..1: the drone's level (0: off) */
    P_DRONE_HZ,  /* its base: the chord's root, C2..B2; it glides there */
    /* LFO's pages: the sound's shape, for the notes that start from now on, and an LFO on the notes sounding; both
     * for the parts in P_SH_PARTS (not the chimes, the crunch lead or the drone) */
    P_SH_ATT,    /* seconds: the shortest attack (0: as voiced) */
    P_SH_DEC,    /* x the decay's and the release's times (1: as voiced) */
    P_SH_TONE,   /* x the brightness: the FM index, the filter's cutoff (1: as voiced) */
    P_SH_PARTS,  /* the parts shaped, a bit each (1 << PART_*), as a float: 7 all */
    P_LFO_STEPS, /* steps a cycle (a power of two: 1, a sixteenth, .. 64, four bars), from the bar's start */
    P_LFO_DEPTH, /* 0..1 (0: off) */
    P_LFO_TARGET,/* an LFO_T_* (as a float) */
    P_LFO_WAVE,  /* an LFO_W_* (as a float) */
    P_N
};
enum { LFO_T_PITCH, LFO_T_VOLUME, LFO_T_BRIGHT, LFO_T_PAN, LFO_T_N };   /* +-50 cents, to silence, +-1.5 octaves, a side */
enum { LFO_W_SINE, LFO_W_TRI, LFO_W_SQUARE, LFO_W_RANDOM, LFO_W_N };    /* (SQUARE softened, RANDOM gliding: no clicks) */

typedef struct {
    uint8_t type, a, b, c;
    uint32_t step;
    float f;
    uint8_t d;   /* EV_NOTE, EV_KEY_ON, EV_LOOP_ON: a chord on the note, ENG_CHORD(third, fifth), 0: the note alone;
                  * ENG_CHORD(i, 0): two notes, the note and one i semitones above */
} eng_ev_t;
/* a chord on a note: its other two notes' semitones above it (1..15 each), as the event's d */
#define ENG_CHORD(i1, i2) ((uint8_t)((i1) | (i2) << 4))

/* a note the render started, for MIDI out (the caller sends it and its note-off) */
typedef struct {
    uint8_t note, vel, kind;
} eng_fired_t;

typedef struct {
    uint32_t notes, percs;               /* started since init */
    uint32_t steals;                     /* voices taken while they still sounded */
    uint32_t late;                       /* events that came after their step had begun */
    uint32_t drops;                      /* events the full queue or the full schedule refused */
    uint32_t active;                     /* voices sounding now */
    uint32_t held;                       /* of them, keys held */
    int32_t last_offset;                 /* the last scheduled note's start, in samples after its step began */
} eng_stats_t;

void eng_init(int16_t *reverb_buf);
int eng_post(const eng_ev_t *e);         /* main loop: 0 = the queue is full (dropped) */
uint32_t eng_clock_q12(void);            /* the step now, x 4096 (wraps; compare differences) */
/* audio interrupt: n <= ENG_MAX_BLOCK frames into l and r (about +-1); returns the notes started, up to max */
uint32_t eng_render(float *l, float *r, uint32_t n, eng_fired_t *fired, uint32_t max);
void eng_panic(void);                    /* silence at the next block: every voice and event gone */
void eng_get_stats(eng_stats_t *s);

/* what each part of the render costs, for a check on the device: the caller's clock's ticks a block, smoothed over
 * about 30 blocks. No clock set (the default): nothing is measured */
enum { PR_VOICES, PR_PERC, PR_DRONE, PR_MUFFLE, PR_AIR, PR_REVERB, PR_CLIP, PR_TOTAL, PR_N };
void eng_set_clock(uint32_t (*ticks)(void));
void eng_get_prof(uint32_t prof[PR_N]);
