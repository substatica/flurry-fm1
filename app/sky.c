/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's sky (sky.h). Flakes spawn on the tempo's grid and fall for a whole number of grid steps, so they land on
 * the beat; the wind moves them sideways, which changes the note (x picks the scale degree, low on the left) but never
 * the timing. A step before a flake lands, its landing place is predicted and its note sent, for that step, so the
 * engine starts it on the step's first sample. WIND rests on named stops with breakpoints between them, and its gusts
 * drift to a new random target every few seconds (after OFFWORLD's, docs/SOURCES.md #4). */
#include "sky.h"
#include "fastmath.h"

sky_t SKY;

const char *const WEATHER_NAME[W_N] = {"POWDER", "FLURRY", "WET SNOW", "GRAUPEL", "SLEET", "HAIL", "FREEZING RAIN",
                                       "RAIN", "ICE FOG", "BLIZZARD", "SNOW SQUALL", "DIAMOND DUST"};
const char *const SCALE_NAME[NSCALES] = {"MAJOR PENTA", "MINOR PENTA", "MAJOR", "DORIAN", "LYDIAN", "MINOR",
                                         "JINGLE BELLS", "SILENT NIGHT", "O CHRISTMAS TREE", "HURON CAROL",
                                         "CAROL OF THE BELLS", "UP ON THE HOUSETOP"};
const char *const WIND_STOP_NAME[NWIND_STOPS] = {"CALM", "BREEZE", "GUSTY", "GALE", "BLIZZARD"};
const char *const RHYTHM_NAME[R_N] = {"QUARTERS", "EIGHTHS", "GALLOP", "SHAKE"};
const char *const PROG_NAME[NPROGS] = {"OFF", "RANDOM", "1-4", "1-5-6-4", "1-6-4-5", "1-4-6-5", "6-4-1-5", "1-6-2-5",
                                       "1-3-4-5"};
const char *const CHORD_NAME[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
const uint8_t CHANGE_BARS[NCHANGES] = {1, 2, 4, 8};

/* the progressions: each chord its root's degree (0 = 1, the tonic) in the scale's parent, the seven-note scale it
 * comes from (PARENT): its triad there, root, third and fifth. So in a major pentatonic IV is F A C, with the F the
 * pentatonic leaves out: the chords change the notes. (At first the chords were the scale's own degrees stacked in
 * thirds, which in a pentatonic gave I as C E A and IV as E A D, nearly the same notes: the owner heard little
 * difference.) In a minor parent, 3, 6 and 7 are its flat ones */
#define DRONE_BARS() (16u * ((dr_rnd() & 1u) ? 8u : 4u))   /* steps: with no progression, the drone's 4 or 8 bars */
static const uint8_t PROG_LEN[NPROGS] = {0, 0, 2, 4, 4, 4, 4, 4, 4};   /* (OFF and RANDOM: no progression) */
static const uint8_t PROG[NPROGS][4] = {{0}, {0}, {0, 3}, {0, 4, 5, 3}, {0, 5, 3, 4}, {0, 3, 5, 4}, {5, 3, 0, 4},
                                        {0, 5, 1, 4}, {0, 2, 3, 4}};

/* the scales: semitones above the root. The carols' are the notes their melodies use (docs/DESIGN.md, Scales) */
static const uint8_t SCALE_LEN[NSCALES] = {5, 5, 7, 7, 7, 7, 5, 6, 6, 6, 5, 6};
static const uint8_t SCALE[NSCALES][7] = {
    {0, 2, 4, 7, 9},           /* MAJOR PENTA */
    {0, 3, 5, 7, 10},          /* MINOR PENTA */
    {0, 2, 4, 5, 7, 9, 11},    /* MAJOR */
    {0, 2, 3, 5, 7, 9, 10},    /* DORIAN */
    {0, 2, 4, 6, 7, 9, 11},    /* LYDIAN */
    {0, 2, 3, 5, 7, 8, 10},    /* MINOR */
    {0, 2, 4, 5, 7},           /* JINGLE BELLS: the chorus, do re mi fa sol */
    {0, 2, 4, 7, 9, 11},       /* SILENT NIGHT: all but its last line, no fa */
    {0, 2, 4, 5, 7, 11},       /* O CHRISTMAS TREE: its opening phrase, no la */
    {0, 2, 3, 5, 7, 10},       /* HURON CAROL: minor, no sixth (between Dorian and Aeolian) */
    {0, 2, 3, 5, 7},           /* CAROL OF THE BELLS: its ostinato (b3 2 b3 1) and the echo a fifth up (5 4 5 b3) */
    {0, 2, 4, 5, 7, 9},        /* UP ON THE HOUSETOP: major, no ti */
};
/* each scale's parent for the chords: MAJOR (2), DORIAN (3), LYDIAN (4) or MINOR (5) */
static const uint8_t PARENT[NSCALES] = {2, 5, 2, 3, 4, 5, 2, 2, 2, 5, 5, 2};

typedef struct {
    uint8_t grid, fall_min, fall_max;    /* steps between landings; the fall, in grids */
    float density;                       /* flakes a grid at full AMOUNT */
    float wind_sens, sway;               /* how far the wind moves it; its own wobble, px */
    uint8_t size_min, size_max, look, bounces, ice, splash;
    float acc, melt, hiss;               /* px of snow a landing adds where it lands; px it melts; the hiss */
    uint8_t base;                        /* the scale's lowest note (MIDI, before the root) */
} weather_t;

/* the far, silent flakes: how many each weather shows, how fast they fall and how far the wind carries them (so a
 * BLIZZARD is thick without playing more notes) */
const uint8_t SKY_FAR_N[W_N] = {24, 24, 24, 24, 24, 24, 24, 24, 40, 96, 72, 48};
static const float FAR_SPEED[W_N] = {1, 1, 1, 1, 1.5f, 1.5f, 2, 2.5f, 0.4f, 5, 3, 0.35f};
static const float FAR_WIND[W_N] = {1, 1, 1, 1, 1, 1, 1, 1, 0.6f, 3, 2, 0.5f};
/* the dense skies (the owner's idea): many landings, most of them soft (the engine also caps the landings sounding) */
static const uint8_t SKY_SOFT[W_N] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0};
#define L_MIXED 0xFFu
static const weather_t WX[W_N] = {
    /* grid fall    dens   wind  sway  size look      b  ice spl  acc    melt   hiss  base */
    {2, 8, 12, 4.00f, 1.30f, 5.0f, 1, 1, L_FLAKE,  0, 0, 0, 0.50f, 0.0f,  0.0f,  72},   /* POWDER */
    {2, 6, 10, 1.20f, 1.00f, 4.0f, 3, 4, L_FLAKE,  0, 0, 0, 1.00f, 0.0f,  0.0f,  60},   /* FLURRY */
    {4, 3, 5,  0.90f, 0.45f, 1.5f, 3, 4, L_CLUMP,  0, 0, 0, 1.60f, 0.0f,  0.0f,  48},   /* WET SNOW */
    {2, 3, 5,  0.80f, 0.60f, 0.6f, 1, 2, L_PELLET, 3, 0, 0, 0.40f, 0.0f,  0.0f,  72},   /* GRAUPEL */
    {1, 6, 9,  0.60f, 0.80f, 0.5f, 1, 2, L_MIXED,  0, 0, 0, 0.15f, 0.02f, 0.20f, 60},   /* SLEET */
    {2, 2, 4,  0.50f, 0.30f, 0.3f, 2, 3, L_BALL,   2, 0, 0, 0.30f, 0.0f,  0.0f,  60},   /* HAIL */
    {2, 5, 8,  0.45f, 0.50f, 0.3f, 1, 1, L_STREAK, 0, 1, 0, 0.0f,  0.01f, 0.5f,  60},   /* FREEZING RAIN: stabs */
    {1, 4, 6,  0.80f, 0.55f, 0.2f, 1, 1, L_STREAK, 0, 0, 1, 0.0f,  0.12f, 1.0f,  60},   /* RAIN */
    {4, 4, 6,  0.55f, 0.50f, 3.0f, 1, 1, L_PELLET, 0, 0, 0, 0.30f, 0.0f,  0.0f,  48},   /* ICE FOG: strings */
    {2, 2, 3,  3.00f, 2.20f, 1.0f, 1, 3, L_FLAKE,  0, 0, 0, 0.60f, 0.0f,  0.0f,  60},   /* BLIZZARD: a violin */
    {2, 3, 5,  2.20f, 1.20f, 2.0f, 2, 4, L_FLAKE,  0, 0, 0, 0.70f, 0.0f,  0.0f,  48},   /* SNOW SQUALL: pizzicato */
    {1, 6, 9,  0.45f, 0.40f, 2.5f, 1, 1, L_FLAKE,  0, 0, 0, 0.10f, 0.0f,  0.0f,  60},   /* DIAMOND DUST: a synth */
};

/* WIND's stops and the breakpoints between them */
static const float WIND_MEAN[NWIND_STOPS] = {0.0f, 10.0f, 22.0f, 40.0f, 70.0f};     /* px/s */
static const float WIND_DEPTH[NWIND_STOPS] = {0.05f, 0.25f, 0.6f, 0.75f, 1.0f};     /* the gusts' share */
static const float WIND_PERIOD[NWIND_STOPS] = {9.0f, 7.0f, 5.0f, 3.5f, 2.6f};      /* s between gusts, on average */
/* the wind's speed for the sound, 0..1 (after Farnell, Designing Sound, Practical 18: a lull's base level, gusts
 * on it, and a flutter that only blows inside a gust): the base between gusts, and how far a full gust lifts it */
static const float WIND_BASE[NWIND_STOPS] = {0.02f, 0.08f, 0.15f, 0.25f, 0.35f};
static const float WIND_LIFT[NWIND_STOPS] = {0.12f, 0.32f, 0.50f, 0.62f, 0.65f};
static const float WIND_WHISTLE[NWIND_STOPS] = {0.1f, 0.35f, 0.55f, 0.75f, 0.9f};   /* a hollow whistle from BREEZE up */
static const float WIND_DETUNE[NWIND_STOPS] = {0.0f, 0.1f, 0.3f, 0.55f, 0.85f};

static uint32_t rng = 1;
#define NGUSTS 3
static struct {
    float t, rise, fall, peak;           /* s since it began, its rise and fall (s), its height 0..1 */
} gusts[NGUSTS];
static float gust_wait, whistle_hz = 523.0f, wind_speed, push;
static float flut_a, flut_b;             /* the flutter: noise smoothed twice, ~3 Hz */
static float lull, lull_target, lull_timer;   /* the base drifts too, slowly */
static float swell, swell_target, swell_timer;   /* the hiss's own slow rise and fall */
static float sent[P_N];
static uint32_t frames;
static uint8_t last_weather = 0xFF, last_playing;

static inline uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}
static inline float rnd01(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }
static uint32_t dr_rng = 0x2545F491u;    /* the drone's own (its picks leave the sky's sequence as it was) */
static inline uint32_t dr_rnd(void)
{
    dr_rng ^= dr_rng << 13;
    dr_rng ^= dr_rng >> 17;
    dr_rng ^= dr_rng << 5;
    return dr_rng;
}

