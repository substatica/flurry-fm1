/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's sound engine (engine.h). One pool of 2-operator FM voices with a band-passed noise burst each covers every
 * weather; the percussion (sleigh bells, footsteps in snow), the wind, the rain's hiss, the snow's muffle and the
 * reverb are mixed after them. Ideas from OFFWORLD and handy-1 (docs/SOURCES.md #4, #5), written new here. */
#include "engine.h"
#include "fastmath.h"
#include "reverb.c"

#define TWO_PI_SR (6.2831853f / (float)ENG_SR)
#define PENDING 48
#define QN 128u                          /* the queue (a power of two) */


/* ---------------------------------------------------------------- voices --- */
typedef struct {
    float ratio, index, index_tau;       /* the modulator: frequency ratio, index (radians) at the onset, its decay */
    float att, dec, sus, rel;            /* seconds; sus: the level a held key settles to */
    float noise, noise_tau, noise_hz, noise_mul, noise_q;   /* the burst: level, decay, centre (Hz, or x the note) */
    float detune_c;                      /* a second carrier this many cents up, and a tremolo: a shimmer (0: none) */
    float hold;                          /* seconds at full level before the decay (the freezing rain's notes) */
    float gain;
} voice_def_t;

static const voice_def_t VDEF[VX_N] = {
    /* ratio  index itau   att     dec   sus   rel    noise ntau   nhz    nmul nq   det   hold gain */
    {4.0f,  0.35f, 0.08f, 0.002f, 0.55f, 0.15f, 0.30f, 0.05f, 0.010f, 0.0f, 4.0f, 2.0f, 0.0f, 0.0f, 0.55f},   /* POWDER: celesta */
    {5.4f,  0.50f, 0.05f, 0.001f, 1.10f, 0.20f, 0.40f, 0.08f, 0.004f, 0.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.60f},   /* FLURRY: tines */
    {1.0f,  1.20f, 0.03f, 0.004f, 0.60f, 0.30f, 0.25f, 0.12f, 0.015f, 600.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.80f}, /* WET: mallets */
    {3.73f, 0.70f, 0.03f, 0.001f, 0.22f, 0.10f, 0.15f, 0.15f, 0.003f, 0.0f, 8.0f, 4.0f, 0.0f, 0.0f, 0.50f},   /* GRAUPEL: glass */
    {2.0f,  0.50f, 0.05f, 0.001f, 0.30f, 0.15f, 0.20f, 0.25f, 0.008f, 2600.0f, 0.0f, 1.5f, 0.0f, 0.0f, 0.50f}, /* SLEET: ticks */
    {2.76f, 2.00f, 0.012f, 0.001f, 0.20f, 0.15f, 0.15f, 0.50f, 0.006f, 1800.0f, 0.0f, 2.5f, 0.0f, 0.0f, 0.90f}, /* HAIL */
    {1.0f,  2.40f, 0.022f, 0.001f, 0.38f, 0.06f, 0.22f, 0.10f, 0.002f, 0.0f, 9.0f, 3.0f, 5.0f, 0.0f, 0.70f}, /* FREEZE: an iced harp, plucked */
    {3.0f,  1.00f, 0.02f, 0.001f, 0.16f, 0.10f, 0.12f, 0.35f, 0.008f, 0.0f, 2.5f, 1.2f, 0.0f, 0.0f, 0.60f},   /* RAIN: plucks */
    {1.0f,  0.00f, 0.10f, 0.300f, 2.50f, 0.80f, 0.90f, 0.02f, 0.150f, 3000.0f, 0.0f, 2.0f, 0.0f, 0.4f, 0.50f}, /* ICE FOG: strings (SDEF) */
    {1.0f,  0.00f, 0.10f, 0.050f, 0.90f, 0.60f, 0.35f, 0.06f, 0.040f, 2500.0f, 0.0f, 2.0f, 0.0f, 0.15f, 0.42f}, /* BLIZZARD: violin (SDEF) */
    {1.0f,  0.00f, 0.10f, 0.001f, 0.22f, 0.00f, 0.12f, 0.10f, 0.006f, 1200.0f, 0.0f, 1.5f, 0.0f, 0.0f, 1.10f}, /* SQUALL: pizzicato (SDEF) */
    {1.0f,  0.00f, 0.10f, 0.001f, 0.40f, 0.15f, 0.25f, 0.04f, 0.003f, 0.0f, 6.0f, 3.0f, 0.0f, 0.0f, 0.70f},   /* DUST: pulse synth (SDEF) */
    {3.5f,  0.90f, 0.40f, 0.001f, 2.50f, 0.20f, 0.80f, 0.02f, 0.003f, 0.0f, 5.0f, 3.0f, 3.0f, 0.0f, 0.35f},   /* CHIME */
    {1.0f,  0.25f, 0.50f, 0.004f, 1.60f, 0.75f, 0.25f, 0.00f, 0.010f, 0.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.90f},   /* BASS SUB: nearly a sine */
    {1.0f,  1.10f, 0.35f, 0.008f, 1.20f, 0.60f, 0.30f, 0.02f, 0.010f, 0.0f, 3.0f, 1.5f, 0.0f, 0.0f, 0.80f},   /* WARM */
    {2.0f,  1.80f, 0.06f, 0.001f, 0.45f, 0.05f, 0.15f, 0.15f, 0.004f, 900.0f, 0.0f, 1.5f, 0.0f, 0.0f, 0.85f}, /* PLUCK */
    {1.0f,  3.00f, 0.12f, 0.002f, 0.80f, 0.50f, 0.20f, 0.05f, 0.005f, 1500.0f, 0.0f, 1.5f, 0.0f, 0.0f, 0.65f}, /* FM */
    {1.0f,  0.80f, 2.00f, 0.120f, 2.50f, 0.85f, 0.60f, 0.03f, 0.150f, 0.0f, 3.0f, 3.0f, 0.0f, 0.0f, 0.60f},   /* BOWED */
    {1.0f,  0.00f, 0.10f, 0.001f, 0.10f, 0.00f, 0.10f, 0.00f, 0.010f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.00f},   /* CRUNCH: its own render (crunch_run); only gain counts */
};

/* the subtractive voices: an oscillator (or two, a few cents apart) of a band-limited saw or pulse (polyBLEP), a
 * resonant low-pass (Chamberlin) whose cutoff follows the note and opens at the hit, closing as it decays, and a
 * vibrato that starts after a delay and grows in: strings, plucks, synths. The envelope and the noise burst are
 * VDEF's, as for the FM voices (where everything had sounded like glass and kalimba, the owner said) */
typedef struct {
    uint8_t on, pulse;                   /* a subtractive voice; its wave: 0 a saw, 1 a pulse */
    float pw, det;                       /* the pulse's width; a second oscillator this many cents up (0: one) */
    float fc_key, fc_env, fc_tau, q;     /* the cutoff: x the note, + x the note at the hit decaying (s); damping */
    float vib_hz, vib_cents, vib_delay;  /* the vibrato: rate, depth, and the time before it grows in */
} sub_def_t;
static const sub_def_t SDEF[VX_N] = {
    [VX_ICEFOG] = {1, 0, 0.0f, 0.0f, 3.0f, 1.5f, 0.60f, 0.90f, 5.2f, 10.0f, 0.35f},     /* strings: one saw (two 9
                                                    * cents apart beat ~1.4 Hz on a held note, the harmonics nulling in
                                                    * turn, 30 dB: the owner heard a siren) */
    [VX_BLIZZARD] = {1, 0, 0.0f, 0.0f, 5.0f, 4.0f, 0.15f, 0.60f, 6.0f, 18.0f, 0.18f},   /* a violin, bowed */
    [VX_SQUALL] = {1, 0, 0.0f, 4.0f, 2.0f, 12.0f, 0.03f, 0.70f, 0.0f, 0.0f, 0.0f},      /* pizzicato */
    [VX_DUST] = {1, 1, 0.28f, 6.0f, 1.5f, 8.0f, 0.10f, 0.45f, 0.0f, 0.0f, 0.0f},        /* a pulse synth */
};

enum { ST_FREE, ST_ATTACK, ST_HOLD, ST_DECAY, ST_RELEASE };
typedef struct {
    uint8_t stage, kind, note, held, part;
    uint8_t shaped;                      /* its part is LFO's (P_SH_PARTS): shaped at its start, the LFO on it */
    uint32_t ph1, ph2, phm, inc1, inc2, incm;   /* phases, 2^32 a turn: they wrap by themselves */
    float index, index_mul;              /* the modulation's depth in the phase's units (2^32 a turn) */
    float env, att_inc, dec_mul, floor, rel_mul;
    int32_t hold_left;
    float n_amp, n_mul, n_f, n_q, n_lo, n_bp;
    float trem_ph, trem_inc, trem_depth;
    float gl, gr, gain;
    /* CRUNCH only: the step's target level and its smoothed level; two band-passes (Chamberlin), at the note and in
     * the crunch's band; the soft body; the step's height, decay and the band-pass at the note's gain */
    float cr_tgt, cr_env, cr_fn, cr_fc, cr_nlo, cr_nbp, cr_clo, cr_cbp, cr_body, cr_peak, cr_sysm, cr_ng;
    int32_t cr_toe;                      /* samples to the toe's strike, after the heel's (0: struck) */
    /* the subtractive voices (SDEF): phases 0..1 and their steps, the filter, its cutoff's envelope, the vibrato */
    uint8_t sub;
    float s_p1, s_p2, s_i1, s_i2, s_lo, s_bp, s_fe, s_fm, s_fb, s_fk, s_q, s_pw;
    float s_vph, s_vinc, s_vdep, s_vamt;
    int32_t s_vdel;
} voice_t;

/* ------------------------------------------------------------ percussion --- */
/* a jingle: three partials, each a decaying two-pole resonator (a few multiplies a sample, no oscillator), struck
 * by its ball: a first strike, then two or three quieter rattles a few milliseconds apart */
#define JINGLES 16
typedef struct {
    float a1[3], a2[3], y1[3], y2[3], kick[3];   /* the resonators; kick: a strike's input to each */
    float amp, gl, gr;
    int32_t delay;                       /* samples to the next strike */
    int32_t life;                        /* samples it rings after its last strike */
    uint8_t strikes, on;                 /* strikes still to come */
} jingle_t;
static const float JINGLE_RATIO[3] = {1.0f, 1.47f, 2.09f}, JINGLE_AMP[3] = {1.0f, 0.5f, 0.3f};

#define CRUNCHES 2
typedef struct {
    float env, att_inc, mul, f, lo, bp, body, gl, gr, amp;
    uint8_t stage;                       /* 0 off, 1 rising, 2 falling */
} crunch_t;

/* ----------------------------------------------------------------- state --- */
static struct {
    voice_t v[ENG_VOICES];
    jingle_t jg[JINGLES];
    crunch_t cr[CRUNCHES];
    float click, click_hp;               /* the jingles' metal clicks, one generator */
    float mt_amp, mt_mul;                /* the metronome's tick: a short sine, dry, after the reverb */
    uint32_t mt_ph, mt_inc;
    float par[P_N];                      /* as set */
    float whistle, hiss;                 /* smoothed */
    float wd[3];                         /* the wind's speed as the left, the right and the whistle hear it (lagged) */
    float wh_hz;                         /* the whistle's pitch: a steady note, changed only while it is quiet */
    float wb_lo[2], wb_bp[2];            /* the wind bed's band-pass, a side each */
    float wh_lo, wh_bp, wh2_lo, wh2_bp;  /* the whistle's two band-passes: its note, and the octave above */
    float hs_a[2], hs_b[2];              /* the hiss band: a fast low-pass minus a slow one */
    float mf_1[4], mf_2[4];              /* the muffle: the mix's two sides, then the dry bus's */
    float flt, flt_ic1[4], flt_ic2[4];   /* the instruments' filter: its setting gliding, a state-variable filter */
    /* the dry bus: the footsteps (CRUNCH, STEPS), filtered and muffled with the rest but added after the reverb
     * (DRY_SEND of them into it: none; through it, the owner heard too much reverb on them) */
    float dry_l[ENG_MAX_BLOCK], dry_r[ENG_MAX_BLOCK];
    uint32_t doff;                       /* where the piece being rendered starts in the block */
    uint8_t dry_used;                    /* something was written to it this block */
    /* the drone: its held notes (DR_NOTES: one rising or held, the others dying away), each its partials' phases,
     * pitch and level; the chorus's delay line and sweep; the drone's mono sum for a block */
    uint32_t dn_ph[3][6];
    float dn_hz[3], dn_env[3];
    uint8_t dn_cur;                      /* the note held now */
    float ch_buf[1024];
    uint32_t ch_w;
    float ch_ph, ch_lo1, ch_lo2;         /* (and its crossover: the lows kept out of it) */
    float dr_mono[ENG_MAX_BLOCK];
    float dr_lvl, dr_fade;               /* its level, the fade between characters */
    float dr_n1, dr_n2;                  /* ABYSS's rumble: noise low-passed twice */
    uint8_t dr_type;
    uint32_t step;                       /* the clock: the step now and how far into it */
    float frac;
    eng_ev_t pend[PENDING];
    uint8_t pend_on[PENDING];
    uint32_t rng;
    rv_t rv;
    eng_stats_t st;
    eng_fired_t *fired;
    uint32_t nfired, maxfired;
} E;

/* the queue: the render is an interrupt on the main loop's one core, so it is enough that the compiler keeps the
 * order of the stores; every access is volatile, and volatile accesses keep their order (no barrier instruction:
 * the FM-1's toolchain has none to call) */
static struct {
    volatile eng_ev_t ev[QN];
    volatile uint32_t head, tail;        /* head: the main loop's; tail: the render's */
} Q;
static volatile uint32_t clock_q12;
static volatile int panic_req;

/* the profile (eng_set_clock): ticks spent in each part this block, and their smoothed values */
static uint32_t (*prof_clock)(void);
static uint32_t prof_acc[PR_N];
static float prof_avg[PR_N];
static inline uint32_t prof_mark(uint32_t part, uint32_t t0)   /* t0's part ends now: the next part's t0 */
{
    uint32_t t = 0;
    if (prof_clock) {
        t = prof_clock();
        prof_acc[part] += t - t0;
    }
    return t;
}
static inline uint32_t prof_now(void) { return prof_clock ? prof_clock() : 0u; }

static inline uint32_t rnd(void)
{
    uint32_t x = E.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return E.rng = x;
}
static inline float rnd01(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }

/* a sine of a 32-bit phase: a table of 512 points, linearly interpolated (error 2e-5, -94 dB). The voices' sines are
 * most of the render, and this is a few operations against the polynomial's dozen */
#define SIN_BITS 9u
#define SIN_FRAC (32u - SIN_BITS)
static float sin_tab[(1u << SIN_BITS) + 1u];
static inline float sin_u32(uint32_t ph)
{
    uint32_t i = ph >> SIN_FRAC;
    float f = (float)(int32_t)(ph & ((1u << SIN_FRAC) - 1u)) * (1.0f / (float)(1u << SIN_FRAC));
    float a = sin_tab[i];
    return a + f * (sin_tab[i + 1u] - a);
}
/* turns a sample (below a half) as a phase increment; through int32_t, so no unsigned conversion is needed */
static inline uint32_t turns_u32(float t)
{
    return (uint32_t)(int32_t)(fm_clampf(t, 0.0f, 0.49f) * 2147483648.0f) << 1;
}
static inline float rnd_pm1(void) { return rnd01() * 2.0f - 1.0f; }

static float tau_mul(float tau) { return fm_expf(-1.0f / (fm_maxf(tau, 0.0001f) * (float)ENG_SR)); }
static float note_hz(float note) { return 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)); }
static void pan_gains(float pan, float *gl, float *gr)
{
    pan = fm_clampf(pan, -1.0f, 1.0f);
    *gl = fm_sqrtf(0.5f * (1.0f - pan));
    *gr = fm_sqrtf(0.5f * (1.0f + pan));
}
static float sin_fn(float x) { return fm_sinf(x); }   /* (the reverb's LFOs take a function) */

