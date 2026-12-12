// The city: an island of 128 x 128 tiles (16 world pixels each), made on the device from a seed.
// Grid roads two lanes wide (one each way, keep right) with the Ring Road around the edge, a river
// with a few bridges, districts by nearest seed, buildings with heights, and the places jobs use.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MAP_N    128
#define TS       16          /* world pixels per tile */
#define TSH      4           /* log2(TS) */
#define MAX_BLD  1400
#define MAX_PLACES 24

enum {
    T_WATER, T_SAND, T_GRASS, T_TREE, T_WALK, T_ROAD, T_BRIDGE, T_LOT, T_PLAZA, T_DOCK, T_BLDG, T_PAD,
    T_COUNT
};

/* road tile info (city_i) */
#define RI_DIR  0x03         /* lane direction: 0 north, 1 east, 2 south, 3 west */
#define RI_LANE 0x04         /* a lane (not part of a junction) */
#define RI_X    0x08         /* junction */
#define RI_V    0x10         /* on a north-south road */
#define RI_H    0x20         /* on an east-west road */
#define RI_STOP 0x40         /* lane tile just before a junction (stop line) */

enum { DIR_N, DIR_E, DIR_S, DIR_W };
static const int8_t DIR_DX[4] = {0, 1, 0, -1}, DIR_DY[4] = {-1, 0, 1, 0};

enum { D_DOWNTOWN, D_OLDTOWN, D_DOCKS, D_SUBURBS, D_PARK, D_COUNT };

/* building styles (palette groups of four, see gfx.h) */
enum { BS_CONCRETE, BS_BRICK, BS_GLASS, BS_SAND, BS_VIOLET, BS_SHED, BS_HOUSE, BS_GOLD };
/* building flags */
#define BF_BANK     0x01
#define BF_GARAGE   0x02
#define BF_PRECINCT 0x04
#define BF_CLINIC   0x08
#define BF_PAINT    0x10
#define BF_CRATE    0x20     /* shipping container: no windows */
#define BF_LIT      0x40     /* most windows lit */

typedef struct {
    uint8_t x, y, w, h;      /* footprint, tiles */
    uint8_t height;          /* world pixels */
    uint8_t style, flags, colour;
} bld_t;

enum { PL_GARAGE, PL_BANK, PL_PRECINCT, PL_CLINIC, PL_PAINT, PL_BEACON, PL_COUNT };
typedef struct {
    uint8_t kind, tx, ty;    /* the pad or pavement tile you stop on */
    uint8_t district, tier;  /* beacons: 0 green, 1 yellow, 2 red */
} place_t;

extern uint8_t city_t[MAP_N * MAP_N];    /* tile type */
extern uint8_t city_i[MAP_N * MAP_N];    /* road info / place index + 1 on pads */
extern uint16_t city_b[MAP_N * MAP_N];   /* building index + 1, 0 = none */
extern bld_t city_bld[MAX_BLD];
extern int city_nbld;
extern place_t city_place[MAX_PLACES];
extern int city_nplace;

void city_generate(uint32_t seed);

static inline int city_tile(int tx, int ty)
{
    return ((unsigned)tx < MAP_N && (unsigned)ty < MAP_N) ? city_t[ty * MAP_N + tx] : T_WATER;
}
static inline int city_info(int tx, int ty)
{
    return ((unsigned)tx < MAP_N && (unsigned)ty < MAP_N) ? city_i[ty * MAP_N + tx] : 0;
}
static inline bool city_is_road(int t) { return t == T_ROAD || t == T_BRIDGE; }
/** Cars can drive here (anything flat). */
static inline bool city_drivable(int tx, int ty)
{
    int t = city_tile(tx, ty);
    return t != T_WATER && t != T_BLDG;   /* trees are rough ground, not walls: nothing wedges in a park */
}
static inline bool city_rough(int tx, int ty) { return city_tile(tx, ty) == T_TREE; }
static inline bool city_solid_at(float wx, float wy)
{
    return !city_drivable((int)wx >> TSH, (int)wy >> TSH);
}
int city_district(int tx, int ty);
const char *city_district_name(int d);
/** Index of the n-th place of a kind, or -1. */
int city_place_of(int kind, int n);
/** Nearest place of a kind to a world point; -1 if none. */
int city_nearest_place(int kind, float wx, float wy);
/** A random lane tile at a tile distance in [dmin, dmax] from (tx, ty); false if none found. */
bool city_random_lane(int tx, int ty, int dmin, int dmax, uint32_t (*rnd)(void), int *ox, int *oy);
/** A random pavement tile in the same way. */
bool city_random_walk(int tx, int ty, int dmin, int dmax, uint32_t (*rnd)(void), int *ox, int *oy);
/** Clear line of sight between two world points (buildings block it). */
bool city_los(float ax, float ay, float bx, float by);
