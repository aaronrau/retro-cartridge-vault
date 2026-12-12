// Mini GP public game-loop interface (portable C; shared by board screen.c and PC host/sim.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

typedef enum {
    EV_NONE,
    EV_TOUCH_DOWN, EV_TOUCH_MOVE, EV_TOUCH_UP,
    EV_BOOT_DOWN, EV_BOOT_UP,
    EV_PWR_TAP, EV_PWR_HOLD,
    EV_SET,
    EV_MP,
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz;
    float wz;
    bool valid;
} game_motion_t;

/* EV_SET fields (console "set ...") */
enum { SET_KART, SET_COURSE, SET_ITEM, SET_STEER, SET_SOUND, SET_NPCS, SET_AUTO, SET_LAP, SET_COUNT_ };

/* EV_MP commands (console "mp ...") */
enum { MP_CMD_OFF, MP_CMD_HOST, MP_CMD_JOIN, MP_CMD_AUTO, MP_CMD_START, MP_CMD_CUP, MP_CMD_NPCS };

typedef struct {
    bool engine;
    float rpm;      /* 0..1 */
    float boost;    /* 0..1 turbo whine */
    float skid;     /* 0..1 drift/slide */
    bool star;      /* rainbow star melody pulse */
    bool paused;
} game_sound_t;

void game_init(void);
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
void game_tick(float t, float dt, const game_motion_t *m);
void game_frame_begin(void);
void game_draw(const band_t *B);
int game_frame_ms(void);
uint8_t game_brightness(void);
void game_sound(game_sound_t *s);
void game_status(char *buf, int n);