/* -------------------------------------------------------------- the queue --- */
int eng_post(const eng_ev_t *e)
{
    uint32_t h = Q.head;
    if (h - Q.tail >= QN) {
        E.st.drops++;
        return 0;
    }
    {
        volatile eng_ev_t *d = &Q.ev[h & (QN - 1u)];
        d->type = e->type;
        d->a = e->a;
        d->b = e->b;
        d->c = e->c;
        d->step = e->step;
        d->f = e->f;
        d->d = e->d;
    }
    Q.head = h + 1u;
    return 1;
}
static int q_pop(eng_ev_t *e)
{
    uint32_t t = Q.tail;
    if (t == Q.head)
        return 0;
    {
        const volatile eng_ev_t *s = &Q.ev[t & (QN - 1u)];
        e->type = s->type;
        e->a = s->a;
        e->b = s->b;
        e->c = s->c;
        e->step = s->step;
        e->f = s->f;
        e->d = s->d;
    }
    Q.tail = t + 1u;
    return 1;
}

uint32_t eng_clock_q12(void) { return clock_q12; }

/* ------------------------------------------------------------- the voices --- */
/* a free voice, else the quietest one that may go. A voice still rising (or holding) counts as at full level: it is
 * quiet only because it has just begun, and taking it would cut the note before it is heard. A held key's voice goes
 * only to another key; a landing that finds every voice a held key's is dropped */
#define LAND_MAX 10                      /* landings sounding at most: past it a new one takes the quietest's voice */
static voice_t *voice_take(int key)
{
    uint32_t i, lands = 0;
    int best = -1, best_held = -1, free_v = -1;
    float lo = 1e9f, lo_held = 1e9f;
    for (i = 0; i < ENG_VOICES; i++) {
        voice_t *v = &E.v[i];
        float lvl;
        if (v->stage == ST_FREE) {
            if (free_v < 0)
                free_v = (int)i;
            continue;
        }
        lvl = (v->stage == ST_ATTACK || v->stage == ST_HOLD ? 1.0f : v->env + v->n_amp) * v->gain;
        if (v->held) {
            if (lvl < lo_held) {
                lo_held = lvl;
                best_held = (int)i;
            }
        } else {
            lands++;
            if (lvl < lo) {
                lo = lvl;
                best = (int)i;
            }
        }
    }
    /* a free voice, unless the landings already sound LAND_MAX (a dense sky stays clear, and keys keep their room) */
    if (free_v >= 0 && (key || lands < LAND_MAX || best < 0))
        return &E.v[free_v];
    E.st.steals++;
    if (best >= 0)
        return &E.v[best];
    return key ? &E.v[best_held] : 0;
}

#define DRY_SEND 0.0f                    /* how much of the dry bus (the footsteps) the reverb hears: none */
/* CRUNCH's constants (crunch_run) */
#define CR_OUT 1.6f                      /* its level: at 3.3 a step's first 300 ms matched a FLURRY key's, but its
                                          * crackles peaked ~10 dB over it, dry, and the owner heard it too loud */
#define CR_NOTE 1.1f                     /* the band-pass at the note against the crunch (at 262 Hz; ~0.6 of it) */

