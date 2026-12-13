// Crypt Rush 60 Hz fast-paced dungeon gameplay: movement, auto-aim, 4 Class Skills, Spawners, Bosses & Chests.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void play_fx_ring(float x, float y, float max_r, uint8_t col, float dur)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!G.fx[i].active) {
            fx_t *f = &G.fx[i];
            memset(f, 0, sizeof(*f));
            f->active = true;
            f->kind = 1;
            f->col = col;
            f->x = x; f->y = y;
            f->r = 3.0f;
            f->max_r = max_r;
            f->dur = dur;
            return;
        }
    }
}

void play_fx_text(float x, float y, const char *txt, uint8_t col)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!G.fx[i].active) {
            fx_t *f = &G.fx[i];
            memset(f, 0, sizeof(*f));
            f->active = true;
            f->kind = 2;
            f->col = col;
            f->x = x; f->y = y;
            f->vy = -18.0f;
            f->dur = 0.85f;
            snprintf(f->text, sizeof(f->text), "%.18s", txt);
            return;
        }
    }
}

void play_fx_sparks(float x, float y, uint8_t col, int count)
{
    for (int k = 0; k < count; k++) {
        for (int i = 0; i < MAX_FX; i++) {
            if (!G.fx[i].active) {
                fx_t *f = &G.fx[i];
                memset(f, 0, sizeof(*f));
                f->active = true;
                f->kind = 0;
                f->col = col;
                f->x = x; f->y = y;
                float a = cr_frand() * 6.28318f;
                float s = 18.0f + cr_frand() * 44.0f;
                f->vx = cosf(a) * s;
                f->vy = sinf(a) * s;
                f->dur = 0.25f + cr_frand() * 0.25f;
                break;
            }
        }
    }
}

static bool tile_blocked_at(float wx, float wy, float r)
{
    int x0 = (int)floorf((wx - r) / TILE_PX);
    int x1 = (int)floorf((wx + r) / TILE_PX);
    int y0 = (int)floorf((wy - r) / TILE_PX);
    int y1 = (int)floorf((wy + r) / TILE_PX);
    for (int ty = y0; ty <= y1; ty++) {
        for (int tx = x0; tx <= x1; tx++) {
            if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H) return true;
            if (dungeon_is_solid(G.tiles[ty][tx])) return true;
        }
    }
    return false;
}

static void move_with_slide(float *x, float *y, float dx, float dy, float r)
{
    float nx = *x + dx;
    if (!tile_blocked_at(nx, *y, r)) *x = nx;
    float ny = *y + dy;
    if (!tile_blocked_at(*x, ny, r)) *y = ny;
}

static void spawn_proj(uint8_t kind, uint8_t owner, uint8_t tier, uint8_t pierce, bool splash,
                       float x, float y, float vx, float vy, float life, int dmg)
{
    for (int i = 0; i < MAX_PROJS; i++) {
        if (!G.projs[i].active) {
            proj_t *pr = &G.projs[i];
            pr->active = true;
            pr->kind = kind;
            pr->owner = owner;
            pr->tier = tier;
            pr->pierce = pierce;
            pr->splash = splash;
            pr->x = x; pr->y = y;
            pr->vx = vx; pr->vy = vy;
            pr->life = life;
            pr->dmg = dmg;
            return;
        }
    }
}

static void spawn_enemy(uint8_t kind, float x, float y)
{
    int active_n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.enemies[i].active) active_n++;
    if (active_n >= 18 + G.floor * 3) return;

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!G.enemies[i].active) {
            enemy_t *e = &G.enemies[i];
            memset(e, 0, sizeof(*e));
            e->active = true;
            e->kind = kind;
            e->x = x; e->y = y;
            float fscale = 1.0f + G.floor * 0.28f;
            switch (kind) {
            case EN_GOBLIN:      e->max_hp = (int)(22 * fscale); e->spd = 46.0f; e->dmg = 8 + G.floor * 2; break;
            case EN_SKELETON:    e->max_hp = (int)(34 * fscale); e->spd = 34.0f; e->dmg = 11 + G.floor * 2; break;
            case EN_SLIME:       e->max_hp = (int)(30 * fscale); e->spd = 28.0f; e->dmg = 10 + G.floor * 3; break;
            case EN_WRAITH:      e->max_hp = (int)(32 * fscale); e->spd = 38.0f; e->dmg = 12 + G.floor * 3; break;
            case EN_GOLEM:       e->max_hp = (int)(66 * fscale); e->spd = 24.0f; e->dmg = 16 + G.floor * 3; break;
            default: /* DARK_KNIGHT */
                                 e->max_hp = (int)(58 * fscale); e->spd = 40.0f; e->dmg = 18 + G.floor * 4; break;
            }
            e->hp = e->max_hp;
            e->atk_cd = 0.8f + cr_frand() * 0.8f;
            return;
        }
    }
}

static void damage_player(player_t *p, int raw_dmg)
{
    if (!p->active || !p->alive || p->invuln_t > 0 || p->dash_t > 0) return;
    const armor_def_t *ar = loot_armor(p->cls, p->arm);
    int dmg = raw_dmg * (100 - ar->def_pct) / 100;
    if (p->shield_t > 0) dmg = dmg / 3;
    if (dmg < 1) dmg = 1;
    p->hp -= dmg;
    p->hit_t = 0.22f;
    p->invuln_t = 0.55f;
    G.shake_t = 0.14f;
    cr_sfx(SFX_HURT);
    char b[12];
    snprintf(b, sizeof(b), "-%d", dmg);
    play_fx_text(p->x, p->y - 8, b, P_RED);
    play_fx_sparks(p->x, p->y, P_RED, 5);
    if (p->hp <= 0) {
        p->hp = 0;
        p->alive = false;
        p->revive_t = 0;
        play_fx_ring(p->x, p->y, 20.0f, P_RED, 0.45f);
        if (!G.mp_active || !G.p[1].active || !G.p[1].alive) {
            cr_sfx(SFX_GAMEOVER);
            G.mode = MODE_GAMEOVER;
            G.mode_t = 0;
            G.dirty_save = true;
        } else {
            cr_banner("HERO FALLEN!", "ALLY CAN REVIVE!", P_RED, 2.5f);
        }
    }
}

