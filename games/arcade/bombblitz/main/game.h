// Public interface for BOMB BLITZ — Retro Multiplayer Bomberman on 232x232 Round AMOLED.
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

/* 11x11 classic Bomberman grid at 14x14 px/tile = 154x154 px centered at (116,116).
 * All 4 outer corners sit at r = 108.9 px (< VIEW_R = 113), completely unclipped! */
#define GW      11
#define GH      11
#define TILE    14
#define GRID_X0 39
#define GRID_Y0 39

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
    SET_MODE = 0,  /* 0=VS 1P, 1=STORY 1P, 2=2P BLE VS, 3=2P BLE CO-OP */
    SET_THEME,     /* 0=CLASSIC, 1=LAVA, 2=ICE, 3=NEON */
    SET_DUEL,      /* 0=4P ROYALE, 1=1V1 DUEL (in BLE VS) */
    SET_STAGE,     /* jump stage/round */
    SET_SOUND,     /* 0=MUTE, 1=SFX, 2=FULL */
    SET_GYRO,      /* 0=TOUCH, 1=GYRO+TOUCH */
    SET_HURRY,     /* trigger Sudden Death hurry-up */
    SET_POWERUP,   /* grant local bomber +1 bomb/fire/speed/kick/shield */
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
    bool    hurry;
    uint8_t mode;
    uint8_t theme;
    uint8_t sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
} game_sound_t;

extern uint16_t bblz_palette[256];
extern uint8_t  bblz_xa[LH];
extern uint8_t  bblz_xb[LH];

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
