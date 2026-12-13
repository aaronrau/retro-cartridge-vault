// Warp Drift 60 Hz engine: Gravity Well & Slingshot, Splitting Asteroids, FTL Shields/Reactor & Bosses.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

static float wrap_coord(float v, float maxv)
{
    while (v < 0.0f) v += maxv;
    while (v >= maxv) v -= maxv;
    return v;
}

static float wrap_delta(float d, float maxv)
{
    float half = maxv * 0.5f;
    if (d >  half) d -= maxv;
    if (d < -half) d += maxv;
    return d;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float angle_diff(float target, float cur)
{
    float d = target - cur;
    while (d >  M_PI) d -= 2.0f * M_PI;
    while (d < -M_PI) d += 2.0f * M_PI;
    return d;
}

void play_fx_ring(float x, float y, float max_r, uint8_t col, float dur)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].active) {
            fx_t *f = &W.fx[i];
            memset(f, 0, sizeof(*f));
            f->active = true;
            f->kind = 1;
            f->col = col;
            f->x = x; f->y = y;
            f->r = 2.0f; f->max_r = max_r;
            f->dur = dur;
            return;
        }
    }
}

void play_fx_text(float x, float y, const char *txt, uint8_t col)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].active) {
            fx_t *f = &W.fx[i];
            memset(f, 0, sizeof(*f));
            f->active = true;
            f->kind = 2;
            f->col = col;
            f->x = x; f->y = y;
            f->vy = -16.0f;
            f->dur = 0.85f;
            snprintf(f->text, sizeof(f->text), "%.27s", txt);
            return;
        }
    }
}

void play_fx_sparks(float x, float y, uint8_t col, int count)
{
    for (int n = 0; n < count; n++) {
        for (int i = 0; i < MAX_FX; i++) {
            if (!W.fx[i].active) {
                fx_t *f = &W.fx[i];
                memset(f, 0, sizeof(*f));
                f->active = true;
                f->kind = 0;
                f->col = col;
                float a = wd_frand() * 2.0f * M_PI;
                float sp = 24.0f + wd_frand() * 58.0f;
                f->x = x; f->y = y;
                f->vx = cosf(a) * sp;
                f->vy = sinf(a) * sp;
                f->dur = 0.25f + wd_frand() * 0.25f;
                break;
            }
        }
    }
}

static void spawn_pickup(uint8_t kind, float x, float y, int val)
{
    for (int i = 0; i < MAX_PICKUPS; i++) {
        if (!W.pickups[i].active) {
            pickup_t *pk = &W.pickups[i];
            pk->active = true;
            pk->kind = kind;
            pk->x = wrap_coord(x, ARENA_W);
            pk->y = wrap_coord(y, ARENA_H);
            float a = wd_frand() * 2.0f * M_PI;
            pk->vx = cosf(a) * 14.0f;
            pk->vy = sinf(a) * 14.0f;
            pk->life = 14.0f;
            pk->val = val;
            return;
        }
    }
}

static void spawn_roid(uint8_t sz, float x, float y, float vx, float vy, uint8_t rich)
{
    for (int i = 0; i < MAX_ROIDS; i++) {
        if (!W.roids[i].active) {
            roid_t *r = &W.roids[i];
            r->active = true;
            r->sz = sz;
            r->rich = rich;
            r->x = wrap_coord(x, ARENA_W);
            r->y = wrap_coord(y, ARENA_H);
            r->vx = vx;
            r->vy = vy;
            r->ang = wd_frand() * 2.0f * M_PI;
            r->spin = (wd_frand() - 0.5f) * (sz == 0 ? 4.2f : 2.1f);
            r->r = (sz == 2) ? 13.0f : (sz == 1 ? 8.5f : 5.0f);
            r->hp = (sz == 2) ? 30 : (sz == 1 ? 16 : 8);
            r->hit_t = 0.0f;
            return;
        }
    }
}

static void spawn_proj(uint8_t kind, uint8_t owner, float x, float y, float vx, float vy,
                       int dmg, float life, bool pierce_shd)
{
    for (int i = 0; i < MAX_PROJS; i++) {
        if (!W.projs[i].active) {
            proj_t *pr = &W.projs[i];
            pr->active = true;
            pr->kind = kind;
            pr->owner = owner;
            pr->x = wrap_coord(x, ARENA_W);
            pr->y = wrap_coord(y, ARENA_H);
            pr->vx = vx;
            pr->vy = vy;
            pr->dmg = dmg;
            pr->life = life;
            pr->pierce_shd = pierce_shd;
            return;
        }
    }
}

static void spawn_enemy(uint8_t kind, bool is_boss, float x, float y)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!W.enemies[i].active) {
            enemy_ship_t *e = &W.enemies[i];
            memset(e, 0, sizeof(*e));
            e->active = true;
            e->is_boss = is_boss;
            e->kind = kind;
            e->x = wrap_coord(x, ARENA_W);
            e->y = wrap_coord(y, ARENA_H);
            e->ang = wd_frand() * 2.0f * M_PI;
            int scale = 1 + W.sector;
            if (is_boss) {
                e->max_hull = (W.sector == MAX_SECTORS - 1) ? 460 : (145 + W.sector * 55);
                e->max_shields = (W.sector >= 3) ? 3 : 2;
                e->phase = 1;
            } else if (kind == 2) {
                e->max_hull = 64 + scale * 16;
                e->max_shields = (W.sector >= 2) ? 2 : 1;
            } else if (kind == 1) {
                e->max_hull = 42 + scale * 10;
                e->max_shields = 1;
            } else {
                e->max_hull = 26 + scale * 7;
                e->max_shields = (W.sector >= 2) ? 1 : 0;
            }
            e->hull = e->max_hull;
            e->shields = e->max_shields;
            e->fire_cd = 0.7f + wd_frand() * 0.8f;
            e->spec_cd = 2.6f;
            return;
        }
    }
}

static void clear_arena(void)
{
    memset(W.roids, 0, sizeof(W.roids));
    memset(W.enemies, 0, sizeof(W.enemies));
    memset(W.drones, 0, sizeof(W.drones));
    memset(W.projs, 0, sizeof(W.projs));
    memset(W.pickups, 0, sizeof(W.pickups));
    memset(W.fx, 0, sizeof(W.fx));
    W.clear_t = 0.0f;
    W.beacon_scrap = 0;
}

static void place_craft_safe(craft_t *c, float x, float y, float ang)
{
    c->x = wrap_coord(x, ARENA_W);
    c->y = wrap_coord(y, ARENA_H);
    c->vx = 0.0f;
    c->vy = 0.0f;
    c->ang = ang;
    c->fire_cd = 0.25f;
    c->spec_cd = 0.3f;
    c->cloak_t = 0.0f;
    c->blink_t = 0.0f;
    c->whip_t = 0.0f;
    c->ion_t = 0.0f;
    c->hit_t = 0.0f;
    c->energy = c->max_energy;
    c->shields = c->max_shields;
    c->shd_charge = 0.0f;
}

void play_start_campaign(uint8_t ship_id)
{
    W.duel_mode = false;
    W.in_run = true;
    W.scrap = 18;
    W.run_kills = 0;
    W.run_rocks = 0;
    W.sv.ship = ship_id;
    W.dirty_save = true;

    ship_init_craft(&W.p[0], ship_id, true);
    if (W.mp_active) {
        ship_init_craft(&W.p[1], W.mp_peer_ship, true);
    } else {
        W.p[1].active = false;
    }

    sector_generate(0);
    W.mode = MODE_SECTOR;
    W.mode_t = 0.0f;
    wd_set_bgm(BGM_SPACE);
    wd_banner("SECTOR 1: ORION", "TAP GLOWING NODE", P_CYAN, 1.6f);
}

void play_start_duel(uint8_t ship_id)
{
    W.duel_mode = true;
    W.in_run = true;
    W.duel_score[0] = 0;
    W.duel_score[1] = 0;
    W.sv.ship = ship_id;
    W.dirty_save = true;

    ship_init_craft(&W.p[0], ship_id, true);
    ship_init_craft(&W.p[1], W.mp_active ? W.mp_peer_ship : ((ship_id + 1) % SHIP_COUNT), true);

    play_setup_encounter(BCN_COMBAT, false);
    W.mode = MODE_PLAY;
    W.mode_t = 0.0f;
    W.gyro_need_zero = true;
    wd_set_bgm(BGM_BOSS);
    wd_banner("GRAVITY DUEL!", "FIRST TO 3 WINS", P_GOLD, 1.6f);
}