static void damage_enemy(int idx, int dmg, float kbx, float kby, bool from_local)
{
    if (idx < 0 || idx >= MAX_ENEMIES || !G.enemies[idx].active) return;
    enemy_t *e = &G.enemies[idx];
    e->hp -= dmg;
    e->hit_t = 0.15f;
    move_with_slide(&e->x, &e->y, kbx, kby, 4.0f);
    bool killed = e->hp <= 0;
    if (from_local && G.mp_active) mp_send_hit(0, (uint8_t)idx, dmg, killed);
    if (killed) {
        e->active = false;
        G.run_kills++;
        G.sv.kills++;
        int gld = 6 + G.floor * 3;
        G.run_gold += gld;
        G.sv.gold += (uint32_t)gld;
        cr_sfx(SFX_KILL);
        play_fx_sparks(e->x, e->y, P_GOLD, 6);
        /* Chance to drop health food on kill when player is hurt */
        int tx = (int)(e->x / TILE_PX), ty = (int)(e->y / TILE_PX);
        if (tx > 0 && tx < MAP_W - 1 && ty > 0 && ty < MAP_H - 1 && G.tiles[ty][tx] == T_FLOOR) {
            if (G.p[0].hp < G.p[0].max_hp / 2 && (cr_rand() % 7) == 0) {
                G.tiles[ty][tx] = T_FOOD;
            } else if ((cr_rand() % 9) == 0) {
                G.tiles[ty][tx] = T_GOLD;
            }
        }
    } else {
        cr_sfx(SFX_HIT);
        play_fx_sparks(e->x, e->y, P_WHITE, 2);
    }
}

static void damage_spawner(int idx, int dmg, bool from_local)
{
    if (idx < 0 || idx >= MAX_SPAWNERS || !G.spawners[idx].active) return;
    spawner_t *s = &G.spawners[idx];
    s->hp -= dmg;
    s->hit_t = 0.16f;
    bool killed = s->hp <= 0;
    if (from_local && G.mp_active) mp_send_hit(1, (uint8_t)idx, dmg, killed);
    if (killed) {
        s->active = false;
        G.run_gold += 25;
        G.sv.gold += 25;
        G.shake_t = 0.18f;
        cr_sfx(SFX_SPAWNER);
        play_fx_ring(s->x, s->y, 24.0f, P_ORANGE, 0.35f);
        play_fx_sparks(s->x, s->y, P_GOLD, 10);
        play_fx_text(s->x, s->y - 8, "DESTROYED!", P_GOLD);
    } else {
        cr_sfx(SFX_HIT);
    }
}

static void damage_boss(int dmg, bool from_local)
{
    if (!G.boss.active || G.boss.dead) return;
    G.boss.awake = true;
    G.boss.hp -= dmg;
    G.boss.hit_t = 0.14f;
    bool killed = G.boss.hp <= 0;
    if (from_local && G.mp_active) mp_send_hit(2, 0, dmg, killed);
    if (killed) {
        G.boss.hp = 0;
        G.boss.dead = true;
        G.boss.active = false;
        G.sv.bosses_slain++;
        G.run_gold += 100 + G.floor * 50;
        G.sv.gold += (uint32_t)(100 + G.floor * 50);
        G.shake_t = 0.45f;
        cr_sfx(SFX_FLOOR_CLEAR);
        play_fx_ring(G.boss.x, G.boss.y, 44.0f, P_GOLD, 0.65f);
        play_fx_sparks(G.boss.x, G.boss.y, P_GOLD, 18);

        /* Spawn Boss Gold Chest right where Boss fell + unlock Exit Stairs! */
        int btx = clampf(G.boss.x / TILE_PX, 15, 24);
        int bty = clampf(G.boss.y / TILE_PX, 3, 8);
        if (G.tiles[bty][btx] == T_FLOOR) G.tiles[bty][btx] = T_GOLD_CHEST;
        for (int y = 0; y < MAP_H; y++) {
            for (int x = 0; x < MAP_W; x++) {
                if (G.tiles[y][x] == T_EXIT_LOCKED) G.tiles[y][x] = T_EXIT_OPEN;
            }
        }
        cr_banner("BOSS SLAIN!", "GRAB CHEST & STAIRS!", P_GOLD, 3.2f);
        cr_set_bgm(BGM_VICTORY);
        G.dirty_save = true;
    } else {
        cr_sfx(SFX_HIT);
    }
}

static void detonate_barrel(int tx, int ty, bool from_local)
{
    if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H || G.tiles[ty][tx] != T_BARREL) return;
    G.tiles[ty][tx] = T_FLOOR;
    if (from_local && G.mp_active) mp_send_tile(tx, ty, T_FLOOR);
    float cx = (tx + 0.5f) * TILE_PX, cy = (ty + 0.5f) * TILE_PX;
    G.shake_t = 0.28f;
    cr_sfx(SFX_SPAWNER);
    play_fx_ring(cx, cy, 42.0f, P_ORANGE, 0.4f);
    play_fx_sparks(cx, cy, P_LAVA_LT, 14);
    play_fx_text(cx, cy - 8, "BOOM!", P_ORANGE);

    /* Blast nearby enemies, spawners, boss, cracked walls, and chain-detonate barrels! */
    for (int y = ty - 2; y <= ty + 2; y++) {
        for (int x = tx - 2; x <= tx + 2; x++) {
            if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
            if (G.tiles[y][x] == T_CRACKED) {
                G.tiles[y][x] = T_FLOOR;
                if (from_local && G.mp_active) mp_send_tile(x, y, T_FLOOR);
                play_fx_sparks((x + 0.5f) * TILE_PX, (y + 0.5f) * TILE_PX, P_STONE_LT, 6);
            } else if (G.tiles[y][x] == T_BARREL && (x != tx || y != ty)) {
                detonate_barrel(x, y, from_local);
            }
        }
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!G.enemies[i].active) continue;
        float dx = G.enemies[i].x - cx, dy = G.enemies[i].y - cy;
        if (dx * dx + dy * dy <= 44.0f * 44.0f) damage_enemy(i, 65 + G.floor * 18, dx * 0.25f, dy * 0.25f, from_local);
    }
    for (int i = 0; i < MAX_SPAWNERS; i++) {
        if (!G.spawners[i].active) continue;
        float dx = G.spawners[i].x - cx, dy = G.spawners[i].y - cy;
        if (dx * dx + dy * dy <= 44.0f * 44.0f) damage_spawner(i, 70 + G.floor * 20, from_local);
    }
    if (G.boss.active && !G.boss.dead) {
        float dx = G.boss.x - cx, dy = G.boss.y - cy;
        if (dx * dx + dy * dy <= 48.0f * 48.0f) damage_boss(65 + G.floor * 20, from_local);
    }
}

