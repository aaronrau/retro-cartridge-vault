// Mini GP race physics, arcade drift mini-turbo, Mario Kart power-ups, smart NPC AI, collisions,
// and checkpoint-gated 3-lap standings. Portable C (board + PC sim).
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const kart_spec_t KARTS[KART_COUNT] = {
    [KART_ZIPSTER] = {
        .name = "ZIPSTER", .tag = "BALANCED ALL-ROUNDER",
        .col = KC_RED, .shape = 0,
        .s_spd = 3, .s_acc = 4, .s_grip = 4, .s_off = 3,
        .top_spd = 148.0f, .accel = 135.0f, .turn_rate = 3.15f, .grip = 6.2f, .drift_bonus = 1.00f, .weight = 1.00f,
    },
    [KART_APEX] = {
        .name = "APEX GT", .tag = "MAX ROAD TOP SPEED",
        .col = KC_CYAN, .shape = 1,
        .s_spd = 5, .s_acc = 3, .s_grip = 4, .s_off = 2,
        .top_spd = 160.0f, .accel = 122.0f, .turn_rate = 3.00f, .grip = 6.6f, .drift_bonus = 0.95f, .weight = 0.92f,
    },
    [KART_DUNE] = {
        .name = "DUNE BUG", .tag = "FLIES OVER OFF-ROAD",
        .col = KC_ORANGE, .shape = 2,
        .s_spd = 3, .s_acc = 4, .s_grip = 3, .s_off = 5,
        .top_spd = 144.0f, .accel = 138.0f, .turn_rate = 3.20f, .grip = 5.6f, .drift_bonus = 1.00f, .weight = 1.05f,
    },
    [KART_DRIFT] = {
        .name = "DRIFT X", .tag = "MEGA DRIFT TURBO",
        .col = KC_PURPLE, .shape = 3,
        .s_spd = 4, .s_acc = 5, .s_grip = 5, .s_off = 3,
        .top_spd = 150.0f, .accel = 146.0f, .turn_rate = 3.45f, .grip = 6.8f, .drift_bonus = 1.35f, .weight = 0.90f,
    },
    [KART_TANKER] = {
        .name = "TANKER", .tag = "HEAVY RAMMING BULLY",
        .col = KC_YELLOW, .shape = 4,
        .s_spd = 4, .s_acc = 2, .s_grip = 3, .s_off = 4,
        .top_spd = 152.0f, .accel = 112.0f, .turn_rate = 2.80f, .grip = 5.4f, .drift_bonus = 0.95f, .weight = 1.45f,
    },
};

const char *const ITEM_NAMES[ITEM_COUNT] = {
    [ITEM_NONE]   = "NONE",
    [ITEM_TURBO]  = "TURBO",
    [ITEM_ROCKET] = "ROCKET",
    [ITEM_OIL]    = "OIL",
    [ITEM_STAR]   = "STAR",
    [ITEM_ZAP]    = "ZAP!",
};

static const char *const NPC_NAMES[5] = {"CHIP", "NOVA", "REX", "LUNA", "BOLT"};
static const uint8_t CUP_POINTS[MAX_KARTS] = {10, 7, 5, 3, 2, 1};

/* ------------------------------------------------------------------ FX & hazards */

void race_fx_add(uint8_t kind, float x, float y, float vx, float vy, float len)
{
    int slot = -1;
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        /* Recycle oldest particle */
        float best = -1.0f;
        for (int i = 0; i < MAX_FX; i++) {
            if (W.fx[i].t > best) { best = W.fx[i].t; slot = i; }
        }
    }
    fx_t *f = &W.fx[slot];
    f->used = true;
    f->kind = kind;
    f->x = x; f->y = y;
    f->vx = vx; f->vy = vy;
    f->t = 0; f->len = len;
}

void race_spawn_rocket(int owner, float x, float y, float ang)
{
    int slot = -1;
    for (int i = 0; i < MAX_PROJ; i++) if (!W.proj[i].used) { slot = i; break; }
    if (slot < 0) slot = 0;
    proj_t *p = &W.proj[slot];
    p->used = true;
    p->owner = (uint8_t)owner;
    p->a = ang;
    p->x = x + cosf(ang) * 14.0f;
    p->y = y + sinf(ang) * 14.0f;
    p->vx = cosf(ang) * 265.0f;
    p->vy = sinf(ang) * 265.0f;
    p->life = 4.5f;
    race_fx_add(3, p->x, p->y, -p->vx * 0.1f, -p->vy * 0.1f, 0.35f);
}

void race_spawn_oil(int owner, float x, float y)
{
    int slot = -1;
    for (int i = 0; i < MAX_HAZ; i++) if (!W.haz[i].used) { slot = i; break; }
    if (slot < 0) {
        float low = 1e9f;
        for (int i = 0; i < MAX_HAZ; i++) if (W.haz[i].life < low) { low = W.haz[i].life; slot = i; }
    }
    haz_t *h = &W.haz[slot];
    h->used = true;
    h->owner = (uint8_t)owner;
    h->x = x; h->y = y;
    h->life = 18.0f;
    h->arm_t = 0.55f;
}

