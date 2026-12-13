// Warp Drift asymmetric starship definitions & FTL system upgrade scaling.
#include "game_int.h"

#include <string.h>

static const ship_spec_t S_SPECS[SHIP_COUNT] = {
    [SHIP_VANGUARD] = {
        .name         = "VANGUARD",
        .role         = "INTERCEPTOR",
        .prim_name    = "TWIN PULSE",
        .spec_name    = "PHASE BLINK",
        .col_main     = P_CYAN,
        .col_trim     = P_WHITE,
        .base_hull    = 90,
        .base_shields = 1,
        .max_energy   = 100.0f,
        .energy_regen = 24.0f,
        .thrust       = 195.0f,
        .max_spd      = 104.0f,
        .prim_cost    = 7.5f,
        .spec_cost    = 36.0f,
        .prim_dmg     = 11,
        .fire_rate    = 0.21f,
    },
    [SHIP_PYROCLAST] = {
        .name         = "PYROCLAST",
        .role         = "DREADNOUGHT",
        .prim_name    = "PLASMA SLAG",
        .spec_name    = "SOLAR NOVA",
        .col_main     = P_ORANGE,
        .col_trim     = P_GOLD,
        .base_hull    = 135,
        .base_shields = 2,
        .max_energy   = 110.0f,
        .energy_regen = 20.0f,
        .thrust       = 148.0f,
        .max_spd      = 82.0f,
        .prim_cost    = 14.0f,
        .spec_cost    = 48.0f,
        .prim_dmg     = 22,
        .fire_rate    = 0.36f,
    },
    [SHIP_SPECTRE] = {
        .name         = "SPECTRE",
        .role         = "STEALTH",
        .prim_name    = "SEEKER SHARDS",
        .spec_name    = "CLOAK + MINE",
        .col_main     = P_PURPLE,
        .col_trim     = P_PINK,
        .base_hull    = 80,
        .base_shields = 1,
        .max_energy   = 115.0f,
        .energy_regen = 26.0f,
        .thrust       = 210.0f,
        .max_spd      = 112.0f,
        .prim_cost    = 10.5f,
        .spec_cost    = 42.0f,
        .prim_dmg     = 13,
        .fire_rate    = 0.27f,
    },
    [SHIP_AEGIS] = {
        .name         = "AEGIS",
        .role         = "CARRIER",
        .prim_name    = "ION BURST",
        .spec_name    = "DRONE + HEAL",
        .col_main     = P_GREEN,
        .col_trim     = P_CYAN,
        .base_hull    = 110,
        .base_shields = 2,
        .max_energy   = 120.0f,
        .energy_regen = 25.0f,
        .thrust       = 168.0f,
        .max_spd      = 92.0f,
        .prim_cost    = 11.0f,
        .spec_cost    = 46.0f,
        .prim_dmg     = 14,
        .fire_rate    = 0.29f,
    },
};

const ship_spec_t *ship_spec(uint8_t id)
{
    if (id >= SHIP_COUNT) id = SHIP_VANGUARD;
    return &S_SPECS[id];
}

void ship_init_craft(craft_t *c, uint8_t id, bool reset_upgrades)
{
    uint8_t lw = c->lv_wep ? c->lv_wep : 1;
    uint8_t ls = c->lv_shd ? c->lv_shd : 1;
    uint8_t le = c->lv_eng ? c->lv_eng : 1;
    uint8_t lr = c->lv_rct ? c->lv_rct : 1;

    memset(c, 0, sizeof(*c));
    c->active = true;
    c->alive = true;
    c->ship = id < SHIP_COUNT ? id : SHIP_VANGUARD;
    c->pwr = PWR_WEP;
    if (reset_upgrades) {
        c->lv_wep = 1;
        c->lv_shd = 1;
        c->lv_eng = 1;
        c->lv_rct = 1;
    } else {
        c->lv_wep = lw;
        c->lv_shd = ls;
        c->lv_eng = le;
        c->lv_rct = lr;
    }
    ship_apply_upgrades(c, true);
}

void ship_apply_upgrades(craft_t *c, bool refill)
{
    const ship_spec_t *sp = ship_spec(c->ship);
    int old_max_hull = c->max_hull;
    int old_max_shd  = c->max_shields;

    c->max_hull    = sp->base_hull + (c->lv_shd - 1) * 16 + (c->lv_rct - 1) * 10;
    c->max_shields = sp->base_shields + (c->lv_shd - 1);
    if (c->max_shields > 4) c->max_shields = 4;
    c->max_energy  = sp->max_energy + (c->lv_rct - 1) * 20.0f;

    if (refill || old_max_hull == 0) {
        c->hull       = c->max_hull;
        c->shields    = c->max_shields;
        c->shd_charge = 0.0f;
        c->energy     = c->max_energy;
    } else {
        if (c->max_hull > old_max_hull) c->hull += (c->max_hull - old_max_hull);
        if (c->hull > c->max_hull) c->hull = c->max_hull;
        if (c->max_shields > old_max_shd) c->shields += (c->max_shields - old_max_shd);
        if (c->shields > c->max_shields) c->shields = c->max_shields;
        if (c->energy > c->max_energy) c->energy = c->max_energy;
    }
}

int ship_upgrade_cost(uint8_t cur_lv)
{
    if (cur_lv >= 4) return 0;
    static const int COSTS[4] = { 0, 22, 42, 70 };
    return COSTS[cur_lv];
}