void play_setup_encounter(beacon_kind_t kind, bool armada_ambush)
{
    clear_arena();
    W.in_nebula = (kind == BCN_NEBULA);

    /* Central Planetary Gravity Well — classic Star Control II arena anchor! */
    W.planet.active = true;
    W.planet.x = ARENA_W * 0.5f;
    W.planet.y = ARENA_H * 0.5f;
    if (W.duel_mode) {
        W.planet.kind = (uint8_t)(wd_rand() % 4);
        W.planet.r = 15.0f;
        W.planet.grav = 34000.0f;
    } else if (kind == BCN_BOSS) {
        W.planet.kind = (W.sector == MAX_SECTORS - 1) ? 3 : 2;
        W.planet.r = 16.0f;
        W.planet.grav = 36000.0f;
    } else if (kind == BCN_NEBULA) {
        W.planet.kind = 1;
        W.planet.r = 13.0f;
        W.planet.grav = 24000.0f;
    } else {
        W.planet.kind = (uint8_t)((W.sector + W.cur_bcn) % 3);
        W.planet.r = 14.0f;
        W.planet.grav = 30000.0f;
    }

    place_craft_safe(&W.p[0], ARENA_W * 0.5f - 62.0f, ARENA_H * 0.5f, 0.0f);
    W.p[0].alive = true;
    if (W.p[1].active) {
        if (W.duel_mode) {
            place_craft_safe(&W.p[1], ARENA_W * 0.5f + 62.0f, ARENA_H * 0.5f, M_PI);
        } else {
            place_craft_safe(&W.p[1], ARENA_W * 0.5f - 62.0f, ARENA_H * 0.5f + 24.0f, 0.0f);
        }
        W.p[1].alive = true;
    }

    W.cam_x = W.p[0].x;
    W.cam_y = W.p[0].y;

    /* Spawn splitting Asteroids */
    int n_roids = W.duel_mode ? 5 : (kind == BCN_ASTEROIDS ? 9 : (kind == BCN_BOSS ? 4 : 6));
    for (int i = 0; i < n_roids; i++) {
        float a = (2.0f * M_PI * (float)i) / (float)n_roids + wd_frand() * 0.5f;
        float dist = 54.0f + wd_frand() * 56.0f;
        float rx = W.planet.x + cosf(a) * dist;
        float ry = W.planet.y + sinf(a) * dist;
        /* Keep clear of player spawn */
        if (fabsf(wrap_delta(rx - W.p[0].x, ARENA_W)) < 26.0f &&
            fabsf(wrap_delta(ry - W.p[0].y, ARENA_H)) < 26.0f) {
            rx += 55.0f;
        }
        float va = wd_frand() * 2.0f * M_PI;
        float sp = 14.0f + wd_frand() * 22.0f;
        uint8_t rich = (kind == BCN_ASTEROIDS || (wd_rand() % 4 == 0)) ? 1 : 0;
        spawn_roid(2, rx, ry, cosf(va) * sp, sinf(va) * sp, rich);
    }

    if (W.duel_mode) return;

    /* Spawn Enemy Raiders or Sector Boss */
    if (kind == BCN_BOSS) {
        spawn_enemy(3, true, W.planet.x + 76.0f, W.planet.y);
        if (W.sector >= 2) {
            spawn_enemy(0, false, W.planet.x + 88.0f, W.planet.y - 34.0f);
            spawn_enemy(0, false, W.planet.x + 88.0f, W.planet.y + 34.0f);
        }
        wd_set_bgm(BGM_BOSS);
        wd_sfx(SFX_BOSS_WARN);
        if (W.sector == MAX_SECTORS - 1) {
            wd_banner("VOID FLAGSHIP!", "3-PHASE FINAL BOSS", P_RED, 2.5f);
        } else {
            char b[40];
            snprintf(b, sizeof(b), "SECTOR %d GUARDIAN", W.sector + 1);
            wd_banner("WARP BOSS!", b, P_ORANGE, 2.2f);
        }
    } else if (kind == BCN_ASTEROIDS && !armada_ambush) {
        /* Rich asteroid belt + 1-2 scavenger scouts */
        int n_scouts = 1 + (W.sector >= 2 ? 1 : 0);
        for (int i = 0; i < n_scouts; i++) {
            float a = wd_frand() * 2.0f * M_PI;
            spawn_enemy(0, false, W.planet.x + cosf(a) * 92.0f, W.planet.y + sinf(a) * 92.0f);
        }
        wd_set_bgm(BGM_SPACE);
        wd_banner("ASTEROID BELT", "CRUSH ROCKS FOR S!", P_GOLD, 1.5f);
    } else {
        int n_en = 2 + W.sector + (armada_ambush ? 2 : 0);
        if (n_en > 6) n_en = 6;
        for (int i = 0; i < n_en; i++) {
            float a = -0.8f + (1.6f * (float)i) / (float)(n_en > 1 ? n_en - 1 : 1);
            uint8_t ek = (i == 0 && (W.sector >= 1 || armada_ambush)) ? 2 : (i % 2);
            spawn_enemy(ek, false, W.planet.x + cosf(a) * 86.0f, W.planet.y + sinf(a) * 86.0f);
        }
        wd_set_bgm(kind == BCN_NEBULA ? BGM_NEBULA : BGM_SPACE);
        if (armada_ambush) {
            wd_sfx(SFX_BOSS_WARN);
            wd_banner("ARMADA AMBUSH!", "FLEET CAUGHT YOU!", P_RED, 1.6f);
        } else if (kind == BCN_NEBULA) {
            wd_banner("ION NEBULA", "ARMADA SLOWED 50%", P_PURPLE, 1.5f);
        } else {
            wd_banner("RAIDER CONTACT", "SKIM PLANET WHIP!", P_CYAN, 1.5f);
        }
    }
}

void play_cycle_reactor(void)
{
    craft_t *c = &W.p[0];
    c->pwr = (uint8_t)((c->pwr + 1) % PWR_COUNT);
    wd_sfx(SFX_REACTOR);
    static const char *NAMES[PWR_COUNT] = { "PWR: WEAPONS", "PWR: SHIELDS", "PWR: ENGINES" };
    static const uint8_t COLS[PWR_COUNT] = { P_ORANGE, P_CYAN, P_GREEN };
    play_fx_text(c->x, c->y - 10.0f, NAMES[c->pwr], COLS[c->pwr]);
    play_fx_ring(c->x, c->y, 16.0f, COLS[c->pwr], 0.25f);
}

