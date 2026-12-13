// GigaWatt 60 Hz gameplay physics: Donkey Kong girders/ladders/barrels, Booster Cannons,
// G-P-U-S letters, Overclock/Cryo/Reactor power-ups, Grid Titan boss, and 2P Co-Op/Race/VS.
#include "game_int.h"

#include <stdio.h>

#define GRAV          420.0f
#define MAX_FALL      255.0f
#define JUMP_V       -168.0f
#define COIL_V       -238.0f
#define CANNON_VX     148.0f
#define CANNON_VY    -212.0f
#define RUN_ACC       380.0f
#define RUN_DEC       440.0f
#define MAX_VX         94.0f
#define CLIMB_V        58.0f
#define PW              4.0f

static float player_h(const player_t *p)
{
    return p->power >= POW_OVER ? 15.0f : 11.0f;
}

static void add_score(player_t *p, uint32_t pts)
{
    p->score += pts;
    if (p == &W.p[0] && p->score > W.save.hi_score) W.save.hi_score = p->score;
}

static void add_watt(player_t *p, int n)
{
    p->watts = (uint16_t)(p->watts + n);
    if (p == &W.p[0]) {
        W.save.total_watts = (uint16_t)(W.save.total_watts + n);
        if (p->watts >= 100) {
            p->watts -= 100;
            if (p->lives < 9) p->lives++;
            game_sfx(SFX_1UP);
            play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_GREEN, 0.9f, "1UP!");
        }
    }
}

void play_spawn_fx(uint8_t kind, float x, float y, float vx, float vy, uint8_t col, float len, const char *txt)
{
    int slot = -1;
    float best = -1.0f;
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].used) { slot = i; break; }
        if (W.fx[i].t > best) { best = W.fx[i].t; slot = i; }
    }
    if (slot < 0) return;
    fx_t *f = &W.fx[slot];
    memset(f, 0, sizeof(*f));
    f->used = true;
    f->kind = kind;
    f->x = x;
    f->y = y;
    f->vx = vx;
    f->vy = vy;
    f->col = col;
    f->len = len > 0.05f ? len : 0.4f;
    if (txt) snprintf(f->text, sizeof(f->text), "%s", txt);
}

static void add_bump(int tx, int ty)
{
    for (int i = 0; i < MAX_BUMPS; i++) {
        if (!W.bumps[i].used || (W.bumps[i].tx == tx && W.bumps[i].ty == ty)) {
            W.bumps[i].used = true;
            W.bumps[i].tx = (int16_t)tx;
            W.bumps[i].ty = (int16_t)ty;
            W.bumps[i].t = 0.0f;
            return;
        }
    }
}

void play_spawn_item(uint8_t type, float x, float y, bool emerge)
{
    for (int i = 0; i < MAX_ITEMS; i++) {
        if (!W.items[i].used) {
            item_t *it = &W.items[i];
            memset(it, 0, sizeof(*it));
            it->used = true;
            it->type = type;
            it->x = x;
            it->y = y;
            it->emerge_t = emerge ? 0.32f : 0.0f;
            if (type == IT_WAFER || type == IT_1UP) it->vx = 40.0f;
            else if (type == IT_REACTOR) { it->vx = 52.0f; it->vy = -90.0f; }
            else if (type == IT_LOOSE_WATT) {
                it->vx = (wrandf() - 0.5f) * 90.0f;
                it->vy = -120.0f - wrandf() * 40.0f;
                it->life = 6.0f;
            }
            return;
        }
    }
}

void play_spawn_orb(uint8_t owner, float x, float y, int dir)
{
    for (int i = 0; i < MAX_ORBS; i++) {
        if (!W.orbs[i].used) {
            orb_t *o = &W.orbs[i];
            memset(o, 0, sizeof(*o));
            o->used = true;
            o->owner = owner;
            o->x = x;
            o->y = y;
            o->vx = (owner == 2) ? (float)dir * 86.0f : (float)dir * 135.0f;
            o->vy = (owner == 2) ? 0.0f : 36.0f;
            o->life = (owner == 2) ? 2.6f : 1.8f;
            return;
        }
    }
}

void play_spawn_barrel(float x, float y, int8_t dir)
{
    int dyn_cnt = 0;
    int slot = -1;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (W.enemies[i].used && W.enemies[i].type == EN_BARREL && W.enemies[i].temp_spawn) dyn_cnt++;
        if (!W.enemies[i].used && slot < 0) slot = i;
    }
    if (dyn_cnt >= 3 || slot < 0) return;
    enemy_t *e = &W.enemies[slot];
    memset(e, 0, sizeof(*e));
    e->used = true;
    e->type = EN_BARREL;
    e->state = EST_WALK;
    e->hp = 1;
    e->temp_spawn = true;
    e->dir = dir ? dir : -1;
    e->x = x;
    e->y = y;
    e->home_x = x;
    e->home_y = y;
    e->vx = (float)e->dir * 54.0f;
    if (slot >= W.nenemies) W.nenemies = slot + 1;
}

static void spawn_vs_core(void)
{
    /* Deterministic core positions across Arena decks so both players race for them! */
    static const float SPOTS[6][2] = {
        {235.0f,  55.0f},
        { 90.0f,  85.0f},
        {380.0f,  85.0f},
        {170.0f,  55.0f},
        {305.0f,  55.0f},
        {235.0f, 112.0f},
    };
    int idx = W.vs_core_seq % 6;
    W.vs_core_seq++;
    play_spawn_item(IT_VS_CORE, SPOTS[idx][0], SPOTS[idx][1], false);
    play_spawn_fx(FX_SPARK, SPOTS[idx][0], SPOTS[idx][1] - 4, 0, -20, P_GOLD, 0.45f, NULL);
}

static void finish_stage(bool cleared, uint8_t winner, const char *sub)
{
    W.pphase = cleared ? PLAY_CLEAR : PLAY_GAMEOVER;
    W.winner = winner;
    snprintf(W.result_sub, sizeof(W.result_sub), "%s", sub ? sub : "");
    if (cleared && W.stage < 4) {
        W.save.clears[W.stage] = 1;
        if (W.save.unlocked < W.stage + 2 && W.stage + 2 <= 4) W.save.unlocked = (uint8_t)(W.stage + 2);
    }
    if (W.is_mp_run && winner == 1) {
        W.mp.my_wins++;
        W.save.mp_wins = W.mp.my_wins;
    } else if (W.is_mp_run && winner == 2) {
        W.mp.peer_wins++;
    }
    game_save_now();
    W.mode = MODE_RESULTS;
    W.mode_t = 0.0f;
    game_sfx(cleared || winner == 1 ? SFX_WIN : SFX_DIE);
}

void play_setup(int stage, int mp_mode, bool is_mp, uint32_t seed)
{
    W.rng = seed ? seed : (plat_rand() ^ 0x57415454u);
    level_build(stage, W.rng);

    memset(W.items, 0, sizeof(W.items));
    memset(W.orbs, 0, sizeof(W.orbs));
    memset(W.fx, 0, sizeof(W.fx));
    memset(W.bumps, 0, sizeof(W.bumps));

    W.pphase = PLAY_ACTIVE;
    W.is_mp_run = is_mp;
    W.stage_t = 0.0f;
    W.time_left = (float)STAGES[stage].time_s;
    W.shake_t = 0.0f;
    W.beacon_y = 40.0f;
    W.bridge_t = 0.0f;
    W.bridge_cut = 117;
    W.barrel_spawner_t = 3.5f;
    W.vs_core_cd = 1.4f;
    W.vs_core_seq = (uint8_t)(seed & 7u);
    W.hint_t = 5.5f;
    W.winner = 0;
    W.alice_saved = false;
    W.result_sub[0] = 0;
    W.cryo_req = false;

    memset(W.p, 0, sizeof(W.p));
    player_t *p0 = &W.p[0];
    p0->used = true;
    p0->is_peer = false;
    p0->hero_id = W.my_hero;
    p0->outfit = W.my_outfit;
    p0->power = POW_BASE;
    p0->dir = 1;
    p0->lives = 3;
    p0->x = (stage == STAGE_ARENA) ? (W.mp.is_host ? 85.0f : 395.0f) : 28.0f;
    p0->y = 120.0f;
    if (stage == STAGE_ARENA && !W.mp.is_host) p0->dir = -1;

    if (is_mp) {
        player_t *p1 = &W.p[1];
        p1->used = true;
        p1->is_peer = true;
        p1->hero_id = W.mp.peer_hero < HERO_COUNT ? W.mp.peer_hero : (uint8_t)(W.my_hero ^ 1u);
        p1->outfit = W.mp.peer_outfit < OUTFIT_COUNT ? W.mp.peer_outfit : OUTFIT_CLASSIC;
        p1->power = POW_BASE;
        p1->dir = (stage == STAGE_ARENA && W.mp.is_host) ? -1 : 1;
        p1->lives = 3;
        p1->x = (stage == STAGE_ARENA) ? (W.mp.is_host ? 395.0f : 85.0f) : 44.0f;
        p1->y = 120.0f;
        W.mp.peer_valid = false;
        W.mp.peer_finished = false;
        W.mp.peer_cores = 0;
    }

    W.cam_x = clampf(p0->x - 56.0f, 0.0f, (float)(W.lvl_w * TILE_SZ - LW));
    (void)mp_mode;
}