static void open_chest_local(int tx, int ty, bool gold_chest, bool sync_peer)
{
    if (tx >= 0 && ty >= 0 && tx < MAP_W && ty < MAP_H) {
        G.tiles[ty][tx] = T_FLOOR;
        if (sync_peer && G.mp_active) mp_send_tile(tx, ty, T_FLOOR);
    }
    if (sync_peer && G.mp_active) mp_send_chest(gold_chest);

    uint8_t cls = 0, tier = 0;
    bool is_arm = false;
    int bonus_gold = 0;
    loot_open_chest(gold_chest, &cls, &is_arm, &tier, &bonus_gold);
    cr_sfx(SFX_CHEST);
    float cx = (tx >= 0) ? (tx + 0.5f) * TILE_PX : G.p[0].x;
    float cy = (ty >= 0) ? (ty + 0.5f) * TILE_PX : G.p[0].y;
    play_fx_ring(cx, cy, 28.0f, gold_chest ? P_GOLD : P_CYAN, 0.45f);
    play_fx_sparks(cx, cy, P_GOLD, 14);

    if (tier < LOOT_TIERS) {
        const class_info_t *ci = loot_class_info(cls);
        const char *iname = is_arm ? loot_armor(cls, tier)->name : loot_weapon(cls, tier)->name;
        char l1[28], l2[28];
        snprintf(l1, sizeof(l1), "%s %s!", is_arm ? "ARMOR" : "WEAPON", ci->name);
        snprintf(l2, sizeof(l2), "%s +%dG", iname, bonus_gold);
        cr_banner(l1, l2, is_arm ? P_CYAN : P_GOLD, 3.0f);
        play_fx_text(cx, cy - 10, iname, P_GOLD);
    } else {
        char l2[28];
        snprintf(l2, sizeof(l2), "+%d GOLD JACKPOT!", bonus_gold);
        cr_banner("ALL GEAR MAXED!", l2, P_GOLD, 2.5f);
        play_fx_text(cx, cy - 10, "+GOLD!", P_GOLD);
    }
}

void play_apply_remote_tile(int tx, int ty, uint8_t new_tile)
{
    if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H) return;
    G.tiles[ty][tx] = new_tile;
}

void play_apply_remote_hit(uint8_t target_type, uint8_t idx, int dmg, bool killed)
{
    if (target_type == 0) {
        if (idx < MAX_ENEMIES && G.enemies[idx].active) {
            if (killed) G.enemies[idx].hp = 1;
            damage_enemy(idx, dmg, 0, 0, false);
        }
    } else if (target_type == 1) {
        if (idx < MAX_SPAWNERS && G.spawners[idx].active) {
            if (killed) G.spawners[idx].hp = 1;
            damage_spawner(idx, dmg, false);
        }
    } else if (target_type == 2) {
        if (G.boss.active && !G.boss.dead) {
            if (killed) G.boss.hp = 1;
            damage_boss(dmg, false);
        }
    }
}

void play_apply_remote_skill(uint8_t cls, float x, float y)
{
    if (cls == CLS_KNIGHT) {
        play_fx_ring(x, y, 36.0f, P_CYAN, 0.35f);
        /* Co-Op Knight Aegis shields local hero too! */
        if (G.p[0].alive) {
            G.p[0].shield_t = 3.5f;
            play_fx_text(G.p[0].x, G.p[0].y - 10, "AEGIS!", P_CYAN);
        }
    } else if (cls == CLS_CLERIC) {
        play_fx_ring(x, y, 44.0f, P_GREEN, 0.45f);
        /* Co-Op Cleric Sanctuary heals & revives local hero! */
        if (!G.p[0].alive) {
            G.p[0].alive = true;
            G.p[0].hp = G.p[0].max_hp / 2;
            G.p[0].invuln_t = 1.5f;
            cr_sfx(SFX_REVIVE);
            cr_banner("ALLY REVIVED YOU!", "CLERIC SANCTUARY!", P_GREEN, 2.2f);
        } else {
            G.p[0].hp = G.p[0].hp + 65 > G.p[0].max_hp ? G.p[0].max_hp : G.p[0].hp + 65;
            play_fx_text(G.p[0].x, G.p[0].y - 10, "+65 HEAL", P_GREEN);
        }
    } else if (cls == CLS_MAGE) {
        play_fx_ring(x, y, 52.0f, P_PURPLE, 0.45f);
    } else {
        play_fx_ring(x, y, 22.0f, P_GREEN, 0.3f);
    }
}

