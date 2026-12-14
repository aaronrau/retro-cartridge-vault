// Night Heist: portable public game API (ESP32-S3 + PC host simulator).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LW      155
#define LH      155
#define LC      77
#define VIEW_R  74
#define LWP     160
#define TILE    8
#define TH_ROWS ((LH + TILE - 1) / TILE * TILE)

typedef struct {
    uint8_t *px;
    int      y0, y1;
} band_t;

typedef struct {
    float gx, gy, gz;
    float wz;
    bool  valid;
} game_motion_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    /* Console / simulator helpers */
    EV_CMD_LEVEL,     /* a = level idx (0..6) */
    EV_CMD_ACTION,    /* trigger interact/EMP */
    EV_CMD_MAP,       /* toggle blueprint minimap */
    EV_CMD_SHOP,      /* open hideout gear shop */
    EV_CMD_WARP,      /* a = gx*10, b = gy*10 */
    EV_CMD_MP,        /* a = 0:off 1:auto 2:host 3:join */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

void game_init(void);
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
void game_tick(float now, float dt, const game_motion_t *m);
void game_frame_begin(void);
void game_draw(const band_t *B);
int  game_brightness(void);
int  game_frame_ms(void);
void game_status(char *out, int n);
void game_save_now(void);