/* ------------------------------------------------------------------ Circuit Breaker & Tile Bumps */

void play_trigger_breaker(uint8_t who, bool from_net)
{
    W.shake_t = 0.42f;
    game_sfx(SFX_BREAKER);
    float cx = W.p[who < 2 ? who : 0].x;
    float cy = W.p[who < 2 ? who : 0].y;
    for (int i = 0; i < 10; i++) {
        float ang = (float)i * (2.0f * PI_F / 10.0f);
        play_spawn_fx(FX_SPARK, cx, cy - 8, cosf(ang) * 95.0f, sinf(ang) * 95.0f,
                      (i & 1) ? P_CYAN : P_GOLD, 0.40f, NULL);
    }
    static const char *const BRK_GAG[3] = {"BLACKOUT!", "AC OFF!", "GRID TRIP!"};
    play_spawn_fx(FX_SCORE, cx, cy - 18, 0, -24, P_CYAN, 0.9f, BRK_GAG[wrandi(3)]);

    /* Flip every grounded enemy & rolling barrel within 140 px! */
    for (int i = 0; i < W.nenemies; i++) {
        enemy_t *e = &W.enemies[i];
        if (!e->used || e->state == EST_FLIPPED || e->state == EST_SQUISHED) continue;
        if (e->type == EN_ARC || e->type == EN_PLUME || e->type == EN_SURGE || e->type == EN_TITAN) continue;
        if (fabsf(e->x - cx) < 145.0f) {
            e->state = EST_FLIPPED;
            e->vx = (e->x >= cx ? 1.0f : -1.0f) * 40.0f;
            e->vy = -130.0f;
            if (!from_net) {
                add_score(&W.p[0], 200);
                if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, 5, e->x);
            }
        }
    }

    /* In VS Grid Clash, Circuit Breaker shockwaves the rival too! */
    if (!from_net && W.is_mp_run && W.mp_mode == MPMODE_VS && W.p[1].used && !W.p[1].dead) {
        if (fabsf(W.p[1].x - cx) < 160.0f) {
            float push = W.p[1].x >= cx ? 95.0f : -95.0f;
            mp_send_bonk(2, push, -110.0f);
        }
    }
}

void play_bump_tile(int tx, int ty, uint8_t who, bool over, bool from_net)
{
    uint8_t t = level_get(tx, ty);
    if (!level_is_hittable(t)) {
        if (!from_net && level_is_solid(t)) game_sfx(SFX_BUMP);
        return;
    }
    float wx = (tx + 0.5f) * TILE_SZ;
    float wy = ty * TILE_SZ;
    add_bump(tx, ty);

    /* Flip any enemy standing right on top of the bumped tile! */
    for (int i = 0; i < W.nenemies; i++) {
        enemy_t *e = &W.enemies[i];
        if (!e->used || e->state == EST_FLIPPED || e->type == EN_TITAN || e->type == EN_ARC) continue;
        if (fabsf(e->x - wx) < 12.0f && fabsf(e->y - wy) < 8.0f) {
            e->state = EST_FLIPPED;
            e->vx = (e->x >= wx ? 1.0f : -1.0f) * 35.0f;
            e->vy = -135.0f;
            if (!from_net) {
                add_score(&W.p[0], 200);
                if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, 5, e->x);
            }
        }
    }

    if (t == T_BREAKER) {
        if (W.stage != STAGE_ARENA) level_set(tx, ty, T_USED);
        play_trigger_breaker(who, from_net);
        if (!from_net && W.is_mp_run) mp_send_block_hit(tx, ty, 3);
        return;
    }

    if (t == T_CRATE) {
        if (over) {
            level_set(tx, ty, T_EMPTY);
            game_sfx(SFX_SMASH);
            if (!from_net) add_score(&W.p[0], 50);
            if ((wrand() & 3) == 0) {
                static const char *const BOX_GAG[3] = {"TARIFFED!", "FREE SHIP!", "PRIME BOX!"};
                play_spawn_fx(FX_SCORE, wx, wy - 4, 0, -24, P_CRATE_HI, 0.7f, BOX_GAG[wrandi(3)]);
            }
            for (int k = 0; k < 4; k++) {
                float vx = (k & 1 ? 1.0f : -1.0f) * (35.0f + (k / 2) * 20.0f);
                float vy = -90.0f - (k / 2) * 35.0f;
                play_spawn_fx(FX_DEBRIS, wx, wy + 5, vx, vy, P_CRATE, 0.55f, NULL);
            }
            if (!from_net && W.is_mp_run) mp_send_block_hit(tx, ty, 1);
        } else {
            game_sfx(SFX_BUMP);
            if (!from_net && W.is_mp_run) mp_send_block_hit(tx, ty, 0);
        }
        return;
    }

    if (t == T_MULTI_CRATE) {
        if (W.multi_cnt[ty][tx] > 1) {
            W.multi_cnt[ty][tx]--;
        } else {
            level_set(tx, ty, T_USED);
        }
        game_sfx(SFX_WATT);
        play_spawn_fx(FX_WATT_POP, wx, wy - 2, 0, -85, P_WATT, 0.36f, NULL);
        if (!from_net) {
            add_watt(&W.p[0], 1);
            add_score(&W.p[0], 100);
            if (W.is_mp_run) mp_send_block_hit(tx, ty, level_get(tx, ty) == T_USED ? 2 : 0);
        }
        return;
    }

    /* GPU Supply Boxes */
    level_set(tx, ty, T_USED);
    if (t == T_CHIP_WATTS) {
        game_sfx(SFX_WATT);
        play_spawn_fx(FX_WATT_POP, wx, wy - 2, 0, -90, P_WATT, 0.36f, NULL);
        if (!from_net) {
            add_watt(&W.p[0], 1);
            add_score(&W.p[0], 100);
        }
    } else if (t == T_CHIP_POWER) {
        game_sfx(SFX_POWERUP);
        uint8_t cur_pow = (who < 2) ? W.p[who].power : POW_BASE;
        play_spawn_item(cur_pow >= POW_OVER ? IT_COOLANT : IT_WAFER, wx, wy, true);
    } else if (t == T_CHIP_REACTOR) {
        game_sfx(SFX_POWERUP);
        play_spawn_item(IT_REACTOR, wx, wy, true);
    } else if (t == T_CHIP_1UP) {
        game_sfx(SFX_POWERUP);
        play_spawn_item(IT_1UP, wx, wy, true);
    }
    if (!from_net && W.is_mp_run) mp_send_block_hit(tx, ty, 2);
}

/* ------------------------------------------------------------------ Network Apply Helpers */

void play_apply_net_watt(int tx, int ty)
{
    uint8_t t = level_get(tx, ty);
    if (t == T_WATT || t == T_HAMMER || level_is_letter(t)) {
        level_set(tx, ty, T_EMPTY);
        play_spawn_fx(FX_SPARK, (tx + 0.5f) * TILE_SZ, (ty + 0.5f) * TILE_SZ, 0, -25, P_WATT, 0.25f, NULL);
    }
}

void play_apply_net_enemy(uint8_t idx, int16_t act, float x)
{
    if (idx >= MAX_ENEMIES) return;
    enemy_t *e = &W.enemies[idx];
    if (!e->used) return;
    e->x = x;
    if (act == 1) { /* stomp */
        if (e->type == EN_TAPE) {
            e->state = EST_SQUISHED;
            e->timer = 0.45f;
        } else if (e->type == EN_TARIFF || e->type == EN_RED_TARIFF) {
            e->state = EST_CRATE_IDLE;
            e->vx = 0;
            e->timer = 5.0f;
        }
    } else if (act == 2 || act == 3) {
        e->state = EST_CRATE_SLIDE;
        e->dir = (act == 2) ? 1 : -1;
        e->vx = (float)e->dir * 165.0f;
    } else if (act == 4 || act == 5) {
        e->state = EST_FLIPPED;
        e->vy = -125.0f;
        e->vx = (act == 4) ? 35.0f : -35.0f;
    }
}

