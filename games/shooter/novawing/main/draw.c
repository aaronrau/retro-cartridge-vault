// NOVA WING — High-Def UV-Textured 3D Scene Submitter, Tapered Volumetric VFX & Translucent Cockpit HUD.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static struct {
    bool  blink;
    int   anim;
    bool  aim_near_ok, aim_far_ok;
    float aim_nx, aim_ny, aim_fx, aim_fy;
} D;

static void submit_scenery_and_fx(void)
{
    /* 1. UV-Textured 3D Scenery Props (Jagged Massifs, Truss Mega-Arches, Cratered Asteroids, Monoliths) */
    for (int i = 0; i < MAX_PROPS; i++) {
        const prop_t *p = &W.pr[i];
        if (!p->used) continue;
        vec3_t pos = {p->x, p->y, p->z};
        vec3_t scl = {p->sx, p->sy, p->sz};
        if (p->kind == PROP_MOUNTAIN) {
            /* Alternate yaw per mountain; Sector 2 uses DOOM ROCKRED1 molten volcanic basalt! */
            mat3_t rm = e3d_rot_euler(0.0f, (float)(i & 7) * 0.785f, 0.0f);
            uint8_t mtex = (W.stage == 2) ? TEX_VOLCANIC : 0xFF;
            e3d_submit_mesh_nonuniform(&MESH_MOUNTAIN, pos, &rm, scl, mtex, 0);
        } else if (p->kind == PROP_ARCH) {
            e3d_submit_mesh_nonuniform(&MESH_ARCH, pos, NULL, scl, 0xFF, 0);
        } else if (p->kind == PROP_ASTEROID) {
            mat3_t r = e3d_rot_euler(p->rx, p->ry, 0.0f);
            e3d_submit_mesh_nonuniform(&MESH_ASTEROID, pos, &r, scl, 0xFF, 0);
        } else {
            e3d_submit_mesh_nonuniform(&MESH_TOWER, pos, NULL, scl, 0xFF, 0);
        }
    }

    /* 2. Tumbling 3D Textured Wreckage Shards + Flying Explosion Spark Streaks */
    for (int i = 0; i < MAX_DEBRIS; i++) {
        const debris_t *d = &W.db[i];
        if (!d->used) continue;
        float sc = 1.15f * (1.0f - d->t / d->len);
        mat3_t r = e3d_rot_euler(d->rx, d->ry, 0.0f);
        e3d_submit_mesh(&MESH_DEBRIS, (vec3_t){d->x, d->y, d->z}, &r, sc, TEX_BOSS_DREAD, 0);
        vec3_t p0 = {d->x, d->y, d->z};
        vec3_t p1 = {d->x - d->vx * 0.06f, d->y - d->vy * 0.06f, d->z - d->vz * 0.06f};
        e3d_submit_spark(p0, p1, C_HUD_GOLD);
    }

    /* 3. Layered Volumetric Fireballs, Spark Rays & Crisp 1px Shockwave Rings */
    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &W.fx[i];
        if (!f->used) continue;
        float u = f->t / f->len;
        float r = f->r + (f->r_end - f->r) * u;
        if (f->kind == 0 || f->kind == 2) {
            uint8_t sh = (uint8_t)clampi((int)(15.0f * (1.0f - u * 0.50f)), 5, 15);
            e3d_submit_disc((vec3_t){f->x, f->y, f->z}, r * 0.78f, f->mat, sh, true);
            if (f->kind == 0 && u < 0.72f) {
                /* Multi-puff fiery cluster + radial incandescent spark streaks! */
                float off = r * 0.42f;
                e3d_submit_disc((vec3_t){f->x - off, f->y + off * 0.6f, f->z - 0.5f}, r * 0.45f, MAT_ORANGE, 13, true);
                e3d_submit_disc((vec3_t){f->x + off, f->y - off * 0.4f, f->z - 0.5f}, r * 0.40f, MAT_RED, 11, true);
                for (int k = 0; k < 4; k++) {
                    float a = (float)k * 1.57f + u * 2.2f + (float)(i & 3) * 0.4f;
                    vec3_t sp0 = {f->x + cosf(a) * r * 0.4f, f->y + sinf(a) * r * 0.4f, f->z};
                    vec3_t sp1 = {f->x + cosf(a) * r * 1.6f, f->y + sinf(a) * r * 1.6f, f->z};
                    e3d_submit_spark(sp0, sp1, C_HUD_GOLD);
                }
            }
        } else {
            e3d_submit_ring((vec3_t){f->x, f->y, f->z}, r, f->col);
            if (f->kind == 3) {
                e3d_submit_ring((vec3_t){f->x, f->y, f->z}, r * 0.68f, C_HUD_WHITE);
            }
        }
    }
}

