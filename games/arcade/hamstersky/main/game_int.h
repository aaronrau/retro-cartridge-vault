// Internal shared state for HAMSTER SKIES (game.c + mp.c + draw.c).
#pragma once
#include "game.h"
#include "plat.h"

#define MAX_ENEMIES 26
#define MAX_BULLETS 28
#define MAX_PUPS    4
#define MAX_PARTS   60
#define MAX_STARS   36

typedef enum {
    ST_TITLE = 0,
    ST_LOBBY,
    ST_PLAY,
    ST_PAUSE,
    ST_GAMEOVER,
} state_t;

typedef enum {
    MODE_SOLO = 0,  /* 1P Classic Solo Asteroids */
    MODE_BUDDY,     /* 1P + AI Wingman (Hamster & Bird Team!) */
    MODE_BLE_COOP,  /* 2P Wireless BLE Watch-to-Watch Co-Op! */
} hmode_t;

typedef enum {
    HERO_HAMSTER = 0, /* Captain Chubby in Golden Hamster-Ball Starship */
    HERO_BIRD    = 1, /* Pip the Bluejay Sky-Ace */
} hero_t;

typedef enum {
    EN_PIGEON = 0,  /* Jumbo/Med/Small splitting puffy flock birds */
    EN_ACORN  = 1,  /* Spinning cracked acorn asteroid */
} enemy_kind_t;

typedef enum {
    PUP_SPREAD = 0, /* Triple-seed fan blast */
    PUP_SHIELD = 1, /* Bouncy Hamster-ball bubble shield */
    PUP_TURBO  = 2, /* 2x rapid fire */
} pup_kind_t;

typedef struct {
    bool     active;
    bool     alive;
    uint8_t  hero;      /* HERO_HAMSTER or HERO_BIRD */
    float    x, y;      /* relative to arena center (-ARENA_R..+ARENA_R) */
    float    vx, vy;
    float    ang;       /* facing angle in radians */
    float    thrust;    /* 0..1 thruster flame */
    float    inv_t;     /* invulnerability blink timer */
    float    fire_cd;
    float    dash_cd;
    float    dash_t;
    float    spread_t;
    float    turbo_t;
    bool     shield;
    uint8_t  lives;
    uint32_t score;
    float    revive_p;  /* 0..1.5s partner revive progress when down */
    /* Remote BLE smooth interpolation targets */
    float    rx, ry, rang;
} pilot_t;

typedef struct {
    bool     alive;
    uint8_t  kind;      /* EN_PIGEON or EN_ACORN */
    uint8_t  size;      /* 2=Jumbo, 1=Medium, 0=Tiny */
    uint8_t  tint;      /* color variation 0..3 */
    float    x, y, vx, vy;
    float    ang, spin;
    float    r;         /* collision radius */
} enemy_t;

typedef struct {
    bool     alive;
    bool     from_owl;  /* true = Golden Owl egg-shot! */
    uint8_t  owner;     /* 0 = P1, 1 = P2 */
    float    x, y, vx, vy;
    float    life;
} bullet_t;

typedef struct {
    bool     active;
    float    x, y, vx, vy;
    float    fire_t;
    int      hp;
    float    hit_t;
} owl_ufo_t;

typedef struct {
    bool     alive;
    uint8_t  kind;      /* pup_kind_t */
    float    x, y, life;
} pup_t;

typedef struct {
    float    x, y, vx, vy;
    float    life;
    uint8_t  col, sz;
} part_t;

typedef struct {
    int8_t   x, y;
    uint8_t  spd, col;
} star_t;

typedef struct {
    uint32_t magic;
    uint32_t best_score;
    uint16_t best_wave;
    uint8_t  hero;       /* 0=HAMSTER, 1=BIRD */
    uint8_t  sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
    uint8_t  gyro_on;    /* 1=GYRO default */
    uint8_t  pad[11];
} hsky_save_t;

typedef struct {
    state_t  st;
    hmode_t  mode;
    float    t, dt;
    uint32_t rng;

    pilot_t   p[2];      /* p[0] = local player, p[1] = AI buddy or BLE partner */
    enemy_t   en[MAX_ENEMIES];
    bullet_t  bul[MAX_BULLETS];
    owl_ufo_t owl;
    pup_t     pup[MAX_PUPS];
    part_t    parts[MAX_PARTS];
    star_t    stars[MAX_STARS];

    uint8_t  wave;
    float    wave_clear_t;
    float    owl_spawn_t;
    float    shake_t;
    char     banner[22];
    float    banner_t;
    bool     new_best;

    /* BLE Multiplayer */
    bool            mp_active;
    bool            mp_is_host;
    bool            mp_peer_ready;
    plat_mp_state_t mp_state;
    int             mp_rssi;
    float           mp_tx_acc;
    float           mp_rx_age;

    /* Controls (360-deg auto-zeroed gyro + direct touch steer/autofire + BOOT fire/dash) */
    bool     t_down;
    float    t_x, t_y;
    float    gx0, gy0;
    bool     gyro_need_zero;
    bool     boot_down;
    float    last_boot_t;

    uint32_t pal_gen;
    hsky_save_t save;
} hsky_t;

extern hsky_t H;

void hsky_start_run(hmode_t mode, uint32_t seed);
void hsky_spawn_wave(int wave);
void hsky_fire_pilot(int pidx, bool from_net);
void hsky_dash_pilot(int pidx, bool from_net);
void hsky_spawn_feathers(float x, float y, uint8_t col, int count, float spd);
void hsky_set_banner(const char *txt, float secs);
void hsky_save_persist(void);
void hsky_apply_peer_kill(uint8_t eidx, uint32_t peer_score);

void mp_start_auto(void);
void mp_stop(void);
void mp_tick(float dt);
void mp_send_start(uint32_t seed);
void mp_send_shot(float x, float y, float ang, bool dash);
void mp_send_kill(uint8_t eidx);
void mp_send_revive(void);

void draw_init(void);
void draw_prepare(void);
