// Mini GP internal types and shared world state W (game.c, track.c, race.c, mp.c, draw.c, help.c).
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "game.h"
#include "gfx.h"
#include "mp.h"
#include "plat.h"
#include "track.h"

#define PI_F      3.14159265f
#define MAX_KARTS 6
#define MAX_PROJ  8
#define MAX_HAZ   14
#define MAX_FX    48
#define RACE_LAPS 3

/* Selectable Mini Karts */
enum { KART_ZIPSTER, KART_APEX, KART_DUNE, KART_DRIFT, KART_TANKER, KART_COUNT };

typedef struct {
    const char *name;
    const char *tag;        /* short trait blurb */
    uint8_t col;            /* KC_* */
    uint8_t shape;          /* 0=kart, 1=formula, 2=buggy, 3=rally, 4=truck */
    uint8_t s_spd, s_acc, s_grip, s_off; /* 1..5 stat bars for garage UI */
    float top_spd;          /* px/s on road */
    float accel;            /* px/s^2 */
    float turn_rate;        /* rad/s */
    float grip;             /* lateral friction factor */
    float drift_bonus;      /* mini-turbo multiplier */
    float weight;           /* bump resistance / shove power */
} kart_spec_t;

extern const kart_spec_t KARTS[KART_COUNT];

/* Mario Kart–style Power-Up Items */
enum {
    ITEM_NONE,
    ITEM_TURBO,             /* Mushroom nitro burst + off-road immunity */
    ITEM_ROCKET,            /* Homing shell/missile ahead */
    ITEM_OIL,               /* Drop oil/banana slick behind */
    ITEM_STAR,              /* Invincible rainbow speed + knockback */
    ITEM_ZAP,               /* Lightning zap slows/spins leaders ahead */
    ITEM_COUNT
};

extern const char *const ITEM_NAMES[ITEM_COUNT];

/* Game Modes & Menus */
enum { MODE_TITLE, MODE_GARAGE, MODE_COURSE, MODE_RACE, MODE_RESULTS, MODE_MENU, MODE_DARK };
enum { MENU_MAIN, MENU_MP, MENU_SET, MENU_HELP, MENU_COUNT };
enum { STEER_GYRO, STEER_TILT, STEER_TOUCH, STEER_COUNT };
enum { RPH_COUNTDOWN, RPH_RACING, RPH_FINISH };

typedef struct {
    bool used;
    bool is_human;          /* slot 0: local player */
    bool is_peer;           /* slot 1: BLE P2 when linked */
    uint8_t spec;           /* KART_* */
    uint8_t col;            /* KC_* */
    const char *name;

    /* physics */
    float x, y, vx, vy, a;
    float steer;            /* -1..1 visual/wheel angle */
    float drift_t;          /* > 0 while drifting; >= 0.55 blue, >= 1.25 gold */
    int8_t drift_dir;       /* -1 left, +1 right, 0 none */
    float boost_t;          /* > 0: turbo flame speed boost */
    float star_t;           /* > 0: invincible rainbow star */
    float spin_t;           /* > 0: spun out by rocket/oil/zap */
    float spin_ang;         /* extra visual spin angle */
    float zap_t;            /* > 0: slowed by lightning */
    float hop_t;            /* > 0: little drift hop visual */
    float horn_t;           /* > 0: honk ripple */

    /* item */
    uint8_t item;           /* ITEM_* */
    float roulette_t;       /* > 0 while item box is spinning */

    /* race progress */
    int wp;                 /* current nearest waypoint 0..TRACK_WP-1 */
    uint8_t cp_mask;        /* 4-sector checkpoint bitmask (prevents lap cheating) */
    uint8_t lap;            /* 1..RACE_LAPS */
    float progress;         /* total race progress = (lap-1)*TRACK_WP + continuous wp */
    uint8_t rank;           /* 1..nkarts */
    bool finished;
    float finish_t;
    bool wrong_way;

    /* AI */
    float ai_lane;          /* lateral lane preference (-22..+22 px) */
    float ai_skill;         /* 0.90..1.05 */
    float ai_item_t;        /* delay before firing held item */
    float ai_lane_t;        /* timer to shift racing line */
} kart_t;

typedef struct {
    bool used;
    uint8_t owner;          /* kart index */
    float x, y, vx, vy, a;
    float life;
} proj_t;

typedef struct {
    bool used;
    uint8_t owner;
    float x, y;
    float life;
    float arm_t;            /* short grace period so dropper doesn't self-hit */
} haz_t;

typedef struct {
    bool used;
    uint8_t kind;           /* 0=smoke, 1=spark_b, 2=spark_g, 3=flame, 4=hit, 5=zap */
    float x, y, vx, vy;
    float t, len;
} fx_t;

