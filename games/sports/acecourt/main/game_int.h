// Internal shared state for ACE COURT (game.c + mp.c + draw.c).
#pragma once
#include "game.h"
#include "plat.h"

/* Normalized 3D Court Coordinates:
 *   x in [-1.0 .. +1.0]  (singles sidelines at +/-0.82, doubles alleys at +/-1.0)
 *   y in [-1.0 .. +1.0]  (-1.0 = far baseline P2, 0.0 = net, +1.0 = near baseline P1)
 *   z >= 0.0             (height above court; net height = 0.145) */
#define SINGLES_X    0.82f
#define COURT_HALF_X 1.00f
#define COURT_HALF_Y 1.00f
#define SERVICE_Y    0.48f
#define NET_H        0.145f

/* Wide Equator Retro Broadcast 3D Camera (Native 464x464, 402px wide net at y=204..236, strike zone y=270..305!) */
#define AC_Y_CAM        2.15f
#define AC_Y_HORIZ      40.5f
#define AC_SY_NEAR      406.0f
#define AC_KG           (AC_SY_NEAR - AC_Y_HORIZ)          /* 365.5f */
#define AC_KZ           415.0f                             /* matches 32px net height 1:1 */
#define AC_HALF_W_NEAR  324.0f                             /* ultra-wide commanding court & 402px net! */
#define AC_D_NEAR       (AC_Y_CAM - 1.0f)                  /* 1.15f */
#define AC_PERSP_FAR    (AC_D_NEAR / (AC_Y_CAM + 1.0f))    /* 0.365079f */
#define AC_SY_FAR       (AC_Y_HORIZ + AC_KG * AC_PERSP_FAR) /* 173.9 */
#define AC_SY_NET       (AC_Y_HORIZ + AC_KG * (AC_D_NEAR / AC_Y_CAM)) /* 236.0 */

#define MAX_TRAIL    18
#define MAX_PARTS    64
#define MAX_PUFFS    10

/* Semantic gameplay effect & callout color IDs (mapped to RGB565 in draw.c) */
typedef enum {
    AC_COL_WHITE = 0,
    AC_COL_GOLD,
    AC_COL_ORANGE,
    AC_COL_CYAN,
    AC_COL_GREEN,
    AC_COL_RED,
    AC_COL_CLAY,
    AC_COL_BALL,
} ac_col_id_t;

typedef enum {
    ST_TITLE = 0,
    ST_LOBBY,
    ST_PLAY,
    ST_PAUSE,
    ST_GAMEOVER,
} state_t;

typedef enum {
    MODE_QUICK_1P = 0, /* 1P Quick Match (first to 2 games) */
    MODE_CUP_1P,       /* 1P Grand Slam 3-Stage Cup (Grass -> Clay -> Tokyo Night!) */
    MODE_TABLETOP_2P,  /* 2P Same-Watch Face-to-Face Tabletop */
    MODE_BLE_2P,       /* 2P Wireless Watch-to-Watch BLE Match */
} amode_t;

typedef enum {
    COURT_GRASS = 0,   /* London Emerald Grass */
    COURT_CLAY,        /* Paris Terracotta Clay */
    COURT_NIGHT,       /* Tokyo Neon Hardcourt Night */
    COURT_COUNT
} court_t;

typedef enum {
    CHAR_KENJI = 0,    /* Balanced All-Rounder (White/Crimson) */
    CHAR_MAYA,         /* Speedy Precision (Gold/Cyan) */
    CHAR_BRUNO,        /* Heavy Power Smash (Blue/Orange) */
    CHAR_SORA,         /* Spin & Lob Tactician (Emerald/Violet) */
    CHAR_COUNT
} pro_char_t;

typedef enum {
    SHOT_NORMAL = 0,
    SHOT_TOPSPIN,      /* Blazing fast diving shot */
    SHOT_SLICE,        /* Low floating curve shot */
    SHOT_LOB,          /* High arc over net rusher */
    SHOT_SMASH,        /* Leaping golden overhead slam! */
} shot_kind_t;

typedef enum {
    PH_SERVE_WAIT = 0, /* Server holding ball at baseline */
    PH_SERVE_TOSS,     /* Ball tossed up for serve strike */
    PH_RALLY,          /* Live ball in play! */
    PH_POINT_OVER,     /* Brief umpire callout & crowd cheer before next point */
} phase_t;

typedef struct {
    float   x, y;      /* court coords */
    float   vx, vy;
    float   tx, ty;    /* smooth target (touch / BLE / AI) */
    uint8_t ch;        /* pro_char_t 0..3 */
    float   anim;      /* running stride phase */
    float   swing_t;   /* >0 while swinging racket */
    int8_t  swing_side;/* -1=backhand/left, +1=forehand/right */
    float   vis_side;  /* smoothly damped -1..+1 for racket-centered torso alignment */
    uint8_t swing_kind;/* shot_kind_t */
    float   charge;    /* 0..1 power smash gauge */
    float   lunge_t;   /* dive/reach pose timer */
    uint8_t pts;       /* tennis game points: 0,1,2,3 (0,15,30,40), 4+=deuce/ad */
    uint8_t games;     /* games won in current match */
    bool    swung_cmd; /* manual swing requested this frame */
    uint8_t req_shot;  /* requested manual shot kind */
    float   req_aim;   /* -1..+1 horizontal aim bias */
} player_t;

