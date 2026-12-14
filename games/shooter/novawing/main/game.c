// NOVA WING — Core 3D rail-shooter simulation, AI waves, multi-part bosses, controls & persistence.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define STEP (1.0f / 60.0f)
#define QN   32

world_t W;

const stage_spec_t STAGES[STAGE_COUNT] = {
    { "VALKYRIE OCEAN",  "COASTAL ARCHIPELAGO", "IRON LEVIATHAN", -11.5f, 78.0f, 3200.0f },
    { "TITAN BELT",      "DEEP ASTEROID FIELD", "TITAN CORE",    -2000.0f, 84.0f, 3500.0f },
    { "SOLARIS CALDERA", "VOLCANIC LAVA CANYON","SOLARIS HYDRA",  -11.5f, 90.0f, 3800.0f },
    { "HYPERION TRENCH", "ORBITAL CORE RUN",    "OMEGA CITADEL",  -11.5f, 96.0f, 4200.0f },
};

static game_ev_t s_q[QN];
static int s_qh, s_qt;
static float s_acc;

uint32_t wrand(void)
{
    W.rng = W.rng * 1664525u + 1013904223u;
    return W.rng;
}
float wrandf(void) { return (wrand() >> 8) * (1.0f / 16777216.0f); }
int   wrandi(int n) { return n > 0 ? (int)((wrand() >> 8) % (uint32_t)n) : 0; }

/* ------------------------------------------------------------------ Event Queue */

void game_post(const game_ev_t *e)
{
    plat_lock();
    int next = (s_qt + 1) % QN;
    if (next != s_qh) {
        s_q[s_qt] = *e;
        s_qt = next;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool pop_ev(game_ev_t *e)
{
    plat_lock();
    bool ok = s_qh != s_qt;
    if (ok) {
        *e = s_q[s_qh];
        s_qh = (s_qh + 1) % QN;
    }
    plat_unlock();
    return ok;
}

/* ------------------------------------------------------------------ Save / Comms / FX */

void game_save_now(void)
{
    W.save.ver = 1;
    W.save.steer = W.steer;
    W.save.sound = W.sound;
    if (W.score > W.save.hi_score) W.save.hi_score = W.score;
    plat_save(&W.save, sizeof(W.save));
}

static void load_save(void)
{
    save_rec_t r;
    memset(&r, 0, sizeof(r));
    if (plat_load(&r, sizeof(r)) == sizeof(r) && r.ver == 1) {
        W.save = r;
        W.steer = r.steer % STEER_COUNT;
        W.sound = r.sound % 3;
        if (W.save.unlocked < 1) W.save.unlocked = 1;
        if (W.save.unlocked > STAGE_COUNT) W.save.unlocked = STAGE_COUNT;
    } else {
        W.save.ver = 1;
        W.save.unlocked = STAGE_COUNT; /* All 4 sectors open to explore immediately! */
        W.steer = STEER_GYRO;
        W.sound = 2;
    }
}

void game_comm(const char *who, const char *msg, uint8_t col, float secs, bool speak)
{
    snprintf(W.comm_who, sizeof(W.comm_who), "%.13s", who ? who : "");
    snprintf(W.comm_msg, sizeof(W.comm_msg), "%.27s", msg ? msg : "");
    W.comm_col = col;
    W.comm_t = secs;
    if (speak && W.sound && msg && msg[0]) plat_say(msg);
}

static void add_fx(uint8_t kind, float x, float y, float z, float r0, float r1, float len, uint8_t mat, uint8_t col)
{
    int slot = -1;
    float oldest = -1.0f;
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].used) { slot = i; break; }
        if (W.fx[i].t > oldest) { oldest = W.fx[i].t; slot = i; }
    }
    fx_t *f = &W.fx[slot];
    f->used = true; f->kind = kind;
    f->x = x; f->y = y; f->z = z;
    f->r = r0; f->r_end = r1;
    f->t = 0.0f; f->len = len;
    f->mat = mat; f->col = col;
}

static void spawn_explosion(float x, float y, float z, float size, uint8_t mat)
{
    add_fx(0, x, y, z, size * 0.4f, size * 1.45f, 0.42f, MAT_FIRE, C_HUD_GOLD);
    add_fx(1, x, y, z, size * 0.3f, size * 2.2f,  0.34f, mat, (uint8_t)((mat << 4) | 14u));
    int nd = size > 4.0f ? 6 : 3;
    for (int k = 0; k < nd; k++) {
        int slot = -1;
        for (int i = 0; i < MAX_DEBRIS; i++) if (!W.db[i].used) { slot = i; break; }
        if (slot < 0) slot = wrandi(MAX_DEBRIS);
        debris_t *d = &W.db[slot];
        d->used = true;
        d->x = x; d->y = y; d->z = z;
        float a = wrandf() * 2.0f * PI_F;
        float spd = 12.0f + wrandf() * 26.0f;
        d->vx = cosf(a) * spd;
        d->vy = (wrandf() - 0.35f) * 24.0f;
        d->vz = -10.0f - wrandf() * 25.0f;
        d->rx = wrandf() * 6.0f; d->ry = wrandf() * 6.0f;
        d->vrx = (wrandf() - 0.5f) * 14.0f;
        d->vry = (wrandf() - 0.5f) * 14.0f;
        d->t = 0.0f; d->len = 0.55f + wrandf() * 0.35f;
        d->mat = (k & 1) ? MAT_FIRE : MAT_STEEL;
    }
}

void game_level_gyro(void)
{
    W.gx0 = W.mot.gx;
    W.gy0 = W.mot.gy;
}

/* ------------------------------------------------------------------ Spawners */

static void spawn_prop(uint8_t kind, float x, float y, float z, float sx, float sy, float sz)
{
    for (int i = 0; i < MAX_PROPS; i++) {
        if (!W.pr[i].used) {
            prop_t *p = &W.pr[i];
            memset(p, 0, sizeof(*p));
            p->used = true; p->kind = kind;
            p->x = x; p->y = y; p->z = z;
            p->sx = sx; p->sy = sy; p->sz = sz;
            if (kind == PROP_ASTEROID) {
                p->rx = wrandf() * 6.28f;
                p->ry = wrandf() * 6.28f;
                p->vrx = (wrandf() - 0.5f) * 1.4f;
                p->vry = (wrandf() - 0.5f) * 1.4f;
            }
            return;
        }
    }
}

static void spawn_enemy(uint8_t kind, float x, float y, float z, float vx, float vy, float vz, uint8_t sub)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!W.en[i].used) {
            enemy_t *e = &W.en[i];
            memset(e, 0, sizeof(*e));
            e->used = true; e->kind = kind; e->sub = sub;
            e->x = x; e->y = y; e->z = z;
            e->vx = vx; e->vy = vy; e->vz = vz;
            e->phase = wrandf() * 6.28f;
            if (kind == EN_VIPER)        { e->hp = e->max_hp = 2.0f + W.stage * 0.5f; e->fire_t = 0.7f + wrandf() * 0.9f; }
            else if (kind == EN_FRIGATE) { e->hp = e->max_hp = 7.0f + W.stage * 2.0f; e->fire_t = 0.9f + wrandf() * 0.6f; }
            else if (kind == EN_TURRET)  { e->hp = e->max_hp = 4.0f + W.stage * 1.0f; e->fire_t = 0.8f + wrandf() * 0.7f; }
            else                         { e->hp = e->max_hp = 999.0f; }
            return;
        }
    }
}

