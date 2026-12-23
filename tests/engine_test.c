/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's engine and sky on the PC (tests/run_tests.sh): notes start on their step's first sample, no note is left
 * sounding (released, stopped, the weather changed, panic), the queue and the voices take overload, the output stays
 * finite and bounded, and the sky lands its notes on the grid, in the key. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsp/engine.h"
#include "sky.h"

static int16_t rv[ENG_REVERB_LEN];
static float L[ENG_MAX_BLOCK], R[ENG_MAX_BLOCK];
static int fails;

#define CHECK(c, ...)                                                                                                 \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

static eng_stats_t stats(void)
{
    eng_stats_t s;
    eng_get_stats(&s);
    return s;
}

static void param(int id, float v)
{
    eng_ev_t e = {EV_PARAM, (uint8_t)id, 0, 0, ENG_NOW, v, 0};
    CHECK(eng_post(&e), "param posted");
}

static void ev_d(int type, int a, int b, int c, uint32_t step, float f, int d)
{
    eng_ev_t e = {(uint8_t)type, (uint8_t)a, (uint8_t)b, (uint8_t)c, step, f, (uint8_t)d};
    eng_post(&e);
}

static void ev(int type, int a, int b, int c, uint32_t step, float f) { ev_d(type, a, b, c, step, f, 0); }

/* n frames; returns the index of the first non-silent sample (from *t, the running sample count), or -1 */
static long run(uint32_t n, long *t, float *peak)
{
    long first = -1;
    while (n) {
        uint32_t k = n > ENG_MAX_BLOCK ? ENG_MAX_BLOCK : n, i;
        eng_render(L, R, k, 0, 0);
        for (i = 0; i < k; i++) {
            float a = fabsf(L[i]) > fabsf(R[i]) ? fabsf(L[i]) : fabsf(R[i]);
            CHECK(isfinite(L[i]) && isfinite(R[i]), "finite output at %ld", *t + (long)i);
            if (a > 0.0f && first < 0)
                first = *t + (long)i;
            if (peak && a > *peak)
                *peak = a;
        }
        *t += (long)k;
        n -= k;
    }
    return first;
}

static void quiet_engine(void)            /* no reverb, no air: what sounds is the notes */
{
    eng_init(rv);
    param(P_SPACE, 0.0f);
}

static void test_on_the_step(void)
{
    static const float SPS[] = {1000.0f, 7875.0f, 3675.5f};
    uint32_t k;
    for (k = 0; k < 3u; k++) {
        long t = 0, first;
        uint32_t step = 3;
        quiet_engine();
        param(P_SPS, SPS[k]);
        ev(EV_NOTE, 72, 110, VX_FLURRY, step, 0.0f);   /* posted well ahead of its step */
        first = run(256, &t, 0);
        CHECK(first < 0, "silence before the step (sps %.1f)", (double)SPS[k]);
        first = run((uint32_t)(SPS[k] * 4.0f), &t, 0);
        {
            long want = (long)ceilf(SPS[k] * (float)step);
            CHECK(first >= want - 1 && first <= want + 1, "sps %.1f: the note starts at %ld, its step at %ld",
                  (double)SPS[k], first, want);
        }
        CHECK(stats().late == 0, "nothing late");
        CHECK(stats().last_offset == 0, "the note started as its step began");
        CHECK(stats().notes == 1, "one note");
    }
}

static void test_late(void)
{
    long t = 0;
    quiet_engine();
    param(P_SPS, 1000.0f);
    run(5000, &t, 0);
    ev(EV_NOTE, 60, 100, VX_RAIN, 2, 0.0f);    /* step 2 was long ago: played at once, and counted */
    run(256, &t, 0);
    CHECK(stats().late == 1, "a late event counted (%u)", stats().late);
    CHECK(stats().notes == 1, "and played");
}