typedef struct {
    float   x, y, z;
    float   vx, vy, vz;
    float   spin_x;    /* lateral slice curve */
    float   spin_z;    /* topspin downward dive / backspin lift */
    uint8_t shot_kind; /* shot_kind_t */
    uint8_t last_hit;  /* 0=P1, 1=P2 */
    uint8_t bounces;   /* bounces on current side */
    bool    active;
    bool    in_air_net_ok;
    /* Predicted landing spot on court (for crisp shadow/ring telegraph!) */
    float   land_x, land_y;
    bool    land_valid;
} ball_t;

typedef struct {
    float   x, y, z;
    uint8_t col;
    float   life;
    float   max_life;
} trail_t;

typedef struct {
    float   x, y;      /* court coords */
    float   life;
    uint8_t col;
} puff_t;

typedef struct {
    float   x, y;      /* screen-space pixels (464x464) */
    float   vx, vy;
    float   life;
    uint8_t col;
    uint8_t sz;
} part_t;

typedef struct {
    uint32_t magic;
    uint16_t wins_1p;
    uint16_t cups_won;
    uint16_t ble_wins;
    uint16_t best_rally;
    uint8_t  ch;         /* selected player pro 0..3 */
    uint8_t  court;      /* 0..2 */
    uint8_t  diff;       /* 0=ROOKIE, 1=PRO, 2=LEGEND */
    uint8_t  sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
    uint8_t  gyro_on;    /* 1=TOUCH+GYRO hybrid */
    uint8_t  pad[7];
} ac_save_t;

typedef struct {
    state_t  st;
    amode_t  mode;
    uint8_t  court;
    uint8_t  diff;
    uint8_t  cup_round; /* 0=QF Grass, 1=SF Clay, 2=Final Night */
    uint8_t  win_games; /* games required to win match (2) */
    float    t, dt;
    uint32_t rng;

    phase_t  ph;
    float    ph_t;
    uint8_t  server;       /* 0=P1, 1=P2 */
    uint8_t  serve_side;   /* 0=right(deuce), 1=left(ad) */
    uint8_t  faults;       /* 0 or 1 */
    uint8_t  rally;
    uint8_t  max_rally;
    int8_t   winner;       /* -1=none, 0=P1, 1=P2 */

    player_t p[2];         /* p[0]=near/bottom (local), p[1]=far/top (AI / P2) */
    ball_t   ball;
    trail_t  trail[MAX_TRAIL];
    int      trail_head;
    puff_t   puffs[MAX_PUFFS];
    part_t   parts[MAX_PARTS];

    /* Juice & Umpire Callouts */
    float    shake_t;
    float    net_rip_t;
    float    crowd_cheer_t;
    char     callout[22];
    char     sub_call[24];
    float    callout_t;
    uint8_t  callout_col;
    bool     new_best;

    /* BLE Multiplayer */
    bool            mp_active;
    bool            mp_is_host;
    bool            mp_peer_ready;
    bool            mp_rematch_me;
    bool            mp_rematch_peer;
    plat_mp_state_t mp_state;
    int             mp_rssi;
    float           mp_tx_acc;
    float           mp_rx_age;

    /* Touch & Gyro Controls */
    bool     t_down;
    float    t_x0, t_y0;
    float    t_x, t_y;
    float    t_down_t;
    bool     t_swiped;
    float    gx0, gy0;
    bool     gyro_need_zero;
    bool     gyro_active;
    bool     boot_down;

    ac_save_t save;
} ac_t;

extern ac_t A;

/* Low-Angle Broadcast 3D Perspective Projection (shared between draw.c & input court mapping) */
void ac_project(float wx, float wy, float wz, float *sx, float *sy, float *scale);
void ac_unproject_court(float sx, float sy, float *wx, float *wy);

/* Core game API */
void ac_start_match(amode_t mode, uint8_t court, uint8_t diff, uint8_t p1_ch, uint8_t p2_ch);
void ac_set_callout(const char *main_txt, const char *sub_txt, uint8_t col, float secs);
void ac_spawn_parts(float sx, float sy, uint8_t col, int count, float spd);
void ac_spawn_puff(float wx, float wy, uint8_t col);
void ac_save_persist(void);
void ac_predict_landing(void);

/* BLE Multiplayer API (mp.c) */
void mp_start_auto(void);
void mp_start_role(bool host);
void mp_stop(void);
void mp_tick(float dt);
void mp_note_sfx(uint8_t sfx_code);
void mp_send_start(uint8_t court, uint8_t host_ch);
void mp_send_rematch(void);

/* Renderer API (draw.c) */
void draw_init(void);
void draw_prepare(void);
void draw_sync_court_palette(void);
