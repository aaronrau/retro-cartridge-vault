// Crypt Rush 4 Hero Classes, 16 Class-Specific Weapons, 16 Armors & Treasure Chest Unlock Roller.
#include "loot.h"

#include <stdio.h>
#include <string.h>

static const class_info_t CLASSES[CLS_COUNT] = {
    [CLS_KNIGHT] = {
        .name       = "KNIGHT",
        .role       = "TANK / CLEAVE",
        .skill_name = "AEGIS SLAM",
        .col_main   = P_RED,
        .col_accent = P_GOLD,
        .base_hp    = 145,
        .base_spd   = 56.0f,
        .skill_cd   = 6.0f,
    },
    [CLS_RANGER] = {
        .name       = "RANGER",
        .role       = "DPS / VOLLEY",
        .skill_name = "VOLLEY DASH",
        .col_main   = P_GREEN,
        .col_accent = P_GOLD,
        .base_hp    = 110,
        .base_spd   = 70.0f,
        .skill_cd   = 4.5f,
    },
    [CLS_MAGE] = {
        .name       = "MAGE",
        .role       = "AOE / BLAST",
        .skill_name = "NOVA BLAST",
        .col_main   = P_BLUE,
        .col_accent = P_CYAN,
        .base_hp    = 98,
        .base_spd   = 60.0f,
        .skill_cd   = 5.5f,
    },
    [CLS_CLERIC] = {
        .name       = "CLERIC",
        .role       = "HEAL / SMITE",
        .skill_name = "SANCTUARY",
        .col_main   = P_GOLD,
        .col_accent = P_WHITE,
        .base_hp    = 128,
        .base_spd   = 61.0f,
        .skill_cd   = 6.5f,
    },
};

/* 4 Weapon Tiers per Class (16 unique unlockable weapons!) */
static const weapon_def_t WEAPONS[CLS_COUNT][LOOT_TIERS] = {
    [CLS_KNIGHT] = {
        {"IRON BLADE",   18, 2.4f, 34.0f, 1, 1, P_SILVER},
        {"SUN CLEAVER",  26, 2.8f, 40.0f, 2, 1, P_GOLD},
        {"RUNE HALBERD", 35, 3.1f, 46.0f, 3, 2, P_CYAN},
        {"DRAGONSLAYER", 48, 3.5f, 54.0f, 4, 3, P_ORANGE},
    },
    [CLS_RANGER] = {
        {"OAK BOW",      13, 3.6f, 92.0f, 0, 1, P_GOLD_DK},
        {"LONG RECURVE", 19, 4.2f, 104.0f, 1, 1, P_GREEN},
        {"TWIN XBOW",    24, 4.6f, 110.0f, 1, 2, P_CYAN},
        {"STARFALL BOW", 32, 5.2f, 122.0f, 2, 3, P_GOLD},
    },
    [CLS_MAGE] = {
        {"ASH WAND",     16, 2.7f, 84.0f, 0, 1, P_CYAN},
        {"EMBER STAFF",  24, 3.1f, 94.0f, 0, 1, P_ORANGE},
        {"FROST SCEPTER",33, 3.5f, 102.0f, 1, 2, P_CYAN},
        {"ASTRAL ORB",   44, 4.0f, 114.0f, 2, 3, P_PINK},
    },
    [CLS_CLERIC] = {
        {"WOOD MACE",    15, 2.6f, 56.0f, 1, 1, P_GOLD_DK},
        {"SILVER FLAIL", 22, 3.0f, 68.0f, 1, 1, P_SILVER},
        {"SOLAR HAMMER", 31, 3.4f, 78.0f, 2, 2, P_GOLD},
        {"DIVINE RELIC", 42, 3.9f, 90.0f, 3, 3, P_WHITE},
    },
};

/* 4 Armor Tiers per Class (16 unique unlockable armors!) */
static const armor_def_t ARMORS[CLS_COUNT][LOOT_TIERS] = {
    [CLS_KNIGHT] = {
        {"TIN MAIL",     0,   8,  0.0f, 1.00f, P_SILVER},
        {"STEEL PLATE",  30, 18,  2.0f, 0.94f, P_WHITE},
        {"AEGIS GUARD",  60, 28,  4.0f, 0.86f, P_CYAN},
        {"TITAN PLATE",  95, 38,  6.0f, 0.78f, P_GOLD},
    },
    [CLS_RANGER] = {
        {"LEATHER",      0,   5,  0.0f, 1.00f, P_GREEN},
        {"SCOUT CLOAK",  20, 12,  5.0f, 0.90f, P_TEAL},
        {"SHADOW GARB",  42, 20, 10.0f, 0.82f, P_CYAN},
        {"WINDSTRIDER",  68, 28, 15.0f, 0.72f, P_GOLD},
    },
    [CLS_MAGE] = {
        {"LINEN ROBE",   0,   4,  0.0f, 1.00f, P_BLUE},
        {"RUNE MANTLE",  22, 12,  3.0f, 0.88f, P_CYAN},
        {"ARCANE VEST",  45, 20,  6.0f, 0.78f, P_PURPLE},
        {"ARCHMAGE",     72, 28,  9.0f, 0.68f, P_GOLD},
    },
    [CLS_CLERIC] = {
        {"TUNIC",        0,   6,  0.0f, 1.00f, P_CREAM},
        {"TEMPLAR COAT", 28, 16,  3.0f, 0.90f, P_GOLD},
        {"SAINT MAIL",   55, 25,  6.0f, 0.80f, P_CYAN},
        {"SERAPH PLATE", 88, 34,  9.0f, 0.70f, P_WHITE},
    },
};