static void submit_boss(void)
{
    const boss_t *b = &W.boss;
    if (!b->active) return;

    float bob_roll = sinf(b->t * 1.4f) * 0.12f;
    float spin = b->t * (b->stage == 1 ? 1.8f : 0.9f);
    uint8_t core_fl = b->flash_t > 0.0f ? E3D_FLASH : 0;

    /* Sculpted Towering Dreadnought Warship Boss Chassis (MESH_BOSS_HULL with DOOM TEKWALL/BRONZE!) */
    mat3_t rb = e3d_rot_euler(0.10f, PI_F + sinf(b->t * 0.6f) * 0.16f, bob_roll);
    uint8_t hull_tex = (b->stage == 2) ? TEX_VOLCANIC : (b->stage == 3 ? TEX_TRENCH_WALL : 0xFF);
    e3d_submit_mesh_nonuniform(&MESH_BOSS_HULL, (vec3_t){b->x, b->y + 0.8f, b->z + 3.2f}, &rb,
                               (vec3_t){8.2f, 6.4f, 6.4f}, hull_tex, core_fl);

    /* Pulsing Faceted Crystalline Reactor Core nested cleanly between Dreadnought Bow Mandibles! */
    float core_sc = 4.0f + sinf(b->t * 9.0f) * 0.30f;
    mat3_t rc = e3d_rot_euler(spin * 0.7f, spin, 0.0f);
    e3d_submit_mesh(&MESH_BOSS_CORE, (vec3_t){b->x, b->y - 0.5f, b->z - 3.6f}, &rc, core_sc, 0xFF, core_fl);
    e3d_submit_disc((vec3_t){b->x, b->y - 0.5f, b->z - 6.0f}, 1.8f + sinf(b->t * 11.0f) * 0.30f,
                    b->stage == 3 ? MAT_CYAN : MAT_FIRE, 15, true);

    /* Twin Sculpted Articulated Destructible Armored Wing Turrets (tucked tightly onto hull flanks!) */
    for (int w = 0; w < 2; w++) {
        if (b->wing_hp[w] <= 0.0f) continue;
        float sgn = w ? 1.0f : -1.0f;
        float wx = b->x + sgn * 11.8f;
        float wy = b->y + sinf(b->t * 2.1f + w * PI_F) * 0.9f;
        mat3_t rw = e3d_rot_euler(0.08f, PI_F, bob_roll + sgn * 0.16f);
        uint8_t wfl = b->wing_flash[w] > 0.0f ? E3D_FLASH : 0;
        e3d_submit_mesh(&MESH_BOSS_WING, (vec3_t){wx, wy, b->z - 0.6f}, &rw, 4.6f, 0xFF, wfl);
    }

    /* Orbiting Etched Golden/Cyan Warp Shield Ring on Titan Core & Omega Citadel! */
    if (b->stage == 1 || b->stage == 3) {
        mat3_t rr = e3d_rot_euler(0.45f * sinf(b->t), b->t * 1.5f, b->t * 1.1f);
        e3d_submit_mesh(&MESH_RING, (vec3_t){b->x, b->y, b->z - 2.0f}, &rr, 6.8f,
                        b->stage == 3 ? TEX_CANOPY : 0xFF, 0);
    }
}

