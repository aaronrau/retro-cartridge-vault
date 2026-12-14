// Night Heist internal shared state, isometric constants, level entities, and persistence.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "gfx.h"
#include "plat.h"

#define MAP_MAX      16
#define NUM_LEVELS   7
#define MAX_PROPS    44
#define MAX_GUARDS   6
#define MAX_CAMS     6
#define MAX_LASERS   8
#define MAX_FX       24

/* 2:1 retro diamond isometric projection constants */
#define ISO_HW       10   /* half tile width in pixels (full diamond = 20x10) */
#define ISO_HH        5   /* half tile height in pixels */

typedef enum {
    MODE_TITLE = 0,
    MODE_SELECT,      /* Choose heist building / career progression */
    MODE_BRIEF,       /* Mission contract card (Target item, payout, security intel) */
    MODE_PLAY,        /* Active isometric stealth burglary */
    MODE_MAP,         /* Architectural blueprint floorplan overlay */
    MODE_PAUSE,       /* Pause / Menu / Bluetooth / Sound / Library */
    MODE_SHOP,        /* Hideout Thief Gear upgrade shop */
    MODE_COMPLETE,    /* Heist escaped! Cash payout, stars, next building unlocked */
    MODE_BUSTED,      /* Caught by guard/alarm! Retry or Hideout */
    MODE_MP_MENU,     /* Bluetooth Co-Op Heist setup */
} game_mode_t;

typedef enum {
    T_VOID = 0,       /* Moonlit exterior yard */
    T_PORCH,          /* Stone front porch / landing */
    T_WOOD,           /* Warm hardwood floor */
    T_TILE,           /* Kitchen tile / marble / vault steel */
    T_RUG,            /* Plush hallway / manor rug */
    T_WALL,           /* Solid 3D isometric wall */
    T_EXIT,           /* Escape door (glows emerald once target stolen) */
    T_DOOR_Y,         /* Locked Brass Key door */
    T_DOOR_B,         /* Locked Blue Keycard door */
    T_PLATE,          /* Pressure-plate alarm floor tile */
    T_SHADOW,         /* Dark hiding corner (halves guard vision range!) */
} tile_t;

typedef enum {
    THEME_HOME = 0,   /* Cozy warm suburban bungalow / family house */
    THEME_MANOR,      /* Grand marble estate / museum */
    THEME_MODERN,     /* Sleek slate & blue-carpet modern loft / penthouse */
    THEME_VAULT,      /* High-security brushed steel citadel vault */
} theme_t;

typedef enum {
    PR_NONE = 0,
    PR_DRESSER,       /* Bedroom/hallway chest of drawers (searchable) */
    PR_DESK,          /* Counter / study desk (searchable) */
    PR_BOOKSHELF,     /* Tall bookcase (searchable + blocks sight!) */
    PR_BED,           /* Cozy bed (obstacle + visual room anchor) */
    PR_SAFE,          /* Heavy steel dial safe (longer crack, high loot / target!) */
    PR_PEDESTAL,      /* Velvet glass display case (shows Mission Target!) */
    PR_SWITCH,        /* Security breaker box (disables linked lasers/cameras/plates!) */
    PR_PLANT,         /* Tall potted plant / marble pillar (blocks sight!) */
} prop_kind_t;

typedef enum {
    LK_NONE = 0,
    LK_EMPTY,         /* Searched decoy: empty */
    LK_CASH,          /* Bonus treasure valuable */
    LK_KEY_Y,         /* Brass Key (unlocks T_DOOR_Y) */
    LK_KEY_B,         /* Blue Keycard (unlocks T_DOOR_B) */
    LK_TARGET,        /* Primary Mission Target item! */
} loot_kind_t;

typedef enum {
    GK_OWNER = 0,     /* Sleepy pajama homeowner (slow, narrow cone) */
    GK_GUARD,         /* Security guard with cap & flashlight */
    GK_ELITE,         /* Fast armored vault sentry with wide beam */
} guard_kind_t;

typedef struct {
    uint8_t gx, gy;
    uint8_t kind;     /* prop_kind_t */
    uint8_t loot;     /* loot_kind_t */
    uint16_t value;   /* cash value if LK_CASH or LK_TARGET */
    uint8_t group;    /* switch group ID (1..3) if PR_SWITCH */
    uint8_t searched; /* 1 once looted / flipped */
    const char *label;/* short item name ("GOLD RING", "BRASS KEY", etc.) */
} prop_t;

typedef struct {
    float   x, y;
    float   dir;      /* facing angle in grid space (radians) */
    float   spd;
    float   range;    /* sight range in grid tiles */
    float   half_ang; /* vision cone half-angle (radians) */
    uint8_t kind;     /* guard_kind_t */
    uint8_t nwp;      /* waypoint count (2..4) */
    uint8_t wp_i;     /* current target waypoint */
    float   wx[4], wy[4];
    float   wait_t;   /* brief pause & look-around at waypoint */
    float   stun_t;   /* EMP stun duration */
    float   alert_t;  /* active chase / investigate timer */
    float   inv_x, inv_y;
    float   step_ph;
} guard_t;

typedef struct {
    float   x, y;     /* tile center */
    float   base_a;
    float   sweep_a;
    float   spd;
    float   range;
    float   cur_a;
    uint8_t group;    /* disabled when switch group flipped */
    uint8_t disabled;
    float   emp_t;
} cam_t;

typedef struct {
    float   x0, y0;
    float   x1, y1;
    float   period;   /* 0 = continuous; >0 = on/off pulse cycle seconds */
    float   phase;
    uint8_t group;    /* disabled when switch group flipped */
    uint8_t disabled;
    uint8_t active;   /* live beam state this tick */
    float   emp_t;
} laser_t;