void play_apply_net_bonk(uint8_t kind, float dvx, float dvy)
{
    player_t *p = &W.p[0];
    if (p->dead || p->pod) return;
    if (kind == 0) {
        /* Friendly Co-Op Head-Bounce boost! */
        p->vy = dvy < -80.0f ? dvy : -155.0f;
        p->grounded = false;
        game_sfx(SFX_COIL);
        play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -22, P_CYAN, 0.65f, "BOOST!");
    } else {
        /* VS Grid Clash stomp / Cryo hit / Breaker shockwave */
        if (p->invuln_t > 0.0f || p->reactor_t > 0.0f || W.god_mode) return;
        p->vx = dvx;
        p->vy = dvy;
        p->grounded = false;
        p->invuln_t = 1.6f;
        W.shake_t = 0.25f;
        game_sfx(SFX_HURT);
        if (p->watts > 0) {
            int drop = p->watts < 3 ? p->watts : 3;
            p->watts -= (uint16_t)drop;
            for (int k = 0; k < drop; k++) play_spawn_item(IT_LOOSE_WATT, p->x, p->y - 8, false);
        }
        play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_RED, 0.7f, kind == 2 ? "ZAP!" : "BONK!");
    }
}

void play_apply_net_goal(uint8_t kind, int16_t val, float fin_t)
{
    if (kind == 2) {
        /* Peer picked up a VS Gigawatt Core! */
        W.mp.peer_cores = (uint8_t)val;
        W.p[1].cores = (uint8_t)val;
        /* Remove active core item on board so both stay synced */
        for (int i = 0; i < MAX_ITEMS; i++) {
            if (W.items[i].used && W.items[i].type == IT_VS_CORE) W.items[i].used = false;
        }
        W.vs_core_cd = 1.6f;
        game_sfx(SFX_WATT);
        if (W.mp.peer_cores >= VS_WIN_CORES && W.pphase == PLAY_ACTIVE) {
            finish_stage(false, 2, "RIVAL HIT 5 CORES!");
        }
        return;
    }

    W.mp.peer_finished = true;
    W.mp.peer_fin_t = fin_t;
    W.p[1].finished = true;
    W.p[1].finish_t = fin_t;

    if (W.pphase == PLAY_ACTIVE) {
        if (W.mp_mode == MPMODE_RACE) {
            finish_stage(false, 2, "RIVAL REACHED GOAL!");
        } else if (kind == 1) {
            /* Co-Op partner flipped Master Breaker Switch! */
            W.pphase = PLAY_BREAKER_DROP;
            W.bridge_t = 0.0f;
            W.bridge_cut = 117;
            game_sfx(SFX_BREAKER);
        } else {
            game_banner("PARTNER CLEAR!", "REACH BEACON!", 2.0f);
        }
    }
}

void play_apply_net_pod_pop(float x, float y)
{
    player_t *p = &W.p[0];
    if (!p->pod) return;
    p->pod = false;
    p->dead = false;
    p->x = x;
    p->y = y;
    p->vx = 0;
    p->vy = -70.0f;
    p->invuln_t = 2.0f;
    game_sfx(SFX_POD);
    play_spawn_fx(FX_SCORE, p->x, p->y - 14, 0, -24, P_CYAN, 0.85f, "RESCUED!");
}

/* ------------------------------------------------------------------ Hurt & Death */

static void hurt_player(player_t *p, bool pit)
{
    if (W.god_mode && !pit) return;
    if (!pit && (p->invuln_t > 0.0f || p->reactor_t > 0.0f || p->cannon_t > 0.0f)) return;

    if (!pit && p->power > POW_BASE) {
        p->power = POW_BASE;
        p->invuln_t = 1.8f;
        p->vy = -95.0f;
        W.shake_t = 0.25f;
        game_sfx(SFX_HURT);
        play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_ORANGE, 0.7f, "THROTTLED");
        return;
    }

    if (W.stage == STAGE_ARENA) {
        /* Instant Arena respawn with brief invuln */
        p->x = W.mp.is_host ? 85.0f : 395.0f;
        p->y = 115.0f;
        p->vx = p->vy = 0;
        p->climbing = false;
        p->invuln_t = 2.0f;
        game_sfx(SFX_HURT);
        return;
    }

    /* 2P Co-Op Rescue Drone Pod! */
    if (W.is_mp_run && W.mp_mode == MPMODE_COOP && W.p[1].used && !W.p[1].dead && !W.p[1].pod) {
        p->pod = true;
        p->dead = false;
        p->climbing = false;
        p->power = POW_BASE;
        p->vx = p->vy = 0;
        if (pit) p->y = 85.0f;
        game_sfx(SFX_POD);
        game_banner("DRONE POD!", "TAG PARTNER!", 2.0f);
        return;
    }

    p->dead = true;
    p->climbing = false;
    p->death_t = 0.0f;
    p->vx = 0;
    p->vy = -155.0f;
    p->power = POW_BASE;
    W.shake_t = 0.35f;
    game_sfx(SFX_DIE);
}

/* ------------------------------------------------------------------ Player Physics */