void draw_prepare(void)
{
    D.blink = ((int)(W.t * 4.0f) & 1) == 0;
    D.anim  = (int)(W.t * 16.0f);

    const stage_spec_t *st = &STAGES[W.stage % STAGE_COUNT];
    e3d_cam_t cam = {0};
    cam.stage_theme = W.stage;
    cam.ground_y = st->ground_y;
    cam.scroll_z = W.scroll_z;
    cam.time = W.t;
    cam.fog_start = 155.0f;
    cam.fog_end   = 360.0f;
    /* Crisp upper-left-front 3-point key sunlight so textured hulls & cliffs pop with Gouraud + specular! */
    cam.sun_x = -0.40f; cam.sun_y = 0.66f; cam.sun_z = -0.64f;

    if (W.mode == MODE_TITLE || W.mode == MODE_STAGE) {
        cam.x = sinf(W.t * 0.45f) * 2.0f;
        cam.y = 2.6f + cosf(W.t * 0.55f) * 0.4f;
        cam.z = 0.0f;
        cam.pitch = -0.07f;
        cam.yaw   = 0.0f;
        cam.roll  = sinf(W.t * 0.45f) * 0.05f;
        cam.fov_scale = 166.0f;
        e3d_begin_frame(&cam);

        for (int i = 0; i < MAX_PROPS; i++) {
            const prop_t *p = &W.pr[i];
            if (!p->used || p->kind == PROP_ARCH) continue;
            vec3_t pos = {p->x, p->y, p->z};
            vec3_t scl = {p->sx, p->sy, p->sz};
            if (p->kind == PROP_MOUNTAIN) {
                mat3_t rm = e3d_rot_euler(0.0f, (float)(i & 7) * 0.785f, 0.0f);
                uint8_t mtex = (W.stage == 2) ? TEX_VOLCANIC : 0xFF;
                e3d_submit_mesh_nonuniform(&MESH_MOUNTAIN, pos, &rm, scl, mtex, 0);
            } else if (p->kind == PROP_ASTEROID) {
                mat3_t r = e3d_rot_euler(p->rx, p->ry, 0.0f);
                e3d_submit_mesh_nonuniform(&MESH_ASTEROID, pos, &r, scl, 0xFF, 0);
            } else {
                e3d_submit_mesh_nonuniform(&MESH_TOWER, pos, NULL, scl, 0xFF, 0);
            }
        }

        if (W.mode == MODE_TITLE) {
            /* Heroic 3D NOVA-X Centerpiece showcasing panel seams, sapphire canopy, gold wing stripes & wingtip cannons! */
            float hx = sinf(W.t * 0.9f) * 1.2f;
            float hy = 3.2f + cosf(W.t * 1.3f) * 0.30f;
            float hbank = -0.22f - cosf(W.t * 0.9f) * 0.20f;
            mat3_t hr = e3d_rot_euler(0.34f, -0.46f + sinf(W.t * 0.7f) * 0.24f, hbank);
            e3d_submit_mesh(&MESH_NOVAX, (vec3_t){hx, hy, 10.6f}, &hr, 2.15f, 0xFF, 0);
            /* Crisp subtle dual cyan afterburner glow (never covers the tail!) */
            e3d_submit_disc((vec3_t){hx - 0.85f, hy - 0.35f, 8.9f}, 0.46f + ((D.anim & 1) ? 0.08f : 0.0f), MAT_CYAN, 15, true);

            /* Twin allied wingmen sweeping left & right in V-formation */
            for (int s = -1; s <= 1; s += 2) {
                float wx = hx + s * 7.2f;
                float wy = hy + 1.5f + sinf(W.t * 1.8f + s) * 0.32f;
                mat3_t wr = e3d_rot_euler(0.24f, s * 0.22f, hbank * 0.7f);
                e3d_submit_mesh(&MESH_NOVAX, (vec3_t){wx, wy, 20.0f}, &wr, 1.42f, 0xFF, 0);
                e3d_submit_disc((vec3_t){wx, wy - 0.08f, 18.2f}, 0.32f, MAT_CYAN, 15, true);
            }
        } else {
            /* Stage Select: dramatic orbiting Dreadnought Core + Etched Warp Ring in open sky */
            mat3_t r1 = e3d_rot_euler(0.25f, W.t * 1.2f, sinf(W.t * 0.7f) * 0.2f);
            e3d_submit_mesh(&MESH_BOSS_CORE, (vec3_t){0.0f, 3.8f, 13.6f}, &r1, 1.90f, 0xFF, 0);
            mat3_t r2 = e3d_rot_euler(0.55f, -W.t * 1.4f, W.t * 0.9f);
            e3d_submit_mesh(&MESH_RING, (vec3_t){0.0f, 3.8f, 13.6f}, &r2, 2.70f, 0xFF, 0);
        }
        W.cam = cam;
        return;
    }

    /* --- Live Over-The-Shoulder 3D Chase Camera --- */
    float shx = W.shake > 0.1f ? sinf(W.t * 73.0f) * W.shake * 0.26f : 0.0f;
    float shy = W.shake > 0.1f ? cosf(W.t * 61.0f) * W.shake * 0.26f : 0.0f;
    cam.x = W.px * 0.45f + shx;
    cam.y = W.py * 0.62f + 2.15f + shy;
    cam.z = 0.0f;
    cam.pitch = W.pitch * 0.16f - 0.04f;
    cam.yaw   = W.px * 0.008f;
    cam.roll  = -W.bank * 0.24f;
    cam.fov_scale = (W.boost_t > 0.0f) ? 144.0f : 166.0f;
    e3d_begin_frame(&cam);
    W.cam = cam;

    /* 1. Scenery & Layered Explosions */
    submit_scenery_and_fx();

    /* 2. Enemies, Warp Boost Rings & Crystal Power-Ups */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &W.en[i];
        if (!e->used) continue;
        vec3_t pos = {e->x, e->y, e->z};
        uint8_t fl = e->flash_t > 0.0f ? E3D_FLASH : 0;
        if (e->kind == EN_VIPER) {
            mat3_t r = e3d_rot_euler(sinf(e->phase) * 0.2f, PI_F, cosf(e->phase) * 0.5f);
            e3d_submit_mesh(&MESH_VIPER, pos, &r, 2.40f, 0xFF, fl);
            e3d_submit_disc((vec3_t){e->x, e->y, e->z + 2.2f}, 0.50f, MAT_ORANGE, 14, true);
        } else if (e->kind == EN_FRIGATE) {
            mat3_t r = e3d_rot_euler(0.05f, PI_F, sinf(e->phase * 0.5f) * 0.12f);
            e3d_submit_mesh(&MESH_FRIGATE, pos, &r, 3.2f, 0xFF, fl);
        } else if (e->kind == EN_TURRET) {
            e3d_submit_mesh_nonuniform(&MESH_TOWER, pos, NULL, (vec3_t){2.4f, 3.4f, 2.4f}, 0xFF, fl);
        } else if (e->kind == EN_RING) {
            mat3_t r = e3d_rot_euler(0.0f, 0.0f, W.t * 2.4f + e->phase);
            e3d_submit_mesh(&MESH_RING, pos, &r, 3.6f, 0xFF, e->ring_got ? E3D_SHIMMER : 0);
        } else if (e->kind == EN_POWERUP) {
            mat3_t r = e3d_rot_euler(W.t * 1.4f, W.t * 3.1f, 0.0f);
            uint8_t pt = e->sub == 0 ? TEX_GOLD_RING : (e->sub == 1 ? TEX_CANOPY : TEX_BOSS_CORE);
            e3d_submit_mesh(&MESH_POWERUP, pos, &r, 2.1f, pt, E3D_UNLIT);
            e3d_submit_ring(pos, 2.7f, e->sub == 0 ? C_HUD_GREEN : C_HUD_GOLD);
        }
    }

    /* 3. Towering Sculpted Dreadnought Boss */
    submit_boss();

    /* 4. Razor-Sharp Tapered 3D Plasma Laser Bolts & Compact Enemy Orbs */
    for (int i = 0; i < MAX_SHOTS; i++) {
        const shot_t *s = &W.sh[i];
        if (!s->used) continue;
        if (s->from_player) {
            if (s->homing) {
                e3d_submit_disc((vec3_t){s->x, s->y, s->z}, 1.15f, MAT_GREEN, 15, true);
                e3d_submit_ring((vec3_t){s->x, s->y, s->z}, 1.90f, C_HUD_CYAN);
            } else {
                vec3_t p0 = {s->x, s->y, s->z};
                vec3_t p1 = {s->x - s->vx * 0.062f, s->y - s->vy * 0.062f, s->z - s->vz * 0.062f};
                uint8_t bm = W.laser_lvl >= 2 ? MAT_CYAN : MAT_GREEN;
                e3d_submit_beam(p0, p1, W.laser_lvl >= 2 ? 0.24f : 0.19f, bm, C_HUD_WHITE);
            }
        } else {
            /* Crisp high-contrast crimson-white enemy plasma bolt (never bloated!) */
            e3d_submit_disc((vec3_t){s->x, s->y, s->z}, 0.78f, MAT_FIRE, 15, true);
            e3d_submit_ring((vec3_t){s->x, s->y, s->z}, 1.05f, C_HUD_RED);
        }
    }

    /* 5. Player Sculpted 97-Triangle NOVA-X INTERCEPTOR + Crisp Dual Jet Afterburners! */
    if (W.mode != MODE_OVER && (W.invuln_t <= 0.0f || D.blink)) {
        float roll_ang = W.bank;
        if (W.roll_t > 0.0f) {
            float u = 1.0f - (W.roll_t / 0.44f);
            roll_ang += W.roll_dir * u * 2.0f * PI_F;
        }
        mat3_t pr = e3d_rot_euler(W.pitch + 0.12f, -W.bank * 0.18f, roll_ang);
        uint8_t pfl = W.hit_flash_t > 0.0f ? E3D_FLASH : (W.roll_t > 0.0f ? E3D_SHIMMER : 0);
        vec3_t ppos = {W.px, W.py, 12.2f};
        e3d_submit_mesh(&MESH_NOVAX, ppos, &pr, 1.72f, 0xFF, pfl);

        /* Crisp twin sculpted cyan/white plasma thruster jets coming out of the dual stern nozzles! */
        float cr = cosf(roll_ang), sr = sinf(roll_ang);
        float fl_r = (W.boost_t > 0.0f ? 0.56f : 0.34f) + ((D.anim & 1) ? 0.08f : 0.0f);
        uint8_t jmat = W.boost_t > 0.0f ? MAT_CYAN : MAT_FIRE;
        for (int n = -1; n <= 1; n += 2) {
            float ox = n * 0.33f * cr;
            float oy = n * 0.33f * sr - 0.04f;
            e3d_submit_disc((vec3_t){W.px + ox, W.py + oy, 10.15f}, fl_r, jmat, 15, true);
            if (W.boost_t > 0.0f) {
                e3d_submit_spark((vec3_t){W.px + ox, W.py + oy, 10.1f},
                                 (vec3_t){W.px + ox * 1.15f, W.py + oy * 1.15f, 7.6f}, C_HUD_CYAN);
            }
        }

        /* Cyan Barrel Roll Deflector Shield Aura */
        if (W.roll_t > 0.0f) {
            e3d_submit_ring(ppos, 3.0f, (D.anim & 1) ? C_HUD_WHITE : C_HUD_CYAN);
        }
        /* Charge Homing Laser Glow Orb at nosecone! */
        if (W.charge_t > 0.15f) {
            float cr_r = clampf(W.charge_t * 1.6f, 0.35f, 0.95f);
            e3d_submit_disc((vec3_t){W.px, W.py, 14.5f}, cr_r, MAT_GREEN, 15, true);
        }
    }

    /* 6. Project Dual 3D Aiming Reticles (Near z=44, Far z=88) */
    float aim_x = W.px + W.bank * -12.0f;
    float aim_y = W.py + W.pitch * 15.0f;
    D.aim_near_ok = e3d_project_point((vec3_t){W.px + (aim_x - W.px) * 0.45f, W.py + (aim_y - W.py) * 0.45f, 44.0f},
                                      &D.aim_nx, &D.aim_ny, NULL);
    D.aim_far_ok  = e3d_project_point((vec3_t){aim_x, aim_y, 88.0f}, &D.aim_fx, &D.aim_fy, NULL);
}

