#pragma once
// PAW POUNCE — Top-Down Cat-Play Mouse Chase on Round 466x466 AMOLED (232x232 2x logical).
#include <stdbool.h>
#include <stdint.h>

#define LW      232
#define LH      232
#define LWP     240 /* 16-byte aligned band stride */
#define LC      116 /* screen center (116, 116) */
#define VIEW_R  114 /* circular display radius */
#define BAND_H  16
#define NBANDS  ((LH + BAND_H - 1) / BAND_H) /* 15 bands */

typedef struct {
    uint8_t *px;
    int      y0, y1;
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
    EV_SIM_HIT,
    EV_SIM_CALL,
} ev_type_t;

typedef struct {
    uint8_t type;
    float   x, y;
    int     a, b;
} game_ev_t;

typedef struct {
    float gx, gy, gz, wz, shake;
    bool  valid;
} game_motion_t;

extern uint16_t pp_palette[256];
extern uint8_t  pp_xa[LH], pp_xb[LH];

void     game_init(void);
void     game_post(const game_ev_t *ev);
void     game_post_simple(ev_type_t type, int a, int b);
void     game_tick(float now, float dt, const game_motion_t *m);
void     game_frame_begin(void);
void     game_draw(const band_t *B);
uint32_t game_palette_gen(void);
int      game_frame_ms(void);
int      game_brightness(void);
void     game_status(char *buf, int cap);