void play_trigger_skill(int pidx)
{
    if (pidx != 0) return;
    player_t *p = &G.p[0];
    if (!p->active || !p->alive || p->skill_cd > 0) return;
    p->skill_cd = p->skill_max_cd;
    cr_sfx(SFX_SKILL);
    if (G.mp_active) mp_send_skill(p->cls, p->x, p->y);

    int tier_bonus = p->wep * 16 + p->arm * 8;
    switch (p->cls) {
    case CLS_KNIGHT:
        /* AEGIS SLAM: shockwave stun + destroy enemy bullets + 3.5s party shield! */
        p->shield_t = 3.5f;
        G.shake_t = 0.22f;
        play_fx_ring(p->x, p->y, 38.0f, P_CYAN, 0.38f);
        play_fx_text(p->x, p->y - 12, "AEGIS SLAM!", P_CYAN);
        for (int i = 0; i < MAX_PROJS; i++) {
            if (G.projs[i].active && G.projs[i].owner == 2) {
                float dx = G.projs[i].x - p->x, dy = G.projs[i].y - p->y;
                if (dx * dx + dy * dy <= 42.0f * 42.0f) G.projs[i].active = false;
            }
        }
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!G.enemies[i].active) continue;
            float dx = G.enemies[i].x - p->x, dy = G.enemies[i].y - p->y;
            if (dx * dx + dy * dy <= 40.0f * 40.0f) {
                G.enemies[i].stun_t = 1.6f;
                damage_enemy(i, 44 + tier_bonus, dx * 0.35f, dy * 0.35f, true);
            }
        }
        for (int i = 0; i < MAX_SPAWNERS; i++) {
            if (!G.spawners[i].active) continue;
            float dx = G.spawners[i].x - p->x, dy = G.spawners[i].y - p->y;
            if (dx * dx + dy * dy <= 40.0f * 40.0f) damage_spawner(i, 48 + tier_bonus, true);
        }
        if (G.boss.active && !G.boss.dead) {
            float dx = G.boss.x - p->x, dy = G.boss.y - p->y;
            if (dx * dx + dy * dy <= 46.0f * 46.0f) {
                G.boss.stun_t = 1.0f;
                damage_boss(52 + tier_bonus, true);
            }
        }
        break;

    case CLS_RANGER:
        /* VOLLEY DASH: quick invulnerable dash + 5-arrow piercing fan volley! */
        p->dash_t = 0.24f;
        play_fx_ring(p->x, p->y, 20.0f, P_GREEN, 0.26f);
        play_fx_text(p->x, p->y - 12, "VOLLEY!", P_GREEN);
        {
            float base_a = atan2f(p->fy, p->fx);
            int dmg = loot_weapon(p->cls, p->wep)->dmg + 10 + p->wep * 6;
            for (int k = -2; k <= 2; k++) {
                float a = base_a + k * 0.20f;
                spawn_proj(PROJ_ARROW, 0, p->wep, 2, false,
                           p->x, p->y, cosf(a) * 165.0f, sinf(a) * 165.0f, 0.72f, dmg);
            }
        }
        break;

    case CLS_MAGE:
        /* NOVA BLAST: huge 52px arcane blast melting spawners, cracked walls & bosses! */
        G.shake_t = 0.26f;
        play_fx_ring(p->x, p->y, 52.0f, P_PURPLE, 0.45f);
        play_fx_sparks(p->x, p->y, P_PINK, 16);
        play_fx_text(p->x, p->y - 12, "NOVA BLAST!", P_PINK);
        {
            int ptx = (int)(p->x / TILE_PX), pty = (int)(p->y / TILE_PX);
            for (int y = pty - 3; y <= pty + 3; y++) {
                for (int x = ptx - 3; x <= ptx + 3; x++) {
                    if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
                    if (G.tiles[y][x] == T_CRACKED) {
                        G.tiles[y][x] = T_FLOOR;
                        if (G.mp_active) mp_send_tile(x, y, T_FLOOR);
                    } else if (G.tiles[y][x] == T_BARREL) {
                        detonate_barrel(x, y, true);
                    }
                }
            }
        }
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!G.enemies[i].active) continue;
            float dx = G.enemies[i].x - p->x, dy = G.enemies[i].y - p->y;
            if (dx * dx + dy * dy <= 54.0f * 54.0f) {
                G.enemies[i].stun_t = 1.0f;
                damage_enemy(i, 58 + tier_bonus, dx * 0.2f, dy * 0.2f, true);
            }
        }
        for (int i = 0; i < MAX_SPAWNERS; i++) {
            if (!G.spawners[i].active) continue;
            float dx = G.spawners[i].x - p->x, dy = G.spawners[i].y - p->y;
            if (dx * dx + dy * dy <= 54.0f * 54.0f) damage_spawner(i, 66 + tier_bonus, true);
        }
        if (G.boss.active && !G.boss.dead) {
            float dx = G.boss.x - p->x, dy = G.boss.y - p->y;
            if (dx * dx + dy * dy <= 58.0f * 58.0f) damage_boss(68 + tier_bonus, true);
        }
        break;

    case CLS_CLERIC:
        /* SANCTUARY: heals self + party + radiant smite wave! */
        {
            int heal = 65 + p->arm * 15;
            p->hp = p->hp + heal > p->max_hp ? p->max_hp : p->hp + heal;
            play_fx_ring(p->x, p->y, 44.0f, P_GOLD, 0.45f);
            play_fx_sparks(p->x, p->y, P_GREEN, 12);
            play_fx_text(p->x, p->y - 12, "SANCTUARY!", P_GREEN);
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (!G.enemies[i].active) continue;
                float dx = G.enemies[i].x - p->x, dy = G.enemies[i].y - p->y;
                if (dx * dx + dy * dy <= 46.0f * 46.0f) {
                    damage_enemy(i, 42 + tier_bonus, dx * 0.3f, dy * 0.3f, true);
                }
            }
            for (int i = 0; i < MAX_SPAWNERS; i++) {
                if (!G.spawners[i].active) continue;
                float dx = G.spawners[i].x - p->x, dy = G.spawners[i].y - p->y;
                if (dx * dx + dy * dy <= 46.0f * 46.0f) damage_spawner(i, 46 + tier_bonus, true);
            }
            if (G.boss.active && !G.boss.dead) {
                float dx = G.boss.x - p->x, dy = G.boss.y - p->y;
                if (dx * dx + dy * dy <= 50.0f * 50.0f) damage_boss(50 + tier_bonus, true);
            }
        }
        break;
    }
}

static bool find_auto_aim(const player_t *p, float range, float *ax, float *ay)
{
    float best_d2 = range * range;
    bool found = false;

    if (G.boss.active && !G.boss.dead) {
        float dx = G.boss.x - p->x, dy = G.boss.y - p->y, d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; *ax = dx; *ay = dy; found = true; }
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!G.enemies[i].active) continue;
        float dx = G.enemies[i].x - p->x, dy = G.enemies[i].y - p->y, d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; *ax = dx; *ay = dy; found = true; }
    }
    for (int i = 0; i < MAX_SPAWNERS; i++) {
        if (!G.spawners[i].active) continue;
        float dx = G.spawners[i].x - p->x, dy = G.spawners[i].y - p->y, d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; *ax = dx; *ay = dy; found = true; }
    }
    /* Also auto-target nearby cracked walls or explosive barrels within 48 px! */
    if (!found) {
        int ptx = (int)(p->x / TILE_PX), pty = (int)(p->y / TILE_PX);
        float br = 46.0f * 46.0f;
        for (int ty = pty - 3; ty <= pty + 3; ty++) {
            for (int tx = ptx - 3; tx <= ptx + 3; tx++) {
                if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H) continue;
                uint8_t tl = G.tiles[ty][tx];
                if (tl == T_BARREL || tl == T_CRACKED) {
                    float dx = (tx + 0.5f) * TILE_PX - p->x, dy = (ty + 0.5f) * TILE_PX - p->y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < br) { br = d2; *ax = dx; *ay = dy; found = true; }
                }
            }
        }
    }
    return found;
}

void play_reveal_around(float wx, float wy)
{
    int cx = (int)(wx / TILE_PX), cy = (int)(wy / TILE_PX);
    for (int dy = -5; dy <= 5; dy++) {
        int ty = cy + dy;
        if (ty < 0 || ty >= MAP_H) continue;
        for (int dx = -5; dx <= 5; dx++) {
            int tx = cx + dx;
            if (tx < 0 || tx >= MAP_W) continue;
            if (dx * dx + dy * dy <= 24) G.explored[ty][tx] = 1;
        }
    }
}

