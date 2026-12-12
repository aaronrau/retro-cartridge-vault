// Ring Road, the game layer: the city, the player, cars, people, police, jobs and the score, and
// drawing it all. Inputs arrive as events; tilt as a continuous state. Portable C: the same code
// runs on the board and in the PC simulator (host/).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

typedef enum {
    EV_NONE,
    EV_TOUCH_DOWN, EV_TOUCH_MOVE, EV_TOUCH_UP,   /* x, y in logical pixels (0..154) */
    EV_BOOT_DOWN, EV_BOOT_UP,
    EV_PWR_TAP, EV_PWR_HOLD,
    EV_SET,                                      /* testing: a = field, b = value */
    EV_WARP,                                     /* testing: put the player at tile (a, b) */
    EV_MP,                                       /* Bluetooth multiplayer console/sim action */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float x, y;
} game_ev_t;

/** Gravity direction in screen axes (x right, y down, z into the screen), and the gyro's turn rate. */
typedef struct {
    float gx, gy, gz;
    float wz;            /* turning rate about the screen's normal, rad/s, counter-clockwise as you look at it */
    bool valid;
} game_motion_t;

/* EV_SET fields (console "set ...") */
enum { SET_CASH, SET_MULT, SET_HEAT, SET_JOB, SET_STEER, SET_SOUND, SET_CAR, SET_WIPE, SET_GOD, SET_COUNT_ };

/* EV_MP commands (console "mp ...") */
enum { MP_CMD_OFF, MP_CMD_HOST, MP_CMD_JOIN, MP_CMD_AUTO, MP_CMD_MODE, MP_CMD_MEET, MP_CMD_HONK };

/** What the sound mixer should be playing continuously (read each audio block). */
typedef struct {
    bool engine;         /* the player is in a running car */
    float rpm;           /* 0..1 */
    float load;          /* 0..1 throttle */
    float siren;         /* 0..1 loudness of the nearest chasing cop */
    float skid;          /* 0..1 */
    bool paused;
} game_sound_t;

void game_init(void);
/** Queue an event (thread-safe on the device). */
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
/** Advance the world; t = monotonic seconds. Drains the event queue. */
void game_tick(float t, float dt, const game_motion_t *m);
/** Once per frame, before the bands: works out what is visible. */
void game_frame_begin(void);
/** Draw one band of the frame. */
void game_draw(const band_t *B);
/** Frame period the game wants (ms). */
int game_frame_ms(void);
/** Panel brightness the game wants (0..255). */
uint8_t game_brightness(void);
void game_sound(game_sound_t *s);
/** One-line status for the console and the simulator. */
void game_status(char *buf, int n);
