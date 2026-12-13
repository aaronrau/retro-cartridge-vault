// Monster Vale bit-packed 64-creature ROM table, bitmask type chart, 32-bit save codec,
// and low-RAM procedural 16x16 sprite synthesizer (4-slot LRU cache = 1 KB RAM).
#include "mons.h"
#include "gfx.h"
#include "mon_art.h"
#include "world.h"
#include <stdio.h>
#include <string.h>

const char *const EL_NAMES[EL_COUNT] = {
    "FIRE", "WATER", "LEAF", "BOLT", "STONE", "SHAD"
};

const char *const EL_SHORT[EL_COUNT] = {
    "FIR", "WTR", "LEF", "BLT", "STN", "SHD"
};

const uint8_t EL_COLORS[EL_COUNT] = {
    P_FIRE, P_AQUA, P_LEAF, P_BOLT, P_STONE, P_SHAD
};

const char *const RAR_NAMES[4] = {
    "COM", "UNC", "RARE", "MYTH"
};

/* Bitmask Strength & Weakness Table (12 bytes total ROM — single source of truth for combat & Dex!) */
#define B_F (1u << EL_FIRE)
#define B_W (1u << EL_WATER)
#define B_L (1u << EL_LEAF)
#define B_B (1u << EL_BOLT)
#define B_T (1u << EL_STONE)
#define B_S (1u << EL_SHADOW)

const uint8_t ELEM_STRONG_MASK[EL_COUNT] = {
    [EL_FIRE]   = B_L | B_S,
    [EL_WATER]  = B_F | B_T,
    [EL_LEAF]   = B_W | B_T,
    [EL_BOLT]   = B_W | B_S,
    [EL_STONE]  = B_F | B_B,
    [EL_SHADOW] = B_L | B_S,
};

const uint8_t ELEM_WEAK_MASK[EL_COUNT] = {
    [EL_FIRE]   = B_W | B_T,
    [EL_WATER]  = B_L | B_B,
    [EL_LEAF]   = B_F | B_S,
    [EL_BOLT]   = B_L | B_T,
    [EL_STONE]  = B_W | B_L,
    [EL_SHADOW] = B_F | B_B,
};

/* Bit-packer macro for compile-time ROM table (zero runtime init cost!) */
#define PACK_SP(el, rar, bio, shp, trt, hp, atk, def, spd) ( \
    ((uint32_t)(el)  & 7u)        | \
    (((uint32_t)(rar) & 3u)  << 3)| \
    (((uint32_t)(bio) & 7u)  << 5)| \
    (((uint32_t)(shp) & 15u) << 8)| \
    (((uint32_t)(trt) & 15u) << 12)| \
    (((uint32_t)(((hp)  - 18) / 2) & 31u) << 16)| \
    (((uint32_t)(((atk) - 10) / 2) & 15u) << 21)| \
    (((uint32_t)(((def) - 8)  / 2) & 15u) << 25)| \
    (((uint32_t)(((spd) - 8)  / 3) & 7u)  << 29))

/* 16 Body Shapes (0..15):
 *  0=Fox, 1=Axolotl, 2=Dino, 3=Bird, 4=Golem, 5=Phantom, 6=Drake, 7=Serpent,
 *  8=Stag, 9=Wolf, 10=Rhino, 11=Owl, 12=Slime, 13=Crab, 14=Moth, 15=Knight
 * 16 Visual Traits (0..15):
 *  0=FlameTail, 1=Gills, 2=Sprout, 3=SparkWing, 4=GoldCore, 5=Wisps, 6=Horns, 7=Crown,
 *  8=Antlers, 9=Mane, 10=CrystalHorn, 11=MoonHalo, 12=Shell, 13=Claws, 14=TwinTail, 15=StarCape
 */