void play_trigger_attack(void)
{
    player_t *p = &G.p[0];
    if (!p->active || !p->alive || p->atk_cd > 0) return;

    const weapon_def_t *w = loot_weapon(p->cls, p->wep);
    float ax = p->fx, ay = p->fy;
    /* Auto-aim nearest visible enemy/spawner/barrel/boss; if none, strike in current facing direction! */
    if (find_auto_aim(p, w->range + 18.0f, &ax, &ay)) {
        float d = sqrtf(ax * ax + ay * ay);
        if (d > 0.01f) { ax /= d; ay /= d; }
        p->fx = ax; p->fy = ay;
    } else {
        float d = sqrtf(ax * ax + ay * ay);
        if (d < 0.01f) { ax = 1.0f; ay = 0.0f; }
        else { ax /= d; ay /= d; }
    }
    p->atk_cd = 1.0f / w->rate;

    float spd = 130.0f;
    uint8_t pkind = PROJ_KNIGHT;
    bool splash = false;
    switch (p->cls) {
    case CLS_KNIGHT: pkind = PROJ_KNIGHT; spd = 118.0f; cr_sfx(SFX_SLASH); break;
    case CLS_RANGER: pkind = PROJ_ARROW;  spd = 175.0f; cr_sfx(SFX_ARROW); break;
    case CLS_MAGE:   pkind = PROJ_ARCANE; spd = 122.0f; splash = (p->wep >= 1); cr_sfx(SFX_MAGIC); break;
    case CLS_CLERIC: pkind = PROJ_HOLY;   spd = 132.0f; splash = (p->wep >= 2); cr_sfx(SFX_HOLY); break;
    }

    float life = w->range / spd;
    float base_a = atan2f(ay, ax);
    int n = w->spread;
    for (int i = 0; i < n; i++) {
        float off = (n == 1) ? 0.0f : ((float)i - (float)(n - 1) * 0.5f) * 0.22f;
        float a = base_a + off;
        spawn_proj(pkind, 0, p->wep, w->pierce, splash,
                   p->x + cosf(a) * 5.0f, p->y + sinf(a) * 5.0f,
                   cosf(a) * spd, sinf(a) * spd, life, w->dmg);
    }
    if (p->cls == CLS_KNIGHT || p->cls == CLS_CLERIC) {
        play_fx_sparks(p->x + ax * 8.0f, p->y + ay * 8.0f, w->col, 3);
    }
}

void play_enter_floor(int floor)
{
    dungeon_generate(floor, G.rng);
    play_reveal_around(G.p[0].x, G.p[0].y);
    if (G.p[1].active) play_reveal_around(G.p[1].x, G.p[1].y);
    G.gyro_need_zero = true;
    G.atk_tap = false;
    G.atk_hold = false;
    if (floor + 1 > G.sv.best_floor) {
        G.sv.best_floor = (uint8_t)(floor + 1);
        G.dirty_save = true;
    }
    G.mode = MODE_FLOOR_INTRO;
    G.mode_t = 0;
    cr_set_bgm((floor % 2 == 0) ? BGM_CRYPT : BGM_DEEP);
}

void play_start_run(uint8_t cls, int start_floor)
{
    G.in_run = true;
    G.run_gold = 0;
    G.run_kills = 0;
    G.run_chests = 0;
    G.run_time = 0;
    G.hunger_t = 0;

    player_t *p = &G.p[0];
    memset(p, 0, sizeof(*p));
    p->active = true;
    p->alive = true;
    p->cls = cls < CLS_COUNT ? cls : 0;
    p->wep = G.sv.eq_wep[p->cls];
    p->arm = G.sv.eq_arm[p->cls];
    G.sv.cls = p->cls;
    loot_apply_player_stats(p, true);

    if (G.mp_active) {
        player_t *p2 = &G.p[1];
        memset(p2, 0, sizeof(*p2));
        p2->active = true;
        p2->alive = true;
        p2->cls = G.mp_peer_cls < CLS_COUNT ? G.mp_peer_cls : CLS_MAGE;
        p2->wep = G.mp_peer_wep < LOOT_TIERS ? G.mp_peer_wep : 0;
        p2->arm = G.mp_peer_arm < LOOT_TIERS ? G.mp_peer_arm : 0;
        loot_apply_player_stats(p2, true);
    }

    play_enter_floor(start_floor);
}

static void check_tile_interactions(player_t *p)
{
    int ptx = (int)(p->x / TILE_PX), pty = (int)(p->y / TILE_PX);
    if (ptx < 0 || ptx >= MAP_W || pty < 0 || pty >= MAP_H) return;

    /* Check standing tile pickups & hazards */
    uint8_t t = G.tiles[pty][ptx];
    if (t == T_KEY) {
        G.tiles[pty][ptx] = T_FLOOR;
        G.keys++;
        if (G.mp_active) mp_send_tile(ptx, pty, T_FLOOR);
        cr_sfx(SFX_KEY);
        play_fx_text(p->x, p->y - 8, "+1 KEY!", P_GOLD);
        cr_banner("BRASS KEY FOUND!", "UNLOCK EAST VAULT!", P_GOLD, 2.0f);
    } else if (t == T_GOLD) {
        G.tiles[pty][ptx] = T_FLOOR;
        G.run_gold += 25;
        G.sv.gold += 25;
        if (G.mp_active) mp_send_tile(ptx, pty, T_FLOOR);
        cr_sfx(SFX_KEY);
        play_fx_text(p->x, p->y - 8, "+25G", P_GOLD);
    } else if (t == T_FOOD) {
        G.tiles[pty][ptx] = T_FLOOR;
        p->hp = p->hp + 45 > p->max_hp ? p->max_hp : p->hp + 45;
        if (G.mp_active) mp_send_tile(ptx, pty, T_FLOOR);
        cr_sfx(SFX_FOOD);
        play_fx_text(p->x, p->y - 8, "+45 HP!", P_GREEN);
    } else if (t == T_POTION) {
        G.tiles[pty][ptx] = T_FLOOR;
        p->hp = p->hp + 65 > p->max_hp ? p->max_hp : p->hp + 65;
        p->skill_cd = 0;
        if (G.mp_active) mp_send_tile(ptx, pty, T_FLOOR);
        cr_sfx(SFX_FOOD);
        play_fx_text(p->x, p->y - 8, "FULL SKILL!", P_CYAN);
    } else if (t == T_CHEST || t == T_GOLD_CHEST) {
        open_chest_local(ptx, pty, t == T_GOLD_CHEST, true);
    } else if (t == T_EXIT_OPEN) {
        cr_sfx(SFX_FLOOR_CLEAR);
        G.dirty_save = true;
        if (G.floor == MAX_FLOORS - 1) {
            G.mode = MODE_VICTORY;
            G.mode_t = 0;
            cr_set_bgm(BGM_VICTORY);
        } else {
            G.mode = MODE_FLOOR_CLEAR;
            G.mode_t = 0;
        }
        return;
    } else if (t == T_LAVA || (t == T_SPIKES && G.spikes_up)) {
        damage_player(p, 12 + G.floor * 3);
    }

    /* Check adjacent tiles for Locked Doors (auto-unlock when holding a key!) or Chests */
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int nx = ptx + dx, ny = pty + dy;
            if (nx < 0 || nx >= MAP_W || ny < 0 || ny >= MAP_H) continue;
            uint8_t nt = G.tiles[ny][nx];
            if (nt == T_DOOR && G.keys > 0) {
                G.keys--;
                G.tiles[ny][nx] = T_FLOOR;
                if (G.mp_active) mp_send_tile(nx, ny, T_FLOOR);
                /* Also open paired double-door neighbor! */
                if (nx + 1 < MAP_W && G.tiles[ny][nx + 1] == T_DOOR) {
                    G.tiles[ny][nx + 1] = T_FLOOR;
                    if (G.mp_active) mp_send_tile(nx + 1, ny, T_FLOOR);
                }
                if (nx - 1 >= 0 && G.tiles[ny][nx - 1] == T_DOOR) {
                    G.tiles[ny][nx - 1] = T_FLOOR;
                    if (G.mp_active) mp_send_tile(nx - 1, ny, T_FLOOR);
                }
                cr_sfx(SFX_DOOR);
                play_fx_sparks((nx + 0.5f) * TILE_PX, (ny + 0.5f) * TILE_PX, P_GOLD, 10);
                cr_banner("VAULT UNLOCKED!", "CLAIM RARE LOOT!", P_GOLD, 2.2f);
            } else if ((nt == T_CHEST || nt == T_GOLD_CHEST) &&
                       fabsf((nx + 0.5f) * TILE_PX - p->x) < 10.5f &&
                       fabsf((ny + 0.5f) * TILE_PX - p->y) < 10.5f) {
                open_chest_local(nx, ny, nt == T_GOLD_CHEST, true);
            }
        }
    }
}

