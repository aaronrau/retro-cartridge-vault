// Monster Vale bit-packed 64-creature ROM, bitmask type chart, 32-bit save packing,
// and low-RAM procedural 16x16 sprite cache.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MON_SPECIES 64     /* 6-bit species IDs (0..63) */
#define MON_SPR_SZ  32     /* Native 32x32 HD-2D pixel-art creature sprites! */
#define MAX_OWNED   64     /* Own up to all 64 creatures (bit-packed to 256 bytes in flash!) */
#define PARTY_MAX   3      /* Top 3 fight in active party */

/* 6 Intuitive Elemental Types (3-bit enum + 6-bit strength/weakness bitmasks) */
enum { EL_FIRE, EL_WATER, EL_LEAF, EL_BOLT, EL_STONE, EL_SHADOW, EL_COUNT };

extern const char *const EL_NAMES[EL_COUNT];
extern const char *const EL_SHORT[EL_COUNT];
extern const uint8_t EL_COLORS[EL_COUNT];
extern const uint8_t ELEM_STRONG_MASK[EL_COUNT];
extern const uint8_t ELEM_WEAK_MASK[EL_COUNT];

/* Rarity tiers (2 bits) */
enum { RAR_COMMON, RAR_UNCOM, RAR_RARE, RAR_MYTHIC };
extern const char *const RAR_NAMES[4];

/* Bit-packed creature definition stored in Flash ROM (13 bytes/species -> 832 bytes for all 64!)
 * bits layout:
 *   [0..2]   elem   (3 bits: 0..5)
 *   [3..4]   rarity (2 bits: 0..3)
 *   [5..7]   biome  (3 bits: 1=Meadow, 2=Ember, 3=Lagoon, 4=Stars)
 *   [8..11]  shape  (4 bits: 16 body archetypes)
 *   [12..15] trait  (4 bits: 16 visual traits: horns/wings/tails/crowns/auras)
 *   [16..20] hp_q   (5 bits: base HP  = 18 + hp_q * 2)
 *   [21..24] atk_q  (4 bits: base ATK = 10 + atk_q * 2)
 *   [25..28] def_q  (4 bits: base DEF = 8  + def_q * 2)
 *   [29..31] spd_q  (3 bits: base SPD = 8  + spd_q * 3)
 */
typedef struct __attribute__((packed)) {
    char name[9];
    uint32_t bits;
} mon_rom_t;

extern const mon_rom_t MON_ROM[MON_SPECIES];

static inline const char *mon_sp_name(uint8_t sp) { return MON_ROM[sp < MON_SPECIES ? sp : 0].name; }
static inline uint8_t mon_sp_elem(uint8_t sp)     { return (uint8_t)(MON_ROM[sp < MON_SPECIES ? sp : 0].bits & 7u); }
static inline uint8_t mon_sp_rarity(uint8_t sp)   { return (uint8_t)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 3) & 3u); }
static inline uint8_t mon_sp_biome(uint8_t sp)    { return (uint8_t)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 5) & 7u); }
static inline uint8_t mon_sp_shape(uint8_t sp)    { return (uint8_t)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 8) & 15u); }
static inline uint8_t mon_sp_trait(uint8_t sp)    { return (uint8_t)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 12) & 15u); }
static inline int mon_sp_base_hp(uint8_t sp)      { return 18 + (int)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 16) & 31u) * 2; }
static inline int mon_sp_base_atk(uint8_t sp)     { return 10 + (int)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 21) & 15u) * 2; }
static inline int mon_sp_base_def(uint8_t sp)     { return 8  + (int)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 25) & 15u) * 2; }
static inline int mon_sp_base_spd(uint8_t sp)     { return 8  + (int)((MON_ROM[sp < MON_SPECIES ? sp : 0].bits >> 29) & 7u)  * 3; }

/* Runtime creature instance */
typedef struct {
    bool used;
    uint8_t sp;            /* 0..63 */
    uint8_t lv;            /* 1..30 */
    uint16_t xp;
    int16_t hp;
    uint8_t won_pvp;       /* 1 if won in 2P bet fight */
    uint8_t pad;
} mon_t;

/* Handcrafted 16x16 HD-2D JRPG human sprites (idle + animated stride) */
extern uint8_t art_player[3][16 * 16];
extern uint8_t art_player_walk[3][16 * 16];
extern uint8_t art_p2[3][16 * 16];
extern uint8_t art_npc[4][16 * 16];

void mons_init(void);
/** Synthesize or fetch cached 16x16 sprite for any of the 64 creatures (4-slot LRU = 1 KB RAM). */
const uint8_t *mons_sprite(uint8_t sp);

float elem_eff(uint8_t atk_el, uint8_t def_el);
void elem_mask_str(uint8_t mask, char *out, int n);

int mon_max_hp(uint8_t sp, uint8_t lv);
int mon_atk(uint8_t sp, uint8_t lv);
int mon_def(uint8_t sp, uint8_t lv);
int mon_spd(uint8_t sp, uint8_t lv);
uint16_t mon_xp_next(uint8_t lv);
void mon_make(mon_t *m, uint8_t sp, uint8_t lv, bool won_pvp);
int mon_give_xp(mon_t *m, uint16_t xp);

/** Bit-level 32-bit codec for flash save storage (4 bytes per owned creature!). */
uint32_t mon_pack(const mon_t *m);
void mon_unpack(uint32_t bits, mon_t *m);
