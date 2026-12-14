// NOVA WING — Internal shared game state and data structures.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "engine3d.h"
#include "game.h"
#include "meshes.h"
#include "plat.h"

#define PI_F        3.14159265f
#define STAGE_COUNT 4
#define MAX_ENEMIES 20
#define MAX_PROPS   26
#define MAX_SHOTS   36
#define MAX_FX      28
#define MAX_DEBRIS  20

enum { MODE_TITLE = 0, MODE_STAGE, MODE_PLAY, MODE_CLEAR, MODE_OVER, MODE_MENU, MODE_DARK };
enum { STEER_GYRO = 0, STEER_TOUCH, STEER_COUNT };

typedef enum {
    EN_VIPER = 0,      /* Fast weaving crimson interceptor */
    EN_FRIGATE,        /* Armored heavy cruiser firing bursts */
    EN_TURRET,         /* Stationary ground/trench laser tower */
    EN_RING,           /* Collectible golden boost/shield ring */
    EN_POWERUP,        /* Weapon upgrade / Nova Bomb / Shield crystal */
} enemy_kind_t;

typedef struct {
    bool    used;
    uint8_t kind;
    uint8_t sub;       /* powerup subtype: 0=LASER+, 1=BOMB, 2=SHIELD */
    float   x, y, z;
    float   vx, vy, vz;
    float   phase;
    float   hp, max_hp;
    float   fire_t;
    float   flash_t;
    bool    ring_got;
} enemy_t;

typedef enum {
    PROP_MOUNTAIN = 0,
    PROP_ARCH,
    PROP_ASTEROID,
    PROP_TOWER,
} prop_kind_t;

typedef struct {
    bool    used;
    uint8_t kind;
    float   x, y, z;
    float   sx, sy, sz;
    float   rx, ry, rz;
    float   vrx, vry;
} prop_t;

typedef struct {
    bool    used;
    bool    from_player;
    bool    homing;
    int8_t  target_idx; /* >= 0 enemy index, -2 boss core, -3/-4 boss wings */
    float   x, y, z;
    float   vx, vy, vz;
    float   life;
    float   dmg;
} shot_t;

typedef struct {
    bool    used;
    uint8_t kind; /* 0=explosion, 1=ring wave, 2=hit spark, 3=nova bomb wave */
    float   x, y, z;
    float   r, r_end;
    float   t, len;
    uint8_t mat, col;
} fx_t;

typedef struct {
    bool    used;
    float   x, y, z;
    float   vx, vy, vz;
    float   rx, ry, vrx, vry;
    float   t, len;
    uint8_t mat;
} debris_t;

typedef struct {
    bool    active;
    uint8_t stage;
    float   x, y, z;
    float   hp, max_hp;
    float   wing_hp[2];
    float   flash_t, wing_flash[2];
    float   t;
    float   fire_t;
    float   sweep_t;
    bool    dying;
    float   die_t;
} boss_t;

typedef struct {
    const char *name;
    const char *sub;
    const char *boss_name;
    float       ground_y;
    float       speed;
    float       boss_dist;
} stage_spec_t;

extern const stage_spec_t STAGES[STAGE_COUNT];

typedef struct {
    uint8_t  ver;
    uint8_t  steer;
    uint8_t  sound;
    uint8_t  unlocked;      /* 1..STAGE_COUNT */
    uint8_t  medals;        /* bitmask for cleared stages */
    uint32_t hi_score;
    uint32_t total_kills;
} save_rec_t;

typedef struct {
    uint8_t mode, menu_from;
    float   t, mode_t;

    uint8_t stage;          /* 0..STAGE_COUNT-1 */
    uint8_t steer;          /* STEER_GYRO / STEER_TOUCH */
    uint8_t sound;          /* 0=OFF, 1=QUIET, 2=LOUD */
    bool    auto_pilot;     /* for deterministic simulator testing */
    bool    god_mode;
    save_rec_t save;

    /* Player NOVA-X Interceptor */
    float   px, py;         /* lateral X (-14..14), vertical Y (-9..10) */
    float   vx, vy;
    float   bank, pitch;
    float   roll_t;         /* >0 during 360-deg barrel roll (deflects enemy fire!) */
    float   roll_dir;
    float   roll_cd;
    float   shield, max_shield;
    float   boost_en;       /* 0..100 boost gauge */
    float   boost_t;        /* >0 while turbo boosting */
    float   invuln_t;       /* post-hit blink */
    float   hit_flash_t;
    uint8_t laser_lvl;      /* 1=Twin, 2=Hyper Twin, 3=Triple Plasma */
    uint8_t bombs;
    float   fire_cd;
    float   charge_t;       /* >0 while charging homing lock-on shot */
    int8_t  lock_id;        /* -1 none, >=0 enemy, -2 boss core, -3/-4 boss wings */
    float   lock_sx, lock_sy;

    /* World & Progress */
    float   dist;           /* forward distance traveled in current stage */
    float   scroll_z;       /* continuous scrolling texture coordinate */
    float   speed;
    float   shake;
    float   bomb_flash;
    uint32_t score;
    uint16_t kills, rings, hits_taken;
    float   wave_t, prop_t;
    int     wave_idx;

    /* Radio wingman comms */
    char    comm_who[14];
    char    comm_msg[28];
    float   comm_t;
    uint8_t comm_col;

    /* Entities */
    enemy_t  en[MAX_ENEMIES];
    prop_t   pr[MAX_PROPS];
    shot_t   sh[MAX_SHOTS];
    fx_t     fx[MAX_FX];
    debris_t db[MAX_DEBRIS];
    boss_t   boss;

    /* Camera cached each frame */
    e3d_cam_t cam;

    /* Input state */
    bool    touch, touch_drag;
    float   tx, ty, tx0, ty0, touch_t0, last_tap_t;
    bool    boot;
    float   boot_t0, last_boot_t;
    game_motion_t mot;
    bool    imu_ok;
    float   gx0, gy0;

    uint32_t rng;
} world_t;

extern world_t W;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int   clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

uint32_t wrand(void);
float    wrandf(void);
int      wrandi(int n);

void game_comm(const char *who, const char *msg, uint8_t col, float secs, bool speak);
void game_start_stage(int stage);
void game_trigger_roll(float dir);
void game_trigger_bomb(void);
void game_trigger_boost(void);
void game_level_gyro(void);

void draw_prepare(void);
void draw_band(const band_t *B);
void draw_band_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);
