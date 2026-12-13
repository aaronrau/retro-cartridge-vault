// Warp Drift — 1-2P BLE Space Combat Roguelike: Gravity-Well Dogfights x Splitting Asteroids x Reactor Sector Jumps.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_KEY_DIR,     /* host sim: a = dx, b = dy */
    EV_CMD_START,   /* a = ship (0..3), b = mode (0=campaign, 1=duel) */
    EV_CMD_MP,      /* a = 0 off, 1 host, 2 join, 3 auto */
    EV_CMD_FIRE,
    EV_CMD_SPEC,
    EV_CMD_REACTOR,
    EV_CMD_JUMP,    /* jump to beacon index a */
} ev_type_t;

typedef struct {
    uint8_t type;
    float   x, y;
    int     a, b;
} game_ev_t;

typedef struct {
    bool  valid;
    float gx, gy, gz; /* screen-aligned gravity (+gx = right, +gy = down) */
    float wz;
} game_motion_t;

typedef enum {
    SHIP_VANGUARD  = 0, /* Balanced Interceptor: Twin Pulse Lasers + Phase Blink */
    SHIP_PYROCLAST = 1, /* Heavy Dreadnought: Plasma Slag Cannon + Solar Nova Ring */
    SHIP_SPECTRE   = 2, /* Stealth Kiter: Homing Seeker Shards + Cloak & Gravity Mine */
    SHIP_AEGIS     = 3, /* Support Carrier: Shield-Busting Ion Burst + Repair/Attack Drones */
    SHIP_COUNT     = 4
} ship_id_t;

typedef enum {
    PWR_WEP = 0, /* +60% fire rate & weapon energy regen */
    PWR_SHD = 1, /* +100% shield bubble recharge & damage absorption */
    PWR_ENG = 2, /* +50% thrust/turn speed & +35% dodge chance */
    PWR_COUNT = 3
} reactor_mode_t;

typedef enum {
    SFX_NONE = 0,
    SFX_UI_CLICK,
    SFX_UI_BACK,
    SFX_LASER,
    SFX_PLASMA,
    SFX_SEEKER,
    SFX_ION,
    SFX_SPECIAL,
    SFX_BLINK,
    SFX_SHIELD_HIT,
    SFX_HULL_HIT,
    SFX_ROCK_SPLIT,
    SFX_EXPLODE,
    SFX_SCRAP,
    SFX_REACTOR,
    SFX_WARP,
    SFX_UPGRADE,
    SFX_BOSS_WARN,
    SFX_VICTORY,
    SFX_GAMEOVER,
    SFX_COUNT
} sfx_t;

typedef enum {
    BGM_NONE = 0,
    BGM_TITLE,
    BGM_SPACE,
    BGM_NEBULA,
    BGM_BOSS,
    BGM_VICTORY,
    BGM_COUNT
} bgm_t;

void    game_init(void);
void    game_post(const game_ev_t *ev);
void    game_post_simple(ev_type_t type, int a, int b);
void    game_tick(float t, float dt, const game_motion_t *m);
void    game_frame_begin(void);
void    game_draw(const band_t *B);
int     game_frame_ms(void);
uint8_t game_brightness(void);
void    game_status(char *buf, int n);
void    game_save_now(void);

#ifdef __cplusplus
}
#endif
