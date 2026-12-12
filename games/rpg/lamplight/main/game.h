// Lamplight, the game layer: the Vale, the party, battles, towns, dungeons, the story, and
// drawing it all. Inputs arrive as events. Portable C: the same code runs on the board and in the
// PC simulator (host/).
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
    EV_WARP,                                     /* testing: put the party at tile (a, b) of this map */
    EV_MP,                                       /* Bluetooth multiplayer console/sim action */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float x, y;
} game_ev_t;

/** Gravity direction in screen axes and the gyro's turn rate (read by input.c; unused here). */
typedef struct {
    float gx, gy, gz;
    float wz;
    bool valid;
} game_motion_t;

/* EV_SET fields (console and simulator "set ...") */
enum {
    SET_GOLD, SET_LEVEL, SET_LAMPS, SET_MAP, SET_HEAL, SET_SOUND, SET_ENC, SET_BATTLE, SET_WIPE, SET_GOD,
    SET_ITEMS, SET_AUTO, SET_GEAR, SET_COUNT_
};
extern const char *const SET_NAMES[SET_COUNT_];

/* EV_MP commands (console "mp ...") */
enum { MP_CMD_OFF, MP_CMD_HOST, MP_CMD_JOIN, MP_CMD_AUTO, MP_CMD_WARP, MP_CMD_TONIC, MP_CMD_FIGHT, MP_CMD_WAVE };

/** What the music voices should play (read each audio block). */
typedef struct {
    uint8_t song;        /* SONG_... (music.h); 0 = silence */
    bool paused;         /* the game is dark: let everything fade */
} game_sound_t;

void game_init(void);
/** Queue an event (thread-safe on the device). */
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
/** Advance the world; t = monotonic seconds. Drains the event queue. */
void game_tick(float t, float dt, const game_motion_t *m);
/** Once per frame, before the bands. */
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
