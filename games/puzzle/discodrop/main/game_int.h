// Internal shared game state for DISCO DROP (game.c + draw.c).
#pragma once
#include "game.h"
#include "plat.h"

#define COLS        16
#define RINGS       8
#define SPAWN_RING  6
#define BALL_R      22
#define WELL_R0     24
#define RING_THICK  9
#define WELL_R1     (WELL_R0 + RINGS * RING_THICK) /* 96 */

#define MAX_PARTS   48
#define MAX_POPUPS  6

typedef enum {
    ST_TITLE = 0,
    ST_PLAY,
    ST_PAUSE,
    ST_GAMEOVER,
} state_t;

typedef enum {
    MODE_CLASSIC = 0,
    MODE_FEVER,
} gmode_t;

/* 7 classic tetrominoes: 1..7 (0 = empty) */
typedef enum {
    PC_I = 1, /* Neon Cyan */
    PC_O = 2, /* Disco Gold */
    PC_T = 3, /* Hot Magenta */
    PC_S = 4, /* Neon Lime */
    PC_Z = 5, /* Coral Red */
    PC_J = 6, /* Electric Blue */
    PC_L = 7, /* Funky Orange */
} piece_id_t;

typedef struct {
    int8_t dc, dr;
} cell_off_t;

typedef struct {
    float   x, y, vx, vy;
    float   life, max_life;
    uint8_t col;
    uint8_t sz;
} part_t;

typedef struct {
    char    text[18];
    float   x, y;
    float   life;
    uint8_t col;
} popup_t;

typedef struct {
    uint32_t magic;
    uint32_t best_classic;
    uint32_t best_fever;
    uint16_t best_rings;
    uint8_t  vol_mode;  /* 0=MUTE, 1=MED, 2=LOUD */
    uint8_t  track;     /* 0..2 */
    uint8_t  gyro_on;   /* 0=TOUCH, 1=GYRO (default!) */
    uint8_t  flags;     /* bit 0 = migrated to gyro default */
    uint8_t  pad[10];
} disco_save_t;

typedef struct {
    state_t st;
    gmode_t mode;
    float   t, dt;

    /* Board: grid[ring][col] holds 0 (empty) or 1..7 (piece color ID) */
    uint8_t grid[RINGS + 3][COLS];

    /* Active falling piece */
    uint8_t cur_type;   /* 1..7 */
    uint8_t cur_rot;    /* 0..3 */
    int8_t  cur_col;    /* 0..15 */
    int8_t  cur_ring;   /* 0..9 */
    int8_t  ghost_ring; /* landing ring for active piece */
    float   fall_acc;   /* gravity accumulator */
    float   lock_t;     /* forgiving lock-delay timer */
    bool    touching_floor;
    int     lock_resets;

    /* 7-bag randomizer + next preview */
    uint8_t bag[7];
    uint8_t bag_idx;
    uint8_t next_type;

    /* Ring clear animation */
    uint8_t clear_mask;     /* bit k = ring k clearing */
    int     clear_count;
    float   clear_t;        /* counts down 0.30 -> 0 */

    /* Score, progression & Disco Fever! */
    uint32_t score;
    uint16_t rings_cleared;
    uint8_t  level;
    uint8_t  combo;
    float    fever_meter;   /* 0..100 */
    float    fever_t;       /* >0 while Disco Fever active */
    bool     new_best;

    /* Audio-synced disco beat clock */
    float    bpm;
    float    beat_accum;    /* increments at bpm/60 Hz */
    float    beat_pulse;    /* 1.0 on kick drum -> decays rapidly */
    float    ball_angle;    /* 0..256 continuous spin */
    float    beam_angle;    /* spotlight beam sweep */
    float    shake_t;
    float    flash_t;
    uint8_t  flash_col;
    float    danger_pulse;

    /* Controls (turntable touch drag, tap rotate, center drop, BOOT, optional gyro) */
    bool     t_down;
    float    t_start_x, t_start_y;
    float    t_start_r, t_start_ang;
    float    t_prev_ang;
    float    t_ang_accum;
    float    t_start_time;
    bool     t_dragged;
    bool     boot_down;
    float    boot_down_t;
    bool     soft_drop;
    float    gyro_accum;
    float    gx0;
    bool     gyro_need_zero;
    int      pause_sel;

    /* Visual juice */
    part_t   parts[MAX_PARTS];
    popup_t  pops[MAX_POPUPS];
    uint32_t pal_gen;

    /* Persistent NVS save */
    disco_save_t save;
} disco_t;

extern disco_t D;

/* Shared piece geometry table (4 rotations x 4 cells for pieces 1..7) */
void piece_cells(uint8_t type, uint8_t rot, cell_off_t out[4]);
int  wrap_col(int c);
void draw_init_luts(void);
void draw_prepare(void);
