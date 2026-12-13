// GigaWatt internal shared types & world state W.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "game.h"
#include "gfx.h"
#include "level.h"
#include "mp.h"
#include "plat.h"

#define PI_F         3.14159265f
#define MAX_ENEMIES  32
#define MAX_ITEMS    12
#define MAX_ORBS     10
#define MAX_PLATS    6
#define MAX_FX       48
#define MAX_BUMPS    6
#define VS_WIN_CORES 5

/* Playable Heroes (all 4 directly selectable: Trump, JD Vance, Elon & Jensen!) */
enum {
    HERO_TRUMP = 0,     /* President Trump (Navy Suit + Red Tie / Cyber-Bot / Gold VIP) */
    HERO_VANCE,         /* JD Vance (Beard + VP Suit & Blue Tie / Cyber-Bot / Tech Vest) */
    HERO_ELON,          /* Elon Musk (X-Flight + Jetpack / Cyber-Bot / Mars Spacesuit) */
    HERO_JENSEN,        /* Jensen Huang (Leather Jacket + GPU Badge / Cyber-Bot / Chip Lord) */
    HERO_COUNT
};

enum {
    OUTFIT_CLASSIC = 0,
    OUTFIT_BOT,
    OUTFIT_VIP,
    OUTFIT_COUNT
};

extern const char *const HERO_NAMES[HERO_COUNT];
extern const char *const HERO_TAGS[HERO_COUNT];
extern const char *const OUTFIT_NAMES[HERO_COUNT][OUTFIT_COUNT];

/* Game Modes & Menus */
enum {
    MODE_TITLE = 0,
    MODE_STAGES,
    MODE_PLAY,
    MODE_RESULTS,
    MODE_MENU,
    MODE_DARK
};

enum {
    MENU_MAIN = 0,
    MENU_MP,
    MENU_SET,
    MENU_HELP,
    MENU_COUNT
};

enum {
    CTRL_TOUCH = 0,     /* Bottom L/R run, slide up / center UP or BOOT to jump/climb! */
    CTRL_TILT,          /* Tilt watch L/R to run, tap anywhere or BOOT to jump/climb! */
    CTRL_AUTORUN,       /* One-hand auto-run mode */
    CTRL_COUNT
};

enum {
    POW_BASE = 0,       /* Standard build */
    POW_OVER,           /* Overclocked (Silicon Wafer): taller, smashes Permit Crates, absorbs 1 hit */
    POW_CRYO,           /* Liquid-Cooled Cryo Blaster: shoots freezing Cryo Orbs! */
};

enum {
    PLAY_ACTIVE = 0,
    PLAY_BEACON_SLIDE,  /* Sliding down Comm Beacon Tower */
    PLAY_BREAKER_DROP,  /* Master Breaker tripped -> Grid Titan bridge collapses! */
    PLAY_CLEAR,
    PLAY_GAMEOVER,
};

typedef struct {
    bool used;
    bool is_peer;
    uint8_t hero_id;    /* HERO_TRUMP / HERO_ELON / HERO_JENSEN */
    uint8_t outfit;     /* OUTFIT_CLASSIC / OUTFIT_BOT / OUTFIT_VIP */
    uint8_t power;      /* POW_* */
    float x, y;         /* center-bottom feet pos */
    float vx, vy;
    int8_t dir;         /* -1 left, +1 right */
    bool grounded;
    bool jumping;
    bool climbing;      /* Donkey Kong ladder climbing state! */
    bool skidding;
    bool pod;           /* 2P Co-Op Rescue Drone Pod! */
    bool dead;
    bool finished;
    float finish_t;
    float coyote_t;
    float jump_buf_t;
    float run_t;
    float cannon_t;     /* brief Booster Cannon launch invuln/trail */
    float hammer_t;     /* Donkey Kong-style Giga-Hammer barrel-smash timer! */
    float reactor_t;    /* Nuclear Micro-Reactor Overdrive invincibility */
    float invuln_t;
    float cryo_cd;
    float cryo_anim_t;
    float death_t;
    float anim_t;
    uint8_t stomp_combo;
    uint8_t lives;
    uint8_t cores;      /* VS Grid Clash Gigawatt Cores */
    uint8_t gpus_mask;  /* Bitmask 0x0F for G-P-U-S letters collected! */
    uint16_t watts;
    uint32_t score;
} player_t;

enum {
    EN_NONE = 0,
    EN_TAPE,        /* Marching Red-Tape Permit Bot */
    EN_TARIFF,      /* Walking Tariff Crate Drone -> stompable into kickable Supply Crate! */
    EN_RED_TARIFF,  /* Smart ledge-turning Red Tariff Drone */
    EN_BARREL,      /* Classic Donkey Kong Rolling Hot GPU Barrel! (jump-over bonus!) */
    EN_PLUME,       /* Rising Gas Turbine exhaust vent hazard */
    EN_ARC,         /* Rotating High-Voltage Substation Arc Bar */
    EN_SURGE,       /* Leaping Overloaded Voltage Surge */
    EN_TITAN,       /* The GRID TITAN Boss: hurls rolling GPU barrels & arcs! */
};

enum {
    EST_WALK = 0,
    EST_SQUISHED,
    EST_CRATE_IDLE,
    EST_CRATE_SLIDE,
    EST_FLIPPED,
};

typedef struct {
    bool used;
    uint8_t type;       /* EN_* */
    uint8_t state;      /* EST_* */
    uint8_t hp;
    bool jumped_over;   /* Awarded +200 Donkey Kong barrel-leap bonus? */
    bool temp_spawn;    /* Dynamic barrel tossed by Grid Titan / Arena chute */
    float x, y;
    float home_x, home_y;
    float vx, vy;
    int8_t dir;
    float timer;
    float anim;
} enemy_t;