/* semi: semitones above note it sounds at (a chord's notes); note is what an off matches, the chord's first */
static void voice_start(uint32_t kc, uint32_t note, uint32_t vel, float pan, int held, int semi)
{
    uint32_t kind = kc & 0x3Fu, part = kc >> 6;   /* (ENG_KIND) */
    const voice_def_t *d = &VDEF[kind < VX_N ? kind : VX_FLURRY];
    voice_t *v = voice_take(held);
    float vv = (float)vel * (1.0f / 127.0f), hz, cents;
    if (!v)
        return;
    cents = held ? 0.0f : rnd_pm1() * E.par[P_DETUNE] * 25.0f;   /* the wind pushes a landing off pitch */
    hz = note_hz((float)(note + (uint32_t)semi) + cents * 0.01f);
    v->kind = (uint8_t)kind;
    v->part = (uint8_t)(part < PART_N ? part : PART_SNOW);
    v->note = (uint8_t)note;
    v->held = (uint8_t)held;
    v->ph1 = v->ph2 = v->phm = 0u;
    v->inc1 = turns_u32(hz / (float)ENG_SR);
    v->inc2 = d->detune_c > 0.0f ? turns_u32(hz * fm_exp2f(d->detune_c * (1.0f / 1200.0f)) / (float)ENG_SR) : v->inc1;
    v->incm = turns_u32(hz * d->ratio / (float)ENG_SR);
    /* radians to the phase's units; at most 3 radians, so it stays well inside an int32_t */
    v->index = fm_minf(d->index * (0.6f + 0.4f * vv), 3.0f) * (4294967296.0f / 6.2831853f);
    v->index_mul = tau_mul(d->index_tau);
    v->env = 0.0f;
    v->att_inc = 1.0f / (fm_maxf(d->att, 0.0002f) * (float)ENG_SR);
    v->dec_mul = tau_mul(d->dec);
    v->floor = held ? d->sus : 0.0f;
    v->rel_mul = tau_mul(d->rel);
    v->hold_left = (int32_t)(d->hold * (float)ENG_SR);
    v->n_amp = d->noise * vv;
    v->shaped = (uint8_t)(((uint32_t)E.par[P_SH_PARTS] >> v->part & 1u) && kind != VX_CRUNCH && kind != VX_CHIME);
    if (v->shaped) {                         /* LFO's first page: ATTACK, DECAY, TONE */
        float att = fm_maxf(d->att, E.par[P_SH_ATT]), dm = fm_clampf(E.par[P_SH_DEC], 0.1f, 8.0f);
        v->att_inc = 1.0f / (fm_maxf(att, 0.0002f) * (float)ENG_SR);
        v->dec_mul = tau_mul(d->dec * dm);
        v->rel_mul = tau_mul(d->rel * dm);
        v->index = fm_minf(d->index * (0.6f + 0.4f * vv) * fm_clampf(E.par[P_SH_TONE], 0.1f, 8.0f), 3.0f) *
                   (4294967296.0f / 6.2831853f);
        v->n_amp *= fm_minf(1.0f, 0.02f / att);   /* (a slow swell has no hit) */
    }
    v->n_mul = tau_mul(d->noise_tau);
    v->n_f = fm_minf(1.2f, 2.0f * fm_sinf(3.14159265f * fm_minf(d->noise_hz > 0.0f ? d->noise_hz : hz * d->noise_mul,
                                                                  12000.0f) / (float)ENG_SR));
    v->n_q = 1.0f / d->noise_q;
    v->n_lo = v->n_bp = 0.0f;
    v->trem_ph = rnd01();
    v->trem_inc = (4.5f + rnd01() * 2.0f) / (float)ENG_SR;
    v->trem_depth = d->detune_c > 0.0f ? 0.12f : 0.0f;
    pan_gains(pan, &v->gl, &v->gr);
    /* softer playing quieter: steeply for the landings (their velocities are the sky's), gently for the keys, whose
     * soft presses are still meant to be heard */
    v->gain = d->gain * (held ? 0.35f + 0.65f * vv : 0.2f * vv + 0.8f * vv * vv);
    v->stage = ST_ATTACK;
    v->sub = SDEF[kind].on;
    if (v->sub) {                            /* a subtractive voice (sub_run) */
        const sub_def_t *sd = &SDEF[kind];
        float k = 6.2831853f * hz / (float)ENG_SR;
        v->s_i1 = fm_minf(hz / (float)ENG_SR, 0.45f);
        v->s_i2 = sd->det > 0.0f ? fm_minf(v->s_i1 * fm_exp2f(sd->det * (1.0f / 1200.0f)), 0.45f) : 0.0f;
        v->s_p1 = 0.0f;
        v->s_p2 = rnd01();                   /* (the two not in phase: no hollow start) */
        v->s_lo = v->s_bp = 0.0f;
        v->s_fb = k * sd->fc_key;
        v->s_fk = k * sd->fc_env * (0.4f + 0.6f * vv);   /* (harder: brighter) */
        if (v->shaped) {                     /* (TONE: the cutoff) */
            float tn = fm_clampf(E.par[P_SH_TONE], 0.1f, 8.0f);
            v->s_fb *= tn;
            v->s_fk *= tn;
        }
        v->s_fe = 1.0f;
        v->s_fm = tau_mul(sd->fc_tau);
        v->s_q = sd->q;
        v->s_pw = sd->pw;
        v->s_vph = rnd01();
        v->s_vinc = sd->vib_hz / (float)ENG_SR;
        v->s_vdep = sd->vib_cents * 0.000577623f;   /* (cents to a ratio's step, near 1) */
        v->s_vamt = 0.0f;
        v->s_vdel = (int32_t)(sd->vib_delay * (float)ENG_SR);
    }
    if (kind == VX_CRUNCH) {                 /* a footstep in snow, at a pitch (crunch_run) */
        v->cr_fn = fm_minf(1.0f, 2.0f * fm_sinf(3.14159265f * fm_minf(hz, 8000.0f) / (float)ENG_SR));
        v->cr_fc = 2.0f * fm_sinf(3.14159265f * (1000.0f + rnd01() * 700.0f) / (float)ENG_SR);   /* (as STEPS') */
        v->cr_ng = CR_NOTE * fm_sqrtf(262.0f / fm_maxf(hz, 30.0f));   /* (its output grows as the root of the pitch) */
        v->cr_peak = 0.35f + 0.65f * vv;
        v->cr_tgt = v->cr_peak;              /* the heel */
        v->cr_env = 0.0f;
        v->cr_toe = (int32_t)((0.08f + 0.05f * rnd01()) * (float)ENG_SR);
        v->cr_sysm = tau_mul(0.15f + 0.05f * rnd01());
        v->cr_nlo = v->cr_nbp = v->cr_clo = v->cr_cbp = v->cr_body = 0.0f;
        v->n_amp = 0.0f;
        v->env = v->cr_peak;                 /* (what voice_take weighs it by) */
        v->gain = d->gain;
        v->stage = ST_DECAY;
    }
}

static void voices_release_all(float tau)
{
    uint32_t i;
    float m = tau_mul(tau);
    for (i = 0; i < ENG_VOICES; i++) {
        voice_t *v = &E.v[i];
        if (v->stage == ST_FREE)
            continue;
        v->held = 0;
        v->stage = ST_RELEASE;
        if (m < v->rel_mul)
            v->rel_mul = m;
    }
}

/* CRUNCH: the footstep in snow (FX's STEPS), played from the keys. As STEPS: sparse crackles (~3,800 a second, each
 * a random height, squared) through a broad band-pass at 1.0..1.7 kHz, and a soft body of low-passed noise; a step
 * of its own: the heel, then the toe 80..130 ms later with 0.7 of it, dying away over ~0.15..0.2 s, its onset
 * smoothed over 8 ms (no click). The pitch is a colour: the same crackles through a gentle band-pass at the note
 * (Q ~8, no long ring), at about 0.6 of the crunch. Held, the step rests at 12% and crunches on softly. The crackle
 * process follows Cook's PhISEM (docs/SOURCES.md #9). (At first: a resonator at the note ringing 0.12 s on a 60 ms
 * step, which the owner heard as a bongo) */
static void crunch_run(voice_t *v, float *l, float *r, uint32_t n)
{
    float lvl = v->gain * E.par[P_LVL_SNOW + v->part] * CR_OUT, gl = v->gl * lvl, gr = v->gr * lvl;
    float *dl = E.dry_l + E.doff, *dr = E.dry_r + E.doff;   /* (the dry bus: l and r are not written) */
    float tgt = v->cr_tgt, env = v->cr_env, m = v->cr_sysm, fn = v->cr_fn, fc = v->cr_fc, ng = v->cr_ng;
    float nlo = v->cr_nlo, nbp = v->cr_nbp, clo = v->cr_clo, cbp = v->cr_cbp, body = v->cr_body;
    float floor = v->held ? 0.12f * v->cr_peak : 0.0f, att = 1.0f - fm_expf(-1.0f / (0.008f * (float)ENG_SR));
    int32_t toe = v->cr_toe;
    uint32_t s, rg = E.rng;
    for (s = 0; s < n; s++) {
        float imp = 0.0f, nz, out;
        if (toe > 0 && --toe == 0)
            tgt += 0.7f * v->cr_peak;
        tgt = floor + (tgt - floor) * m;
        env += att * (tgt - env);
        rg ^= rg << 13;
        rg ^= rg >> 17;
        rg ^= rg << 5;
        nz = (float)(int32_t)rg * (1.0f / 2147483648.0f);
        if ((rg & 0xFFu) < 22u)              /* a crackle: its height from the noise's other bits, squared */
            imp = nz * fm_fabsf(nz) * env;
        nlo += fn * nbp;
        nbp += fn * (imp - nlo - 0.12f * nbp);
        clo += fc * cbp;
        cbp += fc * (imp - clo - 1.4f * cbp);
        body += 0.05f * (nz * env - body);
        out = cbp * 2.2f + body * 0.5f + nbp * ng;
        dl[s] += out * gl;
        dr[s] += out * gr;
    }
    (void)l;
    (void)r;
    E.dry_used = 1;
    E.rng = rg;
    v->cr_tgt = tgt;
    v->cr_env = env;
    v->cr_nlo = fm_flush(nlo);
    v->cr_nbp = fm_flush(nbp);
    v->cr_clo = fm_flush(clo);
    v->cr_cbp = fm_flush(cbp);
    v->cr_body = fm_flush(body);
    v->cr_toe = toe;
    v->env = env;
    if (!v->held && toe == 0 && env < 2e-4f && fm_fabsf(nbp) + fm_fabsf(cbp) < 1e-4f)
        v->stage = ST_FREE;
}

/* the LFO on a run of a voice: its pitch and brightness (x, through the run) and its two sides' gains (from a, by d a
 * sample) */
typedef struct {
    float pf, bf, al, dl, ar, dr;
} lfo_run_t;
static const lfo_run_t LFO_NONE = {1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f};

