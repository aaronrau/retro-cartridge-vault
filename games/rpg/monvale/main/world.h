// Monster Vale 48x48 fantasy overworld: Sanctuary Camp (Heal Shrine + Explore Sign) + 4 biomes + 4 NPCs.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MAP_W   48
#define MAP_H   48
#define TS      16
#define NPC_CNT 4

enum { Z_CAMP, Z_MEADOW, Z_EMBER, Z_LAGOON, Z_STAR, Z_COUNT };

enum {
    WT_GRASS, WT_TALL, WT_ROAD, WT_PLAZA, WT_SAND, WT_TIDEGRASS,
    WT_ASH, WT_EMBERGRASS, WT_STAR, WT_STARGRASS,
    WT_WATER, WT_LAVA, WT_TREE, WT_ROCK, WT_SHRINE, WT_SIGN, WT_LANTERN,
    WT_COUNT
};

typedef struct {
    const char *name;
    const char *title;
    int8_t x, y;
    uint8_t zone;
    uint8_t mon_sp[3];
    uint8_t mon_lv[3];
    uint8_t nmon;
    uint16_t gold_reward;
} npc_tamer_t;

extern const npc_tamer_t NPCS[NPC_CNT];
extern const char *const ZONE_NAMES[Z_COUNT];
extern uint8_t world_tiles[MAP_H][MAP_W];

void world_init(void);
uint8_t world_tile(int tx, int ty);
bool world_walkable(int tx, int ty);
bool world_is_wild(uint8_t t);
int world_zone(int tx, int ty);
/** Pick a wild creature from all 64 bit-packed species in biome z (weighted by rarity!). */
void world_roll_wild(int z, uint8_t *sp, uint8_t *lv);
int world_npc_at(int tx, int ty);