static bool craft_take_damage(int pidx, int dmg, bool pierce_shd, bool ion)
{
    craft_t *c = &W.p[pidx];
    if (!c->active || !c->alive || c->blink_t > 0.0f) return false;

    /* FTL Engines dodge chance! Higher with PWR_ENG + lv_eng */
    int dodge_pct = (c->lv_eng - 1) * 7 + (c->pwr == PWR_ENG ? 28 : 4);
    if ((int)(wd_rand() % 100) < dodge_pct) {
        play_fx_text(c->x, c->y - 9.0f, "DODGE!", P_GREEN);
        return false;
    }

    c->hit_t = 0.22f;
    if (pidx == 0) W.shake_t = 0.16f;

    if (ion) {
        c->ion_t = 1.6f;
        if (c->shields > 0) {
            c->shields--;
            c->shd_charge = 0.0f;
            wd_sfx(SFX_SHIELD_HIT);
            play_fx_ring(c->x, c->y, 15.0f, P_CYAN, 0.22f);
            play_fx_text(c->x, c->y - 9.0f, "IONIZED!", P_CYAN);
            return true;
        }
    }

    if (!pierce_shd && c->shields > 0) {
        /* PWR_SHD gives extra shield resilience */
        c->shields--;
        c->shd_charge = (c->pwr == PWR_SHD) ? 0.35f : 0.0f;
        wd_sfx(SFX_SHIELD_HIT);
        play_fx_ring(c->x, c->y, 14.0f, P_CYAN, 0.22f);
        play_fx_sparks(c->x, c->y, P_CYAN, 5);
        return true;
    }

    if (c->pwr == PWR_SHD) dmg = (dmg * 3) / 4;
    if (dmg < 1) dmg = 1;
    c->hull -= dmg;
    wd_sfx(SFX_HULL_HIT);
    play_fx_sparks(c->x, c->y, P_ORANGE, 7);
    if (pierce_shd) play_fx_text(c->x, c->y - 9.0f, "PIERCE!", P_RED);

    if (c->hull <= 0) {
        c->hull = 0;
        c->alive = false;
        wd_sfx(SFX_EXPLODE);
        play_fx_ring(c->x, c->y, 26.0f, P_ORANGE, 0.45f);
        play_fx_sparks(c->x, c->y, P_GOLD, 14);

        if (W.duel_mode) {
            int winner = 1 - pidx;
            W.duel_score[winner]++;
            if (W.mp_active && W.mp_is_host) {
                mp_send_duel_score(W.duel_score[0], W.duel_score[1]);
            }
            if (W.duel_score[0] >= 3 || W.duel_score[1] >= 3) {
                if (W.duel_score[0] >= 3) {
                    W.sv.duel_wins++;
                    W.dirty_save = true;
                    W.mode = MODE_VICTORY;
                    wd_sfx(SFX_VICTORY);
                    wd_set_bgm(BGM_VICTORY);
                } else {
                    W.mode = MODE_GAMEOVER;
                    wd_sfx(SFX_GAMEOVER);
                }
                W.mode_t = 0.0f;
            } else {
                /* Respawn round */
                char b[40];
                snprintf(b, sizeof(b), "SCORE %d - %d", W.duel_score[0], W.duel_score[1]);
                wd_banner(winner == 0 ? "YOU SCORED!" : "RIVAL SCORED!", b,
                          winner == 0 ? P_GOLD : P_RED, 1.8f);
                ship_apply_upgrades(&W.p[0], true);
                ship_apply_upgrades(&W.p[1], true);
                place_craft_safe(&W.p[0], ARENA_W * 0.5f - 62.0f, ARENA_H * 0.5f, 0.0f);
                place_craft_safe(&W.p[1], ARENA_W * 0.5f + 62.0f, ARENA_H * 0.5f, M_PI);
                W.p[0].alive = true;
                W.p[1].alive = true;
            }
        } else if (pidx == 0 && (!W.p[1].active || !W.p[1].alive)) {
            W.mode = MODE_GAMEOVER;
            W.mode_t = 0.0f;
            W.in_run = false;
            wd_sfx(SFX_GAMEOVER);
            wd_set_bgm(BGM_TITLE);
        }
    }
    return true;
}

static void damage_enemy(int idx, int dmg, bool pierce_shd, bool ion, bool from_local)
{
    if (idx < 0 || idx >= MAX_ENEMIES || !W.enemies[idx].active) return;
    enemy_ship_t *e = &W.enemies[idx];
    e->hit_t = 0.16f;

    if (from_local && W.mp_active && !W.duel_mode) {
        mp_send_hit(0, (uint8_t)idx, dmg, pierce_shd, ion);
    }

    if (ion) {
        e->ion_t = 2.0f;
        if (e->shields > 0) {
            e->shields--;
            e->shd_charge = 0.0f;
            wd_sfx(SFX_SHIELD_HIT);
            play_fx_ring(e->x, e->y, 13.0f, P_CYAN, 0.2f);
            return;
        }
    }

    if (!pierce_shd && e->shields > 0) {
        e->shields--;
        e->shd_charge = 0.0f;
        wd_sfx(SFX_SHIELD_HIT);
        play_fx_ring(e->x, e->y, 12.0f, P_CYAN, 0.2f);
        return;
    }

    e->hull -= dmg;
    wd_sfx(SFX_HULL_HIT);
    play_fx_sparks(e->x, e->y, P_ORANGE, 4);

    if (e->is_boss) {
        float ratio = (float)e->hull / (float)(e->max_hull > 0 ? e->max_hull : 1);
        int want_phase = (ratio <= 0.34f) ? 3 : (ratio <= 0.67f ? 2 : 1);
        if (want_phase > e->phase) {
            e->phase = want_phase;
            e->shields = e->max_shields;
            wd_sfx(SFX_BOSS_WARN);
            play_fx_ring(e->x, e->y, 34.0f, P_PINK, 0.45f);
            char b[40];
            snprintf(b, sizeof(b), "BOSS PHASE %d!", e->phase);
            wd_banner(b, e->phase == 3 ? "VOID OVERDRIVE!" : "MISSILES ONLINE!", P_PINK, 1.8f);
        }
    }

    if (e->hull <= 0) {
        e->active = false;
        W.run_kills++;
        W.sv.ships_sunk++;
        W.dirty_save = true;
        wd_sfx(SFX_EXPLODE);
        play_fx_ring(e->x, e->y, e->is_boss ? 38.0f : 18.0f, P_GOLD, 0.4f);
        play_fx_sparks(e->x, e->y, P_ORANGE, e->is_boss ? 18 : 9);

        int drop_scrap = e->is_boss ? (24 + W.sector * 8) : (6 + e->kind * 4 + W.sector * 2);
        spawn_pickup(0, e->x, e->y, drop_scrap);
        if (e->is_boss || (wd_rand() % 3 == 0)) {
            spawn_pickup((wd_rand() % 2 == 0) ? 1 : 2, e->x + 6.0f, e->y - 4.0f, 18);
        }
    }
}

static void damage_roid(int idx, int dmg)
{
    if (idx < 0 || idx >= MAX_ROIDS || !W.roids[idx].active) return;
    roid_t *r = &W.roids[idx];
    r->hp -= dmg;
    r->hit_t = 0.14f;
    play_fx_sparks(r->x, r->y, r->rich ? P_GOLD : P_ROCK_LT, 3);
    if (r->hp > 0) return;

    uint8_t sz = r->sz;
    uint8_t rich = r->rich;
    float x = r->x, y = r->y;
    r->active = false;
    W.run_rocks++;
    W.sv.rocks_crushed++;
    W.dirty_save = true;
    wd_sfx(SFX_ROCK_SPLIT);
    play_fx_sparks(x, y, rich ? P_GOLD : P_ROCK_LT, 7);

    /* Classic Asteroids splitting! Large -> 2 Medium -> 2 Small */
    if (sz > 0) {
        for (int k = 0; k < 2; k++) {
            float a = wd_frand() * 2.0f * M_PI;
            float sp = 24.0f + wd_frand() * 26.0f;
            spawn_roid((uint8_t)(sz - 1), x + cosf(a) * 5.0f, y + sinf(a) * 5.0f,
                       cosf(a) * sp, sinf(a) * sp, rich);
        }
    }
    if (rich || sz == 0) {
        int val = rich ? (5 + sz * 3) : 2;
        spawn_pickup(0, x, y, val);
    } else if (wd_rand() % 4 == 0) {
        spawn_pickup(1, x, y, 22);
    }
}

/* Soft aim-assist cone (within +/-28 deg of nose) so tapping fire on a round watch feels ultra-crisp! */
static float aim_angle_for_player(int pidx)
{
    const craft_t *c = &W.p[pidx];
    float best_ang = c->ang;
    float best_d2  = 115.0f * 115.0f;
    float max_cone = 0.50f; /* ~29 deg */

    if (W.duel_mode) {
        const craft_t *opp = &W.p[1 - pidx];
        if (opp->active && opp->alive && opp->cloak_t <= 0.0f) {
            float dx = wrap_delta(opp->x - c->x, ARENA_W);
            float dy = wrap_delta(opp->y - c->y, ARENA_H);
            float d2 = dx * dx + dy * dy;
            float a  = atan2f(dy, dx);
            if (d2 < best_d2 && fabsf(angle_diff(a, c->ang)) < max_cone) return a;
        }
    } else {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!W.enemies[i].active) continue;
            float dx = wrap_delta(W.enemies[i].x - c->x, ARENA_W);
            float dy = wrap_delta(W.enemies[i].y - c->y, ARENA_H);
            float d2 = dx * dx + dy * dy;
            float a  = atan2f(dy, dx);
            if (d2 < best_d2 && fabsf(angle_diff(a, c->ang)) < max_cone) {
                best_d2 = d2;
                best_ang = a;
            }
        }
    }
    /* Also allow slight assist onto asteroids if no enemy in cone */
    if (best_ang == c->ang) {
        for (int i = 0; i < MAX_ROIDS; i++) {
            if (!W.roids[i].active) continue;
            float dx = wrap_delta(W.roids[i].x - c->x, ARENA_W);
            float dy = wrap_delta(W.roids[i].y - c->y, ARENA_H);
            float d2 = dx * dx + dy * dy;
            float a  = atan2f(dy, dx);
            if (d2 < best_d2 && fabsf(angle_diff(a, c->ang)) < 0.36f) {
                best_d2 = d2;
                best_ang = a;
            }
        }
    }
    return best_ang;
}