static void step_player(player_t *p, float dt)
{
    if (p->invuln_t > 0.0f) p->invuln_t -= dt;
    if (p->reactor_t > 0.0f) p->reactor_t -= dt;
    if (p->hammer_t > 0.0f) p->hammer_t -= dt;
    if (p->cannon_t > 0.0f) p->cannon_t -= dt;
    if (p->cryo_cd > 0.0f) p->cryo_cd -= dt;
    if (p->cryo_anim_t > 0.0f) p->cryo_anim_t -= dt;

    /* 2P Co-Op Rescue Drone Pod: float gently toward partner! */
    if (p->pod) {
        p->anim_t += dt;
        float tx = W.p[1].x;
        float ty = clampf(W.p[1].y - 24.0f, 32.0f, 106.0f);
        p->x += (tx - p->x) * fminf(1.0f, dt * 1.9f);
        p->y += (ty - p->y) * fminf(1.0f, dt * 2.2f) + sinf(p->anim_t * 5.0f) * 8.0f * dt;
        /* Touching partner pops us back into action! */
        if (fabsf(p->x - W.p[1].x) < 12.0f && fabsf(p->y - W.p[1].y) < 16.0f) {
            play_apply_net_pod_pop(W.p[1].x, W.p[1].y - 6.0f);
        }
        return;
    }

    if (p->dead) {
        p->death_t += dt;
        p->vy += GRAV * dt;
        p->y += p->vy * dt;
        if (p->death_t >= 1.45f) {
            if (p->lives > 1) {
                p->lives--;
                p->dead = false;
                p->x = clampf(p->x - 45.0f, 24.0f, (float)(W.lvl_w * TILE_SZ - 32));
                int tx = clampi((int)(p->x / TILE_SZ), 2, W.lvl_w - 3);
                /* Find safe ground near checkpoint */
                while (tx > 2 && !level_is_solid(level_get(tx, 12)) && !level_is_oneway(level_get(tx, 10))) tx--;
                p->x = (tx + 0.5f) * TILE_SZ;
                p->y = 95.0f;
                p->vx = p->vy = 0;
                p->invuln_t = 2.2f;
            } else {
                finish_stage(false, W.is_mp_run ? 2 : 0, "GRID BLACKOUT!");
            }
        }
        return;
    }

    /* Fire Cryo-Blaster Orb */
    if (W.cryo_req) {
        W.cryo_req = false;
        if (p->power == POW_CRYO && p->cryo_cd <= 0.0f) {
            p->cryo_cd = 0.28f;
            p->cryo_anim_t = 0.16f;
            float ox = p->x + (float)p->dir * 6.0f;
            float oy = p->y - 8.0f;
            play_spawn_orb(0, ox, oy, p->dir);
            game_sfx(SFX_CRYO);
            if (W.is_mp_run) mp_send_cryo_orb(ox, oy, p->dir);
        }
    }

    float ph = player_h(p);
    int tx_c = clampi((int)(p->x / TILE_SZ), 0, W.lvl_w - 1);
    int ty_mid = clampi((int)((p->y - ph * 0.5f) / TILE_SZ), 0, LEVEL_H - 1);
    int ty_feet = clampi((int)((p->y - 1.0f) / TILE_SZ), 0, LEVEL_H - 1);
    int ty_below = clampi((int)((p->y + 2.0f) / TILE_SZ), 0, LEVEL_H - 1);
    bool on_lad = level_is_ladder(level_get(tx_c, ty_mid)) || level_is_ladder(level_get(tx_c, ty_feet));
    bool lad_below = level_is_ladder(level_get(tx_c, ty_below));

    bool j_press = W.jump_held && !W.jump_prev;
    if (j_press) p->jump_buf_t = 0.12f;
    else if (p->jump_buf_t > 0.0f) p->jump_buf_t -= dt;

    /* Donkey Kong Ladder Grab! */
    if (!p->climbing && p->cannon_t <= 0.0f) {
        if (W.climb_up && on_lad && fabsf(p->x - (tx_c + 0.5f) * TILE_SZ) < 6.0f) {
            p->climbing = true;
            p->vx = p->vy = 0;
            p->grounded = false;
            p->jumping = false;
            p->jump_buf_t = 0;
        } else if (W.climb_dn && lad_below && p->grounded && fabsf(p->x - (tx_c + 0.5f) * TILE_SZ) < 6.0f) {
            p->climbing = true;
            p->y += 4.0f;
            p->vx = p->vy = 0;
            p->grounded = false;
        }
    }

    if (p->climbing) {
        /* Snap gently to ladder rail */
        float rail_x = (tx_c + 0.5f) * TILE_SZ;
        if (fabsf(W.move_in) < 0.2f) {
            p->x += (rail_x - p->x) * fminf(1.0f, dt * 14.0f);
        } else {
            p->x += W.move_in * 46.0f * dt;
            p->dir = W.move_in > 0 ? 1 : -1;
        }

        float climb_vy = 0.0f;
        if (W.climb_up) climb_vy = -CLIMB_V;
        else if (W.climb_dn) climb_vy = CLIMB_V;
        p->y += climb_vy * dt;
        if (fabsf(climb_vy) > 5.0f) {
            p->anim_t += dt * 7.0f;
            p->run_t += dt;
            if (p->run_t >= 0.24f) { p->run_t = 0; game_sfx(SFX_CLIMB); }
        }

        /* Re-check ladder overlap or stepping off onto girder/floor */
        int ntx = clampi((int)(p->x / TILE_SZ), 0, W.lvl_w - 1);
        int nmid = clampi((int)((p->y - 4.0f) / TILE_SZ), 0, LEVEL_H - 1);
        int nbot = clampi((int)((p->y + 1.0f) / TILE_SZ), 0, LEVEL_H - 1);
        bool still_lad = level_is_ladder(level_get(ntx, nmid)) || level_is_ladder(level_get(ntx, nbot));
        if (!still_lad || (W.climb_dn && level_is_solid(level_get(ntx, nbot)))) {
            p->climbing = false;
            if (W.climb_up) p->vy = -55.0f; /* clean step-up onto girder! */
        }
        /* Jumping sideways off ladder */
        if (j_press && fabsf(W.move_in) > 0.35f) {
            p->climbing = false;
            p->vy = JUMP_V * 0.85f;
            p->vx = W.move_in * MAX_VX * 0.8f;
            p->jumping = true;
            game_sfx(SFX_JUMP);
        }
    } else {
        /* Standard Horizontal Run Physics */
        float target_vx = W.move_in * (p->reactor_t > 0.0f ? MAX_VX * 1.2f : MAX_VX);
        p->skidding = false;
        if (p->cannon_t <= 0.0f) {
            if (fabsf(W.move_in) > 0.05f) {
                p->dir = W.move_in > 0 ? 1 : -1;
                if (p->grounded && p->vx * W.move_in < -15.0f) {
                    p->skidding = true;
                    p->vx += (target_vx - p->vx) * fminf(1.0f, dt * 11.0f);
                } else {
                    float acc = p->grounded ? RUN_ACC : RUN_ACC * 0.72f;
                    if (p->vx < target_vx) p->vx = fminf(target_vx, p->vx + acc * dt);
                    else if (p->vx > target_vx) p->vx = fmaxf(target_vx, p->vx - acc * dt);
                }
            } else {
                float dec = p->grounded ? RUN_DEC : RUN_DEC * 0.35f;
                if (p->vx > 0) p->vx = fmaxf(0.0f, p->vx - dec * dt);
                else if (p->vx < 0) p->vx = fminf(0.0f, p->vx + dec * dt);
            }
        }

        if (p->grounded) {
            p->coyote_t = 0.11f;
            p->stomp_combo = 0;
        } else if (p->coyote_t > 0.0f) {
            p->coyote_t -= dt;
        }

        /* Jump Execution */
        if (p->jump_buf_t > 0.0f && p->coyote_t > 0.0f) {
            p->vy = JUMP_V - fabsf(p->vx) * 0.12f;
            p->grounded = false;
            p->jumping = true;
            p->coyote_t = 0.0f;
            p->jump_buf_t = 0.0f;
            game_sfx(SFX_JUMP);
            play_spawn_fx(FX_DUST, p->x, p->y, -p->vx * 0.2f, -15, P_WHITE, 0.22f, NULL);
        }

        /* Variable jump height on early release */
        if (p->jumping && !W.jump_held && p->vy < -55.0f && p->cannon_t <= 0.0f) {
            p->vy *= 0.65f;
            p->jumping = false;
        }

        /* Gravity */
        float grav = (p->cannon_t > 0.25f) ? GRAV * 0.72f : GRAV;
        p->vy = fminf(MAX_FALL, p->vy + grav * dt);

        /* Horizontal Move & Solid Collision */
        float nx = p->x + p->vx * dt;
        if (nx < PW + 2.0f) { nx = PW + 2.0f; p->vx = 0; }
        if (nx > W.lvl_w * TILE_SZ - PW - 2.0f) { nx = W.lvl_w * TILE_SZ - PW - 2.0f; p->vx = 0; }

        int y_top = clampi((int)((p->y - ph + 1.5f) / TILE_SZ), 0, LEVEL_H - 1);
        int y_bot = clampi((int)((p->y - 1.5f) / TILE_SZ), 0, LEVEL_H - 1);
        if (p->vx > 0) {
            int rtx = clampi((int)((nx + PW) / TILE_SZ), 0, W.lvl_w - 1);
            for (int ty = y_top; ty <= y_bot; ty++) {
                if (level_is_solid(level_get(rtx, ty))) {
                    nx = rtx * TILE_SZ - PW - 0.02f;
                    p->vx = 0;
                    break;
                }
            }
        } else if (p->vx < 0) {
            int ltx = clampi((int)((nx - PW) / TILE_SZ), 0, W.lvl_w - 1);
            for (int ty = y_top; ty <= y_bot; ty++) {
                if (level_is_solid(level_get(ltx, ty))) {
                    nx = (ltx + 1) * TILE_SZ + PW + 0.02f;
                    p->vx = 0;
                    break;
                }
            }
        }
        p->x = nx;

        /* Vertical Move & Floor / Girder / Ceiling Collision */
        float prev_y = p->y;
        float ny = p->y + p->vy * dt;
        p->grounded = false;

        int xl = clampi((int)((p->x - PW + 0.5f) / TILE_SZ), 0, W.lvl_w - 1);
        int xr = clampi((int)((p->x + PW - 0.5f) / TILE_SZ), 0, W.lvl_w - 1);

        if (p->vy >= 0.0f) {
            int fty = clampi((int)(ny / TILE_SZ), 0, LEVEL_H - 1);
            for (int tx = xl; tx <= xr; tx++) {
                uint8_t t = level_get(tx, fty);
                bool land_solid = level_is_solid(t);
                bool land_girder = level_is_oneway(t) && (prev_y <= fty * TILE_SZ + 3.0f);
                if (land_solid || land_girder) {
                    ny = (float)(fty * TILE_SZ);
                    p->vy = 0;
                    p->grounded = true;
                    p->jumping = false;
                    break;
                }
            }
            /* Moving Busbar Platforms */
            if (!p->grounded) {
                for (int i = 0; i < W.nplats; i++) {
                    mplat_t *m = &W.plats[i];
                    if (!m->used) continue;
                    if (p->x + PW >= m->x - m->w * 0.5f && p->x - PW <= m->x + m->w * 0.5f &&
                        prev_y <= m->y + 3.5f && ny >= m->y - 1.0f) {
                        ny = m->y;
                        p->x += m->dx;
                        p->vy = 0;
                        p->grounded = true;
                        p->jumping = false;
                        break;
                    }
                }
            }
        } else {
            /* Head Bump on Ceiling / Crates / Supply Boxes / Circuit Breaker! */
            int hty = clampi((int)((ny - ph) / TILE_SZ), 0, LEVEL_H - 1);
            for (int tx = xl; tx <= xr; tx++) {
                uint8_t t = level_get(tx, hty);
                if (level_is_solid(t)) {
                    ny = (hty + 1) * TILE_SZ + ph + 0.05f;
                    p->vy = 18.0f;
                    p->jumping = false;
                    int btx = clampi((int)(p->x / TILE_SZ), xl, xr);
                    if (!level_is_solid(level_get(btx, hty))) btx = tx;
                    play_bump_tile(btx, hty, 0, p->power >= POW_OVER, false);
                    break;
                }
            }
        }
        p->y = ny;

        if (p->grounded && fabsf(p->vx) > 8.0f) p->anim_t += dt * (4.0f + fabsf(p->vx) * 0.08f);
    }

    /* Special Tile Interactions: Watts, G-P-U-S Letters, Tesla Coil, Booster Cannon, Voltage Trench, Beacon, Switch */
    int tx0 = clampi((int)((p->x - PW) / TILE_SZ), 0, W.lvl_w - 1);
    int tx1 = clampi((int)((p->x + PW) / TILE_SZ), 0, W.lvl_w - 1);
    int ty0 = clampi((int)((p->y - ph) / TILE_SZ), 0, LEVEL_H - 1);
    int ty1 = clampi((int)((p->y - 1.0f) / TILE_SZ), 0, LEVEL_H - 1);

    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            uint8_t t = level_get(tx, ty);
            if (t == T_WATT) {
                level_set(tx, ty, T_EMPTY);
                add_watt(p, 1);
                add_score(p, 100);
                game_sfx(SFX_WATT);
                play_spawn_fx(FX_SPARK, (tx + 0.5f) * TILE_SZ, (ty + 0.5f) * TILE_SZ, 0, -28, P_WATT, 0.26f, NULL);
                if (W.is_mp_run) mp_send_watt_take(tx, ty);
            } else if (level_is_letter(t)) {
                int bit = t - T_LET_G;
                static const char *const LTXT[4] = {"G!", "P!", "U!", "S!"};
                level_set(tx, ty, T_EMPTY);
                p->gpus_mask |= (uint8_t)(1u << bit);
                add_score(p, 500);
                game_sfx(SFX_LETTER);
                play_spawn_fx(FX_SCORE, (tx + 0.5f) * TILE_SZ, ty * TILE_SZ, 0, -26, P_GOLD, 0.85f, LTXT[bit]);
                if (W.is_mp_run) mp_send_watt_take(tx, ty);
                if (p->gpus_mask == 0x0Fu) {
                    add_score(p, 2000);
                    if (p->lives < 9) p->lives++;
                    game_sfx(SFX_1UP);
                    if (!W.jensen_unlocked) game_unlock_jensen("GPUS");
                    else game_banner("FULL STACK!", "G-P-U-S +1UP", 2.0f);
                    play_spawn_fx(FX_SCORE, p->x, p->y - 18, 0, -24, P_GREEN, 1.1f, "GPUS+2K!");
                }
            } else if (t == T_COIL && p->vy >= -10.0f) {
                p->vy = COIL_V;
                p->grounded = false;
                p->climbing = false;
                p->jumping = false;
                game_sfx(SFX_COIL);
                play_spawn_fx(FX_SPARK, (tx + 0.5f) * TILE_SZ, ty * TILE_SZ, 0, -45, P_CYAN, 0.35f, NULL);
            } else if (t == T_HAMMER) {
                /* Classic Donkey Kong Giga-Hammer Barrel-Smash Power-Up! */
                level_set(tx, ty, T_EMPTY);
                p->hammer_t = 8.5f;
                add_score(p, 500);
                game_sfx(SFX_POWERUP);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_GOLD, 0.9f, "HAMMER!");
                if (W.is_mp_run) mp_send_watt_take(tx, ty);
            } else if (t == T_CANNON && p->cannon_t <= 0.0f) {
                /* Starship Booster Launch Cannon! */
                p->x = (tx + 0.5f) * TILE_SZ;
                p->y = (ty + 0.6f) * TILE_SZ;
                p->vx = CANNON_VX;
                p->vy = CANNON_VY;
                p->grounded = false;
                p->climbing = false;
                p->jumping = false;
                p->cannon_t = 0.48f;
                W.shake_t = 0.25f;
                game_sfx(SFX_CANNON);
                static const char *const CAN_GAG[3] = {"TO MARS!", "HORMUZ FLY", "NO TRAFFIC!"};
                play_spawn_fx(FX_SCORE, p->x, p->y - 12, 0, -24, P_ORANGE, 0.8f, CAN_GAG[wrandi(3)]);
                for (int k = 0; k < 6; k++) {
                    play_spawn_fx(FX_SPARK, p->x, p->y, -40 - wrandf() * 60, 20 + wrandf() * 50,
                                  (k & 1) ? P_GOLD : P_ORANGE, 0.38f, NULL);
                }
            } else if (t == T_VOLT) {
                hurt_player(p, true);
                return;
            } else if ((t == T_TOWER_POLE || t == T_TOWER_TOP) && W.pphase == PLAY_ACTIVE) {
                /* Reached End-of-Stage Comm Beacon Tower! */
                W.pphase = PLAY_BEACON_SLIDE;
                W.beacon_y = p->y;
                p->x = (tx + 0.5f) * TILE_SZ - 3.0f;
                p->vx = p->vy = 0;
                p->climbing = false;
                p->finished = true;
                p->finish_t = W.stage_t;
                int bonus = clampi((int)((115.0f - p->y) * 20.0f), 200, 2000);
                add_score(p, (uint32_t)bonus);
                game_sfx(SFX_BEACON);
                play_spawn_fx(FX_SCORE, p->x, p->y - 12, 0, -22, P_GOLD, 1.1f, "ONLINE!");
                if (W.is_mp_run) mp_send_goal(0, (int16_t)bonus, p->finish_t);
                return;
            } else if (t == T_SWITCH && W.pphase == PLAY_ACTIVE) {
                /* Master Breaker Switch -> Collapses Grid Titan's Catwalk! */
                level_set(tx, ty, T_USED);
                W.pphase = PLAY_BREAKER_DROP;
                W.bridge_t = 0.0f;
                W.bridge_cut = 117;
                p->vx = 0;
                p->finished = true;
                p->finish_t = W.stage_t;
                add_score(p, 5000);
                W.shake_t = 0.5f;
                game_sfx(SFX_BREAKER);
                game_banner("ALICE SAVED!", "GRID TITAN DOWN!", 2.2f);
                if (W.is_mp_run) mp_send_goal(1, 5000, p->finish_t);
                return;
            }
        }
    }

    /* Trail sparks during Booster Cannon launch */
    if (p->cannon_t > 0.1f && ((int)(W.stage_t * 60.0f) & 1) == 0) {
        play_spawn_fx(FX_SPARK, p->x - 3, p->y - 3, -30, 15, P_ORANGE, 0.25f, NULL);
    }

    /* Fall into abyss */
    if (p->y > (LEVEL_H + 1) * TILE_SZ) {
        hurt_player(p, true);
    }
}

