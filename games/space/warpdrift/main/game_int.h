// Warp Drift internal engine state: Starships, Gravity Well, Asteroids, FTL Sector Map & BLE 2P.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "plat.h"

#define ARENA_W     260.0f
#define ARENA_H     260.0f
#define MAX_ROIDS   26
#define MAX_ENEMIES 12
#define MAX_PROJS   48
#define MAX_DRONES  8
#define MAX_PICKUPS 20
#define MAX_FX      40
#define MAX_BEACONS 9
#define MAX_SECTORS 5

typedef enum {
    MODE_TITLE = 0,
    MODE_SHIP,      /* Pick Asymmetric Starship (Vanguard / Pyroclast / Spectre / Aegis) */
    MODE_SECTOR,    /* FTL Branching Star Sector Map + Pursuing Red Armada Line! */
    MODE_SHOP,      /* Spend Scrap on FTL Systems: Shields, Weapons, Engines, Reactor, Repair! */
    MODE_PLAY,      /* Live Space Arena: Gravity Well + Splitting Asteroids + Combat! */
    MODE_MENU,      /* Pause Menu (Resume, Shop/Upgrades, Gyro/Drag, Zero Tilt, 2P, Help, Library) */
    MODE_HELP,
    MODE_MP,        /* 2P BLE Lobby: Co-Op Campaign OR 1v1 Gravity-Well Duel! */
    MODE_CLEAR,     /* Beacon Cleared: Scrap Haul -> Return to Star Map! */
    MODE_GAMEOVER,
    MODE_VICTORY,
    MODE_DARK,
} wd_mode_t;

typedef enum {
    BCN_START = 0,
    BCN_COMBAT,     /* Raiders + Planet Gravity Well + Asteroids */
    BCN_ASTEROIDS,  /* Rich Mineral Asteroid Belt + Salvage Pods (huge Scrap!) */
    BCN_NEBULA,     /* Ion Nebula (slows Armada pursuit + Ambush/Derelict!) */
    BCN_SHOP,       /* Orbital Outpost: Spend Scrap on Systems & Repairs! */
    BCN_BOSS,       /* Exit Warp Boss (Sector 5 = 3-Phase Void Flagship!) */
} beacon_kind_t;

typedef enum {
    PROJ_LASER = 0, /* fast cyan/gold pulse */
    PROJ_PLASMA,    /* heavy orange slag */
    PROJ_SEEKER,    /* homing violet crystal */
    PROJ_ION,       /* shield-stripping electric arc */
    PROJ_MISSILE,   /* shield-piercing warhead! */
    PROJ_ENEMY,     /* crimson raider bolt */
} proj_kind_t;

typedef struct {
    const char *name;
    const char *role;
    const char *prim_name;
    const char *spec_name;
    uint8_t     col_main;
    uint8_t     col_trim;
    int         base_hull;
    int         base_shields;   /* starting FTL shield bubbles (1..2) */
    float       max_energy;
    float       energy_regen;   /* energy/sec */
    float       thrust;         /* px/s^2 */
    float       max_spd;
    float       prim_cost;
    float       spec_cost;
    int         prim_dmg;
    float       fire_rate;
} ship_spec_t;

typedef struct {
    bool        active;
    bool        alive;
    uint8_t     ship;           /* ship_id_t */
    uint8_t     pwr;            /* reactor_mode_t: WEP / SHD / ENG */
    float       x, y, vx, vy;
    float       ang;            /* radians */
    int         hull, max_hull;
    int         shields, max_shields;
    float       shd_charge;     /* 0..1 recharge bar for next FTL shield bubble! */
    float       energy, max_energy;
    float       fire_cd;
    float       spec_cd;
    float       cloak_t;        /* Spectre cloak invisibility */
    float       blink_t;        /* Vanguard phase-blink invulnerability */
    float       whip_t;         /* Gravity Whip slingshot boost glow! */
    float       hit_t;
    float       ion_t;          /* Ionized shield stun */
    bool        thrusting;
    /* FTL Run System Upgrade Levels (1..4) */
    uint8_t     lv_wep;
    uint8_t     lv_shd;
    uint8_t     lv_eng;
    uint8_t     lv_rct;
} craft_t;

