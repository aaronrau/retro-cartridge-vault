// Crypt Rush handcrafted multi-room fast-paced dungeon generator for 4 themed floors + Endless Delve.
#include "dungeon.h"

#include <string.h>

static const char *FLOOR_NAMES[MAX_FLOORS] = {
    "1: SUNKEN CRYPT",
    "2: FUNGAL CATACOMB",
    "3: MAGMA FOUNDRY",
    "4: LICH CITADEL",
};

static const char *BOSS_NAMES[4] = {
    "BONE WARDEN",
    "SPORE HYDRA",
    "FORGE TITAN",
    "ARCH-LICH",
};

const char *dungeon_floor_name(int floor)
{
    return FLOOR_NAMES[floor % MAX_FLOORS];
}

const char *dungeon_boss_name(uint8_t kind)
{
    return BOSS_NAMES[kind < 4 ? kind : 0];
}

bool dungeon_is_solid(uint8_t tile)
{
    return tile == T_WALL || tile == T_TORCH_WALL || tile == T_CRACKED || tile == T_DOOR || tile == T_BARREL;
}

static void fill_area(int x0, int y0, int x1, int y1, uint8_t t)
{
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= MAP_H) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= MAP_W) continue;
            G.tiles[y][x] = t;
        }
    }
}

static void carve_room(int x0, int y0, int x1, int y1)
{
    fill_area(x0, y0, x1, y1, T_FLOOR);
}

static void add_spawner(int tx, int ty, uint8_t kind, int floor)
{
    for (int i = 0; i < MAX_SPAWNERS; i++) {
        if (!G.spawners[i].active) {
            spawner_t *s = &G.spawners[i];
            memset(s, 0, sizeof(*s));
            s->active = true;
            s->tx = (uint8_t)tx;
            s->ty = (uint8_t)ty;
            s->x = (tx + 0.5f) * TILE_PX;
            s->y = (ty + 0.5f) * TILE_PX;
            s->kind = kind;
            s->max_hp = 55 + floor * 24;
            s->hp = s->max_hp;
            s->spawn_t = 1.2f + (float)(i % 3) * 0.8f;
            G.tiles[ty][tx] = T_FLOOR;
            return;
        }
    }
}

static void place_torches(void)
{
    for (int y = 1; y < MAP_H - 1; y++) {
        for (int x = 1; x < MAP_W - 1; x++) {
            if (G.tiles[y][x] == T_WALL && G.tiles[y + 1][x] == T_FLOOR) {
                if (((x * 7 + y * 13) % 9) == 0) G.tiles[y][x] = T_TORCH_WALL;
            }
        }
    }
}

