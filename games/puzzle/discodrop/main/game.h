// Public interface for DISCO DROP — Circular Disco Tetris on 232x232 (464x464 2x) Round AMOLED.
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
    SET_MODE = 0,
    SET_TRACK,
    SET_SOUND,
    SET_GYRO,
    SET_LEVEL,
    SET_FEVER,
    SET_FILL_RING,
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
    bool    playing;
    bool    paused;
    bool    gameover;
    bool    fever;
    uint8_t track;      /* 0..2 disco tracks */
    uint8_t level;      /* 1..15 */
    float   bpm;        /* 122..136 BPM */
    float   beat_phase; /* 0..1 within current quarter-note kick */
} game_sound_t;

extern uint16_t disco_palette[256];
extern uint8_t  disco_xa[LH];
extern uint8_t  disco_xb[LH];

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
