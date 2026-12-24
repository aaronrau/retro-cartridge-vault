// Public interface for ACE COURT — Native 464x464 16-Bit RGB565 Single & Multiplayer Tennis.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LW      464
#define LH      464
#define LC      232
#define VIEW_R  228
#define BAND_H  16
#define NBANDS  29

typedef struct {
    uint16_t *px;   /* host-endian RGB565 band buffer (LW * BAND_H) */
    int       y0, y1;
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
    SET_MODE = 0,  /* 0=1P QUICK, 1=1P GRAND SLAM CUP, 2=2P TABLETOP, 3=2P BLE */
    SET_COURT,     /* 0=LONDON GRASS, 1=PARIS CLAY, 2=TOKYO NIGHT */
    SET_DIFF,      /* 0=ROOKIE, 1=PRO, 2=LEGEND */
    SET_CHAR,      /* 0=KENJI, 1=MAYA, 2=BRUNO, 3=SORA */
    SET_SOUND,     /* 0=MUTE, 1=SFX, 2=FULL */
    SET_GYRO,      /* 0=TOUCH, 1=TOUCH+GYRO */
    SET_POINT,     /* award point to 0=P1 or 1=P2 (test helper) */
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
    uint8_t court;
    uint8_t rally;
    uint8_t sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
} game_sound_t;

extern uint16_t ac_xa[LH];
extern uint16_t ac_xb[LH];

void     game_init(void);
void     game_post(const game_ev_t *e);
void     game_post_simple(ev_type_t t, int a, int b);
void     game_tick(float t, float dt, const game_motion_t *m);
void     game_frame_begin(void);
void     game_draw(const band_t *B);
int      game_brightness(void);
int      game_frame_ms(void);
void     game_sound_state(game_sound_t *out);
void     game_status(char *out, size_t n);