static void spawn_shot(bool from_player, bool homing, int8_t target_idx,
                       float x, float y, float z, float vx, float vy, float vz, float dmg)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        if (!W.sh[i].used) {
            shot_t *s = &W.sh[i];
            s->used = true; s->from_player = from_player;
            s->homing = homing; s->target_idx = target_idx;
            s->x = x; s->y = y; s->z = z;
            s->vx = vx; s->vy = vy; s->vz = vz;
            s->life = from_player ? 1.55f : 2.6f;
            s->dmg = dmg;
            return;
        }
    }
}

static void seed_stage_scenery(int st)
{
    memset(W.pr, 0, sizeof(W.pr));
    for (int k = 0; k < 14; k++) {
        float z = 55.0f + k * 24.0f;
        if (st == 0) {
            /* Valkyrie Ocean: dramatic left/right coastal mountain spires & futuristic bridge arches */
            float side = (k & 1) ? 1.0f : -1.0f;
            spawn_prop(PROP_MOUNTAIN, side * (22.0f + wrandf() * 18.0f), -4.5f, z, 7.5f + wrandf() * 4.0f, 8.0f + wrandf() * 5.0f, 7.5f);
            if ((k % 5) == 2) spawn_prop(PROP_ARCH, (wrandf() - 0.5f) * 8.0f, -2.5f, z + 10.0f, 8.5f, 8.0f, 6.0f);
        } else if (st == 1) {
            /* Titan Belt: floating 3D faceted asteroids across full depth */
            float ax = (wrandf() - 0.5f) * 48.0f;
            float ay = (wrandf() - 0.5f) * 28.0f;
            if (fabsf(ax) < 6.0f && fabsf(ay) < 5.0f) ax += (ax >= 0 ? 11.0f : -11.0f);
            float sc = 2.6f + wrandf() * 3.8f;
            spawn_prop(PROP_ASTEROID, ax, ay, z, sc, sc, sc);
        } else if (st == 2) {
            /* Solaris Caldera: jagged volcanic obsidian canyon walls & thermal arches */
            float side = (k & 1) ? 1.0f : -1.0f;
            spawn_prop(PROP_MOUNTAIN, side * (19.0f + wrandf() * 14.0f), -4.0f, z, 6.8f, 9.5f + wrandf() * 5.0f, 6.8f);
            if ((k % 4) == 1) spawn_prop(PROP_ARCH, 0.0f, -2.0f, z + 12.0f, 9.2f, 8.5f, 6.0f);
        } else {
            /* Hyperion Trench: towering armored orbital trench walls & gates */
            spawn_prop(PROP_TOWER, -20.5f, -3.5f, z, 5.2f, 8.5f, 5.2f);
            spawn_prop(PROP_TOWER,  20.5f, -3.5f, z, 5.2f, 8.5f, 5.2f);
            if ((k % 4) == 2) spawn_prop(PROP_ARCH, 0.0f, -2.0f, z + 12.0f, 9.5f, 8.0f, 5.5f);
        }
    }
}

static void spawn_boss(int st)
{
    memset(&W.boss, 0, sizeof(W.boss));
    W.boss.active = true;
    W.boss.stage = (uint8_t)st;
    W.boss.x = 0.0f;
    W.boss.y = 7.4f;
    W.boss.z = 115.0f;
    W.boss.hp = W.boss.max_hp = 48.0f + st * 22.0f;
    W.boss.wing_hp[0] = W.boss.wing_hp[1] = 18.0f + st * 8.0f;
    W.boss.fire_t = 1.6f;
    /* Clear foreground center arches so the giant boss silhouette owns the sky! */
    for (int i = 0; i < MAX_PROPS; i++) {
        if (W.pr[i].used && W.pr[i].kind == PROP_ARCH) W.pr[i].used = false;
    }
    plat_sfx(SFX_ALARM);
    game_comm("WARNING!", "BOSS APPROACHING!", C_HUD_RED, 2.0f, true);
}

void game_start_stage(int stage)
{
    W.stage = (uint8_t)(((stage % STAGE_COUNT) + STAGE_COUNT) % STAGE_COUNT);
    W.mode = MODE_PLAY;
    W.mode_t = 0.0f;
    W.px = 0.0f; W.py = 0.5f;
    W.vx = 0.0f; W.vy = 0.0f;
    W.bank = 0.0f; W.pitch = 0.0f;
    W.roll_t = 0.0f; W.roll_cd = 0.0f;
    W.shield = W.max_shield = 100.0f;
    W.boost_en = 100.0f;
    W.boost_t = 0.0f;
    W.invuln_t = 0.0f;
    W.hit_flash_t = 0.0f;
    if (W.laser_lvl < 1) W.laser_lvl = 1;
    if (W.bombs < 2) W.bombs = 3;
    W.fire_cd = 0.0f;
    W.charge_t = 0.0f;
    W.lock_id = -1;
    W.dist = 0.0f;
    W.speed = STAGES[W.stage].speed;
    W.shake = 0.0f;
    W.bomb_flash = 0.0f;
    W.wave_t = 0.9f;
    W.prop_t = 0.25f;
    W.wave_idx = 0;

    memset(W.en, 0, sizeof(W.en));
    memset(W.sh, 0, sizeof(W.sh));
    memset(W.fx, 0, sizeof(W.fx));
    memset(W.db, 0, sizeof(W.db));
    memset(&W.boss, 0, sizeof(W.boss));
    seed_stage_scenery(W.stage);
    /* Spawn an iconic opening squadron + golden ring right ahead! */
    spawn_enemy(EN_RING, 0.0f, 1.5f, 105.0f, 0.0f, 0.0f, -W.speed, 0);
    spawn_enemy(EN_VIPER, -9.0f, 3.5f, 145.0f, 2.5f, -0.5f, -W.speed * 0.72f, 0);
    spawn_enemy(EN_VIPER,  9.0f, 3.5f, 155.0f, -2.5f, -0.5f, -W.speed * 0.72f, 0);

    e3d_set_theme(W.stage);
    game_level_gyro();
    game_comm("CMDR VEX", STAGES[W.stage].name, C_HUD_CYAN, 1.8f, true);
}

/* ------------------------------------------------------------------ Player Actions */

static void fire_player_lasers(void)
{
    if (W.fire_cd > 0.0f) return;
    W.fire_cd = (W.laser_lvl >= 2) ? 0.13f : 0.16f;
    float aim_x = W.px + W.bank * -14.0f;
    float aim_y = W.py + W.pitch * 18.0f;
    float aim_z = 95.0f;
    float pz = 11.5f;
    float spd = 250.0f;
    float dx = aim_x - W.px, dy = aim_y - W.py, dz = aim_z - pz;
    float dl = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-5f;
    float vx = dx / dl * spd, vy = dy / dl * spd, vz = dz / dl * spd;

    float dmg = (W.laser_lvl >= 2) ? 1.5f : 1.0f;
    /* Twin wingtip hyper lasers! */
    spawn_shot(true, false, -1, W.px - 1.9f, W.py - 0.2f, pz + 1.4f, vx, vy, vz, dmg);
    spawn_shot(true, false, -1, W.px + 1.9f, W.py - 0.2f, pz + 1.4f, vx, vy, vz, dmg);
    if (W.laser_lvl >= 3) {
        /* Center hyper plasma lance! */
        spawn_shot(true, false, -1, W.px, W.py + 0.1f, pz + 2.2f, vx, vy, vz, 1.5f);
    }
    plat_sfx(W.laser_lvl >= 2 ? SFX_HYPER : SFX_LASER);
}