static void test_no_stuck_notes(void)
{
    long t = 0;
    int k, kind;
    for (kind = 0; kind < VX_N; kind++) {     /* keys held then let go, in every voice: all free again */
        quiet_engine();
        for (k = 0; k < 6; k++)
            ev(EV_KEY_ON, 60 + k, 100, kind, ENG_NOW, 0.0f);
        run(ENG_SR / 2, &t, 0);
        CHECK(stats().held == 6, "kind %d: six keys held (%u)", kind, stats().held);
        for (k = 0; k < 6; k++)
            ev(EV_KEY_OFF, 60 + k, 0, 0, ENG_NOW, 0.0f);
        run(ENG_SR * 16, &t, 0);
        CHECK(stats().active == 0, "kind %d: every voice free after the keys let go (%u)", kind, stats().active);
    }
    quiet_engine();                           /* stopped: held keys, ringing notes and scheduled ones all end */
    param(P_SPS, 2000.0f);
    for (k = 0; k < 8; k++)
        ev(EV_KEY_ON, 50 + k, 90, VX_FREEZE, ENG_NOW, 0.0f);
    for (k = 0; k < 8; k++)
        ev(EV_NOTE, 70 + k, 90, VX_FREEZE, ENG_NOW, 0.0f);
    for (k = 0; k < 8; k++)
        ev(EV_NOTE, 70 + k, 90, VX_FLURRY, (uint32_t)(5 + k), 0.0f);
    run(ENG_SR / 4, &t, 0);
    ev(EV_ALL_OFF, 0, 0, 0, ENG_NOW, 0.0f);
    run(ENG_SR, &t, 0);
    CHECK(stats().active == 0, "all off: every voice free within a second (%u)", stats().active);
    CHECK(stats().held == 0, "all off: no key still held");
    {
        uint32_t before = stats().notes;
        run(ENG_SR * 2, &t, 0);
        CHECK(stats().notes == before, "all off: the scheduled notes dropped (%u started)", stats().notes - before);
    }
    quiet_engine();                           /* panic: silent at the next block */
    for (k = 0; k < 12; k++)
        ev(EV_KEY_ON, 50 + k, 120, VX_WET, ENG_NOW, 0.0f);
    ev(EV_PERC, PERC_BELLS, 120, 0, ENG_NOW, 0.0f);
    run(2000, &t, 0);
    eng_panic();
    run(256, &t, 0);
    {
        float peak = 0.0f;
        run(256, &t, &peak);
        CHECK(stats().active == 0 && peak == 0.0f, "panic: silence (voices %u, peak %g)", stats().active, (double)peak);
    }
}

/* every voice busy with landings: a key pressed then keeps its voice through the landings that follow, and a note
 * that has only just begun is not the one taken next */
/* a dense sky: at most LAND_MAX (10) landings sound at once, and a key still finds a voice on top of them */
static void test_land_cap(void)
{
    long t = 0;
    int k;
    quiet_engine();
    for (k = 0; k < ENG_VOICES; k++)
        ev(EV_NOTE, 48 + k, 60, VX_ICEFOG, ENG_NOW, 0.0f);   /* long notes: none ends in the test */
    run(ENG_SR / 10, &t, 0);
    CHECK(stats().active <= 10u, "at most 10 landings sound (%u)", stats().active);
    ev(EV_KEY_ON, 60, 100, ENG_KIND(VX_FLURRY, PART_LEAD), ENG_NOW, 0.0f);
    run(64, &t, 0);
    CHECK(stats().held == 1 && stats().active <= 11u, "a key sounds over them (%u held, %u in all)", stats().held,
          stats().active);
    ev(EV_KEY_OFF, 60, 0, 0, ENG_NOW, 0.0f);
}