void play_fire_primary(int pidx)
{
    craft_t *c = &W.p[pidx];
    if (!c->active || !c->alive || c->fire_cd > 0.0f) return;
    const ship_spec_t *sp = ship_spec(c->ship);

    float cost = sp->prim_cost * (c->pwr == PWR_WEP ? 0.72f : 1.0f);
    if (c->energy < cost) return;
    c->energy -= cost;
    c->cloak_t = 0.0f; /* firing drops stealth cloak */

    float rate_mul = (c->pwr == PWR_WEP ? 0.65f : 1.0f) * (1.0f - 0.11f * (float)(c->lv_wep - 1));
    c->fire_cd = sp->fire_rate * rate_mul;

    int dmg = sp->prim_dmg + (c->lv_wep - 1) * 5;
    float ang = aim_angle_for_player(pidx);
    float cx = cosf(ang), sy = sinf(ang);
    float px = -sy, py = cx;

    switch (c->ship) {
    case SHIP_VANGUARD:
        /* Twin rapid cyan pulse lasers */
        spawn_proj(PROJ_LASER, (uint8_t)pidx, c->x + cx * 7.0f + px * 3.0f, c->y + sy * 7.0f + py * 3.0f,
                   c->vx * 0.25f + cx * 190.0f, c->vy * 0.25f + sy * 190.0f, dmg, 0.85f, false);
        spawn_proj(PROJ_LASER, (uint8_t)pidx, c->x + cx * 7.0f - px * 3.0f, c->y + sy * 7.0f - py * 3.0f,
                   c->vx * 0.25f + cx * 190.0f, c->vy * 0.25f + sy * 190.0f, dmg, 0.85f, false);
        wd_sfx(SFX_LASER);
        break;
    case SHIP_PYROCLAST:
        /* Heavy Plasma Slag Cannon (pierces shields at WEP Lv3+!) */
        spawn_proj(PROJ_PLASMA, (uint8_t)pidx, c->x + cx * 8.0f, c->y + sy * 8.0f,
                   c->vx * 0.2f + cx * 148.0f, c->vy * 0.2f + sy * 148.0f, dmg, 1.05f, c->lv_wep >= 3);
        wd_sfx(SFX_PLASMA);
        break;
    case SHIP_SPECTRE:
        /* Homing Seeker Shards! */
        spawn_proj(PROJ_SEEKER, (uint8_t)pidx, c->x + cx * 7.0f, c->y + sy * 7.0f,
                   c->vx * 0.2f + cx * 140.0f, c->vy * 0.2f + sy * 140.0f, dmg, 1.25f, false);
        if (c->lv_wep >= 3) {
            spawn_proj(PROJ_SEEKER, (uint8_t)pidx, c->x + cx * 5.0f + px * 4.0f, c->y + sy * 5.0f + py * 4.0f,
                       c->vx * 0.2f + cosf(ang + 0.22f) * 135.0f, c->vy * 0.2f + sinf(ang + 0.22f) * 135.0f,
                       dmg / 2 + 2, 1.15f, false);
        }
        wd_sfx(SFX_SEEKER);
        break;
    case SHIP_AEGIS:
    default:
        /* Shield-stripping Ion Burst */
        spawn_proj(PROJ_ION, (uint8_t)pidx, c->x + cx * 7.0f, c->y + sy * 7.0f,
                   c->vx * 0.2f + cx * 172.0f, c->vy * 0.2f + sy * 172.0f, dmg, 0.95f, false);
        wd_sfx(SFX_ION);
        break;
    }
}

void play_fire_special(int pidx)
{
    craft_t *c = &W.p[pidx];
    if (!c->active || !c->alive || c->spec_cd > 0.0f) return;
    const ship_spec_t *sp = ship_spec(c->ship);

    if (c->energy < sp->spec_cost) {
        if (pidx == 0) play_fx_text(c->x, c->y - 10.0f, "LOW ENERGY", P_RED);
        return;
    }
    c->energy -= sp->spec_cost;
    c->spec_cd = 1.6f;

    if (pidx == 0 && W.mp_active) {
        mp_send_spec(c->ship, c->x, c->y);
    }

    switch (c->ship) {
    case SHIP_VANGUARD: {
        /* PHASE BLINK: warp dash 44 px forward, invulnerable + shock ring! */
        play_fx_ring(c->x, c->y, 16.0f, P_CYAN, 0.25f);
        float cx = cosf(c->ang), sy = sinf(c->ang);
        c->x = wrap_coord(c->x + cx * 44.0f, ARENA_W);
        c->y = wrap_coord(c->y + sy * 44.0f, ARENA_H);
        c->vx = cx * 95.0f;
        c->vy = sy * 95.0f;
        c->blink_t = 0.45f;
        wd_sfx(SFX_BLINK);
        play_fx_ring(c->x, c->y, 20.0f, P_WHITE, 0.30f);
        play_fx_text(c->x, c->y - 10.0f, "BLINK!", P_CYAN);
        break;
    }
    case SHIP_PYROCLAST: {
        /* SOLAR NOVA: massive fiery shockwave crushing asteroids & roasting ships! */
        wd_sfx(SFX_SPECIAL);
        play_fx_ring(c->x, c->y, 44.0f, P_ORANGE, 0.42f);
        play_fx_ring(c->x, c->y, 32.0f, P_GOLD, 0.32f);
        play_fx_sparks(c->x, c->y, P_GOLD, 12);
        play_fx_text(c->x, c->y - 12.0f, "SOLAR NOVA!", P_GOLD);
        int nova_dmg = 34 + (c->lv_wep - 1) * 10;
        for (int i = 0; i < MAX_ROIDS; i++) {
            if (!W.roids[i].active) continue;
            float dx = wrap_delta(W.roids[i].x - c->x, ARENA_W);
            float dy = wrap_delta(W.roids[i].y - c->y, ARENA_H);
            if (dx * dx + dy * dy <= 48.0f * 48.0f) damage_roid(i, nova_dmg);
        }
        if (W.duel_mode) {
            int opp = 1 - pidx;
            float dx = wrap_delta(W.p[opp].x - c->x, ARENA_W);
            float dy = wrap_delta(W.p[opp].y - c->y, ARENA_H);
            if (dx * dx + dy * dy <= 46.0f * 46.0f) craft_take_damage(opp, nova_dmg, false, false);
        } else {
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (!W.enemies[i].active) continue;
                float dx = wrap_delta(W.enemies[i].x - c->x, ARENA_W);
                float dy = wrap_delta(W.enemies[i].y - c->y, ARENA_H);
                if (dx * dx + dy * dy <= 48.0f * 48.0f) damage_enemy(i, nova_dmg, false, false, pidx == 0);
            }
        }
        break;
    }
    case SHIP_SPECTRE: {
        /* CLOAK + GRAVITY MINE: stealth cloak + deploy pulling void mine */
        c->cloak_t = 2.4f;
        wd_sfx(SFX_SPECIAL);
        play_fx_ring(c->x, c->y, 18.0f, P_PURPLE, 0.30f);
        play_fx_text(c->x, c->y - 10.0f, "CLOAK+MINE!", P_PURPLE);
        for (int i = 0; i < MAX_DRONES; i++) {
            if (!W.drones[i].active) {
                drone_t *d = &W.drones[i];
                d->active = true;
                d->kind = 1; /* Gravity Mine */
                d->owner = (uint8_t)pidx;
                d->x = c->x; d->y = c->y;
                d->vx = -cosf(c->ang) * 12.0f;
                d->vy = -sinf(c->ang) * 12.0f;
                d->life = 7.5f;
                d->fire_cd = 0.0f;
                break;
            }
        }
        break;
    }
    case SHIP_AEGIS:
    default: {
        /* DRONE SWARM + CO-OP SHIELD/HULL PULSE */
        wd_sfx(SFX_SPECIAL);
        c->shields = c->max_shields;
        c->hull += 14;
        if (c->hull > c->max_hull) c->hull = c->max_hull;
        play_fx_ring(c->x, c->y, 32.0f, P_GREEN, 0.38f);
        play_fx_text(c->x, c->y - 10.0f, "DRONE+HEAL!", P_GREEN);
        /* In 2P Co-Op, also heal & restore shields for ally! */
        if (!W.duel_mode && W.p[1 - pidx].active && W.p[1 - pidx].alive) {
            craft_t *ally = &W.p[1 - pidx];
            ally->shields = ally->max_shields;
            ally->hull += 16;
            if (ally->hull > ally->max_hull) ally->hull = ally->max_hull;
            play_fx_ring(ally->x, ally->y, 20.0f, P_GREEN, 0.32f);
        }
        /* Spawn up to 2 autonomous laser drones */
        int spawned = 0;
        for (int i = 0; i < MAX_DRONES && spawned < 2; i++) {
            if (!W.drones[i].active) {
                drone_t *d = &W.drones[i];
                d->active = true;
                d->kind = 0;
                d->owner = (uint8_t)pidx;
                d->ang = c->ang + (spawned == 0 ? 1.5f : -1.5f);
                d->x = wrap_coord(c->x + cosf(d->ang) * 14.0f, ARENA_W);
                d->y = wrap_coord(c->y + sinf(d->ang) * 14.0f, ARENA_H);
                d->vx = c->vx; d->vy = c->vy;
                d->life = 9.0f;
                d->fire_cd = 0.25f;
                spawned++;
            }
        }
        break;
    }
    }
}