/* ------------------------------------------------------------------ Sleek Semi-Transparent Holographic HUD */

static void draw_reticle_brackets(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    if (cy + r + 2 < B->y0 || cy - r - 2 >= B->y1) return;
    int a = r / 2 + 1;
    h2d_hspan(B, cy - r, cx - r, cx - r + a, col);
    h2d_hspan(B, cy - r, cx + r - a + 1, cx + r + 1, col);
    h2d_hspan(B, cy + r, cx - r, cx - r + a, col);
    h2d_hspan(B, cy + r, cx + r - a + 1, cx + r + 1, col);
    for (int k = 0; k < a; k++) {
        h2d_pset(B, cx - r, cy - r + k, col);
        h2d_pset(B, cx + r, cy - r + k, col);
        h2d_pset(B, cx - r, cy + r - k, col);
        h2d_pset(B, cx + r, cy + r - k, col);
    }
    h2d_pset(B, cx, cy, col);
}

static void draw_boost_speedlines(const band_t *B)
{
    /* Crisp radial anime/arcade hyperspace warp lines around the outer bezel ring during BOOST! */
    static const int8_t DX[12] = { 10,  9,  6,  2, -2, -6, -9, -10, -8, -4,  4,  8 };
    static const int8_t DY[12] = {  2,  6,  9, 10, 10,  9,  6,   2, -6, -9, -9, -6 };
    for (int i = 0; i < 12; i++) {
        int ph = (D.anim + i * 3) & 7;
        int r0 = 86 + ph * 2;
        int r1 = 113;
        int x0 = LC + (DX[i] * r0) / 10, y0 = LC + (DY[i] * r0) / 10;
        int x1 = LC + (DX[i] * r1) / 10, y1 = LC + (DY[i] * r1) / 10;
        int ym0 = y0 < y1 ? y0 : y1, ym1 = y0 > y1 ? y0 : y1;
        if (ym1 < B->y0 || ym0 >= B->y1) continue;
        h2d_line(B, x0, y0, x1, y1, (i & 1) ? C_HUD_CYAN : C_HUD_WHITE);
    }
}

