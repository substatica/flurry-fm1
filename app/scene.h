/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry's scenes (ENV's page): where the weather falls, and the time of day. app.c includes this at its top and
 * scene.c (the drawing) further down, in its own unity build. */
#pragma once

enum { SET_FOREST, SET_CABIN, SET_TOWN, SET_CITY, SET_TROPICAL, NSETTINGS };
enum { TOD_NIGHT, TOD_DAWN, TOD_DAY, TOD_DUSK, NTODS, TOD_AUTO = NTODS };   /* TIME: the four, or AUTO (the cycle) */

static const char *const SETTING_NAME[NSETTINGS] = {"FOREST", "CABIN", "TOWN", "CITY", "TROPICAL"};
static const char *const TOD_NAME[NTODS + 1] = {"NIGHT", "DAWN", "DAY", "DUSK", "AUTO"};
