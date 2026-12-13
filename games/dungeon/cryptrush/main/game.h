// Crypt Rush — Fast-Paced 1-2P BLE Multiplayer Dungeon Crawler with Classes, Bosses & Loot.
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
    EV_KEY_DIR,     /* host sim convenience: a = dx (-1/0/1), b = dy (-1/0/1) */
    EV_CMD_START,   /* host sim / console: a = class (0..3), b = floor (0..3) */
    EV_CMD_MP,      /* a = 0 off, 1 host, 2 join, 3 auto */
    EV_CMD_SKILL,
    EV_CMD_CHEST,   /* open/grant chest reward for testing */
    EV_CMD_ATTACK,  /* host sim convenience: trigger primary attack */
    EV_CMD_MAP,     /* host sim convenience: toggle explored dungeon map */
} ev_type_t;

typedef struct {
    uint8_t type;
    float   x, y;
    int     a, b;
} game_ev_t;

typedef struct {
    bool  valid;
    float gx, gy, gz; /* screen-aligned unit gravity vector (+gx = right, +gy = down) */
    float wz;         /* Z gyro rad/s */
} game_motion_t;

typedef enum {
    CLS_KNIGHT = 0, /* Vanguard Tank: heavy cleave + Aegis Shield Slam (shields party!) */
    CLS_RANGER = 1, /* Agile Marksman: rapid piercing arrows + Volley Dash */
    CLS_MAGE   = 2, /* Arcane Blaster: homing bolts + Nova Blast (melts spawners!) */
    CLS_CLERIC = 3, /* Holy Support: radiant mace waves + Sanctuary Heal (heals party!) */
    CLS_COUNT  = 4
} hero_cls_t;

typedef enum {
    SFX_NONE = 0,
    SFX_UI_CLICK,
    SFX_UI_BACK,
    SFX_SLASH,
    SFX_ARROW,
    SFX_MAGIC,
    SFX_HOLY,
    SFX_HIT,
    SFX_HURT,
    SFX_KILL,
    SFX_SPAWNER,
    SFX_KEY,
    SFX_DOOR,
    SFX_CHEST,
    SFX_FOOD,
    SFX_SKILL,
    SFX_BOSS_ROAR,
    SFX_FLOOR_CLEAR,
    SFX_REVIVE,
    SFX_GAMEOVER,
    SFX_COUNT
} sfx_t;

typedef enum {
    BGM_NONE = 0,
    BGM_TITLE,
    BGM_CRYPT,
    BGM_DEEP,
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
