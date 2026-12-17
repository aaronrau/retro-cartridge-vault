// Public interface for HAMSTER SKIES — Multiplayer Hamster & Birds Asteroids on 232x232 Round AMOLED.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LW      232
#define LH      232
#define LWP     240
#define LC      116
#define VIEW_R  113
#define ARENA_R 96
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
    SET_MODE = 0,  /* 0=1P SOLO, 1=1P+AI BUDDY, 2=2P BLE CO-OP */
    SET_HERO,      /* 0=HAMSTER, 1=BIRD */
    SET_WAVE,
    SET_SOUND,
    SET_GYRO,
    SET_OWL,       /* spawn Golden Owl UFO boss */
    SET_PWRUP,     /* drop spread shot powerup */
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
    bool    owl_active;
    uint8_t enemies_left;
    uint8_t wave;
    uint8_t sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
} game_sound_t;

extern uint16_t hsky_palette[256];
extern uint8_t  hsky_xa[LH];
extern uint8_t  hsky_xb[LH];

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