const mon_rom_t MON_ROM[MON_SPECIES] = {
    /* --- #01..#12: Iconic Starters & Core Classics --- */
    { "PYROKIT",  PACK_SP(EL_FIRE,   RAR_COMMON, Z_MEADOW, 0,  0, 24, 16, 12, 14) }, /* 00 Starter */
    { "DEWFIN",   PACK_SP(EL_WATER,  RAR_COMMON, Z_LAGOON, 1,  1, 26, 14, 14, 11) }, /* 01 Starter */
    { "MOSSKIN",  PACK_SP(EL_LEAF,   RAR_COMMON, Z_MEADOW, 2,  2, 28, 14, 14, 11) }, /* 02 Starter */
    { "ZAPWING",  PACK_SP(EL_BOLT,   RAR_COMMON, Z_MEADOW, 3,  3, 22, 16, 10, 17) }, /* 03 */
    { "PEBBLEK",  PACK_SP(EL_STONE,  RAR_COMMON, Z_EMBER,  4,  4, 30, 14, 16,  8) }, /* 04 */
    { "GLOOMIE",  PACK_SP(EL_SHADOW, RAR_COMMON, Z_STAR,   5,  5, 24, 16, 12, 14) }, /* 05 */
    { "CINDRAKE", PACK_SP(EL_FIRE,   RAR_RARE,   Z_EMBER,  6,  6, 34, 22, 16, 17) }, /* 06 */
    { "CORALIS",  PACK_SP(EL_WATER,  RAR_RARE,   Z_LAGOON, 7,  7, 36, 18, 18, 14) }, /* 07 */
    { "THORNELK", PACK_SP(EL_LEAF,   RAR_RARE,   Z_MEADOW, 8,  8, 38, 18, 18, 14) }, /* 08 */
    { "VOLTFOX",  PACK_SP(EL_BOLT,   RAR_RARE,   Z_STAR,   9,  9, 30, 22, 14, 23) }, /* 09 */
    { "CRAGHORN", PACK_SP(EL_STONE,  RAR_RARE,   Z_EMBER, 10, 10, 42, 20, 22, 11) }, /* 10 */
    { "UMBRALYN", PACK_SP(EL_SHADOW, RAR_RARE,   Z_STAR,  11, 11, 32, 22, 16, 20) }, /* 11 */

    /* --- #13..#24: NW Meadow Ecosystem (Leaf / Bolt / Fire / Stone) --- */
    { "DEWBLOB",  PACK_SP(EL_LEAF,   RAR_COMMON, Z_MEADOW,12,  2, 26, 12, 14,  8) }, /* 12 */
    { "SUNMOTH",  PACK_SP(EL_LEAF,   RAR_COMMON, Z_MEADOW,14,  3, 22, 16, 10, 17) }, /* 13 */
    { "BARKPUP",  PACK_SP(EL_LEAF,   RAR_COMMON, Z_MEADOW, 9,  2, 28, 14, 14, 14) }, /* 14 */
    { "BUZZBEE",  PACK_SP(EL_BOLT,   RAR_COMMON, Z_MEADOW,14, 14, 20, 16, 10, 20) }, /* 15 */
    { "CLODBUG",  PACK_SP(EL_STONE,  RAR_COMMON, Z_MEADOW,13, 12, 30, 14, 18,  8) }, /* 16 */
    { "FERNFOX",  PACK_SP(EL_LEAF,   RAR_UNCOM,  Z_MEADOW, 0,  2, 30, 16, 14, 17) }, /* 17 */
    { "SPARKIT",  PACK_SP(EL_BOLT,   RAR_UNCOM,  Z_MEADOW, 0, 14, 26, 18, 12, 20) }, /* 18 */
    { "BRIAROW",  PACK_SP(EL_LEAF,   RAR_UNCOM,  Z_MEADOW,11,  8, 32, 16, 16, 14) }, /* 19 */
    { "FLINTAG",  PACK_SP(EL_STONE,  RAR_UNCOM,  Z_MEADOW, 8,  6, 34, 18, 18, 11) }, /* 20 */
    { "BLOOMER",  PACK_SP(EL_LEAF,   RAR_UNCOM,  Z_MEADOW, 7,  7, 34, 16, 18, 11) }, /* 21 */
    { "GALEOWL",  PACK_SP(EL_BOLT,   RAR_RARE,   Z_MEADOW,11,  3, 32, 20, 14, 23) }, /* 22 */
    { "SYLVAREX", PACK_SP(EL_LEAF,   RAR_MYTHIC, Z_MEADOW, 6,  8, 48, 24, 24, 17) }, /* 23 Mythic! */

    /* --- #25..#37: NE Ember Ridge Ecosystem (Fire / Stone / Shadow) --- */
    { "ASHBLOB",  PACK_SP(EL_FIRE,   RAR_COMMON, Z_EMBER, 12,  0, 26, 16, 12, 11) }, /* 24 */
    { "CINDIMP",  PACK_SP(EL_FIRE,   RAR_COMMON, Z_EMBER,  5,  6, 24, 18, 10, 17) }, /* 25 */
    { "LAVACRAB", PACK_SP(EL_FIRE,   RAR_COMMON, Z_EMBER, 13, 13, 30, 16, 16, 11) }, /* 26 */
    { "SLAGPUP",  PACK_SP(EL_STONE,  RAR_COMMON, Z_EMBER,  9,  4, 32, 16, 18, 11) }, /* 27 */
    { "SOOTMOTH", PACK_SP(EL_SHADOW, RAR_COMMON, Z_EMBER, 14,  5, 24, 18, 12, 17) }, /* 28 */
    { "FLAREBD",  PACK_SP(EL_FIRE,   RAR_UNCOM,  Z_EMBER,  3,  0, 28, 20, 12, 20) }, /* 29 */
    { "MAGMAOX",  PACK_SP(EL_FIRE,   RAR_UNCOM,  Z_EMBER, 10,  6, 36, 20, 18, 11) }, /* 30 */
    { "BASALTK",  PACK_SP(EL_STONE,  RAR_UNCOM,  Z_EMBER, 15,  4, 38, 18, 22,  8) }, /* 31 */
    { "EMBRFOX",  PACK_SP(EL_FIRE,   RAR_UNCOM,  Z_EMBER,  0,  9, 30, 20, 14, 20) }, /* 32 */
    { "COALWYR",  PACK_SP(EL_FIRE,   RAR_RARE,   Z_EMBER,  7,  6, 36, 22, 18, 17) }, /* 33 */
    { "IRONKNT",  PACK_SP(EL_STONE,  RAR_RARE,   Z_EMBER, 15,  7, 42, 22, 24, 11) }, /* 34 */
    { "PYROOWL",  PACK_SP(EL_FIRE,   RAR_RARE,   Z_EMBER, 11,  0, 34, 24, 16, 20) }, /* 35 */
    { "PYROLORD", PACK_SP(EL_FIRE,   RAR_MYTHIC, Z_EMBER,  6,  7, 46, 28, 22, 20) }, /* 36 Mythic! */

    /* --- #38..#50: SW Tide Lagoon Ecosystem (Water / Bolt / Stone / Leaf) --- */
    { "BUBBLIN",  PACK_SP(EL_WATER,  RAR_COMMON, Z_LAGOON,12,  1, 28, 14, 14, 11) }, /* 37 */
    { "PINCHY",   PACK_SP(EL_WATER,  RAR_COMMON, Z_LAGOON,13, 13, 30, 16, 16, 11) }, /* 38 */
    { "ZAPEEL",   PACK_SP(EL_BOLT,   RAR_COMMON, Z_LAGOON, 7,  3, 26, 18, 12, 20) }, /* 39 */
    { "KELPDIN",  PACK_SP(EL_LEAF,   RAR_COMMON, Z_LAGOON, 2,  1, 32, 16, 16, 11) }, /* 40 */
    { "SHELBIT",  PACK_SP(EL_STONE,  RAR_COMMON, Z_LAGOON,13, 12, 34, 14, 20,  8) }, /* 41 */
    { "SURFFOX",  PACK_SP(EL_WATER,  RAR_UNCOM,  Z_LAGOON, 0,  1, 32, 18, 16, 17) }, /* 42 */
    { "GULLZAP",  PACK_SP(EL_BOLT,   RAR_UNCOM,  Z_LAGOON, 3,  3, 28, 20, 12, 23) }, /* 43 */
    { "REEFBUG",  PACK_SP(EL_WATER,  RAR_UNCOM,  Z_LAGOON,14,  7, 32, 16, 18, 14) }, /* 44 */
    { "TORTOCK",  PACK_SP(EL_STONE,  RAR_UNCOM,  Z_LAGOON, 4, 12, 40, 16, 24,  8) }, /* 45 */
    { "AQUAKNT",  PACK_SP(EL_WATER,  RAR_RARE,   Z_LAGOON,15,  7, 40, 20, 22, 14) }, /* 46 */
    { "STORMDR",  PACK_SP(EL_BOLT,   RAR_RARE,   Z_LAGOON, 6,  3, 36, 24, 16, 23) }, /* 47 */
    { "FROSTAG",  PACK_SP(EL_WATER,  RAR_RARE,   Z_LAGOON, 8, 10, 42, 20, 20, 17) }, /* 48 */
    { "TIDALON",  PACK_SP(EL_WATER,  RAR_MYTHIC, Z_LAGOON, 6,  7, 52, 24, 26, 17) }, /* 49 Mythic! */

    /* --- #51..#64: SE Starlight Woods Ecosystem (Shadow / Bolt / All Apex!) --- */
    { "WISPLET",  PACK_SP(EL_SHADOW, RAR_COMMON, Z_STAR,  12,  5, 28, 18, 14, 17) }, /* 50 */
    { "DUSKFOX",  PACK_SP(EL_SHADOW, RAR_COMMON, Z_STAR,   0, 11, 30, 20, 14, 20) }, /* 51 */
    { "LUNAMTH",  PACK_SP(EL_SHADOW, RAR_COMMON, Z_STAR,  14, 11, 28, 20, 14, 20) }, /* 52 */
    { "STARPUP",  PACK_SP(EL_BOLT,   RAR_COMMON, Z_STAR,   9, 15, 30, 20, 14, 23) }, /* 53 */
    { "RUNEGOL",  PACK_SP(EL_STONE,  RAR_UNCOM,  Z_STAR,   4, 11, 42, 20, 24, 11) }, /* 54 */
    { "HEXCRAB",  PACK_SP(EL_SHADOW, RAR_UNCOM,  Z_STAR,  13,  5, 34, 22, 18, 14) }, /* 55 */
    { "NOVAIMP",  PACK_SP(EL_FIRE,   RAR_UNCOM,  Z_STAR,   5, 15, 32, 24, 14, 20) }, /* 56 */
    { "MISTSER",  PACK_SP(EL_WATER,  RAR_UNCOM,  Z_STAR,   7, 11, 38, 20, 20, 17) }, /* 57 */
    { "ELDERDN",  PACK_SP(EL_LEAF,   RAR_RARE,   Z_STAR,   2,  8, 44, 22, 22, 14) }, /* 58 */
    { "VOIDKNT",  PACK_SP(EL_SHADOW, RAR_RARE,   Z_STAR,  15, 15, 42, 26, 22, 17) }, /* 59 */
    { "SOLARBD",  PACK_SP(EL_FIRE,   RAR_RARE,   Z_STAR,   3,  7, 38, 26, 18, 23) }, /* 60 */
    { "THUNDRX",  PACK_SP(EL_BOLT,   RAR_MYTHIC, Z_STAR,  10,  3, 46, 28, 22, 26) }, /* 61 Mythic! */
    { "TITANOK",  PACK_SP(EL_STONE,  RAR_MYTHIC, Z_STAR,   4, 10, 56, 26, 30, 11) }, /* 62 Mythic! */
    { "ASTRALYX", PACK_SP(EL_SHADOW, RAR_MYTHIC, Z_STAR,   6, 11, 50, 30, 24, 26) }, /* 63 Mythic! */
};

