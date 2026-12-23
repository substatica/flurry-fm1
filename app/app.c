/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry: a generative snowfall music box for the M-VAVE FM-1. Weather falls across a night sky and each flake that
 * lands plays a note (sky.c); the engine (dsp/engine.c) voices it. Part of fm1-base's unity build (device/unity.c,
 * host/plat_host.c), after the platform: gfx.c and announce.c are in scope. Its outline follows fm1-base's
 * template/app.c (MPL-2.0; docs/SOURCES.md #1).
 *
 * Controls (the panel prints no TEMPO or WIND, so the screen names the knobs)
 *   PRESET      the weather              SELECT      the root          ALGO   the scale
 *   K1..K4      the sky page: TEMPO, AMOUNT, WIND, SPACE; the percussion page (FX): BELLS, RHYTHM, STEPS, CHIMES;
 *               the key and chords page (SEL): ROOT, SCALE, CHORDS, CHANGE; the scene page (ENV): SETTING, TIME
 *   FX, SEL, ENV  their pages, and back (HOME: back too)
 *   keys        play along in the weather's voice; OCT- / OCT+ their octave
 *   PLAY        the snowfall on or off (what is on the ground stays)
 *   REC, SEQ    the looper: record, loop and overdub the keys in four patterns; its two pages (PATTERN, LENGTH,
 *               QUANTIZE, LEVEL; METRONOME, COUNT-IN, CLEAR)
 *   LFO         the sound's shape and an LFO, two pages (ATTACK, DECAY, TONE, APPLY; RATE, DEPTH, TARGET, WAVE)
 *   SAVE        its screen: keep the settings, or the four patterns as one of eight sets; MASTER the volume */
#include "fastmath.h"
#include "sky.h"
#include "dsp/engine.h"
#include "scene.h"

#define SET_MAGIC 0x39524C46u            /* "FLR9": the settings record. FLR1 and FLR2 (20 bytes: no scene, no keys
                                          * pages), FLR3 (28: no drone, no lead sound), FLR4 (32: no looper), FLR5
                                          * (36: no metronome, no count-in), FLR6 (36: no LFO pages), FLR7 (44) and
                                          * FLR8 (48: a byte for a page since taken out) are carried over, their
                                          * CHORDS moved past RANDOM; another magic loads defaults */
#define SET_MAGIC_7 0x37524C46u
#define SET_MAGIC_8 0x38524C46u
#define SET_LEN_7 44
#define SET_MAGIC_5 0x35524C46u
#define SET_MAGIC_6 0x36524C46u
#define SET_LEN_5 36
#define SET_MAGIC_1 0x31524C46u
#define SET_MAGIC_2 0x32524C46u
#define SET_MAGIC_3 0x33524C46u
#define SET_MAGIC_4 0x34524C46u
#define SET_LEN_3 28
#define SET_LEN_4 32
#define SET_OLD_LEN 20
typedef struct {
    uint32_t magic;
    uint8_t weather, root, scale, rhythm;
    int8_t octave;                       /* the keys: -2 .. +2 */
    uint8_t bpm;                         /* 40 .. 180 */
    uint8_t amount, wind, space;         /* 0 .. 100 */
    uint8_t bells, steps, chimes;        /* 0 .. 100 (0: off) */
    uint8_t prog, change;                /* the chord progression (0: OFF) and how long each chord lasts */
    uint8_t setting, tod;                /* the scene: where, and the time of day (FLR2) */
    uint8_t split;                       /* EDIT: the first lead key (4..19), 0: OFF (every key the lead) */
    uint8_t latch;                       /* EDIT: OFF, BASS, LEAD, BOTH */
    uint8_t bass, snow_bass;             /* EDIT: the bass sound; the snow plays it (1) or the weather's (0) */
    uint8_t lvl_lead, lvl_bass, lvl_snow, vel;   /* GLO: the parts' levels, and how much the keys' velocity counts */
    uint8_t drone, drone_lvl;            /* ENV: the drone's character (DR_*) and level 0..100 (0: OFF) (FLR4) */
    uint8_t lead;                        /* EDIT's second page: the lead's sound, LEAD_WEATHER or LEAD_CRUNCH */
    uint8_t loop_bars, loop_q, loop_lvl; /* SEQ: the looper's LENGTH (LOOP_BARS' index, LOOP_AUTO), QUANTIZE, LEVEL (FLR5) */
    uint8_t loop_click, loop_count;      /* SEQ's second page: METRONOME 0..100 (0: OFF), COUNT-IN (LOOP_COUNT's
                                          * index) (FLR6) */
    uint8_t sh_att, sh_dec, sh_tone, sh_apply;   /* LFO's first page: ATTACK 0..100 (0: as voiced), DECAY and TONE
                                                  * 0..100 (50: as voiced), APPLY (APPLY_NAME's index) (FLR7) */
    uint8_t lfo_rate, lfo_depth, lfo_target, lfo_wave;   /* its second page: RATE (LFO_RATE_STEPS' index), DEPTH 0..100
                                                          * (0: OFF), TARGET (LFO_T_*), WAVE (LFO_W_*) */
    uint8_t lock;                        /* EDIT's second page: SCALE LOCK, LOCK_* (FLR8's SNOW byte, since folded
                                          * into CHORDS: 0 in every record written since) */
    uint8_t spare9[3];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

#define BPM_MIN 40
#define BPM_MAX 180
#define MIDI_CH_SKY 0u                   /* channel 1: the landings and the chimes */
#define MIDI_CH_KEYS 1u                  /* channel 2: the keys (the lead's, when split) */
#define MIDI_CH_BASS 2u                  /* channel 3: the bass keys */
#define MIDI_CH_LOOP 3u                  /* channel 4: the looper's notes */
#define MIDI_GATE_BLOCKS 21u             /* a landing's MIDI note lasts ~120 ms */

enum { PAGE_SKY, PAGE_PERC, PAGE_KEY, PAGE_SCENE, PAGE_EDIT, PAGE_LEVELS, PAGE_LEAD, PAGE_SEQ, PAGE_SEQ2, PAGE_SHAPE,
       PAGE_LFO, PAGE_KEY2 };
enum { LEAD_WEATHER, LEAD_CRUNCH, NLEADS };
enum { LOCK_OFF, LOCK_WHITE, LOCK_FULL, NLOCKS };   /* SCALE LOCK: the keys as they are; the white ones walk the scale; each
                                                     * key the scale's nearest note */
static const char *const LOCK_NAME[NLOCKS] = {"OFF", "WHITE", "FULL"};
static const char *const KNOB_SKY[4] = {"TEMPO", "AMOUNT", "WIND", "SPACE"};
static const char *const KNOB_PERC[4] = {"BELLS", "RHYTHM", "STEPS", "CHIMES"};
static const char *const KNOB_KEY[4] = {"ROOT", "SCALE", "CHORDS", "EVERY"};   /* (K4 CHANGE, the bars a chord lasts:
                                                                                  * short, beside the page's 1/2) */
static const char *const KNOB_SCENE[4] = {"SETTING", "TIME", "DRONE", "LEVEL"};
static const char *const KNOB_LEAD[4] = {"LEAD", "", "", ""};
static const char *const KNOB_KEY2[4] = {"LOCK", "", "", ""};
static const char *const KNOB_SEQ[4] = {"PATTERN", "LENGTH", "QUANTIZE", "LEVEL"};
static const char *const KNOB_SEQ2[4] = {"METRO", "COUNT-IN", "CLEAR", ""};   /* (METRO: the metronome) */
static const char *const KNOB_SAVE[4] = {"SLOT", "LOAD", "DELETE", ""};
static const char *const KNOB_SHAPE[4] = {"ATTACK", "DECAY", "TONE", "APPLY"};
static const char *const KNOB_LFO[4] = {"RATE", "DEPTH", "TARGET", "WAVE"};
#define NAPPLY 5
static const char *const APPLY_NAME[NAPPLY] = {"ALL", "SNOW", "KEYS", "LEAD", "BASS"};
static const uint8_t APPLY_PARTS[NAPPLY] = {7, 1u << PART_SNOW, 1u << PART_LEAD | 1u << PART_BASS, 1u << PART_LEAD,
                                            1u << PART_BASS};
#define NLFO_RATES 7
static const uint8_t LFO_RATE_STEPS[NLFO_RATES] = {1, 2, 4, 8, 16, 32, 64};
static const char *const LFO_RATE_NAME[NLFO_RATES] = {"1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"};
static const char *const LFO_TARGET_NAME[LFO_T_N] = {"PITCH", "VOLUME", "BRIGHT", "PAN"};
static const char *const LFO_WAVE_NAME[LFO_W_N] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};
#define NPATS APP_SET_PATS                /* the looper's patterns */
#define NLOOP_COUNT 4
static const uint8_t LOOP_COUNT[NLOOP_COUNT] = {0, 2, 4, 8};   /* COUNT-IN: beats before a take (0: OFF) */
static const uint8_t LOOP_BARS[4] = {1, 2, 4, 8};
#define LOOP_AUTO 4u                     /* LENGTH AUTO: a take runs until REC, */
#define LOOP_AUTO_BARS 32                /* or this many bars */
#define NLOOP_Q 3
static const char *const LOOP_Q_NAME[NLOOP_Q] = {"OFF", "1/16", "1/8"};
static const char *const DRONE_NAME[NDRONES] = {"SHIMMER", "HALO", "HOLLOW", "DEEP", "ABYSS"};
static const char *const LEAD_NAME[NLEADS] = {"WEATHER", "CRUNCH"};
static const char *const KNOB_EDIT[4] = {"SPLIT", "LATCH", "BASS", "SNOW"};
static const char *const KNOB_LEVELS[4] = {"LEAD", "BASS", "SNOW", "VELOCITY"};
static const char *const LATCH_NAME[4] = {"OFF", "BASS", "LEAD", "BOTH"};
static const char *const BASS_NAME[NBASS] = {"SUB", "WARM", "PLUCK", "FM", "BOWED"};
/* the scales' names where the footer's column is too narrow for the whole one (the header shows it whole) */
static const char *const SCALE_SHORT[NSCALES] = {"MAJ PENTA", "MIN PENTA", "MAJOR", "DORIAN", "LYDIAN", "MINOR",
                                                 "JINGLE", "SILENT", "O TREE", "HURON", "CAROL", "HOUSETOP"};
static const char *const ROOT_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static int16_t reverb_buf[ENG_REVERB_LEN] PLAT_POOL;
static float buf_l[ENG_MAX_BLOCK], buf_r[ENG_MAX_BLOCK];
static volatile uint8_t playing = 1;
static void loop_clear(void);
static void loop_init(void);
static void intro_end(void);

/* ----------------------------------------------------------------- MIDI out --- */
/* the landings' notes go out from the render as they start, and their note-offs a gate later; the render owns this
 * table. app_panic and the stop flush it (midi_flush_req) */
#define MIDI_OFFS 24
static struct {
    uint8_t note, left;
} midi_off[MIDI_OFFS];
static volatile uint8_t midi_flush_req;
static uint32_t midi_pending;            /* (for the host's checks) */

static void midi_note(uint32_t ch, uint32_t note, uint32_t vel)   /* vel 0: off */
{
    if (vel)
        plat_midi_send(0x09u | (0x90u | ch) << 8 | note << 16 | vel << 24, TO_USB);
    else
        plat_midi_send(0x08u | (0x80u | ch) << 8 | note << 16, TO_USB);
}

static void midi_chord(uint32_t ch, uint32_t note, uint32_t d, uint32_t vel)   /* a note, or a chord on it (d) */
{
    midi_note(ch, note, vel);
    if (d && note + (d & 15u) <= 127u)
        midi_note(ch, note + (d & 15u), vel);
    if ((d >> 4) && note + (d >> 4) <= 127u) /* (ENG_CHORD(i, 0): two notes) */
        midi_note(ch, note + (d >> 4), vel);
}

static void midi_render(const eng_fired_t *fired, uint32_t nf)   /* the render: note-ons, then the offs due */
{
    uint32_t i, k, n = 0;
    if (midi_flush_req) {
        midi_flush_req = 0;
        for (i = 0; i < MIDI_OFFS; i++)
            if (midi_off[i].left) {
                midi_note(MIDI_CH_SKY, midi_off[i].note, 0);
                midi_off[i].left = 0;
            }
    }
    for (i = 0; i < MIDI_OFFS; i++)
        if (midi_off[i].left && --midi_off[i].left == 0)
            midi_note(MIDI_CH_SKY, midi_off[i].note, 0);
    for (k = 0; k < nf; k++) {
        uint32_t slot = MIDI_OFFS;
        for (i = 0; i < MIDI_OFFS; i++) {
            if (midi_off[i].left && midi_off[i].note == fired[k].note) {   /* the same note again: end it first */
                midi_note(MIDI_CH_SKY, fired[k].note, 0);
                slot = i;
                break;
            }
            if (!midi_off[i].left && slot == MIDI_OFFS)
                slot = i;
        }
        if (slot == MIDI_OFFS)               /* (all waiting: no MIDI for this one, rather than a note never ended) */
            continue;
        midi_note(MIDI_CH_SKY, fired[k].note, fired[k].vel);
        midi_off[slot].note = fired[k].note;
        midi_off[slot].left = MIDI_GATE_BLOCKS;
    }
    for (i = 0; i < MIDI_OFFS; i++)
        n += midi_off[i].left != 0;
    midi_pending = n;
}

/* --------------------------------------------------------- landing lights --- */
/* each landing lights the key that plays its pitch class for LAND_MS, at the mid level (a held key stays bright): the
 * render pushes a mask of keys a block into this ring, the main loop takes them (one writer, one reader) */
#define LAND_RING 16u
#define LAND_MS 140u
static volatile uint32_t land_ring[LAND_RING];
static volatile uint8_t land_head, land_tail;
static uint32_t land_count;                      /* (for the host's checks: the keys lit by landings, ever) */

/* a key's note (the bass's an octave down), -1: none. SCALE LOCK (EDIT's second page): OFF the key's own; WHITE the
 * white keys walk the scale from the root (`sky_scale_step`), the black ones silent; FULL the scale's nearest note */
static const uint8_t KEY_BLACK[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};   /* by pitch class, from C */
static int32_t key_pitch(uint32_t k, int bass)
{
    int32_t oct = 12 * set.octave - (bass ? 12 : 0), n = 53 + (int32_t)k + oct;
    if (set.lock == LOCK_WHITE) {
        uint32_t j, w = 0;
        if (KEY_BLACK[(53u + k) % 12u])
            return -1;
        for (j = 0; j < k; j++)
            w += !KEY_BLACK[(53u + j) % 12u];
        return sky_scale_step(set.scale, set.root, (int)w) + oct;
    }
    if (set.lock == LOCK_FULL)
        n = sky_scale_snap(set.scale, set.root, n);
    return n;
}

static uint32_t keys_silent(void)        /* the keys that play nothing (WHITE's black keys) */
{
    uint32_t k, m = 0;
    if (set.lock == LOCK_WHITE)
        for (k = 0; k < NKEYS; k++)
            m |= (uint32_t)KEY_BLACK[(53u + k) % 12u] << k;
    return m;
}

/* the key a landing's note lights: the lead's keys (above the split), or the bass's (below it) when the snow plays the
 * bass sound; folded by octaves into them, so the pitch class is kept. 0 if the bass's keys span no such note. With
 * SCALE LOCK on WHITE, the white key that plays it (or its pitch class), none if no key does */
static uint32_t land_key_bit(uint32_t note, int bass)
{
    int32_t lo = 0, hi = NKEYS - 1, k = (int32_t)note - 53 - 12 * set.octave + (bass ? 12 : 0);
    if (set.split) {
        if (bass)
            hi = set.split - 1;
        else
            lo = set.split;
    }
    if (set.lock == LOCK_WHITE) {
        int32_t pc_k = -1, j;
        for (j = lo; j <= hi; j++) {
            int32_t n = key_pitch((uint32_t)j, bass);
            if (n == (int32_t)note)
                return 1u << j;
            if (n >= 0 && pc_k < 0 && (n - (int32_t)note + 120) % 12 == 0)
                pc_k = j;
        }
        return pc_k >= 0 ? 1u << pc_k : 0u;
    }
    while (k > hi)
        k -= 12;
    while (k < lo)
        k += 12;
    return k <= hi ? 1u << k : 0u;
}

static void land_render(const eng_fired_t *fired, uint32_t nf)
{
    uint32_t k, m = 0;
    uint8_t h = land_head;
    for (k = 0; k < nf; k++)
        if (fired[k].kind != VX_CHIME)
            m |= land_key_bit(fired[k].note, fired[k].kind >= VX_BASS0 && fired[k].kind < VX_BASS0 + NBASS);
    if (!m || (uint8_t)(h - land_tail) >= LAND_RING)   /* (full: this one stays dark) */
        return;
    land_ring[h % LAND_RING] = m;
    land_head = (uint8_t)(h + 1u);
}

/* the keys lit by landings now: takes the ring's masks */
static uint32_t land_keys(uint32_t now)
{
    static uint32_t until[NKEYS];
    uint32_t k, m = 0;
    while (land_tail != land_head) {
        uint32_t b = land_ring[land_tail % LAND_RING];
        land_tail = (uint8_t)(land_tail + 1u);
        for (k = 0; k < NKEYS; k++)
            if (b >> k & 1u) {
                until[k] = now + LAND_MS;
                land_count++;
            }
    }
    for (k = 0; k < NKEYS; k++)
        if (until[k] && (int32_t)(until[k] - now) > 0)
            m |= 1u << k;
        else
            until[k] = 0;
    return m;
}

/* ------------------------------------------------------------------- sound --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float gain_now;
    eng_fired_t fired[8];
    uint32_t i, nf;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;   /* MASTER, read once a block */
    if (n > ENG_MAX_BLOCK)
        n = ENG_MAX_BLOCK;
    nf = eng_render(buf_l, buf_r, n, fired, 8);
    midi_render(fired, nf);
    land_render(fired, nf);
    for (i = 0; i < n; i++) {
        gain_now += (gain - gain_now) * 0.004f;   /* ~5 ms: turning MASTER does not click */
        lr[2 * i] = (int32_t)(buf_l[i] * gain_now);
        lr[2 * i + 1] = (int32_t)(buf_r[i] * gain_now);
    }
}

/* the sky's events to the engine; with EDIT's SNOW on BASS the landings play the bass sound, two octaves down */
static int post(const eng_ev_t *e)
{
    if (e->type == EV_NOTE && set.snow_bass && e->c == set.weather) {
        eng_ev_t b = *e;
        b.c = ENG_KIND(VX_BASS0 + set.bass % NBASS, PART_SNOW);
        b.a = (uint8_t)(e->a >= 52u ? e->a - 24u : 28u + e->a % 12u);
        b.d = 0;                             /* (no chords down there: mud) */
        return eng_post(&b);
    }
    return eng_post(e);
}

static void post_param(uint32_t id, float v)
{
    eng_ev_t e = {0};
    e.type = EV_PARAM;
    e.a = (uint8_t)id;
    e.b = e.c = 0;
    e.step = ENG_NOW;
    e.f = v;
    eng_post(&e);
}

static void post_all_off(void)
{
    eng_ev_t e = {0};
    e.type = EV_ALL_OFF;
    e.a = e.b = e.c = 0;
    e.step = ENG_NOW;
    e.f = 0.0f;
    eng_post(&e);
    midi_flush_req = 1;
}

static float level_gain(uint32_t v)      /* GLO's 0..100 to a gain: 80 is unity, 100 about +4 dB */
{
    float x = (float)v / 80.0f;
    return x * x;
}

static void post_levels(void)
{
    post_param(P_LVL_SNOW, level_gain(set.lvl_snow));
    post_param(P_LVL_LEAD, level_gain(set.lvl_lead));
    post_param(P_LVL_BASS, level_gain(set.lvl_bass));
}

