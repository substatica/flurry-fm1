/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's scenes (ENV's page, scene.h): the sky for the time of day and the setting the weather falls on: a forest,
 * a cabin, a town, a city, a tropical beach. Included by app.c, which has set, ui, SKY and gfx.c's cv_* in scope.
 * Every color of the scenery is given as by day and lit for the time of day (lit_rgb), so one drawing serves all
 * four; the snow, the falling weather and lit windows keep their own colors and stand out at any hour. */

typedef struct {
    uint8_t top[3], hor[3];              /* the sky overhead and at the horizon */
    uint16_t m[3];                       /* the light on the scenery: each channel x m / 256 */
    uint8_t far[3];                      /* the far flakes */
    uint8_t stars, lit, body;            /* stars shown (of NSTARS); windows lit (of 8); 0 the moon, 1 a pale sun high,
                                          * 2 a low sun in the east (left), 3 in the west (right) */
} tod_t;

#define NSTARS 28
static const tod_t TOD[NTODS] = {
    {{4, 7, 20}, {24, 32, 56}, {77, 77, 120}, {64, 74, 102}, NSTARS, 6, 0},          /* NIGHT */
    {{40, 52, 98}, {212, 150, 130}, {150, 124, 140}, {164, 152, 178}, 6, 2, 2},       /* DAWN */
    {{100, 128, 168}, {184, 198, 216}, {256, 256, 256}, {214, 222, 236}, 0, 0, 1},    /* DAY: a winter overcast */
    {{22, 24, 62}, {194, 104, 86}, {104, 80, 116}, {120, 98, 130}, 6, 5, 3},          /* DUSK */
};

/* The time of day is a phase, 0..4 (NIGHT 0, DAWN 1, DAY 2, DUSK 3, round to NIGHT again): the colors, the stars and
 * the lit windows are mixed between the two times either side of it, and the sun and the moon move along arcs by it.
 * TIME on one of the four glides there (TOD_GLIDE_S a quarter, the shorter way round); on AUTO (the owner's ask: "a
 * day night cycle, slow down during sunrise and sunset") the phase runs on while the snow falls, a whole day in about
 * TOD_DAY_S, at its slowest (TOD_SLOW of its speed) at dawn and dusk, at its fastest through the night and the day */
#define TOD_GLIDE_S 2.0f
#define TOD_DAY_S 960.0f
#define TOD_SLOW 0.3f
static float tod_ph = -1.0f, tod_goal = -1.0f;   /* the phase (-1: not yet); a glide's end (-1: none) */
static uint8_t tod_seen = 0xFF;
static uint32_t tod_ms;
static tod_t tod_now;                    /* the time's mix: its colors */
static float tod_lit, tod_stars, tod_day;   /* windows lit (of 8), stars (0..1 of NSTARS), how much it is DAY (0..1) */
static int32_t moon_x = -1, sun_x = -1;  /* where the moon is, and the sun when it is low (the sea's paths), -1: none */

static void tod_mix(void)
{
    uint32_t i = (uint32_t)tod_ph % NTODS, j = (i + 1u) % NTODS, w = (uint32_t)((tod_ph - fm_floorf(tod_ph)) * 256.0f), k;
    const tod_t *a = &TOD[i], *b = &TOD[j];
    if (w > 256u)
        w = 256u;
    for (k = 0; k < 3u; k++) {
        tod_now.top[k] = (uint8_t)((a->top[k] * (256u - w) + b->top[k] * w) >> 8);
        tod_now.hor[k] = (uint8_t)((a->hor[k] * (256u - w) + b->hor[k] * w) >> 8);
        tod_now.far[k] = (uint8_t)((a->far[k] * (256u - w) + b->far[k] * w) >> 8);
        tod_now.m[k] = (uint16_t)(((uint32_t)a->m[k] * (256u - w) + (uint32_t)b->m[k] * w) >> 8);
    }
    tod_lit = ((float)a->lit * (float)(256u - w) + (float)b->lit * (float)w) * (1.0f / 256.0f);
    tod_stars = ((float)a->stars * (float)(256u - w) + (float)b->stars * (float)w) * (1.0f / (256.0f * NSTARS));
    tod_day = i == TOD_DAY ? (float)(256u - w) / 256.0f : j == TOD_DAY ? (float)w / 256.0f : 0.0f;
}

static float tod_wrap(float p)
{
    return p - 4.0f * fm_floorf(p * 0.25f);
}

