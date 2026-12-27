/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* CHOWNING: John Chowning's 1967 experiment on the FM-1. Two sine oscillators, a carrier and a modulator; the screen
 * shows both with their frequencies and a still (carrier-triggered) oscilloscope of the result. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "CHOWNING"
#define APP_SPLASH_RGB RGB(226, 68, 44)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */

enum { OBJ_PANEL, OBJ_NOBJ };            /* the store: the panel calibration only (the platform's) */
#define APP_STORE_MAP {0xDC000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* host simulator checks: fc_x10, fm_x100, dev_x10, sounding, sweeping, ratio */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
