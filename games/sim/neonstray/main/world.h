// NEON STRAY — Walled Alley 99: 16x16 True 3D Multi-Level Isometric Cyberpunk World.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define WORLD_W      16
#define WORLD_H      16

/* True 2:1 pixel-art isometric projection constants — zoomed in for lush HD-2D anime cats & alley detail! */
#define ISO_HALF_W   25.0f
#define ISO_HALF_H   12.5f
#define ISO_Z_STEP   18.0f

typedef enum {
    TILE_ALLEY = 0,     /* Wet dark cobblestone / asphalt street (z=0) */
    TILE_PUDDLE,        /* Rain puddle reflecting overhead cyan/pink neon (z=0) */
    TILE_CRATE,         /* Wooden / industrial supply crate (z=1.0) */
    TILE_DUMPSTER,      /* Green/rust cyberpunk alley dumpster (z=1.2) */
    TILE_AC_UNIT,       /* Wall-mounted humming metal AC unit (z=1.8) */
    TILE_AWNING,        /* Corrugated neon market awning / balcony (z=2.0) */
    TILE_PIPE,          /* Narrow metal catwalk pipe (z=2.0) */
    TILE_ROOF,          /* High Kowloon Walled City neon rooftop (z=2.8) */
    TILE_WALL,          /* Tall impassable alley brick/neon building wall (z=4.2) */
    TILE_VENDING,       /* Glowing neon drink vending machine (z=1.8, jumpable top!) */
    TILE_RUG,           /* Woven alley scratch rug (z=0.05) */
    TILE_SLEEP_BOX,     /* Cozy cardboard box / warm cushion bed (z=0..2.8) */
} tile_kind_t;

typedef struct {
    uint8_t kind;       /* tile_kind_t */
    float   z;          /* Walkable top elevation (0.0 .. 3.0; 4.2 = wall) */
    uint8_t neon_col;   /* 0=none, 1=cyan, 2=pink, 3=amber, 4=emerald */
    uint8_t deco;       /* Extra visual detail bitmask (vent, sign, wire, rug pattern) */
} world_cell_t;

#define MAX_BOTTLES 6
#define MAX_SPOTS   8

typedef struct {
    float   x, y, z;
    float   vx, vy, vz;
    float   home_x, home_y, home_z;
    float   spin;
    float   respawn_t;
    uint8_t color;      /* 0=cyan soda, 1=pink paint, 2=amber bottle, 3=lime can */
    bool    knocked;
    bool    grounded;
} bottle_t;

typedef enum {
    SPOT_SLEEP = 0,
    SPOT_SCRATCH,
    SPOT_VANTAGE,
} spot_kind_t;

typedef struct {
    float       x, y, z;
    spot_kind_t kind;
    int8_t      occupant; /* -1 = free, else cat index */
} world_spot_t;

typedef struct {
    world_cell_t cells[WORLD_H][WORLD_W];
    bottle_t     bottles[MAX_BOTTLES];
    int          nbottles;
    world_spot_t spots[MAX_SPOTS];
    int          nspots;
} alley_world_t;

void  world_init(alley_world_t *w);
void  world_tick(alley_world_t *w, float dt, bool *clattered);
bool  world_in_bounds(int tx, int ty);
bool  world_is_walkable_tile(const alley_world_t *w, int tx, int ty);
float world_height_at(const alley_world_t *w, float wx, float wy);
bool  world_can_step(const alley_world_t *w, float from_z, float nx, float ny);
bool  world_find_jump_target(const alley_world_t *w, float x, float y, float z,
                             float dir_x, float dir_y, int want_dir,
                             float *out_x, float *out_y, float *out_z);
bool  world_find_nearest_spot(const alley_world_t *w, spot_kind_t kind,
                              float x, float y, int cat_idx,
                              float *out_x, float *out_y, float *out_z, int *spot_idx);
int   world_find_near_bottle(const alley_world_t *w, float x, float y, float z, float max_d);
void  world_bat_bottle(alley_world_t *w, int idx, float dir_x, float dir_y);

static inline void world_iso_project(float wx, float wy, float wz,
                                     float cam_x, float cam_y, float cam_z,
                                     float *sx, float *sy)
{
    float dx = wx - cam_x;
    float dy = wy - cam_y;
    float dz = wz - cam_z;
    *sx = 116.0f + (dx - dy) * ISO_HALF_W;
    *sy = 120.0f + (dx + dy) * ISO_HALF_H - dz * ISO_Z_STEP;
}