static void draw_play_hud(const band_t *B)
{
    if (W.boost_t > 0.0f) draw_boost_speedlines(B);

    /* Dual 3D Aiming Crosshairs (Near + Far) */
    bool locked = (W.lock_id != -1);
    uint8_t rcol = locked ? C_HUD_RED : C_HUD_GREEN;
    if (D.aim_near_ok) draw_reticle_brackets(B, (int)D.aim_nx, (int)D.aim_ny, 9, rcol);
    if (D.aim_far_ok)  draw_reticle_brackets(B, (int)D.aim_fx, (int)D.aim_fy, 5, locked ? C_HUD_GOLD : C_HUD_CYAN);

    if (locked && W.charge_t >= 0.25f) {
        int lx = (int)W.lock_sx, ly = (int)W.lock_sy;
        int lr = 11 - ((D.anim & 3));
        draw_reticle_brackets(B, lx, ly, lr, D.blink ? C_HUD_GOLD : C_HUD_RED);
        h2d_text_out(B, "LOCK", lx - 11, ly - lr - 9, C_HUD_RED, C_HUD_INK, 1);
    }

    /* Sleek Semi-Transparent Shield Bar Pill at top arc */
    int sp = clampi((int)W.shield, 0, 100);
    uint8_t sc = sp > 50 ? C_HUD_GREEN : (sp > 25 ? C_HUD_GOLD : C_HUD_RED);
    h2d_stbar_panel(B, 66, 13, 100, 12, sc);
    h2d_text(B, "SH", 71, 16, C_HUD_SILVER, 1);
    int bw = (74 * sp) / 100;
    h2d_rect(B, 87, 16, 74, 6, C_HUD_INK);
    if (bw > 0) {
        h2d_rect(B, 87, 16, bw, 6, sc);
        h2d_hspan(B, 16, 87, 87 + bw, C_HUD_WHITE);
    }

    char top[28];
    snprintf(top, sizeof(top), "%06lu  S%d", (unsigned long)W.score, W.stage + 1);
    h2d_label_out(B, top, 28, C_HUD_GOLD, C_HUD_INK, 1);

    /* Boss Threat Health Gauge */
    if (W.boss.active && !W.boss.dying) {
        int bp = clampi((int)(W.boss.hp * 100.0f / W.boss.max_hp), 0, 100);
        h2d_stbar_panel(B, 50, 39, 132, 11, C_HUD_RED);
        int bfw = (126 * bp) / 100;
        h2d_rect(B, 53, 42, 126, 5, C_HUD_INK);
        if (bfw > 0) {
            h2d_rect(B, 53, 42, bfw, 5, C_HUD_RED);
            h2d_hspan(B, 42, 53, 53 + bfw, C_HUD_ORANGE);
        }
        h2d_label_out(B, STAGES[W.stage].boss_name, 52, C_HUD_RED, C_HUD_INK, 1);
    }

    /* Translucent Upper-Sky Tactical Wingman Radio Toast */
    if (W.comm_t > 0.0f && W.comm_msg[0]) {
        int ry = (W.boss.active && !W.boss.dying) ? 62 : 40;
        char line[36];
        snprintf(line, sizeof(line), "%s", W.comm_msg);
        int lw = h2d_text_w(line, 1) + 16;
        if (lw < 96) lw = 96;
        if (lw > 152) lw = 152;
        h2d_stbar_panel(B, LC - lw / 2, ry, lw, 14, W.comm_col);
        h2d_label_out(B, line, ry + 4, W.comm_col, C_HUD_INK, 1);
    }

    /* Sleek Semi-Transparent Bottom-Left BOOST & Bottom-Right BOMB Controls */
    uint8_t bc = W.boost_t > 0.0f ? C_HUD_CYAN : (W.boost_en >= 20.0f ? C_HUD_GOLD : C_HUD_GREY);
    h2d_stbar_panel(B, 44, 186, 58, 20, bc);
    h2d_text_out(B, "BOOST", 58, 190, bc, C_HUD_INK, 1);
    int bbar = (48 * (int)W.boost_en) / 100;
    h2d_rect(B, 49, 199, 48, 4, C_HUD_INK);
    if (bbar > 0) h2d_rect(B, 49, 199, bbar, 4, bc);

    uint8_t bmc = W.bombs > 0 ? C_HUD_ORANGE : C_HUD_GREY;
    h2d_stbar_panel(B, 130, 186, 58, 20, bmc);
    char bstr[12];
    snprintf(bstr, sizeof(bstr), "BOMB %u", (unsigned)W.bombs);
    h2d_text_out(B, bstr, 159 - h2d_text_w(bstr, 1) / 2, 193, bmc, C_HUD_INK, 1);

    const char *ll = W.laser_lvl >= 3 ? "L3" : (W.laser_lvl == 2 ? "L2" : "L1");
    h2d_label_out(B, ll, 193, W.laser_lvl >= 2 ? C_HUD_CYAN : C_HUD_GREEN, C_HUD_INK, 1);
}