static float shape_att(void) { float x = (float)set.sh_att / 100.0f; return 2.0f * x * x; }   /* seconds, 0..2 */
static float shape_mul(uint32_t v) { return fm_exp2f(((float)v - 50.0f) / 25.0f); }        /* 50: 1, 0.25 .. 4 */

static void shape_post(void)             /* LFO's two pages, to the engine */
{
    post_param(P_SH_ATT, shape_att());
    post_param(P_SH_DEC, shape_mul(set.sh_dec));
    post_param(P_SH_TONE, shape_mul(set.sh_tone));
    post_param(P_SH_PARTS, (float)APPLY_PARTS[set.sh_apply % NAPPLY]);
    post_param(P_LFO_STEPS, (float)LFO_RATE_STEPS[set.lfo_rate % NLFO_RATES]);
    post_param(P_LFO_DEPTH, (float)set.lfo_depth / 100.0f);
    post_param(P_LFO_TARGET, (float)(set.lfo_target % LFO_T_N));
    post_param(P_LFO_WAVE, (float)(set.lfo_wave % LFO_W_N));
}

static void engine_settings(void)        /* what the settings say, to the engine */
{
    shape_post();
    post_param(P_SPS, sky_sps((float)set.bpm));
    post_param(P_SPACE, (float)set.space / 100.0f);
    post_param(P_BELLS, (float)set.bells / 100.0f);
    post_param(P_STEPS, (float)set.steps / 100.0f);
    post_param(P_DRONE, (float)set.drone);
    post_levels();
}

/* --------------------------------------------------------------- settings --- */
static void keys_defaults(void)          /* EDIT's and GLO's: what FLR1 and FLR2 had not */
{
    set.split = 0;
    set.latch = 0;
    set.bass = 0;
    set.snow_bass = 0;
    set.lvl_lead = set.lvl_bass = set.lvl_snow = 80;   /* (80: unity gain) */
    set.vel = 100;
}

static void flr4_defaults(void)          /* what FLR3 had not */
{
    set.drone = DR_HALO;
    set.drone_lvl = 0;                   /* OFF: ENV's page turns it on */
    set.lead = 0;
}

static void flr8_defaults(void)          /* what FLR7 had not: spare */
{
    set.lock = LOCK_OFF;
    set.spare9[0] = set.spare9[1] = set.spare9[2] = 0;
}

static void flr7_defaults(void)          /* what FLR6 had not: LFO's pages, as voiced, the LFO off */
{
    flr8_defaults();
    set.sh_att = 0;
    set.sh_dec = set.sh_tone = 50;
    set.sh_apply = 0;                    /* ALL */
    set.lfo_rate = 0;                    /* a sixteenth: a vibrato */
    set.lfo_depth = 0;
    set.lfo_target = LFO_T_PITCH;
    set.lfo_wave = LFO_W_SINE;
}

static void flr6_defaults(void)          /* what FLR5 had not: the metronome and the count-in */
{
    flr7_defaults();
    set.loop_click = 70;
    set.loop_count = 0;                  /* OFF: a take starts with its first note */
}

static void flr5_defaults(void)          /* what FLR4 had not: the looper's settings */
{
    set.loop_bars = 2;                   /* 4 bars */
    set.loop_q = 1;                      /* to the sixteenth */
    set.loop_lvl = 100;                  /* as played */
    flr6_defaults();
}

static void settings_defaults(void)
{
    uint32_t i;
    set.magic = SET_MAGIC;
    set.weather = W_FLURRY;
    set.root = 0;
    set.scale = 0;
    set.rhythm = R_GALLOP;
    set.octave = 0;
    set.bpm = 84;
    set.amount = 50;
    set.wind = 25;                       /* BREEZE */
    set.space = 35;
    set.bells = 0;                       /* the percussion starts off: FX's page turns it on */
    set.steps = 0;
    set.chimes = 0;
    set.prog = PROG_RANDOM;              /* the whole scale, single notes and chords (the owner's choice) */
    set.change = 1;                      /* 2 bars a chord */
    set.setting = SET_CABIN;
    set.tod = TOD_AUTO;                  /* the day and night going round (the owner's choice) */
    keys_defaults();
    flr4_defaults();
    flr5_defaults();
    (void)i;
}

/* set as read, n bytes, carried over to this release's record: 1 = whole and valid (0: set is not to be used) */
static int settings_take(int n)
{
    int old = set.magic != SET_MAGIC;        /* (from before RANDOM: CHORDS' progressions one place on) */
    if (n == SET_OLD_LEN && (set.magic == SET_MAGIC_1 || set.magic == SET_MAGIC_2)) {   /* an older record: kept */
        if (set.magic == SET_MAGIC_1) {      /* (its last two bytes were spare) */
            set.setting = SET_CABIN;
            set.tod = TOD_NIGHT;
        }
        keys_defaults();
        flr4_defaults();
        flr5_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == SET_LEN_3 && set.magic == SET_MAGIC_3) {
        flr4_defaults();
        flr5_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == SET_LEN_4 && set.magic == SET_MAGIC_4) {
        flr5_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == SET_LEN_5 && set.magic == SET_MAGIC_5) {   /* (its last two bytes were spare) */
        flr6_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == SET_LEN_5 && set.magic == SET_MAGIC_6) {
        flr7_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == SET_LEN_7 && set.magic == SET_MAGIC_7) {
        flr8_defaults();
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    } else if (n == (int)sizeof set && set.magic == SET_MAGIC_8) {
        flr8_defaults();
        set.magic = SET_MAGIC;
    }
    if (old && set.magic == SET_MAGIC && set.prog && set.prog + 1u < NPROGS)
        set.prog++;
    if (n != (int)sizeof set || set.magic != SET_MAGIC ||
        set.weather >= W_N || set.root > 11u || set.scale >= NSCALES || set.rhythm >= R_N || set.octave < -2 ||
        set.octave > 2 || set.bpm < BPM_MIN || set.bpm > BPM_MAX || set.amount > 100u || set.wind > 100u ||
        set.space > 100u || set.bells > 100u || set.steps > 100u || set.chimes > 100u || set.prog >= NPROGS ||
        set.change >= NCHANGES || set.setting >= NSETTINGS || set.tod > TOD_AUTO ||
        (set.split && (set.split < 4u || set.split > 19u)) || set.latch > 3u || set.bass >= NBASS || set.snow_bass > 1u ||
        set.lvl_lead > 100u || set.lvl_bass > 100u || set.lvl_snow > 100u || set.vel > 100u || set.drone >= NDRONES ||
        set.drone_lvl > 100u || set.lead >= NLEADS || set.loop_bars > LOOP_AUTO || set.loop_q >= NLOOP_Q || set.loop_lvl > 100u ||
        set.loop_click > 100u || set.loop_count >= NLOOP_COUNT || set.sh_att > 100u || set.sh_dec > 100u ||
        set.sh_tone > 100u || set.sh_apply >= NAPPLY || set.lfo_rate >= NLFO_RATES || set.lfo_depth > 100u ||
        set.lfo_target >= LFO_T_N || set.lfo_wave >= LFO_W_N || set.lock >= NLOCKS)
        return 0;
    return 1;
}

static void settings_load(void)
{
    if (!settings_take(plat_store_load(OBJ_SETTINGS, &set, sizeof set)))
        settings_defaults();
}

void app_init(void)
{
    eng_init(reverb_buf);
    eng_set_clock(plat_ticks24);           /* (the load by part: HOME on the sky page) */
    loop_init();
    sky_init(0x9E3779B9u);
    settings_load();
    engine_settings();
}

static volatile uint8_t keys_drop;

void app_panic(void)
{
    eng_panic();
    keys_drop = 1;
    midi_flush_req = 1;
}

/* --------------------------------------------------------------------- UI --- */
#define FILTER_STEPS 20                  /* SELECT's detents from open to either end */
#define PUSH_HOLD_MS 300u                /* a gust by hand holds this long after its last turn up, */
#define PUSH_FALL 0.5f                   /* then dies away at this much a second */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t key_note[NKEYS];             /* the note each sounding key started (its off, whatever the octave since) */
    uint8_t key_vel[NKEYS];              /* the velocity it was pressed at (to sound again after a change) */
    uint8_t key_part[NKEYS];             /* and its part, PART_LEAD or PART_BASS (whatever the split since) */
    uint8_t key_chord[NKEYS];            /* and the chord it plays on that note (ENG_CHORD, 0: the note alone) */
    uint32_t sounding;                   /* the keys whose notes sound: held, or let go and latched */
    uint32_t ev_keys, st_keys;           /* held: the sensed keys by their events, the rest by their state */
    uint8_t page, hdr_dirty, ftr_dirty;
    uint32_t wind_turn_t;                /* WIND's last detent */
    uint32_t turned_at[4];
    uint32_t last_ms, frame;
    int8_t hdr_chord;                    /* the chord the header shows */
    uint32_t frame_max_t24;              /* the slowest app_frame since HOME last said it, plat_ticks24's ticks */
    int8_t filter;                       /* SELECT: the instruments' filter, -FILTER_STEPS (low-pass shut) .. + (high-pass) */
    float push;                          /* ALGO: a gust by hand, 0..1 */
    uint32_t push_t;                     /* its last turn up */
} ui;

/* the looper (SEQ's pages, REC): the keys' notes as events, their times in the engine's clock (steps x 4096) from the
 * loop's start, played again from the main loop as the clock passes them (input() runs between frames too, so a block
 * or so late, as the keys are). Four patterns, one playing; SAVE keeps the four as a set (save_*) */
#define LOOP_EVENTS 512                  /* ons and offs: 256 notes */
#define LOOP_VOICES 16                   /* the loop's notes sounding at once */
#define LOOP_MIN_Q12 1024                /* a quarter step: the shortest note it keeps (a tap shorter is lengthened) */
#define BAR_Q12 (16 << 12)
#define BEAT_Q12 (4 << 12)
enum { LP_EMPTY, LP_ARMED, LP_COUNT, LP_REC, LP_PLAY, LP_DUB };   /* (COUNT: the count-in, before a take) */
static const char *const LOOP_STATE_NAME[6] = {"", "REC READY", "COUNT-IN", "REC", "LOOP", "DUB"};
typedef struct {
    int32_t t;                           /* 0 .. len - 1 */
    uint16_t pair;                       /* an on: its own index; an off: its on's */
    uint8_t note, vel, kc, off;
    uint8_t chord;                       /* the chord on the note (ENG_CHORD, 0: none) */
    uint8_t skip;                        /* an on recorded ahead of the playing place: not played this time round */
    uint8_t open;                        /* an on whose key is still down (its off not recorded yet): not played */
} loop_ev_t;
static loop_ev_t loop_pool[NPATS][LOOP_EVENTS] PLAT_POOL;   /* the patterns' events */
static struct {
    loop_ev_t *ev;                       /* the playing pattern's (loop_pool[pat]) */
    uint32_t n, notes;                   /* events; of them, ons */
    uint8_t state, full_said, cut;       /* cut: a take ended by REC after the bar line it ends at */
    uint32_t t0;                         /* the clock at the loop's start this time round */
    int32_t len;                         /* its length, a whole number of bars */
    int32_t last;                        /* the place played up to (-1: none yet, the start's events to come) */
    int16_t key_on[NKEYS];               /* the on event each key's note recorded, -1: none */
    uint32_t key_at[NKEYS];              /* the clock where that on was put (quantized) */
    int32_t key_shift[NKEYS];            /* how far quantizing moved it */
    struct {
        uint8_t note, on, chord;
        uint16_t pair;
    } v[LOOP_VOICES];
    uint32_t played;                     /* (for the host's checks: the loop's notes started, ever) */
    uint8_t pat, next;                   /* the pattern playing, and the one to play next (pat: none queued) */
    struct {
        uint32_t n, notes;
        int32_t len;
    } keep[NPATS];                       /* the other patterns' (the playing one's are n, notes, len above) */
    uint32_t click_step;                 /* the step the metronome's last tick was set for */
    uint32_t clicks;                     /* (for the host's checks: ticks set since REC last started a take) */
} loop;

/* SAVE's screen: the settings (row 0), or the looper's four patterns as one of APP_SETS sets (rows 1..), each pattern
 * a store object (OBJ_PAT0 + set x APP_SET_PATS + pattern): a head, then its notes, each an on and how long it lasts
 * (its pair's off; a note still held is left out), in 256ths of a step (32 bars fit 16 bits). The first pattern's
 * object also keeps the settings as they were (the head's set_len bytes after the notes: the settings record, carried
 * over by settings_take when it loads; 0: none, a set from before), and its head the set's name (NAME) */
#define PAT_MAGIC 0x32504C46u            /* "FLP2" */
#define PAT_MAGIC_1 0x31504C46u          /* "FLP1": a head of PAT_HEAD_1 bytes, no name (carried over as read) */
#define PAT_HEAD_1 8u
#define PAT_NOTES (LOOP_EVENTS / 2)
#define SET_NAME 12                      /* a set's name: upper case, at most this many characters */
typedef struct {
    uint32_t magic;
    uint8_t bars, set_len;               /* bars: its length (0: empty); the settings' bytes after the notes */
    uint16_t notes;
    char name[SET_NAME];                 /* the first pattern's: the set's name, 0-padded (all 0: none) */
} pat_head_t;
typedef struct {
    uint16_t t, len;                     /* 256ths of a step */
    uint8_t note, vel, kc, chord;
} pat_note_t;
typedef struct {
    pat_head_t h;
    pat_note_t n[PAT_NOTES];
    uint8_t room[sizeof(settings_t)];    /* (the settings, after the last note however many there are) */
} pat_rec_t;
_Static_assert(sizeof(settings_t) < 256u, "the settings' length fits the head's byte");
_Static_assert(sizeof(pat_rec_t) <= PLAT_STORE_MAX, "a pattern fits a store object");
_Static_assert(OBJ_NOBJ - OBJ_PAT0 == APP_SETS * APP_SET_PATS, "app.h: an object for each set's pattern");
_Static_assert(LOOP_AUTO_BARS * (BAR_Q12 >> 8) <= 65536, "a pattern's times fit 16 bits");
static pat_rec_t pat_rec PLAT_POOL;
enum { SV_ASK_NONE, SV_ASK_REPLACE, SV_ASK_DELETE, SV_ASK_LOAD };
#define SV_ASK_MS 3000u                  /* a question waits this long for its answer, */
#define SV_ASK_MIN_MS 400u               /* which comes from a second turn or press, not the same one going on */
static struct {
    uint8_t on, row;                     /* the screen up; the row picked: 0 the settings, 1.. a set */
    uint8_t ask, ask_row;                /* a question waiting (SV_ASK_*), about that row */
    uint32_t ask_t;
    uint8_t cur;                         /* the set last saved or loaded (0: none) */
    uint8_t hush_k;                      /* a knob that closed the screen: its turn going on is not the page's */
    uint32_t hush_until;
    uint8_t bars[APP_SETS][APP_SET_PATS];   /* each set's patterns' lengths as saved (0: empty), */
    uint16_t notes[APP_SETS][APP_SET_PATS];   /* and their notes */
    char names[APP_SETS][SET_NAME + 1];  /* and its name ("": none) */
} sv;

/* NAME, over SAVE's screen: a set's name typed with the keys (they play nothing meanwhile). The white keys type
 * letters in pairs by multi-tap (a second tap of the same key within NM_TAP_MS the pair's next; digits and signs on
 * the last three), or one digit or sign each with D#; the black keys by name: F# and A# the cursor, G# a space, C#
 * deletes the one before the cursor, D# letters or numbers. K1 the cursor, K2 the character at it, K3 a random name.
 * SAVE writes, HOME goes back. (Felucca's NAME keys letters to the keys so; docs/SOURCES.md #10) */
#define NM_TAP_MS 800u
static const char NM_CHARS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.'&!?";
static const char *const NM_ABC[16] = {"AB", "CD", "EF", "GH", "IJ", "KL", "MN", "OP",
                                       "QR", "ST", "UV", "WX", "YZ", "1234", "5678", "90-."};
static const char NM_NUM[17] = "1234567890-.'&!?";
static const char *const NM_ADJ[16] = {"QUIET", "PALE", "SOFT", "DEEP", "STILL", "SILVER", "FROSTY", "HUSHED",
                                       "NORTH", "WHITE", "BLUE", "LATE", "SLOW", "FIRST", "LAST", "WINTER"};
static const char *const NM_NOUN[16] = {"DRIFT", "FROST", "PINES", "SNOW", "GLOW", "HUSH", "NIGHT", "FLAKE",
                                        "CABIN", "STARS", "DUSK", "DAWN", "SLEET", "ICE", "LIGHT", "EAVES"};
static const char *const KNOB_NAME[4] = {"CURSOR", "LETTER", "RANDOM", ""};
static struct {
    uint8_t on, rename, set;             /* up; renaming a set (0: naming one being saved); which (0..) */
    uint8_t len, cur, num;               /* the name's length, the cursor (0..len), D#'s numbers */
    uint8_t tap_key, tap_i;              /* the last white key tapped (0xFF: none) and its pair's character */
    uint32_t tap_t, rnd;
    char buf[SET_NAME + 1];
} nm;

static sky_cfg_t cfg_now(void)
{
    sky_cfg_t c;
    c.weather = set.weather;
    c.root = set.root;
    c.scale = set.scale;
    c.rhythm = set.rhythm;
    c.playing = playing;
    c.bpm = (float)set.bpm;
    c.amount = (float)set.amount / 100.0f;
    c.wind = (float)set.wind / 100.0f;
    c.bells = (float)set.bells / 100.0f;
    c.push = ui.push;
    c.steps = (float)set.steps / 100.0f;
    c.chimes = (float)set.chimes / 100.0f;
    c.prog = set.prog;
    c.change = set.change;
    c.root_bass = 0.75f;                 /* (velocity 65: under the landings) */
    c.bass = set.bass;
    return c;
}

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

/* the render's parts as whole percent of a block's time (HOME on the sky page): where the load goes */
static void say_load(void)
{
    static const char *const PART[PR_N] = {"VOICES ", " BELLS ", " DRONE ", " MUFFLE ", " AIR ", " REVERB ", " CLIP ", " ENGINE "};
    uint32_t prof[PR_N], i, budget = PLAT_TICKS_PER_US * 1000000u / ENG_SR * APP_BLOCK;   /* ticks a block */
    char t[120], x[12];
    eng_stats_t st;
    eng_get_prof(prof);
    eng_get_stats(&st);
    t[0] = 0;
    text_cat(t, "LOAD. ");
    for (i = 0; i < PR_N; i++) {
        text_cat(t, PART[i]);
        int_text((int32_t)((prof[i] * 100u + budget / 2u) / budget), x);
        text_cat(t, x);
    }
    text_cat(t, " NOTES ");
    int_text((int32_t)st.active, x);
    text_cat(t, x);
    ann_say(t, 0, 0);                      /* (the screen reader only: too long for the header) */
}

static void pct_text(uint32_t v, char *b, int off_at_zero)
{
    if (off_at_zero && v == 0u) {
        b[0] = 0;
        text_cat(b, "OFF");
        return;
    }
    int_text((int32_t)v, b);
    text_cat(b, "%");
}

static void wind_text(char *b)           /* the stop's name, a mark when between stops */
{
    uint32_t s = (set.wind + 12u) / 25u;
    b[0] = 0;
    text_cat(b, WIND_STOP_NAME[s < NWIND_STOPS ? s : NWIND_STOPS - 1u]);
    if (set.wind % 25u)
        text_cat(b, set.wind % 25u < 13u ? "+" : "-");
}