_Static_assert(sizeof(MON_ROM) == MON_SPECIES * 13, "MON_ROM must remain tightly bit-packed!");

uint8_t art_player[3][16 * 16];
uint8_t art_player_walk[3][16 * 16];
uint8_t art_p2[3][16 * 16];
uint8_t art_npc[4][16 * 16];

/* 4-slot LRU Sprite Cache (4 KB RAM total for all 64 high-detail 32x32 creatures!) */
#define SPR_CACHE_N 4
static struct {
    int8_t sp;
    uint32_t age;
    uint8_t px[MON_SPR_SZ * MON_SPR_SZ];
} s_cache[SPR_CACHE_N];
static uint32_t s_cache_tick;

float elem_eff(uint8_t atk_el, uint8_t def_el)
{
    if (atk_el >= EL_COUNT || def_el >= EL_COUNT) return 1.0f;
    uint8_t bit = (uint8_t)(1u << def_el);
    if (ELEM_STRONG_MASK[atk_el] & bit) return 1.5f;
    if (ELEM_WEAK_MASK[atk_el] & bit)   return 0.65f;
    return 1.0f;
}

void elem_mask_str(uint8_t mask, char *out, int n)
{
    int o = 0;
    out[0] = '\0';
    for (int i = 0; i < EL_COUNT; i++) {
        if (mask & (1u << i)) {
            if (o > 0 && o + 1 < n) out[o++] = ' ';
            o += snprintf(out + o, (size_t)(n - o), "%s", EL_SHORT[i]);
        }
    }
    if (o == 0) snprintf(out, (size_t)n, "NONE");
}

