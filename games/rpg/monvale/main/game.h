// Monster Vale public game-loop interface (portable C: board screen.c + PC sim).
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
    EV_WARP,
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

/* EV_SET fields */
enum { SET_LEVEL, SET_WILD, SET_NPC, SET_HEAL, SET_ENC, SET_SOUND, SET_COUNT_ };

/* EV_MP commands */
enum { MP_CMD_OFF, MP_CMD_HOST, MP_CMD_JOIN, MP_CMD_AUTO, MP_CMD_BET, MP_CMD_ACCEPT, MP_CMD_DECLINE };

typedef struct {
    uint8_t song;       /* 0=none, 1=field, 2=battle, 3=pvp */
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