static float lfo_hash(uint32_t c)        /* a cycle's random value, -1..1 */
{
    c *= 2654435761u;
    c ^= c >> 15;
    c *= 2246822519u;
    c ^= c >> 13;
    return (float)(int32_t)c * (1.0f / 2147483648.0f);
}

static float lfo_wave(float ph, uint32_t cyc)   /* the LFO at phase ph (turns, from cycle cyc's start), -1..1 */
{
    uint32_t w = (uint32_t)E.par[P_LFO_WAVE];
    float t;
    while (ph >= 1.0f) {
        ph -= 1.0f;
        cyc++;
    }
    if (w == LFO_W_SINE)
        return fm_sin_turns(ph);
    if (w == LFO_W_RANDOM) {                 /* from this cycle's value to the next's, smoothly */
        float a = lfo_hash(cyc), b = lfo_hash(cyc + 1u);
        return a + (b - a) * ph * ph * (3.0f - 2.0f * ph);
    }
    t = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
    return w == LFO_W_SQUARE ? fm_clampf(3.0f * t, -1.0f, 1.0f) : t;
}

/* n samples of one voice with its envelope moving as env = env * em + ea throughout (one stage, or part of one); noisy
 * and det are constants at each call, so each combination is compiled without the branches it does not need */
static inline void voice_run(voice_t *v, float *l, float *r, uint32_t n, float em, float ea, int noisy, int det,
                             const lfo_run_t *m)
{
    uint32_t p1 = v->ph1, p2 = v->ph2, pm = v->phm, i1 = v->inc1, i2 = v->inc2, im = v->incm, s, rg = E.rng;
    float lvl = v->gain * E.par[P_LVL_SNOW + v->part];   /* (its part's level: GLO's page) */
    float env = v->env, idx = v->index * m->bf, idx_mul = v->index_mul, gl = v->gl * lvl * m->al, gr = v->gr * lvl * m->ar;
    float dgl = v->gl * lvl * m->dl, dgr = v->gr * lvl * m->dr;
    float na = v->n_amp, nm = v->n_mul, nf = v->n_f, nq = v->n_q, lo = v->n_lo, bp = v->n_bp;
    float tg = 1.0f, dtg = 0.0f;
    if (m->pf != 1.0f) {                     /* (the LFO on the pitch) */
        i1 = (uint32_t)((float)i1 * m->pf);
        i2 = (uint32_t)((float)i2 * m->pf);
        im = (uint32_t)((float)im * m->pf);
    }
    if (det) {                               /* the tremolo, from its value now to its value after the run */
        float t1;
        tg = 1.0f - v->trem_depth * (0.5f + 0.5f * fm_sin_turns(v->trem_ph));
        v->trem_ph += v->trem_inc * (float)n;
        v->trem_ph -= fm_floorf(v->trem_ph);
        t1 = 1.0f - v->trem_depth * (0.5f + 0.5f * fm_sin_turns(v->trem_ph));
        dtg = (t1 - tg) / (float)n;
    }
    for (s = 0; s < n; s++) {
        uint32_t ofs = (uint32_t)(int32_t)(idx * sin_u32(pm));
        float x = sin_u32(p1 + ofs), out;
        if (det) {
            x = 0.5f * (x + sin_u32(p2 + ofs));
            p2 += i2;
        }
        p1 += i1;
        pm += im;
        idx *= idx_mul;
        env = env * em + ea;
        out = x * env;
        if (det) {
            out *= tg;
            tg += dtg;
        }
        if (noisy) {                         /* the hit's noise: a band-passed burst (Chamberlin SVF) */
            float nz;
            rg ^= rg << 13;
            rg ^= rg >> 17;
            rg ^= rg << 5;
            nz = (float)(int32_t)rg * (1.0f / 2147483648.0f) * na;
            lo += nf * bp;
            bp += nf * (nz - lo - nq * bp);
            out += bp;
            na *= nm;
        }
        l[s] += out * gl;
        r[s] += out * gr;
        gl += dgl;
        gr += dgr;
    }
    v->ph1 = p1;
    v->ph2 = p2;
    v->phm = pm;
    v->index = idx / m->bf;
    v->env = env;
    if (noisy) {
        v->n_amp = na;
        v->n_lo = fm_flush(lo);
        v->n_bp = fm_flush(bp);
        E.rng = rg;
    }
}