/* Persisted save record (stored in 64 KB "kart" flash partition) */
typedef struct {
    uint8_t ver;
    uint8_t my_kart;
    uint8_t course;
    uint8_t steer;
    uint8_t sound;
    uint8_t npcs_on;
    uint8_t cup_trophy[2];  /* 0=none, 1=bronze, 2=silver, 3=gold (SP, 2P) */
    uint16_t best_ds[COURSE_COUNT]; /* best 3-lap time in deciseconds (0 = none) */
    uint16_t sp_wins, mp_wins, mp_losses;
} save_rec_t;

typedef struct {
    uint8_t mode, menu, menu_from;
    float t, mode_t;

    /* player preferences & cup progress */
    uint8_t my_kart;
    uint8_t course;
    uint8_t steer;          /* STEER_TOUCH / STEER_TILT */
    uint8_t sound;          /* 0=off, 1=quiet, 2=loud */
    bool npcs_on;
    bool auto_drive;        /* test / autopilot mode */
    bool cup_mode;
    uint8_t cup_race;       /* 0..COURSE_COUNT-1 */
    uint16_t cup_pts[MAX_KARTS];
    uint8_t help_page;
    save_rec_t save;

    /* live race state */
    uint8_t rphase;         /* RPH_COUNTDOWN / RPH_RACING / RPH_FINISH */
    float race_t;           /* race clock (seconds since GO) */
    float cd_t;             /* countdown timer (3.2 -> 0) */
    int last_cd;
    float fin_wait;         /* brief victory hold before podium */
    bool rocket_armed;      /* player held BOOT/touch during countdown 1->GO */
    uint8_t nkarts;
    kart_t karts[MAX_KARTS];
    proj_t proj[MAX_PROJ];
    haz_t haz[MAX_HAZ];
    fx_t fx[MAX_FX];

    /* camera & screen juice */
    float cx, cy;
    float shake;
    float zap_flash;
    char banner_a[28], banner_b[28];
    float banner_t;
    char big[14];
    uint8_t big_col;
    float big_t;

    /* input */
    bool touch, touch_moved;
    float tx, ty, tx0, ty0, touch_t0;
    bool boot, boot_long;
    float boot_t0;
    game_motion_t mot;
    bool tilt_valid;
    float gx0, gy0;         /* tilt centre */
    float wz;               /* signed gyro Z rate (rad/s) */
    float wheel_raw;        /* integrated + gravity-pulled wheel angle (rad) */
    float wheel0;           /* neutral wheel angle (rad) */
    float wheel;            /* current wheel deflection (rad, +CCW / -CW) */

    /* multiplayer */
    mp_t mp;

    /* RNG for deterministic synced AI/items */
    uint32_t rng;
} world_t;

extern world_t W;

/* Shared math helpers */
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float dist2(float x0, float y0, float x1, float y1) { float dx = x1 - x0, dy = y1 - y0; return dx * dx + dy * dy; }
static inline float angdiff(float a, float b)
{
    float d = a - b;
    while (d > PI_F) d -= 2 * PI_F;
    while (d < -PI_F) d += 2 * PI_F;
    return d;
}

/* Gyro wheel steering, -1 (left) .. 1 (right): ~35 deg full lock, ~3 deg deadzone. */
static inline float wheel_steer(void)
{
    float w = W.wheel, dead = 0.05f;
    w = fabsf(w) < dead ? 0.0f : w - (w > 0 ? dead : -dead);
    float s = -w / 0.56f;
    return clampf(s, -1.0f, 1.0f);
}

uint32_t wrand(void);
float wrandf(void);
int wrandi(int n);

/* Cross-file game hooks */
void game_banner(const char *a, const char *b, float secs);
void game_big(const char *t, uint8_t col, float secs);
void game_say(const char *t);
void game_sfx(sfx_t s);
void game_save_now(void);
void game_start_race(int course, bool cup, int cup_race, bool is_mp, uint32_t seed);
void game_open_menu(int from);
void game_close_menu(void);
void game_level_gyro(void);

/* race.c */
void race_setup(int course, bool is_mp, uint32_t seed);
void race_step(float dt);
void race_use_item(int ki);
void race_spawn_rocket(int owner, float x, float y, float ang);
void race_spawn_oil(int owner, float x, float y);
void race_apply_zap(int owner);
void race_apply_peer_bump(float dvx, float dvy, bool spin);
void race_fx_add(uint8_t kind, float x, float y, float vx, float vy, float len);
void race_update_ranks(void);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);

/* Layout helpers shared by draw.c and game.c */
#define BIG_Y0 32
#define BIG_DY 18
#define BIG_BH 15
#define BIG_BW 106
static inline int big_row(float x, float y, int rows)
{
    if (fabsf(x - LC) > BIG_BW / 2.0f + 5.0f) return -1;
    int r = (int)floorf((y - BIG_Y0 + 1.5f) / BIG_DY);
    if (r < 0 || r >= rows) return -1;
    return y - (BIG_Y0 + r * BIG_DY) <= BIG_BH + 1.5f ? r : -1;
}