static void fire_charge_torpedo(void)
{
    float pz = 12.5f;
    spawn_shot(true, true, W.lock_id, W.px, W.py + 0.2f, pz, 0.0f, 0.0f, 185.0f, 7.5f);
    add_fx(1, W.px, W.py, pz + 1.5f, 0.8f, 3.8f, 0.22f, MAT_GREEN, C_HUD_GREEN);
    plat_sfx(SFX_TORPEDO);
}

void game_trigger_roll(float dir)
{
    if (W.roll_cd > 0.0f || W.mode != MODE_PLAY) return;
    W.roll_t = 0.44f;
    W.roll_dir = (dir >= 0.0f) ? 1.0f : -1.0f;
    W.roll_cd = 0.56f;
    plat_sfx(SFX_ROLL);
    add_fx(1, W.px, W.py, 11.5f, 1.8f, 4.5f, 0.36f, MAT_CYAN, C_HUD_CYAN);
    if (W.comm_t <= 0.1f) {
        game_comm("WING ACE", "BARREL ROLL!", C_HUD_CYAN, 1.5f, true);
    }
}

void game_trigger_boost(void)
{
    if (W.mode != MODE_PLAY || W.boost_en < 20.0f || W.boost_t > 0.1f) return;
    W.boost_t = 1.35f;
    W.boost_en = clampf(W.boost_en - 35.0f, 0.0f, 100.0f);
    W.shake = fmaxf(W.shake, 1.8f);
    plat_sfx(SFX_BOOST);
}

void game_trigger_bomb(void)
{
    if (W.mode != MODE_PLAY || W.bombs == 0) return;
    W.bombs--;
    W.bomb_flash = 0.45f;
    W.shake = 5.5f;
    plat_sfx(SFX_BOMB);
    add_fx(3, W.px, W.py, 58.0f, 3.0f, 42.0f, 0.55f, MAT_CYAN, C_HUD_CYAN);
    add_fx(0, W.px, W.py, 58.0f, 4.0f, 22.0f, 0.50f, MAT_FIRE, C_HUD_GOLD);
    game_comm("NOVA BOMB", "SHOCKWAVE DETONATED!", C_HUD_GOLD, 1.8f, true);

    /* Clear all enemy shots */
    for (int i = 0; i < MAX_SHOTS; i++) {
        if (W.sh[i].used && !W.sh[i].from_player) W.sh[i].used = false;
    }
    /* Heavy blast damage to all enemies & boss! */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &W.en[i];
        if (!e->used || e->kind == EN_RING || e->kind == EN_POWERUP) continue;
        e->hp -= 14.0f;
        e->flash_t = 0.16f;
        if (e->hp <= 0.0f) {
            spawn_explosion(e->x, e->y, e->z, e->kind == EN_FRIGATE ? 5.5f : 3.5f, MAT_FIRE);
            W.score += (e->kind == EN_FRIGATE ? 300 : 120);
            W.kills++;
            e->used = false;
        }
    }
    if (W.boss.active && !W.boss.dying) {
        W.boss.hp -= 12.0f;
        W.boss.flash_t = 0.22f;
        for (int w = 0; w < 2; w++) {
            if (W.boss.wing_hp[w] > 0.0f) {
                W.boss.wing_hp[w] -= 10.0f;
                W.boss.wing_flash[w] = 0.22f;
                if (W.boss.wing_hp[w] <= 0.0f) {
                    spawn_explosion(W.boss.x + (w ? 11.8f : -11.8f), W.boss.y, W.boss.z, 6.5f, MAT_FIRE);
                    W.score += 500;
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ Hit / Damage */

static void damage_player(float dmg)
{
    if (W.god_mode || W.invuln_t > 0.0f || W.mode != MODE_PLAY) return;
    if (W.roll_t > 0.0f) {
        /* BARREL ROLL DEFLECT!! */
        plat_sfx(SFX_RING);
        W.score += 100;
        add_fx(1, W.px, W.py, 12.5f, 1.2f, 4.2f, 0.25f, MAT_CYAN, C_HUD_CYAN);
        return;
    }
    W.shield -= dmg;
    W.invuln_t = 0.75f;
    W.hit_flash_t = 0.24f;
    W.shake = 4.2f;
    W.hits_taken++;
    if (W.laser_lvl > 1 && dmg >= 18.0f) W.laser_lvl--;
    plat_sfx(SFX_HIT);
    if (W.shield <= 0.0f) {
        W.shield = 0.0f;
        spawn_explosion(W.px, W.py, 11.5f, 6.0f, MAT_FIRE);
        plat_sfx(SFX_EXPLODE);
        W.mode = MODE_OVER;
        W.mode_t = 0.0f;
        game_save_now();
        game_comm("MAYDAY!", "SHIP DESTROYED!", C_HUD_RED, 3.0f, true);
    } else if (W.shield <= 30.0f) {
        game_comm("ALERT!", "SHIELD CRITICAL!", C_HUD_RED, 2.0f, true);
    }
}

/* ------------------------------------------------------------------ Wave & Gameplay Step */

static void update_lock_target(void)
{
    W.lock_id = -1;
    float best_d2 = 42.0f * 42.0f;
    /* Compute screen-space aim cursor */
    float aim_x = W.px + W.bank * -12.0f;
    float aim_y = W.py + W.pitch * 15.0f;
    float asx = (float)LC, asy = (float)LC;
    e3d_project_point((vec3_t){aim_x, aim_y, 75.0f}, &asx, &asy, NULL);

    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &W.en[i];
        if (!e->used || e->kind == EN_RING || e->kind == EN_POWERUP) continue;
        if (e->z < 18.0f || e->z > 240.0f) continue;
        float sx, sy;
        if (!e3d_project_point((vec3_t){e->x, e->y, e->z}, &sx, &sy, NULL)) continue;
        float dx = sx - asx, dy = sy - asy;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            W.lock_id = (int8_t)i;
            W.lock_sx = sx;
            W.lock_sy = sy;
        }
    }
    if (W.boss.active && !W.boss.dying) {
        float sx, sy;
        if (e3d_project_point((vec3_t){W.boss.x, W.boss.y, W.boss.z}, &sx, &sy, NULL)) {
            float dx = sx - asx, dy = sy - asy;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2 * 1.4f) {
                best_d2 = d2;
                W.lock_id = -2;
                W.lock_sx = sx;
                W.lock_sy = sy;
            }
        }
        for (int w = 0; w < 2; w++) {
            if (W.boss.wing_hp[w] <= 0.0f) continue;
            float wx = W.boss.x + (w ? 11.8f : -11.8f);
            if (e3d_project_point((vec3_t){wx, W.boss.y, W.boss.z}, &sx, &sy, NULL)) {
                float dx = sx - asx, dy = sy - asy;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    W.lock_id = (int8_t)(-3 - w);
                    W.lock_sx = sx;
                    W.lock_sy = sy;
                }
            }
        }
    }
}