/* polyBLEP: the step a band-limited saw takes at its wrap, near phase t (dt the phase's step, idt its inverse) */
static inline float blep(float t, float dt, float idt)
{
    if (t < dt) {
        t *= idt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) * idt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/* n samples of a subtractive voice, its envelope moving as env = env * em + ea; pulse and two are constants at each
 * call (a saw or a pulse; one oscillator or two), so each is compiled without the others' work */
static inline void sub_run(voice_t *v, float *l, float *r, uint32_t n, float em, float ea, int pulse, int two,
                           const lfo_run_t *m)
{
    float lvl = v->gain * E.par[P_LVL_SNOW + v->part], gl = v->gl * lvl * m->al, gr = v->gr * lvl * m->ar, vf;
    float dgl = v->gl * lvl * m->dl, dgr = v->gr * lvl * m->dr;
    float env = v->env, p1 = v->s_p1, p2 = v->s_p2, i1, i2, idt1, idt2 = 0.0f, lo = v->s_lo, bp = v->s_bp;
    float fe = v->s_fe, fm = v->s_fm, fb = v->s_fb * m->bf, fk = v->s_fk * m->bf, q = v->s_q, pw = v->s_pw;
    float na = v->n_amp, nm = v->n_mul, nf = v->n_f, nq = v->n_q, nlo = v->n_lo, nbp = v->n_bp;
    uint32_t s, rg = E.rng;
    if (v->s_vdep > 0.0f) {                  /* the vibrato: once a run (its steps are 6 ms at most) */
        if (v->s_vdel > 0)
            v->s_vdel -= (int32_t)n;
        else
            v->s_vamt = fm_minf(1.0f, v->s_vamt + (float)n * (1.0f / (0.4f * (float)ENG_SR)));
        v->s_vph += v->s_vinc * (float)n;
        v->s_vph -= fm_floorf(v->s_vph);
        vf = 1.0f + v->s_vdep * v->s_vamt * fm_sin_turns(v->s_vph);
    } else {
        vf = 1.0f;
    }
    i1 = fm_minf(v->s_i1 * vf * m->pf, 0.45f);
    i2 = fm_minf(v->s_i2 * vf * m->pf, 0.45f);
    idt1 = 1.0f / i1;
    if (two)
        idt2 = 1.0f / i2;
    for (s = 0; s < n; s++) {
        float x, f, out;
        if (pulse) {                         /* a saw less a saw a width later: a pulse */
            float p = p1 + pw;
            p -= p >= 1.0f ? 1.0f : 0.0f;
            x = (p1 - p) * 2.0f - blep(p1, i1, idt1) + blep(p, i1, idt1);
        } else {
            x = 2.0f * p1 - 1.0f - blep(p1, i1, idt1);
        }
        p1 += i1;
        p1 -= p1 >= 1.0f ? 1.0f : 0.0f;
        if (two) {
            x = 0.5f * (x + 2.0f * p2 - 1.0f - blep(p2, i2, idt2));
            p2 += i2;
            p2 -= p2 >= 1.0f ? 1.0f : 0.0f;
        }
        f = fb + fk * fe;                    /* the cutoff, closing from the hit */
        f = f < 0.9f ? f : 0.9f;
        fe *= fm;
        lo += f * bp;
        bp += f * (x - lo - q * bp);
        env = env * em + ea;
        out = lo * env;
        if (na > 0.0002f) {                  /* the hit's noise (a bow's scratch, a pluck's click) */
            float nz;
            rg ^= rg << 13;
            rg ^= rg >> 17;
            rg ^= rg << 5;
            nz = (float)(int32_t)rg * (1.0f / 2147483648.0f) * na;
            nlo += nf * nbp;
            nbp += nf * (nz - nlo - nq * nbp);
            out += nbp;
            na *= nm;
        }
        l[s] += out * gl;
        r[s] += out * gr;
        gl += dgl;
        gr += dgr;
    }
    E.rng = rg;
    v->env = env;
    v->s_p1 = p1;
    v->s_p2 = p2;
    v->s_lo = fm_flush(lo);
    v->s_bp = fm_flush(bp);
    v->s_fe = fm_flush(fe);
    v->n_amp = na;
    v->n_lo = fm_flush(nlo);
    v->n_bp = fm_flush(nbp);
}

/* LFO's second page: its value at the piece's start and end (a piece lies within one step), from the clock, so it
 * keeps to the tempo and starts each cycle on a step (the bars' too); -1 target: off */
static int lfo_piece(uint32_t n, float *lv0, float *lv1)
{
    uint32_t per;
    float sps, ph;
    if (E.par[P_LFO_DEPTH] < 0.001f)
        return -1;
    per = (uint32_t)fm_clampf(E.par[P_LFO_STEPS], 1.0f, 64.0f);
    sps = fm_maxf(E.par[P_SPS], 64.0f);
    ph = ((float)(E.step % per) + E.frac) / (float)per;
    *lv0 = lfo_wave(ph, E.step / per);
    *lv1 = lfo_wave(ph + (float)n / (sps * (float)per), E.step / per);
    return (int)fm_clampf(E.par[P_LFO_TARGET], 0.0f, (float)(LFO_T_N - 1));
}

static void lfo_gains(int tgt, float lv, float dep, float *al, float *ar)   /* VOLUME, PAN: the sides' gains */
{
    float x = dep * lv;
    if (tgt == LFO_T_VOLUME) {
        *al = *ar = 1.0f - dep * (0.5f + 0.5f * lv);
    } else if (tgt == LFO_T_PAN) {           /* (a side quieter, never louder) */
        *al = 1.0f - fm_maxf(0.0f, x);
        *ar = 1.0f - fm_maxf(0.0f, -x);
    } else {
        *al = *ar = 1.0f;
    }
}

static void voices_render(float *l, float *r, uint32_t n)
{
    uint32_t i;
    float lv0 = 0.0f, lv1 = 0.0f, dep = fm_clampf(E.par[P_LFO_DEPTH], 0.0f, 1.0f);
    int tgt = lfo_piece(n, &lv0, &lv1);
    for (i = 0; i < ENG_VOICES; i++) {
        voice_t *v = &E.v[i];
        uint32_t s = 0;
        int det = v->inc2 != v->inc1;
        lfo_run_t m = LFO_NONE;
        if (v->stage == ST_FREE)
            continue;
        if (v->kind == VX_CRUNCH) {
            crunch_run(v, l, r, n);
            continue;
        }
        if (tgt == LFO_T_PITCH && v->shaped)
            m.pf = fm_exp2f(dep * 0.5f * (lv0 + lv1) * (50.0f / 1200.0f));
        else if (tgt == LFO_T_BRIGHT && v->shaped)
            m.bf = fm_exp2f(dep * 0.5f * (lv0 + lv1) * 1.5f);
        while (s < n) {                      /* in runs, each within one stage of the envelope */
            uint32_t run = n - s;
            float em = 1.0f, ea = 0.0f;
            int noisy = v->n_amp > 0.0002f;
            if (v->stage == ST_ATTACK) {
                float need = (1.0f - v->env) / v->att_inc;   /* samples to the top */
                uint32_t c = need > 0.0f ? (uint32_t)need + 1u : 1u;
                if (c < run)
                    run = c;
                ea = v->att_inc;
            } else if (v->stage == ST_HOLD) {
                if (v->hold_left <= 0) {
                    v->stage = ST_DECAY;
                    continue;
                }
                if ((uint32_t)v->hold_left < run)
                    run = (uint32_t)v->hold_left;
                v->hold_left -= (int32_t)run;
            } else if (v->stage == ST_DECAY) {
                em = v->dec_mul;
                ea = v->floor * (1.0f - v->dec_mul);   /* env = floor + (env - floor) * dec_mul */
            } else {
                em = v->rel_mul;
            }
            if ((tgt == LFO_T_VOLUME || tgt == LFO_T_PAN) && v->shaped) {   /* the gains through the run */
                float a = lv0 + (lv1 - lv0) * (float)s / (float)n, b = lv0 + (lv1 - lv0) * (float)(s + run) / (float)n;
                float al1, ar1;
                lfo_gains(tgt, a, dep, &m.al, &m.ar);
                lfo_gains(tgt, b, dep, &al1, &ar1);
                m.dl = (al1 - m.al) / (float)run;
                m.dr = (ar1 - m.ar) / (float)run;
            }
            if (v->sub) {
                int pulse = SDEF[v->kind].pulse, two = v->s_i2 > 0.0f;
                if (pulse)
                    sub_run(v, l + s, r + s, run, em, ea, 1, 0, &m);
                else if (two)
                    sub_run(v, l + s, r + s, run, em, ea, 0, 1, &m);
                else
                    sub_run(v, l + s, r + s, run, em, ea, 0, 0, &m);
            } else if (noisy && det)
                voice_run(v, l + s, r + s, run, em, ea, 1, 1, &m);
            else if (noisy)
                voice_run(v, l + s, r + s, run, em, ea, 1, 0, &m);
            else if (det)
                voice_run(v, l + s, r + s, run, em, ea, 0, 1, &m);
            else
                voice_run(v, l + s, r + s, run, em, ea, 0, 0, &m);
            s += run;
            if (v->stage == ST_ATTACK && v->env >= 0.9999f) {
                v->env = 1.0f;
                v->stage = v->hold_left > 0 ? ST_HOLD : ST_DECAY;
            }
        }
        /* free once it is out of hearing: below -70 dB of full scale, its burst done */
        if (v->stage >= ST_DECAY && !v->held && v->env * v->gain < 0.0003f && v->n_amp <= 0.0002f)
            v->stage = ST_FREE;
    }
}

/* a held note let go: by whose it is (1 a key, 2 the looper's), so the loop and the hands never end each other's */
static void key_off(uint32_t note, uint32_t who)
{
    uint32_t i;
    for (i = 0; i < ENG_VOICES; i++) {
        voice_t *v = &E.v[i];
        if (v->stage != ST_FREE && v->held == who && v->note == note) {
            v->held = 0;
            v->stage = ST_RELEASE;
        }
    }
}

/* ------------------------------------------------------------ percussion --- */
static void bells_shake(uint32_t vel, float pan)
{
    float vv = (float)vel * (1.0f / 127.0f);
    uint32_t i, n = 2u + (vel > 90u ? 1u : 0u) + rnd() % 3u, k;
    for (i = 0; i < n; i++) {
        jingle_t *j = 0;
        float f = 2200.0f + rnd01() * 2200.0f, tau = 0.08f + rnd01() * 0.08f, rr = tau_mul(tau);
        for (k = 0; k < JINGLES; k++)
            if (!E.jg[k].on) {
                j = &E.jg[k];
                break;
            }
        if (!j) {                            /* all ringing: the one nearest its end goes */
            j = &E.jg[0];
            for (k = 1; k < JINGLES; k++)
                if (E.jg[k].life < j->life)
                    j = &E.jg[k];
        }
        for (k = 0; k < 3u; k++) {
            float w = 6.2831853f * f * JINGLE_RATIO[k] / (float)ENG_SR, r = k ? rr * rr : rr;   /* (upper ones die faster) */
            j->a1[k] = 2.0f * r * fm_cosf(w);
            j->a2[k] = r * r;
            j->y1[k] = j->y2[k] = 0.0f;
            j->kick[k] = JINGLE_AMP[k] * fm_sinf(w);   /* a unit pulse rings at about unit level */
        }
        j->amp = vv * (0.6f + 0.4f * rnd01()) * 0.26f;
        j->delay = 1 + (int32_t)((float)i * 220.0f + rnd01() * 900.0f);   /* within ~25 ms: a shake, not a chord */
        j->strikes = (uint8_t)(3u + rnd() % 2u);
        j->life = (int32_t)(tau * 5.0f * (float)ENG_SR);   /* to -43 dB of its strike */
        pan_gains(pan + rnd_pm1() * 0.35f, &j->gl, &j->gr);
        j->on = 1;
    }
}

static void step_crunch(uint32_t vel, float pan)
{
    crunch_t *c = E.cr[0].stage <= E.cr[1].stage ? &E.cr[0] : &E.cr[1];
    c->amp = (float)vel * (1.0f / 127.0f);
    c->env = 0.0f;
    c->att_inc = 1.0f / (0.012f * (float)ENG_SR);
    c->mul = tau_mul(0.06f + rnd01() * 0.03f);
    c->f = 2.0f * fm_sinf(3.14159265f * (1000.0f + rnd01() * 700.0f) / (float)ENG_SR);
    c->lo = c->bp = c->body = 0.0f;
    pan_gains(pan, &c->gl, &c->gr);
    c->stage = 1;
}

/* n samples of a jingle's three resonators, no strike among them; the state in locals, kept in registers */
static void jingle_run(jingle_t *j, float *l, float *r, uint32_t n, float g)
{
    float a10 = j->a1[0], a11 = j->a1[1], a12 = j->a1[2], a20 = j->a2[0], a21 = j->a2[1], a22 = j->a2[2];
    float y10 = j->y1[0], y11 = j->y1[1], y12 = j->y1[2], y20 = j->y2[0], y21 = j->y2[1], y22 = j->y2[2];
    float gl = j->gl * g, gr = j->gr * g;
    uint32_t s;
    for (s = 0; s < n; s++) {
        float y0 = a10 * y10 - a20 * y20, y1 = a11 * y11 - a21 * y21, y2 = a12 * y12 - a22 * y22, x;
        y20 = y10;
        y10 = y0;
        y21 = y11;
        y11 = y1;
        y22 = y12;
        y12 = y2;
        x = y0 + y1 + y2;
        l[s] += x * gl;
        r[s] += x * gr;
    }
    j->y1[0] = y10;
    j->y1[1] = y11;
    j->y1[2] = y12;
    j->y2[0] = y20;
    j->y2[1] = y21;
    j->y2[2] = y22;
}

static void perc_render(float *l, float *r, uint32_t n)
{
    uint32_t i, s, k;
    float bells = E.par[P_BELLS], steps = E.par[P_STEPS];
    for (i = 0; i < JINGLES; i++) {
        jingle_t *j = &E.jg[i];
        if (!j->on)
            continue;
        s = 0;
        while (s < n) {                      /* in runs, split where the ball strikes */
            uint32_t run = n - s;
            if (j->strikes && j->delay <= 1) {   /* it strikes on this sample: the first hard, the rattles softer */
                float x = 0.0f, in = j->amp;
                for (k = 0; k < 3u; k++) {
                    float y = j->a1[k] * j->y1[k] - j->a2[k] * j->y2[k] + in * j->kick[k];
                    j->y2[k] = j->y1[k];
                    j->y1[k] = y;
                    x += y;
                }
                x *= bells;
                l[s] += x * j->gl;
                r[s] += x * j->gr;
                E.click += j->amp * 0.25f;
                j->amp *= 0.45f;
                j->strikes--;
                j->delay = 90 + (int32_t)(rnd() % 400u);   /* 2..11 ms to the next */
                s++;
                continue;
            }
            if (j->strikes) {
                if ((uint32_t)j->delay - 1u < run)
                    run = (uint32_t)j->delay - 1u;
                j->delay -= (int32_t)run;
            } else {
                j->life -= (int32_t)run;
            }
            jingle_run(j, l + s, r + s, run, bells);
            s += run;
        }
        for (k = 0; k < 3u; k++) {
            j->y1[k] = fm_flush(j->y1[k]);
            j->y2[k] = fm_flush(j->y2[k]);
        }
        if (!j->strikes && j->life <= 0)
            j->on = 0;
    }
    if (E.click > 0.0001f) {                 /* the metal's click: high-passed noise, a few ms */
        for (s = 0; s < n; s++) {
            float w = rnd_pm1() * E.click * bells, h = w - E.click_hp;
            E.click_hp += 0.3f * (w - E.click_hp);
            l[s] += h * 0.5f;
            r[s] += h * 0.5f;
            E.click *= 0.995f;
        }
    }
    for (i = 0; i < CRUNCHES; i++) {         /* a footstep in snow: sparse crackles through a band-pass, a soft body */
        crunch_t *c = &E.cr[i];
        if (!c->stage)
            continue;
        for (s = 0; s < n; s++) {
            float imp = 0.0f, x;
            if (c->stage == 1) {
                c->env += c->att_inc;
                if (c->env >= 1.0f) {
                    c->env = 1.0f;
                    c->stage = 2;
                }
            } else {
                c->env *= c->mul;
            }
            if ((rnd() & 0xFFu) < 22u) {     /* ~3,800 crackles a second */
                float a = rnd01();
                imp = (rnd() & 1u ? a : -a) * a;
            }
            c->lo += c->f * c->bp;
            c->bp += c->f * (imp - c->lo - 1.4f * c->bp);
            c->body += 0.05f * (rnd_pm1() - c->body);
            x = (c->bp * 2.2f + c->body * 0.5f) * c->env * c->amp * steps * 0.5f;
            E.dry_l[E.doff + s] += x * c->gl;   /* (the dry bus) */
            E.dry_r[E.doff + s] += x * c->gr;
        }
        E.dry_used = 1;
        if (c->stage == 2 && c->env < 0.0005f)
            c->stage = 0;
    }
}

/* -------------------------------------------------------------- the drone --- */
/* ENV's drone: very long held notes on the chord's root (C2..B2), each up to six sine partials at steady levels (no
 * swells, no beating: the owner heard the old ones' swells and glide as never natural), through a chorus. A new root
 * is a new note: it rises over ~2.5 s while the last one dies away over ~4 s (DR_NOTES of them, the quietest taken
 * for the next), so a change is a slow crossfade, never a slide. The chorus: the notes' mono sum and two copies of it
 * from one short delay line, read 12 ms back +-3.5 ms, the two swept in opposite phase at 0.21 Hz, one a side (the
 * stereo chorus of the string machines and the Juno-60), only above ~350 Hz: a low sine and a copy of it a swept
 * 8..15 ms late cancel each other by turns, a slow wobble of the level, so the lows go past it, steady. ABYSS adds a low rumble. Not a voice: it takes none from the
 * snow. A new character fades the old out (0.4 s) and itself in (0.8 s) */
#define DR_NOTES 3
#define DR_ATT_TAU 0.8f                  /* s: a note rises (95% in 2.4 s) */
#define DR_REL_TAU 1.0f                  /* s: and dies away (-40 dB in 4.6 s) */
#define CH_MASK 1023u
#define CH_DELAY (0.012f * (float)ENG_SR)
#define CH_DEPTH (0.0035f * (float)ENG_SR)
#define CH_HZ 0.21f
#define CH_DRY 0.80f
#define CH_WET 0.60f
#define CH_SPLIT_HZ 350.0f               /* the lows below stay out of the chorus: a delayed copy of a low sine cancels it */
typedef struct {
    float ratio, amp;                    /* of the root; level */
} drone_part_t;
static const drone_part_t DRONE[NDRONES][6] = {
    {{8.0f, 0.40f}, {12.0f, 0.28f}, {16.0f, 0.14f}, {24.0f, 0.06f}, {0.0f, 0.0f}, {0.0f, 0.0f}},     /* SHIMMER: high */
    {{4.0f, 0.46f}, {6.0f, 0.32f}, {8.0f, 0.12f}, {2.0f, 0.18f}, {0.0f, 0.0f}, {0.0f, 0.0f}},        /* HALO: airy fifths */
    {{2.0f, 0.45f}, {6.0f, 0.15f}, {10.0f, 0.07f}, {3.0f, 0.30f}, {9.0f, 0.08f}, {1.0f, 0.12f}},     /* HOLLOW: odd */
    {{1.0f, 0.70f}, {2.0f, 0.30f}, {3.0f, 0.16f}, {4.0f, 0.07f}, {0.0f, 0.0f}, {0.0f, 0.0f}},        /* DEEP: a low root */
    {{0.5f, 0.62f}, {1.0f, 0.30f}, {1.5f, 0.12f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}},         /* ABYSS: a sub-octave */
};
#define DRONE_GAIN 0.22f
static void drone_render(float *l, float *r, uint32_t n)
{
    uint32_t i, j, s, want = (uint32_t)fm_clampf(E.par[P_DRONE], 0.0f, (float)(NDRONES - 1));
    float k = (float)n / (float)ENG_SR, inv = 1.0f / (float)n, g, hz = fm_clampf(E.par[P_DRONE_HZ], 20.0f, 400.0f);
    float ma = fm_expf(-k / DR_ATT_TAU), mr = fm_expf(-k / DR_REL_TAU), d0, d1, dd0, dd1, *x = E.dr_mono;
    float ca = 1.0f - fm_expf(-6.2831853f * CH_SPLIT_HZ / (float)ENG_SR);
    const drone_part_t *d;
    E.dr_lvl += (fm_clampf(E.par[P_DRONE_LVL], 0.0f, 1.0f) - E.dr_lvl) * fm_minf(1.0f, k * 4.0f);
    if (want != E.dr_type) {
        E.dr_fade -= k / 0.4f;
        if (E.dr_fade <= 0.0f) {
            E.dr_fade = 0.0f;
            E.dr_type = (uint8_t)want;
        }
    } else {
        E.dr_fade = fm_minf(1.0f, E.dr_fade + k / 0.8f);
    }
    g = E.dr_lvl * E.dr_fade * DRONE_GAIN;
    if (g < 1e-5f) {                         /* silent: it starts on the chord's root, already held, the chorus empty */
        for (i = 0; i < DR_NOTES; i++)
            E.dn_env[i] = 0.0f;
        E.dn_cur = 0;
        E.dn_hz[0] = hz;
        E.dn_env[0] = 1.0f;
        for (i = 0; i <= CH_MASK; i++)
            E.ch_buf[i] = 0.0f;
        E.ch_lo1 = E.ch_lo2 = 0.0f;
        return;
    }
    if (fm_fabsf(hz - E.dn_hz[E.dn_cur]) > hz * 0.001f) {   /* a new root: a new note, in the quietest place */
        uint32_t q = E.dn_cur == 0u ? 1u : 0u;
        for (i = 0; i < DR_NOTES; i++)
            if (i != E.dn_cur && E.dn_env[i] < E.dn_env[q])
                q = i;
        E.dn_cur = (uint8_t)q;
        E.dn_hz[q] = hz;
        E.dn_env[q] = 0.0f;
        for (j = 0; j < 6u; j++)
            E.dn_ph[q][j] = 0u;
    }
    for (s = 0; s < n; s++)
        x[s] = 0.0f;
    d = DRONE[E.dr_type];
    for (i = 0; i < DR_NOTES; i++) {         /* the notes, into the mono sum, each its level ramped through the block */
        float e0 = E.dn_env[i], e1 = i == E.dn_cur ? 1.0f - (1.0f - e0) * ma : e0 * mr;
        E.dn_env[i] = e1;
        if (e0 < 1e-4f && e1 < 1e-4f)
            continue;
        for (j = 0; j < 6u; j++) {
            uint32_t ph = E.dn_ph[i][j], inc;
            float a, da;
            if (d[j].amp <= 0.0f)
                continue;
            inc = turns_u32(E.dn_hz[i] * d[j].ratio / (float)ENG_SR);
            a = d[j].amp * g * e0;
            da = (d[j].amp * g * e1 - a) * inv;
            for (s = 0; s < n; s++) {
                x[s] += sin_u32(ph) * a;
                ph += inc;
                a += da;
            }
            E.dn_ph[i][j] = ph;
        }
    }
    if (E.dr_type == DR_ABYSS)               /* the rumble: noise low-passed twice at ~90 Hz, steady */
        for (s = 0; s < n; s++) {
            E.dr_n1 += 0.0128f * (rnd_pm1() - E.dr_n1);
            E.dr_n2 += 0.0128f * (E.dr_n1 - E.dr_n2);
            x[s] += E.dr_n2 * g * 3.6f;
        }
    E.dr_n1 = fm_flush(E.dr_n1);
    E.dr_n2 = fm_flush(E.dr_n2);
    /* the chorus: the two taps' delays (samples) at the block's start and end, in opposite phase */
    d0 = CH_DELAY + CH_DEPTH * fm_sin_turns(E.ch_ph);
    dd0 = CH_DELAY - CH_DEPTH * fm_sin_turns(E.ch_ph);
    E.ch_ph += CH_HZ * k;
    E.ch_ph -= fm_floorf(E.ch_ph);
    d1 = (CH_DELAY + CH_DEPTH * fm_sin_turns(E.ch_ph) - d0) * inv;
    dd1 = (CH_DELAY - CH_DEPTH * fm_sin_turns(E.ch_ph) - dd0) * inv;
    for (s = 0; s < n; s++) {
        float pa = (float)E.ch_w - d0, pb = (float)E.ch_w - dd0, fa, fb, ya, yb, hi;
        uint32_t ia, ib;
        E.ch_lo1 += ca * (x[s] - E.ch_lo1);
        E.ch_lo2 += ca * (E.ch_lo1 - E.ch_lo2);
        hi = x[s] - E.ch_lo2;
        E.ch_buf[E.ch_w & CH_MASK] = hi;
        pa += pa < 0.0f ? (float)(CH_MASK + 1u) : 0.0f;
        pb += pb < 0.0f ? (float)(CH_MASK + 1u) : 0.0f;
        ia = (uint32_t)pa;
        ib = (uint32_t)pb;
        fa = pa - (float)ia;
        fb = pb - (float)ib;
        ya = E.ch_buf[ia & CH_MASK] + (E.ch_buf[(ia + 1u) & CH_MASK] - E.ch_buf[ia & CH_MASK]) * fa;
        yb = E.ch_buf[ib & CH_MASK] + (E.ch_buf[(ib + 1u) & CH_MASK] - E.ch_buf[ib & CH_MASK]) * fb;
        l[s] += E.ch_lo2 + CH_DRY * hi + CH_WET * ya;
        r[s] += E.ch_lo2 + CH_DRY * hi + CH_WET * yb;
        E.ch_w = (E.ch_w + 1u) & CH_MASK;
        d0 += d1;
        dd0 += dd1;
    }
    E.ch_lo1 = fm_flush(E.ch_lo1);
    E.ch_lo2 = fm_flush(E.ch_lo2);
}

/* ------------------------------------------------- the instruments' filter --- */
/* SELECT's filter on the notes and the percussion (not the wind, the hiss or the reverb's own sound): a resonant
 * state-variable filter (Simper's trapezoidal form, stable at any cutoff), a low-pass closing from 18 kHz to 140 Hz
 * left of centre, a high-pass opening from 20 Hz to 3.9 kHz right of it, both swept on a log scale. It fades in over
 * the first eighth of either side, so crossing the centre (open) does not click. Coefficients every 32 samples */
static void filter_render(float *l, float *r, uint32_t n)
{
    uint32_t s0, s, c;
    float x = fm_clampf(E.par[P_FILTER], -1.0f, 1.0f);
    if (x == 0.0f && fm_fabsf(E.flt) < 1e-4f) {
        E.flt = 0.0f;
        for (c = 0; c < 4u; c++)
            E.flt_ic1[c] = E.flt_ic2[c] = 0.0f;
        return;
    }
    for (s0 = 0; s0 < n; s0 += 32u) {
        uint32_t e = s0 + 32u < n ? s0 + 32u : n;
        float a = fm_fabsf(E.flt), fc, g, k = 0.8f, a1, a2, a3, mix;
        int hp = E.flt > 0.0f;
        E.flt += (x - E.flt) * 0.08f;        /* ~10 ms */
        fc = hp ? 20.0f * fm_exp2f(7.6f * a) : 18000.0f * fm_exp2f(-7.0f * a);
        g = fm_tanf(3.14159265f * fm_minf(fc, 0.42f * (float)ENG_SR) / (float)ENG_SR);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        mix = fm_minf(1.0f, a * 8.0f);
        for (c = 0; c < (E.dry_used ? 4u : 2u); c++) {   /* the mix, then the dry bus */
            float *b = c == 0u ? l : c == 1u ? r : c == 2u ? E.dry_l : E.dry_r, ic1 = E.flt_ic1[c], ic2 = E.flt_ic2[c];
            for (s = s0; s < e; s++) {
                float in = b[s], v3 = in - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3, y;
                ic1 = 2.0f * v1 - ic1;
                ic2 = 2.0f * v2 - ic2;
                y = hp ? in - k * v1 - v2 : v2;
                b[s] = in + (y - in) * mix;
            }
            E.flt_ic1[c] = fm_flush(ic1);
            E.flt_ic2[c] = fm_flush(ic2);
        }
    }
}

/* ---------------------------------------------------------- the ambience --- */
/* the wind (after Farnell, Designing Sound, Practical 18): one speed, gusts in it (ALGO's by hand too), heard a little later on the right
 * than on the left and later still by the whistle, so a gust crosses the scene. The bed is noise through a broad
 * band-pass (Q 2) whose centre rises with the speed (300 Hz in a lull, 1.7 kHz at the top), little of its low body
 * (more sounded like surf), at the speed squared: a lull is nearly quiet, a gust bright. The whistle is hollow: two
 * breathy band-passes (Q ~30) at a note of the key (C4..B4) and the octave above, at the speed squared too; it takes
 * a gust's new note only while it is all but silent, never sliding while heard */
static void air_render(float *l, float *r, uint32_t n)
{
    static const float LAG_S[3] = {0.06f, 0.25f, 0.6f};
    uint32_t s, c;
    float wt = E.par[P_WIND], ht = E.par[P_HISS], k = (float)n / (float)ENG_SR;
    float g0[3], g1[3], f[2], wf, wf2, inv = 1.0f / (float)n;
    E.whistle += (E.par[P_WHISTLE] - E.whistle) * fm_minf(1.0f, k * 4.0f);
    if (E.wd[2] * E.wd[2] * E.whistle < 0.002f)   /* (a pitch that slid while heard sounded like a siren) */
        E.wh_hz = fm_clampf(E.par[P_WHISTLE_HZ], 80.0f, 4000.0f);
    for (c = 0; c < 3u; c++) {
        g0[c] = E.wd[c] * E.wd[c];
        E.wd[c] += (wt - E.wd[c]) * fm_minf(1.0f, k / LAG_S[c]);
        g1[c] = E.wd[c] * E.wd[c];
    }
    if (g0[0] + g1[0] + g0[1] + g1[1] < 1e-6f && E.hiss < 0.0005f && ht < 0.0005f &&
        (g0[2] + g1[2]) * E.whistle < 1e-6f)
        return;
    for (c = 0; c < 2u; c++)
        f[c] = 2.0f * fm_sinf(3.14159265f * (300.0f + 1400.0f * E.wd[c]) / (float)ENG_SR);
    wf = fm_minf(1.2f, 2.0f * fm_sinf(3.14159265f * E.wh_hz / (float)ENG_SR));
    wf2 = fm_minf(1.2f, 2.0f * fm_sinf(3.14159265f * 2.0f * E.wh_hz / (float)ENG_SR));
    for (c = 0; c < 3u; c++) {               /* the levels, ramped across the block */
        g1[c] = (g1[c] - g0[c]) * inv;
        g0[c] *= c < 2u ? 0.65f : E.whistle * 0.19f;
        g1[c] *= c < 2u ? 0.65f : E.whistle * 0.19f;
    }
    for (s = 0; s < n; s++) {
        float out[2], wsum = 0.0f, wh;
        E.hiss += (ht - E.hiss) * 0.0004f;
        for (c = 0; c < 2u; c++) {
            float w = rnd_pm1(), hp;
            E.wb_lo[c] += f[c] * E.wb_bp[c];
            hp = w - E.wb_lo[c] - 0.5f * E.wb_bp[c];
            E.wb_bp[c] += f[c] * hp;
            wsum += w;
            /* the hiss: a fast low-pass minus a slow one, a soft band of noise (about 250 Hz..2.5 kHz), well under
             * the notes; its level drifts (the sky's swell) */
            E.hs_a[c] += 0.3f * (w - E.hs_a[c]);
            E.hs_b[c] += 0.035f * (w - E.hs_b[c]);
            out[c] = (E.wb_bp[c] + 0.1f * E.wb_lo[c]) * (g0[c] + g1[c] * (float)s) +
                     (E.hs_a[c] - E.hs_b[c]) * E.hiss * 0.06f;
        }
        E.wh_lo += wf * E.wh_bp;             /* hollow: breathy (Q ~30) rather than a pure tone, an octave over it */
        E.wh_bp += wf * (wsum * 0.5f - E.wh_lo - 0.035f * E.wh_bp);
        E.wh2_lo += wf2 * E.wh2_bp;
        E.wh2_bp += wf2 * (wsum * 0.5f - E.wh2_lo - 0.03f * E.wh2_bp);
        wh = (E.wh_bp + 0.4f * E.wh2_bp) * (g0[2] + g1[2] * (float)s);
        l[s] += out[0] + wh;
        r[s] += out[1] + wh;
    }
    for (c = 0; c < 2u; c++) {
        E.wb_lo[c] = fm_flush(E.wb_lo[c]);
        E.wb_bp[c] = fm_flush(E.wb_bp[c]);
    }
    E.wh_lo = fm_flush(E.wh_lo);
    E.wh_bp = fm_flush(E.wh_bp);
    E.wh2_lo = fm_flush(E.wh2_lo);
    E.wh2_bp = fm_flush(E.wh2_bp);
}

/* --------------------------------------------------------- the schedule --- */
/* a note, or with d a chord on it: its other two notes a little softer and spread a little across (a footstep's
 * crunch is never a chord). Each voice keeps the first note as its own, so an off for that note ends the chord */
static uint32_t chord_start(uint32_t kc, uint32_t note, uint32_t vel, float pan, int held, uint32_t d, uint8_t *out)
{
    uint32_t i, n = 1, semi[3];
    semi[0] = 0;
    if (d && (kc & 0x3Fu) != VX_CRUNCH) {
        semi[1] = d & 15u;
        semi[2] = d >> 4;
        n = semi[2] ? 3u : 2u;               /* (no second interval: two notes) */
    }
    for (i = 0; i < n; i++) {
        if (note + semi[i] > 127u)
            break;
        voice_start(kc, note, i ? vel * 4u / 5u + 1u : vel, fm_clampf(pan + (i ? (i == 1u ? -0.2f : 0.2f) : 0.0f), -1.0f, 1.0f),
                    held, (int)semi[i]);
        if (out)
            out[i] = (uint8_t)(note + semi[i]);
    }
    return i;
}

static void fire(const eng_ev_t *e)
{
    if (e->type == EV_NOTE) {
        uint8_t notes[3];
        uint32_t i, n = chord_start(e->c, e->a, e->b, e->f, 0, e->d, notes);
        E.st.notes++;
        for (i = 0; i < n && E.fired && E.nfired < E.maxfired; i++) {
            E.fired[E.nfired].note = notes[i];
            E.fired[E.nfired].vel = e->b;
            E.fired[E.nfired].kind = e->c & 0x3Fu;
            E.nfired++;
        }
    } else if (e->type == EV_PERC) {
        if (e->a == PERC_CLICK) {            /* the metronome (b its level, c 1: the bar's first beat, higher, louder) */
            int down = e->c != 0u;
            E.mt_amp = (down ? 0.42f : 0.26f) * (float)e->b * (1.0f / 127.0f);
            E.mt_inc = turns_u32((down ? 1760.0f : 1175.0f) / (float)ENG_SR);
            E.mt_ph = 0u;
            E.mt_mul = tau_mul(down ? 0.030f : 0.020f);
            return;                          /* (not counted with the percussion) */
        } else if (e->a == PERC_BELLS)
            bells_shake(e->b, e->f);
        else
            step_crunch(e->b, e->f);
        E.st.percs++;
    }
}

static void clear_schedule(void)
{
    uint32_t i;
    for (i = 0; i < PENDING; i++)
        E.pend_on[i] = 0;
    for (i = 0; i < JINGLES; i++)            /* jingles not yet struck are scheduled too */
        if (E.jg[i].strikes >= 3u)
            E.jg[i].on = 0;
}

static void take(const eng_ev_t *e)      /* an event from the queue */
{
    uint32_t i;
    int32_t ahead;
    switch (e->type) {
    case EV_KEY_ON:
        chord_start(e->c, e->a, e->b, 0.0f, 1, e->d, 0);
        return;
    case EV_KEY_OFF:
        key_off(e->a, 1);
        return;
    case EV_LOOP_ON:                         /* (a loop's note again: the last one ends first) */
        key_off(e->a, 2);
        chord_start(e->c, e->a, e->b, 0.0f, 2, e->d, 0);
        return;
    case EV_LOOP_OFF:
        key_off(e->a, 2);
        return;
    case EV_PARAM:
        if (e->a < P_N)
            E.par[e->a] = e->f;
        return;
    case EV_ALL_OFF:
        clear_schedule();
        voices_release_all(0.08f);
        return;
    default:
        break;
    }
    ahead = (int32_t)(e->step - E.step);
    if (e->step == ENG_NOW || ahead < 0 || (ahead == 0 && E.frac * E.par[P_SPS] >= 1.0f)) {
        if (e->step != ENG_NOW)
            E.st.late++;
        fire(e);
        return;
    }
    if (ahead == 0) {                        /* its step begins now, at this block's first sample */
        E.st.last_offset = 0;
        fire(e);
        return;
    }
    for (i = 0; i < PENDING; i++)
        if (!E.pend_on[i]) {
            E.pend[i] = *e;
            E.pend_on[i] = 1;
            return;
        }
    E.st.drops++;
}

static void step_begins(void)            /* the step E.step begins at this sample: its events */
{
    uint32_t i;
    for (i = 0; i < PENDING; i++)
        if (E.pend_on[i] && (int32_t)(E.pend[i].step - E.step) <= 0) {
            E.pend_on[i] = 0;
            if (E.pend[i].type == EV_NOTE)
                E.st.last_offset = 0;
            fire(&E.pend[i]);
        }
}

/* ------------------------------------------------------------ the render --- */
static void panic_now(void)
{
    uint32_t i;
    eng_ev_t e;
    for (i = 0; i < ENG_VOICES; i++)
        E.v[i].stage = ST_FREE;
    for (i = 0; i < JINGLES; i++)
        E.jg[i].on = 0;
    for (i = 0; i < CRUNCHES; i++)
        E.cr[i].stage = 0;
    E.click = 0.0f;
    E.mt_amp = 0.0f;
    clear_schedule();
    while (q_pop(&e))
        ;
}

uint32_t eng_render(float *l, float *r, uint32_t n, eng_fired_t *fired, uint32_t max)
{
    uint32_t s, off = 0, guard = 0, i;
    eng_ev_t e;
    float space = fm_clampf(E.par[P_SPACE], 0.0f, 1.0f), m, k;
    uint32_t t_start = prof_now(), t;
    E.fired = fired;
    E.maxfired = max;
    E.nfired = 0;
    if (panic_req) {
        panic_now();
        panic_req = 0;
    }
    if (n > ENG_MAX_BLOCK)
        n = ENG_MAX_BLOCK;
    for (s = 0; s < n; s++)
        l[s] = r[s] = E.dry_l[s] = E.dry_r[s] = 0.0f;
    E.dry_used = 0;
    while (guard++ < 64u && q_pop(&e))
        take(&e);
    while (off < n) {                        /* in pieces, split where a step begins */
        float sps = fm_maxf(E.par[P_SPS], 64.0f), left = (1.0f - E.frac) * sps;
        uint32_t seg = (uint32_t)left;
        if ((float)seg < left)
            seg++;
        if (seg > n - off)
            seg = n - off;
        if (seg == 0)
            seg = 1;
        t = prof_now();
        E.doff = off;
        voices_render(l + off, r + off, seg);
        t = prof_mark(PR_VOICES, t);
        perc_render(l + off, r + off, seg);
        prof_mark(PR_PERC, t);
        E.frac += (float)seg / sps;
        off += seg;
        if (E.frac >= 1.0f - 0.5f / sps) {
            E.frac = fm_maxf(0.0f, E.frac - 1.0f);
            E.step++;
            if (off < n)
                step_begins();
            else
                E.frac = fm_maxf(E.frac, 0.0f);   /* (the next block's start: take() and step_begins there) */
        }
    }
    step_begins();                           /* a step that begins with the next block */
    t = prof_now();
    drone_render(l, r, n);
    t = prof_mark(PR_DRONE, t);
    filter_render(l, r, n);
    /* the snow on the ground muffles the notes and the percussion, gently */
    m = fm_clampf(E.par[P_MUFFLE], 0.0f, 1.0f);
    k = 1.0f - fm_expf(-6.2831853f * 14000.0f * fm_exp2f(-2.4f * m) / (float)ENG_SR);
    for (s = 0; s < n; s++) {
        E.mf_1[0] += k * (l[s] - E.mf_1[0]);
        E.mf_2[0] += k * (E.mf_1[0] - E.mf_2[0]);
        E.mf_1[1] += k * (r[s] - E.mf_1[1]);
        E.mf_2[1] += k * (E.mf_1[1] - E.mf_2[1]);
        l[s] = E.mf_2[0];
        r[s] = E.mf_2[1];
    }
    if (E.dry_used)
        for (s = 0; s < n; s++) {            /* the dry bus, muffled alike; DRY_SEND of it into the reverb */
            E.mf_1[2] += k * (E.dry_l[s] - E.mf_1[2]);
            E.mf_2[2] += k * (E.mf_1[2] - E.mf_2[2]);
            E.mf_1[3] += k * (E.dry_r[s] - E.mf_1[3]);
            E.mf_2[3] += k * (E.mf_1[3] - E.mf_2[3]);
            E.dry_l[s] = E.mf_2[2];
            E.dry_r[s] = E.mf_2[3];
            l[s] += DRY_SEND * E.dry_l[s];
            r[s] += DRY_SEND * E.dry_r[s];
        }
    else
        for (i = 2; i < 4u; i++)
            E.mf_1[i] *= 0.5f, E.mf_2[i] *= 0.5f;   /* (its tails die while it rests) */
    for (i = 0; i < 4u; i++) {
        E.mf_1[i] = fm_flush(E.mf_1[i]);
        E.mf_2[i] = fm_flush(E.mf_2[i]);
    }
    t = prof_mark(PR_MUFFLE, t);
    air_render(l, r, n);
    t = prof_mark(PR_AIR, t);
    E.rv.amount = space * 0.55f;
    E.rv.reverb_time = 0.45f + 0.45f * space;
    rv_process(&E.rv, l, r, n, sin_fn);
    if (E.dry_used)
        for (s = 0; s < n; s++) {
            l[s] += (1.0f - DRY_SEND) * E.dry_l[s];
            r[s] += (1.0f - DRY_SEND) * E.dry_r[s];
        }
    t = prof_mark(PR_REVERB, t);
    if (E.mt_amp > 0.0005f) {                /* the metronome's tick, dry: the reverb, filter and muffle leave it be */
        for (s = 0; s < n; s++) {
            float x = sin_u32(E.mt_ph) * E.mt_amp;
            E.mt_ph += E.mt_inc;
            E.mt_amp *= E.mt_mul;
            l[s] += x;
            r[s] += x;
        }
    } else {
        E.mt_amp = 0.0f;
    }
    for (s = 0; s < n; s++) {
        l[s] = fm_tanhf(l[s] * 0.9f);
        r[s] = fm_tanhf(r[s] * 0.9f);
    }
    prof_mark(PR_CLIP, t);
    clock_q12 = (E.step << 12) | (uint32_t)(E.frac * 4095.0f);
    {
        uint32_t a = 0, h = 0;
        for (i = 0; i < ENG_VOICES; i++)
            if (E.v[i].stage != ST_FREE) {
                a++;
                h += E.v[i].held != 0;
            }
        E.st.active = a;
        E.st.held = h;
    }
    if (prof_clock) {
        prof_mark(PR_TOTAL, t_start);
        for (i = 0; i < PR_N; i++) {
            prof_avg[i] += ((float)prof_acc[i] - prof_avg[i]) * 0.03f;
            prof_acc[i] = 0;
        }
    }
    return E.nfired;
}

void eng_panic(void) { panic_req = 1; }

void eng_get_stats(eng_stats_t *s) { *s = E.st; }

void eng_set_clock(uint32_t (*ticks)(void)) { prof_clock = ticks; }

void eng_get_prof(uint32_t prof[PR_N])
{
    uint32_t i;
    for (i = 0; i < PR_N; i++)
        prof[i] = (uint32_t)prof_avg[i];
}

void eng_init(int16_t *reverb_buf)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)&E;
    for (i = 0; i < sizeof E; i++)
        p[i] = 0;
    Q.head = Q.tail = 0;
    panic_req = 0;
    E.rng = 0x2545F491u;
    E.par[P_SPS] = (float)ENG_SR * 60.0f / (84.0f * 4.0f);
    E.par[P_SPACE] = 0.35f;
    E.par[P_WHISTLE_HZ] = E.wh_hz = 523.0f;
    E.par[P_DRONE] = (float)DR_HALO;
    E.par[P_DRONE_HZ] = E.dn_hz[0] = 65.4f;
    E.dr_type = DR_HALO;
    E.par[P_LVL_SNOW] = E.par[P_LVL_LEAD] = E.par[P_LVL_BASS] = 1.0f;
    E.par[P_SH_DEC] = E.par[P_SH_TONE] = 1.0f;   /* (LFO's pages: as voiced, every part, the LFO off) */
    E.par[P_SH_PARTS] = 7.0f;
    E.par[P_LFO_STEPS] = 1.0f;
    for (i = 0; i <= (1u << SIN_BITS); i++)
        sin_tab[i] = fm_sinf(6.2831853f * (float)i / (float)(1u << SIN_BITS));
    rv_init(&E.rv, reverb_buf);
    E.rv.input_gain = 0.25f;
    clock_q12 = 0;
}
