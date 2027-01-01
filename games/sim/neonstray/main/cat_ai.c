// NEON STRAY — Autonomous Multi-Cat Social Ecosystem & Seamless Player Voice Command Override.
// All 4 NPC cats roam the 3D multi-level alley, jump across crates/AC units/rooftops, bat cans off ledges,
// nap, groom, scratch, AND socialize automatically with each other AND with Rusty — UNLESS you speak a
// command (or tap) to tell Rusty exactly what to do!
#include "cat.h"
#include "game_int.h"
#include "gfx.h"

#include <math.h>
#include <stdio.h>

static uint32_t s_rng = 0x57A199C1u;

static uint32_t xrng(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static float frand01(void) { return (float)(xrng() & 0xFFFFu) / 65535.0f; }

static sfx_t meow_sfx_for_cat(uint8_t id)
{
    if (id < 5) return (sfx_t)(SFX_MEOW_RUSTY + id);
    return SFX_MEOW_RUSTY;
}

static void release_spot(cat_t *c, alley_world_t *w)
{
    if (c->spot_idx >= 0 && c->spot_idx < w->nspots) {
        if (w->spots[c->spot_idx].occupant == (int8_t)c->id) w->spots[c->spot_idx].occupant = -1;
    }
    c->spot_idx = -1;
}

static void cat_do_meow(cat_t cats[CAT_COUNT], int idx, int *stat_meows)
{
    cat_t *c = &cats[idx];
    c->meow_t = 0.72f;
    c->mood = fminf(1.0f, c->mood + 0.12f);
    if (c->act == CAT_ACT_IDLE || c->act == CAT_ACT_SIT) {
        c->act = CAT_ACT_MEOW;
        c->act_t = 0.0f;
        c->act_dur = 0.70f;
    }
    plat_sfx(meow_sfx_for_cat(c->id));
    ns_spawn_fx(FX_MEOW_RING, c->x, c->y, c->z + 0.45f,
                c->is_player ? rgb565(72, 236, 255) : rgb565(255, 198, 92));
    if (c->is_player && stat_meows) (*stat_meows)++;

    /* Nearby NPC cats perk ears, turn their heads toward the meow, and friendly ones meow back or trot over! */
    for (int i = 0; i < CAT_COUNT; i++) {
        if (i == idx) continue;
        cat_t *o = &cats[i];
        float dx = c->x - o->x, dy = c->y - o->y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d < 6.5f) {
            o->look_x = c->x; o->look_y = c->y; o->look_z = c->z + 0.35f;
            o->has_look = true;
            if (!o->is_player && o->act != CAT_ACT_JUMP && o->act != CAT_ACT_SLEEP) {
                /* Social cats answer back and wander over to greet! */
                if ((o->personality == 3 || (xrng() & 1)) && d > 1.2f && o->social_cd <= 0.0f) {
                    o->social_target = (int8_t)idx;
                    o->has_goal = true;
                    o->goal_x = c->x;
                    o->goal_y = c->y;
                    o->goal_z = c->z;
                    o->want_speed = 1.25f;
                    o->act = CAT_ACT_MOVE;
                    o->act_t = 0.0f;
                    o->meow_t = 0.50f;
                }
            }
        }
    }
}