static void step_play(float dt)
{
    const stage_spec_t *st = &STAGES[W.stage];
    float cur_spd = st->speed * (W.boost_t > 0.0f ? 1.55f : 1.0f);
    W.speed = cur_spd;
    W.scroll_z += cur_spd * dt;
    if (!W.boss.active) W.dist += cur_spd * dt;

    if (W.boost_t > 0.0f) W.boost_t = fmaxf(0.0f, W.boost_t - dt);
    else W.boost_en = clampf(W.boost_en + 11.0f * dt, 0.0f, 100.0f);

    if (W.roll_t > 0.0f) W.roll_t = fmaxf(0.0f, W.roll_t - dt);
    if (W.roll_cd > 0.0f) W.roll_cd = fmaxf(0.0f, W.roll_cd - dt);
    if (W.invuln_t > 0.0f) W.invuln_t = fmaxf(0.0f, W.invuln_t - dt);
    if (W.hit_flash_t > 0.0f) W.hit_flash_t = fmaxf(0.0f, W.hit_flash_t - dt);
    if (W.fire_cd > 0.0f) W.fire_cd = fmaxf(0.0f, W.fire_cd - dt);
    if (W.bomb_flash > 0.0f) W.bomb_flash = fmaxf(0.0f, W.bomb_flash - dt);

    /* --- Player Flight Steering (GYRO default + seamless TOUCH drag anytime!) --- */
    float tx_tgt = W.px, ty_tgt = W.py;
    if (W.auto_pilot) {
        /* Smart autopilot for host simulator showcase & verification */
        tx_tgt = sinf(W.t * 1.4f) * 7.5f;
        ty_tgt = 0.8f + cosf(W.t * 1.1f) * 3.8f;
        /* Track boss or nearest enemy slightly */
        if (W.boss.active) { tx_tgt = clampf(W.boss.x * 0.7f, -11.0f, 11.0f); ty_tgt = clampf(W.boss.y, -5.0f, 7.0f); }
        if (W.fire_cd <= 0.0f) fire_player_lasers();
    } else if (W.touch && W.touch_drag) {
        tx_tgt = clampf(((W.tx - LC) / 84.0f) * 14.0f, -14.0f, 14.0f);
        ty_tgt = clampf(((LC - W.ty) / 76.0f) * 9.5f, -7.5f, 9.0f);
    } else if (W.steer == STEER_GYRO && W.imu_ok) {
        float dx = W.mot.gx - W.gx0;
        float dy = W.mot.gy - W.gy0;
        tx_tgt = clampf(dx * 28.0f, -14.0f, 14.0f);
        ty_tgt = clampf(-dy * 22.0f + 0.5f, -7.5f, 9.0f);
    }

    float dx = tx_tgt - W.px, dy = ty_tgt - W.py;
    W.vx += (dx * 7.5f - W.vx) * fminf(1.0f, dt * 9.0f);
    W.vy += (dy * 7.5f - W.vy) * fminf(1.0f, dt * 9.0f);
    W.px = clampf(W.px + W.vx * dt, -14.0f, 14.0f);
    W.py = clampf(W.py + W.vy * dt, -7.2f, 9.2f);

    float want_bank  = clampf(-W.vx * 0.042f, -0.68f, 0.68f);
    float want_pitch = clampf(W.vy * 0.030f, -0.45f, 0.45f);
    W.bank  += (want_bank - W.bank) * fminf(1.0f, dt * 10.0f);
    W.pitch += (want_pitch - W.pitch) * fminf(1.0f, dt * 10.0f);

    /* Charge homing lock-on while holding touch (non-button) or BOOT */
    bool holding_fire = (W.boot || (W.touch && !(W.ty >= 186.0f && (W.tx < 102.0f || W.tx > 130.0f))));
    if (holding_fire && !W.auto_pilot) {
        float prev = W.charge_t;
        W.charge_t += dt;
        if (prev < 0.34f && W.charge_t >= 0.34f) plat_sfx(SFX_CHARGE);
        if (W.charge_t < 0.30f && W.fire_cd <= 0.0f) fire_player_lasers();
    }

    /* --- Continuous Scenery Spawning --- */
    W.prop_t -= dt * (W.boost_t > 0.0f ? 1.5f : 1.0f);
    if (W.prop_t <= 0.0f) {
        W.prop_t = (W.stage == 1) ? 0.24f : 0.32f;
        float z = 345.0f;
        if (W.stage == 0) {
            float side = (wrandi(2) ? 1.0f : -1.0f);
            spawn_prop(PROP_MOUNTAIN, side * (21.0f + wrandf() * 20.0f), -4.5f, z, 7.5f + wrandf() * 4.5f, 8.5f + wrandf() * 6.0f, 7.5f);
            if (!W.boss.active && wrandi(5) == 0) {
                spawn_prop(PROP_ARCH, (wrandf() - 0.5f) * 8.0f, -2.5f, z + 15.0f, 9.0f, 8.5f, 6.0f);
            }
        } else if (W.stage == 1) {
            float ax = (wrandf() - 0.5f) * 52.0f;
            float ay = (wrandf() - 0.5f) * 30.0f;
            if (W.boss.active && fabsf(ax) < 16.0f) ax += (ax >= 0 ? 18.0f : -18.0f);
            float sc = 2.4f + wrandf() * 3.8f;
            spawn_prop(PROP_ASTEROID, ax, ay, z, sc, sc, sc);
        } else if (W.stage == 2) {
            float side = (wrandi(2) ? 1.0f : -1.0f);
            spawn_prop(PROP_MOUNTAIN, side * (19.0f + wrandf() * 14.0f), -4.0f, z, 6.8f, 9.5f + wrandf() * 6.0f, 6.8f);
            if (!W.boss.active && wrandi(4) == 0) spawn_prop(PROP_ARCH, 0.0f, -2.0f, z + 12.0f, 9.2f, 8.5f, 6.0f);
        } else {
            spawn_prop(PROP_TOWER, -21.0f, -3.5f, z, 5.2f, 8.5f, 5.2f);
            spawn_prop(PROP_TOWER,  21.0f, -3.5f, z, 5.2f, 8.5f, 5.2f);
            if (!W.boss.active && wrandi(4) == 0) spawn_prop(PROP_ARCH, 0.0f, -2.0f, z + 10.0f, 9.5f, 8.0f, 5.5f);
        }
    }

    /* --- Wave Spawner & Boss Trigger --- */
    if (!W.boss.active) {
        if (W.dist >= st->boss_dist) {
            spawn_boss(W.stage);
        } else {
            W.wave_t -= dt;
            if (W.wave_t <= 0.0f) {
                W.wave_idx++;
                W.wave_t = 2.2f - W.stage * 0.14f;
                int pat = W.wave_idx % 5;
                if (pat == 1) {
                    /* V-formation of 3 Viper Drones! */
                    float cx = (wrandf() - 0.5f) * 14.0f, cy = 1.0f + (wrandf() - 0.5f) * 6.0f;
                    spawn_enemy(EN_VIPER, cx,        cy,        235.0f, 0.0f, 0.0f, -cur_spd * 0.72f, 0);
                    spawn_enemy(EN_VIPER, cx - 7.5f, cy + 2.0f, 255.0f, 0.0f, 0.0f, -cur_spd * 0.72f, 0);
                    spawn_enemy(EN_VIPER, cx + 7.5f, cy + 2.0f, 255.0f, 0.0f, 0.0f, -cur_spd * 0.72f, 0);
                } else if (pat == 2) {
                    /* Armored Aero Frigate + Golden Boost Ring! */
                    float fx = (wrandf() - 0.5f) * 14.0f;
                    spawn_enemy(EN_FRIGATE, fx, 2.0f + wrandf() * 4.0f, 250.0f, 0.0f, 0.0f, -cur_spd * 0.52f, 0);
                    spawn_enemy(EN_RING, -fx * 0.6f, 0.5f, 210.0f, 0.0f, 0.0f, -cur_spd, 0);
                } else if (pat == 3) {
                    /* Laser Turret Towers + Weaving Vipers */
                    if (st->ground_y > -500.0f) {
                        spawn_enemy(EN_TURRET, -8.0f + wrandf() * 16.0f, -5.5f, 240.0f, 0.0f, 0.0f, -cur_spd, 0);
                    }
                    spawn_enemy(EN_VIPER, -11.0f, 5.0f, 230.0f,  5.5f, -1.2f, -cur_spd * 0.76f, 0);
                    spawn_enemy(EN_VIPER,  11.0f, 5.0f, 248.0f, -5.5f, -1.2f, -cur_spd * 0.76f, 0);
                } else if (pat == 4) {
                    /* Twin Boost Ring Slalom + Power-Up Crystal! */
                    float rx = (wrandf() - 0.5f) * 12.0f;
                    spawn_enemy(EN_RING, rx, 1.5f, 210.0f, 0.0f, 0.0f, -cur_spd, 0);
                    spawn_enemy(EN_POWERUP, -rx * 0.5f, 2.0f, 245.0f, 0.0f, 0.0f, -cur_spd * 0.85f, (uint8_t)(W.wave_idx % 3));
                } else {
                    /* Heavy Escort Pair */
                    spawn_enemy(EN_FRIGATE, -8.5f, 3.0f, 250.0f, 0.0f, 0.0f, -cur_spd * 0.50f, 0);
                    spawn_enemy(EN_FRIGATE,  8.5f, 1.5f, 275.0f, 0.0f, 0.0f, -cur_spd * 0.50f, 0);
                }
            }
        }
    }

    /* --- Step Scenery Props --- */
    for (int i = 0; i < MAX_PROPS; i++) {
        prop_t *p = &W.pr[i];
        if (!p->used) continue;
        p->z -= cur_spd * dt;
        p->rx += p->vrx * dt;
        p->ry += p->vry * dt;
        if (p->z < -18.0f) { p->used = false; continue; }
        /* Asteroid collision check */
        if (p->kind == PROP_ASTEROID && fabsf(p->z - 11.5f) < p->sz * 1.15f) {
            float ddx = p->x - W.px, ddy = p->y - W.py;
            float hit_r = p->sx * 1.15f + 1.5f;
            if (ddx * ddx + ddy * ddy < hit_r * hit_r) {
                damage_player(18.0f);
                spawn_explosion(p->x, p->y, p->z, p->sx * 1.4f, MAT_ROCK);
                p->used = false;
            }
        }
    }

    /* --- Step Enemies, Rings & Power-Ups --- */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &W.en[i];
        if (!e->used) continue;
        if (e->flash_t > 0.0f) e->flash_t = fmaxf(0.0f, e->flash_t - dt);
        e->phase += dt * 3.0f;
        e->z += e->vz * dt;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
        if (e->kind == EN_VIPER) {
            e->x += sinf(e->phase) * 9.5f * dt;
            e->y += cosf(e->phase * 0.8f) * 3.5f * dt;
        }
        if (e->z < -8.0f) { e->used = false; continue; }

        /* Fly through Golden Boost Ring! */
        if (e->kind == EN_RING) {
            if (!e->ring_got && fabsf(e->z - 11.5f) < 6.0f) {
                float ddx = e->x - W.px, ddy = e->y - W.py;
                if (ddx * ddx + ddy * ddy < 6.5f * 6.5f) {
                    e->ring_got = true;
                    W.rings++;
                    W.score += 250;
                    W.shield = clampf(W.shield + 22.0f, 0.0f, W.max_shield);
                    W.boost_en = clampf(W.boost_en + 35.0f, 0.0f, 100.0f);
                    add_fx(1, W.px, W.py, 12.0f, 2.0f, 8.5f, 0.35f, MAT_GOLD, C_HUD_GOLD);
                    plat_sfx(SFX_RING);
                }
            }
            continue;
        }
        /* Collect Spinning Crystal Power-Up! */
        if (e->kind == EN_POWERUP) {
            if (fabsf(e->z - 11.5f) < 6.0f) {
                float ddx = e->x - W.px, ddy = e->y - W.py;
                if (ddx * ddx + ddy * ddy < 5.5f * 5.5f) {
                    if (e->sub == 0 && W.laser_lvl < 3) {
                        W.laser_lvl++;
                        game_comm("UPGRADE!", W.laser_lvl == 3 ? "TRIPLE PLASMA!" : "HYPER TWIN LASER!", C_HUD_GREEN, 2.0f, true);
                    } else if (e->sub == 1 && W.bombs < 5) {
                        W.bombs++;
                        game_comm("ARMORY", "+1 NOVA BOMB!", C_HUD_CYAN, 1.8f, false);
                    } else {
                        W.shield = clampf(W.shield + 40.0f, 0.0f, W.max_shield);
                        game_comm("REPAIR", "+40 SHIELD!", C_HUD_GREEN, 1.8f, false);
                    }
                    W.score += 200;
                    add_fx(1, e->x, e->y, e->z, 1.0f, 6.0f, 0.3f, MAT_GREEN, C_HUD_GREEN);
                    plat_sfx(SFX_POWERUP);
                    e->used = false;
                }
            }
            continue;
        }

        /* Enemy plasma fire */
        e->fire_t -= dt;
        if (e->fire_t <= 0.0f && e->z > 32.0f && e->z < 195.0f) {
            e->fire_t = (e->kind == EN_FRIGATE) ? 1.15f : 1.65f;
            float dxp = W.px - e->x, dyp = W.py - e->y, dzp = 11.5f - e->z;
            float dl = sqrtf(dxp * dxp + dyp * dyp + dzp * dzp) + 1e-5f;
            float es = 108.0f + W.stage * 10.0f;
            spawn_shot(false, false, -1, e->x, e->y, e->z - 2.0f, dxp / dl * es, dyp / dl * es, dzp / dl * es, 14.0f);
        }

        /* Direct ram collision */
        if (fabsf(e->z - 11.5f) < 4.5f) {
            float ddx = e->x - W.px, ddy = e->y - W.py;
            float cr = (e->kind == EN_FRIGATE) ? 4.8f : 3.2f;
            if (ddx * ddx + ddy * ddy < cr * cr) {
                damage_player(20.0f);
                spawn_explosion(e->x, e->y, e->z, 4.0f, MAT_FIRE);
                e->used = false;
            }
        }
    }

    /* --- Step Articulated 3D Stage Boss --- */
    if (W.boss.active) {
        boss_t *b = &W.boss;
        b->t += dt;
        if (b->flash_t > 0.0f) b->flash_t = fmaxf(0.0f, b->flash_t - dt);
        for (int w = 0; w < 2; w++) if (b->wing_flash[w] > 0.0f) b->wing_flash[w] = fmaxf(0.0f, b->wing_flash[w] - dt);

        if (b->dying) {
            b->die_t -= dt;
            if (((int)(b->die_t * 14.0f) & 1) == 0 && wrandi(3) == 0) {
                spawn_explosion(b->x + (wrandf() - 0.5f) * 18.0f, b->y + (wrandf() - 0.5f) * 9.0f, b->z - 2.0f, 6.0f, MAT_FIRE);
                W.shake = 4.0f;
            }
            if (b->die_t <= 0.0f) {
                b->active = false;
                W.score += 2000 + W.stage * 1000;
                W.save.medals |= (uint8_t)(1u << W.stage);
                if (W.stage + 1 < STAGE_COUNT && W.save.unlocked < W.stage + 2) W.save.unlocked = (uint8_t)(W.stage + 2);
                W.save.total_kills += W.kills;
                game_save_now();
                W.mode = MODE_CLEAR;
                W.mode_t = 0.0f;
                game_comm("MISSION CLEAR!", "TARGET DESTROYED!", C_HUD_GOLD, 3.0f, true);
            }
        } else {
            /* Approach to dramatic close-up battle distance z=56 and weave cinematically */
            float target_z = 56.0f + sinf(b->t * 0.7f) * 7.0f;
            b->z += (target_z - b->z) * fminf(1.0f, dt * 3.0f);
            b->x = sinf(b->t * (0.85f + b->stage * 0.12f)) * 8.5f;
            b->y = 7.4f + cosf(b->t * 1.15f) * 2.0f;

            b->fire_t -= dt;
            if (b->fire_t <= 0.0f) {
                b->fire_t = 0.92f - b->stage * 0.08f;
                float es = 112.0f + b->stage * 10.0f;
                /* Fire from active wing cannons or central core! */
                bool fired_wing = false;
                for (int w = 0; w < 2; w++) {
                    if (b->wing_hp[w] <= 0.0f) continue;
                    fired_wing = true;
                    float wx = b->x + (w ? 11.8f : -11.8f);
                    float dxp = W.px - wx, dyp = W.py - b->y, dzp = 11.5f - b->z;
                    float dl = sqrtf(dxp * dxp + dyp * dyp + dzp * dzp) + 1e-5f;
                    spawn_shot(false, false, -1, wx, b->y, b->z - 3.0f, dxp / dl * es, dyp / dl * es, dzp / dl * es, 15.0f);
                }
                if (!fired_wing || (((int)(b->t * 2.0f)) & 1)) {
                    /* Triple spread plasma volley from exposed core! */
                    for (int k = -1; k <= 1; k++) {
                        float dxp = (W.px + k * 5.5f) - b->x, dyp = W.py - b->y, dzp = 11.5f - b->z;
                        float dl = sqrtf(dxp * dxp + dyp * dyp + dzp * dzp) + 1e-5f;
                        spawn_shot(false, false, -1, b->x, b->y, b->z - 4.0f, dxp / dl * es, dyp / dl * es, dzp / dl * es, 16.0f);
                    }
                }
            }
            if (b->hp <= 0.0f) {
                b->dying = true;
                b->die_t = 1.9f;
                W.shake = 6.0f;
                plat_sfx(SFX_BOSS_DOWN);
                spawn_explosion(b->x, b->y, b->z, 9.0f, MAT_CYAN);
                game_comm("BOSS DOWN!", "CORE BREACHED!", C_HUD_GOLD, 2.2f, true);
            }
        }
    }

    /* --- Step 3D Projectiles (Twin Lasers, Homing Torpedoes & Enemy Plasma) --- */
    for (int i = 0; i < MAX_SHOTS; i++) {
        shot_t *s = &W.sh[i];
        if (!s->used) continue;
        s->life -= dt;
        if (s->life <= 0.0f || s->z > 320.0f || s->z < -10.0f) { s->used = false; continue; }

        if (s->homing && s->from_player) {
            float tx = s->x, ty = s->y, tz = s->z + 60.0f;
            bool has_t = false;
            if (s->target_idx >= 0 && s->target_idx < MAX_ENEMIES && W.en[s->target_idx].used) {
                tx = W.en[s->target_idx].x; ty = W.en[s->target_idx].y; tz = W.en[s->target_idx].z;
                has_t = true;
            } else if (W.boss.active && !W.boss.dying) {
                tx = W.boss.x + (s->target_idx == -3 ? -11.8f : (s->target_idx == -4 ? 11.8f : 0.0f));
                ty = W.boss.y; tz = W.boss.z;
                has_t = true;
            }
            if (has_t) {
                float dxp = tx - s->x, dyp = ty - s->y, dzp = tz - s->z;
                float dl = sqrtf(dxp * dxp + dyp * dyp + dzp * dzp) + 1e-5f;
                s->vx = dxp / dl * 205.0f;
                s->vy = dyp / dl * 205.0f;
                s->vz = dzp / dl * 205.0f;
            }
        }

        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;

        if (s->from_player) {
            bool hit = false;
            /* Check enemies */
            for (int k = 0; k < MAX_ENEMIES && !hit; k++) {
                enemy_t *e = &W.en[k];
                if (!e->used || e->kind == EN_RING || e->kind == EN_POWERUP) continue;
                float hr = (e->kind == EN_FRIGATE) ? 5.6f : 3.8f;
                if (s->homing) hr += 2.2f;
                if (fabsf(s->z - e->z) < hr + 6.5f) {
                    float ddx = s->x - e->x, ddy = s->y - e->y;
                    if (ddx * ddx + ddy * ddy < hr * hr) {
                        hit = true;
                        e->hp -= s->dmg;
                        e->flash_t = 0.11f;
                        add_fx(2, s->x, s->y, s->z, 0.8f, 2.5f, 0.16f, MAT_GREEN, C_HUD_GREEN);
                        if (e->hp <= 0.0f) {
                            spawn_explosion(e->x, e->y, e->z, e->kind == EN_FRIGATE ? 5.8f : 3.6f, MAT_FIRE);
                            plat_sfx(SFX_EXPLODE);
                            W.score += (e->kind == EN_FRIGATE ? 300 : (e->kind == EN_TURRET ? 180 : 120));
                            W.kills++;
                            /* Drop power-up crystal from Heavy Frigates! */
                            if (e->kind == EN_FRIGATE && wrandi(2) == 0) {
                                spawn_enemy(EN_POWERUP, e->x, e->y, e->z, 0.0f, 0.0f, -cur_spd * 0.72f, (uint8_t)wrandi(3));
                            }
                            e->used = false;
                        } else {
                            plat_sfx(SFX_HIT);
                        }
                    }
                }
            }
            /* Check articulated Boss wings + core! */
            if (!hit && W.boss.active && !W.boss.dying && fabsf(s->z - W.boss.z) < 12.5f) {
                for (int w = 0; w < 2 && !hit; w++) {
                    if (W.boss.wing_hp[w] <= 0.0f) continue;
                    float wx = W.boss.x + (w ? 11.8f : -11.8f);
                    float ddx = s->x - wx, ddy = s->y - W.boss.y;
                    if (ddx * ddx + ddy * ddy < 7.4f * 7.4f) {
                        hit = true;
                        W.boss.wing_hp[w] -= s->dmg;
                        W.boss.wing_flash[w] = 0.12f;
                        add_fx(2, s->x, s->y, s->z, 1.0f, 3.2f, 0.18f, MAT_GOLD, C_HUD_GOLD);
                        if (W.boss.wing_hp[w] <= 0.0f) {
                            spawn_explosion(wx, W.boss.y, W.boss.z, 6.8f, MAT_FIRE);
                            plat_sfx(SFX_EXPLODE);
                            W.score += 500;
                            game_comm("CMDR VEX", "WING TURRET DOWN!", C_HUD_GREEN, 1.6f, false);
                        } else {
                            plat_sfx(SFX_HIT);
                        }
                    }
                }
                if (!hit) {
                    float ddx = s->x - W.boss.x, ddy = s->y - W.boss.y;
                    if (ddx * ddx + ddy * ddy < 6.2f * 6.2f) {
                        hit = true;
                        /* Core takes full damage when exposed (wings down), 65% while shielded */
                        float mult = (W.boss.wing_hp[0] <= 0.0f && W.boss.wing_hp[1] <= 0.0f) ? 1.25f : 0.7f;
                        W.boss.hp -= s->dmg * mult;
                        W.boss.flash_t = 0.11f;
                        add_fx(2, s->x, s->y, s->z, 1.2f, 3.6f, 0.18f, MAT_FIRE, C_HUD_GOLD);
                        plat_sfx(SFX_HIT);
                    }
                }
            }
            if (hit) s->used = false;
        } else {
            /* Enemy plasma vs Player Nova-X */
            if (fabsf(s->z - 11.5f) < 5.5f) {
                float ddx = s->x - W.px, ddy = s->y - W.py;
                if (ddx * ddx + ddy * ddy < 3.4f * 3.4f) {
                    if (W.roll_t > 0.0f) {
                        /* Deflect bolt right back at enemies!! */
                        s->from_player = true;
                        s->vz = 220.0f;
                        s->vx = -s->vx; s->vy = -s->vy;
                        s->dmg = 3.0f;
                        damage_player(0.0f); /* plays deflect chime + bonus */
                    } else {
                        damage_player(s->dmg);
                        s->used = false;
                    }
                }
            }
        }
    }

    update_lock_target();
}

