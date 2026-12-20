// VENT BUDDY — Public game interface shared by ESP32-S3 drivers and PC host simulator.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emo_dsp.h"

#define LW      232
#define LH      232
#define LWP     240         /* 16-byte aligned band row stride */
#define LC      116         /* Center pixel */
#define VIEW_R  114         /* Circular safe clip radius on 232x232 (464x464 2x AMOLED) */
#define BAND_H  8
#define NBANDS  ((LH + BAND_H - 1) / BAND_H)

typedef struct {
    uint8_t *px;            /* LWP * BAND_H bytes */
    int      y0, y1;        /* logical rows [y0, y1) */
} band_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_TRICK,               /* Trigger a specific cheer-up action (a = act_t, -1 = random) */
    EV_SIM_EMO,             /* Console/host debug override (a = emo_state_t, b = duration_ds) */
    EV_SET_PRESET,          /* Console/host algo preset sync (a = algo_preset_t) */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz;       /* Gravity vector in logical screen coords (y down) */
    float wz;               /* Angular rate around Z (rad/s) */
    float shake;            /* Instantaneous shake intensity (g) */
    bool  valid;
} game_motion_t;

extern uint16_t vb_palette[256];       /* Dynamic RGB565 palette (live smooth mood color morph!) */
extern uint8_t  vb_xa[LH], vb_xb[LH];  /* Circular chord bounds per scanline */

void     game_init(void);
void     game_post(const game_ev_t *e);
void     game_post_simple(ev_type_t type, int a, int b);
void     game_tick(float t, float dt, const game_motion_t *m);
void     game_frame_begin(void);
void     game_draw(const band_t *B);
uint32_t game_palette_gen(void);
int      game_frame_ms(void);
uint8_t  game_brightness(void);
void     game_status(char *buf, int n);