static float table(const float *t, float v)    /* a breakpoint table at v 0..1 */
{
    float p = fm_clampf(v, 0.0f, 1.0f) * (float)(NWIND_STOPS - 1);
    int32_t i = (int32_t)p;
    if (i >= NWIND_STOPS - 1)
        return t[NWIND_STOPS - 1];
    return t[i] + (t[i + 1] - t[i]) * (p - (float)i);
}

float sky_wind_mean(float wind) { return table(WIND_MEAN, wind); }
float sky_sps(float bpm) { return (float)ENG_SR * 60.0f / (fm_clampf(bpm, 20.0f, 300.0f) * 4.0f); }

int sky_chord_at(const sky_cfg_t *c, uint32_t step)
{
    uint32_t p = c->prog % NPROGS, bars = CHANGE_BARS[c->change % NCHANGES];
    if (!PROG_LEN[p])
        return -1;
    return PROG[p][(step - SKY.prog_t0) / (16u * bars) % PROG_LEN[p]];
}

/* the chord's notes as pitch classes above the key's root, a bit each: its triad in the scale's parent */
static uint32_t chord_mask(uint32_t s, int chord)
{
    const uint8_t *p = SCALE[PARENT[s % NSCALES]];
    uint32_t d = (uint32_t)chord % 7u;
    return 1u << p[d] | 1u << p[(d + 2u) % 7u] | 1u << p[(d + 4u) % 7u];
}