static void tick_boss(float dt)
{
    boss_t *b = &G.boss;
    if (!b->active || b->dead) return;
    if (b->hit_t > 0) b->hit_t = fmaxf(0, b->hit_t - dt);
    if (b->stun_t > 0) { b->stun_t = fmaxf(0, b->stun_t - dt); return; }

    /* Pick nearest alive hero */
    player_t *tgt = &G.p[0];
    if (G.mp_active && G.p[1].active && G.p[1].alive) {
        float d0 = (G.p[0].x - b->x) * (G.p[0].x - b->x) + (G.p[0].y - b->y) * (G.p[0].y - b->y);
        float d1 = (G.p[1].x - b->x) * (G.p[1].x - b->x) + (G.p[1].y - b->y) * (G.p[1].y - b->y);
        if (!G.p[0].alive || d1 < d0) tgt = &G.p[1];
    }

    float dx = tgt->x - b->x, dy = tgt->y - b->y;
    float dist = sqrtf(dx * dx + dy * dy);
    if (!b->awake) {
        if (dist < 84.0f) {
            b->awake = true;
            cr_sfx(SFX_BOSS_ROAR);
            cr_set_bgm(BGM_BOSS);
            cr_banner("BOSS AWAKENS!", dungeon_boss_name(b->kind), P_RED, 2.4f);
        }
        return;
    }

    b->phase_t += dt;
    b->orbit_a += dt * 3.2f;
    b->atk_t -= dt;
    bool enraged = b->hp < b->max_hp / 2;

    float spd = (enraged ? 34.0f : 24.0f) + G.floor * 2.5f;
    if (dist > 14.0f) {
        float mx = (dx / dist) * spd * dt;
        float my = (dy / dist) * spd * dt;
        move_with_slide(&b->x, &b->y, mx, my, 8.5f);
    }

    /* Contact crush damage */
    if (G.p[0].alive) {
        float pdx = G.p[0].x - b->x, pdy = G.p[0].y - b->y;
        if (pdx * pdx + pdy * pdy < 13.0f * 13.0f) damage_player(&G.p[0], 16 + G.floor * 4);
    }

    /* Boss-specific attack patterns */
    if (b->atk_t <= 0) {
        b->atk_t = enraged ? 1.15f : 1.75f;
        float aim = atan2f(dy, dx);
        int bdmg = 13 + G.floor * 4;
        switch (b->kind) {
        case BOSS_WARDEN:
            /* Bone Warden: 3-bone fan + rapid bone burst when enraged */
            for (int k = -1; k <= 1; k++) {
                float a = aim + k * 0.28f;
                spawn_proj(PROJ_BOSS, 2, 0, 0, false, b->x, b->y, cosf(a) * 86.0f, sinf(a) * 86.0f, 1.4f, bdmg);
            }
            if (enraged) spawn_enemy(EN_SKELETON, b->x + 12, b->y);
            break;
        case BOSS_HYDRA:
            /* Spore Hydra: 5-way venom spread + toxic slime summon */
            for (int k = -2; k <= 2; k++) {
                float a = aim + k * 0.24f;
                spawn_proj(PROJ_BOSS, 2, 1, 0, false, b->x, b->y, cosf(a) * 78.0f, sinf(a) * 78.0f, 1.5f, bdmg);
            }
            if ((cr_rand() & 1u) == 0) spawn_enemy(EN_SLIME, b->x - 10, b->y + 8);
            break;
        case BOSS_TITAN:
            /* Forge Titan: 8-way radial lava fireball ring! */
            for (int k = 0; k < 8; k++) {
                float a = b->orbit_a + k * (6.28318f / 8.0f);
                spawn_proj(PROJ_BOSS, 2, 2, 0, false, b->x, b->y, cosf(a) * 76.0f, sinf(a) * 76.0f, 1.5f, bdmg + 3);
            }
            play_fx_ring(b->x, b->y, 32.0f, P_LAVA, 0.35f);
            break;
        case BOSS_LICH:
            /* Arch-Lich: blinks around Sanctum + fires twin spiral arcane volleys! */
            if (enraged && (cr_rand() & 1u) == 0) {
                float rx = (16.5f + (float)(cr_rand() % 7)) * TILE_PX;
                float ry = (4.0f + (float)(cr_rand() % 4)) * TILE_PX;
                play_fx_ring(b->x, b->y, 20.0f, P_PURPLE, 0.3f);
                b->x = rx; b->y = ry;
                play_fx_ring(b->x, b->y, 20.0f, P_PINK, 0.3f);
            }
            for (int k = 0; k < 6; k++) {
                float a = aim + k * (6.28318f / 6.0f);
                spawn_proj(PROJ_BOSS, 2, 3, 0, false, b->x, b->y, cosf(a) * 90.0f, sinf(a) * 90.0f, 1.6f, bdmg + 4);
            }
            if ((cr_rand() % 3) == 0) spawn_enemy(EN_WRAITH, b->x, b->y + 10);
            break;
        }
    }
}

