// Internal shared state for BOMB BLITZ (game.c + mp.c + draw.c).
#pragma once
#include "game.h"
#include "plat.h"

#define MAX_BOMBERS  4
#define MAX_BOMBS   20
#define MAX_MOBS    10
#define MAX_PARTS   72
#define WINS_TO_CUP  3

typedef enum {
    ST_TITLE = 0,
    ST_LOBBY,
    ST_READY,
    ST_PLAY,
    ST_ROUND_END,
    ST_PAUSE,
    ST_GAMEOVER,
} state_t;

typedef enum {
    MODE_VS_1P = 0,    /* 1P vs 3 Smart AI Rivals (Best of 5 / First to 3 Crowns) */
    MODE_STORY_1P,     /* 1P Classic Adventure Stages with Monsters & Warp Portal */
    MODE_BLE_VS,       /* 2P Wireless BLE Watch-to-Watch VS (4P Royale or 1v1 Duel) */
    MODE_BLE_COOP,     /* 2P Wireless BLE Watch-to-Watch Co-Op Adventure */
} bmode_t;

typedef enum {
    THEME_CLASSIC = 0, /* Classic Emerald Garden & Silver Fortress */
    THEME_LAVA,        /* Volcanic Basalt Keep & Molten Cracks */
    THEME_ICE,         /* Crystal Ice Citadel & Snow Blocks */
    THEME_NEON,        /* Retro Cyber Synth Grid & Holo Crates */
    THEME_COUNT
} theme_t;

typedef enum {
    T_EMPTY = 0,
    T_HARD,
    T_SOFT,
    T_PORTAL,
} tile_t;

typedef enum {
    PUP_NONE = 0,
    PUP_BOMB,   /* +1 max bombs */
    PUP_FIRE,   /* +1 blast radius */
    PUP_SPEED,  /* +18% move speed */
    PUP_KICK,   /* kick bombs down lanes */
    PUP_SHIELD, /* 1-hit blast armor */
    PUP_SKULL,  /* 5s party chaos curse (transferable!) */
    PUP_COUNT
} pup_t;

typedef enum {
    DIR_DOWN = 0,
    DIR_UP,
    DIR_LEFT,
    DIR_RIGHT,
} dir_t;

typedef enum {
    FL_NONE = 0,
    FL_CENTER,
    FL_H,
    FL_V,
    FL_TIP_N,
    FL_TIP_S,
    FL_TIP_W,
    FL_TIP_E,
} flame_shape_t;

typedef enum {
    MOB_BALLOM = 0, /* Classic bouncing orange balloon */
    MOB_SLIME,      /* Smart corridor-chasing teal slimebot */
    MOB_GHOST,      /* Phasing purple specter (crosses soft bricks!) */
} mob_kind_t;

typedef struct {
    bool     active;
    bool     alive;
    bool     is_ai;
    bool     is_remote;
    uint8_t  id;          /* 0=Snow, 1=Blaze, 2=Volt, 3=Mint */
    float    x, y;        /* tile coordinates: center of (gx,gy) is (gx+0.5, gy+0.5) */
    float    rx, ry;      /* remote BLE interpolation target */
    uint8_t  dir;         /* dir_t */
    float    anim;        /* walk phase */
    uint8_t  max_bombs;   /* 1..6 */
    uint8_t  fire;        /* 1..6 */
    uint8_t  speed;       /* 0..4 */
    bool     kick;
    bool     shield;
    float    inv_t;       /* invulnerability blink timer */
    float    curse_t;     /* skull curse timer */
    uint8_t  curse_kind;  /* 1=turbo rush, 2=auto bomb */
    uint8_t  wins;        /* crowns won in current VS cup */
    uint8_t  lives;       /* lives in Story / Co-Op */
    uint32_t score;
    float    ko_t;        /* KO tumble animation */
    /* AI state */
    float    ai_think_t;
    float    ai_bomb_cd;
    int8_t   ai_dx, ai_dy;
} bomber_t;

typedef struct {
    bool     active;
    uint8_t  owner;       /* bomber index 0..3 */
    uint8_t  fire;        /* blast radius */
    uint8_t  gx, gy;      /* grid cell */
    float    x, y;        /* smooth tile position (for kicked sliding bombs) */
    int8_t   kdx, kdy;    /* kick slide direction (-1, 0, +1) */
    float    fuse;        /* seconds until detonation */
    uint8_t  pass_mask;   /* bit i = bomber i may walk off this bomb */
} bomb_t;

typedef struct {
    float    timer;       /* >0 while active */
    uint8_t  shape;       /* flame_shape_t */
    uint8_t  owner;       /* bomber index 0..3 */
} flame_cell_t;

typedef struct {
    bool     alive;
    uint8_t  kind;        /* mob_kind_t */
    float    x, y;
    int8_t   dx, dy;
    float    anim;
    float    think_t;
} mob_t;

typedef struct {
    float    x, y;        /* screen-space pixels (0..232) */
    float    vx, vy;
    float    life;
    uint8_t  col;
    uint8_t  sz;
} part_t;

