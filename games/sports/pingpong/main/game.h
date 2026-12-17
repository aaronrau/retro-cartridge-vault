// Public interface for RETRO PING PONG — 1P Arcade, 2P Tabletop & 2P Wireless BLE Table Tennis.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LW      232
#define LH      232
#define LWP     240
#define LC      116
#define VIEW_R  113
#define BAND_H  16
#define NBANDS  15

typedef struct {
    uint8_t *px;
    int      y0, y1;
} band_t;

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

typedef enum {
    SET_MODE = 0,   /* 0=1P, 1=2P BLE, 2=2P LOCAL */
    SET_DIFF,       /* 0=ROOKIE, 1=PRO, 2=CHAMP */
    SET_THEME,      /* 0=CRT 1972, 1=CLUB TABLE, 2=SYNTHWAVE */
    SET_SOUND,      /* 0=MUTE, 1=SFX, 2=FULL */
    SET_GYRO,       /* 0=TOUCH, 1=GYRO */
    SET_SCORE_P1,
    SET_SCORE_P2,
    SET_SMASH,
    SET_COUNT_
} set_field_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz, wz;
    bool  valid;
} game_motion_t;

typedef struct {
    bool    title;
    bool    lobby;
    bool    playing;
    bool    paused;
    bool    gameover;
    bool    match_point;
    uint8_t rally;
    uint8_t sound_mode; /* 0=MUTE, 1=SFX ONLY, 2=SFX+MUSIC */
} game_sound_t;

extern uint16_t pong_palette[256];
extern uint8_t  pong_xa[LH];
extern uint8_t  pong_xb[LH];

void     game_init(void);
void     game_post(const game_ev_t *e);
void     game_post_simple(ev_type_t t, int a, int b);
void     game_tick(float t, float dt, const game_motion_t *m);
void     game_frame_begin(void);
void     game_draw(const band_t *B);
uint32_t game_palette_gen(void);
int      game_brightness(void);
int      game_frame_ms(void);
void     game_sound_state(game_sound_t *out);
void     game_status(char *out, size_t n);
