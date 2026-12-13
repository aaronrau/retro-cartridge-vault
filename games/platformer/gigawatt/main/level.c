// GigaWatt level builder: 4 handcrafted AI-Infrastructure Worlds (Platformer x Donkey Kong) + VS Grid Clash.
#include "level.h"
#include "game_int.h"

const stage_info_t STAGES[STAGE_COUNT] = {
    [STAGE_YARD]     = {"1-1", "CYBER CITY",     THEME_YARD,     136, 180, 128},
    [STAGE_VAULT]    = {"1-2", "SUB-GRID LAB",   THEME_VAULT,    136, 180, 128},
    [STAGE_STARBASE] = {"1-3", "STRAIT PORT",    THEME_STARBASE, 140, 190, 132},
    [STAGE_CLUSTER]  = {"1-4", "AI CORE BOSS",   THEME_CLUSTER,  128, 200, 118},
    [STAGE_ARENA]    = {"VS",  "CYBER CLASH",    THEME_ARENA,     48,  90,  24},
};

static void fill_box(int x0, int y0, int w, int h, uint8_t t)
{
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= LEVEL_H) continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= W.lvl_w) continue;
            W.tiles[y][x] = t;
            if (t == T_MULTI_CRATE) W.multi_cnt[y][x] = 5;
        }
    }
}

static void add_ground(int x0, int x1, uint8_t tile)
{
    fill_box(x0, 12, x1 - x0 + 1, 2, tile);
}

static void add_volt(int x0, int x1)
{
    fill_box(x0, 12, x1 - x0 + 1, 1, T_EMPTY);
    fill_box(x0, 13, x1 - x0 + 1, 1, T_VOLT);
}

static void add_girder(int x0, int x1, int ty)
{
    fill_box(x0, ty, x1 - x0 + 1, 1, T_GIRDER);
}

static void add_ladder(int tx, int y_top, int y_bot)
{
    for (int y = y_top; y <= y_bot; y++) {
        if (y >= 0 && y < LEVEL_H && tx >= 0 && tx < W.lvl_w) {
            W.tiles[y][tx] = T_LADDER;
        }
    }
}

static void add_turbine(int tx, int top_ty, int bot_ty)
{
    if (tx < 0 || tx + 1 >= W.lvl_w) return;
    if (top_ty >= 0 && top_ty < LEVEL_H) {
        W.tiles[top_ty][tx] = T_TURB_TL;
        W.tiles[top_ty][tx + 1] = T_TURB_TR;
    }
    for (int y = top_ty + 1; y <= bot_ty; y++) {
        if (y >= 0 && y < LEVEL_H) {
            W.tiles[y][tx] = T_TURB_BL;
            W.tiles[y][tx + 1] = T_TURB_BR;
        }
    }
}

static void add_stairs(int tx, int h, int dir)
{
    for (int i = 0; i < h; i++) {
        int col = dir > 0 ? (tx + i) : (tx + h - 1 - i);
        for (int r = 0; r <= i; r++) {
            int ty = 11 - r;
            if (col >= 0 && col < W.lvl_w && ty >= 0) W.tiles[ty][col] = T_HARD;
        }
    }
}

static void add_beacon(int tx)
{
    for (int y = 4; y <= 11; y++) W.tiles[y][tx] = T_TOWER_POLE;
    W.tiles[3][tx] = T_TOWER_TOP;
    W.tiles[11][tx] = T_HARD;
    /* Datacenter HQ monument behind beacon */
    if (tx + 5 < W.lvl_w) {
        fill_box(tx + 3, 9, 4, 3, T_HARD);
        W.tiles[10][tx + 4] = T_EMPTY;
        W.tiles[11][tx + 4] = T_EMPTY;
        W.tiles[8][tx + 4] = T_CHIP_WATTS;
    }
}

static void add_watts_arc(int x0, int count, int ty)
{
    for (int i = 0; i < count; i++) {
        int tx = x0 + i;
        int y = ty - (i == 1 || i == count - 2 ? 1 : (i > 1 && i < count - 2 ? 1 : 0));
        if (tx >= 0 && tx < W.lvl_w && y >= 1 && y < LEVEL_H && W.tiles[y][tx] == T_EMPTY) {
            W.tiles[y][tx] = T_WATT;
        }
    }
}

