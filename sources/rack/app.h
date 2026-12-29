/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* RACK: four tracks, clips, and an LFO on any knob. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "RACK"
#define APP_SPLASH_RGB RGB(255, 181, 50)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_CANVAS_PX (240u * 60u)       /* the screen in four bands: the memory goes to the sound */
#define APP_TOUCH                        /* velocity */

/* the settings, the panel's calibration, then eight songs of three parts */
enum { OBJ_SET, OBJ_PANEL, OBJ_SONG, OBJ_NOBJ = OBJ_SONG + 24 };
#define RK_S(i) (0x98000u + 0x2000u * (i))
#define RK_S8(i) RK_S(i), RK_S(i + 1), RK_S(i + 2), RK_S(i + 3), RK_S(i + 4), RK_S(i + 5), RK_S(i + 6), RK_S(i + 7)
#define APP_STORE_MAP {0xFC000u, 0xDC000u, RK_S8(0), RK_S8(8), RK_S8(16)}

#define APP_SPLASH                       /* the logo, before anything else runs */
void app_splash(void);
#define APP_USB_CAPTURE                  /* the computer's share of the sound, before the speaker loses its own */
const int32_t *app_usb_capture(const int32_t *lr, uint32_t n);
#define APP_SYSEX                        /* for plat_usb_alive: RACK has no frames of its own */
int app_sysex(const uint8_t *p, uint32_t n);
#define APP_REDRAW
void app_redraw(void);
#define APP_OVERLOAD
void app_overload(void);
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* host simulator checks: see app_expect in app.c */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