static void draw_title_ui(const band_t *B)
{
    int tw = h2d_text_w("NOVA WING", 2);
    int tx = LC - tw / 2;
    h2d_text(B, "NOVA WING", tx + 2, 26, C_HUD_INK, 2);
    h2d_text_out(B, "NOVA WING", tx, 24, C_HUD_GOLD, C_HUD_GOLD_D, 2);
    h2d_label_out(B, "TRUE 3D HD FIGHTER", 44, C_HUD_CYAN, C_HUD_INK, 1);

    /* Riveted dark-steel DOOM STBAR metallic buttons */
    h2d_stbar_panel(B, LC - 68, 136, 136, 22, C_HUD_GOLD);
    h2d_label_out(B, "LAUNCH MISSION", 144, C_HUD_GOLD, C_HUD_INK, 1);

    h2d_stbar_panel(B, LC - 62, 163, 124, 21, C_HUD_CYAN);
    h2d_label_out(B, "SELECT SECTOR", 170, C_HUD_CYAN, C_HUD_INK, 1);

    char stlbl[24];
    snprintf(stlbl, sizeof(stlbl), "STEER: %s", W.steer == STEER_GYRO ? "GYRO" : "TOUCH");
    h2d_stbar_panel(B, LC - 52, 189, 104, 19, C_HUD_EDGE);
    h2d_label_out(B, stlbl, 195, C_HUD_WHITE, C_HUD_INK, 1);

    if (W.save.hi_score > 0) {
        char hi[24];
        snprintf(hi, sizeof(hi), "HI %06lu", (unsigned long)W.save.hi_score);
        h2d_label_out(B, hi, 212, C_HUD_SILVER, C_HUD_INK, 1);
    }
}