void play_apply_remote_hit(uint8_t target_type, uint8_t idx, int dmg, bool pierce_shd, bool ion)
{
    if (target_type == 0) {
        damage_enemy(idx, dmg, pierce_shd, ion, false);
    } else if (target_type == 1) {
        craft_take_damage(0, dmg, pierce_shd, ion);
    }
}

void play_apply_remote_spec(uint8_t ship_id, float x, float y)
{
    uint8_t col = ship_spec(ship_id)->col_main;
    play_fx_ring(x, y, ship_id == SHIP_PYROCLAST ? 42.0f : 22.0f, col, 0.35f);
    wd_sfx(SFX_SPECIAL);
}

static void apply_gravity_well(float *x, float *y, float *vx, float *vy, float dt,
                               float mass_scale, craft_t *craft_for_whip)
{
    if (!W.planet.active) return;
    float dx = wrap_delta(W.planet.x - *x, ARENA_W);
    float dy = wrap_delta(W.planet.y - *y, ARENA_H);
    float d2 = dx * dx + dy * dy;
    float d  = sqrtf(d2 + 1.0f);

    if (d < 92.0f) {
        float pull = (W.planet.grav * mass_scale) / (d2 + 280.0f);
        *vx += (dx / d) * pull * dt;
        *vy += (dy / d) * pull * dt;

        /* GRAVITY WHIP SLINGSHOT! Skimming tangentially near the planet charges velocity & energy! */
        if (craft_for_whip && d > W.planet.r + 4.0f && d < W.planet.r + 22.0f) {
            float spd = sqrtf((*vx) * (*vx) + (*vy) * (*vy));
            if (spd > 42.0f) {
                float tx = -dy / d, ty = dx / d;
                float tang = fabsf((*vx) * tx + (*vy) * ty) / spd;
                if (tang > 0.55f) {
                    if (craft_for_whip->whip_t <= 0.05f) {
                        play_fx_text(craft_for_whip->x, craft_for_whip->y - 10.0f, "GRAV WHIP!", P_CYAN);
                        wd_sfx(SFX_BLINK);
                    }
                    craft_for_whip->whip_t = 0.65f;
                    *vx *= (1.0f + 0.55f * dt);
                    *vy *= (1.0f + 0.55f * dt);
                    craft_for_whip->energy += 18.0f * dt;
                    if (craft_for_whip->energy > craft_for_whip->max_energy) {
                        craft_for_whip->energy = craft_for_whip->max_energy;
                    }
                }
            }
        }
    }

    /* Planet surface bounce & damage */
    float min_r = W.planet.r + (craft_for_whip ? 5.5f : 6.0f);
    if (d < min_r) {
        float nx = -dx / d, ny = -dy / d;
        *x = wrap_coord(W.planet.x + nx * (min_r + 1.0f), ARENA_W);
        *y = wrap_coord(W.planet.y + ny * (min_r + 1.0f), ARENA_H);
        *vx = nx * 58.0f;
        *vy = ny * 58.0f;
        if (craft_for_whip) {
            int idx = (craft_for_whip == &W.p[0]) ? 0 : 1;
            craft_take_damage(idx, 12, false, false);
        }
    }
}

static void tick_player_craft(float dt)
{
    craft_t *c = &W.p[0];
    if (!c->active || !c->alive) return;
    const ship_spec_t *sp = ship_spec(c->ship);

    if (c->fire_cd > 0.0f) c->fire_cd -= dt;
    if (c->spec_cd > 0.0f) c->spec_cd -= dt;
    if (c->cloak_t > 0.0f) c->cloak_t -= dt;
    if (c->blink_t > 0.0f) c->blink_t -= dt;
    if (c->whip_t  > 0.0f) c->whip_t  -= dt;
    if (c->hit_t   > 0.0f) c->hit_t   -= dt;
    if (c->ion_t   > 0.0f) c->ion_t   -= dt;

    /* Energy recharge (Star Control II style + FTL Reactor Bonus) */
    float e_regen = sp->energy_regen * (1.0f + 0.22f * (float)(c->lv_rct - 1));
    if (c->pwr == PWR_WEP) e_regen *= 1.45f;
    c->energy = clampf(c->energy + e_regen * dt, 0.0f, c->max_energy);

    /* FTL Shield Bubble recharge */
    if (c->shields < c->max_shields && c->ion_t <= 0.0f) {
        float shd_rate = (c->pwr == PWR_SHD ? 0.36f : 0.16f) * (1.0f + 0.18f * (float)(c->lv_shd - 1));
        c->shd_charge += shd_rate * dt;
        if (c->shd_charge >= 1.0f) {
            c->shd_charge = 0.0f;
            c->shields++;
            play_fx_ring(c->x, c->y, 13.0f, P_CYAN, 0.22f);
        }
    }

    /* Flight Thrust from Gyro/Tilt or Touch Drag / Keys */
    float ix = W.move_x, iy = W.move_y;
    float mag = sqrtf(ix * ix + iy * iy);
    c->thrusting = (mag > 0.06f);
    if (c->thrusting) {
        if (mag > 1.0f) { ix /= mag; iy /= mag; mag = 1.0f; }
        float desired = atan2f(iy, ix);
        float turn_spd = (c->pwr == PWR_ENG ? 14.0f : 10.5f);
        float diff = angle_diff(desired, c->ang);
        float step = clampf(diff, -turn_spd * dt, turn_spd * dt);
        c->ang += step;

        float thr = sp->thrust * (c->pwr == PWR_ENG ? 1.42f : 1.0f) * (1.0f + 0.14f * (float)(c->lv_eng - 1));
        c->vx += ix * thr * dt;
        c->vy += iy * thr * dt;
    }

    /* Gravity Well + Gravity Whip Slingshot */
    apply_gravity_well(&c->x, &c->y, &c->vx, &c->vy, dt, 1.0f, c);

    /* Mild Newtonian space drift damping so watch controls feel crisp yet drift smoothly */
    float drag = c->thrusting ? 0.85f : 0.45f;
    c->vx *= (1.0f - drag * dt);
    c->vy *= (1.0f - drag * dt);

    float max_s = sp->max_spd * (c->pwr == PWR_ENG ? 1.32f : 1.0f) * (1.0f + 0.10f * (float)(c->lv_eng - 1));
    if (c->whip_t > 0.0f) max_s *= 1.55f;
    float spd = sqrtf(c->vx * c->vx + c->vy * c->vy);
    if (spd > max_s) {
        c->vx = (c->vx / spd) * max_s;
        c->vy = (c->vy / spd) * max_s;
    }

    c->x = wrap_coord(c->x + c->vx * dt, ARENA_W);
    c->y = wrap_coord(c->y + c->vy * dt, ARENA_H);

    /* Tap/Hold to fire primary weapon */
    if (W.fire_tap || W.fire_hold) {
        play_fire_primary(0);
        W.fire_tap = false;
    }

    /* Smooth camera follow */
    float cdx = wrap_delta(c->x - W.cam_x, ARENA_W);
    float cdy = wrap_delta(c->y - W.cam_y, ARENA_H);
    W.cam_x = wrap_coord(W.cam_x + cdx * clampf(dt * 9.0f, 0.0f, 1.0f), ARENA_W);
    W.cam_y = wrap_coord(W.cam_y + cdy * clampf(dt * 9.0f, 0.0f, 1.0f), ARENA_H);
}