static void test_keys_kept(void)
{
    long t = 0;
    int k;
    quiet_engine();
    for (k = 0; k < ENG_VOICES; k++)
        ev(EV_NOTE, 60 + k, 100, VX_FLURRY, ENG_NOW, 0.0f);
    run(ENG_SR / 4, &t, 0);
    ev(EV_KEY_ON, 50, 30, ENG_KIND(VX_FLURRY, PART_LEAD), ENG_NOW, 0.0f);
    run(64, &t, 0);
    for (k = 0; k < 40; k++) {               /* landings, one every 10 ms */
        ev(EV_NOTE, 70 + k % 12, 110, VX_FLURRY, ENG_NOW, 0.0f);
        run(441, &t, 0);
        CHECK(stats().held == 1, "the key keeps its voice through landing %d", k);
    }
    ev(EV_KEY_OFF, 50, 0, 0, ENG_NOW, 0.0f);
    quiet_engine();
    for (k = 0; k < ENG_VOICES; k++)
        ev(EV_NOTE, 60 + k, 100, VX_FLURRY, ENG_NOW, 0.0f);
    run(ENG_SR / 2, &t, 0);
    ev(EV_KEY_ON, 40, 1, ENG_KIND(VX_BASS_BOWED, PART_BASS), ENG_NOW, 0.0f);   /* a slow attack: quiet a while */
    for (k = 0; k < 8; k++) {
        ev(EV_NOTE, 72 + k, 100, VX_FLURRY, ENG_NOW, 0.0f);
        run(64, &t, 0);
    }
    CHECK(stats().held == 1, "a key still rising is not taken by the next landings (%u held)", stats().held);
    ev(EV_KEY_OFF, 40, 0, 0, ENG_NOW, 0.0f);
    run(ENG_SR * 4, &t, 0);
}

/* CHORDS: a key's chord is three voices that end together at its key's off, and only its own, though two chords
 * share notes; the looper's likewise; a landing's chord fades by itself */
static void test_key_chords(void)
{
    long t = 0;
    quiet_engine();
    ev_d(EV_KEY_ON, 60, 100, ENG_KIND(VX_FLURRY, PART_LEAD), ENG_NOW, 0.0f, ENG_CHORD(4, 7));   /* C E G */
    ev_d(EV_KEY_ON, 64, 100, ENG_KIND(VX_FLURRY, PART_LEAD), ENG_NOW, 0.0f, ENG_CHORD(3, 7));   /* E G B */
    run(2048, &t, 0);
    CHECK(stats().held == 6, "two keys' chords: six voices held (%u)", stats().held);
    ev(EV_KEY_OFF, 60, 0, 0, ENG_NOW, 0.0f);
    run(2048, &t, 0);
    CHECK(stats().held == 3, "one key let go: the other's chord kept whole (%u held)", stats().held);
    ev_d(EV_LOOP_ON, 64, 90, ENG_KIND(VX_FLURRY, PART_LEAD), ENG_NOW, 0.0f, ENG_CHORD(3, 7));
    run(2048, &t, 0);
    CHECK(stats().held == 6, "the loop's chord on the key's note: both held (%u)", stats().held);
    ev(EV_LOOP_OFF, 64, 0, 0, ENG_NOW, 0.0f);
    run(2048, &t, 0);
    CHECK(stats().held == 3, "the loop's off leaves the key's chord (%u held)", stats().held);
    ev(EV_KEY_OFF, 64, 0, 0, ENG_NOW, 0.0f);
    ev_d(EV_KEY_ON, 70, 100, ENG_KIND(VX_CRUNCH, PART_LEAD), ENG_NOW, 0.0f, ENG_CHORD(4, 7));
    run(2048, &t, 0);
    CHECK(stats().held == 1, "a footstep is never a chord (%u held)", stats().held);
    ev(EV_KEY_OFF, 70, 0, 0, ENG_NOW, 0.0f);
    ev_d(EV_NOTE, 72, 100, VX_FLURRY, ENG_NOW, 0.0f, ENG_CHORD(4, 7));
    run(2048, &t, 0);
    CHECK(stats().active >= 3 && stats().held == 0, "a landing's chord: three voices, none held (%u)", stats().active);
    run(ENG_SR * 12, &t, 0);                 /* (a FLURRY note rings ~8 s to silence) */
    CHECK(stats().active == 0, "every chord's voices end (%u left, %u held)", stats().active, stats().held);
}