/* the time moves: a glide to TIME's when it changed (the knob, a set loaded), or on AUTO the cycle while it plays */
static void scene_time(void)
{
    uint32_t now = plat_ms();
    float dt = tod_ms ? fm_clampf((float)(now - tod_ms) * 0.001f, 0.0f, 0.1f) : 0.0f;
    tod_ms = now;
    if (tod_ph < 0.0f) {                     /* (the first frame: where TIME says, AUTO from the night) */
        tod_ph = set.tod < NTODS ? (float)set.tod : 0.0f;
        tod_seen = set.tod;
    }
    if (set.tod != tod_seen) {
        tod_seen = set.tod;
        tod_goal = set.tod < NTODS ? (float)set.tod : -1.0f;
    }
    if (tod_goal >= 0.0f) {
        float d = tod_wrap(tod_goal - tod_ph + 2.0f) - 2.0f, step = dt / TOD_GLIDE_S;   /* (-2..2: the shorter way) */
        if (fm_fabsf(d) <= step) {
            tod_ph = tod_goal;
            tod_goal = -1.0f;
        } else {
            tod_ph = tod_wrap(tod_ph + (d > 0.0f ? step : -step));
        }
    } else if (set.tod == TOD_AUTO && playing) {
        float od = fm_fabsf(tod_wrap(tod_ph) - 2.0f);   /* 1 at dawn and dusk, 0 or 2 at night and by day */
        float near = 1.0f - fm_minf(1.0f, fm_fabsf(od - 1.0f));   /* 1 at dawn and dusk, 0 at night and by day */
        /* (a quarter at speed v(d) = k (TOD_SLOW + (1 - TOD_SLOW) d), d the way from dawn or dusk, takes
         * ln(1 / TOD_SLOW) / ((1 - TOD_SLOW) k): k is set so four take TOD_DAY_S) */
        const float k = 4.0f * 1.7199f / TOD_DAY_S;
        tod_ph = tod_wrap(tod_ph + dt * k * (TOD_SLOW + (1.0f - TOD_SLOW) * (1.0f - near)));
    }
}

static uint16_t sky_row[SKY_H];
static uint16_t wisp_row[SKY_H];         /* the wind's wisps: the sky's color at that row, paled toward white */
static uint8_t star_x[NSTARS], star_y[NSTARS];
static uint8_t scene_set = 0xFF;
static uint32_t scene_q = 0xFFFFFFFFu;   /* the phase the colors were last mixed for, in 1/128ths */
static uint16_t col_streak = RGB(128, 160, 212), col_far = RGB(64, 74, 102);
static uint16_t c_tree, c_tree_snow, c_far_tree, c_earth, c_wet, c_smoke, c_smoke_old, c_glass;

#define NTREES 13
static int16_t tree_x[NTREES];
static uint8_t tree_h[NTREES];
#define NFAR 18
static int16_t far_x[NFAR];
static uint8_t far_h[NFAR];
#define NBLDG 12
typedef struct {
    int16_t x;
    uint8_t w, h, look, chimney;
} bldg_t;
static bldg_t bl[NBLDG], tw[NBLDG];      /* a town's houses or a city's buildings; the city's far towers */
static uint32_t nbl, ntw;
#define NPALMS 4
static int16_t palm_x[NPALMS];
static uint8_t palm_h[NPALMS];
static int8_t palm_lean[NPALMS];

#define CABIN_X 152                          /* its left wall; the pines behind it are left out */
#define CABIN_W 22
#define COL_LAMP RGB(255, 198, 112)
#define COL_LAMP_DIM RGB(168, 112, 64)

static uint16_t mix565(uint32_t r0, uint32_t g0, uint32_t b0, uint32_t r1, uint32_t g1, uint32_t b1, uint32_t t, uint32_t n)
{
    return RGB((r0 * (n - t) + r1 * t) / n, (g0 * (n - t) + g1 * t) / n, (b0 * (n - t) + b1 * t) / n);
}

static uint16_t lit_rgb(uint32_t r, uint32_t g, uint32_t b)   /* a daylight color, lit for the time of day */
{
    const tod_t *t = &tod_now;
    r = r * t->m[0] >> 8;
    g = g * t->m[1] >> 8;
    b = b * t->m[2] >> 8;
    return RGB(r > 255u ? 255u : r, g > 255u ? 255u : g, b > 255u ? 255u : b);
}

static uint32_t scene_rnd(uint32_t *r)
{
    *r = *r * 1664525u + 1013904223u;
    return *r >> 8;
}

static uint32_t hash2(uint32_t a, uint32_t b)   /* a fixed pseudo-random number for a window */
{
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ (h >> 12);
}

/* the scene for the settings now: the sky's colors and the setting's layout, again only when either changed (the
 * time: by 1/128 of a quarter) */