/* Bot AI for P1 when testing 1v1 Duel offline without BLE peer */
static void tick_duel_bot(float dt)
{
    if (!W.duel_mode || W.mp_active || !W.p[1].active || !W.p[1].alive) return;
    craft_t *b = &W.p[1];
    craft_t *t = &W.p[0];
    const ship_spec_t *sp = ship_spec(b->ship);

    if (b->fire_cd > 0.0f) b->fire_cd -= dt;
    if (b->spec_cd > 0.0f) b->spec_cd -= dt;
    if (b->hit_t > 0.0f) b->hit_t -= dt;
    b->energy = clampf(b->energy + sp->energy_regen * dt, 0.0f, b->max_energy);
    if (b->shields < b->max_shields) {
        b->shd_charge += 0.18f * dt;
        if (b->shd_charge >= 1.0f) { b->shd_charge = 0.0f; b->shields++; }
    }

    float dx = wrap_delta(t->x - b->x, ARENA_W);
    float dy = wrap_delta(t->y - b->y, ARENA_H);
    float d  = sqrtf(dx * dx + dy * dy + 1.0f);
    float ang = atan2f(dy, dx);
    b->ang += clampf(angle_diff(ang, b->ang), -6.0f * dt, 6.0f * dt);

    float tx = (d > 58.0f) ? (dx / d) : (-dy / d);
    float ty = (d > 58.0f) ? (dy / d) : (dx / d);
    b->vx += tx * sp->thrust * 0.65f * dt;
    b->vy += ty * sp->thrust * 0.65f * dt;
    b->thrusting = true;

    apply_gravity_well(&b->x, &b->y, &b->vx, &b->vy, dt, 1.0f, b);
    b->vx *= (1.0f - 0.8f * dt);
    b->vy *= (1.0f - 0.8f * dt);
    b->x = wrap_coord(b->x + b->vx * dt, ARENA_W);
    b->y = wrap_coord(b->y + b->vy * dt, ARENA_H);

    if (d < 98.0f && fabsf(angle_diff(ang, b->ang)) < 0.35f && b->fire_cd <= 0.0f) {
        play_fire_primary(1);
    }
    if (d < 46.0f && b->spec_cd <= 0.0f && b->energy >= sp->spec_cost) {
        play_fire_special(1);
    }
}

static void tick_roids(float dt)
{
    for (int i = 0; i < MAX_ROIDS; i++) {
        roid_t *r = &W.roids[i];
        if (!r->active) continue;
        if (r->hit_t > 0.0f) r->hit_t -= dt;
        r->ang += r->spin * dt;
        apply_gravity_well(&r->x, &r->y, &r->vx, &r->vy, dt, 0.35f, NULL);
        r->x = wrap_coord(r->x + r->vx * dt, ARENA_W);
        r->y = wrap_coord(r->y + r->vy * dt, ARENA_H);

        /* Asteroid vs Player craft collision */
        for (int p = 0; p < 2; p++) {
            craft_t *c = &W.p[p];
            if (!c->active || !c->alive) continue;
            if (p == 1 && W.mp_active) continue; /* remote player simulates own collision */
            float dx = wrap_delta(c->x - r->x, ARENA_W);
            float dy = wrap_delta(c->y - r->y, ARENA_H);
            float rr = r->r + 5.0f;
            if (dx * dx + dy * dy < rr * rr) {
                float d = sqrtf(dx * dx + dy * dy + 0.1f);
                c->vx += (dx / d) * 65.0f;
                c->vy += (dy / d) * 65.0f;
                craft_take_damage(p, 8 + r->sz * 5, false, false);
                damage_roid(i, 12);
                break;
            }
        }
    }
}

static void tick_enemies(float dt)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_ship_t *e = &W.enemies[i];
        if (!e->active) continue;
        if (e->hit_t > 0.0f) e->hit_t -= dt;
        if (e->ion_t > 0.0f) e->ion_t -= dt;
        if (e->fire_cd > 0.0f) e->fire_cd -= dt;
        if (e->spec_cd > 0.0f) e->spec_cd -= dt;

        /* Enemy FTL shield recharge */
        if (e->shields < e->max_shields && e->ion_t <= 0.0f) {
            e->shd_charge += (e->is_boss ? 0.18f : 0.12f) * dt;
            if (e->shd_charge >= 1.0f) {
                e->shd_charge = 0.0f;
                e->shields++;
            }
        }

        /* Target closest visible player */
        int tgt = 0;
        float best_d2 = 1e9f;
        for (int p = 0; p < 2; p++) {
            if (!W.p[p].active || !W.p[p].alive || W.p[p].cloak_t > 0.0f) continue;
            float dx = wrap_delta(W.p[p].x - e->x, ARENA_W);
            float dy = wrap_delta(W.p[p].y - e->y, ARENA_H);
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) { best_d2 = d2; tgt = p; }
        }

        craft_t *pc = &W.p[tgt];
        float dx = wrap_delta(pc->x - e->x, ARENA_W);
        float dy = wrap_delta(pc->y - e->y, ARENA_H);
        float d  = sqrtf(dx * dx + dy * dy + 1.0f);
        float want_ang = (pc->cloak_t > 0.0f) ? (e->ang + 0.6f * dt) : atan2f(dy, dx);
        float turn = e->is_boss ? 2.4f : (e->kind == 0 ? 5.0f : 3.4f);
        e->ang += clampf(angle_diff(want_ang, e->ang), -turn * dt, turn * dt);

        float pref_dist = e->is_boss ? 62.0f : (e->kind == 2 ? 58.0f : 44.0f);
        float acc = e->is_boss ? 62.0f : (e->kind == 0 ? 105.0f : 82.0f);
        if (d > pref_dist) {
            e->vx += cosf(e->ang) * acc * dt;
            e->vy += sinf(e->ang) * acc * dt;
        } else {
            /* Orbit strafe */
            e->vx += (-dy / d) * acc * 0.7f * dt;
            e->vy += ( dx / d) * acc * 0.7f * dt;
        }

        apply_gravity_well(&e->x, &e->y, &e->vx, &e->vy, dt, e->is_boss ? 0.25f : 0.7f, NULL);
        e->vx *= (1.0f - 1.1f * dt);
        e->vy *= (1.0f - 1.1f * dt);
        e->x = wrap_coord(e->x + e->vx * dt, ARENA_W);
        e->y = wrap_coord(e->y + e->vy * dt, ARENA_H);

        /* Firing patterns */
        if (pc->cloak_t <= 0.0f && d < 120.0f && e->fire_cd <= 0.0f) {
            float ca = cosf(e->ang), sa = sinf(e->ang);
            if (e->is_boss) {
                /* Multi-turret Void Flagship burst */
                int shots = (e->phase >= 3) ? 5 : 3;
                for (int s = 0; s < shots; s++) {
                    float spread = ((float)s - 0.5f * (float)(shots - 1)) * 0.22f;
                    float a = e->ang + spread;
                    spawn_proj(PROJ_ENEMY, 2, e->x + cosf(a) * 12.0f, e->y + sinf(a) * 12.0f,
                               cosf(a) * 116.0f, sinf(a) * 116.0f, 11 + W.sector * 2, 1.4f, false);
                }
                e->fire_cd = (e->phase >= 3) ? 0.95f : 1.35f;
                wd_sfx(SFX_LASER);
            } else {
                spawn_proj(PROJ_ENEMY, 2, e->x + ca * 7.0f, e->y + sa * 7.0f,
                           ca * 122.0f, sa * 122.0f, 8 + e->kind * 3 + W.sector * 2, 1.2f, false);
                e->fire_cd = (e->kind == 0) ? 1.15f : 1.45f;
            }
        }

        /* Shield-piercing Missiles (Cruisers & Boss Phase 2+)! */
        if (pc->cloak_t <= 0.0f && d < 130.0f && e->spec_cd <= 0.0f &&
            (e->kind == 2 || (e->is_boss && e->phase >= 2))) {
            int count = (e->is_boss && e->phase >= 3) ? 2 : 1;
            for (int m = 0; m < count; m++) {
                float a = e->ang + (m == 0 ? 0.25f : -0.25f);
                spawn_proj(PROJ_MISSILE, 2, e->x + cosf(a) * 10.0f, e->y + sinf(a) * 10.0f,
                           cosf(a) * 95.0f, sinf(a) * 95.0f, 14 + W.sector * 2, 2.2f, true);
            }
            e->spec_cd = e->is_boss ? 3.2f : 4.6f;
            wd_sfx(SFX_SEEKER);
        }
    }
}