const class_info_t *loot_class_info(uint8_t cls)
{
    return &CLASSES[cls < CLS_COUNT ? cls : 0];
}

const weapon_def_t *loot_weapon(uint8_t cls, uint8_t tier)
{
    return &WEAPONS[cls < CLS_COUNT ? cls : 0][tier < LOOT_TIERS ? tier : 0];
}

const armor_def_t *loot_armor(uint8_t cls, uint8_t tier)
{
    return &ARMORS[cls < CLS_COUNT ? cls : 0][tier < LOOT_TIERS ? tier : 0];
}

void loot_init_save(save_rec_t *sv)
{
    memset(sv, 0, sizeof(*sv));
    sv->ver = 1;
    sv->cls = CLS_KNIGHT;
    sv->sound_mode = 2;
    for (int i = 0; i < CLS_COUNT; i++) {
        sv->wep_mask[i] = 0x01; /* Tier 0 starter unlocked */
        sv->arm_mask[i] = 0x01;
        sv->eq_wep[i] = 0;
        sv->eq_arm[i] = 0;
    }
}

void loot_apply_player_stats(player_t *p, bool full_heal)
{
    const class_info_t *ci = loot_class_info(p->cls);
    const armor_def_t  *ar = loot_armor(p->cls, p->arm);
    int old_max = p->max_hp > 0 ? p->max_hp : ci->base_hp;
    p->max_hp = ci->base_hp + ar->hp_bonus;
    p->skill_max_cd = ci->skill_cd * ar->cd_mult;
    if (full_heal) {
        p->hp = p->max_hp;
    } else if (p->max_hp > old_max && p->alive) {
        p->hp += (p->max_hp - old_max);
        if (p->hp > p->max_hp) p->hp = p->max_hp;
    }
}

int loot_count_unlocked(uint8_t cls)
{
    if (cls >= CLS_COUNT) return 0;
    int n = 0;
    for (int t = 0; t < LOOT_TIERS; t++) {
        if (G.sv.wep_mask[cls] & (1u << t)) n++;
        if (G.sv.arm_mask[cls] & (1u << t)) n++;
    }
    return n;
}

/* Smart Treasure Chest roller:
 * - Always prioritizes unlocking the NEXT locked weapon or armor for your active class!
 * - Gold Chests / Boss drops can reach Tier 3 Mythic earlier; normal chests unlock up to floor+2!
 * - Once your current class has all available gear unlocked, unlocks gear for another class so
 *   switching roles later already has awesome weapons & armor waiting! */
void loot_open_chest(bool gold_chest, uint8_t *out_cls, bool *out_is_arm, uint8_t *out_tier, int *out_gold)
{
    uint8_t cur_cls = G.p[0].cls < CLS_COUNT ? G.p[0].cls : 0;
    int max_tier = gold_chest ? 3 : (G.floor >= 2 ? 3 : (G.floor + 1));
    if (max_tier >= LOOT_TIERS) max_tier = LOOT_TIERS - 1;

    /* 75% chance roll for active class first, 25% chance roll for another class (or fallback) */
    uint8_t try_order[CLS_COUNT];
    try_order[0] = cur_cls;
    for (int i = 1; i < CLS_COUNT; i++) try_order[i] = (uint8_t)((cur_cls + i) % CLS_COUNT);
    if (!gold_chest && (cr_rand() & 3u) == 0) {
        uint8_t tmp = try_order[0];
        try_order[0] = try_order[1];
        try_order[1] = tmp;
    }

    int bonus_gold = gold_chest ? (60 + G.floor * 25) : (25 + G.floor * 15);
    *out_gold = bonus_gold;
    G.run_gold += bonus_gold;
    G.sv.gold += (uint32_t)bonus_gold;
    G.run_chests++;
    G.sv.chests++;

    for (int ci = 0; ci < CLS_COUNT; ci++) {
        uint8_t c = try_order[ci];
        bool prefer_arm = (cr_rand() & 1u) != 0;
        for (int pass = 0; pass < 2; pass++) {
            bool is_arm = (pass == 0) ? prefer_arm : !prefer_arm;
            uint8_t *mask = is_arm ? &G.sv.arm_mask[c] : &G.sv.wep_mask[c];
            int limit = (ci == 0) ? max_tier : (LOOT_TIERS - 1);
            for (int t = 1; t <= limit; t++) {
                if (!(*mask & (1u << t))) {
                    *mask |= (uint8_t)(1u << t);
                    /* Auto-equip higher tier immediately! */
                    if (is_arm && t > G.sv.eq_arm[c]) G.sv.eq_arm[c] = (uint8_t)t;
                    if (!is_arm && t > G.sv.eq_wep[c]) G.sv.eq_wep[c] = (uint8_t)t;
                    if (c == G.p[0].cls) {
                        G.p[0].wep = G.sv.eq_wep[c];
                        G.p[0].arm = G.sv.eq_arm[c];
                        loot_apply_player_stats(&G.p[0], false);
                        if (G.mp_active) mp_send_hello();
                    }
                    G.dirty_save = true;
                    *out_cls = c;
                    *out_is_arm = is_arm;
                    *out_tier = (uint8_t)t;
                    return;
                }
            }
        }
    }

    /* Everything across all 4 classes is unlocked — huge gold jackpot! */
    int extra = gold_chest ? 150 : 75;
    *out_gold += extra;
    G.run_gold += extra;
    G.sv.gold += (uint32_t)extra;
    G.dirty_save = true;
    *out_cls = cur_cls;
    *out_is_arm = false;
    *out_tier = 0xFF; /* signals gold jackpot */
}