static void step_fx_and_debris(float dt)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].used) continue;
        W.fx[i].t += dt;
        if (W.fx[i].t >= W.fx[i].len) W.fx[i].used = false;
    }
    for (int i = 0; i < MAX_DEBRIS; i++) {
        debris_t *d = &W.db[i];
        if (!d->used) continue;
        d->t += dt;
        d->x += d->vx * dt; d->y += d->vy * dt; d->z += d->vz * dt;
        d->rx += d->vrx * dt; d->ry += d->vry * dt;
        if (d->t >= d->len) d->used = false;
    }
}

/* ------------------------------------------------------------------ Input Router */

static void handle_ev(const game_ev_t *e)
{
    switch (e->type) {
    case EV_TOUCH_DOWN:
        W.touch = true;
        W.touch_drag = false;
        W.tx = W.tx0 = e->x;
        W.ty = W.ty0 = e->y;
        W.touch_t0 = W.t;
        if (W.mode == MODE_DARK) { W.mode = MODE_TITLE; W.touch_drag = true; break; }
        if (W.mode == MODE_PLAY) {
            if (e->y >= 184.0f && e->x >= 34.0f && e->x <= 104.0f) {
                game_trigger_boost();
                W.touch = false;
            } else if (e->y >= 184.0f && e->x >= 128.0f && e->x <= 198.0f) {
                game_trigger_bomb();
                W.touch = false;
            } else {
                fire_player_lasers();
            }
        }
        break;

    case EV_TOUCH_MOVE:
        W.tx = e->x; W.ty = e->y;
        if (fabsf(e->x - W.tx0) + fabsf(e->y - W.ty0) > 8.0f) W.touch_drag = true;
        break;

    case EV_TOUCH_UP: {
        bool was_tap = W.touch && !W.touch_drag && (W.t - W.touch_t0 < 0.34f);
        bool was_charge = W.charge_t >= 0.34f;
        W.touch = false;
        W.touch_drag = false;
        W.charge_t = 0.0f;

        if (W.mode == MODE_PLAY) {
            if (was_charge) {
                fire_charge_torpedo();
            } else if (was_tap) {
                if (W.t - W.last_tap_t < 0.32f) {
                    game_trigger_roll(e->x >= LC ? 1.0f : -1.0f);
                    W.last_tap_t = -10.0f;
                } else {
                    W.last_tap_t = W.t;
                    fire_player_lasers();
                }
            }
            break;
        }
        if (!was_tap) break;

        if (W.mode == MODE_TITLE) {
            if (e->y >= 134.0f && e->y < 161.0f) {
                W.score = 0; W.kills = 0; W.rings = 0; W.hits_taken = 0; W.laser_lvl = 1; W.bombs = 3;
                game_start_stage(W.stage);
                plat_sfx(SFX_TAP);
            } else if (e->y >= 161.0f && e->y < 188.0f) {
                W.mode = MODE_STAGE; W.mode_t = 0.0f;
                e3d_set_theme(W.stage);
                plat_sfx(SFX_TAP);
            } else if (e->y >= 188.0f && e->y <= 216.0f) {
                W.steer = (uint8_t)((W.steer + 1) % STEER_COUNT);
                game_level_gyro();
                game_save_now();
                plat_sfx(SFX_TAP);
            }
        } else if (W.mode == MODE_STAGE) {
            if (e->y >= 176.0f) {
                W.score = 0; W.kills = 0; W.rings = 0; W.hits_taken = 0; W.laser_lvl = 1; W.bombs = 3;
                game_start_stage(W.stage);
                plat_sfx(SFX_TAP);
            } else if (e->x < 96.0f) {
                W.stage = (uint8_t)((W.stage + STAGE_COUNT - 1) % STAGE_COUNT);
                e3d_set_theme(W.stage);
                plat_sfx(SFX_TAP);
            } else if (e->x > 136.0f) {
                W.stage = (uint8_t)((W.stage + 1) % STAGE_COUNT);
                e3d_set_theme(W.stage);
                plat_sfx(SFX_TAP);
            }
        } else if (W.mode == MODE_CLEAR) {
            if (e->y >= 148.0f && e->y < 182.0f) {
                game_start_stage((W.stage + 1) % STAGE_COUNT);
                plat_sfx(SFX_TAP);
            } else if (e->y >= 182.0f) {
                W.mode = MODE_TITLE; W.mode_t = 0.0f;
                plat_sfx(SFX_TAP);
            }
        } else if (W.mode == MODE_OVER) {
            if (e->y >= 148.0f && e->y < 182.0f) {
                W.score = 0; W.kills = 0; W.rings = 0; W.hits_taken = 0; W.laser_lvl = 1; W.bombs = 3;
                game_start_stage(W.stage);
                plat_sfx(SFX_TAP);
            } else if (e->y >= 182.0f) {
                W.mode = MODE_TITLE; W.mode_t = 0.0f;
                plat_sfx(SFX_TAP);
            }
        } else if (W.mode == MODE_MENU) {
            /* 5 crisp rows at y=48, 76, 104, 132, 160 (h=24) */
            int row = (int)floorf((e->y - 46.0f) / 28.0f);
            if (row == 0) {
                W.mode = W.menu_from;
                if (W.mode == MODE_MENU || W.mode == MODE_DARK) W.mode = MODE_TITLE;
                plat_sfx(SFX_TAP);
            } else if (row == 1) {
                W.steer = (uint8_t)((W.steer + 1) % STEER_COUNT);
                game_level_gyro(); game_save_now(); plat_sfx(SFX_TAP);
            } else if (row == 2) {
                W.sound = (uint8_t)((W.sound + 2) % 3);
                plat_set_volume_mode(W.sound); game_save_now(); plat_sfx(SFX_TAP);
            } else if (row == 3) {
                W.mode = MODE_STAGE; W.mode_t = 0.0f; e3d_set_theme(W.stage); plat_sfx(SFX_TAP);
            } else if (row == 4) {
                if (e->x < LC) { game_save_now(); plat_sfx(SFX_TAP); plat_open_library(); }
                else { W.mode = MODE_TITLE; W.mode_t = 0.0f; plat_sfx(SFX_TAP); }
            }
        }
        break;
    }

    case EV_BOOT_DOWN:
        W.boot = true; W.boot_t0 = W.t;
        if (W.mode == MODE_DARK) { W.mode = MODE_TITLE; break; }
        if (W.mode == MODE_PLAY) fire_player_lasers();
        break;

    case EV_BOOT_UP: {
        bool charge = W.charge_t >= 0.34f;
        W.boot = false;
        W.charge_t = 0.0f;
        if (W.mode == MODE_PLAY) {
            if (charge) {
                fire_charge_torpedo();
            } else if (W.t - W.last_boot_t < 0.32f) {
                game_trigger_roll(1.0f);
                W.last_boot_t = -10.0f;
            } else {
                W.last_boot_t = W.t;
            }
        } else if (W.mode == MODE_TITLE || W.mode == MODE_STAGE) {
            W.score = 0; W.kills = 0; W.rings = 0; W.hits_taken = 0; W.laser_lvl = 1; W.bombs = 3;
            game_start_stage(W.stage);
            plat_sfx(SFX_TAP);
        } else if (W.mode == MODE_CLEAR) {
            game_start_stage((W.stage + 1) % STAGE_COUNT);
            plat_sfx(SFX_TAP);
        } else if (W.mode == MODE_OVER) {
            W.score = 0; W.kills = 0; W.rings = 0; W.hits_taken = 0; W.laser_lvl = 1; W.bombs = 3;
            game_start_stage(W.stage);
            plat_sfx(SFX_TAP);
        } else if (W.mode == MODE_MENU) {
            W.mode = W.menu_from;
            if (W.mode == MODE_MENU || W.mode == MODE_DARK) W.mode = MODE_TITLE;
            plat_sfx(SFX_TAP);
        }
        break;
    }

    case EV_PWR_TAP:
        if (W.mode == MODE_DARK) { W.mode = MODE_TITLE; }
        else if (W.mode == MODE_MENU) {
            W.mode = W.menu_from;
            if (W.mode == MODE_MENU || W.mode == MODE_DARK) W.mode = MODE_TITLE;
            plat_sfx(SFX_TAP);
        } else {
            W.menu_from = W.mode;
            W.mode = MODE_MENU;
            W.mode_t = 0.0f;
            plat_sfx(SFX_TAP);
        }
        break;

    case EV_PWR_HOLD:
        if (W.mode != MODE_TITLE) game_save_now();
        plat_hush();
        W.mode = MODE_DARK;
        plat_power_off();
        break;

    case EV_SET:
        switch (e->a) {
        case SET_STAGE: W.stage = (uint8_t)clampi(e->b, 0, STAGE_COUNT - 1); e3d_set_theme(W.stage); break;
        case SET_STEER: W.steer = (uint8_t)clampi(e->b, 0, STEER_COUNT - 1); break;
        case SET_SOUND: W.sound = (uint8_t)clampi(e->b, 0, 2); plat_set_volume_mode(W.sound); break;
        case SET_AUTO:  W.auto_pilot = (e->b != 0); break;
        case SET_GOD:   W.god_mode = (e->b != 0); break;
        case SET_BOSS:  if (W.mode == MODE_PLAY && !W.boss.active) spawn_boss(W.stage); break;
        case SET_ROLL:  game_trigger_roll(1.0f); break;
        case SET_BOMB:  game_trigger_bomb(); break;
        }
        break;

    default: break;
    }
}

