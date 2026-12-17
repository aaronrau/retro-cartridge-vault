// HAMSTER SKIES — Circular Zero-Gravity Asteroids Gameplay with Hamster Ball Rockets,
// Sky-Ace Birds, Splitting Giant Pigeons & Acorns, Golden Mecha-Owl UFO, AI Buddy & 2P BLE Co-Op!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F       3.14159265f
#define TWO_PI_F   6.28318530f
#define SAVE_MAGIC 0x48534B31u /* "HSK1" */
#define EV_QSIZE   32

hsky_t H;

static game_ev_t s_q[EV_QSIZE];
static volatile int s_qh, s_qt;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static uint32_t rng_next(void)
{
    H.rng = H.rng * 1664525u + 1013904223u;
    return H.rng;
}
static int   irand(int n) { return n > 0 ? (int)((rng_next() >> 8) % (uint32_t)n) : 0; }
static float frand(void)  { return (float)(rng_next() & 0xFFFFu) / 65535.0f; }

static float ang_diff(float a, float b)
{
    float d = a - b;
    while (d > PI_F) d -= TWO_PI_F;
    while (d < -PI_F) d += TWO_PI_F;
    return d;
}

/* Seamless classic Asteroids wrap-around adapted natively to a circular watch sky! */
static void wrap_arena(float *x, float *y, float pad)
{
    float lim = (float)ARENA_R + pad;
    float d2 = (*x) * (*x) + (*y) * (*y);
    if (d2 > lim * lim) {
        float d = sqrtf(d2);
        float target = lim - 3.5f;
        *x = -(*x / d) * target;
        *y = -(*y / d) * target;
    }
}

void hsky_save_persist(void)
{
    H.save.magic = SAVE_MAGIC;
    plat_save(&H.save, sizeof(H.save));
}

void hsky_set_banner(const char *txt, float secs)
{
    snprintf(H.banner, sizeof(H.banner), "%.21s", txt ? txt : "");
    H.banner_t = secs;
}

void hsky_spawn_feathers(float x, float y, uint8_t col, int count, float spd)
{
    for (int k = 0; k < count; k++) {
        int slot = -1;
        for (int i = 0; i < MAX_PARTS; i++) {
            if (H.parts[i].life <= 0) { slot = i; break; }
        }
        if (slot < 0) slot = irand(MAX_PARTS);
        float ang = frand() * TWO_PI_F;
        float v = spd * (0.35f + 0.90f * frand());
        H.parts[slot] = (part_t){
            .x = x, .y = y,
            .vx = cosf(ang) * v, .vy = sinf(ang) * v,
            .life = 0.30f + 0.40f * frand(),
            .col = col,
            .sz = (uint8_t)(1 + (irand(3) == 0 ? 2 : 1)),
        };
    }
}

static void spawn_enemy(uint8_t kind, uint8_t size, float x, float y, float vx, float vy, uint8_t tint)
{
    static const float RAD[3] = {6.0f, 10.5f, 15.0f};
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!H.en[i].alive) {
            H.en[i] = (enemy_t){
                .alive = true,
                .kind = kind,
                .size = size > 2 ? 2 : size,
                .tint = tint & 3,
                .x = x, .y = y,
                .vx = vx, .vy = vy,
                .ang = frand() * TWO_PI_F,
                .spin = (frand() - 0.5f) * (kind == EN_ACORN ? 4.5f : 1.5f),
                .r = RAD[size > 2 ? 2 : size],
            };
            return;
        }
    }
}

static void drop_powerup(float x, float y)
{
    for (int i = 0; i < MAX_PUPS; i++) {
        if (!H.pup[i].alive) {
            H.pup[i] = (pup_t){
                .alive = true,
                .kind = (uint8_t)irand(3),
                .x = x, .y = y,
                .life = 11.0f,
            };
            return;
        }
    }
}

static void spawn_owl_ufo(void)
{
    if (H.owl.active) return;
    bool from_left = (irand(2) == 0);
    float y = (frand() - 0.5f) * 110.0f;
    H.owl = (owl_ufo_t){
        .active = true,
        .x = from_left ? -(float)(ARENA_R - 6) : (float)(ARENA_R - 6),
        .y = y,
        .vx = from_left ? 44.0f : -44.0f,
        .vy = (frand() - 0.5f) * 18.0f,
        .fire_t = 1.3f,
        .hp = 3 + (H.wave > 3 ? 1 : 0),
        .hit_t = 0,
    };
    plat_sfx(SFX_OWL_SIREN);
    hsky_set_banner("GOLDEN OWL UFO!", 1.4f);
}