static void tick_drones(float dt)
{
    for (int i = 0; i < MAX_DRONES; i++) {
        drone_t *d = &W.drones[i];
        if (!d->active) continue;
        d->life -= dt;
        if (d->life <= 0.0f) { d->active = false; continue; }

        if (d->kind == 0) {
            /* Aegis autonomous orbital defense drone */
            craft_t *own = &W.p[d->owner];
            d->ang += 2.6f * dt;
            float tx = wrap_coord(own->x + cosf(d->ang) * 17.0f, ARENA_W);
            float ty = wrap_coord(own->y + sinf(d->ang) * 17.0f, ARENA_H);
            d->x = wrap_coord(d->x + wrap_delta(tx - d->x, ARENA_W) * clampf(dt * 8.0f, 0.0f, 1.0f), ARENA_W);
            d->y = wrap_coord(d->y + wrap_delta(ty - d->y, ARENA_H) * clampf(dt * 8.0f, 0.0f, 1.0f), ARENA_H);
            d->fire_cd -= dt;
            if (d->fire_cd <= 0.0f) {
                /* Shoot closest enemy or asteroid */
                float best_d2 = 95.0f * 95.0f;
                float fx = 0.0f, fy = 0.0f;
                bool found = false;
                if (W.duel_mode) {
                    craft_t *opp = &W.p[1 - d->owner];
                    if (opp->active && opp->alive && opp->cloak_t <= 0.0f) {
                        fx = wrap_delta(opp->x - d->x, ARENA_W);
                        fy = wrap_delta(opp->y - d->y, ARENA_H);
                        if (fx * fx + fy * fy < best_d2) found = true;
                    }
                } else {
                    for (int e = 0; e < MAX_ENEMIES; e++) {
                        if (!W.enemies[e].active) continue;
                        float ex = wrap_delta(W.enemies[e].x - d->x, ARENA_W);
                        float ey = wrap_delta(W.enemies[e].y - d->y, ARENA_H);
                        float ed2 = ex * ex + ey * ey;
                        if (ed2 < best_d2) { best_d2 = ed2; fx = ex; fy = ey; found = true; }
                    }
                }
                if (found) {
                    float a = atan2f(fy, fx);
                    spawn_proj(PROJ_LASER, d->owner, d->x, d->y, cosf(a) * 165.0f, sinf(a) * 165.0f, 9, 0.7f, false);
                    d->fire_cd = 0.55f;
                }
            }
        } else {
            /* Spectre Void Gravity Mine: pulls nearby enemies/asteroids then detonates! */
            d->vx *= (1.0f - 1.2f * dt);
            d->vy *= (1.0f - 1.2f * dt);
            d->x = wrap_coord(d->x + d->vx * dt, ARENA_W);
            d->y = wrap_coord(d->y + d->vy * dt, ARENA_H);
            bool boom = false;
            if (W.duel_mode) {
                craft_t *opp = &W.p[1 - d->owner];
                if (opp->active && opp->alive) {
                    float dx = wrap_delta(d->x - opp->x, ARENA_W);
                    float dy = wrap_delta(d->y - opp->y, ARENA_H);
                    float d2 = dx * dx + dy * dy;
                    if (d2 < 36.0f * 36.0f) {
                        opp->vx += dx * 2.2f * dt;
                        opp->vy += dy * 2.2f * dt;
                    }
                    if (d2 < 14.0f * 14.0f) boom = true;
                }
            } else {
                for (int e = 0; e < MAX_ENEMIES; e++) {
                    if (!W.enemies[e].active) continue;
                    float dx = wrap_delta(d->x - W.enemies[e].x, ARENA_W);
                    float dy = wrap_delta(d->y - W.enemies[e].y, ARENA_H);
                    float d2 = dx * dx + dy * dy;
                    if (d2 < 42.0f * 42.0f) {
                        W.enemies[e].vx += dx * 2.5f * dt;
                        W.enemies[e].vy += dy * 2.5f * dt;
                    }
                    if (d2 < 15.0f * 15.0f) boom = true;
                }
            }
            if (boom) {
                d->active = false;
                wd_sfx(SFX_EXPLODE);
                play_fx_ring(d->x, d->y, 32.0f, P_PURPLE, 0.38f);
                play_fx_sparks(d->x, d->y, P_PINK, 10);
                if (W.duel_mode) {
                    craft_take_damage(1 - d->owner, 28, true, true);
                } else {
                    for (int e = 0; e < MAX_ENEMIES; e++) {
                        if (!W.enemies[e].active) continue;
                        float dx = wrap_delta(W.enemies[e].x - d->x, ARENA_W);
                        float dy = wrap_delta(W.enemies[e].y - d->y, ARENA_H);
                        if (dx * dx + dy * dy < 36.0f * 36.0f) {
                            damage_enemy(e, 38, true, true, d->owner == 0);
                        }
                    }
                }
            }
        }
    }
}