/* the notes, semitones above the lowest (0 .. span), that may sound now: the scale's, or with a chord the chord's;
 * rising. Returns how many */
static uint32_t notes_now(uint32_t s, int chord, uint32_t span, uint8_t *pick, uint32_t max)
{
    uint32_t i, m = 0, len = SCALE_LEN[s];
    if (chord < 0) {
        for (i = 0; i < 4u * len && m < max; i++) {
            uint32_t n = SCALE[s][i % len] + 12u * (i / len);
            if (n > span)
                break;
            pick[m++] = (uint8_t)n;
        }
    } else {
        uint32_t mask = chord_mask(s, chord);
        for (i = 0; i <= span && m < max; i++)
            if (mask >> (i % 12u) & 1u)
                pick[m++] = (uint8_t)i;
    }
    return m;
}

/* the note a landing at x plays with this chord: x picks among the notes that may sound over two octaves, low on the
 * left, so the notes still rise from left to right */
static int note_at(const sky_cfg_t *c, float x, int chord)
{
    uint32_t s = c->scale < NSCALES ? c->scale : 0u, m, k;
    uint8_t pick[16];
    if (x < 0.0f || x >= (float)SKY_W)
        return -1;
    m = notes_now(s, chord, 24u, pick, 16u);
    k = (uint32_t)(x * (float)m / (float)SKY_W);
    if (k >= m)
        k = m - 1u;
    return (int)(WX[c->weather % W_N].base + c->root % 12u + pick[k]);
}

int sky_note_at(const sky_cfg_t *c, float x) { return note_at(c, x, SKY.chord); }

/* a chord on a note: the next two notes above it that are in the chord's mask (pitch classes above the key's root) */
static uint8_t voicing(uint32_t mask, uint32_t pc)
{
    uint32_t k, i1 = 0;
    for (k = 1; k < 12u; k++)
        if (mask >> ((pc + k) % 12u) & 1u) {
            if (!i1)
                i1 = k;
            else
                return ENG_CHORD(i1, k);
        }
    return 0;
}

uint8_t sky_triad(const sky_cfg_t *c, int note)
{
    uint32_t s = c->scale < NSCALES ? c->scale : 0u, pc = (uint32_t)(note - (int)(c->root % 12u) + 120) % 12u, d;
    const uint8_t *p = SCALE[PARENT[s]];
    for (d = 0; d < 7u; d++)                 /* the note in the parent scale: its own triad there */
        if (p[d] == pc)
            return voicing(chord_mask(s, (int)d), pc);
    return ENG_CHORD(4, 7);                  /* (a note outside it: a major triad) */
}

/* CHORDS RANDOM (the owner's ask: the snow and the keys "integrate chords and single notes"; half and half): a coin
 * toss, the note alone or a chord on it; the chord one of the parent scale's triads that hold the note (it the root,
 * the third or the fifth: an inversion from the note up), picked at random, and two in five of them two notes, the
 * note and one of the other two. There is no progression, so the notes are the whole scale's */
uint8_t sky_chord_random(const sky_cfg_t *c, int note)
{
    uint32_t s = c->scale < NSCALES ? c->scale : 0u, pc = (uint32_t)(note - (int)(c->root % 12u) + 120) % 12u;
    uint32_t r = rnd(), d, n = 0;
    uint8_t deg[7], v;
    if (r & 1u)
        return 0;
    for (d = 0; d < 7u; d++)
        if (chord_mask(s, (int)d) >> pc & 1u)
            deg[n++] = (uint8_t)d;
    v = n ? voicing(chord_mask(s, deg[(r >> 1) % n]), pc) : ENG_CHORD(4, 7);   /* (a note outside: a major triad) */
    if (v && (r >> 8) % 5u < 2u)
        v = (uint8_t)((r >> 16 & 1u) ? v & 15u : v >> 4);
    return v;
}