typedef struct {
    bool        active;
    uint8_t     kind;           /* 0=Terran, 1=Gas Giant, 2=Lava World, 3=Neutron Star */
    float       x, y;
    float       r;              /* solid collision radius */
    float       grav;           /* gravity well strength */
} planet_t;

typedef struct {
    bool        active;
    uint8_t     sz;             /* 2=Large, 1=Medium, 0=Small */
    uint8_t     rich;           /* 1 = gold mineral vein (extra scrap!) */
    float       x, y, vx, vy;
    float       ang, spin;
    float       r;
    int         hp;
    float       hit_t;
} roid_t;

typedef struct {
    bool        active;
    bool        is_boss;
    uint8_t     kind;           /* 0=Scout, 1=Interceptor, 2=Cruiser, 3=Flagship Boss */
    float       x, y, vx, vy;
    float       ang;
    int         hull, max_hull;
    int         shields, max_shields;
    float       shd_charge;
    float       fire_cd;
    float       spec_cd;
    float       hit_t;
    float       ion_t;
    int         phase;          /* Boss 1..3 */
} enemy_ship_t;

typedef struct {
    bool        active;
    uint8_t     kind;           /* 0=Aegis Drone, 1=Spectre Gravity Mine */
    uint8_t     owner;          /* 0=P0, 1=P1 */
    float       x, y, vx, vy;
    float       ang;
    float       life;
    float       fire_cd;
} drone_t;

typedef struct {
    bool        active;
    uint8_t     kind;           /* proj_kind_t */
    uint8_t     owner;          /* 0=P0, 1=P1, 2=Enemy/Boss */
    float       x, y, vx, vy;
    float       life;
    int         dmg;
    bool        pierce_shd;     /* Missiles bypass FTL shields! */
} proj_t;

typedef struct {
    bool        active;
    uint8_t     kind;           /* 0=Scrap, 1=Energy Cell, 2=Hull Patch */
    float       x, y, vx, vy;
    float       life;
    int         val;
} pickup_t;

typedef struct {
    bool        active;
    uint8_t     kind;           /* 0=spark, 1=ring, 2=text */
    uint8_t     col;
    float       x, y, vx, vy;
    float       r, max_r;
    float       t, dur;
    char        text[28];
} fx_t;

typedef struct {
    uint8_t     kind;           /* beacon_kind_t */
    uint8_t     x, y;           /* map coords inside 155x155 circular dial */
    uint8_t     links[3];       /* up to 3 connected beacon indices (0xFF = none) */
    bool        visited;
    bool        cleared;
} beacon_t;

/* Persistent Hangar Save (CRC-protected in 64 KB "warp" partition magic WRP1 or NVS fallback) */
typedef struct {
    uint32_t    ver;            /* 1 */
    uint8_t     ship;           /* last selected ship 0..3 */
    uint8_t     best_sector;
    uint8_t     flagships_slain;
    uint8_t     duel_wins;
    uint32_t    total_scrap;
    uint32_t    rocks_crushed;
    uint32_t    ships_sunk;
    uint8_t     sound_mode;
    uint8_t     pad[3];
} save_rec_t;

