// GigaWatt level definitions: 4 handcrafted AI-Infrastructure Worlds (Platformer x Donkey Kong) + VS Grid Clash.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TILE_SZ     10
#define LEVEL_H     14
#define LEVEL_MAX_W 144

enum {
    STAGE_YARD = 0,     /* 1-1: Silicon Yard (Fab & Chip Rush + First Girder Climb) */
    STAGE_VAULT,        /* 1-2: Sub-Grid Vault (40-Month Transformer Queue & Busbars) */
    STAGE_STARBASE,     /* 1-3: Starbase Tower (Gantry Girders, Ladders & Booster Cannons!) */
    STAGE_CLUSTER,      /* 1-4: Giga-Cluster (Grid Titan Hurling GPU Barrels + Master Breaker!) */
    STAGE_ARENA,        /* VS:  Grid Clash (2P Girder/Ladder/Barrel/Breaker Core Battle!) */
    STAGE_COUNT
};

enum {
    THEME_YARD = 0,
    THEME_VAULT,
    THEME_STARBASE,
    THEME_CLUSTER,
    THEME_ARENA,
};

enum {
    T_EMPTY = 0,
    T_FLOOR,        /* Heavy concrete/steel datacenter floor */
    T_GIRDER,       /* Classic Donkey Kong riveted steel I-beam (jump-through from below!) */
    T_LADDER,       /* Climbable steel scaffolding ladder (climb UP/DOWN!) */
    T_CRATE,        /* Destructible Red-Tape Permit Crate */
    T_CHIP_WATTS,   /* Blinking GPU Supply Box -> Watts */
    T_CHIP_POWER,   /* Supply Box -> Silicon Wafer (Overclock) or Liquid Coolant (Cryo) */
    T_CHIP_REACTOR, /* Supply Box -> Nuclear Micro-Reactor (Overdrive!) */
    T_CHIP_1UP,     /* Secret Supply Box -> Extra Shift (+1 Life) */
    T_MULTI_CRATE,  /* 5-Watt rapid server box */
    T_USED,         /* Depleted dark server housing */
    T_HARD,         /* Heavy reinforced transformer block */
    T_TURB_TL,      /* Mobile Gas Turbine stack top-left */
    T_TURB_TR,      /* Mobile Gas Turbine stack top-right */
    T_TURB_BL,      /* Mobile Gas Turbine body-left */
    T_TURB_BR,      /* Mobile Gas Turbine body-right */
    T_BRIDGE,       /* Overloaded Busbar Catwalk (collapses on Master Breaker!) */
    T_VOLT,         /* Crackling high-voltage grid trench */
    T_COIL,         /* Tesla Jump Coil trampoline */
    T_CANNON,       /* Starship Booster Launch Cannon (DKC-style diagonal blast!) */
    T_WATT,         /* Spinning golden Watt lightning token */
    T_LET_G,        /* Collectible 'G' (G-P-U-S bonus!) */
    T_LET_P,        /* Collectible 'P' */
    T_LET_U,        /* Collectible 'U' */
    T_LET_S,        /* Collectible 'S' */
    T_TOWER_POLE,   /* End-of-stage Comm Beacon Tower mast */
    T_TOWER_TOP,    /* Glowing Beacon Dish */
    T_SWITCH,       /* Master Breaker Switch (shuts down Grid Titan!) */
    T_BREAKER,      /* Circuit Breaker Shockwave Block (flips enemies & barrels!) */
    T_HAMMER,       /* Donkey Kong-style Giga-Hammer pickup (smashes barrels & bots!) */
    T_COUNT
};

typedef struct {
    const char *code;   /* "1-1" .. "1-4", "VS" */
    const char *name;   /* "SILICON YARD", etc. */
    uint8_t theme;
    uint16_t width;
    uint16_t time_s;
    uint16_t goal_tx;
} stage_info_t;

extern const stage_info_t STAGES[STAGE_COUNT];

void level_build(int stage, uint32_t seed);
uint8_t level_get(int tx, int ty);
void level_set(int tx, int ty, uint8_t tile);
bool level_is_solid(uint8_t t);
bool level_is_oneway(uint8_t t);
bool level_is_ladder(uint8_t t);
bool level_is_hittable(uint8_t t);
bool level_is_letter(uint8_t t);
int level_width(void);
int level_theme(void);
int level_goal_x(void);
