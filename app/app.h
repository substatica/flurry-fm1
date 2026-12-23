/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 substatica */
/* Flurry: the app's half of the contract with fm1-base (device/unity.c, host/plat_host.c). Follows fm1-base's
 * template/app.h (MPL-2.0); no Bluetooth (docs/DESIGN.md). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "FLURRY"
#define APP_SPLASH_RGB RGB(150, 190, 235)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h): the keys play along */
#define APP_CANVAS_PX (240u * 176u)      /* the tallest band: the sky (docs/DESIGN.md, the budget) */
#define APP_SPLASH                       /* the boot's screen: the intro's first frame (app.c) */
void app_splash(void);

/* the store: the settings, the panel calibration (the platform's), and SAVE's sets (APP_SETS of APP_SET_PATS patterns
 * each, an object a pattern: app.c), and their flash offsets (the sets' in the data area, a sector pair each, below the
 * panel's). Object numbers are written in each record, so this order stays from one release to the next */
#define APP_SETS 8u
#define APP_SET_PATS 4u
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_PAT0, OBJ_NOBJ = OBJ_PAT0 + 32 };
#define APP_STORE_MAP {0xFC000u, 0xDC000u,      /* the settings, the panel; the sets' patterns from 0x97000: */ \
                       0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, 0xA5000u, \
                       0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, 0xB1000u, 0xB3000u, 0xB5000u, \
                       0xB7000u, 0xB9000u, 0xBB000u, 0xBD000u, 0xBF000u, 0xC1000u, 0xC3000u, 0xC5000u, \
                       0xC7000u, 0xC9000u, 0xCB000u, 0xCD000u, 0xCF000u, 0xD1000u, 0xD3000u, 0xD5000u}

/* the objects a computer may keep as files (fm1.toml companion = true): never OBJ_PANEL (the unit's own) */
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}, \
    {OBJ_PAT0 + 0u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set1-pattern1"}, \
    {OBJ_PAT0 + 1u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set1-pattern2"}, \
    {OBJ_PAT0 + 2u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set1-pattern3"}, \
    {OBJ_PAT0 + 3u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set1-pattern4"}, \
    {OBJ_PAT0 + 4u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set2-pattern1"}, \
    {OBJ_PAT0 + 5u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set2-pattern2"}, \
    {OBJ_PAT0 + 6u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set2-pattern3"}, \
    {OBJ_PAT0 + 7u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set2-pattern4"}, \
    {OBJ_PAT0 + 8u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set3-pattern1"}, \
    {OBJ_PAT0 + 9u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set3-pattern2"}, \
    {OBJ_PAT0 + 10u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set3-pattern3"}, \
    {OBJ_PAT0 + 11u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set3-pattern4"}, \
    {OBJ_PAT0 + 12u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set4-pattern1"}, \
    {OBJ_PAT0 + 13u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set4-pattern2"}, \
    {OBJ_PAT0 + 14u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set4-pattern3"}, \
    {OBJ_PAT0 + 15u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set4-pattern4"}, \
    {OBJ_PAT0 + 16u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set5-pattern1"}, \
    {OBJ_PAT0 + 17u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set5-pattern2"}, \
    {OBJ_PAT0 + 18u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set5-pattern3"}, \
    {OBJ_PAT0 + 19u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set5-pattern4"}, \
    {OBJ_PAT0 + 20u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set6-pattern1"}, \
    {OBJ_PAT0 + 21u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set6-pattern2"}, \
    {OBJ_PAT0 + 22u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set6-pattern3"}, \
    {OBJ_PAT0 + 23u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set6-pattern4"}, \
    {OBJ_PAT0 + 24u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set7-pattern1"}, \
    {OBJ_PAT0 + 25u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set7-pattern2"}, \
    {OBJ_PAT0 + 26u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set7-pattern3"}, \
    {OBJ_PAT0 + 27u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set7-pattern4"}, \
    {OBJ_PAT0 + 28u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set8-pattern1"}, \
    {OBJ_PAT0 + 29u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set8-pattern2"}, \
    {OBJ_PAT0 + 30u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set8-pattern3"}, \
    {OBJ_PAT0 + 31u, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "set8-pattern4"}}
int app_file_busy(void);                 /* 1: no file written now */
void app_file_changed(uint32_t obj);     /* the computer wrote obj: load it again */

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI and the sky, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