static void scene_layout(void)
{
    const tod_t *t = &tod_now;
    uint32_t i, r = 0x1234567u, q;
    int32_t x;
    scene_time();
    q = (uint32_t)(tod_ph * 128.0f);
    if (scene_set == set.setting && scene_q == q)
        return;
    scene_set = set.setting;
    scene_q = q;
    tod_mix();
    for (i = 0; i < SKY_H; i++) {            /* the horizon's color gathers low down */
        uint32_t a = i * i, n = SKY_H * SKY_H, rr = (t->top[0] * (n - a) + t->hor[0] * a) / n,
                 gg = (t->top[1] * (n - a) + t->hor[1] * a) / n, bb = (t->top[2] * (n - a) + t->hor[2] * a) / n;
        sky_row[i] = RGB(rr, gg, bb);
        wisp_row[i] = mix565(rr, gg, bb, 236, 244, 255, 4u + (uint32_t)(tod_day * 2.0f + 0.5f), 10u);
    }
    col_far = RGB(t->far[0], t->far[1], t->far[2]);
    col_streak = tod_day > 0.5f ? RGB(78, 102, 142) : RGB(128, 160, 212);
    c_tree = lit_rgb(40, 68, 64);
    c_tree_snow = lit_rgb(200, 214, 224);
    c_far_tree = lit_rgb(80, 104, 104);
    c_earth = set.setting == SET_TROPICAL ? lit_rgb(196, 176, 132) : set.setting == SET_CITY ? lit_rgb(70, 70, 80)
                                                                                             : lit_rgb(93, 86, 72);
    c_wet = lit_rgb(70, 98, 98);
    c_smoke = lit_rgb(190, 196, 210);
    c_smoke_old = lit_rgb(140, 150, 172);
    c_glass = lit_rgb(110, 128, 146);
    for (i = 0; i < NSTARS; i++) {
        star_x[i] = (uint8_t)(scene_rnd(&r) >> 16);
        star_y[i] = (uint8_t)(4u + scene_rnd(&r) % 90u);
    }
    for (i = 0; i < NTREES; i++) {           /* a treeline of pines along the far edge of the field */
        tree_x[i] = (int16_t)((int32_t)(i * 19u) + (int32_t)(scene_rnd(&r) % 12u) - 4);
        tree_h[i] = (uint8_t)(18u + scene_rnd(&r) % 22u);
    }
    for (i = 0; i < NFAR; i++) {             /* and a paler one behind it */
        far_x[i] = (int16_t)((int32_t)(i * 14u) + (int32_t)(scene_rnd(&r) % 9u) - 2);
        far_h[i] = (uint8_t)(9u + scene_rnd(&r) % 10u);
    }
    nbl = ntw = 0;
    r = 0xC0FFEEu + set.setting;
    if (set.setting == SET_TOWN) {           /* a row of houses, a church among them */
        for (x = 2; nbl < NBLDG;) {
            bldg_t *b = &bl[nbl];
            b->look = (uint8_t)(nbl == 3u ? 4u : scene_rnd(&r) % 4u);   /* look 4: the church */
            b->w = (uint8_t)(b->look == 4u ? 18u : 18u + scene_rnd(&r) % 12u);
            b->h = (uint8_t)(b->look == 4u ? 15u : 10u + scene_rnd(&r) % 7u);
            b->chimney = (uint8_t)(b->look != 4u && scene_rnd(&r) % 3u != 0u);
            if (x + b->w > SKY_W - 2)
                break;
            b->x = (int16_t)x;
            x += b->w + 3 + (int32_t)(scene_rnd(&r) % 6u);
            nbl++;
        }
    } else if (set.setting == SET_CITY) {    /* far towers, then the street's buildings */
        for (x = -6; ntw < NBLDG && x < SKY_W; ntw++) {
            bldg_t *b = &tw[ntw];
            b->x = (int16_t)x;
            b->w = (uint8_t)(16u + scene_rnd(&r) % 14u);
            b->h = (uint8_t)(56u + scene_rnd(&r) % 56u);
            x += b->w + (int32_t)(scene_rnd(&r) % 8u) - 2;
        }
        for (x = -4; nbl < NBLDG && x < SKY_W; nbl++) {
            bldg_t *b = &bl[nbl];
            b->x = (int16_t)x;
            b->w = (uint8_t)(24u + scene_rnd(&r) % 18u);
            b->h = (uint8_t)(30u + scene_rnd(&r) % 46u);
            b->look = (uint8_t)(scene_rnd(&r) % 3u);
            b->chimney = (uint8_t)(nbl == 2u);   /* (the antenna) */
            x += b->w + (int32_t)(scene_rnd(&r) % 4u);
        }
    } else if (set.setting == SET_TROPICAL) {
        for (i = 0; i < NPALMS; i++) {
            palm_x[i] = (int16_t)(26 + (int32_t)i * 60 + (int32_t)(scene_rnd(&r) % 16u));
            palm_h[i] = (uint8_t)(30u + scene_rnd(&r) % 18u);
            palm_lean[i] = (int8_t)((int32_t)(scene_rnd(&r) % 13u) - 6);
        }
    }
}

static void draw_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t hw = (int32_t)fm_sqrtf((float)(r * r - dy * dy));
        cv_rect(cx - hw, cy + dy, 2 * hw + 1, 1, c);
    }
}

/* the sky: its gradient, the stars, the moon or the sun, veiled as the weather thickens. The sun rises in the east
 * (left) a little before DAWN, is high by DAY and sets in the west (right) a little after DUSK, behind the scenery and
 * then the ground; low it is large, warm and has a glow, high small and pale. The moon is up from a little before
 * NIGHT's middle to after, highest at NIGHT, over on the right */
