// NEON STRAY — Internal shared game state.
#pragma once

#include "cat.h"
#include "game.h"
#include "plat.h"
#include "world.h"

#define NS_SAVE_MAGIC 0x4E535431u /* "NST1" */
#define NS_SAVE_VER   1u

typedef enum {
    UI_PLAY = 0,
    UI_MENU,
    UI_DARK,
} ui_mode_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t  sound_on;
    uint8_t  voice_on;
    uint8_t  brightness;   /* 1..5 */
    uint8_t  rain_on;
    uint16_t meows;
    uint16_t jumps;
    uint16_t bottles;
    uint16_t friends;
} ns_save_t;

#define MAX_FX 28

typedef enum {
    FX_DUST = 0,
    FX_HEART,
    FX_ZZZ,
    FX_SPARK,
    FX_MEOW_RING,
    FX_NOTE,
} fx_kind_t;

typedef struct {
    bool      active;
    fx_kind_t kind;
    float     x, y, z;
    float     vx, vy, vz;
    float     t, dur;
    uint16_t  col;
} fx_part_t;

typedef struct {
    ui_mode_t     ui;
    float         t;
    alley_world_t world;
    cat_t         cats[CAT_COUNT];

    /* Smooth isometric camera tracking Rusty */
    float         cam_x, cam_y, cam_z;

    /* Orbiting B-12 Micro-Drone Companion around Rusty (reacts to your voice!) */
    float         drone_x, drone_y, drone_z;
    float         drone_t;
    float         drone_pulse;

    /* Voice Recognition Feedback HUD */
    bool          listening;
    float         mic_lv;
    char          cmd_text[20];
    float         cmd_banner_t;
    char          sub_text[24];
    float         sub_t;
    voice_cmd_t   last_cmd;

    /* Touch state */
    bool          touch;
    float         tx0, ty0, tx, ty;
    float         tap_ring_x, tap_ring_y, tap_ring_z, tap_ring_t;

    /* Particles */
    fx_part_t     fx[MAX_FX];

    /* Persistent stats & settings */
    ns_save_t     save;
    bool          save_dirty;
    float         save_t;
} ns_state_t;

extern ns_state_t G;

void ns_spawn_fx(fx_kind_t kind, float x, float y, float z, uint16_t col);
void ns_show_banner(const char *main_txt, const char *sub_txt, float secs);
void iso_draw_prepare(void);
void iso_draw_band(const band_t *B);
