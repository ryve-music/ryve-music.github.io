/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* SYNTHLAB: a subtractive synth to learn synthesis. OSC -> FILTRE -> AMPLI, an envelope on the filter, one on the
 * amplifier, and an LFO; one screen page per module, each module can be switched off. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SYNTHLAB"
#define APP_SPLASH_RGB RGB(240, 180, 60)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */

enum { OBJ_PANEL, OBJ_NOBJ };            /* the store: the panel calibration only (the platform's) */
#define APP_STORE_MAP {0xDC000u}

#define APP_REDRAW
void app_redraw(void);
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* host simulator checks: les, ok, page, gate, run */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