/* ------------------------------------------------------------------ Public Lifecycle */

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    e3d_init();
    W.rng = plat_rand() | 1u;
    load_save();
    plat_set_volume_mode(W.sound);
    W.mode = MODE_TITLE;
    W.stage = 0;
    W.shield = W.max_shield = 100.0f;
    W.boost_en = 100.0f;
    W.laser_lvl = 1;
    W.bombs = 3;
    W.lock_id = -1;
    W.last_tap_t = W.last_boot_t = -10.0f;
    seed_stage_scenery(0);
    plat_log("novawing 3D engine ready (232x232 -> 464x464 2x AMOLED)");
}

static void step(float dt)
{
    W.t += dt;
    W.mode_t += dt;
    if (W.comm_t > 0.0f) W.comm_t = fmaxf(0.0f, W.comm_t - dt);
    if (W.shake > 0.0f) W.shake = fmaxf(0.0f, W.shake - dt * 11.0f);

    if (W.mode == MODE_PLAY) {
        step_play(dt);
        step_fx_and_debris(dt);
    } else if (W.mode == MODE_TITLE || W.mode == MODE_STAGE) {
        W.scroll_z += 52.0f * dt;
        for (int i = 0; i < MAX_PROPS; i++) {
            if (!W.pr[i].used) continue;
            W.pr[i].z -= 52.0f * dt;
            if (W.pr[i].z < -15.0f) W.pr[i].z += 340.0f;
            W.pr[i].rx += W.pr[i].vrx * dt;
            W.pr[i].ry += W.pr[i].vry * dt;
        }
    } else {
        step_fx_and_debris(dt);
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)t;
    if (m && m->valid) {
        W.mot = *m;
        if (!W.imu_ok) { W.imu_ok = true; game_level_gyro(); }
    }
    game_ev_t e;
    while (pop_ev(&e)) handle_ev(&e);
    if (dt > 0.1f) dt = 0.1f;
    s_acc += dt;
    int n = 0;
    while (s_acc >= STEP && n < 4) {
        step(STEP);
        s_acc -= STEP;
        n++;
    }
    if (n == 4) s_acc = 0.0f;
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }
void game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW]) { draw_band_z(B, zbuf); }