static int set_used(uint32_t i)          /* set i (0..) holds a pattern */
{
    uint32_t p;
    for (p = 0; p < APP_SET_PATS; p++)
        if (sv.bars[i % APP_SETS][p])
            return 1;
    return 0;
}

static const char *knob_name(uint32_t k)   /* K1..K4's name on the page now */
{
    if (sv.on)
        return nm.on ? KNOB_NAME[k & 3u] : KNOB_SAVE[k & 3u];
    return ui.page == PAGE_SKY    ? KNOB_SKY[k & 3u]
           : ui.page == PAGE_PERC ? KNOB_PERC[k & 3u]
           : ui.page == PAGE_KEY  ? KNOB_KEY[k & 3u]
           : ui.page == PAGE_EDIT ? KNOB_EDIT[k & 3u]
           : ui.page == PAGE_LEVELS ? KNOB_LEVELS[k & 3u]
           : ui.page == PAGE_LEAD ? KNOB_LEAD[k & 3u]
           : ui.page == PAGE_SEQ  ? KNOB_SEQ[k & 3u]
           : ui.page == PAGE_SEQ2 ? KNOB_SEQ2[k & 3u]
           : ui.page == PAGE_SHAPE ? KNOB_SHAPE[k & 3u]
           : ui.page == PAGE_LFO  ? KNOB_LFO[k & 3u]
           : ui.page == PAGE_KEY2 ? KNOB_KEY2[k & 3u]
                                  : KNOB_SCENE[k & 3u];
}