static void draw_stage_ui(const band_t *B)
{
    const stage_spec_t *s = &STAGES[W.stage % STAGE_COUNT];
    h2d_label_out(B, "SECTOR", 18, C_HUD_GOLD, C_HUD_INK, 2);

    h2d_text_out(B, "<", 24, 104, C_HUD_GOLD, C_HUD_INK, 3);
    h2d_text_out(B, ">", LW - 40, 104, C_HUD_GOLD, C_HUD_INK, 3);

    char snum[24];
    snprintf(snum, sizeof(snum), "SECTOR %d/4%s", W.stage + 1, (W.save.medals & (1u << W.stage)) ? " *" : "");
    h2d_stbar_panel(B, LC - 74, 130, 148, 41, C_HUD_CYAN);
    h2d_label_out(B, snum, 135, C_HUD_CYAN, C_HUD_INK, 1);
    h2d_label_out(B, s->name, 146, C_HUD_WHITE, C_HUD_INK, 1);
    h2d_label_out(B, s->sub, 158, C_HUD_SILVER, C_HUD_INK, 1);

    h2d_stbar_panel(B, LC - 56, 178, 112, 24, C_HUD_GREEN);
    h2d_label_out(B, "FLY SECTOR!", 187, C_HUD_GREEN, C_HUD_INK, 1);
}

