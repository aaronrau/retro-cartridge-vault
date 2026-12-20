#pragma once
// PAW POUNCE — Internal state, palette indices, mouse prey AI & articulated tail definitions.
#include "game.h"
#include "plat.h"

#define TAIL_SEGS   10
#define TAIL_LINK   4.6f
#define MAX_SPARKS  28
#define MAX_PAWS    6
#define MAX_DUST    14
#define NUM_HOLES   6

typedef enum {
    UI_PLAY = 0,
    UI_SETTINGS,
} ui_mode_t;

typedef enum {
    MS_PEEK = 0,    /* nose & whiskers peeking from rim hidey-hole */
    MS_SCURRY,      /* curving organic scamper across floor */
    MS_SNIFF,       /* sudden freeze + twitching nose/whiskers/tail tip */
    MS_DART,        /* high-speed burst dash across arena */
    MS_CAUGHT_FLEE, /* hit! startled squeak & rapid zip back under rim */
    MS_HIDDEN,      /* gone away for a few seconds before coming back */
} mouse_state_t;

typedef enum {
    SPD_SLOW = 0,
    SPD_NORMAL,
    SPD_ZIPPY,
    SPD_COUNT,
} speed_mode_t;

typedef enum {
    HIDE_FAST = 0,   /* 1.8 - 2.8 s */
    HIDE_NORMAL,     /* 2.8 - 4.8 s */
    HIDE_PATIENT,    /* 4.5 - 6.8 s */
    HIDE_COUNT,
} hide_mode_t;

typedef enum {
    FUR_GREY = 0,    /* classic slate-grey field mouse */
    FUR_CREAM,       /* snowy cream-white mouse */
    FUR_CATVIS,      /* high-contrast feline-vision yellow + cyan */
    FUR_CYCLE,       /* changes color each time it returns */
    FUR_COUNT,
} fur_mode_t;

typedef enum {
    FLOOR_WOOD = 0,
    FLOOR_MIDNIGHT,
    FLOOR_MEADOW,
    FLOOR_COUNT,
} floor_mode_t;

/* Palette slots (dynamic per floor + fur theme) */
enum {
    P_BLACK = 0,

    /* Floor tones (1..9) */
    P_FLR_HI = 1,
    P_FLR_MID,
    P_FLR_LO,
    P_FLR_SEAM,
    P_FLR_RIM,
    P_FLR_HOLE,
    P_FLR_ACCENT,
    P_SHADOW,       /* darkened floor color for soft drop shadow */
    P_SHADOW_SOFT,  /* subtler shadow for paws / tail */

    /* Mouse fur & anatomy (12..23) */
    P_INK = 12,
    P_FUR_DK,
    P_FUR_MID,
    P_FUR_HI,
    P_PINK_DK,
    P_PINK_HI,
    P_TAIL_DK,
    P_TAIL_HI,
    P_WHISKER,
    P_EYE_GLINT,
    P_PAW_FOOT,

    /* Blended paw-print & ripple tones on floor (24..30) */
    P_PAW_HIT = 24,
    P_PAW_MISS,
    P_PAW_FADE,
    P_DUST,

    /* Juicy hit celebration & UI (32..47) */
    P_WHITE = 32,
    P_GOLD,
    P_GOLD_DK,
    P_CYAN,
    P_CORAL,
    P_MINT,
    P_PANEL_BG,
    P_PANEL_EDGE,
    P_PANEL_BTN,
    P_PANEL_HI,
    P_CREAM,
    P_MUTED,
    P_BTN_PLAY,
    P_BTN_PLAY_DK,
    P_BTN_LIB,
    P_BTN_LIB_DK,
};

typedef struct {
    float x, y;
} pt2_t;

typedef struct {
    float   x, y, vx, vy;
    float   life, max_life;
    uint8_t col;
    uint8_t size;
    bool    active;
} spark_t;

typedef struct {
    float   x, y;
    float   ang;
    float   life, max_life;
    bool    is_hit;
    bool    active;
} paw_stamp_t;

typedef struct {
    float   x, y, vx, vy;
    float   life, max_life;
    float   rad;
    bool    active;
} dust_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t total_catches;
    uint32_t best_session;
    uint8_t  speed_mode;
    uint8_t  hide_mode;
    uint8_t  fur_mode;
    uint8_t  floor_mode;
    uint8_t  sound_mode;   /* 0=mute, 1=quiet, 2=on */
    uint8_t  show_score;   /* 0=off, 1=subtle */
    uint8_t  bright_level; /* 1..5 (0 = legacy default 5) */
    uint8_t  pad[5];
} pp_save_t;

#define PP_SAVE_MAGIC 0x50415731u /* "PAW1" */
#define PP_SAVE_VER   1

typedef struct {
    ui_mode_t     ui;
    mouse_state_t mstate;

    /* Mouse kinematics (logical 232x232 coords) */
    float   mx, my;
    float   ang;         /* heading radians */
    float   speed;       /* current px/s */
    float   target_x, target_y;
    float   state_t;     /* time in current state */
    float   state_dur;   /* planned duration for peek/sniff/dart/hidden */
    float   gait_phase;  /* paw scurry cycle */
    float   tail_phase;  /* tail whip / twitch phase */
    float   whisker_ph;  /* nose/whisker quiver phase */
    float   wiggle_ph;   /* organic wandering turn wobble */
    float   hop_z;       /* vertical hop height for startle jump (px) */
    float   hop_vz;
    float   spook_cd;
    float   scurry_sfx_t;
    float   exclamation_t;
    float   hit_ring_t;
    float   hit_ring_x, hit_ring_y;
    float   plus1_t;
    float   plus1_x, plus1_y;
    float   toast_t;
    char    toast[24];

    int     entry_hole;
    int     escape_hole;
    int     cycle_fur_idx;

    /* 10-segment articulated physics tail */
    pt2_t   tail[TAIL_SEGS];

    /* Visual bursts & paw stamps */
    spark_t     sparks[MAX_SPARKS];
    paw_stamp_t paws[MAX_PAWS];
    dust_t      dust[MAX_DUST];

    /* Counters & persisted settings */
    uint32_t session_catches;
    uint32_t total_catches;
    uint32_t best_session;
    uint8_t  speed_mode;
    uint8_t  hide_mode;
    uint8_t  fur_mode;
    uint8_t  floor_mode;
    uint8_t  sound_mode;
    uint8_t  show_score;
    uint8_t  bright_level; /* 1=NIGHT(30), 2=DIM(72), 3=MED(130), 4=HIGH(192), 5=MAX(248) */
    bool     save_dirty;
    float    save_cd;

    float    time;
    uint32_t pal_gen;
    bool     pal_dirty;

    /* Touch tracking */
    bool     touch_down;
    float    touch_x, touch_y;
    float    last_miss_t;
} pp_state_t;

extern pp_state_t G;
extern const float PP_HOLE_ANG[NUM_HOLES];

void pp_rebuild_palette(void);
void pp_save_now(void);
void draw_init(void);
