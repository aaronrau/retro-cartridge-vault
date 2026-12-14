// BOTANICA 3D — Public game interface between platform (screen/input/audio/console) and simulation.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "engine3d.h"

typedef enum {
    EV_TOUCH_DOWN = 1,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_SET,
} ev_type_t;

enum {
    SET_SPECIES = 0,
    SET_POT,
    SET_STUDIO,
    SET_GROWTH,    /* 0..100 */
    SET_WATER,     /* 0..100 */
    SET_YAW,       /* degrees */
    SET_PITCH,     /* degrees */
    SET_GYRO,      /* 0/1 */
    SET_SOUND,     /* 0..2 */
    SET_ACTION,    /* 0=water, 1=sun, 2=feed, 3=mist, 4=menu, 5=play */
    SET_COUNT_
};

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;  /* Native 464x464 logical coordinates */
} game_ev_t;

/* 6-axis QMI8658 IMU motion sample (gravity-normalized tilt + 3-axis gyro rad/s) */
typedef struct {
    float gx, gy, gz;   /* Unit gravity vector in screen coordinates */
    float wx, wy, wz;   /* Bias-calibrated gyro angular rates (rad/s) */
    bool  valid;
} game_motion_t;

typedef struct {
    bool  active;
    bool  paused;
    bool  bloom;
    float water_pour;
    float sun_glow;
} game_sound_t;

void game_init(void);
void game_post(const game_ev_t *ev);
void game_post_simple(ev_type_t type, int a, int b);
void game_tick(float now_s, float dt, const game_motion_t *m);

/* Prepare immutable 3D scene for the frame (called once on Core 1 before dual-core band raster). */
void game_frame_begin(void);

/* Render one 16-row band (thread-safe across Core 0 + Core 1 with private zbuf!). */
void game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);

int  game_frame_ms(void);
int  game_brightness(void);
void game_sound(game_sound_t *out);
void game_status(char *buf, size_t n);