/* ------------------------------------------------------------------ Enemies & Barrels */

static void step_enemies(float dt)
{
    player_t *p = &W.p[0];
    float ph = player_h(p);

    for (int i = 0; i < W.nenemies; i++) {
        enemy_t *e = &W.enemies[i];
        if (!e->used) continue;

        /* Only activate enemies within range of camera (or always in Arena/Boss) */
        if (W.stage != STAGE_ARENA && e->type != EN_TITAN &&
            fabsf(e->x - (W.cam_x + LW * 0.5f)) > 175.0f) {
            continue;
        }

        e->anim += dt;

        if (e->state == EST_SQUISHED) {
            e->timer -= dt;
            if (e->timer <= 0.0f) e->used = false;
            continue;
        }
        if (e->state == EST_FLIPPED) {
            e->x += e->vx * dt;
            e->vy += GRAV * dt;
            e->y += e->vy * dt;
            if (e->y > (LEVEL_H + 2) * TILE_SZ) e->used = false;
            continue;
        }

        /* Special Enemies */
        if (e->type == EN_PLUME) {
            e->timer -= dt;
            if (e->timer <= 0.0f) e->timer = 2.6f;
            /* Rises out of turbine during timer 0.9..2.0 */
            float target = (e->timer > 0.8f && e->timer < 1.9f) ? (e->home_y - 12.0f) : (e->home_y + 2.0f);
            e->y += (target - e->y) * fminf(1.0f, dt * 6.0f);
            if (!p->dead && !p->pod && e->home_y - e->y > 3.0f &&
                fabsf(p->x - e->x) < 7.0f && p->y > e->y - 10.0f && p->y - ph < e->y) {
                hurt_player(p, false);
            }
            continue;
        }

        if (e->type == EN_ARC) {
            e->anim += dt * 1.4f * (float)e->dir;
            if (!p->dead && !p->pod) {
                float ca = cosf(e->anim), sa = sinf(e->anim);
                for (int seg = 1; seg <= 3; seg++) {
                    float ax = e->home_x + ca * (seg * 6.5f);
                    float ay = e->home_y + sa * (seg * 6.5f);
                    if (fabsf(p->x - ax) < 6.0f && fabsf((p->y - ph * 0.5f) - ay) < 7.0f) {
                        hurt_player(p, false);
                        break;
                    }
                }
            }
            continue;
        }

        if (e->type == EN_SURGE) {
            e->timer -= dt;
            if (e->timer <= 0.0f && e->y >= e->home_y - 1.0f) {
                e->vy = -215.0f;
                e->timer = 2.4f;
            }
            e->vy += GRAV * 0.72f * dt;
            e->y += e->vy * dt;
            if (e->y > e->home_y) { e->y = e->home_y; e->vy = 0; }
            if (!p->dead && !p->pod && e->y < 130.0f &&
                fabsf(p->x - e->x) < 7.0f && fabsf((p->y - ph * 0.5f) - (e->y - 4.0f)) < 8.0f) {
                hurt_player(p, false);
            }
            continue;
        }

        if (e->type == EN_TITAN) {
            /* The GRID TITAN Boss: patrols catwalk, jumps, hurls Rolling Hot GPU Barrels & Plasma Arcs! */
            float speed = 26.0f;
            e->x += (float)e->dir * speed * dt;
            if (e->x < 107.0f * TILE_SZ) e->dir = 1;
            if (e->x > 116.0f * TILE_SZ) e->dir = -1;
            e->vy += GRAV * dt;
            e->y += e->vy * dt;
            int tx = clampi((int)(e->x / TILE_SZ), 0, W.lvl_w - 1);
            int ty = clampi((int)(e->y / TILE_SZ), 0, LEVEL_H - 1);
            if (e->vy >= 0 && level_is_solid(level_get(tx, ty))) {
                e->y = (float)(ty * TILE_SZ);
                e->vy = 0;
            }
            if (e->y > (LEVEL_H + 1) * TILE_SZ) {
                e->used = false;
                continue;
            }
            e->timer += dt;
            if (e->timer >= 2.1f && W.pphase == PLAY_ACTIVE && fabsf(p->x - e->x) < 150.0f) {
                e->timer = 0.0f;
                if (((int)(e->anim * 2.0f) & 1) == 0) {
                    /* Hurl a Donkey Kong Hot GPU Barrel down the catwalk! */
                    play_spawn_barrel(e->x - 10.0f, e->y - 8.0f, -1);
                    e->vy = -105.0f;
                    game_sfx(SFX_KICK);
                } else {
                    /* Fire crackling Grid Plasma Arc! */
                    play_spawn_orb(2, e->x - 10.0f, e->y - 12.0f, -1);
                    game_sfx(SFX_CRYO);
                }
            }
            if (!p->dead && !p->pod && fabsf(p->x - e->x) < 11.0f &&
                p->y > e->y - 18.0f && p->y - ph < e->y) {
                hurt_player(p, false);
            }
            continue;
        }

        /* Walking / Sliding / Rolling Barrel Physics */
        if (e->state == EST_CRATE_IDLE) {
            e->timer -= dt;
            if (e->timer <= 0.0f) e->state = EST_WALK;
        } else if (e->state == EST_CRATE_SLIDE) {
            e->vx = (float)e->dir * 165.0f;
        } else if (e->type == EN_BARREL) {
            /* Rolling Hot GPU Barrel: rolls down girders and occasionally drops down ladders! */
            int btx = clampi((int)(e->x / TILE_SZ), 0, W.lvl_w - 1);
            int bty = clampi((int)((e->y + 1.0f) / TILE_SZ), 0, LEVEL_H - 1);
            if (e->vy == 0.0f && level_is_ladder(level_get(btx, bty)) &&
                fabsf(e->x - (btx + 0.5f) * TILE_SZ) < 2.2f && (wrand() % 100) < 35) {
                e->y += 4.0f;
                e->vx = 0.0f;
                e->vy = 62.0f;
            } else if (e->vy == 0.0f) {
                e->vx = (float)e->dir * 54.0f;
            }
        } else {
            e->vx = (float)e->dir * (e->type == EN_RED_TARIFF ? 34.0f : 28.0f);
        }

        float prev_y = e->y;
        e->x += e->vx * dt;
        e->vy = fminf(MAX_FALL, e->vy + GRAV * dt);
        e->y += e->vy * dt;

        /* Wall Bounce */
        int side_tx = clampi((int)((e->x + (float)e->dir * 4.5f) / TILE_SZ), 0, W.lvl_w - 1);
        int mid_ty = clampi((int)((e->y - 4.0f) / TILE_SZ), 0, LEVEL_H - 1);
        if (e->x < 8.0f || e->x > W.lvl_w * TILE_SZ - 8.0f || level_is_solid(level_get(side_tx, mid_ty))) {
            e->dir = (int8_t)-e->dir;
            e->x += (float)e->dir * 2.0f;
            if (e->state == EST_CRATE_SLIDE) game_sfx(SFX_BUMP);
        }

        /* Floor & One-Way Steel Girder Landing */
        int ftx = clampi((int)(e->x / TILE_SZ), 0, W.lvl_w - 1);
        int fty = clampi((int)(e->y / TILE_SZ), 0, LEVEL_H - 1);
        uint8_t ft = level_get(ftx, fty);
        bool land = level_is_solid(ft) || (level_is_oneway(ft) && prev_y <= fty * TILE_SZ + 3.5f);
        if (e->vy >= 0.0f && land) {
            bool was_falling = (e->vy > 40.0f);
            e->y = (float)(fty * TILE_SZ);
            e->vy = 0;
            if (e->type == EN_BARREL && was_falling) {
                /* Donkey Kong barrel reverses direction on hitting lower tier! */
                e->dir = (int8_t)-e->dir;
                e->vx = (float)e->dir * 54.0f;
            }
            /* Red Tariff Drone turns smartly at ledges */
            if (e->type == EN_RED_TARIFF && e->state == EST_WALK) {
                int ahead_tx = clampi((int)((e->x + (float)e->dir * 6.0f) / TILE_SZ), 0, W.lvl_w - 1);
                uint8_t at = level_get(ahead_tx, fty);
                if (!level_is_solid(at) && !level_is_oneway(at)) e->dir = (int8_t)-e->dir;
            }
        }

        if (e->y > (LEVEL_H + 2) * TILE_SZ || e->x < -12.0f) {
            if (e->type == EN_BARREL && !e->temp_spawn) {
                /* Respawn static Donkey Kong barrel back at top of its girder! */
                e->x = e->home_x;
                e->y = e->home_y;
                e->dir = -1;
                e->vx = -54.0f;
                e->vy = 0;
                e->jumped_over = false;
            } else {
                e->used = false;
            }
            continue;
        }

        /* Sliding Tariff Crate smashes other enemies & barrels! */
        if (e->state == EST_CRATE_SLIDE) {
            for (int j = 0; j < W.nenemies; j++) {
                if (j == i) continue;
                enemy_t *o = &W.enemies[j];
                if (!o->used || o->state == EST_FLIPPED || o->type == EN_ARC || o->type == EN_PLUME) continue;
                if (fabsf(o->x - e->x) < 10.0f && fabsf(o->y - e->y) < 10.0f) {
                    o->state = EST_FLIPPED;
                    o->vx = e->vx * 0.35f;
                    o->vy = -125.0f;
                    add_score(p, 200);
                    game_sfx(SFX_KICK);
                    play_spawn_fx(FX_SCORE, o->x, o->y - 10, 0, -24, P_GOLD, 0.7f, "200");
                }
            }
        }

        /* Donkey Kong Barrel Jump-Over Bonus (+200 Slapstick Oil/GPU Quip!) */
        if (e->type == EN_BARREL && !e->jumped_over && !p->dead && !p->pod && !p->grounded && !p->climbing) {
            if (fabsf(p->x - e->x) < 8.0f && p->y < e->y - 6.0f && p->y > e->y - 34.0f) {
                e->jumped_over = true;
                add_score(p, 200);
                game_sfx(SFX_BARREL_LEAP);
                static const char *const OIL_GAG[4] = {"OIL $199!", "GAS $9.99!", "HOT GPU!", "STRAIT!"};
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -26, P_GOLD, 0.85f, OIL_GAG[wrandi(4)]);
            }
        }

        /* Donkey Kong Giga-Hammer Smash! (Smashes rolling Oil/GPU barrels, Terminators & Robo-Taxis!) */
        if (p->hammer_t > 0.0f && !p->dead && !p->pod && !p->climbing) {
            float hx = p->x + (float)p->dir * 9.0f;
            float hy = p->y - 8.0f;
            if (fabsf(hx - e->x) < 12.0f && fabsf(hy - (e->y - 6.0f)) < 13.0f) {
                if (e->type == EN_TITAN) {
                    if (e->timer > 0.45f) {
                        e->timer = 0.0f;
                        if (e->hp > 1) {
                            e->hp--;
                            W.shake_t = 0.25f;
                            game_sfx(SFX_SMASH);
                            play_spawn_fx(FX_SCORE, e->x, e->y - 18, 0, -24, P_GOLD, 0.7f, "TERMINATED!");
                        } else {
                            e->used = false;
                            W.alice_saved = true;
                            add_score(p, 5000);
                            game_sfx(SFX_BREAKER);
                            game_unlock_jensen("ALICE");
                            finish_stage(true, 1, "ALICE RESCUED!");
                        }
                    }
                    continue;
                } else if (e->type != EN_ARC && e->type != EN_PLUME && e->type != EN_SURGE) {
                    e->state = EST_FLIPPED;
                    e->vx = (float)p->dir * 80.0f;
                    e->vy = -145.0f;
                    W.shake_t = 0.16f;
                    add_score(p, 500);
                    game_sfx(SFX_SMASH);
                    play_spawn_fx(FX_SPARK, e->x, e->y - 5, 40, -50, P_GOLD, 0.35f, NULL);
                    static const char *const SMASH_GAG[4] = {"DRILL IT!", "CONED!", "TARIFFED!", "REBOOT!"};
                    play_spawn_fx(FX_SCORE, e->x, e->y - 14, 0, -26, P_GOLD, 0.85f, SMASH_GAG[wrandi(4)]);
                    if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, 4, e->x);
                    continue;
                }
            }
        }

        /* Player <-> Enemy Collision */
        if (p->dead || p->pod) continue;
        float ex_r = (e->type == EN_BARREL) ? 5.0f : 6.0f;
        float ey_h = (e->type == EN_BARREL) ? 9.0f : 10.0f;
        if (fabsf(p->x - e->x) < PW + ex_r && p->y > e->y - ey_h && p->y - ph < e->y) {
            if (p->reactor_t > 0.0f || p->cannon_t > 0.0f) {
                e->state = EST_FLIPPED;
                e->vx = (float)p->dir * 60.0f;
                e->vy = -135.0f;
                add_score(p, 200);
                game_sfx(SFX_KICK);
                if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, 4, e->x);
                continue;
            }
            if (e->state == EST_CRATE_IDLE) {
                /* Kick Coned Robo-Taxi -> screeches off in Autopilot! */
                e->state = EST_CRATE_SLIDE;
                e->dir = (p->x < e->x) ? 1 : -1;
                e->vx = (float)e->dir * 165.0f;
                e->x += (float)e->dir * 7.0f;
                game_sfx(SFX_KICK);
                add_score(p, 200);
                static const char *const CAB_GAG[3] = {"AUTOPILOT!", "NO BRAKES!", "404 STOP!"};
                play_spawn_fx(FX_SCORE, e->x, e->y - 12, 0, -24, P_GOLD, 0.75f, CAB_GAG[wrandi(3)]);
                if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, e->dir > 0 ? 2 : 3, e->x);
                continue;
            }
            /* Stomp from above (works on Terminators & Robo-Taxis; hot Oil Barrels must be leaped or hammered!) */
            bool stomp = (p->vy > 5.0f) && (p->y - p->vy * dt <= e->y - ey_h * 0.45f) && (e->type != EN_BARREL);
            if (stomp) {
                p->vy = W.jump_held ? -148.0f : -108.0f;
                p->grounded = false;
                p->stomp_combo++;
                uint32_t pts = (uint32_t)(100 * p->stomp_combo);
                if (pts > 800) pts = 800;
                add_score(p, pts);
                game_sfx(SFX_STOMP);

                if (e->type == EN_TAPE) {
                    e->state = EST_SQUISHED;
                    e->timer = 0.45f;
                    static const char *const BOT_GAG[4] = {"LOW BATT!", "BE BACK..", "REBOOT!", "UNION!"};
                    play_spawn_fx(FX_SCORE, e->x, e->y - 12, 0, -24, P_CYAN, 0.75f, BOT_GAG[wrandi(4)]);
                } else if (e->type == EN_TARIFF || e->type == EN_RED_TARIFF) {
                    e->state = EST_CRATE_IDLE;
                    e->vx = 0;
                    e->timer = 5.5f;
                    play_spawn_fx(FX_SCORE, e->x, e->y - 12, 0, -24, P_ORANGE, 0.75f, "CONED!");
                }
                if (W.is_mp_run) mp_send_enemy_act((uint8_t)i, 1, e->x);
            } else {
                hurt_player(p, false);
            }
        }
    }
}