static void draw_end_ui(const band_t *B, bool win)
{
    h2d_label_out(B, win ? "SECTOR CLEAR!" : "MISSION OVER", 36, win ? C_HUD_GOLD : C_HUD_RED, C_HUD_INK, 2);
    h2d_stbar_panel(B, 42, 68, 148, 68, win ? C_HUD_GOLD : C_HUD_RED);
    char l1[28], l2[28], l3[28];
    snprintf(l1, sizeof(l1), "SCORE   %06lu", (unsigned long)W.score);
    snprintf(l2, sizeof(l2), "KILLS   %u", (unsigned)W.kills);
    snprintf(l3, sizeof(l3), "RINGS   %u", (unsigned)W.rings);
    h2d_text_out(B, l1, 56, 78,  C_HUD_GOLD, C_HUD_INK, 1);
    h2d_text_out(B, l2, 56, 94,  C_HUD_WHITE, C_HUD_INK, 1);
    h2d_text_out(B, l3, 56, 110, C_HUD_CYAN, C_HUD_INK, 1);

    const char *act = win ? (W.stage + 1 < STAGE_COUNT ? "NEXT SECTOR" : "PLAY AGAIN") : "RETRY SECTOR";
    h2d_stbar_panel(B, LC - 60, 150, 120, 24, C_HUD_GREEN);
    h2d_label_out(B, act, 159, C_HUD_GREEN, C_HUD_INK, 1);

    h2d_stbar_panel(B, LC - 44, 182, 88, 22, C_HUD_EDGE);
    h2d_label_out(B, "TITLE", 190, C_HUD_WHITE, C_HUD_INK, 1);
}

static void draw_menu_ui(const band_t *B)
{
    static const char *const SND[3] = {"OFF", "QUIET", "LOUD"};
    h2d_label_out(B, "NOVA WING", 20, C_HUD_GOLD, C_HUD_INK, 2);

    const char *rows[4] = { "RESUME", NULL, NULL, "SECTOR SELECT" };
    char r1[24], r2[24];
    snprintf(r1, sizeof(r1), "STEER: %s", W.steer == STEER_GYRO ? "GYRO" : "TOUCH");
    snprintf(r2, sizeof(r2), "SOUND: %s", SND[W.sound % 3]);
    rows[1] = r1; rows[2] = r2;
    uint8_t cols[4] = { C_HUD_GOLD, C_HUD_CYAN, C_HUD_GREEN, C_HUD_WHITE };
    for (int i = 0; i < 4; i++) {
        int y = 48 + i * 28;
        h2d_stbar_panel(B, LC - 66, y, 132, 23, cols[i]);
        h2d_label_out(B, rows[i], y + 8, cols[i], C_HUD_INK, 1);
    }
    h2d_stbar_panel(B, LC - 66, 160, 63, 23, C_HUD_GOLD);
    h2d_text_out(B, "LIBRARY", LC - 66 + 31 - h2d_text_w("LIBRARY", 1) / 2, 168, C_HUD_GOLD, C_HUD_INK, 1);
    h2d_stbar_panel(B, LC + 3, 160, 63, 23, C_HUD_EDGE);
    h2d_text_out(B, "TITLE", LC + 3 + 31 - h2d_text_w("TITLE", 1) / 2, 168, C_HUD_WHITE, C_HUD_INK, 1);

    h2d_label_out(B, "2X:ROLL  HOLD:LOCK", 191, C_HUD_SILVER, C_HUD_INK, 1);
}

static void draw_overlay(const band_t *B)
{
    switch (W.mode) {
    case MODE_TITLE: draw_title_ui(B); break;
    case MODE_STAGE: draw_stage_ui(B); break;
    case MODE_PLAY:  draw_play_hud(B); break;
    case MODE_CLEAR: draw_end_ui(B, true); break;
    case MODE_OVER:  draw_end_ui(B, false); break;
    case MODE_MENU:  draw_menu_ui(B); break;
    default: break;
    }

    if (W.hit_flash_t > 0.0f && W.mode == MODE_PLAY) {
        h2d_circle_ring(B, LC, LC, VIEW_R - 1, C_HUD_RED);
        h2d_circle_ring(B, LC, LC, VIEW_R - 2, C_HUD_RED);
    }
}

void draw_band_z(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    if (W.mode == MODE_DARK) return;

    if (W.bomb_flash > 0.30f) {
        for (int y = B->y0; y < B->y1; y++) h2d_hspan(B, y, e3d_xa[y], e3d_xb[y], C_HUD_CYAN);
    } else {
        e3d_render_band_z(B, zbuf);
    }
    draw_overlay(B);
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;

    if (W.bomb_flash > 0.30f) {
        for (int y = B->y0; y < B->y1; y++) h2d_hspan(B, y, e3d_xa[y], e3d_xb[y], C_HUD_CYAN);
    } else {
        e3d_render_band(B);
    }
    draw_overlay(B);
}