static void spin_kart(kart_t *k, float dur)
{
    if (k->star_t > 0 || k->finished) return;
    float scale = 1.0f / clampf(KARTS[k->spec].weight, 0.85f, 1.45f);
    k->spin_t = fmaxf(k->spin_t, dur * scale);
    k->boost_t = 0;
    k->drift_t = 0;
    k->drift_dir = 0;
    k->vx *= 0.38f;
    k->vy *= 0.38f;
    for (int i = 0; i < 6; i++) {
        float a = i * (2 * PI_F / 6);
        race_fx_add(4, k->x, k->y, cosf(a) * 55, sinf(a) * 55, 0.35f);
    }
    if (k->is_human) {
        W.shake = fmaxf(W.shake, 5.0f);
        game_sfx(SFX_HIT);
    }
}

void race_apply_zap(int owner)
{
    W.zap_flash = 0.45f;
    W.shake = fmaxf(W.shake, 5.5f);
    game_sfx(SFX_ZAP);
    int owner_rank = (owner >= 0 && owner < W.nkarts) ? W.karts[owner].rank : W.nkarts;
    for (int i = 0; i < W.nkarts; i++) {
        if (i == owner || !W.karts[i].used || W.karts[i].finished) continue;
        if (W.karts[i].star_t > 0) continue;
        /* Zap hits everyone ahead (or all rivals if rank tie) */
        if (W.karts[i].rank <= owner_rank) {
            W.karts[i].zap_t = 3.2f;
            spin_kart(&W.karts[i], 0.75f);
            race_fx_add(5, W.karts[i].x, W.karts[i].y, 0, -25, 0.55f);
        }
    }
    if (owner != 0) game_banner("ZAPPED!", "LIGHTNING STRIKE!", 2.0f);
}

void race_apply_peer_bump(float dvx, float dvy, bool spin)
{
    if (W.mode != MODE_RACE || W.rphase != RPH_RACING) return;
    kart_t *p = &W.karts[0];
    if (p->star_t > 0) return;
    p->vx += dvx;
    p->vy += dvy;
    W.shake = fmaxf(W.shake, 4.0f);
    if (spin) {
        spin_kart(p, 0.95f);
        game_banner("P2 RAMMED YOU!", "STAR POWER!", 1.8f);
    } else {
        game_sfx(SFX_BUMP);
    }
}

/* Position-weighted Mario Kart item roll */
static uint8_t roll_item(int rank, int total)
{
    int r = wrandi(100);
    if (rank <= 1) {
        /* 1st place: mostly defensive oil/turbo, occasional rocket */
        if (r < 42) return ITEM_OIL;
        if (r < 80) return ITEM_TURBO;
        return ITEM_ROCKET;
    }
    if (rank <= (total + 1) / 2) {
        /* Mid-pack: rockets, turbos, oil, rare star */
        if (r < 32) return ITEM_ROCKET;
        if (r < 64) return ITEM_TURBO;
        if (r < 84) return ITEM_OIL;
        return ITEM_STAR;
    }
    /* Trailing pack: strong comebacks (Turbo, Rocket, Star, Zap!) */
    if (r < 28) return ITEM_TURBO;
    if (r < 54) return ITEM_ROCKET;
    if (r < 80) return ITEM_STAR;
    return ITEM_ZAP;
}

void race_use_item(int ki)
{
    if (ki < 0 || ki >= W.nkarts) return;
    kart_t *k = &W.karts[ki];
    if (!k->used || k->finished || W.rphase != RPH_RACING) return;
    if (k->roulette_t > 0) return;
    if (k->item == ITEM_NONE) {
        if (k->is_human) {
            k->horn_t = 0.4f;
            k->hop_t = 0.16f;
            game_sfx(SFX_HORN);
        }
        return;
    }
    uint8_t it = k->item;
    k->item = ITEM_NONE;
    switch (it) {
    case ITEM_TURBO:
        k->boost_t = fmaxf(k->boost_t, 1.35f);
        k->zap_t = 0;
        if (k->is_human) { game_sfx(SFX_BOOST); game_big("TURBO!", P_GOLD, 0.7f); }
        break;
    case ITEM_ROCKET:
        race_spawn_rocket(ki, k->x, k->y, k->a);
        if (k->is_human) {
            game_sfx(SFX_ROCKET);
            if (W.mp.linked) mp_send_rocket(k->x, k->y, k->a);
        }
        break;
    case ITEM_OIL: {
        float ox = k->x - cosf(k->a) * 16.0f;
        float oy = k->y - sinf(k->a) * 16.0f;
        race_spawn_oil(ki, ox, oy);
        if (k->is_human) {
            game_sfx(SFX_OIL);
            if (W.mp.linked) mp_send_oil(ox, oy);
        }
        break;
    }
    case ITEM_STAR:
        k->star_t = 4.6f;
        k->spin_t = 0;
        k->zap_t = 0;
        if (k->is_human) { game_sfx(SFX_STAR); game_big("STAR!", P_CYAN, 0.9f); }
        break;
    case ITEM_ZAP:
        race_apply_zap(ki);
        if (k->is_human && W.mp.linked) mp_send_zap();
        break;
    }
}

