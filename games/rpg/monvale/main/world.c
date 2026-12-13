// Monster Vale 48x48 fantasy overworld: Sanctuary Camp (Heal Shrine + Explore Sign) + 4 biomes + 4 NPCs.
#include "world.h"
#include "game_int.h"

const char *const ZONE_NAMES[Z_COUNT] = {
    "CAMP", "MEADOW", "EMBER", "LAGOON", "STARS"
};

/* 4 Safe NPC Tamers (win for XP, lose = 0 loss!) */
const npc_tamer_t NPCS[NPC_CNT] = {
    { "PIP",  "SCOUT",  12, 12, Z_MEADOW, { 2, 13, 17 }, { 3, 3, 4 },   3, 35 },
    { "KAI",  "BLAZER", 36, 12, Z_EMBER,  { 0, 26,  6 }, { 5, 6, 7 },   3, 60 },
    { "MIRA", "SURFER", 12, 36, Z_LAGOON, { 1, 39,  7 }, { 8, 9, 10 },  3, 95 },
    { "VEX",  "CHAMP",  36, 36, Z_STAR,   { 5, 59, 63 }, { 12, 13, 15 },3, 140 },
};

uint8_t world_tiles[MAP_H][MAP_W];

static uint32_t mhash(int x, int y)
{
    uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u + 0x51A7u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

int world_zone(int tx, int ty)
{
    if (tx >= 20 && tx <= 28 && ty >= 20 && ty <= 28) return Z_CAMP;
    if (tx < 24 && ty < 24) return Z_MEADOW;
    if (tx >= 24 && ty < 24) return Z_EMBER;
    if (tx < 24 && ty >= 24) return Z_LAGOON;
    return Z_STAR;
}

void world_init(void)
{
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            if (x == 0 || y == 0 || x == MAP_W - 1 || y == MAP_H - 1) {
                world_tiles[y][x] = (x >= 24 && y < 24) ? WT_ROCK : WT_TREE;
                continue;
            }
            int z = world_zone(x, y);
            uint32_t h = mhash(x, y);
            uint8_t t = WT_GRASS;
            if (z == Z_CAMP) {
                /* Lush sunny flowering forest glade around the cozy central Camp clearing! */
                t = WT_GRASS;
            } else if (z == Z_MEADOW) {
                t = WT_GRASS;
                if ((h & 31) < 10) t = WT_TALL;
                else if ((h & 31) == 15) t = WT_TREE;
            } else if (z == Z_EMBER) {
                t = WT_ASH;
                if ((h & 31) < 9) t = WT_EMBERGRASS;
                else if ((h & 63) == 10) t = WT_ROCK;
                else if ((h & 127) == 5) t = WT_LAVA;
            } else if (z == Z_LAGOON) {
                t = WT_SAND;
                if ((h & 31) < 9) t = WT_TIDEGRASS;
                else if ((h & 63) == 11) t = WT_WATER;
            } else {
                t = WT_STAR;
                if ((h & 31) < 9) t = WT_STARGRASS;
                else if ((h & 63) == 12) t = WT_TREE;
            }
            world_tiles[y][x] = t;
        }
    }

    /* Roads from Sanctuary Camp to all 4 biomes & NPC arenas */
    for (int i = 6; i <= 41; i++) {
        world_tiles[24][i] = WT_ROAD;
        world_tiles[i][24] = WT_ROAD;
    }
    for (int x = 12; x <= 24; x++) { world_tiles[12][x] = WT_ROAD; world_tiles[36][x] = WT_ROAD; }
    for (int x = 24; x <= 36; x++) { world_tiles[12][x] = WT_ROAD; world_tiles[36][x] = WT_ROAD; }
    for (int y = 12; y <= 24; y++) { world_tiles[y][12] = WT_ROAD; world_tiles[y][36] = WT_ROAD; }
    for (int y = 24; y <= 36; y++) { world_tiles[y][12] = WT_ROAD; world_tiles[y][36] = WT_ROAD; }

    /* Cozy Sunny Forest Clearing Camp: compact stepping-stone patio surrounded by lush green lawn & flower lamps! */
    for (int y = 22; y <= 26; y++)
        for (int x = 22; x <= 26; x++)
            world_tiles[y][x] = WT_PLAZA;
    /* Cozy corner shade trees framing the sunny glade (leaving all roads & paths completely open!) */
    world_tiles[20][20] = WT_TREE; world_tiles[20][28] = WT_TREE;
    world_tiles[28][20] = WT_TREE; world_tiles[28][28] = WT_TREE;
    world_tiles[21][21] = WT_LANTERN; world_tiles[21][27] = WT_LANTERN;
    world_tiles[27][21] = WT_LANTERN; world_tiles[27][27] = WT_LANTERN;
    world_tiles[22][24] = WT_SHRINE;
    world_tiles[22][26] = WT_SIGN;   /* Wooden sign: "GO EXPLORE! CATCH ALL 64!" */

    for (int i = 0; i < NPC_CNT; i++) {
        int nx = NPCS[i].x, ny = NPCS[i].y;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                world_tiles[ny + dy][nx + dx] = WT_PLAZA;
    }

    /* Lush wild-grass habitats right outside all 4 exits of Camp Glade (preserving trees & flower lamps!) */
    for (int y = 18; y <= 21; y++)
        for (int x = 18; x <= 21; x++) {
            uint8_t cur = world_tiles[y][x];
            if (cur != WT_ROAD && cur != WT_PLAZA && cur != WT_TREE && cur != WT_LANTERN) world_tiles[y][x] = WT_TALL;
        }
    for (int y = 18; y <= 21; y++)
        for (int x = 27; x <= 30; x++) {
            uint8_t cur = world_tiles[y][x];
            if (cur != WT_ROAD && cur != WT_PLAZA && cur != WT_TREE && cur != WT_LANTERN) world_tiles[y][x] = WT_EMBERGRASS;
        }
    for (int y = 27; y <= 30; y++)
        for (int x = 18; x <= 21; x++) {
            uint8_t cur = world_tiles[y][x];
            if (cur != WT_ROAD && cur != WT_PLAZA && cur != WT_TREE && cur != WT_LANTERN) world_tiles[y][x] = WT_TIDEGRASS;
        }
    for (int y = 27; y <= 30; y++)
        for (int x = 27; x <= 30; x++) {
            uint8_t cur = world_tiles[y][x];
            if (cur != WT_ROAD && cur != WT_PLAZA && cur != WT_TREE && cur != WT_LANTERN) world_tiles[y][x] = WT_STARGRASS;
        }
    for (int i = 19; i <= 20; i++) {
        world_tiles[23][i] = WT_TALL;          world_tiles[25][i] = WT_TIDEGRASS;
        world_tiles[23][48 - i] = WT_EMBERGRASS; world_tiles[25][48 - i] = WT_STARGRASS;
        world_tiles[i][23] = WT_TALL;          world_tiles[i][25] = WT_EMBERGRASS;
        world_tiles[48 - i][23] = WT_TIDEGRASS;  world_tiles[48 - i][25] = WT_STARGRASS;
    }
}

