// Procedural Auto-Expanding HD-2D 90s Retro Arcade Room — supports 1..64 games with zero OS reflash!
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lib.h"

#define PARK_TILE    24

/* Deluxe 2-Player Stand-Up Arcade Cabinet dimensions (px) */
#define CAB_W        76
#define CAB_H        66

/* Dynamically computed Arcade Room geometry (auto-expands cleanly as new games arrive over Wi-Fi!) */
typedef struct {
    int   tw, th;          /* Room size in 24x24 tiles */
    int   world_w, world_h;/* Room size in pixels (tw*24, th*24) */
    int   mid_tx, mid_ty;  /* Center vertical & horizontal checkered aisle tile anchors */
    float spawn_x, spawn_y;/* Center arcade spawn right between innermost cabinets */
    int   cols, rows;      /* Active cabinet grid dimensions (2x1 .. 8x8 = up to 64 cabinets) */
} park_world_t;

typedef enum {
    ZONE_PLAZA = 0,     /* Main Arcade Floor */
    ZONE_FANTASY,       /* NW: Quest Alley (RPG / Story / Dungeon Cabinets) */
    ZONE_SPEEDWAY,      /* NE: Turbo Bay (Racing / City / Sports Cabinets) */
    ZONE_ARCADE,        /* SW: Neon Alley (Classic Action / Puzzle Cabinets) */
    ZONE_STARLIGHT,     /* SE: Cyber Lounge (Space / 3D / Pet Cabinets) */
    ZONE_COUNT
} park_zone_t;

typedef enum {
    POI_NONE = 0,
    POI_RIDE,           /* Playable Game Cartridge Stand-Up Arcade Cabinet (id = game index 0..63) */
    POI_AVATAR_BOOTH,   /* Kept in enum for compatibility; Avatar Studio opened via Quick Menu */
    POI_PARTY_GATE,
    POI_WIFI_BOOTH,
    POI_PARK_MAP,
} park_poi_type_t;

typedef struct {
    bool        used;
    int         game_idx; /* index into L.games[] */
    park_zone_t zone;
    int         tx, ty;   /* top-left tile anchor of Arcade Cabinet (CAB_W x CAB_H px) */
    float       ent_x;    /* player standing mat center X (px) */
    float       ent_y;    /* player standing mat center Y (px) */
} park_ride_pad_t;

typedef struct {
    park_poi_type_t type;
    int             id;   /* game index for POI_RIDE */
    float           x, y; /* center of interactive mat */
    const char     *label;
} park_poi_t;

/* Deterministic 32-bit FNV-1a hash used for zero-reflash wing/color/icon procedural generation. */
uint32_t park_hash_str(const char *s);

/* Initialize default cozy room dimensions (used before first catalog sync). */
void park_world_init_default(park_world_t *w);

/* Procedural Zero-Reflash Layout Algorithm:
 * Dynamically sizes the Arcade Room for 0..LIB_MAX_GAMES (up to 64!), generates center-outward
 * symmetric cabinet bays with generous aisles for the 48x60 avatar, and deterministically assigns
 * every game (including brand-new unseen game IDs!) by genre + hash with automatic spillover. */
void park_world_layout_rides(const lib_game_t *games, int ngames,
                             park_ride_pad_t *pads, park_world_t *w);

/* Query arcade room zone name for map/status. */
park_zone_t park_world_zone_at(const park_world_t *w, float wx, float wy);
const char *park_zone_name(park_zone_t z);

/* Check whether floor pixel point (wx, wy) is walkable (only perimeter walls & active Game Cabinets block). */
bool park_world_walkable(const park_world_t *w, float wx, float wy,
                         const park_ride_pad_t *pads, int ngames);

/* Keep player on a valid walkable aisle tile if a live background sync dynamically expands the room. */
void park_world_clamp_walkable(float *x, float *y, const park_world_t *w,
                               const park_ride_pad_t *pads, int ngames);

/* Move player from (x, y) by (dx, dy) with smooth wall sliding. */
void park_world_move(const park_world_t *w, float *x, float *y, float dx, float dy,
                     const park_ride_pad_t *pads, int ngames);

/* Find playable Game Cabinet within proximity radius of (wx, wy). */
park_poi_t park_world_near_poi(float wx, float wy, const park_ride_pad_t *pads,
                               const lib_game_t *games, int ngames);

/* Check if a tapped floor coordinate (wx, wy) directly hits a playable Game Cabinet. */
park_poi_t park_world_hit_poi(float wx, float wy, const park_ride_pad_t *pads,
                              const lib_game_t *games, int ngames);

/* Get standing mat coordinates of a specific game cabinet index for fast-travel / walking. */
bool park_world_ride_entrance(int game_idx, const park_ride_pad_t *pads, int ngames,
                              float *out_x, float *out_y);