static void add_enemy(uint8_t type, int tx, int ty, int8_t dir)
{
    if (W.nenemies >= MAX_ENEMIES) return;
    enemy_t *e = &W.enemies[W.nenemies++];
    memset(e, 0, sizeof(*e));
    e->used = true;
    e->type = type;
    e->state = EST_WALK;
    e->dir = dir ? dir : -1;
    e->hp = (type == EN_TITAN) ? 5 : 1;
    e->x = (tx + 0.5f) * TILE_SZ;
    e->y = (ty + 1.0f) * TILE_SZ;
    e->home_x = e->x;
    e->home_y = e->y;
    if (type == EN_PLUME) {
        e->x = (tx + 1.0f) * TILE_SZ;
        e->y = (ty + 1.0f) * TILE_SZ;
        e->home_x = e->x;
        e->home_y = e->y;
        e->timer = 0.6f + (float)(W.nenemies % 3) * 0.65f;
    } else if (type == EN_ARC) {
        e->x = (tx + 0.5f) * TILE_SZ;
        e->y = (ty + 0.5f) * TILE_SZ;
        e->home_x = e->x;
        e->home_y = e->y;
        e->anim = (float)(W.nenemies % 4) * 1.1f;
    } else if (type == EN_SURGE) {
        e->y = 13.8f * TILE_SZ;
        e->home_y = e->y;
        e->timer = 0.8f + (float)(W.nenemies % 3) * 0.7f;
    } else if (type == EN_BARREL) {
        e->vx = (float)e->dir * 50.0f;
    }
}

static void add_mplat(float x0, float y0, float x1, float y1, float w, float speed)
{
    if (W.nplats >= MAX_PLATS) return;
    mplat_t *m = &W.plats[W.nplats++];
    memset(m, 0, sizeof(*m));
    m->used = true;
    m->x0 = x0 * TILE_SZ;
    m->y0 = y0 * TILE_SZ;
    m->x1 = x1 * TILE_SZ;
    m->y1 = y1 * TILE_SZ;
    m->x = m->x0;
    m->y = m->y0;
    m->w = w;
    m->speed = speed;
}