/* ------------------------------------------------------------------ Items, Orbs, Platforms, 2P Contact */

static void step_items(float dt)
{
    player_t *p = &W.p[0];
    float ph = player_h(p);

    for (int i = 0; i < MAX_ITEMS; i++) {
        item_t *it = &W.items[i];
        if (!it->used) continue;

        if (it->emerge_t > 0.0f) {
            it->emerge_t -= dt;
            it->y -= 30.0f * dt;
            continue;
        }
        if (it->type == IT_LOOSE_WATT) {
            it->life -= dt;
            if (it->life <= 0.0f) { it->used = false; continue; }
        }
        if (it->type != IT_VS_CORE && it->type != IT_COOLANT) {
            float prev_y = it->y;
            it->x += it->vx * dt;
            it->vy = fminf(MAX_FALL, it->vy + GRAV * dt);
            it->y += it->vy * dt;
            int tx = clampi((int)(it->x / TILE_SZ), 0, W.lvl_w - 1);
            int ty = clampi((int)(it->y / TILE_SZ), 0, LEVEL_H - 1);
            uint8_t ft = level_get(tx, ty);
            if (it->vy >= 0 && (level_is_solid(ft) || (level_is_oneway(ft) && prev_y <= ty * TILE_SZ + 3.0f))) {
                it->y = (float)(ty * TILE_SZ);
                it->vy = (it->type == IT_REACTOR) ? -125.0f : (it->type == IT_LOOSE_WATT ? -65.0f : 0.0f);
            }
            int stx = clampi((int)((it->x + (it->vx >= 0 ? 4.5f : -4.5f)) / TILE_SZ), 0, W.lvl_w - 1);
            int mty = clampi((int)((it->y - 4.0f) / TILE_SZ), 0, LEVEL_H - 1);
            if (level_is_solid(level_get(stx, mty))) it->vx = -it->vx;
            if (it->y > (LEVEL_H + 2) * TILE_SZ) { it->used = false; continue; }
        }

        if (!p->dead && !p->pod && fabsf(p->x - it->x) < PW + 6.0f && p->y > it->y - 10.0f && p->y - ph < it->y) {
            uint8_t t = it->type;
            it->used = false;
            if (t == IT_WAFER) {
                if (p->power < POW_OVER) p->power = POW_OVER;
                add_score(p, 1000);
                game_sfx(SFX_POWERUP);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_GREEN, 0.9f, "RTX-9090!");
            } else if (t == IT_COOLANT) {
                p->power = POW_CRYO;
                add_score(p, 1000);
                game_sfx(SFX_POWERUP);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_CYAN, 0.9f, "CRYO GPU!");
            } else if (t == IT_REACTOR) {
                p->reactor_t = 10.0f;
                add_score(p, 1000);
                game_sfx(SFX_REACTOR);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_GOLD, 0.95f, "100GW NUKE!");
            } else if (t == IT_1UP) {
                if (p->lives < 9) p->lives++;
                game_sfx(SFX_1UP);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -24, P_GREEN, 0.9f, "1UP!");
            } else if (t == IT_LOOSE_WATT) {
                add_watt(p, 1);
                add_score(p, 50);
                game_sfx(SFX_WATT);
            } else if (t == IT_VS_CORE) {
                p->cores++;
                add_score(p, 1000);
                game_sfx(SFX_LETTER);
                play_spawn_fx(FX_SCORE, p->x, p->y - 16, 0, -26, P_GOLD, 0.9f, "GW CORE!");
                W.vs_core_cd = 1.6f;
                if (W.is_mp_run) mp_send_goal(2, (int16_t)p->cores, W.stage_t);
                if (p->cores >= VS_WIN_CORES && W.pphase == PLAY_ACTIVE) {
                    finish_stage(true, 1, "5 GIGAWATT CORES!");
                }
            }
        }
    }
}