typedef struct {
    uint32_t magic;
    uint32_t best_score;
    uint16_t vs_wins;
    uint16_t ble_wins;
    uint8_t  best_stage;
    uint8_t  theme;       /* 0..3 */
    uint8_t  sound_mode;  /* 0=MUTE, 1=SFX, 2=FULL */
    uint8_t  gyro_on;     /* 1=GYRO+TOUCH default */
    uint8_t  duel_1v1;    /* 0=4P ROYALE, 1=1V1 DUEL in BLE VS */
    uint8_t  ble_coop;    /* 0=BLE VS, 1=BLE CO-OP in lobby */
    uint8_t  pad[6];
} bblz_save_t;

typedef struct {
    state_t  st;
    bmode_t  mode;
    uint8_t  theme;
    float    t, dt;
    uint32_t rng;

    /* Arena grid */
    uint8_t      tile[GH][GW];
    uint8_t      pup[GH][GW];
    uint8_t      hidden_pup[GH][GW];
    float        crumble[GH][GW];
    flame_cell_t flame[GH][GW];
    uint8_t      danger[GH][GW];  /* AI danger map: 0=safe, 1=warn, 2=imminent/flame */
    uint8_t      portal_gx, portal_gy;
    bool         portal_open;

    /* Entities */
    bomber_t     b[MAX_BOMBERS];
    uint8_t      local_idx;       /* 0 for 1P/Host, 1 for BLE Guest */
    bomb_t       bombs[MAX_BOMBS];
    mob_t        mobs[MAX_MOBS];
    part_t       parts[MAX_PARTS];

    /* Match & round flow */
    uint8_t  round_num;           /* 1..N (VS round or Story stage) */
    float    round_time;          /* counts down in VS, counts up/down in Story */
    float    state_t;             /* timer for ST_READY / ST_ROUND_END */
    int8_t   round_winner;        /* -1=draw/none, 0..3=bomber idx, 4=team stage clear */
    int8_t   match_winner;        /* -1=none, 0..3=champion */
    bool     new_best;

    /* Sudden Death spiral collapse */
    bool     hurry;
    float    sd_acc;
    int      sd_step;
    int      sd_x, sd_y, sd_dx, sd_dy;
    int      sd_minx, sd_maxx, sd_miny, sd_maxy;
    bool     sd_dropping;
    int      sd_drop_gx, sd_drop_gy;
    float    sd_drop_t;

    /* Juice & feedback */
    float    shake_t;
    float    flash_t;
    char     banner[24];
    char     sub_banner[24];
    float    banner_t;

    /* BLE Multiplayer */
    bool            mp_active;
    bool            mp_is_host;
    bool            mp_peer_ready;
    plat_mp_state_t mp_state;
    int             mp_rssi;
    float           mp_tx_acc;
    float           mp_rx_age;
    uint8_t         mp_bot_sync_idx;

    /* Touch & Gyro Controls */
    bool     t_down;
    bool     t_dragging;
    bool     t_bomb_btn;
    float    t_x0, t_y0;
    float    t_x, t_y;
    float    t_down_t;
    float    gx0, gy0;
    bool     gyro_need_zero;
    bool     boot_down;

    uint32_t    pal_gen;
    bblz_save_t save;
} bblz_t;

extern bblz_t G;

/* Core game API (shared between game.c, mp.c, draw.c) */
void bblz_start_match(bmode_t mode, uint32_t seed);
void bblz_start_round(uint32_t seed);
bool bblz_plant_bomb(int bidx, int gx, int gy, bool from_net);
bool bblz_kick_bomb(int bidx, int gx, int gy, int dx, int dy, bool from_net);
void bblz_kill_bomber(int bidx, int killer, bool from_net);
void bblz_apply_pickup(int bidx, int gx, int gy, uint8_t kind, bool from_net);
void bblz_spawn_parts(float sx, float sy, uint8_t col, int count, float spd);
void bblz_set_banner(const char *main_txt, const char *sub_txt, float secs);
void bblz_save_persist(void);
void bblz_apply_remote_round_end(int8_t winner, const uint8_t wins[MAX_BOMBERS]);
void bblz_apply_remote_mob_kill(uint8_t midx);

/* BLE Multiplayer API (mp.c) */
void mp_start_auto(void);
void mp_start_role(bool host);
void mp_stop(void);
void mp_tick(float dt);
void mp_send_start(uint32_t seed);
void mp_send_round(uint32_t seed);
void mp_send_bomb(uint8_t bidx, uint8_t gx, uint8_t gy, uint8_t fire);
void mp_send_kick(uint8_t gx, uint8_t gy, int8_t dx, int8_t dy);
void mp_send_pickup(uint8_t bidx, uint8_t gx, uint8_t gy, uint8_t kind);
void mp_send_kill(uint8_t victim, int8_t killer);
void mp_send_round_end(int8_t winner);
void mp_send_mob_kill(uint8_t midx);

/* Renderer API (draw.c) */
void draw_init(void);
void draw_prepare(void);
void draw_sync_theme_palette(void);