void hsky_spawn_wave(int wave)
{
    H.wave = (uint8_t)wave;
    int count = 3 + wave;
    if (count > 8) count = 8;
    float base_spd = 24.0f + (float)wave * 3.5f;
    if (base_spd > 56.0f) base_spd = 56.0f;

    for (int i = 0; i < count; i++) {
        /* Spawn safely around the outer rim, away from pilots in the center! */
        float a = ((float)i / (float)count) * TWO_PI_F + frand() * 0.45f;
        float dist = (float)ARENA_R - 14.0f;
        float x = cosf(a) * dist;
        float y = sinf(a) * dist;
        float va = a + PI_F + (frand() - 0.5f) * 1.4f;
        float spd = base_spd * (0.75f + 0.5f * frand());
        uint8_t kind = (i % 3 == 2) ? EN_ACORN : EN_PIGEON;
        spawn_enemy(kind, 2, x, y, cosf(va) * spd, sinf(va) * spd, (uint8_t)(i & 3));
    }

    H.owl_spawn_t = 14.0f + frand() * 6.0f;
    char b[22];
    snprintf(b, sizeof(b), "WAVE %d - FLOCK IN!", wave);
    hsky_set_banner(b, 1.4f);
}

static void init_pilot(int idx, bool active, uint8_t hero, float x, float y)
{
    H.p[idx] = (pilot_t){
        .active = active,
        .alive = active,
        .hero = hero,
        .x = x, .y = y,
        .rx = x, .ry = y,
        .ang = -PI_F * 0.5f,
        .rang = -PI_F * 0.5f,
        .inv_t = 2.4f,
        .shield = true, /* start with 1 protective Hamster-Ball shield! */
        .lives = 3,
    };
}

void hsky_start_run(hmode_t mode, uint32_t seed)
{
    H.rng = seed ? seed : (plat_rand() | 1u);
    H.mode = mode;
    H.st = ST_PLAY;
    memset(H.en, 0, sizeof(H.en));
    memset(H.bul, 0, sizeof(H.bul));
    memset(H.pup, 0, sizeof(H.pup));
    memset(H.parts, 0, sizeof(H.parts));
    memset(&H.owl, 0, sizeof(H.owl));
    H.wave_clear_t = 0;
    H.shake_t = 0;
    H.new_best = false;
    H.gyro_need_zero = true;

    uint8_t my_hero = H.save.hero & 1u;
    if (mode == MODE_SOLO) {
        init_pilot(0, true, my_hero, 0, 0);
        init_pilot(1, false, my_hero ^ 1u, 0, 0);
    } else {
        float off = (mode == MODE_BLE_COOP && !H.mp_is_host) ? 24.0f : -24.0f;
        init_pilot(0, true, my_hero, off, 0);
        init_pilot(1, true, my_hero ^ 1u, -off, 0);
    }
    hsky_spawn_wave(1);
}

static void spawn_bullet(uint8_t owner, bool from_owl, float x, float y, float ang, float spd)
{
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!H.bul[i].alive) {
            H.bul[i] = (bullet_t){
                .alive = true,
                .from_owl = from_owl,
                .owner = owner,
                .x = x, .y = y,
                .vx = cosf(ang) * spd,
                .vy = sinf(ang) * spd,
                .life = from_owl ? 1.8f : 0.92f,
            };
            return;
        }
    }
}

void hsky_fire_pilot(int pidx, bool from_net)
{
    pilot_t *p = &H.p[pidx & 1];
    if (!p->active || !p->alive) return;
    if (!from_net && p->fire_cd > 0) return;

    float cd = (p->turbo_t > 0) ? 0.11f : 0.21f;
    p->fire_cd = cd;
    float nx = p->x + cosf(p->ang) * 11.0f;
    float ny = p->y + sinf(p->ang) * 11.0f;
    float spd = 195.0f;

    spawn_bullet((uint8_t)pidx, false, nx, ny, p->ang, spd);
    if (p->spread_t > 0) {
        spawn_bullet((uint8_t)pidx, false, nx, ny, p->ang - 0.26f, spd);
        spawn_bullet((uint8_t)pidx, false, nx, ny, p->ang + 0.26f, spd);
    }
    plat_sfx(SFX_SEED);
    if (pidx == 0 && !from_net && H.mode == MODE_BLE_COOP) {
        mp_send_shot(p->x, p->y, p->ang, false);
    }
}

void hsky_dash_pilot(int pidx, bool from_net)
{
    pilot_t *p = &H.p[pidx & 1];
    if (!p->active || !p->alive) return;
    if (!from_net && p->dash_cd > 0) return;

    p->dash_cd = 3.2f;
    p->dash_t = 0.28f;
    p->inv_t = fmaxf(p->inv_t, 0.45f);
    p->vx = cosf(p->ang) * 175.0f;
    p->vy = sinf(p->ang) * 175.0f;
    hsky_spawn_feathers(p->x, p->y, (p->hero == HERO_HAMSTER) ? 14 : 18, 12, 65.0f);
    plat_sfx(SFX_DASH);
    if (pidx == 0 && !from_net && H.mode == MODE_BLE_COOP) {
        mp_send_shot(p->x, p->y, p->ang, true);
    }
}