static void scene_sky(float cloud)
{
    uint32_t i;
    float p = tod_wrap(tod_ph);
    int32_t hor = SKY_H + 4;                 /* (where the bodies' centers set: below the ground's top) */
    for (i = 0; i < SKY_H; i++)
        cv_rect(0, (int32_t)i, SKY_W, 1, sky_row[i]);
    for (i = 0; i < NSTARS; i++) {           /* fewer behind thicker weather; in twilight only the high ones */
        float th = star_y[i] < 34u ? 0.04f + 0.14f * (float)i / NSTARS : 0.24f + 0.72f * (float)i / NSTARS;
        if (tod_stars > th && (float)(i % 10u) / 10.0f >= cloud * 0.9f) {
            uint32_t tw_ = (ui.frame / 8u + i * 7u) % 23u;
            cv_pset(star_x[i], star_y[i], tw_ == 0u ? col_far : tw_ < 3u ? COL_TEXT : COL_LABEL);
        }
    }
    moon_x = sun_x = -1;
    if (cloud >= 0.85f)
        return;
    if (p > 3.4f || p < 0.6f) {              /* the moon */
        float u = ((p > 2.0f ? p - 4.0f : p) + 0.6f) / 1.2f, e = 2.0f * u - 1.0f;   /* 0..1 across; -1..1 */
        int32_t cx = 160 + (int32_t)(80.0f * u), cy = 24 + (int32_t)((float)(hor - 24) * e * e);
        draw_disc(cx, cy, 7, cloud < 0.4f ? RGB(214, 220, 232) : RGB(130, 138, 158));
        cv_rect(cx + 3, cy - 4, 2, 2, cloud < 0.4f ? RGB(180, 186, 202) : RGB(110, 116, 136));
        if (cy < SKY_GROUND - 10)
            moon_x = cx;
    }
    if (p > 0.55f && p < 3.45f) {            /* the sun */
        float u = (p - 0.55f) / 2.9f, s = fm_sinf(3.14159265f * u), low = fm_clampf((1.0f - s) * 1.6f, 0.0f, 1.0f);
        int32_t cx = 8 + (int32_t)(224.0f * u), cy = hor - (int32_t)((float)(hor - 22) * s * s);
        uint32_t w = (uint32_t)(low * 16.0f), east = u < 0.5f;
        uint32_t lr = east ? 255u : 250u, lg = east ? 206u : 156u, lb = east ? 160u : 104u;   /* low: dawn's, dusk's */
        uint32_t pr = 236u, pg = 238u, pb = 232u;   /* high: pale behind the overcast */
        if (cloud >= 0.4f) {                 /* (veiled) */
            lr = east ? 236u : 228u, lg = east ? 184u : 140u, lb = east ? 152u : 104u;
            pr = 204u, pg = 212u, pb = 222u;
        }
        if (low > 0.3f)                      /* the glow */
            draw_disc(cx, cy, 11 + (int32_t)(2.0f * low), east ? RGB(226, 168, 142) : RGB(212, 120, 96));
        draw_disc(cx, cy, 8 + (int32_t)(2.0f * low + 0.5f), mix565(pr, pg, pb, lr, lg, lb, w, 16u));
        if (low > 0.5f && cy < SKY_GROUND)
            sun_x = cx;
    }
}

static void draw_tree(int32_t cx, int32_t base, int32_t h, uint16_t c, uint16_t snow)
{
    int32_t y;
    for (y = 0; y < h; y++) {
        int32_t tier = y % 9, hw = (y * 4) / 10 - (tier < 3 ? 2 - tier : 0);
        if (hw < 0)
            hw = 0;
        cv_rect(cx - hw, base - h + y, 2 * hw + 1, 1, tier == 3 ? snow : c);
    }
    cv_rect(cx, base, 1, 3, c);
}

static void draw_far_trees(void)
{
    uint32_t i;
    for (i = 0; i < NFAR; i++)
        draw_tree(far_x[i], SKY_GROUND - 5, far_h[i], c_far_tree, c_far_tree);
}

static int32_t roof_snow(int32_t x0, int32_t w)   /* rows of snow on a roof: the drifts' depth beside it, 0..3 */
{
    float d = 0.0f;
    int32_t x, n = 0, t;
    for (x = x0; x < x0 + w; x++)
        if (x >= 0 && x < SKY_W) {
            d += SKY.drift[x];
            n++;
        }
    t = n ? (int32_t)(d / (float)n / 2.5f + 0.5f) : 0;
    return t > 3 ? 3 : t;
}

/* a pitched roof over [x0, x0 + w), two px over each wall, rising one row every two px; snow along its slopes */
static int32_t draw_roof(int32_t x0, int32_t w, int32_t base, uint16_t c, uint16_t eave)
{
    int32_t cx = x0 + w / 2, rows = (w + 4) / 4 + 1, top = base - rows, k, t = roof_snow(x0, w);
    for (k = 0; k < rows; k++) {
        int32_t hw = 1 + (k * (w / 2 - 1)) / (rows - 1), y = top + k, sn = t > 0 ? t + (k < t) * hw : 0;
        cv_rect(cx - hw, y, 2 * hw + 1, 1, k == rows - 1 ? eave : c);
        if (sn > hw)
            sn = hw + 1;
        if (sn > 0) {
            cv_rect(cx - hw, y, sn, 1, k == 0 || sn == 1 ? COL_SNOW : COL_SNOW2);
            cv_rect(cx + hw - sn + 1, y, sn, 1, k == 0 || sn == 1 ? COL_SNOW : COL_SNOW2);
        }
    }
    return top;
}