static void knob_value(uint32_t k, char *b)   /* the value K1..K4 shows on the page now */
{
    b[0] = 0;
    if (nm.on) {                             /* NAME: the cursor of the length, the character at the cursor */
        if (k == 0u) {
            char x[4];
            int_text(nm.cur, b);
            text_cat(b, "/");
            int_text(nm.len, x);
            text_cat(b, x);
        } else if (k == 1u) {
            char x[2];
            x[0] = nm.cur < nm.len ? nm.buf[nm.cur] : 0;
            x[1] = 0;
            text_cat(b, nm.cur >= nm.len ? "END" : x[0] == ' ' ? "SPACE" : x);
        } else if (k == 2u) {
            text_cat(b, "TURN");
        }
    } else if (sv.on) {                      /* SAVE's screen: the row, and whether there is a set to load or delete */
        if (k == 0u) {
            if (sv.row) {
                text_cat(b, "SET ");
                int_text(sv.row, b + 4);
            } else {
                text_cat(b, "SETTINGS");
            }
        } else if (k < 3u) {
            text_cat(b, sv.row && set_used(sv.row - 1u) ? "TURN" : "-");
        }
    } else if (ui.page == PAGE_SKY) {
        if (k == 0u) {
            int_text(set.bpm, b);
            text_cat(b, " BPM");
        } else if (k == 1u) {
            pct_text(set.amount, b, 0);
        } else if (k == 2u) {
            wind_text(b);
        } else {
            pct_text(set.space, b, 0);
        }
    } else if (ui.page == PAGE_EDIT) {
        if (k == 0u) {
            if (set.split) {                 /* the first key of the lead, as at octave 0 */
                char o[4];
                text_cat(b, ROOT_NAME[(53u + set.split) % 12u]);
                int_text((int32_t)((53u + set.split) / 12u) - 1, o);
                text_cat(b, o);
            } else {
                text_cat(b, "OFF");
            }
        } else if (k == 1u) {
            text_cat(b, LATCH_NAME[set.latch & 3u]);
        } else if (k == 2u) {
            text_cat(b, BASS_NAME[set.bass % NBASS]);
        } else {
            text_cat(b, set.snow_bass ? "BASS" : "LEAD");
        }
    } else if (ui.page == PAGE_LEVELS) {
        if (k == 3u && !set.vel)
            text_cat(b, "FIXED");
        else
            pct_text(k == 0u ? set.lvl_lead : k == 1u ? set.lvl_bass : k == 2u ? set.lvl_snow : set.vel, b, k < 3u);
    } else if (ui.page == PAGE_SCENE) {
        if (k == 0u)
            text_cat(b, SETTING_NAME[set.setting]);
        else if (k == 1u)
            text_cat(b, TOD_NAME[set.tod % (NTODS + 1)]);
        else if (k == 2u)
            text_cat(b, DRONE_NAME[set.drone % NDRONES]);
        else
            pct_text(set.drone_lvl, b, 1);
    } else if (ui.page == PAGE_LEAD) {
        if (k == 0u)
            text_cat(b, LEAD_NAME[set.lead % NLEADS]);
    } else if (ui.page == PAGE_KEY2) {
        if (k == 0u)
            text_cat(b, LOCK_NAME[set.lock % NLOCKS]);
    } else if (ui.page == PAGE_SEQ) {
        if (k == 0u) {                       /* the pattern, the one queued after it, or EMPTY */
            char x[4];
            int_text(loop.pat + 1, b);
            if (loop.next != loop.pat) {
                text_cat(b, " > ");
                int_text(loop.next + 1, x);
                text_cat(b, x);
            } else if (loop.state == LP_EMPTY) {
                text_cat(b, " EMPTY");
            }
        } else if (k == 1u) {
            if (set.loop_bars >= LOOP_AUTO) {
                text_cat(b, "AUTO");
            } else {
                int_text(LOOP_BARS[set.loop_bars & 3u], b);
                text_cat(b, set.loop_bars ? " BARS" : " BAR");
            }
        } else if (k == 2u) {
            text_cat(b, LOOP_Q_NAME[set.loop_q % NLOOP_Q]);
        } else {
            if (set.loop_lvl)
                pct_text(set.loop_lvl, b, 0);
            else
                text_cat(b, "MUTE");
        }
    } else if (ui.page == PAGE_SHAPE) {
        if (k == 0u) {                       /* the attack: OFF (as voiced), ms, or s to a tenth */
            uint32_t ms = (uint32_t)(shape_att() * 1000.0f + 0.5f);
            if (!set.sh_att) {
                text_cat(b, "OFF");
            } else if (ms < 1000u) {
                int_text((int32_t)ms, b);
                text_cat(b, " MS");
            } else {
                char x[4];
                int_text((int32_t)(ms / 1000u), b);
                x[0] = '.';
                x[1] = (char)('0' + ms / 100u % 10u);
                x[2] = 0;
                text_cat(b, x);
                text_cat(b, " S");
            }
        } else if (k == 1u || k == 2u) {     /* DECAY x its times, TONE x the brightness: NORMAL at 50 */
            uint32_t v = k == 1u ? set.sh_dec : set.sh_tone, h = (uint32_t)(shape_mul(v) * 100.0f + 0.5f);
            char x[4];
            if (v == 50u) {
                text_cat(b, "NORMAL");
            } else {
                int_text((int32_t)(h / 100u), b);
                x[0] = '.';
                x[1] = (char)('0' + h / 10u % 10u);
                x[2] = (char)('0' + h % 10u);
                x[3] = 0;
                text_cat(b, x);
                text_cat(b, "X");               /* (TONE: under 1 darker, over it brighter) */
            }
        } else {
            text_cat(b, APPLY_NAME[set.sh_apply % NAPPLY]);
        }
    } else if (ui.page == PAGE_LFO) {
        if (k == 0u)
            text_cat(b, LFO_RATE_NAME[set.lfo_rate % NLFO_RATES]);
        else if (k == 1u)
            pct_text(set.lfo_depth, b, 1);
        else if (k == 2u)
            text_cat(b, LFO_TARGET_NAME[set.lfo_target % LFO_T_N]);
        else
            text_cat(b, LFO_WAVE_NAME[set.lfo_wave % LFO_W_N]);
    } else if (ui.page == PAGE_SEQ2) {
        if (k == 0u) {
            pct_text(set.loop_click, b, 1);
        } else if (k == 1u) {
            if (set.loop_count) {
                int_text(LOOP_COUNT[set.loop_count % NLOOP_COUNT], b);
                text_cat(b, " BEATS");
            } else {
                text_cat(b, "OFF");
            }
        } else if (k == 2u) {
            if (loop.state == LP_EMPTY || loop.state == LP_ARMED || loop.state == LP_COUNT) {
                text_cat(b, loop.state == LP_EMPTY ? "EMPTY" : "READY");
            } else {
                int_text((int32_t)loop.notes, b);
                text_cat(b, loop.notes == 1u ? " NOTE" : " NOTES");
            }
        }
    } else if (ui.page == PAGE_KEY) {
        if (k == 0u) {
            text_cat(b, ROOT_NAME[set.root]);
        } else if (k == 1u) {
            text_cat(b, text_w(&FONT_XS, SCALE_NAME[set.scale]) <= 54 ? SCALE_NAME[set.scale] : SCALE_SHORT[set.scale]);
        } else if (k == 2u) {
            text_cat(b, PROG_NAME[set.prog]);
        } else {
            int_text(CHANGE_BARS[set.change], b);
            text_cat(b, set.change ? " BARS" : " BAR");
        }
    } else {
        if (k == 0u)
            pct_text(set.bells, b, 1);
        else if (k == 1u)
            text_cat(b, RHYTHM_NAME[set.rhythm % R_N]);
        else if (k == 2u)
            pct_text(set.steps, b, 1);
        else
            pct_text(set.chimes, b, 1);
    }
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.hdr_dirty = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void speak(void)                  /* a screen reader that starts listening hears the whole screen */
{
    char t[200], v[24];
    uint32_t k;
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, WEATHER_NAME[set.weather]);
        text_cat(t, playing ? ". PLAYING. " : ". STOPPED. ");
        text_cat(t, ROOT_NAME[set.root]);
        text_cat(t, " ");
        text_cat(t, SCALE_NAME[set.scale]);
        if (SKY.chord >= 0 && playing) {
            text_cat(t, ". CHORD ");
            text_cat(t, CHORD_NAME[SKY.chord]);
        }
        for (k = 0; k < 4u; k++) {
            if (!knob_name(k)[0])           /* (a page with fewer than four knobs) */
                continue;
            text_cat(t, ". ");
            text_cat(t, knob_name(k));
            text_cat(t, " ");
            knob_value(k, v);
            text_cat(t, v);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void dirty(void)
{
    set_dirty = 1;
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

static uint8_t step_u8(uint32_t v, int32_t d, int32_t lo, int32_t hi) { return (uint8_t)clamp((int32_t)v + d, lo, hi); }

static void keys_release_all(void);
static void key_stop(uint32_t k);
static void keys_sensing(void);
static void keys_unlatch(void);
static void loop_clear(void);
static void loop_silence(void);
static void loop_pick(int32_t e);

static void knob_turn(uint32_t k, int32_t e)
{
    char t[24];
    ui.turned_at[k] = plat_ms();
    if (ui.page == PAGE_SKY) {
        if (k == 0u) {
            set.bpm = step_u8(set.bpm, e, BPM_MIN, BPM_MAX);
            post_param(P_SPS, sky_sps((float)set.bpm));
        } else if (k == 1u) {
            set.amount = step_u8(set.amount, 2 * e, 0, 100);
        } else if (k == 2u) {
            /* WIND rests on its named stops: a turn that reaches one stays there while the knob keeps turning, and
             * moves on from a turn after a pause (OFFWORLD's named stops, docs/SOURCES.md #4) */
            uint32_t now = plat_ms();
            int32_t d = e > 0 ? 1 : -1, n = e > 0 ? e : -e;
            int resting = set.wind % 25u == 0u && now - ui.wind_turn_t < 250u;
            ui.wind_turn_t = now;
            while (n-- && !resting) {
                set.wind = (uint8_t)clamp((int32_t)set.wind + 5 * d, 0, 100);
                resting = set.wind % 25u == 0u;
            }
        } else {
            set.space = step_u8(set.space, 2 * e, 0, 100);
            post_param(P_SPACE, (float)set.space / 100.0f);
        }
    } else if (ui.page == PAGE_EDIT) {
        if (k == 0u) {                       /* OFF, then A3 .. C5 */
            int32_t i = set.split ? (int32_t)set.split - 3 : 0;
            i = clamp(i + e, 0, 16);
            set.split = (uint8_t)(i ? i + 3 : 0);
            keys_release_all();
        } else if (k == 1u) {
            set.latch = (uint8_t)clamp((int32_t)set.latch + e, 0, 3);
            keys_unlatch();
        } else if (k == 2u) {
            set.bass = (uint8_t)clamp((int32_t)set.bass + e, 0, NBASS - 1);
            keys_release_all();
        } else {
            set.snow_bass = (uint8_t)clamp((int32_t)set.snow_bass + e, 0, 1);
        }
    } else if (ui.page == PAGE_LEVELS) {
        uint8_t *lv = k == 0u ? &set.lvl_lead : k == 1u ? &set.lvl_bass : k == 2u ? &set.lvl_snow : &set.vel;
        *lv = step_u8(*lv, 2 * e, 0, 100);
        post_levels();
        if (k == 3u)
            keys_sensing();
    } else if (ui.page == PAGE_SCENE) {
        if (k == 0u)
            set.setting = (uint8_t)(((int32_t)set.setting + e % NSETTINGS + NSETTINGS) % NSETTINGS);
        else if (k == 1u)
            set.tod = (uint8_t)(((int32_t)set.tod + e % (NTODS + 1) + NTODS + 1) % (NTODS + 1));   /* (AUTO last) */
        else if (k == 2u) {
            set.drone = (uint8_t)clamp((int32_t)set.drone + e, 0, NDRONES - 1);
            post_param(P_DRONE, (float)set.drone);
        } else {
            set.drone_lvl = step_u8(set.drone_lvl, 2 * e, 0, 100);
        }
    } else if (ui.page == PAGE_SEQ) {
        if (k == 0u) {                       /* PATTERN: not a setting (loop_pick says what it did) */
            loop_pick(e);
            return;
        } else if (k == 1u) {                /* (the next take's length: a loop recorded keeps its own) */
            set.loop_bars = (uint8_t)clamp((int32_t)set.loop_bars + e, 0, (int32_t)LOOP_AUTO);
        } else if (k == 2u) {
            set.loop_q = (uint8_t)clamp((int32_t)set.loop_q + e, 0, NLOOP_Q - 1);
        } else {
            set.loop_lvl = step_u8(set.loop_lvl, 5 * e, 0, 100);
            if (!set.loop_lvl)
                loop_silence();
        }
    } else if (ui.page == PAGE_SHAPE) {
        if (k == 0u)
            set.sh_att = step_u8(set.sh_att, 2 * e, 0, 100);
        else if (k == 1u)
            set.sh_dec = step_u8(set.sh_dec, 2 * e, 0, 100);
        else if (k == 2u)
            set.sh_tone = step_u8(set.sh_tone, 2 * e, 0, 100);
        else
            set.sh_apply = (uint8_t)clamp((int32_t)set.sh_apply + e, 0, NAPPLY - 1);
        shape_post();
    } else if (ui.page == PAGE_LFO) {
        if (k == 0u)
            set.lfo_rate = (uint8_t)clamp((int32_t)set.lfo_rate + e, 0, NLFO_RATES - 1);
        else if (k == 1u)
            set.lfo_depth = step_u8(set.lfo_depth, 5 * e, 0, 100);
        else if (k == 2u)
            set.lfo_target = (uint8_t)clamp((int32_t)set.lfo_target + e, 0, LFO_T_N - 1);
        else
            set.lfo_wave = (uint8_t)clamp((int32_t)set.lfo_wave + e, 0, LFO_W_N - 1);
        shape_post();
    } else if (ui.page == PAGE_SEQ2) {
        if (k == 0u) {
            set.loop_click = step_u8(set.loop_click, 5 * e, 0, 100);
        } else if (k == 1u) {
            set.loop_count = (uint8_t)clamp((int32_t)set.loop_count + e, 0, NLOOP_COUNT - 1);
        } else if (k == 2u) {                /* CLEAR: any turn, the pattern playing */
            int had = loop.state != LP_EMPTY;
            char x[16];
            loop_clear();
            ui.hdr_dirty = ui.ftr_dirty = 1;
            x[0] = 0;
            text_cat(x, "PATTERN ");
            int_text(loop.pat + 1, x + 8);
            app_say(x, had ? "CLEARED" : "EMPTY");
            return;
        } else {
            return;                          /* (K4: nothing on this page) */
        }
    } else if (ui.page == PAGE_LEAD) {
        if (k != 0u)
            return;                          /* (K2..K4: nothing on this page yet) */
        set.lead = (uint8_t)clamp((int32_t)set.lead + e, 0, NLEADS - 1);
        keys_release_all();                  /* (keys still held sound again in the new sound) */
    } else if (ui.page == PAGE_KEY2) {
        if (k != 0u)
            return;                          /* (K2..K4: nothing on this page yet) */
        set.lock = (uint8_t)clamp((int32_t)set.lock + e, 0, NLOCKS - 1);
        keys_release_all();                  /* (keys still held sound again, on their new notes) */
    } else if (ui.page == PAGE_KEY) {
        if (k == 0u) {
            set.root = (uint8_t)(((int32_t)set.root + e % 12 + 12) % 12);
        } else if (k == 1u) {
            set.scale = (uint8_t)(((int32_t)set.scale + e % NSCALES + NSCALES) % NSCALES);
        } else if (k == 2u) {
            set.prog = (uint8_t)clamp((int32_t)set.prog + e, 0, NPROGS - 1);
        } else {
            set.change = (uint8_t)clamp((int32_t)set.change + e, 0, NCHANGES - 1);
        }
        if (k < 2u && set.lock != LOCK_OFF)  /* (SCALE LOCK: held keys go on, on their new notes) */
            keys_release_all();
        if (k == 1u) {                       /* (the footer's column shows the short name: the whole one is said) */
            dirty();
            app_say("SCALE", SCALE_NAME[set.scale]);
            return;
        }
    } else {
        if (k == 0u) {
            set.bells = step_u8(set.bells, 5 * e, 0, 100);
            post_param(P_BELLS, (float)set.bells / 100.0f);
        } else if (k == 1u) {
            set.rhythm = (uint8_t)(((int32_t)set.rhythm + e % R_N + R_N) % R_N);
        } else if (k == 2u) {
            set.steps = step_u8(set.steps, 5 * e, 0, 100);
            post_param(P_STEPS, (float)set.steps / 100.0f);
        } else {
            set.chimes = step_u8(set.chimes, 5 * e, 0, 100);
        }
    }
    dirty();
    knob_value(k, t);
    app_say(knob_name(k), t);
}

/* -------------------------------------------------------------- the looper --- */
/* REC: from empty it waits for the first key (REC READY), and the take starts on the beat nearest it; with a COUNT-IN
 * it counts that many beats from the next one instead, and the take starts after them. It runs LENGTH bars (REC again:
 * it ends at the bar line), then loops. While it loops REC overdubs, and again stops overdubbing. The metronome ticks
 * on the beats while it waits, counts in, records or overdubs.
 * It plays while the snowfall does: PLAY off silences it, PLAY on starts it again from its top. Each note's on and off
 * are a pair: an off ends only the note its own on started, so a note started again by another on is never cut, and
 * a key still down when a take ends gets its off there. Offs before ons at the same place */
static void loop_post(uint32_t type, uint32_t note, uint32_t vel, uint32_t kc, uint32_t d)
{
    eng_ev_t e = {0};
    e.d = (uint8_t)d;
    e.type = (uint8_t)type;
    e.a = (uint8_t)note;
    e.b = (uint8_t)vel;
    e.c = (uint8_t)kc;
    e.step = ENG_NOW;
    e.f = 0.0f;
    eng_post(&e);
}

static void loop_silence(void)           /* the loop's notes ended (it keeps its events) */
{
    uint32_t i;
    for (i = 0; i < LOOP_VOICES; i++)
        if (loop.v[i].on) {
            loop_post(EV_LOOP_OFF, loop.v[i].note, 0, 0, 0);
            midi_chord(MIDI_CH_LOOP, loop.v[i].note, loop.v[i].chord, 0);
            loop.v[i].on = 0;
        }
}

static void loop_clear(void)            /* the pattern playing emptied */
{
    uint32_t k;
    loop_silence();
    loop.state = LP_EMPTY;
    loop.n = loop.notes = 0;
    loop.full_said = 0;
    for (k = 0; k < NKEYS; k++)
        loop.key_on[k] = -1;
}

static void loop_init(void)              /* boot: four empty patterns, the first playing */
{
    uint32_t p;
    for (p = 0; p < NPATS; p++)
        loop.keep[p].n = loop.keep[p].notes = 0, loop.keep[p].len = 0;
    loop.ev = loop_pool[0];
    loop.pat = loop.next = 0;
    loop_clear();
}

static void loop_park(void)              /* the pattern playing kept as it is, to play another */
{
    loop.keep[loop.pat].n = loop.n;
    loop.keep[loop.pat].notes = loop.notes;
    loop.keep[loop.pat].len = loop.len;
}

static void loop_take(uint32_t p)        /* pattern p the one playing (stopped: the caller sets its state) */
{
    uint32_t i;
    loop.pat = loop.next = (uint8_t)p;
    loop.ev = loop_pool[p];
    loop.n = loop.keep[p].n;
    loop.notes = loop.keep[p].notes;
    loop.len = loop.keep[p].len;
    loop.cut = loop.full_said = 0;
    for (i = 0; i < loop.n; i++)         /* (what was left out last time round, or held: played this time) */
        loop.ev[i].skip = loop.ev[i].open = 0;
    for (i = 0; i < NKEYS; i++)
        loop.key_on[i] = -1;
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

static void loop_say_pat(const char *what)
{
    char x[16];
    x[0] = 0;
    text_cat(x, "PATTERN ");
    int_text(loop.next + 1, x + 8);
    app_say(x, what);
}

static int32_t loop_wrap(int32_t t) { return ((t % loop.len) + loop.len) % loop.len; }

static int loop_recording(void) { return loop.state == LP_REC || loop.state == LP_DUB; }

/* the metronome's states: waiting for the first note, counting in, recording, overdubbing (and the snowfall on) */
static int loop_ticking(void) { return playing && loop.state != LP_EMPTY && loop.state != LP_PLAY; }

/* where the beats are: the take's start (waiting for the first note: the clock's own beats, the start's too) */
static uint32_t loop_beat_ref(void) { return loop.state == LP_ARMED ? 0u : loop.t0; }

static int loop_downbeat(int32_t rel)    /* the beat rel (steps x 4096 from loop_beat_ref) begins a bar: 1 */
{
    if (loop.state == LP_ARMED)          /* (no bars yet) */
        return 0;
    if (loop.state == LP_COUNT)          /* the count-in's first beat, and every fourth on */
        rel += (int32_t)LOOP_COUNT[set.loop_count % NLOOP_COUNT] * BEAT_Q12;
    return ((rel % BAR_Q12) + BAR_Q12) % BAR_Q12 == 0;
}

/* the beat now, for the lights and the header: 2 a bar's first, 1 another, 0 between (a beat's first step lit) */
static int loop_beat(void)
{
    int32_t rel, m;
    if (!loop_ticking())
        return 0;
    rel = (int32_t)(eng_clock_q12() - loop_beat_ref());
    m = ((rel % BEAT_Q12) + BEAT_Q12) % BEAT_Q12;
    if (m >= 4096)
        return 0;
    return loop_downbeat(rel - m) ? 2 : 1;
}

/* the metronome: a tick set for the next step when a beat begins there (a step ahead, as the sky's notes are) */
static void loop_click(void)
{
    uint32_t s = (eng_clock_q12() >> 12) + 1u;
    int32_t rel;
    eng_ev_t e = {0};
    if (!loop_ticking() || !set.loop_click || s == loop.click_step)
        return;
    rel = (int32_t)((s << 12) - loop_beat_ref());
    if (rel % BEAT_Q12)
        return;
    loop.click_step = s;
    e.type = EV_PERC;
    e.a = PERC_CLICK;
    e.b = (uint8_t)(1u + 126u * set.loop_click / 100u);
    e.c = (uint8_t)loop_downbeat(rel);
    e.step = s;
    e.f = 0.0f;
    eng_post(&e);
    loop.clicks++;
}

/* where the take or the loop is now, steps x 4096 from its start (0 .. len - 1); -1: nowhere (empty, waiting for the
 * first note, or stopped with the snowfall) */
static int32_t loop_place(void)
{
    int32_t el;
    if (loop.state < LP_REC || !playing)
        return -1;
    el = (int32_t)(eng_clock_q12() - loop.t0);
    if (el < 0)
        return loop.state == LP_REC ? 0 : -1;
    return el % loop.len;
}

/* REC's light: while recording, out for a moment on each beat and longer on each bar (to keep time by); while it
 * loops, a flash as each time round begins; waiting for the first note, a quick blink */
static int loop_light(void)
{
    int32_t p = loop_place();
    if (loop.state == LP_ARMED)
        return (int)(plat_ms() / 125u & 1u);
    if (loop.state == LP_COUNT)          /* out on each beat of the count-in */
        return loop_beat() == 0;
    if (p < 0)
        return 0;
    if (loop_recording())
        return p % BAR_Q12 >= BEAT_Q12 / 3 && p % BEAT_Q12 >= BEAT_Q12 / 6;
    return p < BEAT_Q12 / 3;
}

static void loop_add_off(uint32_t k, uint32_t at)   /* key k's note, recorded, ends at the clock at */
{
    int32_t i = loop.key_on[k], dur = (int32_t)(at - loop.key_at[k]);
    loop_ev_t *e;
    if (i < 0)
        return;
    loop.key_on[k] = -1;
    loop.ev[i].open = 0;
    if (dur < LOOP_MIN_Q12)
        dur = LOOP_MIN_Q12;
    if (dur > loop.len - LOOP_MIN_Q12)   /* (longer than the loop: it ends before it starts again) */
        dur = loop.len - LOOP_MIN_Q12;
    e = &loop.ev[loop.n++];              /* (room kept for it when its on was taken) */
    e->t = loop_wrap(loop.ev[i].t + dur);
    e->pair = (uint16_t)i;
    e->note = loop.ev[i].note;
    e->vel = 0;
    e->kc = loop.ev[i].kc;
    e->chord = loop.ev[i].chord;
    e->off = 1;
    e->skip = e->open = 0;
}

static void loop_close_keys(uint32_t at) /* the loop stopped (PLAY): the keys still down end there in it */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        loop_add_off(k, at);
}

static void loop_rec_go(uint32_t t0)      /* the take starts at the clock t0 */
{
    loop.t0 = t0;
    loop.len = (set.loop_bars >= LOOP_AUTO ? LOOP_AUTO_BARS : (int32_t)LOOP_BARS[set.loop_bars & 3u]) * BAR_Q12;
    loop.cut = 0;
    loop.last = -1;
    loop.n = loop.notes = 0;
    loop.state = LP_REC;
    ui.hdr_dirty = ui.ftr_dirty = 1;
    app_say("LOOP", "RECORDING");
}

static void loop_rec_on(uint32_t k, uint32_t note, uint32_t vel, uint32_t kc, uint32_t d)
{
    uint32_t now = eng_clock_q12(), q = set.loop_q == 1u ? 4096u : set.loop_q == 2u ? 8192u : 0u, j, open = 0;
    int32_t el, tq;
    loop_ev_t *e;
    if (loop.key_on[k] >= 0)             /* (its last note not ended in the loop yet: it ends here) */
        loop_add_off(k, now);
    if (loop.state == LP_ARMED)          /* the first note: the take starts on the beat nearest it */
        loop_rec_go((now + BEAT_Q12 / 2u) & ~(uint32_t)(BEAT_Q12 - 1));
    else if (loop.state == LP_COUNT && (int32_t)(now - loop.t0) >= -BEAT_Q12 / 2)   /* the count-in's last half beat: */
        loop_rec_go(loop.t0);            /* the take starts on time, this note at its start */
    if (!loop_recording())
        return;
    for (j = 0; j < NKEYS; j++)
        open += loop.key_on[j] >= 0;
    if (loop.n + 2u + open > LOOP_EVENTS) {   /* full: this note is not taken (and every off has its room) */
        if (!loop.full_said)
            app_say("LOOP", "FULL");
        loop.full_said = 1;
        return;
    }
    el = (int32_t)(now - loop.t0);
    tq = q ? (int32_t)(((el + (int32_t)q / 2) / (int32_t)q) * (int32_t)q) : el;
    if (el + (int32_t)q / 2 < 0 || tq < 0)   /* (before the start, the beat it was pulled to) */
        tq = 0;
    e = &loop.ev[loop.n];
    e->t = loop_wrap(tq);
    e->pair = (uint16_t)loop.n;
    e->note = (uint8_t)note;
    e->vel = (uint8_t)vel;
    e->kc = (uint8_t)kc;
    e->chord = (uint8_t)d;
    e->off = 0;
    e->open = 1;
    /* ahead of the place playing: not played this time round (the hands play it) */
    e->skip = (uint8_t)(loop.state == LP_REC ? tq >= loop.len : tq > loop.last);
    loop.key_on[k] = (int16_t)loop.n;
    loop.key_at[k] = loop.t0 + (uint32_t)tq;
    loop.key_shift[k] = tq - el;
    loop.n++;
    loop.notes++;
    ui.ftr_dirty |= ui.page == PAGE_SEQ;
}

static void loop_rec_off(uint32_t k)      /* (a key down when a take ended, too: its note as long as it was held) */
{
    if (loop.key_on[k] >= 0)
        loop_add_off(k, eng_clock_q12() + (uint32_t)loop.key_shift[k]);
}

static void loop_note(const loop_ev_t *e, uint32_t i)
{
    uint32_t j, slot = LOOP_VOICES, vel;
    if (e->off) {
        for (j = 0; j < LOOP_VOICES; j++)
            if (loop.v[j].on && loop.v[j].note == e->note && loop.v[j].pair == e->pair) {
                loop_post(EV_LOOP_OFF, e->note, 0, 0, 0);
                midi_chord(MIDI_CH_LOOP, e->note, loop.v[j].chord, 0);
                loop.v[j].on = 0;
            }
        return;
    }
    if (!set.loop_lvl || e->open)
        return;
    for (j = 0; j < LOOP_VOICES; j++) {
        if (loop.v[j].on && loop.v[j].note == e->note) {   /* the same note again: it starts again */
            midi_chord(MIDI_CH_LOOP, e->note, loop.v[j].chord, 0);
            slot = j;
            break;
        }
        if (!loop.v[j].on && slot == LOOP_VOICES)
            slot = j;
    }
    if (slot == LOOP_VOICES)             /* (all sounding: this one is left out, rather than one never ended) */
        return;
    vel = (uint32_t)clamp((int32_t)e->vel * (int32_t)set.loop_lvl / 100, 1, 127);
    loop_post(EV_LOOP_ON, e->note, vel, e->kc, e->chord);
    midi_chord(MIDI_CH_LOOP, e->note, e->chord, vel);
    loop.v[slot].note = e->note;
    loop.v[slot].chord = e->chord;
    loop.v[slot].pair = (uint16_t)i;
    loop.v[slot].on = 1;
    loop.played++;
}

static void loop_play(int32_t a, int32_t b)   /* the events in (a, b]: the offs, then the ons */
{
    uint32_t pass, i;
    for (pass = 0; pass < 2u; pass++)
        for (i = 0; i < loop.n; i++) {
            loop_ev_t *e = &loop.ev[i];
            if (e->off != (pass == 0u) || e->t <= a || e->t > b)
                continue;
            if (e->skip) {
                e->skip = 0;
                continue;
            }
            loop_note(e, i);
        }
}

/* at a time round's end, the pattern queued: the one playing ends (keys still down end there in it), and the next
 * plays from here, t0 already set (an empty one: the loop stops) */
static void loop_switch(void)
{
    loop_close_keys(loop.t0);
    loop_silence();
    loop_park();
    loop_take(loop.next);
    loop.state = loop.n ? LP_PLAY : LP_EMPTY;
    loop.last = -1;
    loop_say_pat(loop.n ? "PLAYING" : "EMPTY");
}

/* PATTERN turned. While the loop goes round, the pattern picked is queued, to play from the end of this time round;
 * otherwise it is the one at once (waiting for a take: the take goes into it, if it is empty) */
static void loop_pick(int32_t e)
{
    uint32_t to = (uint32_t)(((int32_t)loop.next + e % (int32_t)NPATS + (int32_t)NPATS) % (int32_t)NPATS), was;
    if (playing && loop.state >= LP_REC) {
        loop.next = (uint8_t)to;
        ui.hdr_dirty = ui.ftr_dirty = 1;
        loop_say_pat(to == loop.pat ? "STAYS" : "NEXT");
        return;
    }
    if (to == loop.pat)
        return;
    was = loop.state;
    loop_silence();
    loop_park();
    loop_take(to);
    if (loop.n) {
        loop.state = LP_PLAY;
        loop.t0 = (eng_clock_q12() + 4095u) & ~4095u;   /* (from its top, on the next step) */
        loop.last = -1;
    } else {
        loop.state = (uint8_t)(was == LP_ARMED || was == LP_COUNT ? was : LP_EMPTY);
    }
    loop_say_pat(loop.n ? "" : was == LP_ARMED || was == LP_COUNT ? "RECORDS NEXT" : "EMPTY");
}

static void loop_tick(void)              /* input(): the loop's events the clock has passed */
{
    int32_t el;
    loop_click();
    if (loop.state == LP_COUNT && playing && (int32_t)(eng_clock_q12() - loop.t0) >= 0)   /* counted in */
        loop_rec_go(loop.t0);
    if (loop.state < LP_REC || !playing)
        return;
    el = (int32_t)(eng_clock_q12() - loop.t0);
    if (el < 0 || el == loop.last)
        return;
    if (loop.state == LP_REC && el >= loop.len && loop.next != loop.pat) {   /* the take done, a pattern queued */
        int cut = loop.cut;
        loop.t0 += (uint32_t)loop.len;
        el -= loop.len;
        loop_switch();
        if (loop.state == LP_EMPTY)
            return;
        if (cut)                             /* (REC came after the bar line: from where it is now, nothing late) */
            loop.last = el < loop.len ? el : loop.len - 1;
    } else if (loop.state == LP_REC) {   /* the first time round: nothing to play yet */
        if (el < loop.len) {
            loop.last = el;
            return;
        }
        loop.state = LP_PLAY;
        loop.last = loop.len;
        ui.hdr_dirty = 1;
        if (loop.cut) {                      /* REC came after the bar line: the loop goes on from where it is now */
            uint32_t i;
            loop.cut = 0;
            loop.t0 += (uint32_t)loop.len;
            el -= loop.len;
            if (el >= loop.len)
                el = loop.len - 1;
            for (i = 0; i < loop.n; i++)     /* (what lies behind, not played late; the hands played it) */
                if (loop.ev[i].t <= el)
                    loop.ev[i].skip = 0;
            loop.last = el;
            return;
        }
    }
    while (el >= loop.len) {             /* round again (or on to the pattern queued) */
        loop_play(loop.last, loop.len - 1);
        loop.t0 += (uint32_t)loop.len;
        el -= loop.len;
        loop.last = -1;
        if (loop.next != loop.pat) {
            loop_switch();
            if (loop.state == LP_EMPTY)
                return;
        }
    }
    loop_play(loop.last, el);
    loop.last = el;
}

static void play_toggle(void);

static void loop_rec_button(void)
{
    uint32_t now = eng_clock_q12();
    if (!playing && loop.state != LP_ARMED)   /* (the loop plays with the snowfall: REC starts it) */
        play_toggle();
    switch (loop.state) {
    case LP_EMPTY:
        loop.clicks = 0;
        if (set.loop_count) {                /* the count-in from the next beat (a step ahead at least) */
            loop.t0 = ((now + 4096u + BEAT_Q12 - 1u) & ~(uint32_t)(BEAT_Q12 - 1)) +
                      (uint32_t)LOOP_COUNT[set.loop_count % NLOOP_COUNT] * BEAT_Q12;
            loop.state = LP_COUNT;
            app_say("LOOP", "COUNT-IN");
        } else {
            loop.state = LP_ARMED;
            app_say("LOOP", "PLAY TO RECORD");
        }
        break;
    case LP_ARMED:
    case LP_COUNT:
        loop.state = LP_EMPTY;
        app_say("LOOP", "OFF");
        break;
    case LP_REC: {                       /* ends at the bar line: the loop as long as the bars played. Up to a beat
                                          * after a bar line still ends there */
        int32_t el = (int32_t)(now - loop.t0), bars = el <= BEAT_Q12 ? 1 : (el - BEAT_Q12 + BAR_Q12 - 1) / BAR_Q12;
        uint32_t i;
        if (bars * BAR_Q12 < loop.len) {
            loop.cut = bars * BAR_Q12 < el;
            loop.len = bars * BAR_Q12;
            for (i = 0; i < loop.n; i++) {
                int32_t t = loop.ev[i].t;
                loop.ev[i].t = loop_wrap(t);
                if (!loop.ev[i].off && t >= loop.len)
                    loop.ev[i].skip = 1;   /* (pulled past the new end: the hands played it) */
            }
        }
        app_say("LOOP", "ENDS AT THE BAR");
        break;
    }
    case LP_PLAY:
        loop.state = LP_DUB;
        app_say("LOOP", "OVERDUB");
        break;
    default:                             /* (keys still down: their notes go into it as long as they are held) */
        loop.state = LP_PLAY;
        app_say("LOOP", "PLAYING");
        break;
    }
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

/* ---------------------------------------------------------------- the sets --- */
/* the firmware has no C library's string calls (memcpy and memset only, the compiler's): these few, ours */
static uint32_t nm_strlen(const char *t)
{
    uint32_t n = 0;
    while (t[n])
        n++;
    return n;
}
static const char *nm_strchr(const char *t, char c)   /* (as strchr: c 0 finds the end) */
{
    for (;; t++) {
        if (*t == c)
            return t;
        if (!*t)
            return 0;
    }
}
static void nm_memmove(void *dst, const void *src, uint32_t n)
{
    uint8_t *d = dst;
    const uint8_t *q = src;
    if (d < q)
        while (n--)
            *d++ = *q++;
    else
        while (n--)
            d[n] = q[n];
}
static void name_clean(char *d, const char *src)   /* a name as kept (SET_NAME, 0-padded) to text: what is not ours a space */
{
    uint32_t i, n = 0;
    for (i = 0; i < (uint32_t)SET_NAME && src[i]; i++) {
        char c = src[i];
        d[n++] = c >= 'a' && c <= 'z' ? (char)(c - 32) : nm_strchr(NM_CHARS, c) && c ? c : ' ';
    }
    while (n && d[n - 1] == ' ')
        n--;
    d[n] = 0;
}

static void save_scan(void)              /* what each set holds, and its name, from its patterns' heads */
{
    uint32_t i, p;
    pat_head_t h;
    for (i = 0; i < APP_SETS; i++) {
        sv.names[i][0] = 0;
        for (p = 0; p < APP_SET_PATS; p++) {
            uint32_t obj = OBJ_PAT0 + i * APP_SET_PATS + p;
            int ok = plat_store_head(obj, &h, PAT_HEAD_1) == (int)PAT_HEAD_1 &&
                     (h.magic == PAT_MAGIC || h.magic == PAT_MAGIC_1) && h.bars <= LOOP_AUTO_BARS && h.notes <= PAT_NOTES;
            sv.bars[i][p] = ok ? h.bars : 0u;
            sv.notes[i][p] = ok && h.bars ? h.notes : 0u;
            if (ok && p == 0u && h.magic == PAT_MAGIC && plat_store_head(obj, &h, sizeof h) == (int)sizeof h)
                name_clean(sv.names[i], h.name);
        }
    }
}

/* store object obj into pat_rec, an FLP1 record carried over to FLP2 (no name): its bytes (< 0: none) */
static int pat_read(uint32_t obj)
{
    int n = plat_store_load(obj, &pat_rec, sizeof pat_rec);
    if (n >= (int)PAT_HEAD_1 && pat_rec.h.magic == PAT_MAGIC_1) {
        if (n + (int)(sizeof pat_rec.h - PAT_HEAD_1) > (int)sizeof pat_rec)
            return -1;
        nm_memmove((uint8_t *)&pat_rec + sizeof pat_rec.h, (uint8_t *)&pat_rec + PAT_HEAD_1, (uint32_t)n - PAT_HEAD_1);
        memset(pat_rec.h.name, 0, sizeof pat_rec.h.name);
        pat_rec.h.magic = PAT_MAGIC;
        n += (int)(sizeof pat_rec.h - PAT_HEAD_1);
    }
    return n;
}

static uint32_t loop_pat_n(uint32_t p) { return p == loop.pat ? loop.n : loop.keep[p].n; }

static uint32_t pat_pack(uint32_t p, const char *name)   /* pattern p into pat_rec (the first: the set's name): its bytes */
{
    const loop_ev_t *ev = loop_pool[p];
    uint32_t n = loop_pat_n(p), i, j, k = 0;
    int32_t len = p == loop.pat ? loop.len : loop.keep[p].len;
    pat_rec.h.magic = PAT_MAGIC;
    pat_rec.h.set_len = 0;
    memset(pat_rec.h.name, 0, sizeof pat_rec.h.name);
    for (i = 0; p == 0u && i < (uint32_t)SET_NAME && name[i]; i++)
        pat_rec.h.name[i] = name[i];
    if (!n || len < BAR_Q12)
        len = 0;
    for (i = 0; len && i < n && k < PAT_NOTES; i++) {
        int32_t d = LOOP_MIN_Q12;
        if (ev[i].off || ev[i].open)
            continue;
        for (j = 0; j < n; j++)
            if (ev[j].off && ev[j].pair == i) {
                d = ((ev[j].t - ev[i].t) % len + len) % len;
                break;
            }
        pat_rec.n[k].t = (uint16_t)(ev[i].t >> 8);
        pat_rec.n[k].len = (uint16_t)((d < LOOP_MIN_Q12 ? LOOP_MIN_Q12 : d) >> 8);
        pat_rec.n[k].note = ev[i].note;
        pat_rec.n[k].vel = ev[i].vel;
        pat_rec.n[k].kc = ev[i].kc;
        pat_rec.n[k].chord = ev[i].chord;
        k++;
    }
    pat_rec.h.bars = (uint8_t)(len / BAR_Q12);
    pat_rec.h.notes = (uint16_t)k;
    k = (uint32_t)sizeof pat_rec.h + k * (uint32_t)sizeof(pat_note_t);
    if (p == 0u) {                           /* the first pattern: the settings after its notes */
        memcpy((uint8_t *)&pat_rec + k, &set, sizeof set);
        pat_rec.h.set_len = (uint8_t)sizeof set;
        k += (uint32_t)sizeof set;
    }
    return k;
}

/* pat_rec, size bytes (< 0: none), into pattern p; the settings it keeps copied to snap: their bytes (0: none) */
static int pat_unpack(uint32_t p, int size, settings_t *snap)
{
    loop_ev_t *ev = loop_pool[p];
    uint32_t k, n = 0, at = (uint32_t)sizeof pat_rec.h + pat_rec.h.notes * (uint32_t)sizeof(pat_note_t);
    int32_t len = (int32_t)pat_rec.h.bars * BAR_Q12;
    int snap_n = 0;
    if (size < (int)sizeof pat_rec.h || pat_rec.h.magic != PAT_MAGIC || pat_rec.h.bars > LOOP_AUTO_BARS ||
        pat_rec.h.notes > PAT_NOTES || pat_rec.h.set_len > sizeof(settings_t) || size != (int)(at + pat_rec.h.set_len))
        len = 0;                             /* (none, or not one of ours: empty) */
    else if (pat_rec.h.set_len && snap) {
        memcpy(snap, (const uint8_t *)&pat_rec + at, pat_rec.h.set_len);
        snap_n = pat_rec.h.set_len;
    }
    for (k = 0; len && k < pat_rec.h.notes; k++) {
        const pat_note_t *r = &pat_rec.n[k];
        int32_t t = (int32_t)r->t << 8, d = (int32_t)r->len << 8;
        if (t >= len || r->note > 127u || !r->vel || r->vel > 127u || (r->kc & 0x3Fu) >= VX_N || r->kc >> 6 >= PART_N)
            continue;
        d = d < LOOP_MIN_Q12 ? LOOP_MIN_Q12 : d > len - LOOP_MIN_Q12 ? len - LOOP_MIN_Q12 : d;
        ev[n].t = t;
        ev[n].pair = (uint16_t)n;
        ev[n].note = r->note;
        ev[n].vel = r->vel;
        ev[n].kc = r->kc;
        ev[n].chord = r->chord;
        ev[n].off = ev[n].skip = ev[n].open = 0;
        ev[n + 1u] = ev[n];
        ev[n + 1u].t = (t + d) % len;
        ev[n + 1u].vel = 0;
        ev[n + 1u].off = 1;
        n += 2u;
    }
    loop.keep[p].n = n;
    loop.keep[p].notes = n / 2u;
    loop.keep[p].len = n ? len : 0;
    return snap_n;
}

static int set_save(uint32_t i, const char *name)   /* the four patterns into set i, named: 0 = kept */
{
    uint32_t p;
    int rc = 0;
    for (p = 0; p < APP_SET_PATS; p++)
        if (plat_store_save(OBJ_PAT0 + i * APP_SET_PATS + p, &pat_rec, pat_pack(p, name)) != 0)
            rc = -1;
    save_scan();
    return rc;
}

static int set_rename(uint32_t i, const char *name)   /* set i's name alone written: 0 = kept */
{
    uint32_t j;
    int n = pat_read(OBJ_PAT0 + i * APP_SET_PATS), rc;
    if (n < (int)sizeof pat_rec.h || pat_rec.h.magic != PAT_MAGIC)
        return -1;
    memset(pat_rec.h.name, 0, sizeof pat_rec.h.name);
    for (j = 0; j < (uint32_t)SET_NAME && name[j]; j++)
        pat_rec.h.name[j] = name[j];
    rc = plat_store_save(OBJ_PAT0 + i * APP_SET_PATS, &pat_rec, (uint32_t)n);
    save_scan();
    return rc;
}

static int set_delete(uint32_t i)        /* set i emptied: each pattern a head alone */
{
    uint32_t p;
    int rc = 0;
    pat_rec.h.magic = PAT_MAGIC;
    pat_rec.h.bars = pat_rec.h.set_len = 0;
    pat_rec.h.notes = 0;
    memset(pat_rec.h.name, 0, sizeof pat_rec.h.name);
    for (p = 0; p < APP_SET_PATS; p++)
        if (plat_store_save(OBJ_PAT0 + i * APP_SET_PATS + p, &pat_rec, sizeof pat_rec.h) != 0)
            rc = -1;
    save_scan();
    return rc;
}

/* set i's patterns, the first playing (from its top, on the next step), and the settings it keeps: 1 = they were
 * (a set from before them: its notes alone) */
static int set_load(uint32_t i)
{
    uint32_t p;
    int n = 0;
    settings_t was = set, snap;
    loop_silence();
    for (p = 0; p < APP_SET_PATS; p++) {
        int got = pat_unpack(p, pat_read(OBJ_PAT0 + i * APP_SET_PATS + p), &snap);
        if (p == 0u)
            n = got;
    }
    loop_take(0);
    loop.state = loop.n ? LP_PLAY : LP_EMPTY;
    loop.t0 = (eng_clock_q12() + 4095u) & ~4095u;
    loop.last = -1;
    if (n) {                                 /* the settings as they were when it was saved (not the power-on ones) */
        memcpy(&set, &snap, (uint32_t)n);
        if (settings_take(n)) {
            engine_settings();
            keys_release_all();              /* (the weather, the split, the octave: keys held sound again as now) */
            keys_sensing();
            set_dirty = memcmp(&set, &was, sizeof set) != 0 || set_dirty;
            return 1;
        }
        set = was;                           /* (damaged: the settings as they are) */
    }
    return 0;
}

static int looper_used(void)             /* any pattern holds notes */
{
    uint32_t p;
    for (p = 0; p < NPATS; p++)
        if (loop_pat_n(p))
            return 1;
    return 0;
}

static void save_name(uint32_t row, char *b)   /* "SETTINGS", a set's name, or "SET 3" (none) */
{
    b[0] = 0;
    if (!row) {
        text_cat(b, "SETTINGS");
        return;
    }
    if (sv.names[(row - 1u) % APP_SETS][0]) {
        text_cat(b, sv.names[(row - 1u) % APP_SETS]);
        return;
    }
    text_cat(b, "SET ");
    int_text((int32_t)row, b + 4);
}

static int save_asked(uint32_t what)     /* the question what, about this row, is waiting for its answer: 1 (taken) */
{
    uint32_t dt = plat_ms() - sv.ask_t;
    if (sv.ask == what && sv.ask_row == sv.row && dt >= SV_ASK_MIN_MS && dt < SV_ASK_MS) {
        sv.ask = SV_ASK_NONE;
        return 1;
    }
    if (sv.ask != what || sv.ask_row != sv.row || dt >= SV_ASK_MS) {   /* (asked now: a second press or turn answers) */
        sv.ask = (uint8_t)what;
        sv.ask_row = sv.row;
        sv.ask_t = plat_ms();
    }
    return 0;
}

static void save_open(void)
{
    char t[24];
    save_scan();
    sv.on = 1;
    sv.ask = SV_ASK_NONE;
    sv.row = 0;                              /* the looper's patterns: the set last used, or the first empty one */
    if (looper_used()) {
        while (sv.row < APP_SETS && set_used(sv.row))
            sv.row++;
        sv.row = sv.cur ? sv.cur : sv.row < APP_SETS ? (uint8_t)(sv.row + 1u) : 1u;
    }
    ui.hdr_dirty = ui.ftr_dirty = 1;
    save_name(sv.row, t);
    app_say("SAVE", t);
}

static void save_close(void)
{
    sv.on = nm.on = 0;
    sv.ask = SV_ASK_NONE;
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

static void nm_random(void)              /* a new random name: two words, a snowy one and a thing */
{
    nm.rnd = nm.rnd * 1664525u + 1013904223u + plat_ticks24();
    nm.buf[0] = 0;
    text_cat(nm.buf, NM_ADJ[nm.rnd >> 28]);
    text_cat(nm.buf, " ");
    text_cat(nm.buf, NM_NOUN[nm.rnd >> 20 & 15u]);
    nm.len = nm.cur = (uint8_t)nm_strlen(nm.buf);
}

static void nm_open(uint32_t i, int rename)   /* NAME for set i: renaming it, or naming it as it is saved */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)              /* (the keys type now: what they play ends) */
        key_stop(k);
    nm.on = 1;
    nm.rename = (uint8_t)rename;
    nm.set = (uint8_t)i;
    nm.num = 0;
    nm.tap_key = 0xFFu;
    if (rename) {
        nm.buf[0] = 0;
        text_cat(nm.buf, sv.names[i]);
        nm.len = nm.cur = (uint8_t)nm_strlen(nm.buf);
    } else {
        nm_random();
    }
    ui.hdr_dirty = ui.ftr_dirty = 1;
    app_say("NAME", rename ? "RENAME THE SET" : "SAVE KEEPS IT");
}

static void nm_insert(char c)            /* c at the cursor */
{
    if (nm.len >= SET_NAME) {
        app_say("NAME", "FULL");
        nm.tap_key = 0xFFu;
        return;
    }
    nm_memmove(nm.buf + nm.cur + 1, nm.buf + nm.cur, (uint32_t)(nm.len - nm.cur) + 1u);
    nm.buf[nm.cur] = c;
    nm.len++;
    nm.cur++;
}

static void nm_key(uint32_t k)           /* a key pressed while naming */
{
    static const int8_t WHITE[12] = {1, -1, 1, -1, 1, 1, -1, 1, -1, 1, -1, 1};   /* by pitch class, from C */
    uint32_t pc = (53u + k) % 12u, w = 0, j, now = plat_ms();
    ui.hdr_dirty = ui.ftr_dirty = 1;
    if (WHITE[pc] < 0) {                     /* the black keys: editing */
        nm.tap_key = 0xFFu;
        if (pc == 6u && nm.cur)              /* F#: left */
            nm.cur--;
        else if (pc == 10u && nm.cur < nm.len)   /* A#: right */
            nm.cur++;
        else if (pc == 8u)                   /* G#: a space */
            nm_insert(' ');
        else if (pc == 1u && nm.cur) {       /* C#: delete */
            nm_memmove(nm.buf + nm.cur - 1, nm.buf + nm.cur, (uint32_t)(nm.len - nm.cur) + 1u);
            nm.len--;
            nm.cur--;
        } else if (pc == 3u) {               /* D#: letters or numbers */
            nm.num = (uint8_t)!nm.num;
            app_say("KEYS", nm.num ? "NUMBERS" : "LETTERS");
        }
        return;
    }
    for (j = 0; j < k; j++)                  /* which white key, from F3 */
        w += WHITE[(53u + j) % 12u] > 0;
    if (nm.num) {
        nm.tap_key = 0xFFu;
        nm_insert(NM_NUM[w & 15u]);
    } else if (nm.tap_key == k && now - nm.tap_t < NM_TAP_MS && nm.cur) {   /* again: the pair's next */
        const char *g = NM_ABC[w & 15u];
        nm.tap_i = (uint8_t)((nm.tap_i + 1u) % nm_strlen(g));
        nm.buf[nm.cur - 1u] = g[nm.tap_i];
        nm.tap_t = now;
    } else {
        nm.tap_key = (uint8_t)k;
        nm.tap_i = 0;
        nm.tap_t = now;
        nm_insert(NM_ABC[w & 15u][0]);
    }
}

static void nm_knob(uint32_t k, int32_t e)   /* PRESET or K1 the cursor, K2 the character at it, K3 a random name */
{
    nm.tap_key = 0xFFu;
    ui.hdr_dirty = ui.ftr_dirty = 1;
    if (k == EN_PRESET || k == EN_K1) {
        nm.cur = (uint8_t)clamp((int32_t)nm.cur + e, 0, nm.len);
    } else if (k == EN_K1 + 1u) {
        const char *at;
        int32_t n = (int32_t)sizeof NM_CHARS - 1, i;
        if (nm.cur >= nm.len) {              /* at the end: a new character */
            if (nm.len >= SET_NAME)
                return;
            nm.buf[nm.len++] = ' ';
            nm.buf[nm.len] = 0;
        }
        at = nm_strchr(NM_CHARS, nm.buf[nm.cur]);
        i = at ? (int32_t)(at - NM_CHARS) : 0;
        nm.buf[nm.cur] = NM_CHARS[((i + e) % n + n) % n];
    } else if (k == EN_K1 + 2u) {
        nm_random();
    }
}

static void nm_done(void)                /* SAVE on NAME: the set saved, or renamed, with the name as typed */
{
    char name[SET_NAME + 1], t[24];
    int rc;
    name_clean(name, nm.buf);
    while (name[0] == ' ')
        nm_memmove(name, name + 1, nm_strlen(name));
    rc = nm.rename ? set_rename(nm.set, name) : set_save(nm.set, name);
    if (rc == 0) {
        sv.cur = (uint8_t)(nm.set + 1u);
        save_name(sv.cur, t);
        save_close();
        app_say(t, nm.rename ? "RENAMED" : "SAVED");
    } else {
        app_say("SAVE", "FAILED");
    }
}

static void nm_cancel(void)              /* HOME on NAME: back to SAVE's screen, nothing written */
{
    nm.on = 0;
    ui.hdr_dirty = ui.ftr_dirty = 1;
    app_say("NAME", "NOT SAVED");
}

static void save_rename(void)            /* EDIT on SAVE's screen: the set picked renamed */
{
    char t[24];
    save_name(sv.row, t);
    if (!sv.row || !set_used(sv.row - 1u)) {
        app_say(t, sv.row ? "EMPTY" : "PICK A SET");
        return;
    }
    nm_open(sv.row - 1u, 1);
}

static void save_press(void)             /* SAVE on its screen: the row picked kept */
{
    char t[24];
    save_name(sv.row, t);
    if (!sv.row) {
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
            set_dirty = 0;
            save_close();
            app_say("SETTINGS", "SAVED");
        } else {
            app_say("SAVE", "FAILED");
        }
        return;
    }
    if (loop.state == LP_REC) {
        app_say("STOP", "RECORDING FIRST");
        return;
    }
    if (!looper_used()) {
        app_say("LOOPER", "EMPTY");
        return;
    }
    if (!set_used(sv.row - 1u)) {             /* a new set: named first */
        nm_open(sv.row - 1u, 0);
        return;
    }
    if (!save_asked(SV_ASK_REPLACE)) {
        app_say(t, "SAVE AGAIN: REPLACE");
        return;
    }
    if (set_save(sv.row - 1u, sv.names[sv.row - 1u]) == 0) {   /* (keeping its name) */
        sv.cur = sv.row;
        save_close();
        app_say(t, "SAVED");
    } else {
        app_say(t, "SAVE FAILED");
    }
}

static void save_knob(uint32_t k, int32_t e)   /* PRESET or K1: the row; K2 LOAD, K3 DELETE: a turn, then another */
{
    char t[24];
    uint32_t i = sv.row ? sv.row - 1u : 0u;
    if (nm.on) {
        nm_knob(k, e);
        return;
    }
    if (k == EN_PRESET || k == EN_K1) {
        sv.row = (uint8_t)clamp((int32_t)sv.row + e, 0, (int32_t)APP_SETS);
        sv.ask = SV_ASK_NONE;
        ui.hdr_dirty = ui.ftr_dirty = 1;
        save_name(sv.row, t);
        app_say(t, !sv.row ? (set_dirty ? "CHANGED" : "AS SAVED") : set_used(sv.row - 1u) ? "" : "EMPTY");
        return;
    }
    if (k != EN_K1 + 1u && k != EN_K1 + 2u)
        return;
    save_name(sv.row, t);
    if (!sv.row || !set_used(i)) {
        app_say(t, sv.row ? "EMPTY" : "PICK A SET");
        return;
    }
    if (k == EN_K1 + 1u) {                   /* LOAD (the looper's patterns replaced: asked first) */
        if (loop.state == LP_REC) {
            app_say("STOP", "RECORDING FIRST");
            return;
        }
        if (looper_used() && !save_asked(SV_ASK_LOAD)) {
            app_say(t, "TURN AGAIN: LOAD");
            return;
        }
        {
            int with_set = set_load(i);
            sv.cur = sv.row;
            sv.hush_k = (uint8_t)k;
            sv.hush_until = plat_ms() + 600u;
            save_close();
            app_say(t, with_set ? "LOADED" : "NOTES LOADED");
        }
    } else {                                 /* DELETE */
        if (!save_asked(SV_ASK_DELETE)) {
            app_say(t, "TURN AGAIN: DELETE");
            return;
        }
        if (set_delete(i) == 0) {
            if (sv.cur == sv.row)
                sv.cur = 0;
            app_say(t, "DELETED");
        } else {
            app_say(t, "DELETE FAILED");
        }
        ui.ftr_dirty = 1;
    }
}

/* ---------------------------------------------------------------- the keys --- */
/* EDIT's page: SPLIT puts the keys below the split point on the bass (an octave down, its own sound, MIDI channel 3)
 * and the rest on the lead (the weather's voice, channel 2); LATCH keeps a part's notes sounding after its keys are
 * let go, until that part is played again (a new press once all of its keys are up), or the one latched note is
 * pressed again (it stops). A key's note, part and channel are kept from its press, so its release always matches */
static uint32_t key_part_now(uint32_t k) { return set.split && k < set.split ? PART_BASS : PART_LEAD; }
static int part_latched(uint32_t p) { return set.latch == 3u || set.latch == (p == PART_BASS ? 1u : 2u); }

static void key_stop(uint32_t k)
{
    eng_ev_t e = {0};
    if (!(ui.sounding >> k & 1u))
        return;
    loop_rec_off(k);
    e.type = EV_KEY_OFF;
    e.a = ui.key_note[k];
    e.b = e.c = 0;
    e.step = ENG_NOW;
    e.f = 0.0f;
    eng_post(&e);
    midi_chord(ui.key_part[k] == PART_BASS ? MIDI_CH_BASS : MIDI_CH_KEYS, ui.key_note[k], ui.key_chord[k], 0);
    ui.sounding &= ~(1u << k);
}

static void key_start(uint32_t k, uint32_t v)
{
    uint32_t part = key_part_now(k),
             kind = part == PART_BASS ? VX_BASS0 + set.bass % NBASS : set.lead == LEAD_CRUNCH ? VX_CRUNCH : set.weather;
    int32_t note = key_pitch(k, part == PART_BASS);
    eng_ev_t e = {0};
    if (note < 0)                            /* (SCALE LOCK WHITE: a black key plays nothing) */
        return;
    v = (uint32_t)clamp(100 + ((int32_t)(v ? v : 1u) - 100) * (int32_t)set.vel / 100, 1, 127);   /* VELOCITY */
    ui.key_note[k] = (uint8_t)clamp(note, 0, 127);
    ui.key_part[k] = (uint8_t)part;
    {                                        /* CHORDS on: a lead key plays the key's own triad on its note */
        sky_cfg_t c = cfg_now();
        ui.key_chord[k] = !set.prog || part != PART_LEAD || kind == VX_CRUNCH ? 0u
                          : set.prog == PROG_RANDOM ? sky_chord_random(&c, ui.key_note[k])   /* (as the snow) */
                                                    : sky_triad(&c, ui.key_note[k]);
    }
    e.type = EV_KEY_ON;
    e.a = ui.key_note[k];
    e.b = (uint8_t)v;
    e.c = ENG_KIND(kind, part);
    e.step = ENG_NOW;
    e.f = part == PART_BASS ? -0.1f : 0.0f;
    e.d = ui.key_chord[k];
    eng_post(&e);
    midi_chord(part == PART_BASS ? MIDI_CH_BASS : MIDI_CH_KEYS, ui.key_note[k], e.d, e.b);
    ui.sounding |= 1u << k;
    loop_rec_on(k, e.a, e.b, e.c, e.d);
}

static void key_down(uint32_t k, uint32_t held, uint32_t v)   /* held: the keys down before this one */
{
    uint32_t part = key_part_now(k), i, mine = 0, held_mine = 0;
    if (nm.on) {                             /* (NAME: the keys type) */
        nm_key(k);
        return;
    }
    if (part_latched(part)) {
        for (i = 0; i < NKEYS; i++) {
            if ((ui.sounding >> i & 1u) && ui.key_part[i] == part)
                mine |= 1u << i;
            if ((held >> i & 1u) && key_part_now(i) == part)
                held_mine |= 1u << i;
        }
        if (!held_mine) {                    /* the part played again: what it latched goes */
            for (i = 0; i < NKEYS; i++)
                if (mine >> i & 1u)
                    key_stop(i);
            if (mine == 1u << k)             /* the one latched note, pressed again: it stops */
                return;
        }
    }
    key_stop(k);
    ui.key_vel[k] = (uint8_t)v;
    key_start(k, v);
}

static void key_up(uint32_t k)
{
    if (!part_latched(ui.key_part[k]))
        key_stop(k);
}

static void keys_unlatch(void)           /* LATCH turned: notes no longer latched, and not held, end */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if ((ui.sounding >> k & 1u) && !(ui.keys >> k & 1u) && !part_latched(ui.key_part[k]))
            key_stop(k);
}

static void keys_release_all(void)       /* every key's note ended (an octave, weather, split or bass change) */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        key_stop(k);
    for (k = 0; k < NKEYS; k++)              /* keys still held sound again at once, as they play now */
        if ((ui.keys >> k & 1u) && !nm.on)
            key_start(k, ui.key_vel[k]);
}

