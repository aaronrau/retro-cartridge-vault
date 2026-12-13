// Ring Road internals shared by game.c (rules), cars.c (vehicles, people, police) and draw.c.
#pragma once
#include <math.h>
#include "city.h"
#include "game.h"
#include "gfx.h"
#include "mp.h"
#include "plat.h"

#define PI_F 3.14159265f
#define MAX_CARS 30
#define MAX_PEDS 26
#define MAX_FX 32
#define MAX_DROPS 3
#define FLOW_N 48              /* police distance field window, tiles */
#define CITY_SEED 0x52494E47u  /* "RING" */
#define GOAL_CASH 50000

/* ------------------------------------------------------------------ cars */

enum { M_COMPACT, M_SEDAN, M_TAXI, M_SPORTS, M_VAN, M_TRUCK, M_POLICE, M_RIOT, M_COUNT };
typedef struct {
    const char *name;
    uint8_t len, wid;          /* world pixels */
    float accel, vmax, grip, mass, hp;
} model_t;
extern const model_t MODELS[M_COUNT];

enum { R_NONE, R_TRAFFIC, R_PARKED, R_POLICE, R_PLAYER, R_TARGET, R_WRECK };
enum { AI_LANE, AI_CHASE, AI_BLOCK, AI_FLEE, AI_IDLE };

typedef struct {
    uint8_t used, model, colour, role, ai, dir, driver;
    int8_t plan;               /* direction chosen for the next junction */
    int16_t tx, ty;            /* lane target tile */
    float x, y, a, vx, vy;     /* position, heading (0 = east, y down), velocity */
    float steer, thr;          /* controls -1..1 */
    bool hand;                 /* handbrake */
    float hp, fire;            /* fire > 0: burning, seconds left */
    float skid, stuck, back, think, smoke, hit_cool;
    float stun;                /* bumped by the player: stops for a moment */
    float fast;                /* police at heat 5: faster than the player */
} car_t;

/* ------------------------------------------------------------------ people, effects */

enum { PS_WALK, PS_FLEE, PS_DIVE, PS_DOWN };
typedef struct {
    uint8_t used, state, shirt, skin;
    float x, y, a, t, vx, vy, step;
} ped_t;

enum { FX_BOOM, FX_SMOKE, FX_SPARK, FX_TEXT };
typedef struct {
    uint8_t used, kind;
    float x, y, t, life;
    int16_t value;
} fx_t;

typedef struct {
    uint8_t used;
    float x, y;
    int16_t value;
} drop_t;

/* ------------------------------------------------------------------ jobs */

enum { J_NONE, J_COURIER, J_RACE, J_BOOST, J_TAKEDOWN, J_GETAWAY, J_COUNT };
typedef struct {
    uint8_t type, stage, tier, cp, ncp;
    int8_t car, beacon;
    int16_t gx, gy;            /* goal tile */
    float timer;               /* seconds left, 0 = none */
    int32_t pay;
    int16_t cpx[6], cpy[6];
    char what[24];
} job_t;

/* ------------------------------------------------------------------ the world */

enum { MODE_TITLE, MODE_PLAY, MODE_PAUSE, MODE_DOWN, MODE_DARK };   /* MODE_PAUSE: the menu is open */
enum { MENU_MAIN, MENU_MAP, MENU_HELP, MENU_SET, MENU_MP };
enum { STEER_TOUCH, STEER_TILT, STEER_GYRO };

/* The menu's buttons: one column, the same layout on every page (game.c taps, draw.c draws). */
#define MENU_Y0 34   /* top of the first button */
#define MENU_DY 17   /* from one button to the next */
#define MENU_BH 14
#define MENU_BW 96

/* The button row under a tap, or -1. */
static inline int menu_row(float x, float y)
{
    if (fabsf(x - LC) > MENU_BW / 2 + 6) return -1;
    float r = floorf((y - MENU_Y0 + 1.5f) / MENU_DY);
    if (r < 0 || r > 5) return -1;
    float in = y - (MENU_Y0 + r * MENU_DY);
    return in >= -1.5f && in <= MENU_BH + 1.5f ? (int)r : -1;
}
enum { CR_JACK, CR_JACK_COP, CR_HIT_PED, CR_RAM_COP, CR_WRECK_COP };

/* Randomized street outfit rolled fresh every time the player starts a run */
typedef struct {
    uint8_t jacket;     /* 0..CC_COUNT-1 -> P_CAR + jacket*2 (body + shade) */
    uint8_t shirt;      /* inner shirt / stripe palette colour */
    uint8_t pants;      /* jeans / trousers palette colour */
    uint8_t shoes;      /* sneaker palette colour */
    uint8_t skin;       /* 0..2 -> P_SKIN1..P_SKIN3 */
    uint8_t hair;       /* hair / cap palette colour */
    uint8_t hat;        /* 0=hair, 1=baseball cap, 2=beanie, 3=pompadour+shades, 4=bandana */
    uint8_t style;      /* 0=open jacket, 1=track stripe, 2=hoodie, 3=street vest */
} outfit_t;