static void step_orbs(float dt)
{
    player_t *p = &W.p[0];
    float ph = player_h(p);

    for (int i = 0; i < MAX_ORBS; i++) {
        orb_t *o = &W.orbs[i];
        if (!o->used) continue;
        o->life -= dt;
        if (o->life <= 0.0f) { o->used = false; continue; }

        o->x += o->vx * dt;
        if (o->owner != 2) o->vy = fminf(180.0f, o->vy + GRAV * 0.8f * dt);
        o->y += o->vy * dt;

        int tx = clampi((int)(o->x / TILE_SZ), 0, W.lvl_w - 1);
        int ty = clampi((int)(o->y / TILE_SZ), 0, LEVEL_H - 1);
        uint8_t t = level_get(tx, ty);
        if (o->owner != 2 && (level_is_solid(t) || level_is_oneway(t))) {
            if (o->vy > 0 && o->bounces < 4) {
                o->y = (float)(ty * TILE_SZ) - 1.0f;
                o->vy = -105.0f;
                o->bounces++;
            } else {
                play_spawn_fx(FX_POP, o->x, o->y, 0, 0, P_CYAN, 0.22f, NULL);
                o->used = false;
                continue;
            }
        }

        if (o->owner == 2) {
            /* Grid Titan Plasma Arc hits player */
            if (!p->dead && !p->pod && fabsf(p->x - o->x) < 7.0f && fabsf((p->y - ph * 0.5f) - o->y) < 8.0f) {
                o->used = false;
                hurt_player(p, false);
            }
            continue;
        }

        /* Player Cryo Orbs freeze enemies, barrels, AND damage Grid Titan! */
        for (int j = 0; j < W.nenemies; j++) {
            enemy_t *e = &W.enemies[j];
            if (!e->used || e->state == EST_FLIPPED || e->state == EST_SQUISHED ||
                e->type == EN_ARC || e->type == EN_SURGE) continue;
            float eh = (e->type == EN_TITAN) ? 18.0f : 11.0f;
            float er = (e->type == EN_TITAN) ? 11.0f : 7.0f;
            if (fabsf(o->x - e->x) < er && o->y > e->y - eh && o->y < e->y + 2.0f) {
                o->used = false;
                play_spawn_fx(FX_POP, o->x, o->y, 0, 0, P_CYAN, 0.28f, NULL);
                if (e->type == EN_TITAN) {
                    if (e->hp > 1) {
                        e->hp--;
                        W.shake_t = 0.2f;
                        game_sfx(SFX_STOMP);
                        play_spawn_fx(FX_SCORE, e->x, e->y - 18, 0, -24, P_CYAN, 0.65f, "COOLED!");
                    } else {
                        e->used = false;
                        W.alice_saved = true;
                        add_score(p, 5000);
                        game_sfx(SFX_BREAKER);
                        game_unlock_jensen("ALICE");
                        if (W.is_mp_run) mp_send_goal(1, 5000, W.stage_t);
                        finish_stage(true, 1, "ALICE RESCUED!");
                    }
                } else {
                    e->state = EST_FLIPPED;
                    e->vx = o->vx * 0.25f;
                    e->vy = -115.0f;
                    if (o->owner == 0) {
                        add_score(p, 200);
                        if (W.is_mp_run) mp_send_enemy_act((uint8_t)j, 4, e->x);
                    }
                    game_sfx(SFX_KICK);
                }
                break;
            }
        }

        /* In VS Grid Clash, our Cryo Orb bonks the rival! */
        if (o->used && o->owner == 0 && W.is_mp_run && W.mp_mode == MPMODE_VS && W.p[1].used && !W.p[1].dead) {
            if (fabsf(o->x - W.p[1].x) < 8.0f && fabsf(o->y - (W.p[1].y - 7.0f)) < 9.0f) {
                o->used = false;
                play_spawn_fx(FX_POP, o->x, o->y, 0, 0, P_CYAN, 0.3f, NULL);
                mp_send_bonk(1, o->vx * 0.55f, -95.0f);
                game_sfx(SFX_KICK);
            }
        }
    }
}