void play_tick(float dt)
{
    G.run_time += dt;
    if (G.shake_t > 0) G.shake_t = fmaxf(0, G.shake_t - dt);

    /* Periodic floor spikes */
    G.spike_t += dt;
    if (G.spike_t >= 2.2f) { G.spike_t -= 2.2f; G.spikes_up = !G.spikes_up; }

    /* Local hero movement, skill, and auto-aim attack */
    player_t *p = &G.p[0];
    if (p->hit_t > 0) p->hit_t = fmaxf(0, p->hit_t - dt);
    if (p->invuln_t > 0) p->invuln_t = fmaxf(0, p->invuln_t - dt);
    if (p->shield_t > 0) p->shield_t = fmaxf(0, p->shield_t - dt);
    if (p->dash_t > 0) p->dash_t = fmaxf(0, p->dash_t - dt);
    if (p->skill_cd > 0) p->skill_cd = fmaxf(0, p->skill_cd - dt);
    if (p->atk_cd > 0) p->atk_cd = fmaxf(0, p->atk_cd - dt);

    if (p->alive) {
        const class_info_t *ci = loot_class_info(p->cls);
        const armor_def_t  *ar = loot_armor(p->cls, p->arm);
        float spd = ci->base_spd + ar->spd_bonus + (p->dash_t > 0 ? 105.0f : 0.0f);

        float mx = (G.gyro_ctrl ? G.tilt_x : G.move_x) + (float)G.key_dx;
        float my = (G.gyro_ctrl ? G.tilt_y : G.move_y) + (float)G.key_dy;
        float mag = sqrtf(mx * mx + my * my);
        if (mag > 1.0f) { mx /= mag; my /= mag; }
        if (p->dash_t > 0 && mag < 0.1f) { mx = p->fx; my = p->fy; mag = 1.0f; }

        if (mag > 0.08f) {
            p->vx = mx * spd;
            p->vy = my * spd;
            p->fx = mx / (mag > 1.0f ? 1.0f : mag);
            p->fy = my / (mag > 1.0f ? 1.0f : mag);
            move_with_slide(&p->x, &p->y, p->vx * dt, p->vy * dt, 4.2f);
            p->anim += dt * 9.0f;
        } else {
            p->vx = p->vy = 0;
        }

        /* Reveal fog-of-war map around hero & Co-Op ally */
        play_reveal_around(p->x, p->y);
        if (G.mp_active && G.p[1].active) play_reveal_around(G.p[1].x, G.p[1].y);

        /* Tap (or hold) screen to attack! */
        if ((G.atk_tap || G.atk_hold) && p->atk_cd <= 0) {
            G.atk_tap = false;
            play_trigger_attack();
        }
        check_tile_interactions(p);
        if (G.mode != MODE_PLAY) return;

        /* Classic arcade slight food pressure on deeper floors (never kills below 10 HP) */
        G.hunger_t += dt;
        if (G.hunger_t >= 9.0f) {
            G.hunger_t = 0;
            if (p->hp > 15) p->hp -= 1;
        }

        /* Co-Op Tombstone Revive: stand near fallen P1 for 1.5s to revive! */
        if (G.mp_active && G.p[1].active && !G.p[1].alive) {
            float dx = G.p[1].x - p->x, dy = G.p[1].y - p->y;
            if (dx * dx + dy * dy < 18.0f * 18.0f) {
                G.p[1].revive_t += dt;
                if (G.p[1].revive_t >= 1.5f) {
                    G.p[1].revive_t = 0;
                    G.p[1].alive = true;
                    G.p[1].hp = G.p[1].max_hp / 2;
                    cr_sfx(SFX_REVIVE);
                    play_fx_ring(G.p[1].x, G.p[1].y, 24.0f, P_GREEN, 0.4f);
                    cr_banner("ALLY REVIVED!", "BACK IN THE FIGHT!", P_GREEN, 2.0f);
                    mp_send_revive();
                }
            } else {
                G.p[1].revive_t = 0;
            }
        }
    }

    /* Smooth camera follow */
    float tx = p->alive ? p->x : (G.p[1].active ? G.p[1].x : p->x);
    float ty = p->alive ? p->y : (G.p[1].active ? G.p[1].y : p->y);
    G.cam_x += (tx - G.cam_x) * fminf(1.0f, dt * 10.0f);
    G.cam_y += (ty - G.cam_y) * fminf(1.0f, dt * 10.0f);

    /* Monster Spawners tick (spawn when a player is within ~115 px!) */
    for (int i = 0; i < MAX_SPAWNERS; i++) {
        spawner_t *s = &G.spawners[i];
        if (!s->active) continue;
        if (s->hit_t > 0) s->hit_t = fmaxf(0, s->hit_t - dt);
        float dx = p->x - s->x, dy = p->y - s->y;
        if (dx * dx + dy * dy < 120.0f * 120.0f) {
            s->spawn_t -= dt;
            if (s->spawn_t <= 0) {
                s->spawn_t = fmaxf(1.8f, 3.6f - G.floor * 0.35f);
                float a = cr_frand() * 6.28318f;
                float sx = s->x + cosf(a) * 10.0f, sy = s->y + sinf(a) * 10.0f;
                if (!tile_blocked_at(sx, sy, 4.0f)) spawn_enemy(s->kind, sx, sy);
            }
        }
    }

    /* Enemies AI tick */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &G.enemies[i];
        if (!e->active) continue;
        if (e->hit_t > 0) e->hit_t = fmaxf(0, e->hit_t - dt);
        if (e->stun_t > 0) { e->stun_t = fmaxf(0, e->stun_t - dt); continue; }
        e->anim += dt * 7.0f;

        player_t *tgt = p;
        if (G.mp_active && G.p[1].active && G.p[1].alive) {
            float d0 = (p->x - e->x) * (p->x - e->x) + (p->y - e->y) * (p->y - e->y);
            float d1 = (G.p[1].x - e->x) * (G.p[1].x - e->x) + (G.p[1].y - e->y) * (G.p[1].y - e->y);
            if (!p->alive || d1 < d0) tgt = &G.p[1];
        }
        float dx = tgt->x - e->x, dy = tgt->y - e->y;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist < 135.0f && dist > 6.0f) {
            float spd = e->spd * (1.0f + G.floor * 0.08f);
            move_with_slide(&e->x, &e->y, (dx / dist) * spd * dt, (dy / dist) * spd * dt, 3.8f);
        }

        /* Ranged enemies (Wraith & Skeleton) toss bolts */
        if ((e->kind == EN_WRAITH || e->kind == EN_SKELETON) && dist < 88.0f && dist > 20.0f) {
            e->atk_cd -= dt;
            if (e->atk_cd <= 0) {
                e->atk_cd = (e->kind == EN_WRAITH) ? 2.1f : 2.8f;
                spawn_proj(PROJ_ENEMY, 2, e->kind, 0, false,
                           e->x, e->y, (dx / dist) * 72.0f, (dy / dist) * 72.0f, 1.3f, e->dmg);
            }
        }

        /* Melee hit on local player */
        if (p->alive) {
            float pdx = p->x - e->x, pdy = p->y - e->y;
            if (pdx * pdx + pdy * pdy < 8.5f * 8.5f) damage_player(p, e->dmg);
        }
    }

    /* Boss AI tick */
    tick_boss(dt);

    /* Projectiles update & hit detection */
    for (int i = 0; i < MAX_PROJS; i++) {
        proj_t *pr = &G.projs[i];
        if (!pr->active) continue;
        pr->life -= dt;
        if (pr->life <= 0) { pr->active = false; continue; }

        /* Mage arcane orbs gently home in on nearest target */
        if (pr->kind == PROJ_ARCANE && pr->owner == 0) {
            float tx_h = 0, ty_h = 0, best = 52.0f * 52.0f;
            bool got = false;
            if (G.boss.active && !G.boss.dead) {
                float d2 = (G.boss.x - pr->x) * (G.boss.x - pr->x) + (G.boss.y - pr->y) * (G.boss.y - pr->y);
                if (d2 < best) { best = d2; tx_h = G.boss.x - pr->x; ty_h = G.boss.y - pr->y; got = true; }
            }
            for (int k = 0; k < MAX_ENEMIES; k++) {
                if (!G.enemies[k].active) continue;
                float d2 = (G.enemies[k].x - pr->x) * (G.enemies[k].x - pr->x) + (G.enemies[k].y - pr->y) * (G.enemies[k].y - pr->y);
                if (d2 < best) { best = d2; tx_h = G.enemies[k].x - pr->x; ty_h = G.enemies[k].y - pr->y; got = true; }
            }
            if (got) {
                float hd = sqrtf(tx_h * tx_h + ty_h * ty_h);
                if (hd > 1.0f) {
                    pr->vx += (tx_h / hd) * 240.0f * dt;
                    pr->vy += (ty_h / hd) * 240.0f * dt;
                    float sp = sqrtf(pr->vx * pr->vx + pr->vy * pr->vy);
                    if (sp > 125.0f) { pr->vx *= 125.0f / sp; pr->vy *= 125.0f / sp; }
                }
            }
        }

        pr->x += pr->vx * dt;
        pr->y += pr->vy * dt;

        int ttx = (int)(pr->x / TILE_PX), tty = (int)(pr->y / TILE_PX);
        if (ttx < 0 || ttx >= MAP_W || tty < 0 || tty >= MAP_H) { pr->active = false; continue; }
        uint8_t tl = G.tiles[tty][ttx];
        if (tl == T_BARREL && pr->owner != 2) {
            pr->active = false;
            detonate_barrel(ttx, tty, true);
            continue;
        }
        if (tl == T_CRACKED && pr->owner != 2) {
            pr->active = false;
            G.tiles[tty][ttx] = T_FLOOR;
            if (G.mp_active) mp_send_tile(ttx, tty, T_FLOOR);
            cr_sfx(SFX_SPAWNER);
            play_fx_sparks(pr->x, pr->y, P_STONE_LT, 8);
            play_fx_text(pr->x, pr->y - 6, "SECRET!", P_CYAN);
            continue;
        }
        if (dungeon_is_solid(tl)) {
            pr->active = false;
            play_fx_sparks(pr->x, pr->y, P_GREY, 2);
            continue;
        }

        if (pr->owner != 2) {
            bool hit_any = false;
            /* Hit Boss */
            if (G.boss.active && !G.boss.dead) {
                float dx = G.boss.x - pr->x, dy = G.boss.y - pr->y;
                if (dx * dx + dy * dy <= 11.5f * 11.5f) {
                    damage_boss(pr->dmg, true);
                    hit_any = true;
                }
            }
            /* Hit Enemies */
            for (int k = 0; k < MAX_ENEMIES && (!hit_any || pr->pierce > 0); k++) {
                if (!G.enemies[k].active) continue;
                float dx = G.enemies[k].x - pr->x, dy = G.enemies[k].y - pr->y;
                if (dx * dx + dy * dy <= 7.5f * 7.5f) {
                    damage_enemy(k, pr->dmg, pr->vx * 0.03f, pr->vy * 0.03f, true);
                    hit_any = true;
                    if (pr->pierce > 0) pr->pierce--;
                    else break;
                }
            }
            /* Hit Spawners */
            for (int k = 0; k < MAX_SPAWNERS && (!hit_any || pr->pierce > 0); k++) {
                if (!G.spawners[k].active) continue;
                float dx = G.spawners[k].x - pr->x, dy = G.spawners[k].y - pr->y;
                if (dx * dx + dy * dy <= 8.5f * 8.5f) {
                    damage_spawner(k, pr->dmg, true);
                    hit_any = true;
                    if (pr->pierce > 0) pr->pierce--;
                    else break;
                }
            }
            if (hit_any) {
                if (pr->splash) {
                    play_fx_ring(pr->x, pr->y, 16.0f, pr->kind == PROJ_HOLY ? P_GOLD : P_PINK, 0.2f);
                    for (int k = 0; k < MAX_ENEMIES; k++) {
                        if (!G.enemies[k].active) continue;
                        float dx = G.enemies[k].x - pr->x, dy = G.enemies[k].y - pr->y;
                        if (dx * dx + dy * dy <= 18.0f * 18.0f) damage_enemy(k, pr->dmg / 2, 0, 0, true);
                    }
                }
                if (pr->pierce == 0) pr->active = false;
            }
        } else if (p->alive) {
            float dx = p->x - pr->x, dy = p->y - pr->y;
            if (dx * dx + dy * dy <= 6.5f * 6.5f) {
                pr->active = false;
                damage_player(p, pr->dmg);
            }
        }
    }

    /* Update visual FX */
    for (int i = 0; i < MAX_FX; i++) {
        fx_t *f = &G.fx[i];
        if (!f->active) continue;
        f->t += dt;
        if (f->t >= f->dur) { f->active = false; continue; }
        f->x += f->vx * dt;
        f->y += f->vy * dt;
        if (f->kind == 1) f->r = 3.0f + (f->max_r - 3.0f) * (f->t / f->dur);
    }
}
