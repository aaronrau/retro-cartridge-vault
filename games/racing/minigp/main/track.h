// Mini GP courses & terrain grid: 4 distinct themed tracks generated from smooth closed splines
// onto a 128x128 tile map (16 px/tile = 2048x2048 world) with terrain physics, boost pads,
// spinning ? item boxes, shortcuts, props, waypoints, and a 32x32 minimap preview.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MAP_N      128
#define TS         16
#define TSH        4
#define WORLD_SZ   (MAP_N * TS)
#define TRACK_WP   64
#define MAX_IBOX   16
#define MAX_PROPS  48
#define MINIMAP_N  32

enum { COURSE_SUNNY, COURSE_DUST, COURSE_FROST, COURSE_NEON, COURSE_COUNT };
enum { TER_GRASS, TER_DESERT, TER_ICE, TER_NIGHT, TER_COUNT };

/* Tile surface types */
enum {
    TT_OFFROAD,    /* grass / sand / snow / water-adjacent apron depending on theme */
    TT_ROAD,       /* main paved/packed racing line */
    TT_CURB,       /* red-white or neon apex curb */
    TT_SHORTCUT,   /* off-road shortcut strip (mud / deep sand / ice drift / dirt) */
    TT_ICE,        /* slippery frozen lake track surface */
    TT_BOOST,      /* directional speed boost pad */
    TT_START,      /* checkered start/finish line */
    TT_WALL,       /* solid outer barrier / canyon wall / water edge */
    TT_COUNT
};

typedef struct {
    const char *name;       /* short title (<= 13 chars) */
    const char *terrain;    /* short terrain badge */
    const char *tip;        /* 1-line course clue */
    uint8_t theme;          /* TER_* */
    uint8_t road_surface;   /* TT_ROAD or TT_ICE */
    uint8_t base_grip;      /* 0..100 */
    uint8_t offroad_pen;    /* 0..100 speed % off-road */
} course_spec_t;

extern const course_spec_t COURSES[COURSE_COUNT];

typedef struct {
    float x, y;
    float dir;      /* unit tangent angle (rad) */
    float nx, ny;   /* unit right normal */
    float half_w;   /* track half-width in pixels */
} wp_t;

typedef struct {
    float x, y;
    float cool;     /* > 0 while respawning after pickup */
} ibox_t;

typedef struct {
    int16_t x, y;
    uint8_t kind;   /* 0=tree/cactus/pine/bollard, 1=rock/bush/snowman/crate */
} prop_t;

typedef struct {
    uint8_t course;
    uint8_t tiles[MAP_N][MAP_N];
    uint8_t boost_dir[MAP_N][MAP_N];    /* quantized angle 0..15 for boost chevron drawing */
    wp_t wp[TRACK_WP];
    ibox_t ibox[MAX_IBOX];
    int nibox;
    prop_t props[MAX_PROPS];
    int nprops;
    uint8_t minimap[MINIMAP_N][MINIMAP_N]; /* 0=bg, 1=road, 2=start, 3=boost/shortcut */
} track_t;

extern track_t T;

void track_build(int course);
/** Preview a course's 32x32 minimap without overwriting active race state. */
void track_preview_minimap(int course, uint8_t out[MINIMAP_N][MINIMAP_N]);

uint8_t track_tile_at(float wx, float wy);
bool track_is_solid(uint8_t tt);
/** Surface top-speed multiplier and lateral grip multiplier for kart off-road stat (1..5). */
void track_surface_phys(uint8_t tt, int offroad_stat, float *spd_mul, float *grip_mul);
/** Nearest waypoint index (0..TRACK_WP-1) and continuous progress [0, TRACK_WP). */
int track_nearest_wp(float wx, float wy, int hint);
float track_progress(float wx, float wy, int *wp_io);
/** Signed lateral offset from centerline at waypoint i (pixels, right positive). */
float track_lateral_err(float wx, float wy, int wp);