int mon_max_hp(uint8_t sp, uint8_t lv)
{
    int base = mon_sp_base_hp(sp);
    if (lv < 1) lv = 1;
    return base + (int)lv * 5 + (base * (int)lv) / 8;
}

int mon_atk(uint8_t sp, uint8_t lv)
{
    int base = mon_sp_base_atk(sp);
    if (lv < 1) lv = 1;
    return base + (int)lv * 2 + (base * (int)lv) / 14;
}

int mon_def(uint8_t sp, uint8_t lv)
{
    int base = mon_sp_base_def(sp);
    if (lv < 1) lv = 1;
    return base + (int)lv * 2 + (base * (int)lv) / 15;
}

int mon_spd(uint8_t sp, uint8_t lv)
{
    int base = mon_sp_base_spd(sp);
    if (lv < 1) lv = 1;
    return base + (int)lv * 2 + (base * (int)lv) / 16;
}

uint16_t mon_xp_next(uint8_t lv)
{
    if (lv < 1) lv = 1;
    if (lv >= 30) return 8000;
    return (uint16_t)(28 + (uint16_t)lv * 18 + (uint16_t)lv * (uint16_t)lv * 3);
}

void mon_make(mon_t *m, uint8_t sp, uint8_t lv, bool won_pvp)
{
    memset(m, 0, sizeof(*m));
    if (sp >= MON_SPECIES) sp = 0;
    if (lv < 1) lv = 1;
    if (lv > 30) lv = 30;
    m->used = true;
    m->sp = sp;
    m->lv = lv;
    m->xp = 0;
    m->hp = (int16_t)mon_max_hp(sp, lv);
    m->won_pvp = won_pvp ? 1 : 0;
}

int mon_give_xp(mon_t *m, uint16_t xp)
{
    if (!m || !m->used || m->lv >= 30) return 0;
    int ups = 0;
    uint32_t cur = (uint32_t)m->xp + (uint32_t)xp;
    while (m->lv < 30) {
        uint16_t need = mon_xp_next(m->lv);
        if (cur < need) break;
        cur -= need;
        int old_max = mon_max_hp(m->sp, m->lv);
        m->lv++;
        int new_max = mon_max_hp(m->sp, m->lv);
        if (m->hp > 0) {
            m->hp = (int16_t)(m->hp + (new_max - old_max) + 4);
            if (m->hp > new_max) m->hp = (int16_t)new_max;
        }
        ups++;
    }
    m->xp = (m->lv >= 30) ? 0 : (uint16_t)(cur > 8191u ? 8191u : cur);
    return ups;
}

/* --- Bit-level 32-bit creature packer (4 bytes per owned creature!) --- */
uint32_t mon_pack(const mon_t *m)
{
    if (!m || !m->used) return 0;
    uint32_t sp = (uint32_t)(m->sp & 63u);
    uint32_t lv = (uint32_t)((m->lv < 1 ? 1 : (m->lv > 30 ? 30 : m->lv)) & 31u);
    uint32_t xp = (uint32_t)(m->xp > 8191u ? 8191u : m->xp);
    int mhp = mon_max_hp((uint8_t)sp, (uint8_t)lv);
    uint32_t hp_q = 0;
    if (m->hp > 0 && mhp > 0) {
        hp_q = (uint32_t)((m->hp * 63 + mhp - 1) / mhp);
        if (hp_q > 63u) hp_q = 63u;
    }
    return sp | (lv << 6) | (xp << 11) | (hp_q << 24) |
           ((uint32_t)(m->won_pvp ? 1u : 0u) << 30) | (1u << 31);
}

void mon_unpack(uint32_t bits, mon_t *m)
{
    memset(m, 0, sizeof(*m));
    if ((bits & (1u << 31)) == 0) return;
    m->used = true;
    m->sp = (uint8_t)(bits & 63u);
    m->lv = (uint8_t)((bits >> 6) & 31u);
    if (m->lv < 1) m->lv = 1;
    if (m->lv > 30) m->lv = 30;
    m->xp = (uint16_t)((bits >> 11) & 8191u);
    uint32_t hp_q = (bits >> 24) & 63u;
    int mhp = mon_max_hp(m->sp, m->lv);
    m->hp = (int16_t)((hp_q * (uint32_t)mhp + 31u) / 63u);
    if (hp_q == 63u) m->hp = (int16_t)mhp;
    m->won_pvp = (uint8_t)((bits >> 30) & 1u);
}