static void split_enemy(int idx, int killer_pilot, bool from_net)
{
    if (idx < 0 || idx >= MAX_ENEMIES || !H.en[idx].alive) return;
    enemy_t e = H.en[idx];
    H.en[idx].alive = false;

    uint8_t fcol = (e.kind == EN_ACORN) ? 24 : (uint8_t)(28 + e.tint * 3);
    hsky_spawn_feathers(e.x, e.y, fcol, e.size == 2 ? 14 : 8, e.size == 2 ? 75.0f : 52.0f);
    plat_sfx(e.size >= 1 ? SFX_POOF_BIG : SFX_POOF_SM);

    if (e.size > 0) {
        /* Classic Asteroids split: Jumbo -> 2 Medium, Medium -> 2 Tiny Chicks! */
        float spd = sqrtf(e.vx * e.vx + e.vy * e.vy) * 1.24f + 12.0f;
        float base_a = atan2f(e.vy, e.vx);
        for (int k = 0; k < 2; k++) {
            float a = base_a + (k == 0 ? 0.65f : -0.65f) + (frand() - 0.5f) * 0.25f;
            spawn_enemy(e.kind, (uint8_t)(e.size - 1),
                        e.x + cosf(a) * 5.0f, e.y + sinf(a) * 5.0f,
                        cosf(a) * spd, sinf(a) * spd, (uint8_t)((e.tint + k) & 3));
        }
    } else if (irand(9) == 0) {
        drop_powerup(e.x, e.y);
    }

    static const uint32_t PTS[3] = {100, 50, 20};
    if (killer_pilot == 0 || killer_pilot == 1) {
        H.p[killer_pilot].score += PTS[e.size];
    }
    if (!from_net && killer_pilot == 0 && H.mode == MODE_BLE_COOP) {
        mp_send_kill((uint8_t)idx);
    }
}

void hsky_apply_peer_kill(uint8_t eidx, uint32_t peer_score)
{
    H.p[1].score = peer_score;
    if (eidx < MAX_ENEMIES && H.en[eidx].alive) {
        split_enemy((int)eidx, 1, true);
    }
}

static void check_gameover(void)
{
    bool any_up = false;
    for (int i = 0; i < 2; i++) {
        if (H.p[i].active && (H.p[i].alive || H.p[i].lives > 0)) any_up = true;
    }
    if (!any_up && H.st == ST_PLAY) {
        H.st = ST_GAMEOVER;
        H.shake_t = 0.35f;
        plat_sfx(SFX_GAMEOVER);
        uint32_t total = H.p[0].score + (H.mode == MODE_SOLO ? 0 : H.p[1].score);
        bool changed = false;
        if (total > H.save.best_score) {
            H.save.best_score = total;
            H.new_best = true;
            changed = true;
        }
        if (H.wave > H.save.best_wave) {
            H.save.best_wave = H.wave;
            changed = true;
        }
        if (changed) hsky_save_persist();
    }
}

static void hit_pilot(int pidx)
{
    pilot_t *p = &H.p[pidx];
    if (!p->active || !p->alive || p->inv_t > 0) return;

    if (p->shield) {
        p->shield = false;
        p->inv_t = 1.6f;
        H.shake_t = 0.16f;
        hsky_spawn_feathers(p->x, p->y, 18, 14, 80.0f);
        plat_sfx(SFX_SHIELD);
        if (pidx == 0) hsky_set_banner("SHIELD BOUNCE!", 0.9f);
        return;
    }

    H.shake_t = 0.28f;
    hsky_spawn_feathers(p->x, p->y, 14, 18, 85.0f);
    plat_sfx(SFX_HIT);

    if (p->lives > 1) {
        p->lives--;
        p->x = (pidx == 0) ? -14.0f : 14.0f;
        p->y = 0;
        p->vx = p->vy = 0;
        p->inv_t = 2.8f;
        p->spread_t = 0;
        p->turbo_t = 0;
    } else {
        p->lives = 0;
        p->alive = false;
        p->revive_p = 0;
        if (H.mode != MODE_SOLO && H.p[pidx ^ 1].alive) {
            hsky_set_banner(pidx == 0 ? "BUDDY CAN REVIVE!" : "FLY NEAR TO REVIVE!", 1.8f);
        }
        check_gameover();
    }
}

/* Smart AI Bird/Hamster Wingman for MODE_BUDDY! */
static void update_ai_buddy(float dt)
{
    pilot_t *b = &H.p[1];
    if (!b->active || !b->alive) return;

    /* Priority 1: Fly over to revive downed P1! */
    float tx = 0, ty = 0;
    bool want_fire = false;
    if (!H.p[0].alive) {
        tx = H.p[0].x;
        ty = H.p[0].y;
    } else {
        /* Priority 2: Target Golden Owl or nearest Bird/Acorn */
        float best_d2 = 1e9f;
        bool found = false;
        if (H.owl.active) {
            tx = H.owl.x; ty = H.owl.y;
            found = true;
        } else {
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (!H.en[i].alive) continue;
                float dx = H.en[i].x - b->x, dy = H.en[i].y - b->y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) { best_d2 = d2; tx = H.en[i].x; ty = H.en[i].y; found = true; }
            }
        }
        if (found) {
            float dx = tx - b->x, dy = ty - b->y;
            float dist = sqrtf(dx * dx + dy * dy) + 1e-4f;
            float desired = atan2f(dy, dx);
            float da = ang_diff(desired, b->ang);
            b->ang += clampf(da, -5.5f * dt, 5.5f * dt);
            /* Keep safe orbit distance (~48 px) while firing! */
            if (dist < 36.0f) {
                b->vx -= (dx / dist) * 95.0f * dt;
                b->vy -= (dy / dist) * 95.0f * dt;
                b->thrust = 0.6f;
            } else if (dist > 62.0f) {
                b->vx += cosf(b->ang) * 95.0f * dt;
                b->vy += sinf(b->ang) * 95.0f * dt;
                b->thrust = 0.8f;
            } else {
                b->thrust = 0.3f;
            }
            if (fabsf(da) < 0.25f && dist < 130.0f) want_fire = true;
            goto integrate;
        }
    }

    {
        float dx = tx - b->x, dy = ty - b->y;
        float desired = atan2f(dy, dx);
        b->ang += clampf(ang_diff(desired, b->ang), -6.0f * dt, 6.0f * dt);
        b->vx += cosf(b->ang) * 110.0f * dt;
        b->vy += sinf(b->ang) * 110.0f * dt;
        b->thrust = 0.9f;
    }