enum {
    IT_WAFER = 1,       /* Silicon Wafer -> Overclock */
    IT_COOLANT,         /* Liquid Coolant -> Cryo Blaster */
    IT_REACTOR,         /* Nuclear Micro-Reactor -> Overdrive */
    IT_1UP,             /* Extra Shift (+1 Life) */
    IT_VS_CORE,         /* Golden Gigawatt Core in 2P VS Grid Clash! */
    IT_LOOSE_WATT,      /* Scattered Watt token when bonked in VS */
};

typedef struct {
    bool used;
    uint8_t type;
    float x, y, vx, vy;
    float emerge_t;
    float life;
} item_t;

typedef struct {
    bool used;
    uint8_t owner;      /* 0=P1, 1=P2, 2=Grid Titan */
    float x, y, vx, vy;
    float life;
    uint8_t bounces;
} orb_t;

typedef struct {
    bool used;
    float x, y;
    float x0, y0, x1, y1;
    float w;
    float speed;
    float phase;
    float dx, dy;
} mplat_t;

enum {
    FX_WATT_POP = 0,
    FX_DEBRIS,
    FX_SPARK,
    FX_DUST,
    FX_POP,
    FX_SCORE,
    FX_FIREWORK,
};

typedef struct {
    bool used;
    uint8_t kind;
    uint8_t col;
    float x, y, vx, vy;
    float t, len;
    char text[16];
} fx_t;

typedef struct {
    bool used;
    int16_t tx, ty;
    float t;
} bump_t;

typedef struct {
    uint8_t ver;
    uint8_t unlocked;
    uint8_t ctrl;
    uint8_t sound;
    uint8_t my_hero;
    uint8_t my_outfit;
    uint8_t jensen_unlocked;
    uint8_t mp_mode;
    uint16_t mp_wins;
    uint16_t total_watts;
    uint32_t hi_score;
    uint8_t clears[4];
} save_rec_t;

typedef struct {
    uint8_t mode;
    uint8_t menu;
    uint8_t menu_from;
    uint8_t help_page;
    float t, mode_t;
    uint32_t rng;

    uint8_t stage;
    uint8_t ctrl;
    uint8_t sound;
    uint8_t my_hero;
    uint8_t my_outfit;
    uint8_t secret_taps;
    bool jensen_unlocked;
    bool alice_saved;
    uint8_t mp_mode;
    bool god_mode;
    bool has_played;
    save_rec_t save;

    uint8_t pphase;
    bool is_mp_run;
    float stage_t;
    float time_left;
    float cam_x;
    float shake_t;
    float beacon_y;
    float bridge_t;
    int bridge_cut;
    float barrel_spawner_t; /* Periodic Donkey Kong rolling barrels in Starbase/Arena! */
    float vs_core_cd;
    uint8_t vs_core_seq;
    float hint_t;
    uint8_t winner;
    char result_sub[28];

    player_t p[2];

    enemy_t enemies[MAX_ENEMIES];
    int nenemies;
    item_t items[MAX_ITEMS];
    orb_t orbs[MAX_ORBS];
    mplat_t plats[MAX_PLATS];
    int nplats;
    fx_t fx[MAX_FX];
    bump_t bumps[MAX_BUMPS];

    uint8_t tiles[LEVEL_H][LEVEL_MAX_W];
    uint8_t multi_cnt[LEVEL_H][LEVEL_MAX_W];
    uint16_t lvl_w;
    uint8_t lvl_theme;
    uint16_t goal_tx;

    bool touch, touch_moved;
    float tx, ty, tx0, ty0, touch_t0;
    bool boot, boot_prev, boot_long;
    float boot_t0;
    bool jump_held, jump_prev;
    bool climb_up, climb_dn;
    bool cryo_req;
    float move_in;
    game_motion_t mot;
    bool tilt_valid;
    float gx0;

    char banner_a[26], banner_b[26];
    float banner_t;

    mp_t mp;
} world_t;

extern world_t W;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

uint32_t wrand(void);
float wrandf(void);
int wrandi(int n);

void game_banner(const char *a, const char *b, float secs);
void game_sfx(sfx_t s);
void game_save_now(void);
void game_unlock_jensen(const char *reason);
void game_start_stage(int stage, int mp_mode, bool is_mp, uint32_t seed);
void game_open_menu(int from);
void game_close_menu(void);

void play_setup(int stage, int mp_mode, bool is_mp, uint32_t seed);
void play_step(float dt);
void play_spawn_fx(uint8_t kind, float x, float y, float vx, float vy, uint8_t col, float len, const char *txt);
void play_spawn_item(uint8_t type, float x, float y, bool emerge);
void play_spawn_orb(uint8_t owner, float x, float y, int dir);
void play_spawn_barrel(float x, float y, int8_t dir);
void play_bump_tile(int tx, int ty, uint8_t who, bool over, bool from_net);
void play_apply_net_watt(int tx, int ty);
void play_apply_net_enemy(uint8_t idx, int16_t act, float x);
void play_apply_net_bonk(uint8_t kind, float dvx, float dvy);
void play_apply_net_goal(uint8_t kind, int16_t val, float fin_t);
void play_apply_net_pod_pop(float x, float y);
void play_trigger_breaker(uint8_t who, bool from_net);

#define BIG_Y0 32
#define BIG_DY 19
int big_row(float x, float y, int n);
void draw_prepare(void);
void draw_band(const band_t *B);
