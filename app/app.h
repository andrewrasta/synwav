/* SPDX-License-Identifier: GPL-3.0-only */
/* SYNWAV: two or three FM-1s, a sky each, over the FM-1s' own Wi-Fi (MODE JANK: no router). On fm1-base. */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "SYNWAV"
#define OH_VER "0.23"                             /* on the pick screen: every unit must say the same */
#define APP_SPLASH_RGB RGB(12, 12, 12)
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 40u)               /* the picture goes out in strips */
#define APP_LOOP
#define APP_OVERLOAD                             /* the sound ran out of time: fewer voices for a moment */
void app_overload(void);
void app_loop(void);
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_WIFI, OBJ_NOBJ };
#if PLAT_SMK37
#define APP_STORE_MAP {0xEB000u, 0xDC000u, 0xDE000u, 0xDA000u}
#else
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u}
#endif
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#define APP_BATTERY_RAW                          /* is there 5 V on the USB port (give.c's screen) */
#define APP_WEB                                  /* web.c: this app in a page */