static void test_overload(void)
{
    long t = 0;
    int k;
    quiet_engine();
    for (k = 0; k < 40; k++)
        ev(EV_NOTE, 40 + k, 100, VX_CHIME, ENG_NOW, 0.0f);
    run(512, &t, 0);
    CHECK(stats().active <= ENG_VOICES, "at most the pool sounds (%u)", stats().active);
    CHECK(stats().steals >= 40 - ENG_VOICES, "the quietest taken (%u steals)", stats().steals);
    quiet_engine();
    for (k = 0; k < 300; k++)                 /* a queue never read fills, refuses, and recovers */
        ev(EV_NOTE, 60, 80, VX_RAIN, ENG_NOW, 0.0f);
    CHECK(stats().drops >= 300 - 128, "the full queue refused (%u)", stats().drops);
    run(4096, &t, 0);
    {
        eng_ev_t e = {EV_NOTE, 61, 80, VX_RAIN, ENG_NOW, 0.0f, 0};
        CHECK(eng_post(&e), "the queue takes events again");
    }
}

static void test_soak(void)               /* everything at once, at random, for two minutes: finite, bounded */
{
    long t = 0;
    float peak = 0.0f;
    uint32_t s, r = 12345u;
    eng_init(rv);
    param(P_SPACE, 1.0f);
    param(P_WIND, 1.0f);
    param(P_WHISTLE, 1.0f);
    param(P_HISS, 1.0f);
    param(P_BELLS, 1.0f);
    param(P_STEPS, 1.0f);
    param(P_DETUNE, 1.0f);
    param(P_SPS, 3000.0f);
    for (s = 0; s < 120u * 20u; s++) {
        r = r * 1664525u + 1013904223u;
        switch ((r >> 24) % 6u) {
        case 0:
            ev(EV_NOTE, 36 + (int)((r >> 8) % 70u), 1 + (int)((r >> 4) % 127u), (int)((r >> 16) % VX_N), ENG_NOW,
               0.0f);
            break;
        case 1:
            ev(EV_PERC, (int)((r >> 8) % PERC_N), 127, 0, ENG_NOW, 0.5f);
            break;
        case 2:
            ev(EV_KEY_ON, 50 + (int)((r >> 8) % 30u), 127, (int)((r >> 16) % VX_N), ENG_NOW, 0.0f);
            break;
        case 3:
            ev(EV_KEY_OFF, 50 + (int)((r >> 8) % 30u), 0, 0, ENG_NOW, 0.0f);
            break;
        case 4:
            param(P_MUFFLE, (float)((r >> 8) % 100u) / 100.0f);
            break;
        default:
            param(P_WHISTLE_HZ, 100.0f + (float)((r >> 8) % 3000u));
            break;
        }
        run(ENG_SR / 20, &t, &peak);
    }
    CHECK(peak <= 1.0f, "bounded (peak %g)", (double)peak);
    CHECK(peak > 0.05f, "and it sounded (peak %g)", (double)peak);
}

/* ------------------------------------------------------------------ the sky --- */
static eng_ev_t got[4096];
static int ngot;
static int capture(const eng_ev_t *e)
{
    if (ngot < 4096)
        got[ngot++] = *e;
    return eng_post(e);
}

static const uint8_t GRID[W_N] = {2, 2, 4, 2, 1, 2, 2, 1, 4, 2, 2, 1};

static void sky_run(sky_cfg_t *c, float seconds, long *t)
{
    uint32_t frames = (uint32_t)(seconds * 60.0f), f;
    for (f = 0; f < frames; f++) {
        sky_step(eng_clock_q12(), 1.0f / 60.0f, c, capture);
        run(ENG_SR / 60, t, 0);
    }
}

