// Internal shared state for RETRO PING PONG (game.c + mp.c + draw.c).
#pragma once
#include "game.h"
#include "plat.h"

/* Crisp vertical championship court strictly inside VIEW_R = 113 around (116, 116):
 * Corners (39, 36) -> dx=77, dy=80 -> r = 111.0 <= 113! */
#define COURT_X0    39
#define COURT_X1    193
#define COURT_Y0    36
#define COURT_Y1    196
#define COURT_W     (COURT_X1 - COURT_X0) /* 154 */
#define COURT_H     (COURT_Y1 - COURT_Y0) /* 160 */

#define PAD_W       34.0f   /* Paddle width (px) */
#define PAD_H       6.0f    /* Paddle thickness */
#define PAD_TOP_Y   (COURT_Y0 + 11.0f) /* 47 */
#define PAD_BOT_Y   (COURT_Y1 - 11.0f) /* 185 */
#define BALL_R      3.5f

#define TRAIL_N     10
#define MAX_PARTS   44

typedef enum {
    ST_TITLE = 0,
    ST_LOBBY,      /* 2P BLE auto-pair lobby */
    ST_PLAY,
    ST_PAUSE,
    ST_GAMEOVER,
} state_t;

typedef enum {
    MODE_1P = 0,     /* Solo Arcade vs Retro AI Rivals */
    MODE_2P_BLE,     /* Wireless 2P Watch-to-Watch BLE Duel! */
    MODE_2P_LOCAL,   /* Face-to-Face Same-Watch 2P Tabletop! */
} pmode_t;

typedef enum {
    DIFF_ROOKIE = 0,
    DIFF_PRO,
    DIFF_CHAMP,
} diff_t;

typedef enum {
    THEME_CRT = 0,   /* 1972 Pitch-Black Phosphor CRT */
    THEME_CLUB,      /* Classic Championship Green Table & Wood Rim */
    THEME_SYNTH,     /* Retro Neon Synthwave Arcade */
} theme_t;

typedef struct {
    float   x, y;
    uint8_t fire;
} trail_t;

typedef struct {
    float   x, y, vx, vy;
    float   life;
    uint8_t col, sz;
} part_t;

typedef struct {
    uint32_t magic;
    uint16_t wins_1p;
    uint16_t wins_2p;
    uint16_t best_rally;
    uint8_t  diff;       /* 0..2 */
    uint8_t  theme;      /* 0..2 */
    uint8_t  sound_mode; /* 0=MUTE, 1=SFX, 2=FULL */
    uint8_t  gyro_on;    /* 1=GYRO default */
    uint8_t  pad[10];
} pong_save_t;

typedef struct {
    state_t st;
    pmode_t mode;
    float   t, dt;

    /* Court physics (canonical coordinates: x in [0..COURT_W], y in [0..COURT_H]).
     * Local player P1 is ALWAYS drawn at bottom (y = COURT_H - 11),
     * opponent P2/CPU is ALWAYS drawn at top (y = 11).
     * In BLE Guest mode, received Host coordinates are mirrored cleanly! */
    float   p1_x, p1_vx;
    float   p2_x, p2_vx;
    float   p2_target_x; /* smooth BLE interpolation target for opponent paddle */

    float   bx, by;
    float   bvx, bvy;
    float   bspin;       /* lateral curve spin (-1..+1) */
    bool    ball_fire;   /* true during blazing Power Smash! */
    bool    serving;     /* waiting to serve */
    int     serve_who;   /* 0 = P1 serves, 1 = P2 serves */
    float   serve_t;     /* countdown before auto-serve */

    uint8_t score_p1;
    uint8_t score_p2;
    uint8_t win_pts;     /* 7 (or 11 in Champ) */
    uint8_t rally;
    uint8_t best_match_rally;
    uint8_t winner;      /* 0 = P1, 1 = P2 */

    /* Smash Charge (fills on consecutive paddle hits; ready at 3!) */
    uint8_t p1_charge;   /* 0..3 */
    uint8_t p2_charge;   /* 0..3 */
    float   p1_smash_win;/* active smash timing window when player presses BOOT / flicks up */
    float   p2_smash_win;
    float   p1_hit_fx;   /* paddle flash timer */
    float   p2_hit_fx;
    float   net_flash;
    float   shake_t;
    float   score_flash_t;
    char    banner[20];
    float   banner_t;

    /* BLE Multiplayer state */
    bool            mp_active;
    bool            mp_is_host;
    bool            mp_peer_ready;
    bool            mp_rematch_me;
    bool            mp_rematch_peer;
    plat_mp_state_t mp_state;
    int             mp_rssi;
    float           mp_tx_acc;
    float           mp_rx_age;

    /* Controls: touch drag + auto-zeroed gyro tilt + BOOT smash */
    bool    t_down;
    float   t_x, t_y, t_start_y;
    bool    t_top_half;  /* for 2P Tabletop mode */
    float   gx0;
    bool    gyro_need_zero;
    bool    boot_down;

    /* Visual FX */
    trail_t trail[TRAIL_N];
    int     trail_head;
    part_t  parts[MAX_PARTS];
    uint32_t pal_gen;

    pong_save_t save;
} pong_t;

extern pong_t P;

/* game.c helpers shared with mp.c & draw.c */
void pong_start_match(pmode_t mode);
void pong_apply_remote_state(float bx, float by, float bvx, float bvy, float spin,
                             float opp_x, uint8_t s1, uint8_t s2, uint8_t rally,
                             uint8_t flags, uint8_t sfx_code);
void pong_spawn_sparks(float cx, float cy, uint8_t col, int count, float spd);
void pong_set_banner(const char *txt, float secs);
void pong_save_persist(void);

/* mp.c wireless BLE sync */
void mp_start_auto(void);
void mp_stop(void);
void mp_tick(float dt);
void mp_send_match_start(uint8_t win_pts, uint8_t theme);
void mp_send_rematch(void);
void mp_note_sfx(uint8_t sfx_code);

/* draw.c */
void draw_init(void);
void draw_rebuild_palette(void);
void draw_prepare(void);