static void build_yard(void)
{
    /* 1-1: SILICON YARD — Fab courtyard, first Donkey Kong steel girder/barrel climb, turbines & Booster Cannon! */
    add_ground(0, 46, T_FLOOR);
    add_ground(50, 86, T_FLOOR);
    add_ground(96, 135, T_FLOOR);
    add_volt(87, 95);

    /* Opening Silicon Fab boxes (first Silicon Wafer Overclock!) */
    W.tiles[9][10] = T_CHIP_WATTS;
    W.tiles[9][14] = T_CRATE;
    W.tiles[9][15] = T_CHIP_POWER;
    W.tiles[9][16] = T_CRATE;
    W.tiles[9][17] = T_CHIP_WATTS;
    W.tiles[9][18] = T_CRATE;
    W.tiles[6][16] = T_CHIP_WATTS;
    add_watts_arc(11, 3, 7);

    add_enemy(EN_TAPE, 16, 11, -1);

    /* Classic Donkey Kong Steel Girder & Ladder Tower #1! (Collect 'G') */
    add_girder(23, 37, 9);
    add_girder(26, 39, 6);
    add_ladder(24, 9, 11);
    add_ladder(35, 6, 8);
    add_ladder(38, 6, 11);
    W.tiles[5][31] = T_LET_G;
    W.tiles[5][28] = T_WATT;
    W.tiles[5][34] = T_WATT;
    W.tiles[8][28] = T_HAMMER;         /* Classic Donkey Kong Giga-Hammer on girder rack! */
    W.tiles[8][30] = T_WATT;
    add_enemy(EN_BARREL, 37, 5, -1);   /* Rolls down girders & ladders! */
    add_enemy(EN_TAPE, 30, 11, -1);

    /* Mobile Gas Turbines + Exhaust Plume */
    add_turbine(41, 10, 11);
    add_enemy(EN_PLUME, 41, 9, 1);
    add_watts_arc(46, 4, 8);

    /* Circuit Breaker Shockwave & Tariff Drone Zone */
    W.tiles[9][54] = T_BREAKER;
    W.tiles[9][57] = T_CRATE;
    W.tiles[9][58] = T_MULTI_CRATE;
    W.tiles[9][59] = T_CRATE;
    add_enemy(EN_TARIFF, 56, 11, -1);
    add_enemy(EN_TAPE, 60, 11, -1);

    /* Tesla Jump Coil -> High Girder with 'P' */
    W.tiles[11][64] = T_COIL;
    add_girder(66, 74, 6);
    W.tiles[5][70] = T_LET_P;
    add_watts_arc(67, 6, 5);
    W.tiles[9][76] = T_CHIP_REACTOR;   /* Nuclear Micro-Reactor Overdrive! */
    add_turbine(80, 9, 11);
    add_enemy(EN_TAPE, 74, 11, -1);
    add_enemy(EN_TARIFF, 78, 11, -1);

    /* Starship Booster Launch Cannon across High-Voltage Grid Trench! (Collect 'U' midair!) */
    W.tiles[10][85] = T_CANNON;
    W.tiles[6][90] = T_WATT;
    W.tiles[5][92] = T_LET_U;
    W.tiles[6][94] = T_WATT;
    add_girder(97, 107, 8);
    add_ladder(98, 8, 11);
    add_enemy(EN_BARREL, 106, 7, -1);

    /* Final Scaffolding Staircase + 'S' -> Comm Beacon Tower */
    W.tiles[9][109] = T_CHIP_POWER;
    add_enemy(EN_RED_TARIFF, 104, 11, -1);
    add_stairs(113, 5, 1);
    add_girder(118, 122, 6);
    W.tiles[5][120] = T_LET_S;
    W.tiles[11][124] = T_COIL;
    add_beacon(128);
}

static void build_vault(void)
{
    /* 1-2: SUB-GRID VAULT — Transformer backlog cavern, copper busbars, Cryo-Blaster & Substation Arcs! */
    add_ground(0, 38, T_FLOOR);
    add_ground(42, 74, T_FLOOR);
    add_ground(79, 106, T_FLOOR);
    add_ground(112, 135, T_FLOOR);
    add_volt(39, 41);
    add_volt(75, 78);
    add_volt(107, 111);
    /* Vault steel ceiling (with openings for high routes) */
    fill_box(0, 1, 126, 1, T_HARD);

    /* Power-up & Red-Tape Squad */
    W.tiles[9][8] = T_CHIP_POWER;      /* Liquid Coolant -> Cryo-Blaster */
    W.tiles[9][9] = T_CHIP_WATTS;
    W.tiles[9][10] = T_CRATE;
    W.tiles[9][11] = T_CHIP_WATTS;
    add_enemy(EN_TAPE, 13, 11, -1);
    add_enemy(EN_RED_TARIFF, 18, 11, -1);

    /* Sub-Grid Girder Rack + 'G' */
    add_girder(22, 34, 9);
    add_girder(24, 33, 6);
    add_ladder(23, 9, 11);
    add_ladder(32, 6, 8);
    W.tiles[5][28] = T_LET_G;
    W.tiles[8][25] = T_HAMMER;
    W.tiles[8][27] = T_BREAKER;
    add_enemy(EN_BARREL, 33, 5, -1);
    add_enemy(EN_TAPE, 29, 11, -1);

    /* Voltage Trench + Moving Busbar Platform + Substation Arc */
    add_watts_arc(38, 4, 8);
    W.tiles[9][46] = T_HARD;
    add_enemy(EN_ARC, 46, 9, 1);
    add_girder(49, 57, 7);
    add_ladder(50, 7, 11);
    W.tiles[6][53] = T_LET_P;
    W.tiles[9][55] = T_MULTI_CRATE;
    add_enemy(EN_TARIFF, 54, 11, -1);

    /* Mobile Turbine Row & Micro-Reactor */
    add_turbine(60, 10, 11);
    add_enemy(EN_PLUME, 60, 9, 1);
    W.tiles[8][65] = T_CHIP_REACTOR;
    add_turbine(68, 9, 11);
    add_enemy(EN_PLUME, 68, 8, 1);
    add_enemy(EN_TAPE, 72, 11, -1);

    /* Moving Busbar Lift across Trench */
    add_mplat(75.2f, 9.5f, 78.2f, 6.5f, 22.0f, 0.7f);
    W.tiles[5][77] = T_LET_U;

    /* Heavy Transformer Hall */
    add_girder(82, 96, 8);
    add_ladder(83, 8, 11);
    add_ladder(95, 8, 11);
    W.tiles[10][88] = T_HARD;
    add_enemy(EN_ARC, 88, 10, -1);
    add_enemy(EN_BARREL, 95, 7, -1);
    add_enemy(EN_RED_TARIFF, 92, 11, -1);
    W.tiles[6][90] = T_CHIP_1UP;

    /* Booster Cannon Vault Exit -> 'S' -> Comm Beacon */
    W.tiles[10][105] = T_CANNON;
    W.tiles[5][110] = T_LET_S;
    add_watts_arc(107, 5, 6);
    add_stairs(115, 5, 1);
    add_beacon(128);
}