/* --- Handcrafted 32x32 HD-2D Monster Synthesizer (16 Archetypes x 16 Traits x 6 Elements + Mythic Aura!) --- */
static void sp_dot(uint8_t *im, int x, int y, uint8_t c)
{
    if (x >= 0 && x < MON_SPR_SZ && y >= 0 && y < MON_SPR_SZ) im[y * MON_SPR_SZ + x] = c;
}
static void sp_rect(uint8_t *im, int x, int y, int w, int h, uint8_t c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) sp_dot(im, i, j, c);
}
static void sp_oval(uint8_t *im, int cx, int cy, int rx, int ry, uint8_t c)
{
    for (int y = cy - ry; y <= cy + ry; y++)
        for (int x = cx - rx; x <= cx + rx; x++) {
            float dx = (float)(x - cx) / (rx > 0 ? rx : 1);
            float dy = (float)(y - cy) / (ry > 0 ? ry : 1);
            if (dx * dx + dy * dy <= 1.05f) sp_dot(im, x, y, c);
        }
}
static void sp_dot_outline(uint8_t *im, int x, int y, uint8_t c)
{
    sp_dot(im, x, y, c);
    static const int8_t dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
    for (int k = 0; k < 4; k++) {
        int nx = x + dx[k], ny = y + dy[k];
        if (nx >= 0 && nx < MON_SPR_SZ && ny >= 0 && ny < MON_SPR_SZ && im[ny * MON_SPR_SZ + nx] == 0)
            im[ny * MON_SPR_SZ + nx] = P_INK;
    }
}

static void elem_pal(uint8_t el, uint8_t *c, uint8_t *hi, uint8_t *dk, uint8_t *acc)
{
    static const uint8_t P[EL_COUNT][4] = {
        { P_FIRE,  P_FIRE_HI,  P_FIRE_DK,  P_GOLD    },
        { P_AQUA,  P_AQUA_HI,  P_AQUA_DK,  P_TEAL_HI },
        { P_LEAF,  P_LEAF_HI,  P_LEAF_DK,  P_GOLD    },
        { P_BOLT,  P_BOLT_HI,  P_BOLT_DK,  P_AQUA_HI },
        { P_STONE, P_STONE_HI, P_STONE_DK, P_GOLD    },
        { P_SHAD,  P_SHAD_HI,  P_SHAD_DK,  P_CRYSTAL },
    };
    *c   = P[el % EL_COUNT][0];
    *hi  = P[el % EL_COUNT][1];
    *dk  = P[el % EL_COUNT][2];
    *acc = P[el % EL_COUNT][3];
}