/* SCALE LOCK (EDIT's second page): the keys on the scale. FULL: each key the scale's note nearest its own */
int sky_scale_snap(uint32_t scale, uint32_t root, int note)
{
    uint32_t s = scale < NSCALES ? scale : 0u, pc = (uint32_t)(note - (int)(root % 12u) + 120) % 12u, i;
    int best = 99;
    for (i = 0; i < SCALE_LEN[s]; i++) {
        int k;
        for (k = -12; k <= 12; k += 12) {    /* (that degree an octave either way: the nearest) */
            int d = (int)SCALE[s][i] + k - (int)pc, ad = d < 0 ? -d : d, ab = best < 0 ? -best : best;
            if (ad < ab || (ad == ab && d < best))
                best = d;
        }
    }
    return note + best;
}

/* WHITE: the white keys walk the scale, the first the root (C3..B3), each the next note up */
int sky_scale_step(uint32_t scale, uint32_t root, int w)
{
    uint32_t s = scale < NSCALES ? scale : 0u, len = SCALE_LEN[s];
    return 48 + (int)(root % 12u) + (int)SCALE[s][(uint32_t)w % len] + 12 * (int)((uint32_t)w / len);
}

int sky_drone_pc(const sky_cfg_t *c)
{
    return SKY.chord >= 0 ? sky_chord_pc(c, SKY.chord) : (int)SKY.dr_pc;
}

int sky_chord_pc(const sky_cfg_t *c, int chord)
{
    uint32_t s = c->scale < NSCALES ? c->scale : 0u;
    return chord < 0 ? 0 : (int)SCALE[PARENT[s]][(uint32_t)chord % 7u];
}

int sky_chord_has(const sky_cfg_t *c, uint32_t step, int note)
{
    uint32_t s = c->scale < NSCALES ? c->scale : 0u, i, pc = (uint32_t)(note - (int)(c->root % 12u) + 120) % 12u;
    int chord = sky_chord_at(c, step);
    if (chord >= 0)
        return (int)(chord_mask(s, chord) >> pc & 1u);
    for (i = 0; i < SCALE_LEN[s]; i++)
        if (SCALE[s][i] == pc)
            return 1;
    return 0;
}

float sky_muffle(void)
{
    uint32_t i;
    float sum = 0.0f;
    for (i = 0; i < SKY_W; i++)
        sum += SKY.drift[i];
    return fm_clampf(sum / (float)SKY_W / DRIFT_MAX, 0.0f, 1.0f);
}

static void fx_add(uint32_t type, float x, float y, float life)
{
    uint32_t i, best = 0;
    float oldest = -1.0f;
    for (i = 0; i < SKY_FX; i++) {
        if (!SKY.fx[i].on) {
            best = i;
            break;
        }
        if (SKY.fx[i].age > oldest) {
            oldest = SKY.fx[i].age;
            best = i;
        }
    }
    SKY.fx[best].on = 1;
    SKY.fx[best].type = (uint8_t)type;
    SKY.fx[best].x = x;
    SKY.fx[best].y = y;
    SKY.fx[best].age = 0.0f;
    SKY.fx[best].life = life;
}

void sky_clear(void)
{
    uint32_t i;
    for (i = 0; i < SKY_FLAKES; i++)
        SKY.f[i].on = 0;
}

void sky_init(uint32_t seed)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)&SKY;
    for (i = 0; i < sizeof SKY; i++)
        p[i] = 0;
    rng = seed ? seed : 1u;
    for (i = 0; i < SKY_BG; i++) {
        SKY.bg[i].x = rnd01() * (float)SKY_W;
        SKY.bg[i].y = rnd01() * (float)SKY_H;
        SKY.bg[i].speed = 4.0f + rnd01() * 6.0f;
    }
    for (i = 0; i < P_N; i++)
        sent[i] = -1.0f;
    for (i = 0; i < NGUSTS; i++)
        gusts[i].peak = 0.0f;
    gust_wait = 1.0f;
    wind_speed = flut_a = flut_b = 0.0f;
    lull = lull_target = 1.0f;
    lull_timer = 0.0f;
    swell = swell_target = 0.5f;
    swell_timer = 0.0f;
    last_weather = 0xFF;
    last_playing = 0;
    frames = 0;
    SKY.chord = -1;
}

static float ground_y(float x)
{
    int32_t i = (int32_t)x;
    if (i < 0)
        i = 0;
    if (i >= SKY_W)
        i = SKY_W - 1;
    return (float)SKY_GROUND - SKY.drift[i];
}

static float drift_v(const flake_t *f, const weather_t *w)   /* its sideways speed, px/s */
{
    return SKY.wind_px * w->wind_sens * (0.8f + 0.1f * (float)f->size) + f->vx;
}