typedef struct {
    wd_mode_t   mode;
    wd_mode_t   prev_mode;
    float       t;
    float       mode_t;
    uint32_t    rng;

    /* Campaign / Duel state */
    bool        duel_mode;      /* true = 2P 1v1 Gravity-Well Duel; false = 1-2P Sector Campaign */
    int         duel_score[2];  /* First to 3 wins in 2P Duel! */
    int         sector;         /* 0..4 (Sector 1..5) */
    beacon_t    beacons[MAX_BEACONS];
    int         cur_bcn;
    int         sel_bcn;        /* highlighted jump target on Sector Map */
    float       armada_x;       /* Advancing Red Armada wave X on Sector Map! */
    int         scrap;          /* Current run FTL Scrap currency */
    int         run_kills;
    int         run_rocks;
    int         beacon_scrap;
    bool        in_nebula;
    bool        in_run;
    float       clear_t;
    float       shake_t;

    /* Space Arena entities */
    craft_t     p[2];           /* p[0] = local pilot, p[1] = 2P BLE ally or duel rival */
    planet_t    planet;
    roid_t      roids[MAX_ROIDS];
    enemy_ship_t enemies[MAX_ENEMIES];
    drone_t     drones[MAX_DRONES];
    proj_t      projs[MAX_PROJS];
    pickup_t    pickups[MAX_PICKUPS];
    fx_t        fx[MAX_FX];

    /* Camera */
    float       cam_x, cam_y;

    /* Banner */
    char        banner_a[28];
    char        banner_b[28];
    uint8_t     banner_col;
    float       banner_t;

    /* Controls (QMI8658 Gyro/Tilt flight ON by default; tap = fire!) */
    bool        touch;
    float       tx0, ty0, tx, ty;
    bool        fire_hold;
    bool        fire_tap;
    bool        stick_active;
    float       move_x, move_y;
    int         key_dx, key_dy;
    bool        gyro_ctrl;
    bool        gyro_need_zero;
    float       gx0, gy0;
    float       tilt_x, tilt_y;

    /* UI */
    int         ui_ship;
    int         help_page;
    int         sound_mode;

    /* 2P BLE */
    bool        mp_active;
    bool        mp_is_host;
    bool        mp_want_duel;
    float       mp_tx_t;
    uint8_t     mp_peer_ship;

    /* Save */
    save_rec_t  sv;
    bool        dirty_save;
    float       save_cd;
    bgm_t       cur_bgm;
} wd_state_t;

extern wd_state_t W;

uint32_t wd_rand(void);
float    wd_frand(void);
void     wd_banner(const char *a, const char *b, uint8_t col, float secs);
void     wd_sfx(sfx_t s);
void     wd_set_bgm(bgm_t b);

/* ships.c */
const ship_spec_t *ship_spec(uint8_t id);
void               ship_init_craft(craft_t *c, uint8_t id, bool reset_upgrades);
void               ship_apply_upgrades(craft_t *c, bool refill);
int                ship_upgrade_cost(uint8_t cur_lv);

/* sector.c */
const char *sector_name(int sec);
const char *beacon_label(uint8_t kind);
void        sector_generate(int sec);
bool        sector_can_jump(int from_idx, int to_idx);
void        sector_enter_beacon(int bcn_idx);

/* play.c */
void play_start_campaign(uint8_t ship_id);
void play_start_duel(uint8_t ship_id);
void play_setup_encounter(beacon_kind_t kind, bool armada_ambush);
void play_tick(float dt);
void play_fire_primary(int pidx);
void play_fire_special(int pidx);
void play_cycle_reactor(void);
void play_fx_ring(float x, float y, float max_r, uint8_t col, float dur);
void play_fx_text(float x, float y, const char *txt, uint8_t col);
void play_fx_sparks(float x, float y, uint8_t col, int count);
void play_apply_remote_hit(uint8_t target_type, uint8_t idx, int dmg, bool pierce_shd, bool ion);
void play_apply_remote_spec(uint8_t ship_id, float x, float y);

/* mp.c */
void mp_start(int role);
void mp_stop(void);
void mp_tick(float dt);
void mp_send_hello(void);
void mp_send_start(bool duel, int sector, int bcn, uint32_t seed);
void mp_send_hit(uint8_t target_type, uint8_t idx, int dmg, bool pierce_shd, bool ion);
void mp_send_spec(uint8_t ship_id, float x, float y);
void mp_send_duel_score(int s0, int s1);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);