static void draw_window(int32_t x, int32_t y, int lit)   /* 6 x 5: a frame, warm light or dark glass, muntins */
{
    cv_rect(x, y, 6, 5, lit_rgb(104, 86, 72));
    cv_rect(x + 1, y + 1, 4, 3, lit ? COL_LAMP : c_glass);
    if (lit) {
        cv_rect(x + 3, y + 1, 1, 3, COL_LAMP_DIM);
        cv_rect(x + 1, y + 2, 4, 1, COL_LAMP_DIM);
    }
}

/* the chimney's smoke: puffs that rise and lean with the wind, so the wind can be seen as well as heard */
static void draw_smoke(int32_t x0, int32_t y0, uint32_t seed)
{
    int32_t i;
    float w = SKY.wind_px;
    for (i = 0; i < 8; i++) {
        uint32_t a = (ui.frame + seed * 37u + (uint32_t)i * 18u) % 144u;   /* frames since this puff left */
        float s = (float)a / 60.0f;
        int32_t x = x0 + (int32_t)(w * s * 0.55f + fm_sinf(s * 3.0f + (float)i) * s * 1.5f), y = y0 - (int32_t)(s * 11.0f);
        uint16_t c = a < 60u ? c_smoke : c_smoke_old;
        if (x < 1 || x >= SKY_W - 2 || y < 1)
            continue;
        if (a < 20u)
            cv_pset(x, y, c);
        else if (a < 100u)
            cv_rect(x, y, 2, 2, c);
        else
            cv_rect(x, y, 2, 1, c);
    }
}

static int window_lit(uint32_t a, uint32_t b)   /* lit at this hour (a few go on and off now and then) */
{
    uint32_t h = hash2(a, b);
    if (h % 61u == 0u)
        h ^= (ui.frame / 97u) * 0x45D9F3Bu;
    return (float)((h >> 4) % 8u) < tod_lit;   /* (as the time moves, the windows go on or off one by one) */
}

/* a cabin among the pines, its window lit. The roof's snow is the drifts' beside it, so rain takes it too */
static void draw_cabin(void)
{
    int32_t base = SKY_GROUND, wall = 11, k, t = roof_snow(CABIN_X, CABIN_W), top = base - wall - 9;
    uint16_t log = lit_rgb(150, 118, 94), gap = lit_rgb(104, 86, 72);
    cv_rect(CABIN_X + 15, top - 2, 3, 9, gap);   /* the chimney, behind the roof's slope */
    if (t > 0)
        cv_rect(CABIN_X + 15, top - 3, 3, 1, COL_SNOW2);
    for (k = 0; k < wall; k++)               /* the log walls */
        cv_rect(CABIN_X, base - wall + k, CABIN_W, 1, k % 3 == 2 ? gap : log);
    draw_roof(CABIN_X - 2, CABIN_W + 4, base - wall + 1, lit_rgb(146, 124, 120), lit_rgb(210, 184, 160));
    draw_window(CABIN_X + 5, base - 8, tod_lit > 0.5f);
    cv_rect(CABIN_X + 14, base - 7, 4, 7, gap);   /* the door */
    draw_smoke(CABIN_X + 16, SKY_GROUND - 24, 0);
}