/* the keys' sensing (velocity) follows GLO's VELOCITY: at FIXED it is off, every key read as the scan sees it. Off,
 * the top row's LEDs also stay dark: the sensing's probe reads that row through its LED line, with a pull-up that
 * glows them faintly. The keys change hands, so every key's note ends first; keys still held sound again at the next
 * input pass, from the new source */
static void keys_sensing(void)
{
    uint32_t k;
    int on = set.vel != 0;
    if (on == touch_is_on())
        return;
    for (k = 0; k < NKEYS; k++)
        key_stop(k);
    ui.ev_keys = ui.st_keys = ui.keys = 0;
    touch_on(on);
}

static void play_toggle(void)
{
    playing = (uint8_t)!playing;
    if (!playing) {
        if (loop.state == LP_ARMED || loop.state == LP_COUNT)
            loop.state = LP_EMPTY;
        else if (loop.state == LP_REC || loop.state == LP_DUB) {   /* a take stopped: it ends here, at the bar */
            int32_t el = (int32_t)(eng_clock_q12() - loop.t0);
            if (loop.state == LP_REC && el < loop.len) {
                int32_t bars = el <= 0 ? 1 : (el + BAR_Q12 - 1) / BAR_Q12;
                uint32_t i;
                loop.len = bars * BAR_Q12;
                for (i = 0; i < loop.n; i++)
                    loop.ev[i].t = loop_wrap(loop.ev[i].t);
            }
            loop_close_keys(eng_clock_q12());
            loop.state = LP_PLAY;
        }
        loop_silence();
        if (loop.next != loop.pat) {         /* (a pattern queued: it is the one now) */
            uint32_t to = loop.next;
            loop.next = loop.pat;
            loop_pick((int32_t)to - (int32_t)loop.pat);
        }
        post_all_off();
        keys_release_all();                  /* (latched notes too; keys still held sound again) */
    } else if (loop.state == LP_PLAY) {      /* the loop from its top, on the next step */
        loop.t0 = (eng_clock_q12() + 4095u) & ~4095u;
        loop.last = -1;
    }
    ui.hdr_dirty = 1;
    app_say("SNOWFALL", playing ? "PLAYING" : "STOPPED");
}