static void build_starbase(void)
{
    /* 1-3: STARBASE TOWER — Pure Donkey Kong x DKC Gantry Girders, Ladders, Barrels & Chained Booster Cannons! */
    add_ground(0, 16, T_FLOOR);
    add_ground(122, 139, T_FLOOR);

    W.tiles[9][7] = T_CHIP_POWER;
    W.tiles[9][9] = T_CHIP_WATTS;

    /* Gantry Tower #1 (3-tier Donkey Kong girders + ladders + rolling GPU barrels!) */
    add_girder(18, 36, 11);
    add_girder(20, 34, 8);
    add_girder(22, 32, 5);
    add_ladder(19, 8, 11);
    add_ladder(33, 5, 7);
    add_ladder(27, 8, 10);
    W.tiles[4][27] = T_LET_G;
    W.tiles[7][24] = T_HAMMER;
    add_watts_arc(23, 6, 4);
    add_enemy(EN_BARREL, 31, 4, -1);
    add_enemy(EN_RED_TARIFF, 24, 10, 1);

    /* Booster Cannon #1 -> Midair 'P' -> Gantry #2! */
    W.tiles[7][35] = T_CANNON;
    W.tiles[4][41] = T_LET_P;
    add_watts_arc(38, 5, 5);

    /* Gantry Tower #2 + Moving Launch Elevator */
    add_girder(44, 58, 10);
    add_girder(47, 56, 7);
    add_ladder(48, 7, 9);
    W.tiles[9][52] = T_BREAKER;
    W.tiles[6][51] = T_CHIP_POWER;
    add_enemy(EN_TARIFF, 53, 9, -1);
    add_enemy(EN_BARREL, 55, 6, -1);

    /* Chained Moving Platforms + Tesla Coil Sky Deck */
    add_mplat(60.5f, 10.0f, 67.5f, 7.5f, 24.0f, 0.85f);
    add_watts_arc(62, 5, 6);
    add_girder(71, 84, 9);
    add_girder(74, 82, 6);
    add_ladder(75, 6, 8);
    W.tiles[8][80] = T_COIL;
    W.tiles[5][78] = T_LET_U;
    add_enemy(EN_SURGE, 69, 13, 1);
    add_enemy(EN_RED_TARIFF, 77, 8, -1);

    /* Booster Cannon #2 -> Launchpad Run! */
    W.tiles[8][83] = T_CANNON;
    add_watts_arc(87, 5, 4);
    add_girder(93, 112, 10);
    add_girder(96, 109, 7);
    add_ladder(97, 7, 9);
    add_ladder(108, 7, 9);
    W.tiles[6][102] = T_CHIP_REACTOR;
    add_enemy(EN_BARREL, 108, 6, -1);
    add_enemy(EN_TAPE, 101, 9, -1);
    add_enemy(EN_TARIFF, 106, 9, -1);

    /* Final Booster Cannon #3 -> 'S' -> Summit Beacon */
    W.tiles[9][111] = T_CANNON;
    W.tiles[5][117] = T_LET_S;
    add_watts_arc(114, 5, 6);
    add_beacon(132);
}