static int find_nearest_cat(const cat_t cats[CAT_COUNT], int self_idx, float *dist_out)
{
    int best = -1;
    float best_d = 1e9f;
    for (int i = 0; i < CAT_COUNT; i++) {
        if (i == self_idx) continue;
        float dx = cats[i].x - cats[self_idx].x;
        float dy = cats[i].y - cats[self_idx].y;
        float dz = cats[i].z - cats[self_idx].z;
        float d = sqrtf(dx * dx + dy * dy + dz * dz * 1.6f);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (dist_out) *dist_out = best_d;
    return best;
}

static void pick_random_roam_goal(cat_t *c, const alley_world_t *w)
{
    /* Try up to 10 random walkable tiles on same or adjacent height */
    for (int tries = 0; tries < 10; tries++) {
        int tx = 1 + (int)(xrng() % (WORLD_W - 2));
        int ty = 1 + (int)(xrng() % (WORLD_H - 2));
        if (!world_is_walkable_tile(w, tx, ty)) continue;
        float tz = w->cells[ty][tx].z;
        if (fabsf(tz - c->z) > 0.35f) continue;
        float gx = (float)tx + 0.3f + frand01() * 0.4f;
        float gy = (float)ty + 0.3f + frand01() * 0.4f;
        float d = sqrtf((gx - c->x) * (gx - c->x) + (gy - c->y) * (gy - c->y));
        if (d < 1.2f || d > 6.5f) continue;
        c->has_goal = true;
        c->goal_x = gx; c->goal_y = gy; c->goal_z = tz;
        c->want_speed = 0.85f + frand01() * 0.65f;
        c->gait = CAT_GAIT_WALK;
        c->act = CAT_ACT_MOVE;
        c->act_t = 0.0f;
        return;
    }
    /* On a small elevated AC unit / crate with few same-level tiles -> gracefully jump to an adjacent ledge! */
    float jx, jy, jz;
    if (world_find_jump_target(w, c->x, c->y, c->z, cosf(c->yaw), sinf(c->yaw), 0, &jx, &jy, &jz)) {
        cat_start_jump(c, jx, jy, jz);
    }
}

/* Autonomous feline behavior for NPCs (and for Rusty when in AUTO mode!) */
static void run_auto_decision(cat_t cats[CAT_COUNT], int idx, alley_world_t *w,
                              int *stat_meows, int *stat_jumps, int *stat_bottles, int *stat_friends)
{
    cat_t *c = &cats[idx];
    release_spot(c, w);
    c->social_target = -1;
    c->bottle_idx = -1;
    c->walk_dir_hold = false;

    /* 1. Nearby bottle on same ledge? Mischievous cats LOVE batting cans off ledges! */
    int bi = world_find_near_bottle(w, c->x, c->y, c->z, 1.4f);
    if (bi >= 0 && !w->bottles[bi].knocked && (c->personality == 0 || (xrng() % 3 == 0))) {
        c->yaw = atan2f(w->bottles[bi].y - c->y, w->bottles[bi].x - c->x);
        c->act = CAT_ACT_POUNCE;
        c->act_t = 0.0f;
        c->act_dur = 0.95f;
        c->bottle_idx = (int8_t)bi;
        c->ai_think_t = 1.6f;
        return;
    }

    /* 2. Check automatic social interaction with another nearby cat! */
    float near_d = 99.0f;
    int near_i = find_nearest_cat(cats, idx, &near_d);
    if (near_i >= 0 && c->social_cd <= 0.0f && near_d < 4.5f) {
        cat_t *other = &cats[near_i];
        /* Respect player cat if user is actively commanding Rusty! */
        bool can_social = (!other->is_player || !other->cmd_active) &&
                          other->act != CAT_ACT_JUMP && other->act != CAT_ACT_SLEEP;
        if (can_social && (c->personality == 3 || (xrng() % 3 == 0))) {
            if (near_d < 1.15f && fabsf(other->z - c->z) <= 0.35f) {
                /* Close enough: nose-boop & affectionate cheek-bunt nuzzle! */
                c->act = CAT_ACT_NUZZLE;
                c->act_t = 0.0f;
                c->act_dur = 2.4f;
                c->yaw = atan2f(other->y - c->y, other->x - c->x);
                c->look_x = other->x; c->look_y = other->y; c->look_z = other->z + 0.35f;
                c->has_look = true;
                c->mood = 1.0f;
                c->heart_t = 2.2f;
                c->social_cd = 9.0f;

                other->act = CAT_ACT_NUZZLE;
                other->act_t = 0.0f;
                other->act_dur = 2.4f;
                other->yaw = atan2f(c->y - other->y, c->x - other->x);
                other->look_x = c->x; other->look_y = c->y; other->look_z = c->z + 0.35f;
                other->has_look = true;
                other->mood = 1.0f;
                other->heart_t = 2.2f;
                other->social_cd = 9.0f;

                plat_sfx(SFX_CHIRP);
                ns_spawn_fx(FX_HEART, (c->x + other->x) * 0.5f, (c->y + other->y) * 0.5f,
                            c->z + 0.65f, rgb565(255, 108, 178));
                if ((c->is_player || other->is_player) && stat_friends) (*stat_friends)++;
                c->ai_think_t = 2.8f;
                return;
            } else if (fabsf(other->z - c->z) <= 0.35f) {
                /* Trot over to greet or start a playful chase! */
                c->social_target = (int8_t)near_i;
                c->has_goal = true;
                c->goal_x = other->x;
                c->goal_y = other->y;
                c->goal_z = other->z;
                c->want_speed = (c->personality == 1) ? 2.15f : 1.15f;
                c->gait = (c->personality == 1) ? CAT_GAIT_TROT : CAT_GAIT_WALK;
                c->act = CAT_ACT_MOVE;
                c->act_t = 0.0f;
                c->ai_think_t = 3.5f;
                return;
            }
        }
    }

    /* 3. Weighted feline activity roll based on personality! */
    uint32_t roll = xrng() % 100;
    float jx, jy, jz;
    int sidx = -1;

    if (roll < 26 && world_find_jump_target(w, c->x, c->y, c->z, cosf(c->yaw), sinf(c->yaw),
                                            (c->z > 2.2f && (xrng() & 1)) ? -1 : 0, &jx, &jy, &jz)) {
        /* Graceful Stray 3D ledge jump! */
        cat_start_jump(c, jx, jy, jz);
        plat_sfx(SFX_JUMP);
        if (c->is_player && stat_jumps) (*stat_jumps)++;
        c->ai_think_t = 2.2f + frand01() * 1.8f;
    } else if (roll < 42 && (c->personality == 2 || roll < 34) &&
               world_find_nearest_spot(w, SPOT_SLEEP, c->x, c->y, c->id, &jx, &jy, &jz, &sidx) &&
               fabsf(jz - c->z) <= 0.35f) {
        c->spot_idx = (int8_t)sidx;
        w->spots[sidx].occupant = (int8_t)c->id;
        c->has_goal = true;
        c->goal_x = jx; c->goal_y = jy; c->goal_z = jz;
        c->want_speed = 0.90f;
        c->act = CAT_ACT_MOVE;
        c->act_t = 0.0f;
        c->ai_think_t = 6.0f;
    } else if (roll < 54) {
        c->act = CAT_ACT_GROOM;
        c->act_t = 0.0f;
        c->act_dur = 3.2f + frand01() * 2.2f;
        c->ai_think_t = c->act_dur + 0.5f;
    } else if (roll < 64) {
        c->act = CAT_ACT_STRETCH;
        c->act_t = 0.0f;
        c->act_dur = 1.9f;
        c->ai_think_t = 2.4f;
    } else if (roll < 72) {
        c->act = CAT_ACT_SIT;
        c->act_t = 0.0f;
        c->act_dur = 2.6f + frand01() * 2.0f;
        c->ai_think_t = c->act_dur + 0.5f;
    } else if (roll < 78) {
        cat_do_meow(cats, idx, stat_meows);
        c->ai_think_t = 2.2f;
    } else if (roll < 84 && c->personality == 1) {
        /* Playful zoomie sprint! */
        pick_random_roam_goal(c, w);
        c->want_speed = 2.35f;
        c->gait = CAT_GAIT_GALLOP;
        c->ai_think_t = 3.2f;
    } else {
        pick_random_roam_goal(c, w);
        c->ai_think_t = 2.5f + frand01() * 2.5f;
    }
    (void)stat_bottles;
}

void cat_ai_tick_all(cat_t cats[CAT_COUNT], alley_world_t *w, float dt,
                     int *stat_meows, int *stat_jumps, int *stat_bottles, int *stat_friends)
{
    for (int i = 0; i < CAT_COUNT; i++) {
        cat_t *c = &cats[i];
        if (c->social_cd > 0.0f) c->social_cd = fmaxf(0.0f, c->social_cd - dt);

        /* Player cat returns seamlessly to AUTO social ecosystem after 14s idle post-command */
        if (c->is_player && c->cmd_active) {
            bool busy = (c->act == CAT_ACT_MOVE || c->act == CAT_ACT_JUMP ||
                         c->act == CAT_ACT_POUNCE || c->act == CAT_ACT_MEOW ||
                         c->act == CAT_ACT_STRETCH || c->act == CAT_ACT_NUZZLE ||
                         c->act == CAT_ACT_SCRATCH);
            if (!busy && !c->has_goal && !c->walk_dir_hold) {
                c->cmd_idle_t -= dt;
                if (c->cmd_idle_t <= 0.0f) {
                    c->cmd_active = false;
                    c->ai_think_t = 1.0f;
                }
            }
        }

        /* Handle timed actions completion & mid-action effects */
        if (c->act == CAT_ACT_POUNCE) {
            if (c->bottle_idx >= 0 && c->act_t >= 0.62f) {
                world_bat_bottle(w, c->bottle_idx, cosf(c->yaw), sinf(c->yaw));
                plat_sfx(SFX_CLATTER);
                ns_spawn_fx(FX_SPARK, w->bottles[c->bottle_idx].x, w->bottles[c->bottle_idx].y,
                            w->bottles[c->bottle_idx].z + 0.15f, rgb565(255, 224, 90));
                if (c->is_player && stat_bottles) (*stat_bottles)++;
                c->bottle_idx = -1;
            }
            if (c->act_t >= c->act_dur) {
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            }
        } else if (c->act == CAT_ACT_SCRATCH) {
            if (fmodf(c->act_t, 0.36f) < dt) {
                plat_sfx(SFX_SCRATCH);
                ns_spawn_fx(FX_SPARK, c->x + cosf(c->yaw) * 0.35f, c->y + sinf(c->yaw) * 0.35f,
                            c->z + 0.08f, rgb565(255, 190, 96));
            }
            if (c->act_t >= c->act_dur) {
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            }
        } else if (c->act == CAT_ACT_SLEEP) {
            if (fmodf(c->act_t, 1.85f) < dt) {
                ns_spawn_fx(FX_ZZZ, c->x, c->y, c->z + 0.35f, rgb565(132, 226, 255));
                if (c->is_player) plat_sfx(SFX_PURR);
            }
            if (!c->cmd_active && c->act_t >= c->act_dur) {
                /* Wake up naturally with a big cat stretch! */
                c->act = CAT_ACT_STRETCH;
                c->act_t = 0.0f;
                c->act_dur = 1.8f;
                release_spot(c, w);
            }
        } else if (c->act == CAT_ACT_GROOM || c->act == CAT_ACT_STRETCH ||
                   c->act == CAT_ACT_SIT || c->act == CAT_ACT_MEOW || c->act == CAT_ACT_NUZZLE) {
            if (c->act == CAT_ACT_NUZZLE && fmodf(c->act_t, 0.9f) < dt) {
                ns_spawn_fx(FX_HEART, c->x, c->y, c->z + 0.60f, rgb565(255, 112, 182));
            }
            if ((!c->cmd_active || c->act != CAT_ACT_SIT) && c->act_dur > 0.0f && c->act_t >= c->act_dur) {
                c->act = CAT_ACT_IDLE;
                c->act_t = 0.0f;
            }
        }

        /* Arrival at a social partner, sleep box, scratch rug, or knockable bottle! */
        if (c->social_target >= 0 && c->social_target < CAT_COUNT) {
            cat_t *other = &cats[c->social_target];
            float d = sqrtf((other->x - c->x) * (other->x - c->x) + (other->y - c->y) * (other->y - c->y));
            if (d < 1.05f && fabsf(other->z - c->z) <= 0.35f) {
                c->has_goal = false;
                c->social_target = -1;
                c->act = CAT_ACT_NUZZLE;
                c->act_t = 0.0f;
                c->act_dur = 2.4f;
                c->yaw = atan2f(other->y - c->y, other->x - c->x);
                c->heart_t = 2.2f;
                c->social_cd = 8.0f;
                if (!other->is_player || !other->cmd_active) {
                    other->act = CAT_ACT_NUZZLE;
                    other->act_t = 0.0f;
                    other->act_dur = 2.4f;
                    other->yaw = atan2f(c->y - other->y, c->x - other->x);
                    other->heart_t = 2.2f;
                }
                plat_sfx(SFX_CHIRP);
                ns_spawn_fx(FX_HEART, (c->x + other->x) * 0.5f, (c->y + other->y) * 0.5f,
                            c->z + 0.65f, rgb565(255, 108, 178));
                if ((c->is_player || other->is_player) && stat_friends) (*stat_friends)++;
            } else if (c->act == CAT_ACT_MOVE) {
                c->goal_x = other->x;
                c->goal_y = other->y;
                c->goal_z = other->z;
            }
        } else if (c->bottle_idx >= 0 && c->act == CAT_ACT_MOVE) {
            const bottle_t *b = &w->bottles[c->bottle_idx];
            float d = sqrtf((b->x - c->x) * (b->x - c->x) + (b->y - c->y) * (b->y - c->y));
            if (d < 0.90f && fabsf(b->z - c->z) <= 0.45f) {
                c->has_goal = false;
                c->yaw = atan2f(b->y - c->y, b->x - c->x);
                c->act = CAT_ACT_POUNCE;
                c->act_t = 0.0f;
                c->act_dur = 0.95f;
            }
        } else if (c->spot_idx >= 0 && c->act == CAT_ACT_IDLE) {
            const world_spot_t *sp = &w->spots[c->spot_idx];
            float d = sqrtf((sp->x - c->x) * (sp->x - c->x) + (sp->y - c->y) * (sp->y - c->y));
            if (d < 0.55f) {
                if (sp->kind == SPOT_SLEEP) {
                    c->act = CAT_ACT_SLEEP;
                    c->act_t = 0.0f;
                    c->act_dur = 9.0f + frand01() * 5.0f;
                    if (c->is_player) plat_sfx(SFX_PURR);
                } else if (sp->kind == SPOT_SCRATCH) {
                    c->act = CAT_ACT_SCRATCH;
                    c->act_t = 0.0f;
                    c->act_dur = 2.6f;
                }
            }
        }

        /* Trigger next autonomous AI decision when idle (NPCs always; Rusty when in AUTO mode!) */
        bool is_auto = (!c->is_player) || (!c->cmd_active);
        if (is_auto && c->act == CAT_ACT_IDLE) {
            c->ai_think_t -= dt;
            if (c->ai_think_t <= 0.0f) {
                run_auto_decision(cats, i, w, stat_meows, stat_jumps, stat_bottles, stat_friends);
            }
        }

        /* Run 3D biomechanical rig & locomotion physics */
        bool step = false, land = false;
        cat_rig_update(c, w, dt, &step, &land);
        if (step && c->is_player) plat_sfx(SFX_PAW);
        if (land) {
            if (c->is_player) plat_sfx(SFX_LAND);
            ns_spawn_fx(FX_DUST, c->x, c->y, c->z + 0.05f, rgb565(170, 186, 210));
        }

        /* Gentle soft cat-to-cat personal-space separation so cats never overlap like ghosts */
        for (int j = i + 1; j < CAT_COUNT; j++) {
            cat_t *b = &cats[j];
            if (c->act == CAT_ACT_JUMP || b->act == CAT_ACT_JUMP) continue;
            if (fabsf(c->z - b->z) > 0.35f) continue;
            float dx = b->x - c->x, dy = b->y - c->y;
            float d2 = dx * dx + dy * dy;
            const float min_d = 0.62f;
            if (d2 > 1e-4f && d2 < min_d * min_d) {
                float d = sqrtf(d2);
                float push = (min_d - d) * 0.35f;
                float nx = (dx / d) * push, ny = (dy / d) * push;
                if (world_can_step(w, c->z, c->x - nx, c->y - ny)) { c->x -= nx; c->y -= ny; }
                if (world_can_step(w, b->z, b->x + nx, b->y + ny)) { b->x += nx; b->y += ny; }
            }
        }
    }
}

/* Convert screen-relative isometric direction (sx, sy) into normalized world (wx, wy) vector!
 * Remember: iso_x = (wx - wy)*HW, iso_y = (wx + wy)*HH ->
 *   Screen RIGHT (+1, 0)  => (+0.707, -0.707)
 *   Screen LEFT  (-1, 0)  => (-0.707, +0.707)
 *   Screen UP    ( 0,-1)  => (-0.707, -0.707)
 *   Screen DOWN  ( 0,+1)  => (+0.707, +0.707) */
static void start_dir_walk(cat_t *r, alley_world_t *w, float wx_dir, float wy_dir, float spd, cat_gait_t gait)
{
    release_spot(r, w);
    r->social_target = -1;
    r->bottle_idx = -1;
    r->has_goal = false;
    r->walk_dir_hold = true;
    r->hold_dx = wx_dir;
    r->hold_dy = wy_dir;
    r->want_speed = spd;
    r->gait = gait;
    r->act = CAT_ACT_MOVE;
    r->act_t = 0.0f;
    r->look_x = r->x + wx_dir * 3.0f;
    r->look_y = r->y + wy_dir * 3.0f;
    r->look_z = r->z + 0.35f;
    r->has_look = true;
}

void cat_apply_voice_cmd(cat_t cats[CAT_COUNT], alley_world_t *w, int cmd_i,
                         int *stat_meows, int *stat_jumps)
{
    voice_cmd_t cmd = (voice_cmd_t)cmd_i;
    cat_t *r = &cats[0];
    if (cmd <= VCMD_NONE || cmd >= VCMD_COUNT) return;

    if (cmd == VCMD_EXPLORE) {
        r->cmd_active = false;
        r->walk_dir_hold = false;
        r->has_goal = false;
        r->ai_think_t = 0.25f;
        plat_sfx(SFX_CHIRP);
        return;
    }

    /* Take instant player command control (overriding AUTO ecosystem!) */
    r->cmd_active = true;
    r->cmd_idle_t = 14.0f;

    const float S = 0.70710678f;
    float cur_spd = (r->gait == CAT_GAIT_GALLOP) ? 2.35f
                  : (r->gait == CAT_GAIT_STALK)  ? 0.65f : 1.15f;

    switch (cmd) {
    case VCMD_LEFT:
        start_dir_walk(r, w, -S,  S, cur_spd, r->gait);
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_RIGHT:
        start_dir_walk(r, w,  S, -S, cur_spd, r->gait);
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_UP:
        start_dir_walk(r, w, -S, -S, cur_spd, r->gait);
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_DOWN:
        start_dir_walk(r, w,  S,  S, cur_spd, r->gait);
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_RUN:
        r->gait = CAT_GAIT_GALLOP;
        r->want_speed = 2.45f;
        if (r->act != CAT_ACT_MOVE) {
            start_dir_walk(r, w, cosf(r->yaw), sinf(r->yaw), 2.45f, CAT_GAIT_GALLOP);
        }
        r->mood = 1.0f;
        plat_sfx(SFX_CHIRP);
        break;
    case VCMD_WALK:
        r->gait = CAT_GAIT_STALK;
        r->want_speed = 0.68f;
        if (r->act != CAT_ACT_MOVE) {
            start_dir_walk(r, w, cosf(r->yaw), sinf(r->yaw), 0.68f, CAT_GAIT_STALK);
        }
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_STOP:
        r->walk_dir_hold = false;
        r->has_goal = false;
        r->social_target = -1;
        r->bottle_idx = -1;
        r->act = CAT_ACT_IDLE;
        r->act_t = 0.0f;
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_COME:
        /* Trot toward center street plaza facing the player! */
        release_spot(r, w);
        r->walk_dir_hold = false;
        r->has_goal = true;
        r->goal_x = 7.5f; r->goal_y = 7.5f; r->goal_z = world_height_at(w, 7.5f, 7.5f);
        r->want_speed = 1.65f;
        r->gait = CAT_GAIT_TROT;
        r->act = CAT_ACT_MOVE;
        r->act_t = 0.0f;
        cat_do_meow(cats, 0, stat_meows);
        break;
    case VCMD_JUMP_UP: {
        float jx, jy, jz;
        if (world_find_jump_target(w, r->x, r->y, r->z, cosf(r->yaw), sinf(r->yaw), +1, &jx, &jy, &jz) ||
            world_find_jump_target(w, r->x, r->y, r->z, cosf(r->yaw), sinf(r->yaw),  0, &jx, &jy, &jz)) {
            release_spot(r, w);
            r->walk_dir_hold = false;
            r->has_goal = false;
            cat_start_jump(r, jx, jy, jz);
            plat_sfx(SFX_JUMP);
            if (stat_jumps) (*stat_jumps)++;
        } else {
            /* Hop playfully in place if no higher ledge within reach! */
            cat_start_jump(r, r->x, r->y, r->z);
            plat_sfx(SFX_JUMP);
            if (stat_jumps) (*stat_jumps)++;
        }
        break;
    }
    case VCMD_JUMP_DOWN: {
        float jx, jy, jz;
        if (world_find_jump_target(w, r->x, r->y, r->z, cosf(r->yaw), sinf(r->yaw), -1, &jx, &jy, &jz)) {
            release_spot(r, w);
            r->walk_dir_hold = false;
            r->has_goal = false;
            cat_start_jump(r, jx, jy, jz);
            plat_sfx(SFX_JUMP);
            if (stat_jumps) (*stat_jumps)++;
        } else {
            cat_do_meow(cats, 0, stat_meows);
        }
        break;
    }
    case VCMD_MEOW:
        cat_do_meow(cats, 0, stat_meows);
        break;
    case VCMD_SLEEP: {
        float sx, sy, sz;
        int sidx = -1;
        r->walk_dir_hold = false;
        if (world_find_nearest_spot(w, SPOT_SLEEP, r->x, r->y, 0, &sx, &sy, &sz, &sidx) &&
            fabsf(sz - r->z) <= 0.35f &&
            ((sx - r->x) * (sx - r->x) + (sy - r->y) * (sy - r->y)) < 16.0f) {
            release_spot(r, w);
            r->spot_idx = (int8_t)sidx;
            w->spots[sidx].occupant = 0;
            r->has_goal = true;
            r->goal_x = sx; r->goal_y = sy; r->goal_z = sz;
            r->want_speed = 0.95f;
            r->gait = CAT_GAIT_WALK;
            r->act = CAT_ACT_MOVE;
            r->act_t = 0.0f;
        } else {
            /* Curl right up into a cozy purring loaf where you are! */
            r->has_goal = false;
            r->act = CAT_ACT_SLEEP;
            r->act_t = 0.0f;
            r->act_dur = 20.0f;
            plat_sfx(SFX_PURR);
        }
        break;
    }
    case VCMD_WAKE:
        release_spot(r, w);
        r->walk_dir_hold = false;
        r->has_goal = false;
        r->act = CAT_ACT_STRETCH;
        r->act_t = 0.0f;
        r->act_dur = 1.9f;
        plat_sfx(SFX_CHIRP);
        break;
    case VCMD_SIT:
        r->walk_dir_hold = false;
        r->has_goal = false;
        r->act = CAT_ACT_SIT;
        r->act_t = 0.0f;
        r->act_dur = 12.0f;
        plat_sfx(SFX_CMD_OK);
        break;
    case VCMD_GROOM:
        r->walk_dir_hold = false;
        r->has_goal = false;
        r->act = CAT_ACT_GROOM;
        r->act_t = 0.0f;
        r->act_dur = 4.2f;
        plat_sfx(SFX_PURR);
        break;
    case VCMD_PLAY: {
        r->walk_dir_hold = false;
        int bi = world_find_near_bottle(w, r->x, r->y, r->z, 5.5f);
        if (bi >= 0 && !w->bottles[bi].knocked) {
            r->bottle_idx = (int8_t)bi;
            r->has_goal = true;
            r->goal_x = w->bottles[bi].x;
            r->goal_y = w->bottles[bi].y;
            r->goal_z = w->bottles[bi].z;
            r->want_speed = 1.95f;
            r->gait = CAT_GAIT_TROT;
            r->act = CAT_ACT_MOVE;
            r->act_t = 0.0f;
            plat_sfx(SFX_CHIRP);
        } else {
            r->has_goal = false;
            r->act = CAT_ACT_POUNCE;
            r->act_t = 0.0f;
            r->act_dur = 0.95f;
            plat_sfx(SFX_CHIRP);
        }
        break;
    }
    case VCMD_SCRATCH: {
        float sx, sy, sz;
        int sidx = -1;
        r->walk_dir_hold = false;
        if (world_find_nearest_spot(w, SPOT_SCRATCH, r->x, r->y, 0, &sx, &sy, &sz, &sidx) &&
            fabsf(sz - r->z) <= 0.35f) {
            release_spot(r, w);
            r->spot_idx = (int8_t)sidx;
            w->spots[sidx].occupant = 0;
            r->has_goal = true;
            r->goal_x = sx; r->goal_y = sy; r->goal_z = sz;
            r->want_speed = 1.25f;
            r->gait = CAT_GAIT_WALK;
            r->act = CAT_ACT_MOVE;
            r->act_t = 0.0f;
        } else {
            r->has_goal = false;
            r->act = CAT_ACT_SCRATCH;
            r->act_t = 0.0f;
            r->act_dur = 2.6f;
        }
        plat_sfx(SFX_SCRATCH);
        break;
    }
    case VCMD_GREET: {
        float nd = 99.0f;
        int ni = find_nearest_cat(cats, 0, &nd);
        r->walk_dir_hold = false;
        if (ni > 0) {
            r->social_target = (int8_t)ni;
            r->has_goal = true;
            r->goal_x = cats[ni].x;
            r->goal_y = cats[ni].y;
            r->goal_z = cats[ni].z;
            r->want_speed = 1.45f;
            r->gait = CAT_GAIT_TROT;
            r->act = CAT_ACT_MOVE;
            r->act_t = 0.0f;
            plat_sfx(SFX_CHIRP);
        } else {
            cat_do_meow(cats, 0, stat_meows);
        }
        break;
    }
    case VCMD_PRAISE:
        r->mood = 1.0f;
        r->heart_t = 2.6f;
        plat_sfx(SFX_HEART);
        ns_spawn_fx(FX_HEART, r->x, r->y, r->z + 0.65f, rgb565(255, 112, 182));
        ns_spawn_fx(FX_NOTE,  r->x + 0.2f, r->y - 0.1f, r->z + 0.55f, rgb565(72, 236, 255));
        break;
    default: break;
    }
}

void cat_command_goto(cat_t cats[CAT_COUNT], alley_world_t *w, float wx, float wy, float wz,
                      int hit_cat, int hit_bottle)
{
    cat_t *r = &cats[0];
    release_spot(r, w);
    r->cmd_active = true;
    r->cmd_idle_t = 14.0f;
    r->walk_dir_hold = false;
    r->social_target = -1;
    r->bottle_idx = -1;

    if (hit_cat > 0 && hit_cat < CAT_COUNT) {
        r->social_target = (int8_t)hit_cat;
        r->has_goal = true;
        r->goal_x = cats[hit_cat].x;
        r->goal_y = cats[hit_cat].y;
        r->goal_z = cats[hit_cat].z;
        r->want_speed = 1.55f;
        r->gait = CAT_GAIT_TROT;
        r->act = CAT_ACT_MOVE;
        r->act_t = 0.0f;
        plat_sfx(SFX_CHIRP);
        return;
    }
    if (hit_bottle >= 0 && hit_bottle < w->nbottles) {
        r->bottle_idx = (int8_t)hit_bottle;
        r->has_goal = true;
        r->goal_x = w->bottles[hit_bottle].x;
        r->goal_y = w->bottles[hit_bottle].y;
        r->goal_z = w->bottles[hit_bottle].z;
        r->want_speed = 1.80f;
        r->gait = CAT_GAIT_TROT;
        r->act = CAT_ACT_MOVE;
        r->act_t = 0.0f;
        plat_sfx(SFX_TAP);
        return;
    }

    float d = sqrtf((wx - r->x) * (wx - r->x) + (wy - r->y) * (wy - r->y));
    if (fabsf(wz - r->z) > 0.40f && d <= 2.35f && (wz - r->z) <= 1.45f) {
        cat_start_jump(r, wx, wy, wz);
        plat_sfx(SFX_JUMP);
        return;
    }
    r->has_goal = true;
    r->goal_x = wx;
    r->goal_y = wy;
    r->goal_z = wz;
    r->want_speed = (d > 3.2f) ? 2.10f : 1.25f;
    r->gait = (d > 3.2f) ? CAT_GAIT_TROT : CAT_GAIT_WALK;
    r->act = CAT_ACT_MOVE;
    r->act_t = 0.0f;
    plat_sfx(SFX_TAP);
}