static void test_sky(void)
{
    int w;
    for (w = 0; w < W_N; w++) {
        sky_cfg_t c = {(uint8_t)w, 2, 6, R_GALLOP, 1, 96.0f, 0.7f, 0.5f, 0.5f, 0.5f, 0.0f, 0, 0, 0.0f, 0.0f, 0};
        long t = 0;
        int i, notes = 0, offgrid = 0, ahead = 0, early = 0, perc = 0;
        float maxd = 0.0f;
        uint32_t k;
        eng_init(rv);
        sky_init(77u + (uint32_t)w);
        param(P_SPS, sky_sps(c.bpm));
        ngot = 0;
        sky_run(&c, 40.0f, &t);
        for (i = 0; i < ngot; i++) {
            if (got[i].type == EV_PERC)
                perc++;
            if (got[i].type != EV_NOTE || got[i].c != (uint8_t)w)
                continue;
            notes++;
            if (got[i].step % GRID[w] && w != W_GRAUPEL && w != W_HAIL)   /* (their bounces land between) */
                offgrid++;
            /* JINGLE BELLS from D: D E F# G A */
            {
                int pc = (got[i].a + 12 - 2) % 12;
                CHECK(pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7, "%s: note %d in the key",
                      WEATHER_NAME[w], got[i].a);
            }
        }
        (void)ahead;
        (void)early;
        CHECK(notes > 10, "%s: landings play (%d)", WEATHER_NAME[w], notes);
        CHECK(offgrid == 0, "%s: %d landings off the grid", WEATHER_NAME[w], offgrid);
        CHECK(perc > 10, "%s: the bells and steps play (%d)", WEATHER_NAME[w], perc);
        CHECK(stats().late == 0, "%s: no landing late (%u)", WEATHER_NAME[w], stats().late);
        CHECK(stats().drops == 0 && SKY.emit_fails == 0, "%s: nothing dropped", WEATHER_NAME[w]);
        for (k = 0; k < SKY_W; k++)
            maxd = SKY.drift[k] > maxd ? SKY.drift[k] : maxd;
        if (w == W_POWDER || w == W_FLURRY || w == W_WET)
            CHECK(maxd > 4.0f, "%s: the snow piles up (%.1f px)", WEATHER_NAME[w], (double)maxd);
        if (w == W_FREEZE) {
            uint32_t ice = 0;
            for (k = 0; k < SKY_W; k++)
                ice += SKY.ice[k] > 0u;
            CHECK(ice > 40u, "FREEZING RAIN glazes the ground (%u columns)", ice);
        }
        /* stopped: no flake left, every note let go, and the ground stays */
        c.playing = 0;
        ngot = 0;
        sky_run(&c, 0.1f, &t);
        {
            int all_off = 0;
            for (i = 0; i < ngot; i++)
                all_off += got[i].type == EV_ALL_OFF;
            CHECK(all_off == 1, "%s: the stop let every note go", WEATHER_NAME[w]);
        }
        sky_run(&c, 3.0f, &t);
        for (i = 0, k = 0; i < SKY_FLAKES; i++)
            k += SKY.f[i].on;
        CHECK(k == 0, "%s: stopped, nothing falls (%u)", WEATHER_NAME[w], k);
        CHECK(stats().active == 0, "%s: stopped, silent within 3 s (%u voices)", WEATHER_NAME[w], stats().active);
        if (w == W_POWDER || w == W_FLURRY || w == W_WET) {
            float d = 0.0f;
            for (k = 0; k < SKY_W; k++)
                d = SKY.drift[k] > d ? SKY.drift[k] : d;
            CHECK(d > 3.0f, "%s: the snow stays when the sky stops", WEATHER_NAME[w]);
        }
    }
    {                                         /* rain melts the snow */
        sky_cfg_t c = {W_WET, 0, 0, R_QUARTER, 1, 120.0f, 1.0f, 0.2f, 0.0f, 0.0f, 0.0f, 0, 0, 0.0f, 0.0f, 0};
        long t = 0;
        float before = 0.0f, after = 0.0f;
        uint32_t k;
        eng_init(rv);
        sky_init(5u);
        param(P_SPS, sky_sps(c.bpm));
        sky_run(&c, 40.0f, &t);
        for (k = 0; k < SKY_W; k++)
            before += SKY.drift[k];
        c.weather = W_RAIN;
        sky_run(&c, 30.0f, &t);
        for (k = 0; k < SKY_W; k++)
            after += SKY.drift[k];
        CHECK(after < before * 0.5f, "rain melts the drifts (%.0f -> %.0f)", (double)before, (double)after);
    }
    {                                         /* the weather changed: the old sky's notes all let go */
        sky_cfg_t c = {W_FREEZE, 0, 0, R_QUARTER, 1, 120.0f, 1.0f, 0.2f, 0.0f, 0.0f, 0.0f, 0, 0, 0.0f, 0.0f, 0};
        long t = 0;
        int i, all_off = 0;
        eng_init(rv);
        sky_init(9u);
        param(P_SPS, sky_sps(c.bpm));
        sky_run(&c, 10.0f, &t);
        ngot = 0;
        c.weather = W_HAIL;
        sky_run(&c, 0.05f, &t);
        for (i = 0; i < ngot; i++)
            all_off += got[i].type == EV_ALL_OFF;
        CHECK(all_off == 1, "a weather change lets every note go");
    }
}