static void synthesize_mon(uint8_t sp, uint8_t *im)
{
    memset(im, 0, MON_SPR_SZ * MON_SPR_SZ);
    uint8_t el  = mon_sp_elem(sp);
    uint8_t rar = mon_sp_rarity(sp);
    uint8_t shp = mon_sp_shape(sp);
    uint8_t trt = mon_sp_trait(sp);
    uint8_t c, hi, dk, acc;
    elem_pal(el, &c, &hi, &dk, &acc);

    /* Subtle species shade variation so every species sharing a shape feels visually distinct */
    if ((sp & 1) && rar >= RAR_UNCOM) {
        if (el == EL_FIRE)       { c = P_RED;    hi = P_FIRE_HI; }
        else if (el == EL_WATER) { c = P_TEAL;   hi = P_TEAL_HI; }
        else if (el == EL_LEAF)  { c = P_TREE;   hi = P_LEAF_HI; }
        else if (el == EL_STONE) { c = P_ROCK;   hi = P_ROCK_HI; }
        else if (el == EL_SHADOW){ c = P_SHAD_DK; hi = P_SHAD_HI; }
    }
    uint8_t belly    = (rar == RAR_MYTHIC) ? P_GOLD : ((el == EL_WATER) ? P_AQUA_HI : P_CREAM);
    uint8_t belly_dk = (rar == RAR_MYTHIC) ? P_GOLD_DK : ((el == EL_WATER) ? P_AQUA : P_SAND_DK);
    uint8_t eye_c    = (el == EL_SHADOW || shp == 4 || shp == 5 || shp == 15 || rar == RAR_MYTHIC)
                       ? P_BOLT_HI : P_INK;

    /* 1. Render Handcrafted 32x32 Pixel-Art Body Archetype */
    const char *const *tpl = MON_SHAPES[shp & 15];
    for (int y = 0; y < MON_SPR_SZ; y++) {
        const char *row = tpl[y];
        for (int x = 0; x < MON_SPR_SZ; x++) {
            uint8_t col = 0;
            switch (row[x]) {
            case 'K': col = P_INK; break;
            case 'M': col = c; break;
            case 'H': col = hi; break;
            case 'D': col = dk; break;
            case 'B': col = belly; break;
            case 'b': col = belly_dk; break;
            case 'A': col = acc; break;
            case 'W': col = P_WHITE; break;
            case 'E': col = eye_c; break;
            case 'G': col = P_GOLD; break;
            case 'R': col = P_RED; break;
            default:  col = 0; break;
            }
            if (col) im[y * MON_SPR_SZ + x] = col;
        }
    }

    /* 2. High-Detail 32x32 Visual Trait Overlays (16 distinctive elemental accessories!) */
    switch (trt) {
    case 0: /* Blazing multi-layer flame plume on tail tip */
        sp_oval(im, 27, 11, 3, 4, P_FIRE);
        sp_oval(im, 27, 10, 2, 3, P_FIRE_HI);
        sp_rect(im, 26, 7, 2, 3, P_GOLD);
        sp_dot(im, 27, 6, P_WHITE);
        break;
    case 1: /* Luminous aquatic coral fin crest */
        sp_rect(im, 14, 3, 4, 3, acc);
        sp_rect(im, 15, 2, 2, 2, P_WHITE);
        break;
    case 2: /* Lush blooming double sprout leaves on head */
        sp_rect(im, 15, 2, 2, 4, P_LEAF_DK);
        sp_oval(im, 11, 3, 3, 2, P_LEAF);
        sp_oval(im, 20, 3, 3, 2, P_LEAF);
        sp_rect(im, 10, 2, 3, 1, P_LEAF_HI);
        sp_rect(im, 19, 2, 3, 1, P_LEAF_HI);
        break;
    case 3: /* Crackling lightning wing arcs */
        sp_dot_outline(im, 2, 6, P_BOLT_HI); sp_dot_outline(im, 4, 4, P_GOLD);
        sp_dot_outline(im, 29, 6, P_BOLT_HI); sp_dot_outline(im, 27, 4, P_GOLD);
        break;
    case 4: /* Radiant golden runic chest core */
        sp_oval(im, 16, 15, 2, 3, P_GOLD);
        sp_rect(im, 15, 14, 2, 2, P_WHITE);
        break;
    case 5: /* Orbiting spectral spirit wisps */
        sp_oval(im, 3, 7, 2, 2, acc); sp_dot(im, 3, 6, P_WHITE);
        sp_oval(im, 28, 8, 2, 2, hi); sp_dot(im, 28, 7, P_WHITE);
        sp_dot_outline(im, 5, 22, acc);
        break;
    case 6: /* Curved twin elemental horns */
        sp_rect(im, 8, 2, 3, 3, P_INK);  sp_rect(im, 9, 2, 2, 2, acc); sp_dot(im, 8, 1, P_WHITE);
        sp_rect(im, 21, 2, 3, 3, P_INK); sp_rect(im, 21, 2, 2, 2, acc); sp_dot(im, 23, 1, P_WHITE);
        break;
    case 7: /* Jeweled Royal Golden Crown! */
        sp_rect(im, 11, 2, 10, 3, P_INK);
        sp_rect(im, 12, 2, 8, 2, P_GOLD);
        sp_dot(im, 12, 1, P_GOLD); sp_dot(im, 15, 1, P_WHITE); sp_dot(im, 16, 1, P_WHITE); sp_dot(im, 19, 1, P_GOLD);
        sp_dot(im, 15, 3, P_RED);  sp_dot(im, 16, 3, P_RED);
        break;
    case 8: /* Majestic Branching Antlers */
        sp_rect(im, 6, 1, 2, 4, P_GOLD_DK); sp_rect(im, 8, 2, 3, 2, P_GOLD); sp_dot(im, 5, 1, P_WHITE);
        sp_rect(im, 24, 1, 2, 4, P_GOLD_DK); sp_rect(im, 21, 2, 3, 2, P_GOLD); sp_dot(im, 26, 1, P_WHITE);
        break;
    case 9: /* Electric/fluffy sunlit mane collar */
        sp_oval(im, 8, 12, 2, 3, P_WHITE); sp_oval(im, 23, 12, 2, 3, P_WHITE);
        sp_dot(im, 8, 11, acc); sp_dot(im, 23, 11, acc);
        break;
    case 10: /* Faceted Glacial Crystal Horns (anchored cleanly to brow!) */
        sp_rect(im, 7, 4, 3, 4, P_INK);  sp_rect(im, 8, 4, 2, 3, P_AQUA); sp_dot(im, 8, 4, P_WHITE);
        sp_rect(im, 21, 4, 3, 4, P_INK); sp_rect(im, 21, 4, 2, 3, P_AQUA); sp_dot(im, 22, 4, P_WHITE);
        break;
    case 11: /* Glowing Crescent Moon Halo */
        sp_oval(im, 16, 3, 5, 2, P_GOLD);
        sp_oval(im, 16, 2, 3, 1, P_WHITE);
        sp_dot(im, 10, 4, P_GOLD); sp_dot(im, 22, 4, P_GOLD);
        break;
    case 12: /* Segmented Armored Shell Ridge */
        sp_oval(im, 16, 11, 6, 2, dk);
        sp_rect(im, 13, 10, 6, 1, acc);
        sp_dot(im, 16, 9, P_WHITE);
        break;
    case 13: /* Gleaming Pincer Edge Highlights */
        sp_dot_outline(im, 4, 5, P_WHITE); sp_dot_outline(im, 27, 5, P_WHITE);
        break;
    case 14: /* Twin Sparking Ribbon Tails */
        sp_rect(im, 26, 13, 4, 2, hi);  sp_dot(im, 30, 12, P_WHITE);
        sp_rect(im, 26, 18, 4, 2, acc); sp_dot(im, 30, 19, P_GOLD);
        break;
    default: /* 15: Starry Mantle & Cosmic Sparkles */
        sp_dot_outline(im, 3, 10, P_GOLD); sp_dot_outline(im, 28, 10, P_GOLD);
        sp_dot_outline(im, 16, 1, P_WHITE); sp_dot_outline(im, 5, 21, P_AQUA_HI);
        break;
    }

    /* Mythic Tier Radiant Golden Star Aura! */
    if (rar == RAR_MYTHIC) {
        sp_dot(im, 2, 3, P_GOLD);  sp_dot(im, 3, 3, P_WHITE); sp_dot(im, 2, 2, P_GOLD);
        sp_dot(im, 29, 3, P_GOLD); sp_dot(im, 28, 3, P_WHITE); sp_dot(im, 29, 2, P_GOLD);
        sp_dot(im, 3, 27, P_GOLD); sp_dot(im, 28, 27, P_GOLD);
    }
}

const uint8_t *mons_sprite(uint8_t sp)
{
    if (sp >= MON_SPECIES) sp = 0;
    s_cache_tick++;
    int lru = 0;
    for (int i = 0; i < SPR_CACHE_N; i++) {
        if (s_cache[i].sp == (int8_t)sp) {
            s_cache[i].age = s_cache_tick;
            return s_cache[i].px;
        }
        if (s_cache[i].age < s_cache[lru].age) lru = i;
    }
    s_cache[lru].sp = (int8_t)sp;
    s_cache[lru].age = s_cache_tick;
    synthesize_mon(sp, s_cache[lru].px);
    return s_cache[lru].px;
}