#define ALL_KEYS ((1u << NKEYS) - 1u)

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    int beat;
    char t[24];
    /* the sensed keys (F3..C5) as events, so a tap shorter than a frame still plays and a bounce plays again; the
     * top row (and the remote's keys) as state: touch_keys without touch_poll holds only those (lib/touch.h) */
    if (keys_drop) {                         /* (a panic silenced the engine: nothing sounds now) */
        keys_drop = 0;
        ui.sounding = 0;
        loop_silence();
    }
    loop_tick();
    {
        touch_ev_t te;
        while (touch_take(&te)) {
            uint32_t bit = 1u << te.key;
            if (te.type == TOUCH_PRESS) {
                intro_end();
                key_down(te.key, ui.keys & ~bit, te.vel);
                ui.ev_keys |= bit;
            } else if (ui.ev_keys & bit) {
                ui.ev_keys &= ~bit;
                if (!(ui.st_keys & bit))
                    key_up(te.key);
            }
            ui.keys = ui.ev_keys | ui.st_keys;
        }
        touch_update();
    }
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.st_keys & bit)) {
            ui.st_keys |= bit;
            intro_end();
            if (!(ui.ev_keys & bit))
                key_down(k, ui.keys, touch_vel(k));
        } else if (!(keys & bit) && (ui.st_keys & bit)) {
            ui.st_keys &= ~bit;
            if (!(ui.ev_keys & bit))
                key_up(k);
        }
        ui.keys = ui.ev_keys | ui.st_keys;
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        intro_end();
        if (k == B_OCTDN || k == B_OCTUP) {
            int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
            if (o != set.octave) {
                keys_release_all();
                set.octave = (int8_t)o;
                dirty();
                t[0] = o < 0 ? '-' : '+';
                t[1] = (char)('0' + (o < 0 ? -o : o));
                t[2] = 0;
                app_say("OCTAVE", t);
            }
        } else if (k == B_PLAY) {
            play_toggle();
        } else if (k == B_REC) {
            loop_rec_button();
        } else if (nm.on && (k == B_SAVE || k == B_HOME)) {   /* NAME: SAVE writes, HOME goes back */
            if (k == B_SAVE)
                nm_done();
            else
                nm_cancel();
        } else if (k == B_EDIT && sv.on) {   /* SAVE's screen: EDIT renames the set picked */
            if (!nm.on)
                save_rename();
        } else if (k == B_SAVE) {
            if (sv.on)
                save_press();
            else
                save_open();
        } else if (k == B_HOME && sv.on) {   /* (SAVE's screen: back to the page) */
            save_close();
        } else if (k == B_HOME && ui.page == PAGE_SKY) {   /* HOME on the sky page: the audio's load, for a check */
            char c[24], x[12];
            int_text((int32_t)plat_cpu_pct(), c);
            text_cat(c, "% XRUNS ");
            int_text((int32_t)plat_xruns(), x);
            text_cat(c, x);
            text_cat(c, " FRAME ");          /* the slowest frame lately: the keys wait while one draws */
            int_text((int32_t)(ui.frame_max_t24 / (PLAT_TICKS_PER_US * 1000u)), x);
            text_cat(c, x);
            text_cat(c, "MS");
            ui.frame_max_t24 = 0;
            app_say("CPU", c);
            say_load();
        } else if (k == B_FX || k == B_SEL || k == B_ENV || k == B_EDIT || k == B_GLO || k == B_SEQ || k == B_LFO ||
                   k == B_HOME) {
            uint8_t to = k == B_FX ? PAGE_PERC : k == B_ENV ? PAGE_SCENE
                       : k == B_SEL ? (ui.page == PAGE_KEY ? PAGE_KEY2 : ui.page == PAGE_KEY2 ? PAGE_SKY : PAGE_KEY)
                       : k == B_SEQ
                       ? (ui.page == PAGE_SEQ ? PAGE_SEQ2 : ui.page == PAGE_SEQ2 ? PAGE_SKY : PAGE_SEQ)   /* two pages */
                       : k == B_LFO ? (ui.page == PAGE_SHAPE ? PAGE_LFO : ui.page == PAGE_LFO ? PAGE_SKY : PAGE_SHAPE)
                       : k == B_EDIT ? (ui.page == PAGE_EDIT ? PAGE_LEAD : ui.page == PAGE_LEAD ? PAGE_SKY : PAGE_EDIT)
                       : k == B_GLO ? PAGE_LEVELS : PAGE_SKY;
            int from_save = sv.on;
            if (from_save) {                     /* (from SAVE's screen: that page, as it was under it) */
                save_close();
                if ((k == B_SEQ && (ui.page == PAGE_SEQ || ui.page == PAGE_SEQ2)) ||
                    (k == B_LFO && (ui.page == PAGE_SHAPE || ui.page == PAGE_LFO)) ||
                    (k == B_SEL && (ui.page == PAGE_KEY || ui.page == PAGE_KEY2)) ||
                    (k == B_EDIT && (ui.page == PAGE_EDIT || ui.page == PAGE_LEAD)))
                    to = ui.page;
            }
            ui.page = ui.page == to && !from_save ? PAGE_SKY : to;
            ui.ftr_dirty = 1;
            app_say("PAGE", ui.page == PAGE_SKY ? "SKY" : ui.page == PAGE_PERC ? "PERCUSSION" : ui.page == PAGE_KEY ? "KEY AND CHORDS, 1 OF 2"
                         : ui.page == PAGE_KEY2 ? "SCALE LOCK, 2 OF 2"
                         : ui.page == PAGE_SCENE ? "SCENE" : ui.page == PAGE_EDIT ? "KEYBOARD, 1 OF 2"
                         : ui.page == PAGE_LEAD ? "LEAD SOUND, 2 OF 2" : ui.page == PAGE_SEQ ? "LOOPER, 1 OF 2"
                         : ui.page == PAGE_SEQ2 ? "LOOPER, 2 OF 2" : ui.page == PAGE_SHAPE ? "SHAPE, 1 OF 2"
                         : ui.page == PAGE_LFO ? "LFO, 2 OF 2" : "LEVELS");
        }
    }
    ui.btn = btn;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        intro_end();
        if (k == sv.hush_k && (int32_t)(plat_ms() - sv.hush_until) < 0)   /* (the turn that closed SAVE's screen) */
            continue;
        if (sv.on && (k == EN_PRESET || k >= EN_K1)) {
            save_knob(k, e);
        } else if (k == EN_PRESET) {
            set.weather = (uint8_t)(((int32_t)set.weather + e % W_N + W_N) % W_N);
            keys_release_all();
            dirty();
            app_say("WEATHER", WEATHER_NAME[set.weather]);
        } else if (k == EN_SELECT) {         /* live: the instruments' filter (not saved; it starts open) */
            int32_t f = clamp((int32_t)ui.filter + e, -FILTER_STEPS, FILTER_STEPS);
            ui.filter = (int8_t)f;
            post_param(P_FILTER, (float)f / (float)FILTER_STEPS);
            t[0] = 0;
            if (f) {
                char p[8];
                text_cat(t, f < 0 ? "LOW-PASS " : "HIGH-PASS ");
                pct_text((uint32_t)((f < 0 ? -f : f) * 100 / FILTER_STEPS), p, 0);
                text_cat(t, p);
            } else {
                text_cat(t, "OPEN");
            }
            app_say("FILTER", t);
        } else if (k == EN_ALGO) {           /* live: a gust by hand, a full turn a full gust; it dies away when let go */
            ui.push = fm_clampf(ui.push + 0.06f * (float)e, 0.0f, 1.0f);
            if (e > 0)
                ui.push_t = plat_ms();
            t[0] = 0;
            pct_text((uint32_t)(ui.push * 100.0f + 0.5f), t, 1);
            app_say("GUST", t);
        } else {
            knob_turn(k - EN_K1, e);
        }
    }
    plat_glow(1);
    beat = loop_beat();                      /* the metronome's beat on the keys too: bright on a bar's first */
    plat_leds((playing ? 1u << B_PLAY : 0u) | (set_dirty || sv.on ? 1u << B_SAVE : 0u) | (ui.page == PAGE_PERC ? 1u << B_FX : 0u) |
                  (ui.page == PAGE_KEY || ui.page == PAGE_KEY2 ? 1u << B_SEL : 0u) | (ui.page == PAGE_SCENE ? 1u << B_ENV : 0u) |
                  (ui.page == PAGE_EDIT || ui.page == PAGE_LEAD ? 1u << B_EDIT : 0u) | (ui.page == PAGE_LEVELS ? 1u << B_GLO : 0u) |
                  (ui.page == PAGE_SEQ || ui.page == PAGE_SEQ2 ? 1u << B_SEQ : 0u) |
                  (ui.page == PAGE_SHAPE || ui.page == PAGE_LFO ? 1u << B_LFO : 0u) |
                  (loop_light() ? 1u << B_REC : 0u) |
                  (btn & ~(1u << B_PLAY | 1u << B_REC)),
              (ui.keys & ~keys_silent()) | (beat == 2 ? ALL_KEYS : 0u));
    plat_lights_mid(0, (land_keys(plat_ms()) | (beat == 1 ? ALL_KEYS : 0u)) & ~ui.keys);   /* the landings, softer */
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ drawing --- */
#define COL_TEXT RGB(226, 234, 248)
#define COL_LABEL RGB(112, 128, 160)
#define COL_HI RGB(150, 210, 255)
#define COL_RULE RGB(30, 38, 58)
#define COL_HEAD RGB(5, 8, 18)
#define COL_SNOW RGB(238, 244, 255)
#define COL_SNOW2 RGB(200, 214, 236)
#define COL_SNOW3 RGB(150, 168, 198)
#define COL_ICE RGB(160, 226, 255)
#define COL_REC RGB(255, 120, 110)
#define COL_FREEZE RGB(176, 220, 244)
#define COL_STREAK col_streak                /* (scene.c: for the time of day) */
#define COL_FAR col_far

#include "scene.c"

static void draw_flake(const flake_t *f, uint32_t weather)
{
    int32_t x = (int32_t)(f->draw_x + 0.5f), y = (int32_t)(f->draw_y + 0.5f), s = f->size;
    switch (f->look) {
    case L_FLAKE:
        if (s <= 1) {                        /* a bright point with a faint halo: not a star */
            cv_pset(x, y, COL_SNOW);
            cv_pset(x + 1, y, COL_SNOW3);
            cv_pset(x, y + 1, COL_SNOW3);
        } else if (s == 2) {
            cv_pset(x, y, COL_SNOW);
            cv_pset(x - 1, y, COL_SNOW2);
            cv_pset(x + 1, y, COL_SNOW2);
            cv_pset(x, y - 1, COL_SNOW2);
            cv_pset(x, y + 1, COL_SNOW2);
        } else {                             /* six arms, 60 degrees apart, and a fork near each tip */
            int32_t a = s, h = (s * 7 + 4) / 8, b = s / 2;
            cv_line(x - a, y, x + a, y, COL_SNOW2);
            cv_line(x - b, y - h, x + b, y + h, COL_SNOW2);
            cv_line(x - b, y + h, x + b, y - h, COL_SNOW2);
            if (s >= 4) {
                cv_pset(x - a + 1, y - 1, COL_SNOW3);
                cv_pset(x - a + 1, y + 1, COL_SNOW3);
                cv_pset(x + a - 1, y - 1, COL_SNOW3);
                cv_pset(x + a - 1, y + 1, COL_SNOW3);
            }
            cv_pset(x, y, C_WHITE);
            cv_pset(x - 1, y, COL_SNOW);
            cv_pset(x + 1, y, COL_SNOW);
        }
        break;
    case L_CLUMP:
        cv_rect(x - s / 2, y - s / 2 + 1, s, s - 2, COL_SNOW2);
        cv_rect(x - s / 2 + 1, y - s / 2, s - 2, s, COL_SNOW2);
        cv_rect(x - s / 2 + 1, y - s / 2 + 1, s - 2, s - 2, COL_SNOW);
        break;
    case L_PELLET:
        cv_rect(x, y, 2, 2, COL_SNOW2);
        cv_pset(x, y, COL_SNOW);
        if (s > 1) {
            cv_pset(x - 1, y, COL_SNOW3);
            cv_pset(x, y + 2, COL_SNOW3);
        }
        break;
    case L_STREAK: {
        int32_t len = weather == W_RAIN ? 7 : 5;
        cv_line(x, y, x + (int32_t)(f->dx), y - len, weather == W_FREEZE ? COL_FREEZE : COL_STREAK);
        break;
    }
    default: {                               /* hail: a white ball, shaded below, a glint */
        int32_t r = s, dy;
        for (dy = -r; dy <= r; dy++) {
            int32_t hw = r - (dy < 0 ? -dy : dy) / 2 - (dy == -r || dy == r);
            cv_rect(x - hw, y + dy, 2 * hw + 1, 1, dy > 0 ? COL_SNOW3 : COL_SNOW);
        }
        cv_pset(x - 1, y - 1, C_WHITE);
        break;
    }
    }
}