typedef struct {
    uint8_t active;
    uint8_t kind;     /* 0=sparkle, 1=emp_ring, 2=alert_pop, 3=float_text */
    float   x, y;
    float   t, dur;
    uint8_t col;
    char    text[20];
} fx_t;

typedef struct {
    const char *name;        /* Building name ("OAK ST. COTTAGE") */
    const char *target_name; /* Mission Target ("GOLD WATCH") */
    const char *intel;       /* Security hint ("1 RESIDENT + LOCK") */
    uint16_t    target_val;  /* Target payout */
    uint8_t     theme;       /* theme_t */
    uint8_t     w, h;
} level_meta_t;

typedef struct {
    uint32_t magic;
    uint32_t cash;
    uint8_t  unlocked;            /* highest unlocked level index (0..NUM_LEVELS-1) */
    uint8_t  stars[NUM_LEVELS];   /* 0..3 stars earned per level */
    uint8_t  up_boots;            /* 0..3 Soft Boots (speed) */
    uint8_t  up_picks;            /* 0..3 Pro Lockpicks (search speed) */
    uint8_t  up_emp;              /* 0..3 EMP Jammer (range & stun duration; Lv1 unlocks!) */
    uint8_t  up_cloak;            /* 0..3 Stealth Cloak (slower detection) */
    uint8_t  sound;               /* 0..2 */
    uint8_t  pad[3];
} save_data_t;

typedef struct {
    bool            linked;
    bool            is_host;
    bool            peer_valid;
    plat_mp_state_t state;
    int8_t          rssi;
    float           px, py, pdir;
    uint8_t         pstate;   /* 0=idle, 1=walk, 2=search, 3=hidden */
    uint8_t         ploot;
    uint8_t         plevel;
    float           tx_t, rx_age;
} mp_t;

typedef struct {
    game_mode_t mode, prev_mode;
    float   t, mode_t;

    /* Persistent career profile */
    save_data_t save;
    int     sel_level;        /* currently selected heist (0..NUM_LEVELS-1) */
    int     shop_sel;
    int     pause_sel;

    /* Current heist level map & entities */
    int     level;
    int     mw, mh;
    theme_t theme;
    uint8_t tiles[MAP_MAX][MAP_MAX];
    uint8_t seen[MAP_MAX][MAP_MAX];  /* explored fog for blueprint minimap */
    float   exit_x, exit_y;
    uint8_t switch_off[4];           /* group 1..3 disabled flags */

    prop_t  props[MAX_PROPS];
    int     nprops;
    guard_t guards[MAX_GUARDS];
    int     nguards;
    cam_t   cams[MAX_CAMS];
    int     ncams;
    laser_t lasers[MAX_LASERS];
    int     nlasers;
    fx_t    fx[MAX_FX];

    /* Burglar player state */
    float   px, py;
    float   vx, vy;
    float   pdir;             /* facing angle in grid space */
    float   step_ph;
    bool    hidden;           /* inside T_SHADOW alcove */
    bool    has_key_y;
    bool    has_key_b;
    bool    has_target;
    int     loot_count;       /* bonus items stolen this heist */
    int     loot_total;       /* total bonus items in building */
    int     run_cash;         /* cash accumulated in loot sack this heist */
    int     alerts_triggered; /* 0 = Ghost bonus star! */
    float   alert_meter;      /* 0.0 .. 1.0 (1.0 -> full alarm chase!) */
    float   alarm_t;          /* active alarm countdown */
    float   busted_t;         /* brief freeze before MODE_BUSTED */
    float   emp_cd;           /* EMP recharge timer */
    float   emp_ring_t;       /* active EMP shockwave animation */
    float   heist_time;

    /* Active search / lockpick interaction */
    int     pick_prop;        /* prop index being searched, or -1 */
    float   pick_prog;        /* 0.0 .. 1.0 */
    float   pick_tick_t;
    int     near_prop;        /* closest actionable prop within reach, or -1 */

    /* Camera (smoothly tracks player in iso pixel space) */
    float   cam_x, cam_y;
    float   shake;

    /* Toast banner */
    char    toast[26];
    uint8_t toast_col;
    float   toast_t;

    /* Last heist completion breakdown */
    int     last_stars;
    int     last_payout;
    bool    last_new_unlock;

    /* Input state */
    bool    touch_down;
    float   tx0, ty0, tx, ty;
    float   touch_t;
    bool    touch_moved;
    bool    boot_down;
    float   boot_t;
    bool    boot_held_fired;

    /* Multiplayer */
    mp_t    mp;
} game_t;

extern game_t G;
extern const level_meta_t LEVEL_META[NUM_LEVELS];

/* Cross-module functions */
void  levels_load(int lvl);
bool  level_tile_solid(int gx, int gy);
bool  level_tile_opaque(int gx, int gy);
bool  level_los(float x0, float y0, float x1, float y1);
void  level_grid_to_iso(float gx, float gy, float *sx, float *sy);

void  play_start_level(int lvl);
void  play_tick(float dt);
void  play_action(void);
void  play_spawn_fx(uint8_t kind, float x, float y, uint8_t col, const char *txt, float dur);
void  game_toast(const char *msg, uint8_t col, float dur);
void  game_save_profile(void);

void  mp_tick(float dt);
void  mp_send_interact(int prop_idx);
void  mp_set_mode(int cmd);
const char *mp_state_str(void);

void  draw_prepare(void);
void  draw_band(const band_t *B);