static uint8_t jrpg_char_col(char ch)
{
    switch (ch) {
    case 'K': return P_INK;
    case 'W': return P_WHITE;
    case 'C': return P_CREAM;
    case 'S': return P_SKIN;
    case 's': return P_SKIN_DK;
    case 'H': return P_HAIR;
    case 'h': return P_HAIR_HI;
    case 'R': return P_RED;
    case 'r': return P_RED_DK;
    case 'B': return P_BLUE;
    case 'b': return P_BLUE_DK;
    case 'G': return P_GOLD;
    case 'g': return P_GOLD_DK;
    case 'T': return P_TEAL;
    case 't': return P_TEAL_HI;
    case 'L': return P_LEAF;
    case 'l': return P_LEAF_DK;
    case 'F': return P_FIRE;
    case 'f': return P_FIRE_DK;
    case 'A': return P_AQUA;
    case 'a': return P_AQUA_DK;
    case 'P': return P_SHAD;
    case 'p': return P_SHAD_DK;
    case 'D': return P_WOOD_DK;
    case 'd': return P_WOOD;
    default:  return 0;
    }
}

static void compile_char_sprite(uint8_t *im, const char *const rows[16])
{
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            im[y * 16 + x] = jrpg_char_col(rows[y][x]);
        }
    }
}

/* Handcrafted 16x16 HD-2D JRPG Pixel-Art Characters */
static const char *const SPR_HERO_DOWN[16] = {
    ".....KKKKKK.....",
    "...KKHhhHHHKK...",
    "..KHHhhHHHHHHK..",
    "..KHHKHHHHKHHK..",
    "..KHKSSSSSSKHK..",
    "..KKSKWSSWKSSK..",
    "...KSSsSSsSSK...",
    "..KKRRRRRRRRKK..",
    ".KrrRBBBBBBBRrK.",
    ".KrKBBGBBGBBKrK.",
    "..KSKBBBBBBKSK..",
    "...KBBDDDDDBK...",
    "...KbbKbbKbbK...",
    "...KDDK..KDDK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_HERO_DOWN_W[16] = {
    ".....KKKKKK.....",
    "...KKHhhHHHKK...",
    "..KHHhhHHHHHHK..",
    "..KHHKHHHHKHHK..",
    "..KHKSSSSSSKHK..",
    "..KKSKWSSWKSSK..",
    "...KSSsSSsSSK...",
    "..KKRRRRRRRRKK..",
    ".KrrRBBBBBBBRRK.",
    ".KKKBBGBBGBBKrK.",
    "..KSKBBBBBBKKSK.",
    "...KBBDDDDDBK...",
    "..KbbK.KbbK.....",
    "..KDDK..KDDK....",
    "..KKKK..KKKK....",
    "................",
};
static const char *const SPR_HERO_UP[16] = {
    ".....KKKKKK.....",
    "...KKHhhHHHKK...",
    "..KHHhhHHHHHHK..",
    "..KHHHHHHHHHHK..",
    "..KHHHHHHHHHHK..",
    "..KHHhHHHHhHHK..",
    "...KKHHHHHHKK...",
    "..KKRRRRRRRRKK..",
    ".KrrRRRRRRRRrrK.",
    ".KrrRrrRRrrRrrK.",
    ".KrKRRRRRRRRKrK.",
    "..KKrrrrrrrrKK..",
    "...KbbK..KbbK...",
    "...KDDK..KDDK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_HERO_UP_W[16] = {
    ".....KKKKKK.....",
    "...KKHhhHHHKK...",
    "..KHHhhHHHHHHK..",
    "..KHHHHHHHHHHK..",
    "..KHHHHHHHHHHK..",
    "..KHHhHHHHhHHK..",
    "...KKHHHHHHKK...",
    "..KKRRRRRRRRKK..",
    ".KrrRRRRRRRRrrK.",
    ".KrrRrrRRrrRrrK.",
    "..KrRRRRRRRRrK..",
    "..KKrrrrrrrrKK..",
    "..KbbK....KbbK..",
    "..KDDK....KDDK..",
    "..KKKK....KKKK..",
    "................",
};
static const char *const SPR_HERO_SIDE[16] = {
    ".....KKKKKK.....",
    "....KHhhHHHK....",
    "...KHHhhHHHHK...",
    "...KHHHHKKHHK...",
    "...KHHHSSSSSK...",
    "...KHHSSKWSSK...",
    "....KHSSsSSK....",
    "..KKKRRRRRRKK...",
    ".KrrRRBBBBBBK...",
    ".KKgKBBGGBBBK...",
    "...KKBBBSKBBK...",
    "....KBBDDDBK....",
    "....KbbKKbbK....",
    "....KDDKKDDK....",
    "....KKKKKKKK....",
    "................",
};
static const char *const SPR_HERO_SIDE_W[16] = {
    ".....KKKKKK.....",
    "....KHhhHHHK....",
    "...KHHhhHHHHK...",
    "...KHHHHKKHHK...",
    "...KHHHSSSSSK...",
    "...KHHSSKWSSK...",
    "....KHSSsSSK....",
    ".KKKKRRRRRRKK...",
    "KrrrRRBBBBBBK...",
    ".KKgKBBGGBBBK...",
    "...KKBBBSKBBK...",
    "....KBBDDDBK....",
    "...KbbK..KbbK...",
    "..KDDK....KDDK..",
    "..KKKK....KKKK..",
    "................",
};