uint8_t world_tile(int tx, int ty)
{
    if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return WT_TREE;
    return world_tiles[ty][tx];
}

bool world_walkable(int tx, int ty)
{
    uint8_t t = world_tile(tx, ty);
    return t != WT_WATER && t != WT_LAVA && t != WT_TREE && t != WT_ROCK &&
           t != WT_SHRINE && t != WT_SIGN && t != WT_LANTERN;
}

bool world_is_wild(uint8_t t)
{
    return t == WT_TALL || t == WT_EMBERGRASS || t == WT_TIDEGRASS || t == WT_STARGRASS;
}

int world_npc_at(int tx, int ty)
{
    for (int i = 0; i < NPC_CNT; i++)
        if (NPCS[i].x == tx && NPCS[i].y == ty) return i;
    return -1;
}

void world_roll_wild(int z, uint8_t *sp, uint8_t *lv)
{
    if (z < Z_MEADOW || z > Z_STAR) z = Z_MEADOW;

    /* Roll rarity tier: Common 54%, Uncommon 28%, Rare 13%, Mythic 5% */
    int r = wrandi(100);
    uint8_t want_rar = (r < 54) ? RAR_COMMON : ((r < 82) ? RAR_UNCOM : ((r < 95) ? RAR_RARE : RAR_MYTHIC));

    /* Collect matching species from the 64-creature bit-packed ROM table */
    uint8_t pool[20];
    int n = 0;
    for (uint8_t i = 0; i < MON_SPECIES && n < 20; i++) {
        if (mon_sp_biome(i) == (uint8_t)z && mon_sp_rarity(i) == want_rar)
            pool[n++] = i;
    }
    if (n == 0) {
        for (uint8_t i = 0; i < MON_SPECIES && n < 20; i++)
            if (mon_sp_biome(i) == (uint8_t)z) pool[n++] = i;
    }
    *sp = (n > 0) ? pool[wrandi(n)] : 0;

    static const uint8_t BASE_LV[Z_COUNT] = { 2, 2, 5, 8, 11 };
    *lv = (uint8_t)(BASE_LV[z] + wrandi(3) + (want_rar == RAR_MYTHIC ? 2 : 0));
}