/* ------------------------------------------------------------------ race setup */

void race_update_ranks(void)
{
    int order[MAX_KARTS];
    for (int i = 0; i < W.nkarts; i++) order[i] = i;
    /* Simple insertion sort by finished time first, then total race progress */
    for (int i = 1; i < W.nkarts; i++) {
        int key = order[i];
        int j = i - 1;
        while (j >= 0) {
            const kart_t *a = &W.karts[order[j]];
            const kart_t *b = &W.karts[key];
            bool b_better = false;
            if (a->finished && b->finished) b_better = b->finish_t < a->finish_t;
            else if (b->finished != a->finished) b_better = b->finished;
            else b_better = b->progress > a->progress;
            if (!b_better) break;
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }
    for (int r = 0; r < W.nkarts; r++) {
        W.karts[order[r]].rank = (uint8_t)(r + 1);
    }
}

void race_setup(int course, bool is_mp, uint32_t seed)
{
    W.rng = seed ? seed : 0x13579BDFu;
    track_build(course);

    memset(W.karts, 0, sizeof(W.karts));
    memset(W.proj, 0, sizeof(W.proj));
    memset(W.haz, 0, sizeof(W.haz));
    memset(W.fx, 0, sizeof(W.fx));

    W.rphase = RPH_COUNTDOWN;
    W.race_t = 0;
    W.cd_t = 3.2f;
    W.last_cd = 4;
    W.fin_wait = 0;
    W.rocket_armed = false;
    W.shake = 0;
    W.zap_flash = 0;

    bool npcs = is_mp ? W.mp.npcs_on : W.npcs_on;
    if (is_mp) {
        W.nkarts = npcs ? MAX_KARTS : 2;
    } else {
        W.nkarts = npcs ? MAX_KARTS : 1;
    }

    /* Starting grid slots behind start/finish wp 3 (rows at wp 2, 1, 0; left/right staggered) */
    for (int i = 0; i < W.nkarts; i++) {
        kart_t *k = &W.karts[i];
        k->used = true;
        k->is_human = (i == 0);
        k->is_peer = (is_mp && i == 1);

        int grid_slot = i;
        if (is_mp && !W.mp.is_host) {
            /* Swap slots 0 and 1 on Guest so Host is grid 0 (left) and Guest is grid 1 (right)! */
            if (i == 0) grid_slot = 1;
            else if (i == 1) grid_slot = 0;
        }
        int row = grid_slot / 2;
        int side = (grid_slot & 1) ? 1 : -1;
        int wp_i = (2 - row + TRACK_WP) % TRACK_WP;
        const wp_t *w = &T.wp[wp_i];
        float stagger = (side > 0) ? -10.0f : 0.0f;
        k->x = w->x + cosf(w->dir) * stagger + w->nx * (side * 18.0f);
        k->y = w->y + sinf(w->dir) * stagger + w->ny * (side * 18.0f);
        k->a = w->dir;
        k->wp = wp_i;
        k->lap = 1;
        k->cp_mask = 0;
        k->progress = -2.5f - grid_slot * 0.25f;
        k->rank = (uint8_t)(grid_slot + 1);

        if (k->is_human) {
            k->spec = W.my_kart % KART_COUNT;
            k->col = KARTS[k->spec].col;
            k->name = is_mp ? (W.mp.is_host ? "P1" : "P2") : "YOU";
        } else if (k->is_peer) {
            k->spec = W.mp.peer_kart % KART_COUNT;
            k->col = KARTS[k->spec].col;
            if (k->col == W.karts[0].col) k->col = (uint8_t)((k->col + 1) % KC_COUNT);
            k->name = W.mp.is_host ? "P2" : "P1";
            W.mp.peer_finished = false;
            W.mp.peer_fin_t = 0;
            W.mp.tx = k->x; W.mp.ty = k->y;
            W.mp.tvx = 0; W.mp.tvy = 0;
            W.mp.ta = k->a;
        } else {
            int ni = (i - (is_mp ? 2 : 1));
            if (ni < 0) ni = 0;
            /* Give each NPC a different kart spec & spread out skill + lane offset */
            k->spec = (uint8_t)((W.my_kart + 1 + ni) % KART_COUNT);
            k->col = (uint8_t)((W.karts[0].col + 1 + ni) % KC_COUNT);
            k->name = NPC_NAMES[ni % 5];
            k->ai_lane = ((ni & 1) ? 1.0f : -1.0f) * (8.0f + (ni % 3) * 6.0f);
            k->ai_skill = 0.90f + 0.032f * ni;
            k->ai_item_t = 1.0f + wrandf() * 1.5f;
            k->ai_lane_t = 2.0f + wrandf() * 3.0f;
        }
    }

    W.cx = W.karts[0].x;
    W.cy = W.karts[0].y;
    race_update_ranks();
}

/* ------------------------------------------------------------------ steering & AI */

static void compute_ai_input(kart_t *k, float dt, float *out_steer, bool *out_drift, bool *out_use_item)
{
    *out_use_item = false;
    k->ai_lane_t -= dt;
    if (k->ai_lane_t <= 0) {
        k->ai_lane_t = 2.5f + wrandf() * 3.0f;
        k->ai_lane = (wrandf() * 2.0f - 1.0f) * 20.0f;
    }

    /* Aim 3 waypoints ahead with lateral lane offset, dodging nearby oil slicks */
    int target_wp = (k->wp + 3) % TRACK_WP;
    const wp_t *tw = &T.wp[target_wp];
    float lat = k->ai_lane;
    for (int i = 0; i < MAX_HAZ; i++) {
        if (!W.haz[i].used) continue;
        if (dist2(k->x, k->y, W.haz[i].x, W.haz[i].y) < 58.0f * 58.0f) {
            float hl = track_lateral_err(W.haz[i].x, W.haz[i].y, target_wp);
            lat = hl > 0 ? -20.0f : 20.0f;
            break;
        }
    }
    float gx = tw->x + tw->nx * lat;
    float gy = tw->y + tw->ny * lat;
    float want = atan2f(gy - k->y, gx - k->x);
    float diff = angdiff(want, k->a);
    *out_steer = clampf(diff * 2.4f, -1.0f, 1.0f);

    /* Drift on sharp corners when fast */
    float spd = sqrtf(k->vx * k->vx + k->vy * k->vy);
    *out_drift = (fabsf(diff) > 0.52f && spd > 95.0f && k->spin_t <= 0);

    /* Smart item usage */
    if (k->item != ITEM_NONE && k->roulette_t <= 0) {
        k->ai_item_t -= dt;
        if (k->ai_item_t <= 0) {
            k->ai_item_t = 1.4f + wrandf() * 1.6f;
            *out_use_item = true;
        }
    }
}

static void compute_human_input(kart_t *k, float dt, float *out_steer, bool *out_drift)
{
    (void)dt;
    if (W.auto_drive) {
        bool dummy = false;
        compute_ai_input(k, dt, out_steer, out_drift, &dummy);
        if (dummy && k->item != ITEM_NONE) race_use_item(0);
        return;
    }

    float st = 0;
    bool hold_drift = W.boot;
    if (W.steer == STEER_GYRO && W.tilt_valid) {
        /* Gyro steering wheel: twist the watch left/right like a Mario Kart wheel!
         * Holding your thumb on screen (or BOOT) while turning initiates a Drift Slide. */
        st = wheel_steer();
        if (W.touch && (W.t - W.touch_t0 > 0.18f)) hold_drift = true;
    } else if (W.steer == STEER_TILT && W.tilt_valid) {
        /* Flat tilt-to-steer toward where gravity tilts */
        float vx = W.mot.gx - W.gx0, vy = W.mot.gy - W.gy0;
        if (vx * vx + vy * vy > 0.06f * 0.06f) {
            float want = atan2f(vy, vx);
            st = clampf(angdiff(want, k->a) * 1.95f, -1.0f, 1.0f);
        }
        if (W.touch && (W.t - W.touch_t0 > 0.18f)) hold_drift = true;
    } else if (W.touch) {
        /* Touch-to-steer: point anywhere around the round watch face */
        float dx = W.tx - LC, dy = W.ty - LC;
        if (dx * dx + dy * dy > 10.0f * 10.0f) {
            float want = atan2f(dy, dx);
            st = clampf(angdiff(want, k->a) * 1.95f, -1.0f, 1.0f);
        }
    }
    *out_steer = st;

    /* Drift when holding BOOT/screen while turning, or carving a sustained hard corner at speed */
    float spd = sqrtf(k->vx * k->vx + k->vy * k->vy);
    *out_drift = ((hold_drift && fabsf(st) > 0.25f) || (fabsf(st) > 0.88f && spd > 105.0f)) && spd > 70.0f;
}

/* ------------------------------------------------------------------ single kart physics */

static void finish_kart(int ki)
{
    kart_t *k = &W.karts[ki];
    if (k->finished) return;
    k->finished = true;
    k->finish_t = W.race_t;
    race_update_ranks();
    if (k->is_human) {
        game_sfx(k->rank <= 3 ? SFX_WIN : SFX_LOSE);
        char b[20];
        static const char *const ORD[6] = {"1ST!", "2ND!", "3RD!", "4TH", "5TH", "6TH"};
        snprintf(b, sizeof(b), "%s PLACE", ORD[clampi(k->rank - 1, 0, 5)]);
        game_big("FINISH!", k->rank == 1 ? P_GOLD : k->rank <= 3 ? P_CYAN : P_WHITE, 2.2f);
        game_banner(b, COURSES[T.course].name, 2.8f);
        if (k->rank == 1) game_say("First place! Winner!");
        else if (k->rank == 2) game_say("Second place!");
        else if (k->rank == 3) game_say("Third place! Podium!");
        else game_say("Finish!");
        if (W.mp.linked) mp_send_finish(k->finish_t);

        /* Record best time & wins on human finish */
        uint16_t ds = (uint16_t)clampi((int)(k->finish_t * 10.0f + 0.5f), 1, 60000);
        if (W.save.best_ds[T.course] == 0 || ds < W.save.best_ds[T.course]) {
            W.save.best_ds[T.course] = ds;
        }
        if (W.mp.linked) {
            if (!W.mp.peer_finished || k->finish_t <= W.mp.peer_fin_t) { W.mp.my_wins++; W.save.mp_wins++; }
            else { W.mp.peer_wins++; W.save.mp_losses++; }
        } else if (k->rank == 1) {
            W.save.sp_wins++;
        }
        W.rphase = RPH_FINISH;
        W.fin_wait = 2.4f;
    }
}

static void step_kart(int ki, float dt)
{
    kart_t *k = &W.karts[ki];
    if (!k->used) return;
    const kart_spec_t *sp = &KARTS[k->spec % KART_COUNT];

    if (k->boost_t > 0) k->boost_t = fmaxf(0, k->boost_t - dt);
    if (k->star_t > 0) k->star_t = fmaxf(0, k->star_t - dt);
    if (k->zap_t > 0) k->zap_t = fmaxf(0, k->zap_t - dt);
    if (k->hop_t > 0) k->hop_t = fmaxf(0, k->hop_t - dt);
    if (k->horn_t > 0) k->horn_t = fmaxf(0, k->horn_t - dt);
    if (k->spin_t > 0) {
        k->spin_t = fmaxf(0, k->spin_t - dt);
        k->spin_ang += dt * 16.0f;
        if (k->spin_t <= 0) k->spin_ang = 0;
    }
    if (k->roulette_t > 0) {
        k->roulette_t -= dt;
        if (k->roulette_t <= 0) {
            k->roulette_t = 0;
            k->item = roll_item(k->rank, W.nkarts);
            if (k->is_human) {
                game_sfx(SFX_ITEM);
                game_banner(ITEM_NAMES[k->item], "TAP BOOT TO USE", 1.5f);
            }
        }
    }

    /* Peer kart (BLE P2) is driven by forward-predicted dead-reckoning in mp.c */
    if (k->is_peer) return;

    float steer = 0;
    bool want_drift = false;
    bool ai_fire = false;
    if (k->finished) {
        /* Victory autopilot cruise after crossing checkered flag */
        compute_ai_input(k, dt, &steer, &want_drift, &ai_fire);
        want_drift = false;
    } else if (k->is_human) {
        compute_human_input(k, dt, &steer, &want_drift);
    } else {
        compute_ai_input(k, dt, &steer, &want_drift, &ai_fire);
        if (ai_fire) race_use_item(ki);
    }

    k->steer += (steer - k->steer) * clampf(dt * 15.0f, 0, 1);

    /* Surface & speed limits */
    uint8_t tt = track_tile_at(k->x, k->y);
    float smul = 1.0f, gmul = 1.0f;
    track_surface_phys(tt, sp->s_off, &smul, &gmul);
    if (tt == TT_BOOST && k->spin_t <= 0) {
        if (k->boost_t < 0.55f && k->is_human) game_sfx(SFX_BOOST);
        k->boost_t = fmaxf(k->boost_t, 0.70f);
    }
    if (k->boost_t > 0 || k->star_t > 0) smul = 1.0f; /* Boost & Star ignore off-road drag! */

    /* Arcade Drift State Machine: hold drift to charge Blue -> Gold Mini-Turbo! */
    if (want_drift && k->spin_t <= 0 && !k->finished) {
        if (k->drift_dir == 0) {
            k->drift_dir = (steer >= 0) ? 1 : -1;
            k->hop_t = 0.14f;
        }
        k->drift_t += dt;
        /* Emit drift sparks once charged */
        if (k->drift_t > 0.45f && ((int)(W.t * 25.0f) & 1) == 0) {
            uint8_t sk = k->drift_t >= 1.25f ? 2 : 1;
            float bx = k->x - cosf(k->a) * 8.0f;
            float by = k->y - sinf(k->a) * 8.0f;
            race_fx_add(sk, bx, by, -k->vx * 0.25f + (wrandf() - 0.5f) * 30, -k->vy * 0.25f + (wrandf() - 0.5f) * 30, 0.26f);
        }
    } else {
        if (k->drift_t >= 1.25f) {
            k->boost_t = fmaxf(k->boost_t, 1.05f * sp->drift_bonus);
            if (k->is_human) { game_sfx(SFX_BOOST); game_big("SUPER TURBO!", P_GOLD, 0.7f); }
        } else if (k->drift_t >= 0.55f) {
            k->boost_t = fmaxf(k->boost_t, 0.62f * sp->drift_bonus);
            if (k->is_human) { game_sfx(SFX_DRIFT); game_big("MINI TURBO!", P_CYAN, 0.55f); }
        }
        k->drift_t = 0;
        k->drift_dir = 0;
    }

    /* Steering angle */
    float spd = sqrtf(k->vx * k->vx + k->vy * k->vy);
    float turn_scale = clampf(0.45f + spd / 120.0f, 0.45f, 1.15f);
    if (k->spin_t <= 0) {
        float turn = steer;
        if (k->drift_dir != 0) {
            /* While drifting, allow tightening or widening the slide smoothly */
            turn = k->drift_dir * 0.55f + steer * 0.65f;
        }
        k->a = angdiff(k->a + turn * sp->turn_rate * turn_scale * dt, 0);
    }

    /* Forward target speed with Mario Kart buffs & gentle AI fairness */
    float max_v = sp->top_spd * smul;
    if (k->boost_t > 0) max_v *= 1.44f;
    if (k->star_t > 0) max_v *= 1.28f;
    if (k->zap_t > 0) max_v *= 0.68f;
    if (k->finished) max_v *= 0.72f;
    if (!k->is_human && !k->is_peer) {
        /* Subtle Mario Kart pacing so races stay exciting without rubber-band cheating */
        float diff = W.karts[0].progress - k->progress;
        float pace = clampf(1.0f + diff * 0.012f, 0.88f, 1.10f);
        max_v *= k->ai_skill * pace;
    }

    float ca = cosf(k->a), sa = sinf(k->a);
    float fwd = k->vx * ca + k->vy * sa;
    float side = -k->vx * sa + k->vy * ca;

    /* Auto-accelerate forward unless spinning out */
    if (k->spin_t <= 0) {
        float acc = sp->accel * (k->boost_t > 0 ? 1.9f : 1.0f);
        if (fwd < max_v) fwd = fminf(max_v, fwd + acc * dt);
        else fwd -= (fwd - max_v) * clampf(dt * 3.8f, 0, 1);
    } else {
        fwd *= expf(-3.5f * dt);
    }

    /* Arcade lateral friction (lower when drifting or on blue ice!) */
    float lat_grip = sp->grip * gmul * (k->drift_dir != 0 ? 0.36f : 1.0f);
    side *= expf(-lat_grip * dt);

    k->vx = ca * fwd - sa * side;
    k->vy = sa * fwd + ca * side;

    /* Move with smooth forgiving wall slide */
    float nx = k->x + k->vx * dt;
    float ny = k->y + k->vy * dt;
    bool hit_wall = false;
    if (!track_is_solid(track_tile_at(nx, k->y))) {
        k->x = nx;
    } else {
        k->vx = -k->vx * 0.35f;
        hit_wall = true;
    }
    if (!track_is_solid(track_tile_at(k->x, ny))) {
        k->y = ny;
    } else {
        k->vy = -k->vy * 0.35f;
        hit_wall = true;
    }
    if (hit_wall) {
        /* Nudge gently back toward nearest waypoint centerline so karts NEVER wedge */
        const wp_t *w = &T.wp[k->wp];
        float dx = w->x - k->x, dy = w->y - k->y;
        float len = sqrtf(dx * dx + dy * dy) + 1e-4f;
        k->x += (dx / len) * 2.5f;
        k->y += (dy / len) * 2.5f;
        if (k->is_human && spd > 65.0f) {
            W.shake = fmaxf(W.shake, 2.5f);
            game_sfx(SFX_BUMP);
        }
    }

    /* Exhaust flames while boosting */
    if ((k->boost_t > 0 || k->star_t > 0) && ((int)(W.t * 30.0f) & 1) == 0) {
        race_fx_add(3, k->x - ca * 9.0f, k->y - sa * 9.0f, -ca * 40, -sa * 40, 0.22f);
    }

    /* Progress, checkpoints, lap counting, and wrong-way check */
    float rel = track_progress(k->x, k->y, &k->wp);
    if (rel >= 8.0f && rel < 22.0f) k->cp_mask |= 1u;
    else if (rel >= 24.0f && rel < 38.0f && (k->cp_mask & 1u)) k->cp_mask |= 2u;
    else if (rel >= 40.0f && rel < 56.0f && (k->cp_mask & 2u)) k->cp_mask |= 4u;

    if (k->cp_mask == 7u && rel < 10.0f) {
        k->cp_mask = 0;
        k->lap++;
        if (k->lap > RACE_LAPS) {
            k->lap = RACE_LAPS;
            k->progress = RACE_LAPS * TRACK_WP + rel;
            finish_kart(ki);
            return;
        } else if (k->is_human) {
            game_sfx(SFX_LAP);
            if (k->lap == RACE_LAPS) {
                game_big("FINAL LAP!", P_GOLD, 1.5f);
                game_say("Final lap!");
            } else {
                char lb[16];
                snprintf(lb, sizeof(lb), "LAP %d/%d", k->lap, RACE_LAPS);
                game_big(lb, P_WHITE, 1.1f);
            }
        }
    }

    float rel_signed = (k->cp_mask == 0 && rel > 48.0f) ? (rel - TRACK_WP) : rel;
    k->progress = (k->lap - 1) * (float)TRACK_WP + rel_signed;

    /* Wrong-way warning for local human */
    if (k->is_human && !k->finished && spd > 35.0f) {
        float wdir = T.wp[k->wp].dir;
        k->wrong_way = fabsf(angdiff(k->a, wdir)) > 2.05f;
    } else {
        k->wrong_way = false;
    }
}

/* ------------------------------------------------------------------ race step */

void race_step(float dt)
{
    if (W.shake > 0) W.shake = fmaxf(0, W.shake - dt * 16.0f);
    if (W.zap_flash > 0) W.zap_flash = fmaxf(0, W.zap_flash - dt);

    /* Item box respawn timers */
    for (int i = 0; i < T.nibox; i++) {
        if (T.ibox[i].cool > 0) T.ibox[i].cool = fmaxf(0, T.ibox[i].cool - dt);
    }

    /* Update FX particles */
    for (int i = 0; i < MAX_FX; i++) {
        fx_t *f = &W.fx[i];
        if (!f->used) continue;
        f->t += dt;
        if (f->t >= f->len) { f->used = false; continue; }
        f->x += f->vx * dt;
        f->y += f->vy * dt;
    }

    /* Countdown phase: 3 -> 2 -> 1 -> GO! (Rocket Start if holding BOOT/touch on 1->GO) */
    if (W.rphase == RPH_COUNTDOWN) {
        W.cd_t -= dt;
        int sec = (int)ceilf(W.cd_t);
        if (sec > 0 && sec < W.last_cd && sec <= 3) {
            W.last_cd = sec;
            char b[4];
            snprintf(b, sizeof(b), "%d", sec);
            game_big(b, sec == 1 ? P_GOLD : P_WHITE, 0.85f);
            game_sfx(SFX_BEEP);
        }
        if (W.cd_t < 0.75f && (W.boot || W.touch)) W.rocket_armed = true;
        if (W.cd_t <= 0) {
            W.rphase = RPH_RACING;
            W.race_t = 0;
            game_big("GO!", P_GREEN, 1.0f);
            game_sfx(SFX_GO);
            game_say("Go!");
            if (W.rocket_armed) {
                W.karts[0].boost_t = 0.85f;
                game_sfx(SFX_BOOST);
                game_banner("ROCKET START!", "TURBO LAUNCH!", 1.5f);
            }
        }
        /* Camera locked smoothly on player */
        W.cx += (W.karts[0].x - W.cx) * clampf(dt * 10.0f, 0, 1);
        W.cy += (W.karts[0].y - W.cy) * clampf(dt * 10.0f, 0, 1);
        return;
    }

    W.race_t += dt;

    /* Step all karts */
    for (int i = 0; i < W.nkarts; i++) step_kart(i, dt);

    /* Item Box pickups */
    for (int i = 0; i < W.nkarts; i++) {
        kart_t *k = &W.karts[i];
        if (!k->used || k->is_peer || k->finished) continue;
        for (int b = 0; b < T.nibox; b++) {
            if (T.ibox[b].cool > 0) continue;
            if (dist2(k->x, k->y, T.ibox[b].x, T.ibox[b].y) < 16.0f * 16.0f) {
                T.ibox[b].cool = 4.5f;
                if (k->item == ITEM_NONE && k->roulette_t <= 0) {
                    k->roulette_t = k->is_human ? 0.65f : 0.35f;
                    if (k->is_human) game_sfx(SFX_TAP);
                }
                for (int p = 0; p < 5; p++) {
                    float a = p * (2 * PI_F / 5);
                    race_fx_add(2, T.ibox[b].x, T.ibox[b].y, cosf(a) * 45, sinf(a) * 45, 0.3f);
                }
            }
        }
    }

    /* Update Homing Rockets */
    for (int i = 0; i < MAX_PROJ; i++) {
        proj_t *p = &W.proj[i];
        if (!p->used) continue;
        p->life -= dt;
        if (p->life <= 0) { p->used = false; continue; }

        /* Gently home toward nearest rival within forward cone (160 px range) */
        int best = -1;
        float best_d2 = 160.0f * 160.0f;
        for (int k = 0; k < W.nkarts; k++) {
            if (k == p->owner || !W.karts[k].used || W.karts[k].finished) continue;
            float d2 = dist2(p->x, p->y, W.karts[k].x, W.karts[k].y);
            if (d2 >= best_d2) continue;
            float ta = atan2f(W.karts[k].y - p->y, W.karts[k].x - p->x);
            if (fabsf(angdiff(ta, p->a)) < 1.15f) { best_d2 = d2; best = k; }
        }
        if (best >= 0) {
            float ta = atan2f(W.karts[best].y - p->y, W.karts[best].x - p->x);
            float da = angdiff(ta, p->a);
            p->a = angdiff(p->a + clampf(da, -4.5f * dt, 4.5f * dt), 0);
        } else {
            /* Follow track curvature along road */
            int wp = track_nearest_wp(p->x, p->y, -1);
            float da = angdiff(T.wp[wp].dir, p->a);
            p->a = angdiff(p->a + clampf(da, -2.0f * dt, 2.0f * dt), 0);
        }
        p->vx = cosf(p->a) * 265.0f;
        p->vy = sinf(p->a) * 265.0f;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        if (((int)(W.t * 30.0f) & 1) == 0) race_fx_add(3, p->x, p->y, -p->vx * 0.1f, -p->vy * 0.1f, 0.18f);

        if (track_is_solid(track_tile_at(p->x, p->y))) {
            race_fx_add(4, p->x, p->y, 0, 0, 0.3f);
            p->used = false;
            continue;
        }
        for (int k = 0; k < W.nkarts; k++) {
            if (k == p->owner || !W.karts[k].used) continue;
            if (dist2(p->x, p->y, W.karts[k].x, W.karts[k].y) < 14.0f * 14.0f) {
                if (!W.karts[k].is_peer) spin_kart(&W.karts[k], 1.15f);
                else if (p->owner == 0 && W.mp.linked) mp_send_bump(cosf(p->a) * 45, sinf(p->a) * 45, true);
                if (p->owner == 0) game_sfx(SFX_HIT);
                p->used = false;
                break;
            }
        }
    }

    /* Update Dropped Oil Slicks */
    for (int i = 0; i < MAX_HAZ; i++) {
        haz_t *h = &W.haz[i];
        if (!h->used) continue;
        h->life -= dt;
        if (h->arm_t > 0) h->arm_t -= dt;
        if (h->life <= 0) { h->used = false; continue; }
        for (int k = 0; k < W.nkarts; k++) {
            if (!W.karts[k].used || W.karts[k].is_peer || W.karts[k].finished) continue;
            if (k == h->owner && h->arm_t > 0) continue;
            if (dist2(h->x, h->y, W.karts[k].x, W.karts[k].y) < 12.0f * 12.0f) {
                spin_kart(&W.karts[k], 1.05f);
                h->used = false;
                break;
            }
        }
    }

    /* Kart-to-kart elastic bumps (weight-scaled shove + Star knockback + BLE bump sync) */
    for (int i = 0; i < W.nkarts; i++) {
        for (int j = i + 1; j < W.nkarts; j++) {
            kart_t *a = &W.karts[i], *b = &W.karts[j];
            if (!a->used || !b->used) continue;
            float dx = b->x - a->x, dy = b->y - a->y;
            float d2 = dx * dx + dy * dy;
            const float min_d = 14.0f;
            if (d2 >= min_d * min_d || d2 < 1e-4f) continue;
            float d = sqrtf(d2);
            float nx = dx / d, ny = dy / d;
            float ov = (min_d - d) * 0.55f;
            float wa = KARTS[a->spec].weight, wb = KARTS[b->spec].weight;
            float sum = wa + wb;
            if (!a->is_peer) { a->x -= nx * ov * (wb / sum); a->y -= ny * ov * (wb / sum); }
            if (!b->is_peer) { b->x += nx * ov * (wa / sum); b->y += ny * ov * (wa / sum); }

            float rvx = b->vx - a->vx, rvy = b->vy - a->vy;
            float vn = rvx * nx + rvy * ny;
            if (vn < 0) {
                float imp = -vn * 0.85f + 24.0f;
                if (!a->is_peer) { a->vx -= nx * imp * (wb / sum); a->vy -= ny * imp * (wb / sum); }
                if (!b->is_peer) { b->vx += nx * imp * (wa / sum); b->vy += ny * imp * (wa / sum); }
                if (a->star_t > 0 && b->star_t <= 0) {
                    if (!b->is_peer) spin_kart(b, 1.0f);
                    else if (a->is_human && W.mp.linked) mp_send_bump(nx * 90, ny * 90, true);
                } else if (b->star_t > 0 && a->star_t <= 0) {
                    if (!a->is_peer) spin_kart(a, 1.0f);
                } else if (a->is_human && b->is_peer && W.mp.linked) {
                    mp_send_bump(nx * imp * (wa / sum), ny * imp * (wa / sum), false);
                }
                if (a->is_human || b->is_human) {
                    W.shake = fmaxf(W.shake, 2.2f);
                    game_sfx(SFX_BUMP);
                }
            }
        }
    }

    /* Update live 1st..6th rankings */
    race_update_ranks();

    /* Smooth look-ahead camera focused on player */
    const kart_t *p = &W.karts[0];
    float lead_x = p->x + p->vx * 0.14f;
    float lead_y = p->y + p->vy * 0.14f;
    float cam_k = 1.0f - expf(-9.5f * dt);
    W.cx += (lead_x - W.cx) * cam_k;
    W.cy += (lead_y - W.cy) * cam_k;

    /* Finish hold -> Results podium screen */
    if (W.rphase == RPH_FINISH) {
        W.fin_wait -= dt;
        if (W.fin_wait <= 0) {
            /* Award Grand Prix Cup points */
            if (W.cup_mode) {
                for (int i = 0; i < W.nkarts; i++) {
                    int r = clampi(W.karts[i].rank - 1, 0, MAX_KARTS - 1);
                    W.cup_pts[i] += CUP_POINTS[r];
                }
                if (W.cup_race + 1 >= COURSE_COUNT) {
                    /* Compute overall cup rank for trophy save */
                    int better = 0;
                    for (int i = 1; i < W.nkarts; i++)
                        if (W.cup_pts[i] > W.cup_pts[0]) better++;
                    uint8_t tr = better == 0 ? 3 : better == 1 ? 2 : better == 2 ? 1 : 0;
                    int idx = W.mp.linked ? 1 : 0;
                    if (tr > W.save.cup_trophy[idx]) W.save.cup_trophy[idx] = tr;
                }
            }
            game_save_now();
            W.banner_t = 0;
            W.big_t = 0;
            W.mode = MODE_RESULTS;
            W.mode_t = 0;
        }
    }
}