static void spawn(uint32_t step, const sky_cfg_t *c, float sps)
{
    const weather_t *w = &WX[c->weather % W_N];
    float lambda = w->density * fm_clampf(c->amount, 0.0f, 1.0f), shift;
    uint32_t n = (uint32_t)lambda, i, k;
    if (rnd01() < lambda - (float)n)
        n++;
    for (k = 0; k < n; k++) {
        flake_t *f = 0;
        uint32_t fall;
        for (i = 0; i < SKY_FLAKES; i++)
            if (!SKY.f[i].on) {
                f = &SKY.f[i];
                break;
            }
        if (!f)
            return;
        fall = (uint32_t)w->grid * (w->fall_min + rnd() % (uint32_t)(w->fall_max - w->fall_min + 1u));
        f->size = (uint8_t)(w->size_min + rnd() % (uint32_t)(w->size_max - w->size_min + 1u));
        f->look = w->look == L_MIXED ? (rnd() & 1u ? L_STREAK : L_PELLET) : w->look;
        f->vx = (rnd01() - 0.5f) * 3.0f;
        f->sway_amp = w->sway * (0.5f + 0.5f * rnd01());
        f->sway_ph = rnd01();
        f->sway_rate = 0.15f + rnd01() * 0.3f;
        f->t0 = step << 12;
        f->t1 = (step + fall) << 12;
        /* upwind of where it lands: the landings cover the screen whatever the wind */
        shift = drift_v(f, w) * (float)fall * sps / (float)ENG_SR;
        f->x = -10.0f - shift + rnd01() * ((float)SKY_W + 20.0f);
        if (SKY_SOFT[c->weather % W_N])      /* a dense sky: most landings soft, one in six an accent */
            f->vel = (uint8_t)(rnd() % 6u ? 22u + rnd() % 22u : 84u + rnd() % 30u);
        else
            f->vel = (uint8_t)fm_minf(127.0f, (float)(64u + 14u * f->size + rnd() % 24u));
        f->committed = f->bouncing = f->silent = 0;
        f->bounces_left = w->bounces;
        f->bounce_h = f->look == L_BALL ? 22.0f : 10.0f;
        f->on = 1;
        SKY.spawned++;
    }
}

static void commit(flake_t *f, uint32_t now, const sky_cfg_t *c, float sps, sky_emit_fn emit)
{
    const weather_t *w = &WX[c->weather % W_N];
    float rem = (float)(int32_t)(f->t1 - now) * (1.0f / 4096.0f) * sps / (float)ENG_SR, pan;
    int note;
    eng_ev_t e = {0};
    f->cx = f->draw_x;
    f->tc = now;
    f->lx = f->bouncing ? f->x + f->bounce_dx
                        : f->x + drift_v(f, w) * rem + f->sway_amp * fm_sin_turns(f->sway_ph + f->sway_rate * rem);
    f->committed = 1;
    note = note_at(c, f->lx, sky_chord_at(c, f->t1 >> 12));   /* (the chord when it lands) */
    f->silent = note < 0;
    if (note < 0) {
        SKY.silent++;
        return;
    }
    /* across the stereo field by where it lands, the wind pushing it further out (after handy-1's plunk) */
    pan = (f->lx / (float)SKY_W * 2.0f - 1.0f) * 0.75f + fm_clampf(SKY.wind_px / 140.0f, -0.25f, 0.25f);
    e.type = EV_NOTE;
    e.a = (uint8_t)note;
    e.b = f->vel ? f->vel : 1u;
    e.c = c->weather % W_N;
    e.step = f->t1 >> 12;
    e.f = pan;
    {   /* with a progression, the chord playing now, from this note up; with RANDOM, the note alone or a random
         * chord on it (a bounce: the note) */
        int chord = sky_chord_at(c, e.step);
        uint32_t s = c->scale < NSCALES ? c->scale : 0u;
        if (!f->bouncing) {
            if (chord >= 0)
                e.d = voicing(chord_mask(s, chord), (uint32_t)(note - (int)(c->root % 12u) + 120) % 12u);
            else if (c->prog % NPROGS == PROG_RANDOM)
                e.d = sky_chord_random(c, note);
            SKY.chorded += e.d != 0u;
            SKY.dyads += e.d && !(e.d >> 4);
        }
    }
    if (!f->bouncing) {                      /* (one landing picked, each as likely, for the drone's next note) */
        SKY.dr_seen++;
        if (dr_rnd() % SKY.dr_seen == 0u)
            SKY.dr_pick = (uint8_t)((uint32_t)(note - (int)(c->root % 12u) + 120) % 12u);
    }
    if (emit(&e))
        SKY.notes++;
    else
        SKY.emit_fails++;
}