static void draw_town(void)
{
    static const uint8_t WALL[4][3] = {{150, 104, 92}, {176, 164, 140}, {120, 132, 152}, {168, 136, 104}};
    uint32_t i, smokes = 0;
    int32_t k;
    for (i = 0; i < nbl; i++) {
        const bldg_t *b = &bl[i];
        int32_t x = b->x, w = b->w, h = b->h, base = SKY_GROUND, top;
        uint16_t wall = b->look < 4u ? lit_rgb(WALL[b->look][0], WALL[b->look][1], WALL[b->look][2])
                                     : lit_rgb(184, 176, 164);
        if (b->look == 4u) {                 /* the church: a steeple over the door, a round window */
            int32_t sx = x + w / 2 - 3;
            cv_rect(sx, base - h - 18, 7, 18, wall);
            for (k = 0; k < 8; k++)
                cv_rect(sx + 3 - k / 2, base - h - 26 + k, 1 + 2 * (k / 2), 1, lit_rgb(110, 96, 104));
            if (roof_snow(x, w) > 0)
                cv_pset(sx + 3, base - h - 27, COL_SNOW);
            draw_disc(sx + 3, base - h - 12, 2, tod_lit > 0.5f ? COL_LAMP : c_glass);
        }
        if (b->chimney) {
            cv_rect(x + w - 7, base - h - 9, 3, 8, lit_rgb(120, 92, 80));
            if (smokes++ < 2u)
                draw_smoke(x + w - 6, base - h - 11, i);
        }
        cv_rect(x, base - h, w, h, wall);
        top = draw_roof(x - 2, w + 4, base - h + 1, lit_rgb(100, 84, 96), lit_rgb(150, 130, 134));
        (void)top;
        draw_window(x + 3, base - h + 3, window_lit(i, 0));
        if (w >= 22)
            draw_window(x + w - 9, base - h + 3, window_lit(i, 1));
        cv_rect(x + w / 2 - 2, base - 7, 4, 7, lit_rgb(96, 72, 64));   /* the door */
    }
    for (k = 0; k < 3; k++) {                /* street lamps in front */
        int32_t lx = 40 + k * 80, on = tod_lit > 0.5f;
        cv_rect(lx, SKY_GROUND - 13, 1, 13, lit_rgb(60, 60, 70));
        cv_rect(lx - 1, SKY_GROUND - 15, 3, 2, on ? COL_LAMP : lit_rgb(90, 90, 100));
        if (on) {
            cv_pset(lx - 2, SKY_GROUND - 14, COL_LAMP_DIM);
            cv_pset(lx + 2, SKY_GROUND - 14, COL_LAMP_DIM);
            cv_pset(lx, SKY_GROUND - 16, COL_LAMP_DIM);
        }
    }
}

static void draw_city(void)
{
    static const uint8_t FACE[3][3] = {{92, 98, 116}, {112, 104, 110}, {84, 100, 108}};
    uint32_t i;
    int32_t xx, yy;
    uint16_t far = lit_rgb(150, 160, 180), far_lit = mix565(150, 160, 180, 255, 214, 140, 1, 2);
    for (i = 0; i < ntw; i++) {              /* the far towers, paler, their lights dim */
        const bldg_t *b = &tw[i];
        cv_rect(b->x, SKY_GROUND - b->h, b->w, b->h, far);
        if (tod_lit > 0.5f)
            for (yy = SKY_GROUND - b->h + 4; yy < SKY_GROUND - 8; yy += 6)
                for (xx = b->x + 3; xx < b->x + b->w - 2; xx += 5)
                    if (window_lit((uint32_t)xx, (uint32_t)yy))
                        cv_pset(xx, yy, far_lit);
    }
    for (i = 0; i < nbl; i++) {              /* the street's buildings: windows in rows, snow on the flat roofs */
        const bldg_t *b = &bl[i];
        int32_t top = SKY_GROUND - b->h, t = roof_snow(b->x, b->w);
        cv_rect(b->x, top, b->w, b->h, lit_rgb(FACE[b->look][0], FACE[b->look][1], FACE[b->look][2]));
        cv_rect(b->x, top, b->w, 1, lit_rgb(140, 146, 160));
        if (t > 0)
            cv_rect(b->x, top - t + 1, b->w, t, COL_SNOW2);
        if (t > 0)
            cv_rect(b->x, top - t + 1, b->w, 1, COL_SNOW);
        for (yy = top + 4; yy < SKY_GROUND - 6; yy += 6)
            for (xx = b->x + 3; xx < b->x + b->w - 3; xx += 5)
                cv_rect(xx, yy, 2, 3, window_lit((uint32_t)xx * 3u, (uint32_t)yy) ? COL_LAMP : c_glass);
        cv_rect(b->x + b->w / 2 - 3, SKY_GROUND - 6, 6, 6, lit_rgb(60, 62, 72));   /* the door */
        if (b->chimney) {                    /* an antenna, its light blinking */
            cv_rect(b->x + b->w / 2, top - 12, 1, 12, lit_rgb(90, 94, 110));
            if ((ui.frame / 40u) % 2u == 0u)
                cv_pset(b->x + b->w / 2, top - 13, RGB(196, 78, 72));
        }
    }
}