static void step_plats_and_fx(float dt)
{
    for (int i = 0; i < W.nplats; i++) {
        mplat_t *m = &W.plats[i];
        if (!m->used) continue;
        float ox = m->x, oy = m->y;
        m->phase += dt * m->speed;
        float u = 0.5f - 0.5f * cosf(m->phase * 2.0f);
        m->x = m->x0 + (m->x1 - m->x0) * u;
        m->y = m->y0 + (m->y1 - m->y0) * u;
        m->dx = m->x - ox;
        m->dy = m->y - oy;
    }

    for (int i = 0; i < MAX_BUMPS; i++) {
        if (!W.bumps[i].used) continue;
        W.bumps[i].t += dt;
        if (W.bumps[i].t >= 0.16f) W.bumps[i].used = false;
    }

    for (int i = 0; i < MAX_FX; i++) {
        fx_t *f = &W.fx[i];
        if (!f->used) continue;
        f->t += dt;
        if (f->t >= f->len) { f->used = false; continue; }
        f->x += f->vx * dt;
        f->y += f->vy * dt;
        if (f->kind == FX_DEBRIS || f->kind == FX_WATT_POP) f->vy += 280.0f * dt;
    }
}

static void step_peer_interactions(void)
{
    if (!W.is_mp_run || !W.p[1].used || !W.mp.peer_valid) return;
    player_t *p0 = &W.p[0];
    player_t *p1 = &W.p[1];
    if (p0->dead || p0->pod || p1->dead) return;

    /* Rescue partner's Drone Pod in Co-Op! */
    if (p1->pod && fabsf(p0->x - p1->x) < 13.0f && fabsf(p0->y - p1->y) < 16.0f) {
        p1->pod = false;
        mp_send_pod_pop(p0->x, p0->y - 6.0f);
        game_sfx(SFX_POD);
        play_spawn_fx(FX_SCORE, p1->x, p1->y - 14, 0, -24, P_CYAN, 0.8f, "SAVED!");
        return;
    }

    /* Head-Bounce (Co-Op) or Rival Stomp (VS Grid Clash) */
    if (p0->vy > 15.0f && fabsf(p0->x - p1->x) < 9.0f &&
        p0->y > p1->y - 16.0f && p0->y < p1->y - 4.0f) {
        p0->vy = -152.0f;
        p0->grounded = false;
        game_sfx(SFX_STOMP);
        if (W.mp_mode == MPMODE_COOP) {
            mp_send_bonk(0, 0, -140.0f);
            play_spawn_fx(FX_SCORE, p0->x, p0->y - 14, 0, -24, P_CYAN, 0.65f, "TEAM UP!");
        } else if (W.mp_mode == MPMODE_VS) {
            mp_send_bonk(1, (p1->x >= p0->x ? 75.0f : -75.0f), -105.0f);
            add_score(p0, 300);
            play_spawn_fx(FX_SCORE, p0->x, p0->y - 14, 0, -24, P_GOLD, 0.7f, "STOMP!");
        }
    }
}

void play_step(float dt)
{
    W.stage_t += dt;
    if (W.shake_t > 0.0f) { W.shake_t -= dt; if (W.shake_t < 0) W.shake_t = 0; }
    if (W.hint_t > 0.0f) W.hint_t -= dt;

    step_plats_and_fx(dt);

    if (W.pphase == PLAY_BEACON_SLIDE) {
        player_t *p = &W.p[0];
        if (p->y < 110.0f) {
            p->y += 75.0f * dt;
            W.beacon_y = p->y;
        } else {
            finish_stage(true, 1, W.is_mp_run ? "BEACON ONLINE!" : "ALICE IN NEXT GRID!");
        }
        return;
    }

    if (W.pphase == PLAY_BREAKER_DROP) {
        W.bridge_t += dt;
        if (W.bridge_t >= 0.08f && W.bridge_cut >= 105) {
            W.bridge_t = 0.0f;
            level_set(W.bridge_cut, 11, T_EMPTY);
            play_spawn_fx(FX_DEBRIS, (W.bridge_cut + 0.5f) * TILE_SZ, 115, 0, -35, P_GIRDER, 0.5f, NULL);
            W.bridge_cut--;
        }
        step_enemies(dt);
        if (W.bridge_cut < 105 && W.bridge_t >= 0.75f) {
            W.alice_saved = true;
            game_unlock_jensen("ALICE");
            finish_stage(true, 1, "ALICE RESCUED!");
        }
        return;
    }

    if (W.pphase != PLAY_ACTIVE) return;

    /* Countdown Timer */
    if (W.time_left > 0.0f) {
        W.time_left -= dt;
        if (W.time_left <= 0.0f) {
            W.time_left = 0.0f;
            if (W.stage == STAGE_ARENA) {
                uint8_t win = (W.p[0].cores > W.p[1].cores) ? 1 :
                              (W.p[0].cores < W.p[1].cores) ? 2 :
                              (W.p[0].score >= W.p[1].score ? 1 : 2);
                finish_stage(win == 1, win, "TIME UP!");
                return;
            } else {
                hurt_player(&W.p[0], true);
            }
        }
    }

    /* VS Grid Clash Golden Core Spawner + Periodic Donkey Kong Barrels! */
    if (W.stage == STAGE_ARENA) {
        bool has_core = false;
        for (int i = 0; i < MAX_ITEMS; i++) {
            if (W.items[i].used && W.items[i].type == IT_VS_CORE) { has_core = true; break; }
        }
        if (!has_core) {
            W.vs_core_cd -= dt;
            if (W.vs_core_cd <= 0.0f) spawn_vs_core();
        }
        W.barrel_spawner_t -= dt;
        if (W.barrel_spawner_t <= 0.0f) {
            W.barrel_spawner_t = 5.5f;
            play_spawn_barrel(235.0f, 58.0f, (wrand() & 1) ? 1 : -1);
        }
    } else if (W.stage == STAGE_STARBASE) {
        W.barrel_spawner_t -= dt;
        if (W.barrel_spawner_t <= 0.0f) {
            W.barrel_spawner_t = 6.5f;
            if (W.cam_x < 450.0f) play_spawn_barrel(315.0f, 48.0f, -1);
        }
    }

    step_player(&W.p[0], dt);
    step_enemies(dt);
    step_items(dt);
    step_orbs(dt);
    step_peer_interactions();

    /* Smooth look-ahead camera */
    float desired = W.p[0].x - (W.stage == STAGE_ARENA ? 77.0f : (52.0f - (float)W.p[0].dir * 10.0f));
    float max_cam = (float)(W.lvl_w * TILE_SZ - LW);
    if (max_cam < 0.0f) max_cam = 0.0f;
    desired = clampf(desired, 0.0f, max_cam);
    W.cam_x += (desired - W.cam_x) * fminf(1.0f, dt * 8.5f);
    W.cam_x = clampf(W.cam_x, 0.0f, max_cam);
}