static void tick_projs(float dt)
{
    for (int i = 0; i < MAX_PROJS; i++) {
        proj_t *pr = &W.projs[i];
        if (!pr->active) continue;
        pr->life -= dt;
        if (pr->life <= 0.0f) { pr->active = false; continue; }

        /* Homing steering for Spectre Seekers & Enemy Missiles */
        if (pr->kind == PROJ_SEEKER || pr->kind == PROJ_MISSILE) {
            float tx = 0.0f, ty = 0.0f;
            bool has_t = false;
            float best_d2 = 110.0f * 110.0f;
            if (pr->owner == 2) {
                if (W.p[0].active && W.p[0].alive && W.p[0].cloak_t <= 0.0f) {
                    tx = wrap_delta(W.p[0].x - pr->x, ARENA_W);
                    ty = wrap_delta(W.p[0].y - pr->y, ARENA_H);
                    has_t = (tx * tx + ty * ty < best_d2);
                }
            } else if (W.duel_mode) {
                craft_t *opp = &W.p[1 - pr->owner];
                if (opp->active && opp->alive && opp->cloak_t <= 0.0f) {
                    tx = wrap_delta(opp->x - pr->x, ARENA_W);
                    ty = wrap_delta(opp->y - pr->y, ARENA_H);
                    has_t = (tx * tx + ty * ty < best_d2);
                }
            } else {
                for (int e = 0; e < MAX_ENEMIES; e++) {
                    if (!W.enemies[e].active) continue;
                    float ex = wrap_delta(W.enemies[e].x - pr->x, ARENA_W);
                    float ey = wrap_delta(W.enemies[e].y - pr->y, ARENA_H);
                    float ed2 = ex * ex + ey * ey;
                    if (ed2 < best_d2) { best_d2 = ed2; tx = ex; ty = ey; has_t = true; }
                }
            }
            if (has_t) {
                float cur = atan2f(pr->vy, pr->vx);
                float spd = sqrtf(pr->vx * pr->vx + pr->vy * pr->vy);
                float want = atan2f(ty, tx);
                float turn = (pr->kind == PROJ_SEEKER) ? 5.2f : 2.3f;
                cur += clampf(angle_diff(want, cur), -turn * dt, turn * dt);
                pr->vx = cosf(cur) * spd;
                pr->vy = sinf(cur) * spd;
            }
        }

        pr->x = wrap_coord(pr->x + pr->vx * dt, ARENA_W);
        pr->y = wrap_coord(pr->y + pr->vy * dt, ARENA_H);

        /* Hit planet */
        if (W.planet.active) {
            float dx = wrap_delta(pr->x - W.planet.x, ARENA_W);
            float dy = wrap_delta(pr->y - W.planet.y, ARENA_H);
            if (dx * dx + dy * dy < W.planet.r * W.planet.r) {
                play_fx_sparks(pr->x, pr->y, P_ORANGE, 2);
                pr->active = false;
                continue;
            }
        }

        /* Hit asteroids */
        bool hit = false;
        for (int r = 0; r < MAX_ROIDS; r++) {
            if (!W.roids[r].active) continue;
            float dx = wrap_delta(pr->x - W.roids[r].x, ARENA_W);
            float dy = wrap_delta(pr->y - W.roids[r].y, ARENA_H);
            float rr = W.roids[r].r + 2.5f;
            if (dx * dx + dy * dy < rr * rr) {
                damage_roid(r, pr->dmg);
                pr->active = false;
                hit = true;
                break;
            }
        }
        if (hit) continue;

        /* Hit ships */
        if (pr->owner < 2) {
            if (W.duel_mode) {
                int opp = 1 - pr->owner;
                craft_t *c = &W.p[opp];
                if (c->active && c->alive) {
                    float dx = wrap_delta(pr->x - c->x, ARENA_W);
                    float dy = wrap_delta(pr->y - c->y, ARENA_H);
                    if (dx * dx + dy * dy < 9.5f * 9.5f) {
                        if (opp == 1 && W.mp_active) {
                            mp_send_hit(1, 0, pr->dmg, pr->pierce_shd, pr->kind == PROJ_ION);
                        } else {
                            craft_take_damage(opp, pr->dmg, pr->pierce_shd, pr->kind == PROJ_ION);
                        }
                        pr->active = false;
                    }
                }
            } else {
                for (int e = 0; e < MAX_ENEMIES; e++) {
                    if (!W.enemies[e].active) continue;
                    float er = W.enemies[e].is_boss ? 15.0f : 9.0f;
                    float dx = wrap_delta(pr->x - W.enemies[e].x, ARENA_W);
                    float dy = wrap_delta(pr->y - W.enemies[e].y, ARENA_H);
                    if (dx * dx + dy * dy < er * er) {
                        damage_enemy(e, pr->dmg, pr->pierce_shd, pr->kind == PROJ_ION, pr->owner == 0);
                        pr->active = false;
                        break;
                    }
                }
            }
        } else {
            /* Enemy projectile vs players */
            for (int p = 0; p < 2; p++) {
                craft_t *c = &W.p[p];
                if (!c->active || !c->alive) continue;
                if (p == 1 && W.mp_active) continue;
                float dx = wrap_delta(pr->x - c->x, ARENA_W);
                float dy = wrap_delta(pr->y - c->y, ARENA_H);
                if (dx * dx + dy * dy < 8.5f * 8.5f) {
                    craft_take_damage(p, pr->dmg, pr->pierce_shd, false);
                    pr->active = false;
                    break;
                }
            }
        }
    }
}

static void tick_pickups_and_fx(float dt)
{
    for (int i = 0; i < MAX_PICKUPS; i++) {
        pickup_t *pk = &W.pickups[i];
        if (!pk->active) continue;
        pk->life -= dt;
        if (pk->life <= 0.0f) { pk->active = false; continue; }
        pk->vx *= (1.0f - 1.5f * dt);
        pk->vy *= (1.0f - 1.5f * dt);

        /* Magnetic tractor beam toward player ship */
        float dx = wrap_delta(W.p[0].x - pk->x, ARENA_W);
        float dy = wrap_delta(W.p[0].y - pk->y, ARENA_H);
        float d2 = dx * dx + dy * dy;
        if (d2 < 38.0f * 38.0f) {
            float d = sqrtf(d2 + 0.1f);
            pk->vx += (dx / d) * 165.0f * dt;
            pk->vy += (dy / d) * 165.0f * dt;
        }
        pk->x = wrap_coord(pk->x + pk->vx * dt, ARENA_W);
        pk->y = wrap_coord(pk->y + pk->vy * dt, ARENA_H);

        if (d2 < 12.0f * 12.0f) {
            pk->active = false;
            wd_sfx(SFX_SCRAP);
            if (pk->kind == 0) {
                W.scrap += pk->val;
                W.beacon_scrap += pk->val;
                W.sv.total_scrap += (uint32_t)pk->val;
                W.dirty_save = true;
                char t[24];
                snprintf(t, sizeof(t), "+%d SCRAP", pk->val);
                play_fx_text(pk->x, pk->y - 6.0f, t, P_GOLD);
            } else if (pk->kind == 1) {
                W.p[0].energy = clampf(W.p[0].energy + 38.0f, 0.0f, W.p[0].max_energy);
                play_fx_text(pk->x, pk->y - 6.0f, "+ENERGY", P_CYAN);
            } else {
                W.p[0].hull += 22;
                if (W.p[0].hull > W.p[0].max_hull) W.p[0].hull = W.p[0].max_hull;
                play_fx_text(pk->x, pk->y - 6.0f, "+HULL", P_GREEN);
            }
        }
    }

    for (int i = 0; i < MAX_FX; i++) {
        fx_t *f = &W.fx[i];
        if (!f->active) continue;
        f->t += dt;
        if (f->t >= f->dur) { f->active = false; continue; }
        f->x = wrap_coord(f->x + f->vx * dt, ARENA_W);
        f->y = wrap_coord(f->y + f->vy * dt, ARENA_H);
        if (f->kind == 1) {
            f->r = 2.0f + (f->max_r - 2.0f) * (f->t / f->dur);
        }
    }
}

void play_tick(float dt)
{
    if (W.shake_t > 0.0f) W.shake_t -= dt;

    tick_player_craft(dt);
    tick_duel_bot(dt);
    tick_roids(dt);
    tick_enemies(dt);
    tick_drones(dt);
    tick_projs(dt);
    tick_pickups_and_fx(dt);

    /* Check Beacon Clear condition in Campaign */
    if (!W.duel_mode && W.mode == MODE_PLAY) {
        int alive_enemies = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) if (W.enemies[i].active) alive_enemies++;
        int alive_big_roids = 0;
        if (W.beacons[W.cur_bcn].kind == BCN_ASTEROIDS) {
            for (int i = 0; i < MAX_ROIDS; i++) if (W.roids[i].active && W.roids[i].sz >= 1) alive_big_roids++;
        }
        if (alive_enemies == 0 && alive_big_roids == 0) {
            W.clear_t += dt;
            if (W.clear_t >= 1.15f) {
                /* Auto-scoop remaining scrap pickups on beacon clear */
                for (int i = 0; i < MAX_PICKUPS; i++) {
                    if (W.pickups[i].active && W.pickups[i].kind == 0) {
                        W.scrap += W.pickups[i].val;
                        W.beacon_scrap += W.pickups[i].val;
                        W.pickups[i].active = false;
                    }
                }
                int bonus = 10 + W.sector * 4;
                W.scrap += bonus;
                W.beacon_scrap += bonus;
                W.beacons[W.cur_bcn].cleared = true;

                if (W.beacons[W.cur_bcn].kind == BCN_BOSS) {
                    if (W.sector + 1 >= MAX_SECTORS) {
                        W.sv.best_sector = MAX_SECTORS;
                        W.sv.flagships_slain++;
                        W.dirty_save = true;
                        W.in_run = false;
                        W.mode = MODE_VICTORY;
                        W.mode_t = 0.0f;
                        wd_sfx(SFX_VICTORY);
                        wd_set_bgm(BGM_VICTORY);
                        return;
                    }
                    if (W.sector + 1 > W.sv.best_sector) {
                        W.sv.best_sector = (uint8_t)(W.sector + 1);
                        W.dirty_save = true;
                    }
                }
                W.mode = MODE_CLEAR;
                W.mode_t = 0.0f;
                wd_sfx(SFX_VICTORY);
            }
        }
    }
}