static void draw_tropical(void)
{
    uint32_t i, k;
    int32_t y, sea = SKY_GROUND - 12;
    float bend = fm_clampf(SKY.wind_px * 0.07f, -7.0f, 7.0f);
    for (y = sea; y < SKY_GROUND - 4; y++)   /* the sea, the horizon a line of light, then the beach */
        cv_rect(0, y, SKY_W, 1, y == sea ? lit_rgb(150, 186, 200) : lit_rgb(40 + (uint32_t)(y - sea) * 3u, 96, 128));
    cv_rect(0, SKY_GROUND - 4, SKY_W, 1, lit_rgb(214, 220, 210));   /* the surf's edge */
    cv_rect(0, SKY_GROUND - 3, SKY_W, 3, c_earth);
    if (moon_x >= 0 || sun_x >= 0) {         /* the moon's or the low sun's path on the water */
        int32_t bx = sun_x >= 0 ? sun_x : moon_x;
        uint16_t g = sun_x >= 0 ? RGB(250, 190, 140) : RGB(190, 200, 216);
        for (y = sea + 2; y < SKY_GROUND - 4; y += 2) {
            int32_t w = 1 + (y - sea) / 3, o = (int32_t)(fm_sinf((float)(ui.frame / 4u) * 0.4f + (float)y) * 2.0f);
            cv_rect(bx - w / 2 + o, y, w, 1, g);
        }
    }
    for (i = 0; i < NPALMS; i++) {           /* palms: a curved trunk, fronds drooping and blown by the wind */
        static const float DX[7] = {-1.0f, -0.8f, -0.35f, 0.1f, 0.5f, 0.85f, 1.0f};
        static const float DY[7] = {0.1f, -0.5f, -0.9f, -1.0f, -0.85f, -0.45f, 0.1f};
        int32_t h = palm_h[i], cx = palm_x[i], cy = SKY_GROUND - h, snow = roof_snow(cx - 8, 16) > 0;
        uint16_t trunk = lit_rgb(132, 104, 78), ring = lit_rgb(96, 74, 58), leaf = lit_rgb(52, 104, 66);
        for (y = 0; y < h; y++) {
            float q = (float)(h - y) / (float)h;
            int32_t x = palm_x[i] + (int32_t)((float)palm_lean[i] * q * q);
            cv_rect(x, SKY_GROUND - y, 2, 1, y % 4 == 0 ? ring : trunk);
            if (y == h - 1)
                cx = x + 1;
        }
        for (k = 0; k < 7u; k++) {
            float flutter = fm_sinf((float)ui.frame * 0.12f + (float)(i * 7u + k)) * fm_fabsf(bend) * 0.15f;
            int32_t x1 = cx + (int32_t)(DX[k] * 7.0f + bend * 0.3f), y1 = cy + (int32_t)(DY[k] * 5.0f);
            int32_t x2 = x1 + (int32_t)(DX[k] * 6.0f + bend + flutter), y2 = y1 + 4 + (int32_t)(fm_fabsf(DX[k]) * 2.0f);
            cv_line(cx, cy, x1, y1, leaf);
            cv_line(cx, cy + 1, x1, y1 + 1, leaf);
            cv_line(x1, y1, x2, y2, leaf);
            if (snow)
                cv_pset(x1, y1 - 1, COL_SNOW2);
        }
        cv_rect(cx - 1, cy + 1, 2, 2, lit_rgb(90, 70, 50));   /* coconuts */
    }
}

/* --------------------------------------------------------- the wind's wisps --- */
/* Swirls of wind, seen through: each a wavy trail with a curl at its head, blown along with the wind, fading in and
 * out over a few seconds; more of them, and denser, as the gusts rise (ALGO's by hand too), none in a calm. Seen
 * through because they are drawn as an ordered dither (a 4x4 Bayer matrix): a pixel only where the wisp's density
 * at that point beats the matrix's threshold there, so the scene shows between them; their color is the sky's at
 * that row, paled */
#define NWISPS 7
typedef struct {
    float x, y, age, life, len, amp, k, ph, curl, speed;
    int8_t dir;
    uint8_t on;
} wisp_t;
static wisp_t wisps[NWISPS];
static uint32_t wisp_rng = 0x5EEDu, wisp_ms;
static const uint8_t BAYER4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

static float wisp_rnd(void)
{
    wisp_rng ^= wisp_rng << 13;
    wisp_rng ^= wisp_rng >> 17;
    wisp_rng ^= wisp_rng << 5;
    return (float)(wisp_rng >> 8) * (1.0f / 16777216.0f);
}

static void wisp_dot(int32_t x, int32_t y, float d)   /* one pixel of a wisp at density d (0..1) */
{
    if (x < 0 || x >= SKY_W || y < 0 || y >= SKY_GROUND - 6)
        return;
    if (d * 16.0f > (float)BAYER4[((uint32_t)y & 3u) * 4u + ((uint32_t)x & 3u)] + 0.5f)
        cv_pset(x, y, wisp_row[y]);
}

static uint32_t wisps_on(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < NWISPS; i++)
        n += wisps[i].on;
    return n;
}