/* Player 2 Companion Ranger: blonde hair, emerald-teal cape & golden trim */
static const char *const SPR_P2_DOWN[16] = {
    ".....KKKKKK.....",
    "...KKGWWGGGKK...",
    "..KGGWWGGGGGGK..",
    "..KGGKGGGGKGGK..",
    "..KGKSSSSSSKGK..",
    "..KKSKWSSWKSSK..",
    "...KSSsSSsSSK...",
    "..KKTTTTTTTTKK..",
    ".KttTCCCCCCCTtK.",
    ".KtKTTgTTgTTKtK.",
    "..KSKTTTTTTKSK..",
    "...KTTDDDDDTK...",
    "...KaaKaaKaaK...",
    "...KDDK..KDDK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_P2_UP[16] = {
    ".....KKKKKK.....",
    "...KKGWWGGGKK...",
    "..KGGWWGGGGGGK..",
    "..KGGGGGGGGGGK..",
    "..KGGGGGGGGGGK..",
    "..KGGgGGGGgGGK..",
    "...KKGGGGGGKK...",
    "..KKTTTTTTTTKK..",
    ".KttTTTTTTTTttK.",
    ".KttTaaTTaaTttK.",
    ".KtKTTTTTTTTKtK.",
    "..KKaaaaaaaaKK..",
    "...KaaK..KaaK...",
    "...KDDK..KDDK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_P2_SIDE[16] = {
    ".....KKKKKK.....",
    "....KGWWGGGK....",
    "...KGGWWGGGGK...",
    "...KGGGGKKGGK...",
    "...KGGGSSSSSK...",
    "...KGGSSKWSSK...",
    "....KGSSsSSK....",
    "..KKKTTTTTTKK...",
    ".KttTTCCCCCCK...",
    ".KKgKTTGGTTTK...",
    "...KKTTTSKTTK...",
    "....KTTDDDTK....",
    "....KaaKKaaK....",
    "....KDDKKDDK....",
    "....KKKKKKKK....",
    "................",
};

/* 4 Distinct Named JRPG NPCs: PIP (Scout), KAI (Pyromancer), MIRA (Tide-Knight), VEX (Arch-Sage) */
static const char *const SPR_NPC_PIP[16] = {
    "....KKK..KWK....",
    "...KLLlKKWWK....",
    "..KLLLLLLlKK....",
    "..KllGGGGGllK...",
    "...KSSSSSSSK....",
    "...KSKWSSWKSK...",
    "....KSSsSSSK....",
    "..KKlLLLLLLlKK..",
    ".KllLddGGddLllK.",
    ".KlKLLdGGdLLKlK.",
    "..KSKLLLLLLKSK..",
    "...KllDDDDllK...",
    "...KDDK..KDDK...",
    "...KDDK..KDDK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_NPC_KAI[16] = {
    "...KK.KKKK.KK...",
    "..KFFKFFFFKFFK..",
    "..KFFGFFFFGFFK..",
    "..KGGGGGGGGGGK..",
    "...KSSSSSSSK....",
    "...KSKWSSWKSK...",
    "....KSSsSSSK....",
    "..KKFFFFFFFFKK..",
    ".KffFDDDDDDFffK.",
    ".KfKDDGFFGDDKfK.",
    "..KSKDDDDDDKSK..",
    "...KffFFFFffK...",
    "...KDDK..KDDK...",
    "...KffK..KffK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_NPC_MIRA[16] = {
    "....KKKKKKKK....",
    "...KAAttAAAAK...",
    "..KAAttAAAAAAK..",
    "..KAAKAAAAKAAK..",
    "..KAKSSSSSSKAK..",
    "..KKSKWSSWKSSK..",
    "..KAKSSsSSSKAK..",
    "..KKWWWWWWWWKK..",
    ".KaaWAAggAAWaaK.",
    ".KaKWWAGGAAWKaK.",
    "..KSKWWWWWWKSK..",
    "...KAAaGGaAAK...",
    "...KaaK..KaaK...",
    "...KWWK..KWWK...",
    "...KKKK..KKKK...",
    "................",
};
static const char *const SPR_NPC_VEX[16] = {
    "......KKKK......",
    ".....KPPppK.....",
    "....KPPPppPK....",
    "...KPPGGGGPPK...",
    ".KKpppPPPPpppKK.",
    "..KKKSSSSSSKKK..",
    "...KSKGSSGKSK...",
    "..KKPPPPPPPPKK..",
    ".KppPGGPPGGPppK.",
    ".KpKPPPGGPPPKpK.",
    ".KpKPPppppPPKpK.",
    "..KKppppppppKK..",
    "...KppK..KppK...",
    "...KGGK..KGGK...",
    "...KKKK..KKKK...",
    "................",
};

void mons_init(void)
{
    for (int i = 0; i < SPR_CACHE_N; i++) { s_cache[i].sp = -1; s_cache[i].age = 0; }
    s_cache_tick = 0;
    compile_char_sprite(art_player[0],      SPR_HERO_DOWN);
    compile_char_sprite(art_player[1],      SPR_HERO_UP);
    compile_char_sprite(art_player[2],      SPR_HERO_SIDE);
    compile_char_sprite(art_player_walk[0], SPR_HERO_DOWN_W);
    compile_char_sprite(art_player_walk[1], SPR_HERO_UP_W);
    compile_char_sprite(art_player_walk[2], SPR_HERO_SIDE_W);
    compile_char_sprite(art_p2[0],          SPR_P2_DOWN);
    compile_char_sprite(art_p2[1],          SPR_P2_UP);
    compile_char_sprite(art_p2[2],          SPR_P2_SIDE);
    compile_char_sprite(art_npc[0],         SPR_NPC_PIP);
    compile_char_sprite(art_npc[1],         SPR_NPC_KAI);
    compile_char_sprite(art_npc[2],         SPR_NPC_MIRA);
    compile_char_sprite(art_npc[3],         SPR_NPC_VEX);
}
