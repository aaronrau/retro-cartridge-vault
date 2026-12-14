// NOVA WING — High-Def 232x232 True-3D Space Rail Shooter (portable public contract).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LW       232
#define LH       232
#define LWP      240    /* 16-byte aligned row pitch for PIE SIMD */
#define BAND_H   8      /* 29 horizontal 8-row strips -> fits 100% in L1 cache */
#define NBANDS   ((LH + BAND_H - 1) / BAND_H)
#define LC       116
#define VIEW_R   114

typedef struct {
    uint8_t *px;        /* LWP * (y1 - y0) logical palette bytes */
    int      y0, y1;
} band_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_SET,
} ev_type_t;

enum {
    SET_STAGE = 0,
    SET_STEER,
    SET_SOUND,
    SET_AUTO,
    SET_GOD,
    SET_BOSS,
    SET_ROLL,
    SET_BOMB,
    SET_COUNT_
};

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;       /* in 232x232 logical coordinates */
} game_ev_t;

typedef struct {
    bool  valid;
    float gx, gy, gz;   /* screen-aligned unit gravity vector */
    float wz;           /* signed gyro Z rate (rad/s) */
} game_motion_t;

typedef struct {
    bool  paused;
    bool  engine;
    float rpm;          /* 0..1 thruster pitch */
    float boost;        /* 0..1 afterburner roar */
    bool  boss;         /* boss music mode */
    bool  playing;      /* active flight BGM */
    bool  title;        /* heroic title fanfare */
} game_sound_t;

/* Palette is dynamically themed per stage (256 RGB565 colors = 16 materials x 16 shades).
 * Updated on stage transitions; screen.c syncs its big-endian LUT via game_palette_gen(). */
extern uint16_t e3d_palette[256];
uint32_t game_palette_gen(void);

void    game_init(void);
void    game_post(const game_ev_t *e);
void    game_post_simple(ev_type_t t, int a, int b);
void    game_tick(float t, float dt, const game_motion_t *m);
void    game_frame_begin(void);
void    game_draw(const band_t *B);
void    game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);
int     game_frame_ms(void);
uint8_t game_brightness(void);
void    game_sound(game_sound_t *s);
void    game_status(char *buf, int n);
void    game_save_now(void);