static void scene_wind(void)
{
    uint32_t i, now = plat_ms();
    float dt = wisp_ms ? fm_clampf((float)(now - wisp_ms) * 0.001f, 0.0f, 0.1f) : 0.0f;
    float g = SKY.gust, wind = SKY.wind_px, mean = fm_minf(1.0f, fm_fabsf(wind) / 70.0f);
    float rate = g * g * 4.0f * (0.4f + 0.6f * mean) + 0.2f * mean;   /* wisps a second */
    wisp_ms = now;
    if (wisp_rnd() < rate * dt) {            /* a new one, somewhere upwind of the middle */
        for (i = 0; i < NWISPS && wisps[i].on; i++)
            ;
        if (i < NWISPS) {
            wisp_t *w = &wisps[i];
            w->dir = (int8_t)(wind < -0.5f ? -1 : 1);
            w->len = 30.0f + 50.0f * wisp_rnd();
            w->x = w->dir > 0 ? -10.0f + 200.0f * wisp_rnd() : 250.0f - 200.0f * wisp_rnd();
            w->y = 12.0f + (float)(SKY_GROUND - 50) * wisp_rnd();
            w->amp = 1.5f + 3.0f * wisp_rnd();
            w->k = 0.08f + 0.08f * wisp_rnd();
            w->ph = 6.2831853f * wisp_rnd();
            w->curl = 4.0f + 5.0f * wisp_rnd();
            w->speed = fm_maxf(25.0f, fm_fabsf(wind) * 1.3f) * (0.8f + 0.4f * wisp_rnd());
            w->life = 1.8f + 2.2f * wisp_rnd();
            w->age = 0.0f;
            w->on = 1;
        }
    }
    for (i = 0; i < NWISPS; i++) {
        wisp_t *w = &wisps[i];
        float fade, t, th, r, hx, hy, d;
        if (!w->on)
            continue;
        w->age += dt;
        if (w->age >= w->life) {
            w->on = 0;
            continue;
        }
        w->x += (float)w->dir * w->speed * dt;
        w->y += fm_sinf(w->ph + w->age * 1.7f) * 4.0f * dt;
        fade = fm_minf(1.0f, fm_minf(w->age / 0.6f, (w->life - w->age) / 0.9f));
        fade = fade * fade * (3.0f - 2.0f * fade) * (0.55f + 0.4f * g);
        /* the trail: a wave that flattens toward its tail, thinning out behind */
        for (t = 0.0f; t < w->len; t += 1.0f) {
            float u = t / w->len, y = w->y + w->amp * (1.0f - u) * fm_sinf(w->k * t + w->ph + w->age * 3.0f);
            int32_t px = (int32_t)(w->x - (float)w->dir * t), py = (int32_t)(y + 0.5f);
            d = fade * (1.0f - u * 0.8f);
            wisp_dot(px, py, d);             /* a body two or three pixels deep, thinner at its edges */
            wisp_dot(px, py + 1, d * 0.6f);
            wisp_dot(px, py - 1, d * 0.35f * (1.0f - u));
        }
        /* the curl at its head: a spiral turning up and back, tightening, its radius growing with age */
        r = w->curl * (0.6f + 0.4f * fm_minf(1.0f, w->age / 1.5f));
        hx = w->x;
        hy = w->y + w->amp * fm_sinf(w->ph + w->age * 3.0f);
        for (th = 0.0f; th < 5.0f; th += 0.6f / fm_maxf(r, 1.0f)) {
            float rr = r * (1.0f - th * 0.12f);
            int32_t cx = (int32_t)(hx + (float)w->dir * rr * fm_sinf(th) + 0.5f), cy = (int32_t)(hy - rr * (1.0f - fm_cosf(th)) + 0.5f);
            d = fade * (1.0f - th * 0.15f);
            wisp_dot(cx, cy, d);
            wisp_dot(cx, cy + 1, d * 0.5f);
        }
    }
}

/* the boot's swirls: n wisps at once, spread across the sky about the name, blowing right (app.c's intro) */
static void scene_wisps_burst(uint32_t n)
{
    uint32_t i, k = 0;
    for (i = 0; i < NWISPS && k < n; i++) {
        wisp_t *w = &wisps[i];
        if (w->on)
            continue;
        w->dir = 1;
        w->len = 55.0f + 30.0f * wisp_rnd();
        w->x = 10.0f + (float)k * 190.0f / (float)n + 20.0f * wisp_rnd();
        w->y = (k & 1u ? 92.0f : 26.0f) + 22.0f * wisp_rnd();   /* above and below the name, by turns */
        w->amp = 2.5f + 3.0f * wisp_rnd();
        w->k = 0.08f + 0.06f * wisp_rnd();
        w->ph = 6.2831853f * wisp_rnd();
        w->curl = 7.0f + 4.0f * wisp_rnd();
        w->speed = 34.0f + 18.0f * wisp_rnd();
        w->life = 2.4f + 0.8f * wisp_rnd();
        w->age = 0.0f;
        w->on = 1;
        k++;
    }
}

/* the setting, between the sky and the ground (the drifts are drawn over its foot) */
static void scene_draw(void)
{
    uint32_t i;
    switch (set.setting) {
    case SET_FOREST:
        draw_far_trees();
        for (i = 0; i < NTREES; i++)
            draw_tree(tree_x[i], SKY_GROUND - 2, tree_h[i], c_tree, c_tree_snow);
        break;
    case SET_TOWN:
        draw_far_trees();
        draw_town();
        break;
    case SET_CITY:
        draw_city();
        break;
    case SET_TROPICAL:
        draw_tropical();
        break;
    default:
        for (i = 0; i < NTREES; i++)
            if (tree_x[i] < CABIN_X - 4 || tree_x[i] > CABIN_X + CABIN_W + 4)
                draw_tree(tree_x[i], SKY_GROUND - 2, tree_h[i], c_tree, c_tree_snow);
        draw_cabin();
        break;
    }
}