void dungeon_generate(int floor, uint32_t seed)
{
    (void)seed;
    G.floor = floor;
    G.theme = (uint8_t)(floor % MAX_FLOORS);
    G.keys = 0;
    G.spike_t = 0;
    G.spikes_up = false;

    memset(G.tiles, T_WALL, sizeof(G.tiles));
    memset(G.explored, 0, sizeof(G.explored));
    memset(G.spawners, 0, sizeof(G.spawners));
    memset(G.enemies, 0, sizeof(G.enemies));
    memset(G.projs, 0, sizeof(G.projs));
    memset(G.fx, 0, sizeof(G.fx));
    memset(&G.boss, 0, sizeof(G.boss));

    /* Every floor has 6 interconnected classic arcade dungeon wings:
     *   - Bottom-left: Hero Spawn Antechamber (safe start + starter chest on Floor 1!)
     *   - West Wing:   Key Chamber + Spawners + Explosive Barrels
     *   - Center Hall: Crossroads Hub + Spawner Gauntlet + Roast Food
     *   - East Vault:  Locked Iron Door -> Gold Treasure Chests + Potions!
     *   - North-West:  Secret Cracked Wall -> Bonus Treasure Chest!
     *   - Top-Right:   Grand Boss Sanctum + Exit Stairs (unlocks when Boss falls!) */

    /* 1. Hero Spawn Antechamber (bottom-left: x=2..7, y=20..25) */
    carve_room(2, 20, 7, 25);

    /* 2. Center Crossroads Hub (x=10..17, y=12..18) */
    carve_room(10, 12, 17, 18);

    /* 3. West Spawner & Key Wing (x=2..7, y=10..16) */
    carve_room(2, 10, 7, 16);

    /* 4. North-West Secret Vault (x=2..7, y=2..6) */
    carve_room(2, 2, 7, 6);

    /* 5. East Locked Treasure Vault (x=20..25, y=18..25) */
    carve_room(20, 18, 25, 25);

    /* 6. Grand Boss Sanctum (top-right: x=14..25, y=2..9) */
    carve_room(14, 2, 25, 9);

    /* Corridors connecting rooms (2 tiles wide so fast-paced movement + 2P Co-Op never jams!) */
    carve_room(7, 22, 13, 23);  /* Spawn -> south-center bend */
    carve_room(12, 18, 13, 23); /* south-center -> Center Hub */
    carve_room(4, 16, 5, 20);   /* Spawn -> West Wing */
    carve_room(7, 13, 10, 14);  /* West Wing -> Center Hub */
    carve_room(4, 6, 5, 10);    /* West Wing -> NW Secret Vault */
    carve_room(17, 15, 22, 16); /* Center Hub -> East corridor */
    carve_room(21, 16, 22, 18); /* East corridor -> Locked Vault door */
    carve_room(16, 9, 17, 12);  /* Center Hub -> Boss Sanctum entrance */
    carve_room(7, 4, 14, 5);    /* NW Vault -> Boss Sanctum flank shortcut */

    /* Floor-specific architectural pillars & hazards */
    if (G.theme == 0) {
        /* Floor 1: Sunken Crypt — classic stone pillars & early chest reward! */
        G.tiles[14][13] = T_WALL; G.tiles[14][14] = T_WALL;
        G.tiles[16][13] = T_WALL; G.tiles[16][14] = T_WALL;
        G.tiles[21][6]  = T_CHEST;      /* quick early chest right outside spawn! */
        G.tiles[12][3]  = T_KEY;        /* key in West Wing */
        G.tiles[15][16] = T_FOOD;       /* roast feast in Center Hub */
        G.tiles[22][22] = T_GOLD_CHEST; /* locked vault rare loot! */
        G.tiles[23][24] = T_POTION;
        G.tiles[20][24] = T_GOLD;
        G.tiles[3][3]   = T_CHEST;      /* NW vault loot */
        G.tiles[5][6]   = T_GOLD;
        G.tiles[13][11] = T_BARREL;
        G.tiles[11][5]  = T_BARREL;
        G.tiles[7][18]  = T_BARREL;
        G.tiles[8][16]  = T_SPIKES;
        G.tiles[8][17]  = T_SPIKES;
    } else if (G.theme == 1) {
        /* Floor 2: Fungal Catacomb — toxic moss pools & flanking tunnels */
        carve_room(10, 20, 17, 25);     /* extra southern spore garden */
        G.tiles[22][13] = T_LAVA; G.tiles[22][14] = T_LAVA;
        G.tiles[15][13] = T_SPIKES; G.tiles[15][14] = T_SPIKES;
        G.tiles[24][16] = T_CHEST;
        G.tiles[11][3]  = T_KEY;
        G.tiles[13][16] = T_FOOD;
        G.tiles[22][23] = T_GOLD_CHEST;
        G.tiles[24][21] = T_CHEST;
        G.tiles[20][24] = T_POTION;
        G.tiles[3][4]   = T_GOLD_CHEST;
        G.tiles[13][11] = T_BARREL;
        G.tiles[14][6]  = T_BARREL;
        G.tiles[6][22]  = T_BARREL;
    } else if (G.theme == 2) {
        /* Floor 3: Magma Foundry — lava channels & explosive keg clusters */
        G.tiles[14][11] = T_LAVA; G.tiles[14][16] = T_LAVA;
        G.tiles[17][11] = T_LAVA; G.tiles[17][16] = T_LAVA;
        G.tiles[5][15]  = T_LAVA; G.tiles[5][24]  = T_LAVA;
        G.tiles[22][6]  = T_POTION;
        G.tiles[11][3]  = T_KEY;
        G.tiles[12][13] = T_FOOD;
        G.tiles[22][22] = T_GOLD_CHEST;
        G.tiles[24][24] = T_GOLD_CHEST;
        G.tiles[20][21] = T_FOOD;
        G.tiles[3][3]   = T_CHEST;
        G.tiles[15][13] = T_BARREL;
        G.tiles[15][14] = T_BARREL;
        G.tiles[12][6]  = T_BARREL;
        G.tiles[6][18]  = T_BARREL;
    } else {
        /* Floor 4: Lich Citadel — obsidian sanctum with twin vaults */
        G.tiles[13][12] = T_SPIKES; G.tiles[13][15] = T_SPIKES;
        G.tiles[17][12] = T_SPIKES; G.tiles[17][15] = T_SPIKES;
        G.tiles[21][6]  = T_POTION;
        G.tiles[11][3]  = T_KEY;
        G.tiles[15][14] = T_FOOD;
        G.tiles[22][22] = T_GOLD_CHEST;
        G.tiles[24][23] = T_GOLD_CHEST;
        G.tiles[20][24] = T_POTION;
        G.tiles[3][3]   = T_GOLD_CHEST;
        G.tiles[4][6]   = T_FOOD;
        G.tiles[14][10] = T_BARREL;
        G.tiles[7][22]  = T_BARREL;
    }

    /* Locked Iron Vault Door guarding East Treasure Vault */
    G.tiles[18][21] = T_DOOR;
    G.tiles[18][22] = T_DOOR;

    /* Cracked Secret Wall guarding NW Vault shortcut */
    G.tiles[8][4] = T_CRACKED;
    G.tiles[8][5] = T_CRACKED;

    /* Extra gold pickups & healing food along corridors */
    G.tiles[22][10] = T_GOLD;
    G.tiles[13][8]  = T_GOLD;
    G.tiles[4][10]  = T_GOLD;
    G.tiles[9][15]  = T_FOOD;

    /* Exit Stairs in top-right corner of Boss Sanctum (sealed until Boss dies!) */
    G.tiles[3][24] = T_EXIT_LOCKED;

    /* Place Monster Spawners tailored to the floor */
    if (G.theme == 0) {
        add_spawner(3, 14, EN_GOBLIN, floor);
        add_spawner(6, 11, EN_SKELETON, floor);
        add_spawner(12, 13, EN_GOBLIN, floor);
        add_spawner(16, 17, EN_SLIME, floor);
        add_spawner(6, 3, EN_SKELETON, floor);
    } else if (G.theme == 1) {
        add_spawner(3, 14, EN_SLIME, floor);
        add_spawner(6, 11, EN_WRAITH, floor);
        add_spawner(11, 13, EN_SLIME, floor);
        add_spawner(16, 17, EN_SKELETON, floor);
        add_spawner(15, 23, EN_GOBLIN, floor);
        add_spawner(6, 3, EN_WRAITH, floor);
    } else if (G.theme == 2) {
        add_spawner(3, 14, EN_GOBLIN, floor);
        add_spawner(6, 11, EN_GOLEM, floor);
        add_spawner(12, 13, EN_WRAITH, floor);
        add_spawner(16, 17, EN_GOLEM, floor);
        add_spawner(6, 3, EN_SKELETON, floor);
        add_spawner(19, 15, EN_GOBLIN, floor);
    } else {
        add_spawner(3, 14, EN_SKELETON, floor);
        add_spawner(6, 11, EN_DARK_KNIGHT, floor);
        add_spawner(11, 13, EN_WRAITH, floor);
        add_spawner(16, 17, EN_DARK_KNIGHT, floor);
        add_spawner(6, 3, EN_GOLEM, floor);
        add_spawner(19, 15, EN_WRAITH, floor);
    }

    place_torches();

    /* Spawn the Floor Boss in the Grand Sanctum (x=20, y=5) */
    G.boss.active = true;
    G.boss.awake  = false;
    G.boss.dead   = false;
    G.boss.kind   = (uint8_t)(floor % 4);
    G.boss.home_x = 20.5f * TILE_PX;
    G.boss.home_y = 5.5f * TILE_PX;
    G.boss.x      = G.boss.home_x;
    G.boss.y      = G.boss.home_y;
    int scale_hp  = 460 + floor * 210;
    if (G.mp_active) scale_hp = (int)(scale_hp * 1.45f); /* Co-Op boss HP scales cleanly! */
    G.boss.max_hp = scale_hp;
    G.boss.hp     = scale_hp;
    G.boss.atk_t  = 1.2f;
    G.boss_hp_shown = scale_hp;

    /* Place P0 & P1 cleanly inside Spawn Antechamber */
    G.p[0].active = true;
    G.p[0].alive  = true;
    G.p[0].x      = 4.0f * TILE_PX;
    G.p[0].y      = 22.5f * TILE_PX;
    G.p[0].fx     = 1.0f;
    G.p[0].fy     = 0.0f;
    G.p[0].invuln_t = 1.0f;
    G.p[0].revive_t = 0;

    if (G.mp_active) {
        G.p[1].active = true;
        G.p[1].alive  = true;
        G.p[1].x      = 5.5f * TILE_PX;
        G.p[1].y      = 23.0f * TILE_PX;
        G.p[1].fx     = 1.0f;
        G.p[1].fy     = 0.0f;
        G.p[1].revive_t = 0;
    } else {
        G.p[1].active = false;
    }

    G.cam_x = G.p[0].x;
    G.cam_y = G.p[0].y;
}
