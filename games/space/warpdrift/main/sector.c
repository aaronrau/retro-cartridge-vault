// Warp Drift FTL-inspired branching star sector map & pursuing Red Armada wave.
#include "game_int.h"

#include <stdio.h>
#include <string.h>

static const char *SECTOR_NAMES[MAX_SECTORS] = {
    "1: ORION BELT",
    "2: ION NEBULA",
    "3: GRAVITY RIFT",
    "4: TITAN REACH",
    "5: VOID CITADEL",
};

const char *sector_name(int sec)
{
    if (sec < 0) sec = 0;
    if (sec >= MAX_SECTORS) sec = MAX_SECTORS - 1;
    return SECTOR_NAMES[sec];
}

const char *beacon_label(uint8_t kind)
{
    switch (kind) {
    case BCN_START:     return "START";
    case BCN_COMBAT:    return "RAIDER";
    case BCN_ASTEROIDS: return "BELT";
    case BCN_NEBULA:    return "NEBULA";
    case BCN_SHOP:      return "OUTPOST";
    case BCN_BOSS:      return "EXIT BOSS";
    default:            return "BEACON";
    }
}

/* 9 beacon nodes arranged neatly inside the round 155x155 dial (r <= 62 from (77,77)):
 *   Col 0 (Start):   0
 *   Col 1 (Early):   1 (top), 2 (bot)
 *   Col 2 (Mid):     3 (top), 4 (mid), 5 (bot)
 *   Col 3 (Late):    6 (top), 7 (bot)
 *   Col 4 (Boss):    8 (Exit Warp Gate)
 */
static const uint8_t NODE_X[MAX_BEACONS] = { 24,  48,  48,  77,  77,  77, 106, 106, 131 };
static const uint8_t NODE_Y[MAX_BEACONS] = { 74,  52,  96,  42,  74, 106,  52,  96,  74 };

static const uint8_t NODE_LINKS[MAX_BEACONS][3] = {
    { 1, 2, 0xFF }, /* 0 -> 1, 2 */
    { 3, 4, 0xFF }, /* 1 -> 3, 4 */
    { 4, 5, 0xFF }, /* 2 -> 4, 5 */
    { 6, 4, 0xFF }, /* 3 -> 6, 4 */
    { 6, 7, 0xFF }, /* 4 -> 6, 7 */
    { 7, 4, 0xFF }, /* 5 -> 7, 4 */
    { 8, 7, 0xFF }, /* 6 -> 8, 7 */
    { 8, 6, 0xFF }, /* 7 -> 8, 6 */
    { 0xFF, 0xFF, 0xFF }, /* 8 = Exit Boss */
};

void sector_generate(int sec)
{
    W.sector = sec;
    memset(W.beacons, 0, sizeof(W.beacons));

    /* Guarantee beacons 1 & 2 are action encounters; Shop/Nebula/More appear in columns 2..3! */
    uint8_t early_pool[2] = { BCN_COMBAT, BCN_ASTEROIDS };
    if (wd_rand() & 1) { early_pool[0] = BCN_ASTEROIDS; early_pool[1] = BCN_COMBAT; }

    uint8_t mid_pool[5] = {
        BCN_SHOP, BCN_NEBULA, BCN_COMBAT, BCN_ASTEROIDS,
        (sec == 1) ? BCN_NEBULA : BCN_COMBAT
    };
    for (int i = 4; i > 0; i--) {
        int j = (int)(wd_rand() % (uint32_t)(i + 1));
        uint8_t tmp = mid_pool[i];
        mid_pool[i] = mid_pool[j];
        mid_pool[j] = tmp;
    }

    for (int i = 0; i < MAX_BEACONS; i++) {
        beacon_t *b = &W.beacons[i];
        int jx = (i == 0 || i == 8) ? 0 : (int)(wd_rand() % 7) - 3;
        int jy = (i == 0 || i == 8) ? 0 : (int)(wd_rand() % 7) - 3;
        b->x = (uint8_t)(NODE_X[i] + jx);
        b->y = (uint8_t)(NODE_Y[i] + jy);
        for (int k = 0; k < 3; k++) b->links[k] = NODE_LINKS[i][k];
        b->visited = (i == 0);
        b->cleared = (i == 0);
        if (i == 0)      b->kind = BCN_START;
        else if (i == 8) b->kind = BCN_BOSS;
        else if (i <= 2) b->kind = early_pool[i - 1];
        else             b->kind = mid_pool[i - 3];
    }

    W.cur_bcn = 0;
    W.sel_bcn = 1;
    W.armada_x = 8.0f; /* Red Armada sweeps left-to-right across the dial! */
}

bool sector_can_jump(int from_idx, int to_idx)
{
    if (from_idx < 0 || from_idx >= MAX_BEACONS) return false;
    if (to_idx < 0 || to_idx >= MAX_BEACONS || to_idx == from_idx) return false;
    for (int k = 0; k < 3; k++) {
        if (W.beacons[from_idx].links[k] == (uint8_t)to_idx) return true;
    }
    /* Allow jumping back to an already-linked reverse node if visited */
    for (int k = 0; k < 3; k++) {
        if (W.beacons[to_idx].links[k] == (uint8_t)from_idx) return true;
    }
    return false;
}

void sector_enter_beacon(int bcn_idx)
{
    if (bcn_idx < 0 || bcn_idx >= MAX_BEACONS) return;
    beacon_t *b = &W.beacons[bcn_idx];
    W.cur_bcn = bcn_idx;
    b->visited = true;

    /* Advance the Red Armada pursuit wave (Ion Nebulae slow pursuit in half!) */
    float step = (b->kind == BCN_NEBULA) ? 11.0f : (18.0f + W.sector * 1.4f);
    W.armada_x += step;
    bool armada_ambush = (b->kind != BCN_BOSS && b->kind != BCN_START &&
                          W.armada_x >= (float)b->x - 2.0f);

    /* Auto-select next forward beacon for quick 1-tap progression */
    W.sel_bcn = -1;
    for (int k = 0; k < 3; k++) {
        uint8_t nxt = b->links[k];
        if (nxt < MAX_BEACONS) { W.sel_bcn = nxt; break; }
    }

    wd_sfx(SFX_WARP);

    if (b->kind == BCN_SHOP && !armada_ambush) {
        b->cleared = true;
        W.mode = MODE_SHOP;
        W.mode_t = 0.0f;
        wd_set_bgm(BGM_SPACE);
        wd_banner("ORBITAL OUTPOST", "SPEND SCRAP TO UPGRADE", P_GOLD, 2.0f);
        return;
    }

    play_setup_encounter((beacon_kind_t)b->kind, armada_ambush);
    W.mode = MODE_PLAY;
    W.mode_t = 0.0f;
    W.gyro_need_zero = true;
}