static void draw_fx(const fx_t *e)
{
    int32_t x = (int32_t)e->x, y = (int32_t)e->y, i;
    float q = e->age / e->life;
    uint16_t c = q < 0.5f ? COL_SNOW2 : COL_SNOW3;
    switch (e->type) {
    case FX_PUFF:
        for (i = -1; i <= 1; i += 2) {
            int32_t d = 1 + (int32_t)(q * 5.0f);
            cv_pset(x + i * d, y - 1 - (int32_t)(q * 3.0f), c);
            cv_pset(x + i * (d + 1), y - (int32_t)(q * 1.5f), c);
        }
        break;
    case FX_RIPPLE: {
        int32_t w = 2 + (int32_t)(q * 12.0f);
        for (i = -w; i <= w; i++) {
            int32_t h = (w - (i < 0 ? -i : i)) / 4;
            cv_pset(x + i, y - h, q < 0.5f ? COL_STREAK : COL_RULE);
            cv_pset(x + i, y + h, q < 0.5f ? COL_STREAK : COL_RULE);
        }
        break;
    }
    case FX_GLINT: {
        int32_t d = 3 - (int32_t)(q * 3.0f);
        uint16_t g = q < 0.4f ? C_WHITE : COL_ICE;
        cv_pset(x, y - 1, g);
        for (i = 1; i <= d; i++) {
            cv_pset(x - i, y - 1, COL_ICE);
            cv_pset(x + i, y - 1, COL_ICE);
            cv_pset(x, y - 1 - i, COL_ICE);
        }
        break;
    }
    default:                                 /* a splash: two drops thrown up and out */
        for (i = -1; i <= 1; i += 2) {
            int32_t dx = (int32_t)(q * 6.0f), dy = (int32_t)(q * (1.0f - q) * 16.0f);
            cv_pset(x + i * dx, y - 1 - dy, COL_STREAK);
        }
        break;
    }
}

/* ------------------------------------------------------------- the boot --- */
/* the splash (APP_SPLASH: the first screen, before app_init) is the intro's first frame: FLURRY over a night sky with
 * snow in it; then, for INTRO_MS, the app's frames go on with it over the sky, the snow falling, and a gust (ALGO's)
 * blowing its swirls across; it fades, and the screen comes. Any key, button or knob ends it at once */
#define INTRO_MS 3200u
#define INTRO_FADE_MS 700u
#define INTRO_FLAKES 72u
#define INTRO_TITLE_Y 50                 /* the name's top, in the sky's rows */
#define INTRO_GUST 0.3f                  /* its gust, as ALGO's: at 0.85 for 1.2 s the owner heard it too aggressive */
static uint8_t intro_on;
static uint32_t intro_t0;
static float intro_drift;                /* px the wind has carried the intro's snow */

static uint16_t mix_rgb(uint32_t r0, uint32_t g0, uint32_t b0, uint32_t r1, uint32_t g1, uint32_t b1, float a)
{
    return RGB((uint32_t)((float)r0 + ((float)r1 - (float)r0) * a), (uint32_t)((float)g0 + ((float)g1 - (float)g0) * a),
               (uint32_t)((float)b0 + ((float)b1 - (float)b0) * a));
}

static void intro_title(float a)         /* a: 1 the name, 0 gone into the sky */
{
    int32_t w = text_w(&FONT_L, APP_NAME), x = (SKY_W - w) / 2;
    cv_text(x + 1, INTRO_TITLE_Y + 2, &FONT_L, APP_NAME, mix_rgb(16, 22, 44, 44, 60, 98, a));
    cv_text(x, INTRO_TITLE_Y, &FONT_L, APP_NAME, mix_rgb(16, 22, 44, 238, 244, 255, a));
}

/* the intro's snow, without state: where each flake is follows from its number and the time */
static void intro_snow(float t, float drift, float a, int front)
{
    uint32_t i;
    for (i = front ? 0u : 1u; i < INTRO_FLAKES; i += 2u) {   /* (half behind the name, half in front of it) */
        uint32_t h = hash2(i, 0x51u), h2 = hash2(i, 0xA7u), size = i % 9u == 0u ? 2u : i % 3u == 0u ? 1u : 0u;
        float speed = 12.0f + (float)(h >> 8 & 15u) + 6.0f * (float)size, fall = (float)(h2 % 200u) + speed * t,
              along = (float)(h % 260u) + fm_sinf(t * 0.9f + (float)i) * 3.0f + drift * (0.5f + 0.25f * (float)size);
        int32_t y = (int32_t)(fall - (float)((int32_t)(fall / 196.0f)) * 196.0f) - 12,
                x = (int32_t)(along - (float)((int32_t)(along / 260.0f)) * 260.0f) - 10;
        uint16_t c = size == 2u ? mix_rgb(16, 22, 44, 238, 244, 255, a) : size ? mix_rgb(16, 22, 44, 200, 214, 236, a)
                                                                               : mix_rgb(16, 22, 44, 120, 136, 170, a);
        if (x < -10)
            x += 260;
        if (size == 2u) {                /* a big one: a little cross */
            cv_pset(x, y, c);
            cv_pset(x - 1, y, c);
            cv_pset(x + 1, y, c);
            cv_pset(x, y - 1, c);
            cv_pset(x, y + 1, c);
        } else if (size) {
            cv_rect(x, y, 2, 2, c);
        } else {
            cv_pset(x, y, c);
        }
    }
}

static float intro_fade(void)            /* 1 .. 0 over the intro's last INTRO_FADE_MS */
{
    uint32_t e = plat_ms() - intro_t0;
    return e + INTRO_FADE_MS < INTRO_MS ? 1.0f : e >= INTRO_MS ? 0.0f : (float)(INTRO_MS - e) / (float)INTRO_FADE_MS;
}

static void intro_end(void)
{
    if (!intro_on)
        return;
    intro_on = 0;
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

void app_splash(void)
{
    uint32_t y;
    lcd_fill(0, 0, 240, 32, COL_HEAD);
    lcd_fill(0, 208, 240, 32, COL_HEAD);
    cv_begin(SKY_W, SKY_H, C_BLACK);
    for (y = 0; y < SKY_H; y++)              /* a night sky, lighter toward the ground */
        cv_rect(0, (int32_t)y, SKY_W, 1, RGB(4u + 12u * y / SKY_H, 8u + 16u * y / SKY_H, 22u + 28u * y / SKY_H));
    intro_snow(0.0f, 0.0f, 1.0f, 0);
    intro_title(1.0f);
    intro_snow(0.0f, 0.0f, 1.0f, 1);
    cv_blit(0, 32);
}

static void draw_sky(void)
{
    uint32_t i, x, wet = set.weather == W_RAIN || set.weather == W_SLEET || set.weather == W_FREEZE;
    float cloud = (float)set.amount / 100.0f;
    cv_begin(SKY_W, SKY_H, C_BLACK);
    scene_layout();
    scene_sky(cloud);
    for (i = 0; i < SKY_FAR_N[set.weather % W_N]; i++) {   /* the far flakes */
        int32_t bx = (int32_t)SKY.bg[i].x, by = (int32_t)SKY.bg[i].y;
        if (set.weather == W_DUST)           /* diamond dust: a few glint at a time */
            cv_pset(bx, by, ((i * 7u + ui.frame / 5u) % 11u) == 0u ? C_WHITE : COL_FAR);
        else if (set.weather == W_BLIZZARD || set.weather == W_SQUALL) {   /* driven: a short streak, a third nearer */
            cv_pset(bx, by, i % 3u == 0u ? COL_LABEL : COL_FAR);
            cv_pset(bx - (SKY.wind_px >= 0.0f ? 1 : -1), by - 1, COL_FAR);
        } else
            cv_pset(bx, by, COL_FAR);
    }
    scene_draw();
    for (x = 0; x < SKY_W; x++) {            /* the ground: bare earth, the drifts on it, the glaze */
        int32_t top = SKY_GROUND - (int32_t)(SKY.drift[x] + 0.5f), y;
        cv_rect((int32_t)x, SKY_GROUND, 1, SKY_H - SKY_GROUND, wet ? c_wet : c_earth);
        for (y = top; y < SKY_GROUND; y++)
            cv_pset((int32_t)x, y, y == top ? COL_SNOW : y < top + 3 ? COL_SNOW2 : COL_SNOW3);
        if (SKY.ice[x])
            cv_pset((int32_t)x, top - (top == SKY_GROUND), SKY.ice[x] > 128u ? COL_ICE : COL_STREAK);
        if (wet && top == SKY_GROUND && ((x * 7u + ui.frame / 6u) % 29u) == 0u)   /* the wet ground's glints */
            cv_pset((int32_t)x, SKY_GROUND + 2, COL_LABEL);
    }
    scene_wind();                            /* the wind's wisps, behind the flakes */
    for (i = 0; i < SKY_FLAKES; i++)
        if (SKY.f[i].on)
            draw_flake(&SKY.f[i], set.weather);
    for (i = 0; i < SKY_FX; i++)
        if (SKY.fx[i].on)
            draw_fx(&SKY.fx[i]);
    if (intro_on) {                          /* the boot's name and snow, fading at the end */
        float t = (float)(plat_ms() - intro_t0) * 0.001f, a = intro_fade();
        intro_snow(t, intro_drift, a, 0);
        intro_title(a);
        intro_snow(t, intro_drift, a, 1);
    }
    cv_blit(0, 32);
}

static void text_fit(char *t, const felucca_font_t *f, int32_t w)   /* t cut until it fits w px */
{
    uint32_t n = 0;
    while (t[n])
        n++;
    while (n && text_w(f, t) > w)
        t[--n] = 0;
}

/* the looper waiting, counting in, recording or overdubbing: the whole top line, red, flashing on each beat (brighter
 * on a bar's first), what it does and where it is big, how far to go, and a bar under it a piece a beat (or a bar) */
static void draw_rec_header(void)
{
    int beat = loop_beat();
    uint32_t now = eng_clock_q12();
    int32_t x, i, segs = 4, lit = -1, gap = 4, p = loop_place();
    char t[32], r[32], u[12];
    const char *what = loop.state == LP_ARMED ? "READY" : loop.state == LP_COUNT ? "COUNT" : loop.state == LP_REC ? "REC" : "DUB";
    cv_begin(240, 32, beat == 2 ? RGB(168, 26, 30) : beat ? RGB(110, 18, 22) : RGB(52, 8, 12));
    t[0] = r[0] = 0;
    if (loop.state == LP_ARMED) {            /* the beats of the clock's bar, waiting */
        lit = (int32_t)(now % BAR_Q12 / BEAT_Q12);
        text_cat(r, "PLAY A KEY");
    } else if (loop.state == LP_COUNT) {     /* the beats to go, big */
        int32_t n = LOOP_COUNT[set.loop_count % NLOOP_COUNT], left = ((int32_t)(loop.t0 - now) + BEAT_Q12 - 1) / BEAT_Q12;
        segs = n;
        lit = n - left;
        gap = 4;
        int_text(left > 0 ? left : 1, t);
        text_cat(r, "TAKE STARTS AFTER");
    } else if (p >= 0) {
        int32_t auto_ = loop.state == LP_REC && set.loop_bars >= LOOP_AUTO, bars = loop.len / BAR_Q12;
        int_text(p / BAR_Q12 + 1, t);
        text_cat(t, ".");
        int_text(p % BAR_Q12 / BEAT_Q12 + 1, u);
        text_cat(t, u);
        if (auto_) {                         /* AUTO: the bar's beats; REC ends it */
            lit = p % BAR_Q12 / BEAT_Q12;
            text_cat(r, "AUTO: REC ENDS IT");
        } else {
            int32_t left = bars - p / BAR_Q12;
            if (bars * 4 <= 32) {            /* a piece a beat, */
                segs = bars * 4;
                lit = p / BEAT_Q12;
            } else {                         /* or a bar */
                segs = bars;
                lit = p / BAR_Q12;
                gap = 1000;
            }
            if (loop.state == LP_DUB) {
                text_cat(r, "OVERDUB");
            } else if (left <= 1) {
                text_cat(r, "LAST BAR");
            } else {
                int_text(left, r);
                text_cat(r, " BARS LEFT");
            }
            text_cat(t, " /");
            int_text(bars, u);
            text_cat(t, u);
        }
    }
    x = cv_text(6, 4, &FONT_B, what, C_WHITE);
    if (t[0])
        x = cv_text(x + 8, 4, &FONT_B, t, C_WHITE);
    if (plat_ms() < ui.msg_until) {          /* a message in the space at the right */
        r[0] = 0;
        text_cat(r, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(r, " ");
            text_cat(r, ui.msg[1]);
        }
    }
    u[0] = 'P';
    int_text(loop.pat + 1, u + 1);
    if (loop.next != loop.pat) {
        text_cat(u, ">");
        int_text(loop.next + 1, u + 3);
    }
    text_fit(r, &FONT_XS, 232 - (x + 10));
    cv_text(232 - text_w(&FONT_XS, r), 1, &FONT_XS, r, RGB(255, 214, 210));
    cv_text(232 - text_w(&FONT_XS, u), 12, &FONT_XS, u, RGB(255, 170, 160));
    for (i = 0; i < segs; i++) {             /* the bar: what has gone lit, gaps at the bars */
        int32_t x0 = 4 + i * 232 / segs, x1 = 4 + (i + 1) * 232 / segs - ((i + 1) % gap == 0 ? 3 : 1);
        cv_rect(x0, 26, x1 - x0, 4, i < lit ? RGB(255, 150, 140) : i == lit ? C_WHITE : RGB(90, 24, 28));
    }
    cv_blit(0, 0);
}

static void draw_header(void)
{
    char t[32];
    ui.hdr_chord = playing ? SKY.chord : -1;
    if (!intro_on && loop_ticking()) {
        draw_rec_header();
        return;
    }
    cv_begin(240, 32, COL_HEAD);
    if (intro_on) {                          /* (the boot: nothing up here yet) */
    } else if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 8, &FONT_B, ui.msg[0], COL_LABEL);
        cv_text(x + 8, 8, &FONT_B, ui.msg[1], COL_HI);
    } else {
        int32_t w, name_end = cv_text(8, 8, &FONT_B, WEATHER_NAME[set.weather], COL_TEXT);
        t[0] = 0;
        text_cat(t, ROOT_NAME[set.root]);
        text_cat(t, " ");
        text_cat(t, SCALE_NAME[set.scale]);
        w = text_w(&FONT_XS, t);
        cv_text(232 - w, 2, &FONT_XS, t, COL_HI);
        if (playing) {                       /* a small play mark, or a stop square */
            int32_t i;
            for (i = 0; i < 9; i++)
                cv_rect(226, 16 + i, (i <= 4 ? i : 8 - i) + 1, 1, COL_HI);
        } else {
            cv_rect(226, 17, 7, 7, COL_LABEL);
        }
        t[0] = 0;
        int_text(set.bpm, t);
        text_cat(t, " BPM");
        w = 220 - text_w(&FONT_XS, t);
        cv_text(w, 15, &FONT_XS, t, COL_LABEL);
        if (SKY.chord >= 0 && playing) {     /* the chord now, by its root's degree */
            w -= 8 + text_w(&FONT_XS, CHORD_NAME[SKY.chord]);
            cv_text(w, 15, &FONT_XS, CHORD_NAME[SKY.chord], COL_HI);
        }
        if (loop.state != LP_EMPTY || loop.pat || loop.next != loop.pat) {   /* the looper: its pattern (and the one
                                              * queued), LOOP, and where it is: bar.beat/bars */
            int32_t p = loop_place(), auto_ = loop.state == LP_REC && set.loop_bars >= LOOP_AUTO;
            uint16_t col = loop_recording() ? COL_REC : COL_LABEL;
            char x[8];
            t[0] = 'P';
            int_text(loop.pat + 1, t + 1);
            if (loop.next != loop.pat) {
                text_cat(t, ">");
                int_text(loop.next + 1, x);
                text_cat(t, x);
            }
            if (loop.state != LP_EMPTY)
                text_cat(t, " ");
            text_cat(t, loop.state == LP_PLAY && !set.loop_lvl ? "MUTE" : LOOP_STATE_NAME[loop.state]);
            if (p >= 0) {
                char x[8];
                int32_t beats = auto_ ? 4 : loop.len / BEAT_Q12, b = auto_ ? p % BAR_Q12 / BEAT_Q12 : p / BEAT_Q12, i;
                text_cat(t, " ");
                int_text(p / BAR_Q12 + 1, x);
                text_cat(t, x);
                text_cat(t, ".");
                int_text(p % BAR_Q12 / BEAT_Q12 + 1, x);
                text_cat(t, x);
                if (!auto_) {                /* (left out where it would reach the weather's name) */
                    char u[32];
                    u[0] = 0;
                    text_cat(u, t);
                    text_cat(u, "/");
                    int_text(loop.len / BAR_Q12, x);
                    text_cat(u, x);
                    if (w - 8 - text_w(&FONT_XS, u) >= name_end + 6) {
                        t[0] = 0;
                        text_cat(t, u);
                    }
                }
                for (i = 0; i < beats; i++) {   /* a line under the top line, a piece a beat, gaps at the bars */
                    int32_t x0 = i * 240 / beats, x1 = (i + 1) * 240 / beats - ((i + 1) % 4 == 0 ? 2 : 0);
                    cv_rect(x0, 29, x1 - x0, 2, i <= b ? col : COL_RULE);
                }
            }
            cv_text(w - 8 - text_w(&FONT_XS, t), 15, &FONT_XS, t, col);
        }
    }
    if (!intro_on)
        cv_rect(0, 31, 240, 1, COL_RULE);
    cv_blit(0, 0);
}

static void draw_footer(void)
{
    uint32_t k, now = plat_ms();
    char t[24];
    cv_begin(240, 32, COL_HEAD);
    if (intro_on) {                          /* (the boot: the knobs come after it) */
        cv_blit(0, 208);
        return;
    }
    cv_rect(0, 0, 240, 1, COL_RULE);
    for (k = 0; k < 4u; k++) {
        int32_t x = (int32_t)k * 60;
        int lit = ui.turned_at[k] && now - ui.turned_at[k] < 400u;
        const char *name = knob_name(k);   /* (in K1..K4's order) */
        if (k)
            cv_rect(x, 4, 1, 24, COL_RULE);
        cv_text(x + 5, 2, &FONT_XS, name, lit ? COL_HI : COL_LABEL);
        knob_value(k, t);
        cv_text(x + 5, 16, &FONT_XS, t, lit ? C_WHITE : COL_TEXT);
    }
    if (!sv.on && (ui.page == PAGE_EDIT || ui.page == PAGE_LEAD || ui.page == PAGE_SEQ || ui.page == PAGE_SEQ2 ||
                   ui.page == PAGE_SHAPE || ui.page == PAGE_LFO || ui.page == PAGE_KEY ||
                   ui.page == PAGE_KEY2))   /* two pages: which one this is */
        cv_text(222, 2, &FONT_XS,
                ui.page == PAGE_EDIT || ui.page == PAGE_SEQ || ui.page == PAGE_SHAPE || ui.page == PAGE_KEY ? "1/2" : "2/2",
                COL_HI);
    cv_blit(0, 208);
}

/* SAVE's screen, over the sky: SAVE (or a message) and what the keys do, then the settings and the eight sets, each
 * with its four patterns' lengths in bars */