int game_frame_ms(void)
{
    if (W.mode == MODE_DARK) return 50;
    return 16; /* Target 60 FPS high-def 3D! */
}

uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 225; }

void game_sound(game_sound_t *s)
{
    memset(s, 0, sizeof(*s));
    s->paused = (W.mode == MODE_DARK);
    s->title  = (W.mode == MODE_TITLE || W.mode == MODE_STAGE);
    if (W.mode == MODE_PLAY) {
        s->playing = true;
        s->engine = true;
        s->rpm = W.boost_t > 0.0f ? 1.0f : 0.45f;
        s->boost = W.boost_t > 0.0f ? 1.0f : 0.0f;
        s->boss = W.boss.active && !W.boss.dying;
    }
}

void game_status(char *buf, int n)
{
    static const char *const MODES[] = {"title", "stage", "play", "clear", "over", "menu", "dark"};
    static const char *const STR[]   = {"gyro", "touch"};
    snprintf(buf, (size_t)n,
             "mode=%s stage=%d(%s) dist=%.0f/%.0f score=%lu kills=%u rings=%u sh=%.0f/%d bombs=%u lvl=%u boss=%d(%.0f) tris=%d steer=%s",
             MODES[W.mode % 7], W.stage, STAGES[W.stage].name,
             W.dist, STAGES[W.stage].boss_dist,
             (unsigned long)W.score, (unsigned)W.kills, (unsigned)W.rings,
             W.shield, (int)W.max_shield, (unsigned)W.bombs, (unsigned)W.laser_lvl,
             W.boss.active ? 1 : 0, W.boss.hp, e3d_stat_tris(), STR[W.steer % STEER_COUNT]);
}