static void build_cluster(void)
{
    /* 1-4: GIGA-CLUSTER — Massive LED Server Hall + GRID TITAN Boss hurling GPU Barrels over Busbar Catwalk! */
    add_ground(0, 26, T_FLOOR);
    add_volt(27, 30);
    add_ground(31, 58, T_FLOOR);
    add_volt(59, 63);
    add_ground(64, 104, T_FLOOR);
    add_volt(105, 117);          /* High-voltage pit under the Grid Titan's catwalk! */
    add_ground(118, 127, T_FLOOR);
    fill_box(0, 1, 127, 1, T_HARD);

    /* Server Hall Entry */
    W.tiles[9][8] = T_CHIP_POWER;      /* Guaranteed Cryo-Blaster or Overclock */
    W.tiles[9][10] = T_CHIP_WATTS;
    add_girder(13, 24, 8);
    add_ladder(14, 8, 11);
    W.tiles[7][19] = T_LET_G;
    add_enemy(EN_BARREL, 23, 7, -1);
    add_enemy(EN_TAPE, 18, 11, -1);

    /* Voltage Pit + Substation Arc Corridor */
    add_enemy(EN_SURGE, 28, 13, 1);
    add_watts_arc(27, 4, 8);
    W.tiles[9][36] = T_HARD;
    add_enemy(EN_ARC, 36, 9, 1);
    W.tiles[9][45] = T_HARD;
    add_enemy(EN_ARC, 45, 9, -1);
    add_girder(39, 52, 6);
    add_ladder(40, 6, 11);
    W.tiles[5][46] = T_LET_P;
    W.tiles[9][50] = T_BREAKER;
    add_enemy(EN_RED_TARIFF, 48, 11, -1);

    /* Moving Busbar Lift over Surge Trench */
    add_mplat(59.4f, 10.0f, 62.6f, 7.5f, 22.0f, 0.9f);
    add_enemy(EN_SURGE, 61, 13, 1);

    /* Pre-Boss Cooling Supply & Donkey Kong Approach */
    W.tiles[9][68] = T_CHIP_POWER;
    add_girder(71, 86, 8);
    add_girder(74, 84, 5);
    add_ladder(72, 8, 11);
    add_ladder(83, 5, 7);
    W.tiles[4][79] = T_LET_U;
    add_enemy(EN_BARREL, 83, 4, -1);
    add_enemy(EN_TARIFF, 78, 11, -1);
    W.tiles[10][91] = T_HARD;
    add_enemy(EN_ARC, 91, 10, 1);
    W.tiles[11][96] = T_COIL;
    W.tiles[6][98] = T_LET_S;

    /* GRID TITAN BOSS ARENA (tx = 100..124) */
    W.tiles[11][103] = T_COIL;
    fill_box(105, 11, 13, 1, T_BRIDGE); /* Collapsible Busbar Catwalk! */
    add_girder(104, 116, 7);            /* Overhead Donkey Kong escape girder! */
    add_ladder(104, 7, 11);
    W.tiles[6][109] = T_HAMMER;         /* Giga-Hammer above the Grid Titan catwalk! */
    W.tiles[10][118] = T_SWITCH;        /* Master Breaker Switch -> melts down Grid Titan! */
    W.tiles[11][118] = T_HARD;
    add_enemy(EN_TITAN, 113, 10, -1);

    /* Princess ALICE Royal Rescue Chamber right behind the Master Breaker Switch! */
    W.tiles[10][120] = T_WATT;
    fill_box(124, 9, 3, 3, T_HARD);
}