typedef struct {
    uint8_t mode;
    float t;                   /* game seconds */
    float mode_t;              /* time in this mode */
    /* the player */
    bool in_car;
    int car;
    float px, py, pa, pspeed, php, pdown;
    outfit_t outfit;           /* randomized each start */
    /* input */
    bool touch, touch_moved;
    float tx, ty, touch_t0, tx0, ty0;
    bool boot;
    float boot_t0;
    uint8_t steer_mode;        /* STEER_TOUCH, STEER_TILT, STEER_GYRO */
    float gx, gy, gz, gx0, gy0;
    bool tilt_valid;
    /* the gyro wheel: how far the board is turned (rad, counter-clockwise as you look at it) */
    float wheel, wheel_raw, wheel0, wz;
    /* the menu */
    uint8_t menu, help_page, menu_from;
    float menu_anim;           /* 0..1 while it slides down */
    uint16_t rescues;          /* times a stuck car was put back on the road */
    float blocked_t;           /* when the player's car last touched a wall or a car (not the job's target) */
    /* camera */
    float cx, cy, z, shake;
    int attract;               /* title screen: the car the camera follows */
    /* score */
    int32_t cash, earned;
    uint8_t mult, won;
    uint16_t jobs_done;
    /* heat */
    uint8_t heat;
    bool seen;
    float unseen, caught_t, block_t, spawn_t, ram_cool, heat_flash;
    uint8_t down_kind;         /* 0 caught, 1 wrecked */
    /* job */
    job_t job;
    float beacon_cool, paint_t, drop_t, warn_cool;
    int8_t near_beacon;
    /* banners */
    char banner[30], sub[30], big[16];
    float banner_t, big_t;
    uint8_t big_col;
    /* options */
    uint8_t sound;
    bool god;
    float save_t;
    bool dirty;
    /* pools */
    car_t cars[MAX_CARS];
    ped_t peds[MAX_PEDS];
    fx_t fx[MAX_FX];
    drop_t drops[MAX_DROPS];
    /* police distance field */
    uint8_t flow[FLOW_N * FLOW_N];
    int16_t flow_x0, flow_y0, flow_px, flow_py;
    /* sound state */
    float siren, skid;
    /* Bluetooth multiplayer */
    mp_t mp;
} world_t;

extern world_t W;

/* helpers */
static inline float angdiff(float a, float b)
{
    float d = a - b;
    while (d > PI_F) d -= 2 * PI_F;
    while (d < -PI_F) d += 2 * PI_F;
    return d;
}

/* Gyro steering, -1 (left) .. 1 (right): about 35 degrees of turn is full lock, 3 degrees of
 * play in the middle. Turning the board counter-clockwise (left) turns the car to its left. */
static inline float wheel_steer(void)
{
    float w = W.wheel, dead = 0.05f;
    w = fabsf(w) < dead ? 0 : w - (w > 0 ? dead : -dead);
    float s = -w / 0.56f;
    return s > 1 ? 1 : s < -1 ? -1 : s;
}
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float rndf(void) { return (plat_rand() & 0xFFFFFF) / 16777216.0f; }
static inline int rndi(int n) { return n > 0 ? (int)(plat_rand() % (uint32_t)n) : 0; }
static inline float dist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }
/** The player's position (on foot or in a car). */
static inline float player_x(void) { return W.in_car ? W.cars[W.car].x : W.px; }
static inline float player_y(void) { return W.in_car ? W.cars[W.car].y : W.py; }

/* cars.c */
void cars_reset(void);
void cars_step(float dt);                /* physics, AI, collisions, people, spawning */
int car_spawn(int model, int colour, int role, float x, float y, float a, float v);
int car_spawn_lane(int model, int colour, int role, int dmin, int dmax);
void car_free(int i);
void car_damage(int i, float hp, int by);
void car_explode(int i);
int ped_spawn(float x, float y, int state);
void police_update(float dt);            /* heat director: spawning, roadblocks */
bool police_sees(float x, float y);
void flow_update(void);
float car_speed(const car_t *c);
void fx_add(int kind, float x, float y, float life, int value);

/* game.c, called from cars.c and mp.c */
void game_crime(int kind, float x, float y);
void game_player_hit(float impact);
void game_car_wrecked(int i, int by);
void game_ped_hit(int by_car);
void game_banner(const char *text, const char *sub, float secs);
void game_big(const char *text, uint8_t col, float secs);
void game_say(const char *text);
void game_award_cash(int32_t amount);
void game_enter_play(void);
void game_cancel_job(void);
void game_clear_heat(void);
/** Where the yellow pointer points (the job's target or MP objective); false if nowhere. */
bool game_target(float *x, float *y);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);