static void land(flake_t *f, const sky_cfg_t *c)
{
    const weather_t *w = &WX[c->weather % W_N];
    int32_t x = (int32_t)f->lx, i;
    float gy = ground_y(f->lx);
    SKY.landed++;
    if (!f->bouncing) {                      /* the first touch shapes the ground */
        static const float SPREAD[11] = {0.15f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f, 0.9f, 0.7f, 0.5f, 0.3f, 0.15f};
        for (i = -5; i <= 5; i++) {
            int32_t k = x + i;
            if (k < 0 || k >= SKY_W)
                continue;
            if (w->acc > 0.0f)
                SKY.drift[k] = fm_minf(DRIFT_MAX, SKY.drift[k] + w->acc * SPREAD[i + 5] *
                                                      (1.0f - SKY.drift[k] / DRIFT_MAX));
            if (w->melt > 0.0f) {
                SKY.drift[k] = fm_maxf(0.0f, SKY.drift[k] - w->melt * 4.0f * SPREAD[i + 5]);
                if (!w->ice && SKY.ice[k])   /* rain melts the glaze too */
                    SKY.ice[k] = (uint8_t)(SKY.ice[k] > 6u ? SKY.ice[k] - 6u : 0u);
            }
            if (w->ice)
                SKY.ice[k] = (uint8_t)(SKY.ice[k] > 215u ? 255u : SKY.ice[k] + 40u);
        }
        if (w->splash)
            fx_add(FX_RIPPLE, f->lx, gy, 0.45f);
        else if (w->ice)
            fx_add(FX_GLINT, f->lx, gy, 0.6f);
        else if (f->look != L_STREAK)
            fx_add(FX_PUFF, f->lx, gy, 0.35f);
        else
            fx_add(FX_SPLASH, f->lx, gy, 0.25f);
    } else {
        fx_add(FX_GLINT, f->lx, gy, 0.2f);
    }
    if (f->bounces_left && !f->silent) {     /* graupel and hail bounce: a quieter note at each touch */
        uint32_t steps = (f->look == L_BALL && f->bounces_left == WX[c->weather % W_N].bounces) ? 2u : 1u;
        if (f->bouncing)                     /* each bounce half as high as the last */
            f->bounce_h *= 0.5f;
        f->bounces_left--;
        f->bouncing = 1;
        f->x = f->lx;
        f->bounce_dx = (rnd01() - 0.5f) * 10.0f;
        f->t0 = f->t1;
        f->t1 += steps << 12;
        f->vel = (uint8_t)((uint32_t)f->vel * 3u / 5u);
        f->committed = 0;
        if (f->vel < 8u)
            f->on = 0;
        return;
    }
    f->on = 0;
}

/* the percussion for the step s (sent a step ahead) */
static void percussion(uint32_t s, const sky_cfg_t *c, sky_emit_fn emit)
{
    uint32_t pos = s & 3u, beat = (s >> 2) & 3u;
    eng_ev_t e = {0};
    int vel = 0;
    if (c->bells > 0.0f) {
        switch (c->rhythm) {
        case R_QUARTER:
            vel = pos == 0u ? (beat == 0u ? 120 : 96) : 0;
            break;
        case R_EIGHTH:
            vel = pos == 0u ? (beat == 0u ? 118 : 100) : pos == 2u ? 70 : 0;
            break;
        case R_GALLOP:                       /* a sleigh's gallop: on the beat, then its last two sixteenths */
            vel = pos == 0u ? 110 : pos == 2u ? 64 : pos == 3u ? 80 : 0;
            break;
        default:                             /* a steady shake, swelling on the beat */
            vel = (pos == 0u ? 96 : 44) + (int)(rnd() % 20u);
            break;
        }
        if (vel > 0) {
            e.type = EV_PERC;
            e.a = PERC_BELLS;
            e.b = (uint8_t)vel;
            e.c = 0;
            e.step = s;
            e.f = 0.2f;
            if (emit(&e))
                SKY.percs++;
        }
    }
    if (c->steps > 0.0f && (s & 7u) == 0u) {   /* footsteps in the snow, a step every half note, left and right */
        e.type = EV_PERC;
        e.a = PERC_STEP;
        e.b = (uint8_t)(80u + rnd() % 30u);
        e.c = 0;
        e.step = s;
        e.f = (s & 8u) ? 0.3f : -0.3f;
        if (emit(&e))
            SKY.percs++;
    }
    if (c->chimes > 0.0f && rnd01() < c->chimes * (0.02f + 0.3f * SKY.gust * SKY.gust) *
                                          fm_minf(1.0f, c->wind * 2.0f + 0.2f)) {
        uint32_t sc = c->scale % NSCALES, m;   /* wind chimes: in the key, the chord, over an octave and a bit */
        uint8_t pick[12];
        m = notes_now(sc, sky_chord_at(c, s), 16u, pick, 12u);
        e.type = EV_NOTE;
        e.a = (uint8_t)(84u + c->root % 12u + pick[rnd() % m]);
        e.b = (uint8_t)(40u + rnd() % 50u);
        e.c = VX_CHIME;
        e.step = s;
        e.f = (rnd01() - 0.5f) * 1.4f;
        if (emit(&e))
            SKY.notes++;
    }
    /* with CHORDS on, each chord's root in the bass as it begins, softly, in EDIT's bass sound (it fades by itself): the
     * landings alone, one note at a time, hardly said which chord it was */
    if (c->root_bass > 0.0f && sky_chord_at(c, s) >= 0 &&
        (s - SKY.prog_t0) % (16u * CHANGE_BARS[c->change % NCHANGES]) == 0u) {
        e.type = EV_NOTE;
        e.a = (uint8_t)(36u + (c->root % 12u + (uint32_t)sky_chord_pc(c, sky_chord_at(c, s))) % 12u);
        e.b = (uint8_t)(20.0f + 60.0f * fm_minf(c->root_bass, 1.0f));
        e.c = ENG_KIND(VX_BASS0 + c->bass % NBASS, PART_BASS);
        e.step = s;
        e.f = 0.0f;
        if (emit(&e))
            SKY.notes++;
    }
}

static void param(uint32_t id, float v, sky_emit_fn emit, int force)
{
    eng_ev_t e = {0};
    float d = v - sent[id];
    if (!force && d < 0.004f && d > -0.004f)
        return;
    e.type = EV_PARAM;
    e.a = (uint8_t)id;
    e.b = e.c = 0;
    e.step = ENG_NOW;
    e.f = v;
    if (emit(&e))
        sent[id] = v;
}