static void build_arena(void)
{
    /* VS: GRID CLASH — Symmetric 3-tier Donkey Kong x Arcade Arena with Circuit Breaker, Ladders, Coils & Cannon! */
    add_ground(0, 47, T_FLOOR);
    /* Arena steel boundary walls */
    fill_box(0, 2, 2, 10, T_HARD);
    fill_box(46, 2, 2, 10, T_HARD);

    /* Tier 2 riveted steel girders */
    add_girder(5, 18, 9);
    add_girder(29, 42, 9);
    add_girder(20, 27, 9);

    /* Tier 3 high steel girders */
    add_girder(11, 36, 6);

    /* Symmetric climbable ladders */
    add_ladder(11, 9, 11);
    add_ladder(36, 9, 11);
    add_ladder(23, 6, 8);
    add_ladder(15, 6, 8);
    add_ladder(32, 6, 8);

    /* Center Circuit Breaker Shockwave Block! */
    W.tiles[9][23] = T_BREAKER;
    W.tiles[9][24] = T_BREAKER;

    /* Corner Tesla Jump Coils & Top Booster Cannon */
    W.tiles[11][4] = T_COIL;
    W.tiles[11][43] = T_COIL;
    W.tiles[5][23] = T_CHIP_POWER;
    W.tiles[5][24] = T_HAMMER;

    /* Arena Watt Tokens */
    add_watts_arc(7, 4, 8);
    add_watts_arc(36, 4, 8);
    add_watts_arc(19, 10, 4);

    /* Initial Arena Patrol + Rolling Barrel */
    add_enemy(EN_TARIFF, 14, 11, 1);
    add_enemy(EN_TARIFF, 33, 11, -1);
    add_enemy(EN_BARREL, 23, 5, -1);
}

void level_build(int stage, uint32_t seed)
{
    (void)seed;
    if (stage < 0 || stage >= STAGE_COUNT) stage = 0;
    memset(W.tiles, 0, sizeof(W.tiles));
    memset(W.multi_cnt, 0, sizeof(W.multi_cnt));
    memset(W.enemies, 0, sizeof(W.enemies));
    memset(W.plats, 0, sizeof(W.plats));
    W.nenemies = 0;
    W.nplats = 0;
    W.lvl_w = STAGES[stage].width;
    W.lvl_theme = STAGES[stage].theme;
    W.goal_tx = STAGES[stage].goal_tx;

    switch (stage) {
    case STAGE_YARD:     build_yard(); break;
    case STAGE_VAULT:    build_vault(); break;
    case STAGE_STARBASE: build_starbase(); break;
    case STAGE_CLUSTER:  build_cluster(); break;
    case STAGE_ARENA:    build_arena(); break;
    default:             build_yard(); break;
    }
}

uint8_t level_get(int tx, int ty)
{
    if (tx < 0 || tx >= W.lvl_w || ty < 0 || ty >= LEVEL_H) return T_EMPTY;
    return W.tiles[ty][tx];
}

void level_set(int tx, int ty, uint8_t tile)
{
    if (tx < 0 || tx >= W.lvl_w || ty < 0 || ty >= LEVEL_H) return;
    W.tiles[ty][tx] = tile;
}

bool level_is_solid(uint8_t t)
{
    switch (t) {
    case T_FLOOR:
    case T_CRATE:
    case T_CHIP_WATTS:
    case T_CHIP_POWER:
    case T_CHIP_REACTOR:
    case T_CHIP_1UP:
    case T_MULTI_CRATE:
    case T_USED:
    case T_HARD:
    case T_TURB_TL:
    case T_TURB_TR:
    case T_TURB_BL:
    case T_TURB_BR:
    case T_BRIDGE:
    case T_BREAKER:
        return true;
    default:
        return false;
    }
}

bool level_is_oneway(uint8_t t)
{
    return t == T_GIRDER;
}

bool level_is_ladder(uint8_t t)
{
    return t == T_LADDER;
}

bool level_is_hittable(uint8_t t)
{
    switch (t) {
    case T_CRATE:
    case T_CHIP_WATTS:
    case T_CHIP_POWER:
    case T_CHIP_REACTOR:
    case T_CHIP_1UP:
    case T_MULTI_CRATE:
    case T_BREAKER:
        return true;
    default:
        return false;
    }
}

bool level_is_letter(uint8_t t)
{
    return t >= T_LET_G && t <= T_LET_S;
}

int level_width(void) { return W.lvl_w; }
int level_theme(void) { return W.lvl_theme; }
int level_goal_x(void) { return W.goal_tx * TILE_SZ; }