static void draw_save(void)
{
    uint32_t r, q;
    char t[24];
    cv_begin(240, 32, COL_HEAD);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 8, &FONT_B, ui.msg[0], COL_LABEL);
        cv_text(x + 8, 8, &FONT_B, ui.msg[1], COL_HI);
    } else {
        cv_text(8, 8, &FONT_B, "SAVE", COL_TEXT);
        cv_text(232 - text_w(&FONT_XS, "SAVE: KEEP   EDIT: NAME"), 2, &FONT_XS, "SAVE: KEEP   EDIT: NAME", COL_HI);
        cv_text(232 - text_w(&FONT_XS, "HOME: BACK"), 15, &FONT_XS, "HOME: BACK", COL_LABEL);
    }
    cv_rect(0, 31, 240, 1, COL_RULE);
    cv_blit(0, 0);
    cv_begin(240, 176, RGB(3, 5, 12));
    for (r = 0; r <= APP_SETS; r++) {
        int32_t y = 2 + (int32_t)r * 19, sel = r == sv.row;
        if (sel) {
            cv_rect(0, y, 240, 19, RGB(22, 34, 62));
            cv_rect(0, y, 3, 19, COL_HI);
        }
        if (!r) {                            /* the settings: changed since kept, or as kept */
            const char *w = set_dirty ? "CHANGED" : "AS SAVED";
            cv_text(10, y + 2, &FONT_S, "SETTINGS", sel ? C_WHITE : COL_TEXT);
            cv_text(230 - text_w(&FONT_XS, w), y + 2, &FONT_XS, w, set_dirty ? COL_REC : COL_LABEL);
            continue;
        }
        int_text((int32_t)r, t);             /* its number (lit: the set last saved or loaded), its name */
        cv_text(10, y + 2, &FONT_S, t, sv.cur == r ? COL_HI : COL_LABEL);
        cv_text(24, y + 2, &FONT_S, !set_used(r - 1u) ? "" : sv.names[r - 1u][0] ? sv.names[r - 1u] : "UNNAMED",
                sel ? C_WHITE : sv.names[r - 1u][0] ? COL_TEXT : COL_LABEL);
        for (q = 0; q < APP_SET_PATS; q++) { /* its patterns: a box each, lit with its bars, or empty */
            int32_t bx = 128 + (int32_t)q * 27, b = sv.bars[r - 1u][q];
            if (b) {
                cv_rect(bx, y + 3, 24, 13, sel ? RGB(70, 120, 180) : RGB(40, 70, 112));
                int_text(b, t);
                cv_text(bx + 12 - text_w(&FONT_XS, t) / 2, y + 2, &FONT_XS, t, C_WHITE);
            } else {
                cv_rect(bx, y + 3, 24, 1, COL_RULE);
                cv_rect(bx, y + 15, 24, 1, COL_RULE);
                cv_rect(bx, y + 3, 1, 13, COL_RULE);
                cv_rect(bx + 23, y + 3, 1, 13, COL_RULE);
            }
        }
    }
    cv_blit(0, 32);
}

/* NAME: the name big with its cursor, what the black keys do, and the keyboard with what each key types */
static void draw_name(void)
{
    static const int8_t BLACK_AFTER[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};   /* the white key before each black */
    static const char BLACK_SIGN[5] = {'<', '_', '>', 'X', '#'};                    /* F# G# A#, C# D# */
    uint32_t i, j, n;
    int32_t x;
    char t[32], u[SET_NAME + 1];
    cv_begin(240, 32, COL_HEAD);
    if (plat_ms() < ui.msg_until) {
        x = cv_text(8, 8, &FONT_B, ui.msg[0], COL_LABEL);
        cv_text(x + 8, 8, &FONT_B, ui.msg[1], COL_HI);
    } else {
        cv_text(8, 8, &FONT_B, "NAME", COL_TEXT);
        cv_text(232 - text_w(&FONT_XS, "SAVE: KEEP"), 2, &FONT_XS, "SAVE: KEEP", COL_HI);
        cv_text(232 - text_w(&FONT_XS, "HOME: BACK"), 15, &FONT_XS, "HOME: BACK", COL_LABEL);
    }
    cv_rect(0, 31, 240, 1, COL_RULE);
    cv_blit(0, 0);
    cv_begin(240, 176, RGB(3, 5, 12));
    t[0] = 0;
    text_cat(t, nm.rename ? "RENAMING SET " : "SAVING TO SET ");
    int_text(nm.set + 1, t + nm_strlen(t));
    cv_text(8, 2, &FONT_XS, t, COL_LABEL);
    int_text(nm.len, t);
    text_cat(t, " / 12");
    cv_text(232 - text_w(&FONT_XS, t), 2, &FONT_XS, t, COL_LABEL);
    cv_rect(4, 20, 232, 36, RGB(14, 22, 40));
    for (i = 0; i < nm.cur; i++)             /* the cursor: under the character it is at (at the end: after them) */
        u[i] = nm.buf[i];
    u[i] = 0;
    x = 10 + text_w(&FONT_M, u);
    t[0] = nm.cur < nm.len && nm.buf[nm.cur] != ' ' ? nm.buf[nm.cur] : 'M';
    t[1] = 0;
    cv_rect(x, 50, nm.cur < nm.len ? text_w(&FONT_M, t) : 12, 3, COL_HI);
    if (nm.len)
        cv_text(10, 26, &FONT_M, nm.buf, C_WHITE);
    else
        cv_text(10, 26, &FONT_M, "SET", COL_RULE);
    cv_text(8, 62, &FONT_XS, "<  > MOVE     _ SPACE     X DELETE", COL_TEXT);
    cv_text(8, 76, &FONT_XS, nm.num ? "#  LETTERS   (KEYS: ONE EACH)" : "#  NUMBERS   (KEYS: TAP AGAIN FOR THE NEXT)",
            COL_LABEL);
    for (i = 0; i < 16u; i++) {              /* the white keys, what each types down it */
        const char *g = nm.num ? 0 : NM_ABC[i];
        int32_t kx = (int32_t)i * 15;
        cv_rect(kx + 1, 96, 13, 78, RGB(40, 52, 78));
        n = g ? (uint32_t)nm_strlen(g) : 1u;
        for (j = 0; j < n; j++) {
            t[0] = g ? g[j] : NM_NUM[i];
            t[1] = 0;
            cv_text(kx + 8 - text_w(&FONT_T, t) / 2, 122 + (int32_t)j * 12, &FONT_T, t, COL_TEXT);
        }
    }
    for (i = 0; i < 11u; i++) {              /* the black keys over them, their signs */
        int32_t kx = (BLACK_AFTER[i] + 1) * 15 - 5;
        uint32_t s = i < 3u ? i : i < 5u ? i : i < 8u ? i - 5u : i < 10u ? i - 5u : 0u;
        cv_rect(kx, 96, 10, 22, RGB(8, 10, 20));
        t[0] = BLACK_SIGN[s];
        t[1] = 0;
        cv_text(kx + 5 - text_w(&FONT_T, t) / 2, 100, &FONT_T, t, COL_HI);
    }
    cv_blit(0, 32);
}

void app_ui_init(void)
{
    static uint8_t booted;
    keys_sensing();
    if (!booted) {                           /* the first time: the intro goes on from the splash, over it */
        booted = 1;
        intro_on = 1;
        intro_t0 = plat_ms();
        intro_drift = 0.0f;
        ui.push = INTRO_GUST;                /* a soft gust blows through it (it dies away as ALGO's does), */
        ui.push_t = intro_t0;
        scene_wisps_burst(4);                /* swirling across from the start */
    } else {
        lcd_fill(0, 0, 240, 240, C_BLACK);
    }
    ui.hdr_dirty = ui.ftr_dirty = 1;
    ui.last_ms = plat_ms();
}

void app_frame(void)
{
    static uint32_t lit_until;
    uint32_t i, now = plat_ms(), t0 = plat_ticks24();
    sky_cfg_t c;
    input();
    speak();
    c = cfg_now();
    if (ui.push > 0.0f && now - ui.push_t > PUSH_HOLD_MS)   /* the gust by hand dies away */
        ui.push = fm_maxf(0.0f, ui.push - PUSH_FALL * (float)(now - ui.last_ms) * 0.001f);
    c.push = ui.push;
    sky_step(eng_clock_q12(), (float)(now - ui.last_ms) * 0.001f, &c, post);
    if (intro_on) {
        if (now - intro_t0 < 600u) {         /* the gust holds for the first part of it, then dies away */
            ui.push = fm_maxf(ui.push, INTRO_GUST);
            ui.push_t = now;
        }
        intro_drift += (SKY.wind_px * 0.6f + 8.0f) * (float)(now - ui.last_ms) * 0.001f;   /* (a drift of its own too) */
        if (now - intro_t0 >= INTRO_MS)
            intro_end();
    }
    {   /* the drone: on the chord's root (no progression: a snow note, every 4 or 8 bars), C2..B2; quiet while the
         * sky is stopped */
        static float sent_hz, sent_lvl = -1.0f;
        int pc = ((int)set.root + (playing ? sky_drone_pc(&c) : 0)) % 12;
        float hz = 65.406f * fm_exp2f((float)pc / 12.0f), lvl = playing ? level_gain(set.drone_lvl) : 0.0f;
        if (hz != sent_hz) {
            post_param(P_DRONE_HZ, hz);
            sent_hz = hz;
        }
        if (lvl != sent_lvl) {
            post_param(P_DRONE_LVL, lvl);
            sent_lvl = lvl;
        }
    }
    ui.last_ms = now;
    ui.frame++;
    if ((playing ? SKY.chord : -1) != ui.hdr_chord)   /* the progression moved on */
        ui.hdr_dirty = 1;
    {                                        /* the looper's place, in the top line: a beat on (recording: a step) */
        static int32_t shown = -2;
        int32_t p = loop_place(), b = loop_ticking() ? (int32_t)(eng_clock_q12() >> 12) : p < 0 ? -1 : p / BEAT_Q12;
        if (b != shown) {
            shown = b;
            ui.hdr_dirty |= !sv.on;
        }
    }
    for (i = 0; i < 4u; i++)                 /* a knob's light goes out */
        if (ui.turned_at[i] && now - ui.turned_at[i] < 500u && ui.turned_at[i] + 400u > lit_until)
            lit_until = ui.turned_at[i] + 400u;
    if (lit_until && now >= lit_until) {
        lit_until = 0;
        ui.ftr_dirty = 1;
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.hdr_dirty = 1;
    }
    if (sv.on) {                             /* SAVE's screen, or NAME, over it all (the sky goes on, not drawn) */
        if (ui.hdr_dirty || ui.ftr_dirty) {
            ui.hdr_dirty = 0;
            if (nm.on)
                draw_name();
            else
                draw_save();
        }
        if (ui.ftr_dirty) {
            ui.ftr_dirty = 0;
            draw_footer();
        }
    } else {
        if (ui.hdr_dirty) {
            ui.hdr_dirty = 0;
            draw_header();
        }
        if (ui.ftr_dirty) {
            ui.ftr_dirty = 0;
            draw_footer();
        }
        if (ui.frame & 1u)                   /* the sky at 30 frames a second: the panel's bus is not free */
            draw_sky();
    }
    t0 = plat_ticks24() - t0;
    if (t0 > ui.frame_max_t24)
        ui.frame_max_t24 = t0;
}

/* ------------------------------------------------------------ companion --- */
int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj)
{
    if (obj >= OBJ_PAT0) {                   /* a set's pattern: what the sets hold, again */
        save_scan();
        ui.hdr_dirty = ui.ftr_dirty = 1;
        return;
    }
    if (obj != OBJ_SETTINGS)
        return;
    settings_load();
    engine_settings();
    set_dirty = 0;
    ui.hdr_dirty = ui.ftr_dirty = 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    eng_stats_t s;
    uint32_t i;
    float m = 0.0f;
    eng_get_stats(&s);
    if (!strcmp(what, "weather"))
        *got = set.weather;
    else if (!strcmp(what, "root"))
        *got = set.root;
    else if (!strcmp(what, "scale"))
        *got = set.scale;
    else if (!strcmp(what, "bpm"))
        *got = set.bpm;
    else if (!strcmp(what, "amount"))
        *got = set.amount;
    else if (!strcmp(what, "wind"))
        *got = set.wind;
    else if (!strcmp(what, "space"))
        *got = set.space;
    else if (!strcmp(what, "bells"))
        *got = set.bells;
    else if (!strcmp(what, "rhythm"))
        *got = set.rhythm;
    else if (!strcmp(what, "steps"))
        *got = set.steps;
    else if (!strcmp(what, "chimes"))
        *got = set.chimes;
    else if (!strcmp(what, "prog"))
        *got = set.prog;
    else if (!strcmp(what, "change"))
        *got = set.change;
    else if (!strcmp(what, "chord"))
        *got = SKY.chord;
    else if (!strcmp(what, "split"))
        *got = set.split;
    else if (!strcmp(what, "latch"))
        *got = set.latch;
    else if (!strcmp(what, "bass"))
        *got = set.bass;
    else if (!strcmp(what, "snow_bass"))
        *got = set.snow_bass;
    else if (!strcmp(what, "lvl_lead"))
        *got = set.lvl_lead;
    else if (!strcmp(what, "lvl_bass"))
        *got = set.lvl_bass;
    else if (!strcmp(what, "lvl_snow"))
        *got = set.lvl_snow;
    else if (!strcmp(what, "vel"))
        *got = set.vel;
    else if (!strcmp(what, "filter"))
        *got = ui.filter;
    else if (!strcmp(what, "push"))
        *got = (int)(ui.push * 100.0f + 0.5f);
    else if (!strcmp(what, "wisps"))
        *got = (int)wisps_on();
    else if (!strcmp(what, "drone"))
        *got = set.drone;
    else if (!strcmp(what, "drone_lvl"))
        *got = set.drone_lvl;
    else if (!strcmp(what, "lead"))
        *got = set.lead;
    else if (!strcmp(what, "intro"))
        *got = intro_on;
    else if (!strcmp(what, "loop_state"))
        *got = loop.state;
    else if (!strcmp(what, "loop_notes"))
        *got = (int)loop.notes;
    else if (!strcmp(what, "loop_played"))
        *got = (int)loop.played;
    else if (!strcmp(what, "loop_bars"))
        *got = loop.len / BAR_Q12;
    else if (!strcmp(what, "loop_sounding")) {
        *got = 0;
        for (i = 0; i < LOOP_VOICES; i++)
            *got += loop.v[i].on;
    } else if (!strcmp(what, "name_on"))
        *got = nm.on;
    else if (!strcmp(what, "name_len"))
        *got = nm.len;
    else if (!strcmp(what, "set1_name_len"))
        *got = (int)nm_strlen(sv.names[0]);
    else if (!strcmp(what, "set1_name_c0"))
        *got = sv.names[0][0];
    else if (!strcmp(what, "set1_name_c1"))
        *got = sv.names[0][1];
    else if (!strcmp(what, "sh_att"))
        *got = set.sh_att;
    else if (!strcmp(what, "sh_dec"))
        *got = set.sh_dec;
    else if (!strcmp(what, "sh_tone"))
        *got = set.sh_tone;
    else if (!strcmp(what, "sh_apply"))
        *got = set.sh_apply;
    else if (!strcmp(what, "lfo_rate"))
        *got = set.lfo_rate;
    else if (!strcmp(what, "lfo_depth"))
        *got = set.lfo_depth;
    else if (!strcmp(what, "lfo_target"))
        *got = set.lfo_target;
    else if (!strcmp(what, "lfo_wave"))
        *got = set.lfo_wave;
    else if (!strcmp(what, "loop_pat"))
        *got = loop.pat + 1;
    else if (!strcmp(what, "loop_next"))
        *got = loop.next + 1;
    else if (!strcmp(what, "loop_clicks"))
        *got = (int)loop.clicks;
    else if (!strcmp(what, "loop_click"))
        *got = set.loop_click;
    else if (!strcmp(what, "loop_count"))
        *got = set.loop_count;
    else if (!strcmp(what, "save_on"))
        *got = sv.on;
    else if (!strcmp(what, "save_row"))
        *got = sv.row;
    else if (!strcmp(what, "sets_used")) {
        *got = 0;
        for (i = 0; i < APP_SETS; i++)
            *got += set_used(i);
    } else if (!strcmp(what, "set1_notes")) {
        *got = 0;
        for (i = 0; i < APP_SET_PATS; i++)
            *got += sv.notes[0][i];
    } else if (!strcmp(what, "loop_q"))
        *got = set.loop_q;
    else if (!strcmp(what, "loop_lvl"))
        *got = set.loop_lvl;
    else if (!strcmp(what, "sensing"))
        *got = touch_is_on();
    else if (!strcmp(what, "key_lights"))
        *got = (int)land_count;
    else if (!strcmp(what, "sounding")) {
        uint32_t m = ui.sounding, c = 0;
        for (; m; m &= m - 1u)
            c++;
        *got = (int)c;
    } else if (!strcmp(what, "setting"))
        *got = set.setting;
    else if (!strcmp(what, "tod"))
        *got = set.tod;
    else if (!strcmp(what, "lock"))
        *got = set.lock;
    else if (!strncmp(what, "key_note", 8)) {     /* key_noteN: the note key N plays now (-1: none) */
        uint32_t k = 0;
        const char *q = what + 8;
        while (*q >= '0' && *q <= '9')
            k = k * 10u + (uint32_t)(*q++ - '0');
        k %= NKEYS;
        *got = key_pitch(k, key_part_now(k) == PART_BASS);
    } else if (!strcmp(what, "tod_ph"))             /* the time of day's phase, x100 (NIGHT 0, DAWN 100, DAY 200, DUSK 300) */
        *got = (int)(tod_ph * 100.0f + 0.5f);
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "playing"))
        *got = playing;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "flakes")) {          /* falling now */
        *got = 0;
        for (i = 0; i < SKY_FLAKES; i++)
            *got += SKY.f[i].on;
    } else if (!strcmp(what, "visible")) {       /* falling where the screen shows them */
        *got = 0;
        for (i = 0; i < SKY_FLAKES; i++)
            *got += SKY.f[i].on && SKY.f[i].draw_x >= 0.0f && SKY.f[i].draw_x < (float)SKY_W &&
                    SKY.f[i].draw_y >= 0.0f && SKY.f[i].draw_y < (float)SKY_H;
    } else if (!strcmp(what, "spawned"))
        *got = (int)SKY.spawned;
    else if (!strcmp(what, "landed"))
        *got = (int)SKY.landed;
    else if (!strcmp(what, "sky_notes"))
        *got = (int)SKY.notes;
    else if (!strcmp(what, "drone_pc"))
        *got = SKY.dr_pc;
    else if (!strcmp(what, "drone_moves"))
        *got = (int)SKY.dr_moves;
    else if (!strcmp(what, "sky_chorded"))
        *got = (int)SKY.chorded;
    else if (!strcmp(what, "sky_dyads"))
        *got = (int)SKY.dyads;

    else if (!strcmp(what, "percs"))
        *got = (int)s.percs;
    else if (!strcmp(what, "notes"))              /* started by the engine */
        *got = (int)s.notes;
    else if (!strcmp(what, "voices"))
        *got = (int)s.active;
    else if (!strcmp(what, "held"))
        *got = (int)s.held;
    else if (!strcmp(what, "late"))
        *got = (int)s.late;
    else if (!strcmp(what, "drops"))
        *got = (int)(s.drops + SKY.emit_fails);
    else if (!strcmp(what, "offset"))            /* the last landing's start, samples after its step began */
        *got = s.last_offset;
    else if (!strcmp(what, "midi_pending"))
        *got = (int)midi_pending;
    else if (!strcmp(what, "drift")) {           /* the deepest snow, px */
        for (i = 0; i < SKY_W; i++)
            m = fm_maxf(m, SKY.drift[i]);
        *got = (int)m;
    } else if (!strcmp(what, "ice")) {
        *got = 0;
        for (i = 0; i < SKY_W; i++)
            *got = SKY.ice[i] > *got ? SKY.ice[i] : *got;
    } else
        return 0;
    return 1;
}
#endif