void sky_step(uint32_t now, float dt, const sky_cfg_t *c, sky_emit_fn emit)
{
    const weather_t *w = &WX[c->weather % W_N];
    float sps = sky_sps(c->bpm), depth = table(WIND_DEPTH, c->wind), period = table(WIND_PERIOD, c->wind);
    uint32_t i, cur = now >> 12;
    int force = (frames++ % 60u) == 0u;      /* (the parameters again now and then: a dropped one recovers) */
    eng_ev_t e = {0};
    dt = fm_clampf(dt, 0.0f, 0.1f);
    if (c->weather != last_weather || (last_playing && !c->playing)) {   /* a new sky, or the sky stopped */
        if (last_weather != 0xFF) {
            sky_clear();
            e.type = EV_ALL_OFF;
            e.a = e.b = e.c = 0;
            e.step = ENG_NOW;
            e.f = 0.0f;
            if (!emit(&e))
                SKY.emit_fails++;
        }
        last_weather = c->weather;
    }
    if (c->playing && !last_playing) {       /* the progression begins again, on the bar; the drone on the key's root */
        SKY.prog_t0 = cur & ~15u;
        SKY.dr_pc = 0;
        SKY.dr_seen = 0;
        SKY.dr_next = SKY.prog_t0 + DRONE_BARS();
    }
    last_playing = c->playing;
    SKY.chord = (int8_t)sky_chord_at(c, cur);
    /* with no progression (OFF, RANDOM) the drone moves too (the owner's ask): every 4 or 8 bars, at random, on the
     * bar line, to a note the snow played since its last move, picked at random among them (none: it stays) */
    if (c->playing && SKY.chord < 0 && (int32_t)(cur - SKY.dr_next) >= 0) {
        if (SKY.dr_seen && SKY.dr_pick != SKY.dr_pc) {
            SKY.dr_pc = SKY.dr_pick;
            SKY.dr_moves++;
        }
        SKY.dr_seen = 0;
        SKY.dr_next += DRONE_BARS();
        if ((int32_t)(cur - SKY.dr_next) >= 0)   /* (long behind, a progression's time: from this bar) */
            SKY.dr_next = (cur & ~15u) + DRONE_BARS();
    }

    /* the wind: gusts that rise in a second or so and die away more slowly, with lulls between them (a wait now and
     * then twice as long); a flutter rides on the gusts only. SKY.gust is the gusts' sum, wind_speed the sound's */
    gust_wait -= dt;
    if (gust_wait <= 0.0f) {
        uint32_t sc = c->scale % NSCALES, slot = 0;
        float r = rnd01();
        for (i = 1; i < NGUSTS; i++)         /* the quietest slot: an old gust dying away gives way */
            if (gusts[i].peak * (gusts[i].t < gusts[i].rise + gusts[i].fall ? 1.0f : 0.0f) <
                gusts[slot].peak * (gusts[slot].t < gusts[slot].rise + gusts[slot].fall ? 1.0f : 0.0f))
                slot = i;
        gusts[slot].t = 0.0f;
        gusts[slot].peak = 0.3f + 0.7f * rnd01();
        gusts[slot].rise = 0.5f + 1.0f * rnd01();
        gusts[slot].fall = (0.35f + 0.4f * rnd01()) * period + 0.8f;
        gust_wait = period * (0.4f + 1.2f * r) * (rnd01() < 0.2f ? 2.0f : 1.0f);
        whistle_hz = 440.0f * fm_exp2f(((float)(60u + c->root % 12u + SCALE[sc][rnd() % SCALE_LEN[sc]]) - 69.0f) /
                                       12.0f);
    }
    {
        float g = 0.0f, a = fm_minf(0.8f, dt * 18.8f);   /* (2 pi 3 Hz) */
        for (i = 0; i < NGUSTS; i++) {
            float t = gusts[i].t, e;
            if (gusts[i].peak <= 0.0f)
                continue;
            if (t < gusts[i].rise) {
                e = t / gusts[i].rise;
                e = e * e * (3.0f - 2.0f * e);
            } else if (t < gusts[i].rise + gusts[i].fall) {
                e = 1.0f - (t - gusts[i].rise) / gusts[i].fall;
                e = e * e;
            } else {
                gusts[i].peak = 0.0f;
                continue;
            }
            g += e * gusts[i].peak;
            gusts[i].t = t + dt;
        }
        g = fm_minf(g, 1.0f);
        push = fm_clampf(c->push, 0.0f, 1.0f);
        SKY.gust = fm_maxf(g, push);         /* a gust by hand blows the flakes and rings the chimes too */
        flut_a += a * ((rnd01() * 2.0f - 1.0f) - flut_a);
        flut_b += a * (flut_a - flut_b);
        lull_timer -= dt;
        if (lull_timer <= 0.0f) {
            lull_target = 0.5f + rnd01();
            lull_timer = 6.0f + 8.0f * rnd01();
        }
        lull += (lull_target - lull) * fm_minf(1.0f, dt * 0.3f);
        wind_speed = fm_clampf(table(WIND_BASE, c->wind) * lull + table(WIND_LIFT, c->wind) * g * (1.0f + 0.8f * flut_b),
                               0.0f, 1.0f);
        /* a gust by hand lifts the speed toward the top at any WIND, with the same flutter */
        wind_speed = fm_clampf(wind_speed + (1.0f - wind_speed) * push * 0.9f * (1.0f + 0.4f * flut_b), 0.0f, 1.0f);
    }
    swell_timer -= dt;                       /* the rain's hiss drifts too, on a clock of its own: never a steady wash */
    if (swell_timer <= 0.0f) {
        swell_target = 0.15f + 0.85f * rnd01() * rnd01();
        swell_timer = 4.0f + 6.0f * rnd01();
    }
    swell += (swell_target - swell) * fm_minf(1.0f, dt * 0.4f);
    SKY.wind_px = sky_wind_mean(c->wind) * (1.0f - 0.6f * depth + 2.2f * depth * SKY.gust);   /* (the gusts average ~0.3) */

    /* the steps since the last frame: spawns on the grid, and the percussion a step ahead */
    if (!SKY.started) {
        SKY.started = 1;
        SKY.last_step = cur;
    }
    if ((int32_t)(cur - SKY.last_step) > 32)
        SKY.last_step = cur - 32u;
    while ((int32_t)(cur - SKY.last_step) > 0) {
        uint32_t s = ++SKY.last_step;
        if (c->playing && s % w->grid == 0u)
            spawn(s, c, sps);
        if (c->playing)
            percussion(s + 1u, c, emit);
    }

    /* the falling weather */
    for (i = 0; i < SKY_FLAKES; i++) {
        flake_t *f = &SKY.f[i];
        int32_t span, into;
        float p;
        if (!f->on)
            continue;
        if (!f->committed && (int32_t)(f->t1 - now) <= 4096)
            commit(f, now, c, sps, emit);
        if ((int32_t)(now - f->t1) >= 0) {
            land(f, c);
            if (!f->on)
                continue;
        }
        span = (int32_t)(f->t1 - f->t0);
        into = (int32_t)(now - f->t0);
        p = span > 0 ? fm_clampf((float)into / (float)span, 0.0f, 1.0f) : 1.0f;
        if (!f->bouncing) {
            f->x += drift_v(f, w) * dt;
            f->sway_ph += f->sway_rate * dt;
            if (f->sway_ph >= 1.0f)
                f->sway_ph -= 1.0f;
        }
        if (f->committed) {                  /* glide to where its note said it lands */
            int32_t cs = (int32_t)(f->t1 - f->tc), ci = (int32_t)(now - f->tc);
            float q = cs > 0 ? fm_clampf((float)ci / (float)cs, 0.0f, 1.0f) : 1.0f;
            f->draw_x = f->cx + (f->lx - f->cx) * q;
        } else if (f->bouncing) {
            f->draw_x = f->x + f->bounce_dx * p;
        } else {
            f->draw_x = f->x + f->sway_amp * fm_sin_turns(f->sway_ph);
        }
        if (f->bouncing)
            f->draw_y = ground_y(f->draw_x) - 1.0f - f->bounce_h * 4.0f * p * (1.0f - p);
        else
            f->draw_y = -6.0f + p * (ground_y(f->draw_x) + 5.0f);
        f->dx = f->look == L_STREAK ? -fm_clampf(drift_v(f, w) / 20.0f, -6.0f, 6.0f) : 0.0f;
    }

    /* the ground: snow slides off steep slopes; rain melts what is there */
    for (i = 1; i < SKY_W; i++) {
        float d = SKY.drift[i] - SKY.drift[i - 1];
        if (d > 1.5f || d < -1.5f) {
            float m = (d > 0.0f ? d - 1.5f : d + 1.5f) * 0.25f;
            SKY.drift[i] -= m;
            SKY.drift[i - 1] += m;
        }
    }
    for (i = 0; i < SKY_W; i++) {
        if (SKY.drift[i] > DRIFT_SETTLE)     /* deeper snow settles, slowly: the depth levels off */
            SKY.drift[i] -= (SKY.drift[i] - DRIFT_SETTLE) * 0.01f * dt;
        if (c->playing && w->melt > 0.0f && !w->ice)
            SKY.drift[i] = fm_maxf(0.0f, SKY.drift[i] - w->melt * c->amount * 2.0f * dt);
    }

    for (i = 0; i < SKY_BG; i++) {           /* the far flakes */
        bg_t *b = &SKY.bg[i];
        b->y += b->speed * FAR_SPEED[c->weather % W_N] * dt * (c->playing ? 1.0f : 0.0f);
        b->x += SKY.wind_px * 0.3f * FAR_WIND[c->weather % W_N] * dt;
        if (b->y > (float)SKY_H) {
            b->y -= (float)SKY_H;
            b->x = rnd01() * (float)SKY_W;
        }
        if (b->x >= (float)SKY_W)
            b->x -= (float)SKY_W;
        if (b->x < 0.0f)
            b->x += (float)SKY_W;
    }
    for (i = 0; i < SKY_FX; i++)
        if (SKY.fx[i].on && (SKY.fx[i].age += dt) >= SKY.fx[i].life)
            SKY.fx[i].on = 0;

    /* what the engine hears of all this */
    /* the wind's speed: the engine makes the bed's level and brightness and the whistle's swell of it */
    param(P_WIND, wind_speed, emit, force);
    param(P_WHISTLE, fm_maxf(table(WIND_WHISTLE, c->wind), 0.6f * push), emit, force);
    param(P_WHISTLE_HZ, whistle_hz, emit, force);
    param(P_DETUNE, table(WIND_DETUNE, c->wind), emit, force);
    param(P_HISS, c->playing ? w->hiss * c->amount * swell : 0.0f, emit, force);
    param(P_MUFFLE, sky_muffle(), emit, force);
}