static void test_scales(void)
{
    sky_cfg_t c;
    int s, x, last;
    memset(&c, 0, sizeof c);
    c.weather = W_FLURRY;
    for (s = 0; s < NSCALES; s++) {          /* low notes on the left, rising across the screen */
        c.scale = (uint8_t)s;
        last = -1;
        for (x = 0; x < SKY_W; x++) {
            int n = sky_note_at(&c, (float)x);
            CHECK(n >= last, "%s: the notes rise left to right (%d after %d at x %d)", SCALE_NAME[s], n, last, x);
            last = n;
        }
        CHECK(sky_note_at(&c, -1.0f) < 0 && sky_note_at(&c, (float)SKY_W) < 0, "%s: off the screen, silent",
              SCALE_NAME[s]);
    }
}

/* CHORDS: every landing and chime is a note of the chord its step falls in, the notes still rise from left to right
 * whatever the chord, and the progression moves on */
static void test_chords(void)
{
    int s, p, ch, x, last;
    for (s = 0; s < NSCALES; s++)
        for (p = 1; p < NPROGS; p++) {
            sky_cfg_t c = {W_FLURRY, 4, (uint8_t)s, R_QUARTER, 1, 160.0f, 0.8f, 0.3f, 0.0f, 0.0f, 1.0f, (uint8_t)p, 0, 0.0f,
                           1.0f, 0};
            long t = 0;
            int i, notes = 0, outside = 0, seen = 0, roots = 0, chords = 0, landings = 0, dyads = 0;
            eng_init(rv);
            sky_init(31u + (uint32_t)(s * NPROGS + p));
            param(P_SPS, sky_sps(c.bpm));
            ngot = 0;
            sky_run(&c, 16.0f, &t);          /* ten bars at 160 BPM: two rounds of a four-chord progression */
            for (i = 0; i < ngot; i++) {
                if (got[i].type != EV_NOTE)
                    continue;
                notes++;
                outside += !sky_chord_has(&c, got[i].step, got[i].a);
                ch = sky_chord_at(&c, got[i].step);
                landings += got[i].c == W_FLURRY;
                if (got[i].c == W_FLURRY && got[i].d) {   /* a landing: the chord playing now, from its note up */
                    chords++;
                    if (p != (int)PROG_RANDOM)   /* (RANDOM's chords are the parent scale's: a note the scale leaves out) */
                        outside += !sky_chord_has(&c, got[i].step, got[i].a + (got[i].d & 15)) +
                                   !sky_chord_has(&c, got[i].step, got[i].a + (got[i].d >> 4));
                    if (got[i].d >> 4) {
                        CHECK((got[i].d & 15) < (got[i].d >> 4) && (got[i].d >> 4) <= 9, "%s %s: a close chord (%02x)",
                              SCALE_NAME[s], PROG_NAME[p], got[i].d);
                    } else {                 /* RANDOM's two notes */
                        dyads++;
                        CHECK(p == (int)PROG_RANDOM && (got[i].d & 15) >= 1 && (got[i].d & 15) <= 9,
                              "%s %s: a two-note chord, RANDOM's (%02x)", SCALE_NAME[s], PROG_NAME[p], got[i].d);
                    }
                }
                if (got[i].c == ENG_KIND(VX_BASS0, PART_BASS)) {   /* the chord's root, in the bass, as it begins */
                    roots++;
                    CHECK(got[i].step % 16u == 0u, "%s %s: the root on the bar (step %u)", SCALE_NAME[s], PROG_NAME[p],
                          (unsigned)got[i].step);
                    CHECK((got[i].a + 120 - 4 - sky_chord_pc(&c, ch)) % 12 == 0, "%s %s: the bass is the chord's root",
                          SCALE_NAME[s], PROG_NAME[p]);
                }
                if (ch >= 0)
                    seen |= 1 << ch;
            }
            CHECK(notes > 20, "%s %s: notes play (%d)", SCALE_NAME[s], PROG_NAME[p], notes);
            if (p == (int)PROG_RANDOM) {     /* no progression: the whole scale, about half chords (some two notes) */
                CHECK(outside == 0 && seen == 0 && roots == 0, "%s RANDOM: no progression (%d %d %d)", SCALE_NAME[s],
                      outside, seen, roots);
                CHECK(chords * 10 >= landings * 3 && chords * 10 <= landings * 7,
                      "%s RANDOM: about half the landings chords (%d of %d)", SCALE_NAME[s], chords, landings);
                CHECK(dyads > 0 && dyads < chords, "%s RANDOM: some chords two notes (%d of %d)", SCALE_NAME[s], dyads,
                      chords);
                continue;
            }
            CHECK(outside == 0, "%s %s: %d notes outside their chord", SCALE_NAME[s], PROG_NAME[p], outside);
            for (i = 0, ch = 0; i < 7; i++)
                ch += seen >> i & 1;
            CHECK(ch >= 2, "%s %s: the chords change (%d seen)", SCALE_NAME[s], PROG_NAME[p], ch);
            CHECK(roots >= 8, "%s %s: a root for each chord (%d)", SCALE_NAME[s], PROG_NAME[p], roots);
            CHECK(chords > 15 && chords == landings && dyads == 0, "%s %s: the landings play chords (%d of %d)",
                  SCALE_NAME[s], PROG_NAME[p], chords, landings);
            for (ch = 0; ch < 7; ch++) {     /* each chord: still low on the left, high on the right */
                SKY.chord = (int8_t)ch;
                last = -1;
                for (x = 0; x < SKY_W; x++) {
                    int n = sky_note_at(&c, (float)x);
                    CHECK(n >= last, "%s chord %d: the notes rise (%d after %d)", SCALE_NAME[s], ch, n, last);
                    last = n;
                }
            }
        }
}

int main(void)
{
    test_on_the_step();
    test_late();
    test_no_stuck_notes();
    test_land_cap();
    test_keys_kept();
    test_key_chords();
    test_overload();
    test_soak();
    test_scales();
    test_chords();
    test_sky();
    if (fails) {
        printf("engine_test: %d FAILED\n", fails);
        return 1;
    }
    printf("engine_test: ok\n");
    return 0;
}