integrate:
    b->vx *= (1.0f - dt * 1.15f);
    b->vy *= (1.0f - dt * 1.15f);
    b->x += b->vx * dt;
    b->y += b->vy * dt;
    wrap_arena(&b->x, &b->y, 4.0f);
    if (want_fire) hsky_fire_pilot(1, false);
}

/* ------------------------------------------------------------------ Input & Menus */

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int next = (s_qh + 1) % EV_QSIZE;
    if (next != s_qt) {
        s_q[s_qh] = *e;
        s_qh = next;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool ev_pop(game_ev_t *out)
{
    bool ok = false;
    plat_lock();
    if (s_qt != s_qh) {
        *out = s_q[s_qt];
        s_qt = (s_qt + 1) % EV_QSIZE;
        ok = true;
    }
    plat_unlock();
    return ok;
}

static void handle_title_tap(float x, float y)
{
    if (y >= 88 && y < 116 && x >= 44 && x <= 188) {
        /* 1P + AI BUDDY (Hamster & Bird Team right out of the box!) */
        mp_stop();
        plat_sfx(SFX_TAP);
        hsky_start_run(MODE_BUDDY, 0);
    } else if (y >= 118 && y < 146 && x >= 44 && x <= 188) {
        /* 2P BLE CO-OP */
        plat_sfx(SFX_TAP);
        H.mode = MODE_BLE_COOP;
        H.st = ST_LOBBY;
        mp_start_auto();
    } else if (y >= 148 && y < 174 && x >= 44 && x <= 188) {
        /* 1P SOLO CLASSIC */
        mp_stop();
        plat_sfx(SFX_TAP);
        hsky_start_run(MODE_SOLO, 0);
    } else if (y >= 176 && y <= 204 && x >= 44 && x < 116) {
        /* Switch Hero: HAMSTER / BIRD */
        H.save.hero ^= 1;
        hsky_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 176 && y <= 204 && x >= 116 && x <= 188) {
        /* Switch Audio */
        H.save.sound_mode = (uint8_t)((H.save.sound_mode + 1) % 3);
        plat_set_volume_mode(H.save.sound_mode);
        hsky_save_persist();
        plat_sfx(SFX_TAP);
    }
}

static void handle_lobby_tap(float x, float y)
{
    (void)x;
    if (y >= 156 && y <= 194) {
        mp_stop();
        H.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_pause_tap(float x, float y)
{
    if (x < 48 || x > 184) { H.st = ST_PLAY; H.gyro_need_zero = true; plat_sfx(SFX_TAP); return; }
    if (y >= 60 && y < 82) {
        H.st = ST_PLAY;
        H.gyro_need_zero = true;
        plat_sfx(SFX_TAP);
    } else if (y >= 82 && y < 104) {
        H.save.hero ^= 1;
        H.p[0].hero = H.save.hero;
        if (H.mode == MODE_BUDDY) H.p[1].hero = H.save.hero ^ 1;
        hsky_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 104 && y < 126) {
        H.save.gyro_on ^= 1;
        H.gyro_need_zero = true;
        hsky_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 126 && y < 148) {
        H.save.sound_mode = (uint8_t)((H.save.sound_mode + 1) % 3);
        plat_set_volume_mode(H.save.sound_mode);
        hsky_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 148 && y < 170) {
        mp_stop();
        hsky_start_run(H.mode == MODE_BLE_COOP ? MODE_BUDDY : H.mode, 0);
        plat_sfx(SFX_TAP);
    } else if (y >= 170 && y < 198) {
        mp_stop();
        hsky_save_persist();
        plat_open_library();
    }
}

static void handle_gameover_tap(float x, float y)
{
    (void)x;
    if (y >= 130 && y <= 162) {
        plat_sfx(SFX_TAP);
        if (H.mode == MODE_BLE_COOP && H.mp_state == PLAT_MP_CONNECTED && H.mp_is_host) {
            uint32_t seed = plat_rand() | 1u;
            hsky_start_run(MODE_BLE_COOP, seed);
            mp_send_start(seed);
        } else {
            mp_stop();
            hsky_start_run(H.mode == MODE_BLE_COOP ? MODE_BUDDY : H.mode, 0);
        }
    } else if (y >= 166 && y <= 198) {
        mp_stop();
        H.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_event(const game_ev_t *e)
{
    switch (e->type) {
    case EV_PWR_HOLD:
        mp_stop();
        hsky_save_persist();
        plat_power_off();
        return;

    case EV_PWR_TAP:
        if (H.st == ST_PLAY) { H.st = ST_PAUSE; plat_sfx(SFX_TAP); }
        else if (H.st == ST_PAUSE) { H.st = ST_PLAY; H.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        else if (H.st == ST_LOBBY) { mp_stop(); H.st = ST_TITLE; plat_sfx(SFX_TAP); }
        else if (H.st == ST_GAMEOVER) { mp_stop(); H.st = ST_TITLE; plat_sfx(SFX_TAP); }
        else if (H.st == ST_TITLE) {
            H.save.hero ^= 1;
            hsky_save_persist();
            plat_sfx(SFX_TAP);
        }
        return;

    case EV_BOOT_DOWN:
        H.boot_down = true;
        if (H.st == ST_TITLE) { plat_sfx(SFX_TAP); hsky_start_run(MODE_BUDDY, 0); }
        else if (H.st == ST_PAUSE) { H.st = ST_PLAY; H.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        else if (H.st == ST_GAMEOVER) handle_gameover_tap(LC, 146);
        else if (H.st == ST_PLAY) {
            if ((H.t - H.last_boot_t) < 0.30f) hsky_dash_pilot(0, false);
            else hsky_fire_pilot(0, false);
            H.last_boot_t = H.t;
        }
        return;

    case EV_BOOT_UP:
        H.boot_down = false;
        return;

    case EV_TOUCH_DOWN:
        H.t_down = true;
        H.t_x = e->x;
        H.t_y = e->y;
        if (H.st == ST_PLAY) {
            /* Tap right on your own pilot -> quick barrel-roll dash! Otherwise aim & fire! */
            float dx = (e->x - LC) - H.p[0].x;
            float dy = (e->y - LC) - H.p[0].y;
            if (dx * dx + dy * dy < 16.0f * 16.0f && H.p[0].dash_cd <= 0) {
                hsky_dash_pilot(0, false);
            } else {
                hsky_fire_pilot(0, false);
            }
        }
        return;

    case EV_TOUCH_MOVE:
        if (!H.t_down) return;
        H.t_x = e->x;
        H.t_y = e->y;
        return;

    case EV_TOUCH_UP:
        if (!H.t_down) return;
        H.t_down = false;
        if (H.st == ST_TITLE) handle_title_tap(e->x, e->y);
        else if (H.st == ST_LOBBY) handle_lobby_tap(e->x, e->y);
        else if (H.st == ST_PAUSE) handle_pause_tap(e->x, e->y);
        else if (H.st == ST_GAMEOVER) handle_gameover_tap(e->x, e->y);
        return;

    case EV_SET:
        switch (e->a) {
        case SET_MODE:
            if (e->b == MODE_BLE_COOP) { H.mode = MODE_BLE_COOP; H.st = ST_LOBBY; mp_start_auto(); }
            else hsky_start_run((hmode_t)(e->b % 3), 0x48534B2Au);
            break;
        case SET_HERO:  H.save.hero = e->b ? 1 : 0; H.p[0].hero = H.save.hero; break;
        case SET_WAVE:  memset(H.en, 0, sizeof(H.en)); hsky_spawn_wave(e->b > 0 ? e->b : 1); break;
        case SET_SOUND: H.save.sound_mode = (uint8_t)(e->b % 3); plat_set_volume_mode(H.save.sound_mode); break;
        case SET_GYRO:  H.save.gyro_on = e->b ? 1 : 0; H.gyro_need_zero = true; break;
        case SET_OWL:   spawn_owl_ufo(); break;
        case SET_PWRUP: drop_powerup(0, -28); break;
        }
        return;
    }
}

/* ------------------------------------------------------------------ Lifecycle & Tick */

void game_init(void)
{
    memset(&H, 0, sizeof(H));
    H.rng = 0x48534B2Au;

    hsky_save_t loaded = {0};
    if (plat_load(&loaded, sizeof(loaded)) == sizeof(loaded) && loaded.magic == SAVE_MAGIC) {
        H.save = loaded;
        if (H.save.hero > 1) H.save.hero = 0;
        if (H.save.sound_mode > 2) H.save.sound_mode = 2;
    } else {
        H.save.magic = SAVE_MAGIC;
        H.save.hero = HERO_HAMSTER;
        H.save.sound_mode = 2;
        H.save.gyro_on = 1; /* 360-degree auto-zeroed gyro ON by default! */
    }
    plat_set_volume_mode(H.save.sound_mode);

    /* Twinkling twilight starfield */
    for (int i = 0; i < MAX_STARS; i++) {
        float a = frand() * TWO_PI_F;
        float r = sqrtf(frand()) * (float)(ARENA_R - 2);
        H.stars[i] = (star_t){
            .x = (int8_t)(cosf(a) * r),
            .y = (int8_t)(sinf(a) * r),
            .spd = (uint8_t)(1 + irand(3)),
            .col = (uint8_t)(4 + irand(3)),
        };
    }

    draw_init();
    H.st = ST_TITLE;
    H.mode = MODE_BUDDY;
    H.gyro_need_zero = true;

    /* Populate lively background birds & acorns for the Title Screen! */
    for (int i = 0; i < 6; i++) {
        float a = (float)i * (TWO_PI_F / 6.0f);
        spawn_enemy((i & 1) ? EN_ACORN : EN_PIGEON, (uint8_t)(1 + (i & 1)),
                    cosf(a) * 76.0f, sinf(a) * 76.0f,
                    cosf(a + 1.8f) * 26.0f, sinf(a + 1.8f) * 26.0f, (uint8_t)(i & 3));
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    H.t = t;
    H.dt = dt = clampf(dt, 0.001f, 0.05f);

    game_ev_t ev;
    while (ev_pop(&ev)) handle_event(&ev);

    if (H.shake_t > 0) H.shake_t = fmaxf(0, H.shake_t - dt);
    if (H.banner_t > 0) H.banner_t = fmaxf(0, H.banner_t - dt);

    for (int i = 0; i < MAX_PARTS; i++) {
        if (H.parts[i].life > 0) {
            H.parts[i].x += H.parts[i].vx * dt;
            H.parts[i].y += H.parts[i].vy * dt;
            H.parts[i].vx *= (1.0f - dt * 1.6f);
            H.parts[i].vy *= (1.0f - dt * 1.6f);
            H.parts[i].life -= dt;
        }
    }

    mp_tick(dt);

    /* Drift background birds & acorns on Title / Lobby screens */
    if (H.st == ST_TITLE || H.st == ST_LOBBY) {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!H.en[i].alive) continue;
            H.en[i].x += H.en[i].vx * dt;
            H.en[i].y += H.en[i].vy * dt;
            H.en[i].ang += H.en[i].spin * dt;
            wrap_arena(&H.en[i].x, &H.en[i].y, H.en[i].r);
        }
        return;
    }

    if (H.st != ST_PLAY) return;

    /* 1. Pilot Timers & Local P1 Zero-Gravity Controls (360° Gyro + Touch Auto-Fire + BOOT) */
    for (int i = 0; i < 2; i++) {
        pilot_t *p = &H.p[i];
        if (!p->active) continue;
        if (p->inv_t > 0) p->inv_t = fmaxf(0, p->inv_t - dt);
        if (p->fire_cd > 0) p->fire_cd = fmaxf(0, p->fire_cd - dt);
        if (p->dash_cd > 0) p->dash_cd = fmaxf(0, p->dash_cd - dt);
        if (p->dash_t > 0) p->dash_t = fmaxf(0, p->dash_t - dt);
        if (p->spread_t > 0) p->spread_t = fmaxf(0, p->spread_t - dt);
        if (p->turbo_t > 0) p->turbo_t = fmaxf(0, p->turbo_t - dt);
    }

    pilot_t *p0 = &H.p[0];
    if (p0->alive) {
        p0->thrust = 0;
        if (H.t_down) {
            /* Touch drag aims straight at finger, gently thrusts, and auto-fires! */
            float dx = (H.t_x - LC) - p0->x;
            float dy = (H.t_y - LC) - p0->y;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist > 6.0f) {
                float target_a = atan2f(dy, dx);
                p0->ang += clampf(ang_diff(target_a, p0->ang), -9.5f * dt, 9.5f * dt);
                if (dist > 22.0f) {
                    float acc = clampf((dist - 22.0f) / 48.0f, 0.25f, 1.0f);
                    p0->vx += cosf(p0->ang) * 145.0f * acc * dt;
                    p0->vy += sinf(p0->ang) * 145.0f * acc * dt;
                    p0->thrust = acc;
                }
            }
            hsky_fire_pilot(0, false);
        } else if (H.save.gyro_on && m && m->valid) {
            if (H.gyro_need_zero) {
                H.gx0 = m->gx;
                H.gy0 = m->gy;
                H.gyro_need_zero = false;
            }
            float rx = m->gx - H.gx0;
            float ry = m->gy - H.gy0;
            float r = sqrtf(rx * rx + ry * ry);
            if (r > 0.08f) {
                float target_a = atan2f(ry, rx);
                p0->ang += clampf(ang_diff(target_a, p0->ang), -8.5f * dt, 8.5f * dt);
                float mag = clampf((r - 0.08f) / 0.26f, 0.0f, 1.0f);
                p0->vx += cosf(p0->ang) * 145.0f * mag * dt;
                p0->vy += sinf(p0->ang) * 145.0f * mag * dt;
                p0->thrust = mag;
            }
        }
        if (H.boot_down) hsky_fire_pilot(0, false);

        /* Authentic gentle Asteroids space drag + max speed clamp + circular wrap! */
        float drag = (p0->dash_t > 0) ? 0.4f : 1.05f;
        p0->vx *= (1.0f - dt * drag);
        p0->vy *= (1.0f - dt * drag);
        float max_v = (p0->dash_t > 0) ? 185.0f : 112.0f;
        float sp = sqrtf(p0->vx * p0->vx + p0->vy * p0->vy);
        if (sp > max_v) { p0->vx *= max_v / sp; p0->vy *= max_v / sp; }
        p0->x += p0->vx * dt;
        p0->y += p0->vy * dt;
        wrap_arena(&p0->x, &p0->y, 4.0f);
    }

    /* 2. Partner Pilot (AI Wingman in MODE_BUDDY, or Smooth BLE Partner in MODE_BLE_COOP) */
    if (H.mode == MODE_BUDDY) {
        update_ai_buddy(dt);
    } else if (H.mode == MODE_BLE_COOP && H.p[1].active) {
        H.p[1].x += (H.p[1].rx - H.p[1].x) * fminf(1.0f, dt * 16.0f);
        H.p[1].y += (H.p[1].ry - H.p[1].y) * fminf(1.0f, dt * 16.0f);
        H.p[1].ang += ang_diff(H.p[1].rang, H.p[1].ang) * fminf(1.0f, dt * 16.0f);
    }

    /* 3. Co-Op Partner Revive Check (fly within 24 px of downed teammate for 1.4 s!) */
    if (H.mode != MODE_SOLO && H.p[0].active && H.p[1].active) {
        for (int downed = 0; downed < 2; downed++) {
            int savior = downed ^ 1;
            if (!H.p[downed].alive && H.p[savior].alive) {
                float dx = H.p[savior].x - H.p[downed].x;
                float dy = H.p[savior].y - H.p[downed].y;
                if (dx * dx + dy * dy < 26.0f * 26.0f) {
                    H.p[downed].revive_p += dt;
                    if (H.p[downed].revive_p >= 1.4f) {
                        H.p[downed].alive = true;
                        H.p[downed].lives = 1;
                        H.p[downed].inv_t = 3.0f;
                        H.p[downed].shield = true;
                        H.p[downed].revive_p = 0;
                        hsky_spawn_feathers(H.p[downed].x, H.p[downed].y, 20, 14, 70.0f);
                        plat_sfx(SFX_REVIVE);
                        hsky_set_banner("TEAMMATE REVIVED!", 1.4f);
                        if (downed == 1 && H.mode == MODE_BLE_COOP) mp_send_revive();
                    }
                } else {
                    H.p[downed].revive_p = fmaxf(0, H.p[downed].revive_p - dt * 0.5f);
                }
            }
        }
    }

    /* 4. Update Bullets & Collisions */
    for (int i = 0; i < MAX_BULLETS; i++) {
        bullet_t *b = &H.bul[i];
        if (!b->alive) continue;
        b->x += b->vx * dt;
        b->y += b->vy * dt;
        b->life -= dt;
        if (b->life <= 0) { b->alive = false; continue; }
        wrap_arena(&b->x, &b->y, 2.0f);

        if (b->from_owl) {
            /* Golden Owl egg-bullet vs pilots */
            for (int pi = 0; pi < 2; pi++) {
                if (!H.p[pi].active || !H.p[pi].alive) continue;
                if (pi == 1 && H.mode == MODE_BLE_COOP) continue;
                float dx = b->x - H.p[pi].x, dy = b->y - H.p[pi].y;
                if (dx * dx + dy * dy < 11.0f * 11.0f) {
                    b->alive = false;
                    hit_pilot(pi);
                    break;
                }
            }
            continue;
        }

        /* Player bullet vs Golden Owl UFO */
        if (H.owl.active) {
            float dx = b->x - H.owl.x, dy = b->y - H.owl.y;
            if (dx * dx + dy * dy < 16.0f * 16.0f) {
                b->alive = false;
                H.owl.hp--;
                H.owl.hit_t = 0.14f;
                hsky_spawn_feathers(H.owl.x, H.owl.y, 14, 7, 60.0f);
                if (H.owl.hp <= 0) {
                    H.owl.active = false;
                    H.p[b->owner & 1].score += 500;
                    H.shake_t = 0.26f;
                    hsky_spawn_feathers(H.owl.x, H.owl.y, 14, 22, 95.0f);
                    drop_powerup(H.owl.x, H.owl.y);
                    plat_sfx(SFX_OWL_DOWN);
                    hsky_set_banner("OWL DOWN +500!", 1.4f);
                } else {
                    plat_sfx(SFX_POOF_SM);
                }
                continue;
            }
        }

        /* Player bullet vs Splitting Birds & Acorns */
        for (int ei = 0; ei < MAX_ENEMIES; ei++) {
            if (!H.en[ei].alive) continue;
            float dx = b->x - H.en[ei].x, dy = b->y - H.en[ei].y;
            float rr = H.en[ei].r + 3.0f;
            if (dx * dx + dy * dy <= rr * rr) {
                b->alive = false;
                split_enemy(ei, b->owner, false);
                break;
            }
        }
    }

    /* 5. Update Splitting Birds & Acorns + Pilot Collisions */
    int alive_cnt = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &H.en[i];
        if (!e->alive) continue;
        alive_cnt++;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
        e->ang += e->spin * dt;
        wrap_arena(&e->x, &e->y, e->r);

        for (int pi = 0; pi < 2; pi++) {
            if (!H.p[pi].active || !H.p[pi].alive || H.p[pi].inv_t > 0) continue;
            if (pi == 1 && H.mode == MODE_BLE_COOP) continue; /* Peer owns its own damage */
            float dx = e->x - H.p[pi].x, dy = e->y - H.p[pi].y;
            float rr = e->r + 7.5f;
            if (dx * dx + dy * dy < rr * rr) {
                hit_pilot(pi);
                split_enemy(i, -1, false);
                break;
            }
        }
    }

    /* 6. Golden Mecha-Owl UFO Boss */
    if (H.owl.active) {
        if (H.owl.hit_t > 0) H.owl.hit_t = fmaxf(0, H.owl.hit_t - dt);
        H.owl.x += H.owl.vx * dt;
        H.owl.y += (H.owl.vy + sinf(H.t * 3.5f) * 26.0f) * dt;
        H.owl.fire_t -= dt;
        if (H.owl.fire_t <= 0) {
            H.owl.fire_t = 1.6f;
            float tx = H.p[0].alive ? H.p[0].x : H.p[1].x;
            float ty = H.p[0].alive ? H.p[0].y : H.p[1].y;
            float ang = atan2f(ty - H.owl.y, tx - H.owl.x) + (frand() - 0.5f) * 0.25f;
            spawn_bullet(0, true, H.owl.x, H.owl.y, ang, 92.0f);
        }
        if (H.owl.x * H.owl.x + H.owl.y * H.owl.y > (float)((ARENA_R + 20) * (ARENA_R + 20))) {
            H.owl.active = false;
        }
    } else if (alive_cnt > 0) {
        H.owl_spawn_t -= dt;
        if (H.owl_spawn_t <= 0) spawn_owl_ufo();
    }

    /* 7. Collectible Power-Ups (Spread / Shield / Turbo) */
    for (int i = 0; i < MAX_PUPS; i++) {
        pup_t *u = &H.pup[i];
        if (!u->alive) continue;
        u->life -= dt;
        if (u->life <= 0) { u->alive = false; continue; }
        for (int pi = 0; pi < 2; pi++) {
            if (!H.p[pi].active || !H.p[pi].alive) continue;
            float dx = u->x - H.p[pi].x, dy = u->y - H.p[pi].y;
            if (dx * dx + dy * dy < 16.0f * 16.0f) {
                u->alive = false;
                if (u->kind == PUP_SPREAD) { H.p[pi].spread_t = 10.0f; hsky_set_banner("3X SEED SPREAD!", 1.2f); }
                else if (u->kind == PUP_SHIELD) { H.p[pi].shield = true; hsky_set_banner("HAMSTER SHIELD!", 1.2f); }
                else { H.p[pi].turbo_t = 10.0f; hsky_set_banner("TURBO BLASTER!", 1.2f); }
                hsky_spawn_feathers(u->x, u->y, 14, 10, 60.0f);
                plat_sfx(SFX_POWERUP);
                break;
            }
        }
    }

    /* 8. Wave Clear Progression */
    if (alive_cnt == 0 && !H.owl.active) {
        if (H.wave_clear_t <= 0) {
            H.wave_clear_t = 1.6f;
            plat_sfx(SFX_WAVE);
            hsky_set_banner("FLOCK CLEARED!", 1.3f);
            /* Bonus points & shield refresh on wave clear */
            for (int i = 0; i < 2; i++) {
                if (H.p[i].active && H.p[i].alive) H.p[i].score += 200;
            }
        } else {
            H.wave_clear_t -= dt;
            if (H.wave_clear_t <= 0) hsky_spawn_wave(H.wave + 1);
        }
    }
}

void game_frame_begin(void) { draw_prepare(); }
uint32_t game_palette_gen(void) { return H.pal_gen; }
int game_brightness(void) { return 235; }
int game_frame_ms(void) { return 16; }

void game_sound_state(game_sound_t *out)
{
    if (!out) return;
    uint8_t cnt = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) if (H.en[i].alive) cnt++;
    out->title = (H.st == ST_TITLE);
    out->lobby = (H.st == ST_LOBBY);
    out->playing = (H.st == ST_PLAY);
    out->paused = (H.st == ST_PAUSE);
    out->gameover = (H.st == ST_GAMEOVER);
    out->owl_active = H.owl.active;
    out->enemies_left = cnt;
    out->wave = H.wave;
    out->sound_mode = H.save.sound_mode;
}

void game_status(char *out, size_t n)
{
    static const char *const STN[5] = {"title", "lobby", "play", "pause", "gameover"};
    static const char *const MDN[3] = {"solo", "buddy", "2p_ble"};
    int en = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) if (H.en[i].alive) en++;
    snprintf(out, n,
             "%s mode=%s wave=%u en=%d owl=%d | p1(%s sc=%lu lv=%u sh=%d) p2(%d sc=%lu) | best=%lu gyro=%u ble=%d",
             STN[H.st % 5], MDN[H.mode % 3], (unsigned)H.wave, en, H.owl.active ? 1 : 0,
             H.p[0].hero == HERO_HAMSTER ? "hamster" : "bird",
             (unsigned long)H.p[0].score, (unsigned)H.p[0].lives, H.p[0].shield ? 1 : 0,
             H.p[1].active ? 1 : 0, (unsigned long)H.p[1].score,
             (unsigned long)H.save.best_score, (unsigned)H.save.gyro_on, (int)H.mp_state);
}
