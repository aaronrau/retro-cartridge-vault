// BOMB BLITZ — Core Bomberman Engine: 11x11 Arena, Corner-Slide Assist, Chain Explosions,
// Kick Bombs, 6 Power-Ups, Sudden Death Spiral Collapse, Tactical Danger-Map AI & Adventure Monsters!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bblz_t G;

#define SAVE_MAGIC  0x315A4C42u /* BLZ1 */
#define QLEN        32
#define BOMBER_R    0.34f
#define BOMB_FUSE   2.20f
#define FLAME_TIME  0.48f
#define CRUMBLE_T   0.36f
#define VS_TIME     95.0f
#define HURRY_AT    30.0f
#define STORY_TIME  150.0f

static game_ev_t s_q[QLEN];
static int s_qh, s_qt;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static uint32_t rng_next(void)
{
    uint32_t x = G.rng ? G.rng : 0xB0BB1234u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    G.rng = x;
    return x;
}

static int rng_int(int mod)
{
    return mod > 0 ? (int)(rng_next() % (uint32_t)mod) : 0;
}

static bool hit_rect(float x, float y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int count_active_bombs(int bidx)
{
    int n = 0;
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (G.bombs[i].active && G.bombs[i].owner == bidx) n++;
    }
    return n;
}

static int find_bomb_at(int gx, int gy)
{
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (G.bombs[i].active && G.bombs[i].gx == gx && G.bombs[i].gy == gy) return i;
    }
    return -1;
}

static bool is_tile_solid_for_bomber(int gx, int gy, int bidx)
{
    if (gx < 0 || gx >= GW || gy < 0 || gy >= GH) return true;
    uint8_t t = G.tile[gy][gx];
    if (t == T_HARD || t == T_SOFT) return true;
    int bi = find_bomb_at(gx, gy);
    if (bi >= 0) {
        if (bidx < 0 || !(G.bombs[bi].pass_mask & (1u << bidx))) return true;
    }
    return false;
}

static bool is_tile_solid_for_mob(int gx, int gy, uint8_t kind)
{
    if (gx < 0 || gx >= GW || gy < 0 || gy >= GH) return true;
    uint8_t t = G.tile[gy][gx];
    if (t == T_HARD) return true;
    if (t == T_SOFT && kind != MOB_GHOST) return true;
    if (find_bomb_at(gx, gy) >= 0) return true;
    return false;
}

void bblz_spawn_parts(float sx, float sy, uint8_t col, int count, float spd)
{
    for (int c = 0; c < count; c++) {
        int slot = -1;
        for (int i = 0; i < MAX_PARTS; i++) {
            if (G.parts[i].life <= 0.0f) { slot = i; break; }
        }
        if (slot < 0) slot = rng_int(MAX_PARTS);
        float ang = (float)(rng_next() & 1023u) * (6.2831853f / 1024.0f);
        float sp = spd * (0.35f + 0.65f * ((float)(rng_next() & 255u) / 255.0f));
        G.parts[slot] = (part_t){
            .x = sx, .y = sy,
            .vx = cosf(ang) * sp,
            .vy = sinf(ang) * sp,
            .life = 0.25f + 0.35f * ((float)(rng_next() & 255u) / 255.0f),
            .col = col,
            .sz = (uint8_t)(1 + (rng_next() & 1u)),
        };
    }
}

void bblz_set_banner(const char *main_txt, const char *sub_txt, float secs)
{
    snprintf(G.banner, sizeof(G.banner), "%.23s", main_txt ? main_txt : "");
    snprintf(G.sub_banner, sizeof(G.sub_banner), "%.23s", sub_txt ? sub_txt : "");
    G.banner_t = secs;
}

void bblz_save_persist(void)
{
    G.save.magic = SAVE_MAGIC;
    plat_save(&G.save, sizeof(G.save));
}

static bool is_spawn_safe(int gx, int gy)
{
    /* Keep L-shaped 3-tile pockets clear around all 4 corners! */
    if ((gx == 1 && gy == 1) || (gx == 2 && gy == 1) || (gx == 1 && gy == 2)) return true;
    if ((gx == 9 && gy == 9) || (gx == 8 && gy == 9) || (gx == 9 && gy == 8)) return true;
    if ((gx == 9 && gy == 1) || (gx == 8 && gy == 1) || (gx == 9 && gy == 2)) return true;
    if ((gx == 1 && gy == 9) || (gx == 2 && gy == 9) || (gx == 1 && gy == 8)) return true;
    return false;
}

static void reset_bomber_for_round(int i, bool reset_gear)
{
    static const float SX[4] = {1.5f, 9.5f, 9.5f, 1.5f};
    static const float SY[4] = {1.5f, 9.5f, 1.5f, 9.5f};
    /* In Co-Op, P1 spawns top-left (1,1) and P2 spawns top-right (9,1) side-by-side! */
    float sx = SX[i];
    float sy = SY[i];
    if (G.mode == MODE_BLE_COOP && i == 1) { sx = 9.5f; sy = 1.5f; }

    bomber_t *p = &G.b[i];
    p->x = sx;
    p->y = sy;
    p->rx = sx;
    p->ry = sy;
    p->dir = (sy < 5.0f) ? DIR_DOWN : DIR_UP;
    p->anim = 0;
    p->alive = p->active;
    p->inv_t = 1.2f;
    p->curse_t = 0;
    p->curse_kind = 0;
    p->ko_t = 0;
    p->ai_think_t = 0.25f + i * 0.08f;
    p->ai_bomb_cd = 0.8f;
    p->ai_dx = p->ai_dy = 0;

    if (reset_gear) {
        p->max_bombs = 1;
        p->fire = 2; /* Generous fun starter 2-tile blast! */
        p->speed = 0;
        p->kick = false;
        p->shield = false;
    }
}

void bblz_start_round(uint32_t seed)
{
    G.rng = seed ? seed : 0x52455452u;
    memset(G.tile, 0, sizeof(G.tile));
    memset(G.pup, 0, sizeof(G.pup));
    memset(G.hidden_pup, 0, sizeof(G.hidden_pup));
    memset(G.crumble, 0, sizeof(G.crumble));
    memset(G.flame, 0, sizeof(G.flame));
    memset(G.danger, 0, sizeof(G.danger));
    memset(G.bombs, 0, sizeof(G.bombs));
    memset(G.mobs, 0, sizeof(G.mobs));
    memset(G.parts, 0, sizeof(G.parts));
    G.portal_open = false;
    G.portal_gx = G.portal_gy = 0;

    /* Build classic 11x11 fortress border + interior even-even pillar lattice */
    int soft_x[80], soft_y[80], nsoft = 0;
    int soft_pct = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) ? 46 : 64;

    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            if (x == 0 || x == GW - 1 || y == 0 || y == GH - 1) {
                G.tile[y][x] = T_HARD;
            } else if ((x & 1) == 0 && (y & 1) == 0) {
                G.tile[y][x] = T_HARD;
            } else if (!is_spawn_safe(x, y)) {
                if (rng_int(100) < soft_pct) {
                    G.tile[y][x] = T_SOFT;
                    if (nsoft < 80) { soft_x[nsoft] = x; soft_y[nsoft] = y; nsoft++; }
                }
            }
        }
    }

    /* Hide power-ups under soft bricks */
    bool is_story = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP);
    int npups = is_story ? 6 : 12;
    if (npups > nsoft) npups = nsoft;

    /* Shuffle soft brick indices for fair distribution */
    for (int i = nsoft - 1; i > 0; i--) {
        int j = rng_int(i + 1);
        int tx = soft_x[i]; soft_x[i] = soft_x[j]; soft_x[j] = tx;
        int ty = soft_y[i]; soft_y[i] = soft_y[j]; soft_y[j] = ty;
    }

    int cursor = 0;
    if (is_story && nsoft > 0) {
        /* Place hidden Warp Portal under one of the lower/farther soft bricks */
        int best = 0;
        for (int i = 0; i < nsoft; i++) {
            if (soft_x[i] + soft_y[i] >= 9) { best = i; break; }
        }
        G.portal_gx = (uint8_t)soft_x[best];
        G.portal_gy = (uint8_t)soft_y[best];
        /* Move portal brick out of power-up pool */
        soft_x[best] = soft_x[nsoft - 1];
        soft_y[best] = soft_y[nsoft - 1];
        nsoft--;
    }

    static const uint8_t VS_PUP_BAG[12] = {
        PUP_BOMB, PUP_BOMB, PUP_BOMB,
        PUP_FIRE, PUP_FIRE, PUP_FIRE,
        PUP_SPEED, PUP_SPEED,
        PUP_KICK, PUP_KICK,
        PUP_SHIELD, PUP_SKULL
    };
    static const uint8_t ST_PUP_BAG[6] = {
        PUP_BOMB, PUP_FIRE, PUP_SPEED, PUP_KICK, PUP_SHIELD, PUP_FIRE
    };

    for (int k = 0; k < npups && cursor < nsoft; k++, cursor++) {
        uint8_t kind = is_story ? ST_PUP_BAG[k % 6] : VS_PUP_BAG[k % 12];
        G.hidden_pup[soft_y[cursor]][soft_x[cursor]] = kind;
    }

    /* Reset bombers (keep power-ups across Adventure stages, reset per VS round) */
    bool reset_gear = !is_story || (G.round_num <= 1);
    for (int i = 0; i < MAX_BOMBERS; i++) {
        reset_bomber_for_round(i, reset_gear);
    }

    /* Spawn Adventure monsters */
    if (is_story) {
        int nmobs = clampi(3 + G.round_num, 4, MAX_MOBS);
        int spawned = 0;
        for (int tries = 0; tries < 200 && spawned < nmobs; tries++) {
            int gx = 1 + rng_int(GW - 2);
            int gy = 1 + rng_int(GH - 2);
            if (G.tile[gy][gx] != T_EMPTY) continue;
            if (gy <= 3 && (gx <= 3 || (G.mode == MODE_BLE_COOP && gx >= 7))) continue;
            bool dup = false;
            for (int m = 0; m < spawned; m++) {
                if ((int)G.mobs[m].x == gx && (int)G.mobs[m].y == gy) { dup = true; break; }
            }
            if (dup) continue;
            uint8_t mk = MOB_BALLOM;
            if (G.round_num >= 2 && (spawned % 3 == 1)) mk = MOB_SLIME;
            if (G.round_num >= 3 && (spawned % 4 == 3)) mk = MOB_GHOST;
            static const int8_t DX[4] = {1, -1, 0, 0};
            static const int8_t DY[4] = {0, 0, 1, -1};
            int d = rng_int(4);
            G.mobs[spawned++] = (mob_t){
                .alive = true,
                .kind = mk,
                .x = gx + 0.5f,
                .y = gy + 0.5f,
                .dx = DX[d], .dy = DY[d],
                .anim = (float)spawned * 0.7f,
                .think_t = 0.2f,
            };
        }
    }

    /* Sudden Death state reset */
    G.hurry = false;
    G.sd_acc = 0;
    G.sd_step = 0;
    G.sd_minx = 1; G.sd_maxx = GW - 2;
    G.sd_miny = 1; G.sd_maxy = GH - 2;
    G.sd_x = 1; G.sd_y = 1;
    G.sd_dx = 1; G.sd_dy = 0;
    G.sd_dropping = false;
    G.sd_drop_t = 0;

    G.round_time = is_story ? STORY_TIME : VS_TIME;
    G.round_winner = -1;
    G.shake_t = 0;
    G.flash_t = 0;
    G.gyro_need_zero = true;
    G.t_down = false;
    G.t_dragging = false;
    G.t_bomb_btn = false;

    G.st = ST_READY;
    G.state_t = 1.25f;
    char hdr[24], sub[24];
    if (is_story) {
        snprintf(hdr, sizeof(hdr), "STAGE %d", G.round_num);
        snprintf(sub, sizeof(sub), "BLAST ALL MOBS!");
    } else {
        snprintf(hdr, sizeof(hdr), "ROUND %d", G.round_num);
        snprintf(sub, sizeof(sub), "FIRST TO %d WINS", WINS_TO_CUP);
    }
    bblz_set_banner(hdr, sub, 1.25f);
}

void bblz_start_match(bmode_t mode, uint32_t seed)
{
    G.mode = mode;
    G.round_num = 1;
    G.match_winner = -1;
    G.new_best = false;
    memset(G.b, 0, sizeof(G.b));

    for (int i = 0; i < MAX_BOMBERS; i++) {
        G.b[i].id = (uint8_t)i;
        G.b[i].lives = 3;
    }

    if (mode == MODE_VS_1P) {
        G.local_idx = 0;
        for (int i = 0; i < 4; i++) {
            G.b[i].active = true;
            G.b[i].is_ai = (i != 0);
        }
    } else if (mode == MODE_STORY_1P) {
        G.local_idx = 0;
        G.b[0].active = true;
        G.b[0].is_ai = false;
    } else if (mode == MODE_BLE_VS) {
        G.local_idx = G.mp_is_host ? 0 : 1;
        G.b[0].active = true;
        G.b[1].active = true;
        G.b[0].is_remote = !G.mp_is_host;
        G.b[1].is_remote = G.mp_is_host;
        if (!G.save.duel_1v1) {
            G.b[2].active = true;
            G.b[3].active = true;
            /* Host simulates AI bots 2 & 3; Guest smoothly interpolates them */
            G.b[2].is_ai = G.mp_is_host;
            G.b[3].is_ai = G.mp_is_host;
            G.b[2].is_remote = !G.mp_is_host;
            G.b[3].is_remote = !G.mp_is_host;
        }
    } else { /* MODE_BLE_COOP */
        G.local_idx = G.mp_is_host ? 0 : 1;
        G.b[0].active = true;
        G.b[1].active = true;
        G.b[0].is_remote = !G.mp_is_host;
        G.b[1].is_remote = G.mp_is_host;
    }

    bblz_start_round(seed);
}

bool bblz_plant_bomb(int bidx, int gx, int gy, bool from_net)
{
    if (bidx < 0 || bidx >= MAX_BOMBERS) return false;
    bomber_t *p = &G.b[bidx];
    if (!p->active || (!p->alive && !from_net)) return false;
    if (gx <= 0 || gx >= GW - 1 || gy <= 0 || gy >= GH - 1) return false;
    if (G.tile[gy][gx] == T_HARD || G.tile[gy][gx] == T_SOFT) return false;
    if (find_bomb_at(gx, gy) >= 0) return false;
    if (!from_net && count_active_bombs(bidx) >= p->max_bombs) return false;

    int slot = -1;
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (!G.bombs[i].active) { slot = i; break; }
    }
    if (slot < 0) return false;

    uint8_t pmask = 0;
    for (int i = 0; i < MAX_BOMBERS; i++) {
        if (!G.b[i].active || !G.b[i].alive) continue;
        if (fabsf(G.b[i].x - (gx + 0.5f)) < 0.80f && fabsf(G.b[i].y - (gy + 0.5f)) < 0.80f) {
            pmask |= (uint8_t)(1u << i);
        }
    }

    G.bombs[slot] = (bomb_t){
        .active = true,
        .owner = (uint8_t)bidx,
        .fire = p->fire ? p->fire : 2,
        .gx = (uint8_t)gx,
        .gy = (uint8_t)gy,
        .x = gx + 0.5f,
        .y = gy + 0.5f,
        .kdx = 0, .kdy = 0,
        .fuse = BOMB_FUSE,
        .pass_mask = pmask,
    };
    plat_sfx(SFX_PLANT);
    if (!from_net && (bidx == G.local_idx || (G.mp_is_host && p->is_ai))) {
        mp_send_bomb((uint8_t)bidx, (uint8_t)gx, (uint8_t)gy, G.bombs[slot].fire);
    }
    return true;
}

bool bblz_kick_bomb(int bidx, int gx, int gy, int dx, int dy, bool from_net)
{
    int bi = find_bomb_at(gx, gy);
    if (bi < 0) return false;
    bomb_t *bm = &G.bombs[bi];
    if (bm->kdx != 0 || bm->kdy != 0) return false;
    int nx = gx + dx, ny = gy + dy;
    if (nx <= 0 || nx >= GW - 1 || ny <= 0 || ny >= GH - 1) return false;
    if (G.tile[ny][nx] == T_HARD || G.tile[ny][nx] == T_SOFT) return false;
    if (find_bomb_at(nx, ny) >= 0) return false;
    bm->kdx = (int8_t)dx;
    bm->kdy = (int8_t)dy;
    bm->pass_mask = 0;
    plat_sfx(SFX_KICK);
    if (!from_net && bidx == G.local_idx) {
        mp_send_kick((uint8_t)gx, (uint8_t)gy, (int8_t)dx, (int8_t)dy);
    }
    return true;
}

static void detonate_bomb(int bi, bool is_chain)
{
    bomb_t bm = G.bombs[bi];
    if (!bm.active) return;
    G.bombs[bi].active = false;

    int gx = bm.gx, gy = bm.gy;
    G.flame[gy][gx] = (flame_cell_t){.timer = FLAME_TIME, .shape = FL_CENTER, .owner = bm.owner};

    float cx_px = GRID_X0 + gx * TILE + TILE * 0.5f;
    float cy_px = GRID_Y0 + gy * TILE + TILE * 0.5f;
    bblz_spawn_parts(cx_px, cy_px, 44, 10, 58.0f);
    bblz_spawn_parts(cx_px, cy_px, 41, 6, 36.0f);

    G.shake_t = fmaxf(G.shake_t, is_chain ? 0.28f : 0.18f);
    plat_sfx(is_chain ? SFX_CHAIN : SFX_BOOM);

    static const int DX[4] = {0, 0, -1, 1};
    static const int DY[4] = {-1, 1, 0, 0};
    static const uint8_t MID_SH[4] = {FL_V, FL_V, FL_H, FL_H};
    static const uint8_t TIP_SH[4] = {FL_TIP_N, FL_TIP_S, FL_TIP_W, FL_TIP_E};

    int range = clampi(bm.fire, 1, 6);
    for (int d = 0; d < 4; d++) {
        for (int step = 1; step <= range; step++) {
            int nx = gx + DX[d] * step;
            int ny = gy + DY[d] * step;
            if (nx < 0 || nx >= GW || ny < 0 || ny >= GH) break;
            if (G.tile[ny][nx] == T_HARD) break;

            if (G.tile[ny][nx] == T_SOFT) {
                G.tile[ny][nx] = T_EMPTY;
                G.crumble[ny][nx] = CRUMBLE_T;
                if (bm.owner < MAX_BOMBERS) G.b[bm.owner].score += 10;
                float bx = GRID_X0 + nx * TILE + TILE * 0.5f;
                float by = GRID_Y0 + ny * TILE + TILE * 0.5f;
                bblz_spawn_parts(bx, by, 24, 7, 42.0f);
                plat_sfx(SFX_CRUMBLE);
                break;
            }

            /* Destroy already-exposed power-up caught in a later blast */
            if (G.pup[ny][nx] != PUP_NONE && G.crumble[ny][nx] <= 0.0f) {
                G.pup[ny][nx] = PUP_NONE;
                float px = GRID_X0 + nx * TILE + TILE * 0.5f;
                float py = GRID_Y0 + ny * TILE + TILE * 0.5f;
                bblz_spawn_parts(px, py, 43, 5, 34.0f);
            }

            /* Chain-detonate any live bomb hit by flame! */
            int hit_b = find_bomb_at(nx, ny);
            if (hit_b >= 0) {
                if (G.bombs[hit_b].fuse > 0.06f) G.bombs[hit_b].fuse = 0.06f;
                G.bombs[hit_b].kdx = 0;
                G.bombs[hit_b].kdy = 0;
                G.flame[ny][nx] = (flame_cell_t){.timer = FLAME_TIME, .shape = FL_CENTER, .owner = bm.owner};
                break;
            }

            uint8_t sh = (step == range) ? TIP_SH[d] : MID_SH[d];
            if (G.flame[ny][nx].timer > 0.0f && G.flame[ny][nx].shape == FL_CENTER) sh = FL_CENTER;
            G.flame[ny][nx] = (flame_cell_t){.timer = FLAME_TIME, .shape = sh, .owner = bm.owner};
        }
    }
}

void bblz_apply_pickup(int bidx, int gx, int gy, uint8_t kind, bool from_net)
{
    if (bidx < 0 || bidx >= MAX_BOMBERS) return;
    if (gx >= 0 && gx < GW && gy >= 0 && gy < GH) G.pup[gy][gx] = PUP_NONE;
    bomber_t *p = &G.b[bidx];
    if (!p->active || !p->alive) return;

    const char *msg = NULL;
    switch (kind) {
    case PUP_BOMB:
        if (p->max_bombs < 6) p->max_bombs++;
        msg = "BOMB UP!";
        break;
    case PUP_FIRE:
        if (p->fire < 6) p->fire++;
        msg = "FIRE UP!";
        break;
    case PUP_SPEED:
        if (p->speed < 4) p->speed++;
        msg = "SPEED UP!";
        break;
    case PUP_KICK:
        p->kick = true;
        msg = "BOMB KICK!";
        break;
    case PUP_SHIELD:
        p->shield = true;
        msg = "BLAST SHIELD!";
        break;
    case PUP_SKULL:
        p->curse_t = 5.5f;
        p->curse_kind = (uint8_t)(1 + (rng_next() & 1u));
        msg = (p->curse_kind == 1) ? "SKULL: TURBO!" : "SKULL: AUTO-BOMB!";
        break;
    default:
        return;
    }

    p->score += (kind == PUP_SKULL) ? 0 : 100;
    float sx = GRID_X0 + gx * TILE + TILE * 0.5f;
    float sy = GRID_Y0 + gy * TILE + TILE * 0.5f;
    bblz_spawn_parts(sx, sy, (kind == PUP_SKULL) ? 55 : 44, 10, 48.0f);
    plat_sfx(kind == PUP_SKULL ? SFX_CURSE : SFX_POWERUP);
    if (bidx == G.local_idx && msg) bblz_set_banner(msg, NULL, 1.0f);
    if (!from_net && bidx == G.local_idx) {
        mp_send_pickup((uint8_t)bidx, (uint8_t)gx, (uint8_t)gy, kind);
    }
}

void bblz_kill_bomber(int bidx, int killer, bool from_net)
{
    if (bidx < 0 || bidx >= MAX_BOMBERS) return;
    bomber_t *p = &G.b[bidx];
    if (!p->active || !p->alive) return;
    if (!from_net && p->inv_t > 0.0f) return;

    if (!from_net && p->shield) {
        p->shield = false;
        p->inv_t = 1.6f;
        float sx = GRID_X0 + p->x * TILE;
        float sy = GRID_Y0 + p->y * TILE;
        bblz_spawn_parts(sx, sy, 49, 12, 54.0f);
        plat_sfx(SFX_SHIELD);
        if (bidx == G.local_idx) bblz_set_banner("SHIELD SAVED U!", NULL, 1.0f);
        return;
    }

    p->alive = false;
    p->ko_t = 0.70f;
    float sx = GRID_X0 + p->x * TILE;
    float sy = GRID_Y0 + p->y * TILE;
    bblz_spawn_parts(sx, sy, 43, 18, 68.0f);
    G.shake_t = fmaxf(G.shake_t, 0.25f);
    plat_sfx(SFX_KO);

    if (killer >= 0 && killer < MAX_BOMBERS && killer != bidx) {
        G.b[killer].score += 300;
    }

    /* In Story / Co-Op, decrement lives and respawn if lives remain */
    if (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) {
        if (p->lives > 0) p->lives--;
    }

    if (!from_net && (bidx == G.local_idx || (G.mp_is_host && p->is_ai))) {
        mp_send_kill((uint8_t)bidx, (int8_t)killer);
    }
}

void bblz_apply_remote_mob_kill(uint8_t midx)
{
    if (midx >= MAX_MOBS || !G.mobs[midx].alive) return;
    G.mobs[midx].alive = false;
    float sx = GRID_X0 + G.mobs[midx].x * TILE;
    float sy = GRID_Y0 + G.mobs[midx].y * TILE;
    bblz_spawn_parts(sx, sy, 44, 14, 55.0f);
    plat_sfx(SFX_KO);
}

static void finish_round(int8_t winner, bool from_net)
{
    if (G.st != ST_PLAY) return;
    G.round_winner = winner;
    G.st = ST_ROUND_END;
    G.state_t = 2.3f;

    bool is_story = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP);
    if (!is_story) {
        if (winner >= 0 && winner < MAX_BOMBERS) {
            if (!from_net) G.b[winner].wins++;
            G.b[winner].score += 500;
            static const char *const BNAME[4] = {"P1 SNOW", "P2 BLAZE", "P3 VOLT", "P4 MINT"};
            char msg[24];
            snprintf(msg, sizeof(msg), "%s WINS!", BNAME[winner]);
            bblz_set_banner(msg, G.b[winner].wins >= WINS_TO_CUP ? "CHAMPION!" : "CROWN EARNED!", 2.2f);
            bblz_spawn_parts(LC, 92, 44, 24, 72.0f);
            plat_sfx(G.b[winner].wins >= WINS_TO_CUP ? SFX_TROPHY : SFX_ROUND_WIN);
        } else {
            bblz_set_banner("DOUBLE KO!", "DRAW ROUND", 2.2f);
            plat_sfx(SFX_KO);
        }
        if (!from_net && G.mp_active && G.mp_is_host) {
            mp_send_round_end(winner);
        }
    } else {
        if (winner == 4) {
            G.b[G.local_idx].score += 600 + (uint32_t)(G.round_num * 150);
            if (G.round_num > G.save.best_stage) {
                G.save.best_stage = G.round_num;
                bblz_save_persist();
            }
            char sub[24];
            snprintf(sub, sizeof(sub), "WARPING TO STG %d", G.round_num + 1);
            bblz_set_banner("STAGE CLEAR!", sub, 2.2f);
            bblz_spawn_parts(LC, LC, 49, 24, 72.0f);
            plat_sfx(SFX_PORTAL);
        } else {
            bblz_set_banner("BOMBERS DOWN!", "TRY AGAIN", 2.0f);
            plat_sfx(SFX_GAMEOVER);
        }
        if (!from_net && G.mp_active && G.mp_is_host) {
            mp_send_round_end(winner);
        }
    }
}

void bblz_apply_remote_round_end(int8_t winner, const uint8_t wins[MAX_BOMBERS])
{
    for (int i = 0; i < MAX_BOMBERS; i++) G.b[i].wins = wins[i];
    finish_round(winner, true);
}

/* Smooth grid movement with classic Bomberman corner-slide assist + bomb kicking */
static void move_bomber(int idx, float mx, float my, float dt)
{
    bomber_t *p = &G.b[idx];
    if (!p->active || !p->alive) return;
    if (fabsf(mx) < 0.01f && fabsf(my) < 0.01f) return;

    /* Pick dominant cardinal axis for clean classic grid corridors */
    int dx = 0, dy = 0;
    if (fabsf(mx) >= fabsf(my)) dx = (mx > 0) ? 1 : -1;
    else dy = (my > 0) ? 1 : -1;

    if (dx < 0) p->dir = DIR_LEFT;
    else if (dx > 0) p->dir = DIR_RIGHT;
    else if (dy < 0) p->dir = DIR_UP;
    else if (dy > 0) p->dir = DIR_DOWN;

    float spd = 3.10f + p->speed * 0.50f;
    if (p->curse_t > 0.0f && p->curse_kind == 1) spd = 5.5f;
    float step = spd * dt;
    p->anim += step * 3.8f;

    int cx = clampi((int)p->x, 1, GW - 2);
    int cy = clampi((int)p->y, 1, GH - 2);
    float center_x = cx + 0.5f;
    float center_y = cy + 0.5f;

    if (dx != 0) {
        int tx = cx + dx;
        /* Check if bomb kick applies */
        if (p->kick && find_bomb_at(tx, cy) >= 0 && fabsf(p->y - center_y) < 0.40f) {
            float edge = (dx > 0) ? (p->x + BOMBER_R + step) : (p->x - BOMBER_R - step);
            if ((dx > 0 && edge >= tx) || (dx < 0 && edge <= tx + 1)) {
                bblz_kick_bomb(idx, tx, cy, dx, 0, false);
            }
        }
        bool ahead_blocked = is_tile_solid_for_bomber(tx, cy, idx);
        if (!ahead_blocked) {
            /* Smoothly center Y into the open corridor while moving horizontally */
            float off = center_y - p->y;
            float nudge = clampf(off, -step * 0.95f, step * 0.95f);
            p->y += nudge;
            p->x += dx * step;
        } else {
            /* Clamp against obstacle wall AND corner-slide if near an adjacent open lane! */
            float lim = (dx > 0) ? (tx - BOMBER_R) : (tx + 1.0f + BOMBER_R);
            float nx = p->x + dx * step;
            if ((dx > 0 && nx > lim) || (dx < 0 && nx < lim)) {
                p->x = lim;
                float off_y = p->y - center_y;
                if (off_y < -0.10f && !is_tile_solid_for_bomber(tx, cy - 1, idx) &&
                    !is_tile_solid_for_bomber(cx, cy - 1, idx)) {
                    p->y -= step * 0.85f;
                } else if (off_y > 0.10f && !is_tile_solid_for_bomber(tx, cy + 1, idx) &&
                           !is_tile_solid_for_bomber(cx, cy + 1, idx)) {
                    p->y += step * 0.85f;
                }
            } else {
                p->x = nx;
            }
        }
    } else if (dy != 0) {
        int ty = cy + dy;
        if (p->kick && find_bomb_at(cx, ty) >= 0 && fabsf(p->x - center_x) < 0.40f) {
            float edge = (dy > 0) ? (p->y + BOMBER_R + step) : (p->y - BOMBER_R - step);
            if ((dy > 0 && edge >= ty) || (dy < 0 && edge <= ty + 1)) {
                bblz_kick_bomb(idx, cx, ty, 0, dy, false);
            }
        }
        bool ahead_blocked = is_tile_solid_for_bomber(cx, ty, idx);
        if (!ahead_blocked) {
            float off = center_x - p->x;
            float nudge = clampf(off, -step * 0.95f, step * 0.95f);
            p->x += nudge;
            p->y += dy * step;
        } else {
            float lim = (dy > 0) ? (ty - BOMBER_R) : (ty + 1.0f + BOMBER_R);
            float ny = p->y + dy * step;
            if ((dy > 0 && ny > lim) || (dy < 0 && ny < lim)) {
                p->y = lim;
                float off_x = p->x - center_x;
                if (off_x < -0.10f && !is_tile_solid_for_bomber(cx - 1, ty, idx) &&
                    !is_tile_solid_for_bomber(cx - 1, cy, idx)) {
                    p->x -= step * 0.85f;
                } else if (off_x > 0.10f && !is_tile_solid_for_bomber(cx + 1, ty, idx) &&
                           !is_tile_solid_for_bomber(cx + 1, cy, idx)) {
                    p->x += step * 0.85f;
                }
            } else {
                p->y = ny;
            }
        }
    }

    p->x = clampf(p->x, 1.0f + BOMBER_R, GW - 1.0f - BOMBER_R);
    p->y = clampf(p->y, 1.0f + BOMBER_R, GH - 1.0f - BOMBER_R);
}

/* Rebuild tactical AI danger map: 0=safe, 1=bomb line, 2=imminent/active flame/drop */
static void rebuild_danger_map(void)
{
    memset(G.danger, 0, sizeof(G.danger));
    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            if (G.flame[y][x].timer > 0.0f) G.danger[y][x] = 2;
        }
    }
    if (G.sd_dropping) G.danger[G.sd_drop_gy][G.sd_drop_gx] = 2;

    static const int DX[4] = {0, 0, -1, 1};
    static const int DY[4] = {-1, 1, 0, 0};
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (!G.bombs[i].active) continue;
        uint8_t lvl = (G.bombs[i].fuse < 0.90f) ? 2 : 1;
        int gx = G.bombs[i].gx, gy = G.bombs[i].gy;
        if (G.danger[gy][gx] < lvl) G.danger[gy][gx] = lvl;
        int range = clampi(G.bombs[i].fire, 1, 6);
        for (int d = 0; d < 4; d++) {
            for (int s = 1; s <= range; s++) {
                int nx = gx + DX[d] * s, ny = gy + DY[d] * s;
                if (nx < 0 || nx >= GW || ny < 0 || ny >= GH) break;
                if (G.tile[ny][nx] == T_HARD || G.tile[ny][nx] == T_SOFT) break;
                if (G.danger[ny][nx] < lvl) G.danger[ny][nx] = lvl;
            }
        }
    }
}

/* Check if planting a bomb at (bgx, bgy) still leaves a safe escape cell within 4 tiles */
static bool ai_has_escape_if_plant(int bidx, int bgx, int bgy, int fire)
{
    uint8_t sim_d[GH][GW];
    memcpy(sim_d, G.danger, sizeof(sim_d));
    sim_d[bgy][bgx] = 2;
    static const int DX[4] = {0, 0, -1, 1};
    static const int DY[4] = {-1, 1, 0, 0};
    for (int d = 0; d < 4; d++) {
        for (int s = 1; s <= fire; s++) {
            int nx = bgx + DX[d] * s, ny = bgy + DY[d] * s;
            if (nx < 0 || nx >= GW || ny < 0 || ny >= GH) break;
            if (G.tile[ny][nx] == T_HARD || G.tile[ny][nx] == T_SOFT) break;
            sim_d[ny][nx] = 2;
        }
    }
    uint8_t vis[GH][GW] = {0};
    uint8_t qx[128], qy[128], qd[128];
    int qh = 0, qt = 0;
    vis[bgy][bgx] = 1;
    qx[qt] = (uint8_t)bgx; qy[qt] = (uint8_t)bgy; qd[qt] = 0; qt++;
    while (qh < qt) {
        int x = qx[qh], y = qy[qh], dist = qd[qh]; qh++;
        if (sim_d[y][x] == 0) return true;
        if (dist >= 4) continue;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (nx <= 0 || nx >= GW - 1 || ny <= 0 || ny >= GH - 1) continue;
            if (vis[ny][nx]) continue;
            if (G.tile[ny][nx] != T_EMPTY && G.tile[ny][nx] != T_PORTAL) continue;
            if (find_bomb_at(nx, ny) >= 0) continue;
            if (G.flame[ny][nx].timer > 0.0f) continue;
            vis[ny][nx] = 1;
            qx[qt] = (uint8_t)nx; qy[qt] = (uint8_t)ny; qd[qt] = (uint8_t)(dist + 1); qt++;
        }
    }
    (void)bidx;
    return false;
}

/* BFS first step from (sx, sy) toward either safe cell (goal_mode=0) or best target (goal_mode=1) */
static bool ai_bfs_step(int bidx, int sx, int sy, int goal_mode, int *out_dx, int *out_dy)
{
    static const int DX[4] = {0, 0, -1, 1};
    static const int DY[4] = {-1, 1, 0, 0};
    uint8_t vis[GH][GW] = {0};
    uint8_t qx[128], qy[128];
    int8_t  fdx[128], fdy[128];
    uint8_t qd[128];
    int qh = 0, qt = 0;

    vis[sy][sx] = 1;
    /* Randomize initial direction order so bots don't move identically */
    int rot = rng_int(4);
    for (int k = 0; k < 4; k++) {
        int d = (k + rot) & 3;
        int nx = sx + DX[d], ny = sy + DY[d];
        if (is_tile_solid_for_bomber(nx, ny, bidx)) continue;
        if (G.flame[ny][nx].timer > 0.0f) continue;
        if (goal_mode == 1 && G.danger[ny][nx] > 0) continue;
        vis[ny][nx] = 1;
        qx[qt] = (uint8_t)nx; qy[qt] = (uint8_t)ny;
        fdx[qt] = (int8_t)DX[d]; fdy[qt] = (int8_t)DY[d];
        qd[qt] = 1; qt++;
    }

    int best_score = -9999;
    int best_dx = 0, best_dy = 0;

    while (qh < qt) {
        int x = qx[qh], y = qy[qh], dist = qd[qh];
        int8_t step_dx = fdx[qh], step_dy = fdy[qh];
        qh++;

        if (goal_mode == 0) {
            if (G.danger[y][x] == 0) {
                *out_dx = step_dx; *out_dy = step_dy;
                return true;
            }
        } else {
            int sc = -dist * 4;
            if (G.pup[y][x] != PUP_NONE && G.pup[y][x] != PUP_SKULL) sc += 45;
            /* Check adjacent soft bricks */
            for (int d = 0; d < 4; d++) {
                int ax = x + DX[d], ay = y + DY[d];
                if (ax > 0 && ax < GW - 1 && ay > 0 && ay < GH - 1 && G.tile[ay][ax] == T_SOFT) {
                    sc += 16;
                    break;
                }
            }
            /* Check proximity to rival bombers */
            for (int j = 0; j < MAX_BOMBERS; j++) {
                if (j == bidx || !G.b[j].active || !G.b[j].alive) continue;
                int md = abs((int)G.b[j].x - x) + abs((int)G.b[j].y - y);
                if (md <= 3) sc += (4 - md) * 14;
            }
            /* Center bias during Sudden Death */
            if (G.hurry) sc -= (abs(x - 5) + abs(y - 5)) * 5;
            if (sc > best_score) {
                best_score = sc;
                best_dx = step_dx;
                best_dy = step_dy;
            }
        }

        if (dist >= 6) continue;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (nx <= 0 || nx >= GW - 1 || ny <= 0 || ny >= GH - 1) continue;
            if (vis[ny][nx]) continue;
            if (G.tile[ny][nx] != T_EMPTY && G.tile[ny][nx] != T_PORTAL) continue;
            if (find_bomb_at(nx, ny) >= 0) continue;
            if (G.flame[ny][nx].timer > 0.0f) continue;
            if (goal_mode == 1 && G.danger[ny][nx] > 0) continue;
            vis[ny][nx] = 1;
            qx[qt] = (uint8_t)nx; qy[qt] = (uint8_t)ny;
            fdx[qt] = step_dx; fdy[qt] = step_dy;
            qd[qt] = (uint8_t)(dist + 1); qt++;
        }
    }

    if (goal_mode == 1 && best_score > -9000) {
        *out_dx = best_dx; *out_dy = best_dy;
        return true;
    }
    return false;
}

static void update_ai_bomber(int i, float dt)
{
    bomber_t *p = &G.b[i];
    if (!p->active || !p->alive || !p->is_ai) return;

    if (p->ai_bomb_cd > 0.0f) p->ai_bomb_cd -= dt;
    p->ai_think_t -= dt;

    int cx = clampi((int)p->x, 1, GW - 2);
    int cy = clampi((int)p->y, 1, GH - 2);

    if (p->ai_think_t <= 0.0f) {
        p->ai_think_t = 0.14f + (float)rng_int(8) * 0.01f;
        int dx = 0, dy = 0;

        if (G.danger[cy][cx] > 0) {
            /* Priority 1: Escape danger zone immediately! */
            if (ai_bfs_step(i, cx, cy, 0, &dx, &dy)) {
                p->ai_dx = (int8_t)dx;
                p->ai_dy = (int8_t)dy;
            } else {
                p->ai_dx = p->ai_dy = 0;
            }
        } else {
            /* Priority 2: Should we plant a bomb right here? */
            bool worth = false;
            static const int DX[4] = {0, 0, -1, 1};
            static const int DY[4] = {-1, 1, 0, 0};
            for (int d = 0; d < 4; d++) {
                int ax = cx + DX[d], ay = cy + DY[d];
                if (G.tile[ay][ax] == T_SOFT) worth = true;
            }
            for (int j = 0; j < MAX_BOMBERS; j++) {
                if (j == i || !G.b[j].active || !G.b[j].alive) continue;
                int md = abs((int)G.b[j].x - cx) + abs((int)G.b[j].y - cy);
                if (md <= p->fire + 1) worth = true;
            }
            if (worth && p->ai_bomb_cd <= 0.0f && count_active_bombs(i) < p->max_bombs &&
                find_bomb_at(cx, cy) < 0 && ai_has_escape_if_plant(i, cx, cy, p->fire)) {
                bblz_plant_bomb(i, cx, cy, false);
                p->ai_bomb_cd = 1.15f + (float)rng_int(6) * 0.12f;
                rebuild_danger_map();
                if (ai_bfs_step(i, cx, cy, 0, &dx, &dy)) {
                    p->ai_dx = (int8_t)dx;
                    p->ai_dy = (int8_t)dy;
                }
            } else if (ai_bfs_step(i, cx, cy, 1, &dx, &dy)) {
                /* Wait cleanly if target cell would step into active danger */
                int nx = cx + dx, ny = cy + dy;
                if (G.danger[ny][nx] == 0) {
                    p->ai_dx = (int8_t)dx;
                    p->ai_dy = (int8_t)dy;
                } else {
                    p->ai_dx = p->ai_dy = 0;
                }
            } else {
                p->ai_dx = p->ai_dy = 0;
            }
        }
    }

    if (p->ai_dx != 0 || p->ai_dy != 0) {
        int tx = cx + p->ai_dx, ty = cy + p->ai_dy;
        /* Never walk voluntarily from a safe tile into danger */
        if (G.danger[cy][cx] == 0 && tx >= 0 && tx < GW && ty >= 0 && ty < GH && G.danger[ty][tx] > 0) {
            p->ai_dx = p->ai_dy = 0;
        } else {
            move_bomber(i, (float)p->ai_dx, (float)p->ai_dy, dt);
        }
    }
}

static void update_mobs(float dt)
{
    static const int8_t DX[4] = {1, -1, 0, 0};
    static const int8_t DY[4] = {0, 0, 1, -1};

    for (int i = 0; i < MAX_MOBS; i++) {
        mob_t *m = &G.mobs[i];
        if (!m->alive) continue;
        m->anim += dt * 6.0f;
        m->think_t -= dt;

        float spd = (m->kind == MOB_SLIME) ? 2.15f : (m->kind == MOB_GHOST ? 1.55f : 1.85f);
        spd += (float)(G.round_num - 1) * 0.12f;
        float step = spd * dt;

        int cx = clampi((int)m->x, 1, GW - 2);
        int cy = clampi((int)m->y, 1, GH - 2);
        float cent_x = cx + 0.5f, cent_y = cy + 0.5f;

        bool near_center = (fabsf(m->x - cent_x) < 0.10f && fabsf(m->y - cent_y) < 0.10f);
        bool blocked = is_tile_solid_for_mob(cx + m->dx, cy + m->dy, m->kind);

        if (blocked || (near_center && m->think_t <= 0.0f)) {
            m->think_t = 0.45f + (float)rng_int(6) * 0.10f;
            int cand[4], nc = 0;
            for (int d = 0; d < 4; d++) {
                if (!is_tile_solid_for_mob(cx + DX[d], cy + DY[d], m->kind)) {
                    cand[nc++] = d;
                }
            }
            if (nc > 0) {
                int pick = cand[rng_int(nc)];
                if (m->kind == MOB_SLIME || m->kind == MOB_GHOST) {
                    /* Bias toward nearest alive bomber */
                    int best_d = 999;
                    for (int k = 0; k < nc; k++) {
                        int d = cand[k];
                        int nx = cx + DX[d], ny = cy + DY[d];
                        for (int b = 0; b < MAX_BOMBERS; b++) {
                            if (!G.b[b].active || !G.b[b].alive) continue;
                            int md = abs((int)G.b[b].x - nx) + abs((int)G.b[b].y - ny);
                            if (md < best_d) { best_d = md; pick = d; }
                        }
                    }
                }
                m->dx = DX[pick];
                m->dy = DY[pick];
                m->x = cent_x;
                m->y = cent_y;
            } else {
                m->dx = m->dy = 0;
            }
        }

        m->x += m->dx * step;
        m->y += m->dy * step;
        m->x = clampf(m->x, 1.4f, GW - 1.4f);
        m->y = clampf(m->y, 1.4f, GH - 1.4f);

        int gx = clampi((int)m->x, 1, GW - 2);
        int gy = clampi((int)m->y, 1, GH - 2);
        if (G.flame[gy][gx].timer > 0.0f) {
            m->alive = false;
            uint8_t killer = G.flame[gy][gx].owner;
            if (killer < MAX_BOMBERS) G.b[killer].score += (m->kind == MOB_GHOST ? 300 : (m->kind == MOB_SLIME ? 200 : 120));
            float sx = GRID_X0 + m->x * TILE;
            float sy = GRID_Y0 + m->y * TILE;
            bblz_spawn_parts(sx, sy, 44, 14, 58.0f);
            plat_sfx(SFX_KO);
            if (G.mp_active) mp_send_mob_kill((uint8_t)i);
            continue;
        }

        /* Contact damage against local bomber (and AI) */
        for (int b = 0; b < MAX_BOMBERS; b++) {
            if (!G.b[b].active || !G.b[b].alive || G.b[b].is_remote) continue;
            float ddx = G.b[b].x - m->x;
            float ddy = G.b[b].y - m->y;
            if (ddx * ddx + ddy * ddy < 0.36f) {
                bblz_kill_bomber(b, -1, false);
            }
        }
    }
}

/* Advance Sudden Death clockwise inward spiral of indestructible steel blocks */
static void update_sudden_death(float dt)
{
    if (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) return;
    if (!G.hurry && G.round_time <= HURRY_AT) {
        G.hurry = true;
        bblz_set_banner("HURRY UP!", "WALLS CLOSING IN!", 1.8f);
        plat_sfx(SFX_HURRY);
    }
    if (!G.hurry) return;

    if (G.sd_dropping) {
        G.sd_drop_t -= dt;
        if (G.sd_drop_t <= 0.0f) {
            G.sd_dropping = false;
            int gx = G.sd_drop_gx, gy = G.sd_drop_gy;
            G.tile[gy][gx] = T_HARD;
            G.pup[gy][gx] = PUP_NONE;
            G.hidden_pup[gy][gx] = PUP_NONE;
            int bi = find_bomb_at(gx, gy);
            if (bi >= 0) G.bombs[bi].active = false;
            float sx = GRID_X0 + gx * TILE + TILE * 0.5f;
            float sy = GRID_Y0 + gy * TILE + TILE * 0.5f;
            bblz_spawn_parts(sx, sy, 14, 8, 44.0f);
            G.shake_t = fmaxf(G.shake_t, 0.14f);
            plat_sfx(SFX_BLOCK_DROP);
            for (int i = 0; i < MAX_BOMBERS; i++) {
                if (!G.b[i].active || !G.b[i].alive || G.b[i].is_remote) continue;
                if ((int)G.b[i].x == gx && (int)G.b[i].y == gy) {
                    G.b[i].shield = false; /* Crushed by steel block! */
                    G.b[i].inv_t = 0;
                    bblz_kill_bomber(i, -1, false);
                }
            }
        }
        return;
    }

    G.sd_acc += dt;
    if (G.sd_acc >= 0.42f && G.sd_minx <= G.sd_maxx && G.sd_miny <= G.sd_maxy) {
        G.sd_acc = 0;
        /* Leave center 3x3 open until the very end (stop at inner ring 3..7) */
        if (G.sd_minx <= 3 && G.sd_miny <= 3) {
            G.sd_dropping = true;
            G.sd_drop_gx = G.sd_x;
            G.sd_drop_gy = G.sd_y;
            G.sd_drop_t = 0.35f;

            /* Advance spiral pointer */
            int nx = G.sd_x + G.sd_dx, ny = G.sd_y + G.sd_dy;
            if (G.sd_dx == 1 && nx > G.sd_maxx) { G.sd_miny++; G.sd_dx = 0; G.sd_dy = 1; }
            else if (G.sd_dy == 1 && ny > G.sd_maxy) { G.sd_maxx--; G.sd_dx = -1; G.sd_dy = 0; }
            else if (G.sd_dx == -1 && nx < G.sd_minx) { G.sd_maxy--; G.sd_dx = 0; G.sd_dy = -1; }
            else if (G.sd_dy == -1 && ny < G.sd_miny) { G.sd_minx++; G.sd_dx = 1; G.sd_dy = 0; }
            G.sd_x += G.sd_dx;
            G.sd_y += G.sd_dy;
        }
    }
}

static void handle_title_tap(float x, float y)
{
    if (hit_rect(x, y, 44, 112, 144, 24)) {
        /* VS BATTLE 1P */
        plat_sfx(SFX_TAP);
        mp_stop();
        bblz_start_match(MODE_VS_1P, plat_rand() | 1u);
    } else if (hit_rect(x, y, 36, 142, 77, 24)) {
        /* 2P BLE MULTIPLAYER LOBBY */
        plat_sfx(SFX_TAP);
        G.st = ST_LOBBY;
        mp_start_auto();
    } else if (hit_rect(x, y, 119, 142, 77, 24)) {
        /* STORY ADVENTURE 1P */
        plat_sfx(SFX_TAP);
        mp_stop();
        bblz_start_match(MODE_STORY_1P, plat_rand() | 1u);
    } else if (hit_rect(x, y, 56, 173, 120, 20)) {
        /* Cycle Arena Theme */
        G.theme = (uint8_t)((G.theme + 1) % THEME_COUNT);
        G.save.theme = G.theme;
        draw_sync_theme_palette();
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    }
}

static void handle_lobby_tap(float x, float y)
{
    if (hit_rect(x, y, 42, 108, 148, 22)) {
        /* Cycle BLE mode: VS 4P -> 1V1 DUEL -> CO-OP */
        if (!G.save.ble_coop && !G.save.duel_1v1) { G.save.duel_1v1 = 1; }
        else if (!G.save.ble_coop && G.save.duel_1v1) { G.save.ble_coop = 1; G.save.duel_1v1 = 0; }
        else { G.save.ble_coop = 0; G.save.duel_1v1 = 0; }
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 48, 135, 136, 21)) {
        G.theme = (uint8_t)((G.theme + 1) % THEME_COUNT);
        G.save.theme = G.theme;
        draw_sync_theme_palette();
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 36, 162, 50, 20)) {
        mp_start_auto();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 91, 162, 50, 20)) {
        mp_start_role(true);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 146, 162, 50, 20)) {
        mp_start_role(false);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 78, 189, 76, 19)) {
        mp_stop();
        G.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_pause_tap(float x, float y)
{
    if (hit_rect(x, y, 52, 54, 128, 21)) {
        G.st = ST_PLAY;
        G.gyro_need_zero = true;
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 46, 80, 140, 20)) {
        G.theme = (uint8_t)((G.theme + 1) % THEME_COUNT);
        G.save.theme = G.theme;
        draw_sync_theme_palette();
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 46, 105, 140, 20)) {
        G.save.sound_mode = (uint8_t)((G.save.sound_mode + 1) % 3);
        plat_set_volume_mode(G.save.sound_mode);
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 46, 130, 67, 20)) {
        G.save.gyro_on ^= 1u;
        G.gyro_need_zero = true;
        bblz_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 119, 130, 67, 20)) {
        G.gyro_need_zero = true;
        bblz_set_banner("TILT ZEROED", NULL, 0.9f);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 48, 156, 66, 20)) {
        plat_sfx(SFX_TAP);
        bblz_start_match(G.mode, plat_rand() | 1u);
    } else if (hit_rect(x, y, 118, 156, 66, 20)) {
        mp_stop();
        G.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 62, 183, 108, 20)) {
        bblz_save_persist();
        plat_open_library();
    }
}

static void handle_gameover_tap(float x, float y)
{
    if (hit_rect(x, y, 46, 156, 67, 24)) {
        plat_sfx(SFX_TAP);
        uint32_t seed = plat_rand() | 1u;
        bblz_start_match(G.mode, seed);
        if (G.mp_active && G.mp_is_host && G.mp_state == PLAT_MP_CONNECTED) mp_send_start(seed);
    } else if (hit_rect(x, y, 119, 156, 67, 24)) {
        mp_stop();
        G.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void drop_local_bomb(void)
{
    bomber_t *p = &G.b[G.local_idx];
    if (!p->active || !p->alive) return;
    int gx = clampi((int)p->x, 1, GW - 2);
    int gy = clampi((int)p->y, 1, GH - 2);
    bblz_plant_bomb(G.local_idx, gx, gy, false);
}

static void handle_set(int field, int val)
{
    switch (field) {
    case SET_MODE:
        if (val == 0) { mp_stop(); bblz_start_match(MODE_VS_1P, plat_rand() | 1u); }
        else if (val == 1) { mp_stop(); bblz_start_match(MODE_STORY_1P, plat_rand() | 1u); }
        else if (val == 2) { G.save.ble_coop = 0; G.st = ST_LOBBY; mp_start_auto(); }
        else if (val == 3) { G.save.ble_coop = 1; G.st = ST_LOBBY; mp_start_auto(); }
        break;
    case SET_THEME:
        G.theme = (uint8_t)(clampi(val, 0, THEME_COUNT - 1));
        G.save.theme = G.theme;
        draw_sync_theme_palette();
        break;
    case SET_DUEL:
        G.save.duel_1v1 = val ? 1 : 0;
        break;
    case SET_STAGE:
        G.round_num = (uint8_t)clampi(val, 1, 9);
        bblz_start_round(plat_rand() | 1u);
        break;
    case SET_SOUND:
        G.save.sound_mode = (uint8_t)clampi(val, 0, 2);
        plat_set_volume_mode(G.save.sound_mode);
        break;
    case SET_GYRO:
        G.save.gyro_on = val ? 1 : 0;
        G.gyro_need_zero = true;
        break;
    case SET_HURRY:
        if (G.st == ST_PLAY) { G.round_time = HURRY_AT; }
        break;
    case SET_POWERUP:
        if (G.st == ST_PLAY) {
            bomber_t *p = &G.b[G.local_idx];
            if (p->max_bombs < 4) p->max_bombs++;
            if (p->fire < 4) p->fire++;
            if (p->speed < 2) p->speed++;
            p->kick = true;
            p->shield = true;
        }
        break;
    default:
        break;
    }
}

static void process_events(void)
{
    while (1) {
        game_ev_t ev;
        bool has = false;
        plat_lock();
        if (s_qh != s_qt) {
            ev = s_q[s_qh];
            s_qh = (s_qh + 1) % QLEN;
            has = true;
        }
        plat_unlock();
        if (!has) break;

        switch (ev.type) {
        case EV_SET:
            handle_set(ev.a, ev.b);
            break;
        case EV_PWR_HOLD:
            bblz_save_persist();
            plat_power_off();
            break;
        case EV_PWR_TAP:
            if (G.st == ST_PLAY || G.st == ST_READY) {
                G.st = ST_PAUSE;
                G.t_down = false;
                G.t_dragging = false;
                plat_sfx(SFX_TAP);
            } else if (G.st == ST_PAUSE) {
                G.st = ST_PLAY;
                G.gyro_need_zero = true;
                plat_sfx(SFX_TAP);
            } else if (G.st == ST_LOBBY) {
                mp_stop();
                G.st = ST_TITLE;
                plat_sfx(SFX_TAP);
            } else if (G.st == ST_TITLE) {
                bblz_save_persist();
                plat_open_library();
            } else if (G.st == ST_GAMEOVER) {
                mp_stop();
                G.st = ST_TITLE;
                plat_sfx(SFX_TAP);
            }
            break;
        case EV_BOOT_DOWN:
            G.boot_down = true;
            if (G.st == ST_PLAY) {
                drop_local_bomb();
            } else if (G.st == ST_TITLE) {
                plat_sfx(SFX_TAP);
                bblz_start_match(MODE_VS_1P, plat_rand() | 1u);
            } else if (G.st == ST_GAMEOVER) {
                plat_sfx(SFX_TAP);
                uint32_t seed = plat_rand() | 1u;
                bblz_start_match(G.mode, seed);
                if (G.mp_active && G.mp_is_host && G.mp_state == PLAT_MP_CONNECTED) mp_send_start(seed);
            }
            break;
        case EV_BOOT_UP:
            G.boot_down = false;
            break;
        case EV_TOUCH_DOWN:
            G.t_down = true;
            G.t_x0 = G.t_x = ev.x;
            G.t_y0 = G.t_y = ev.y;
            G.t_down_t = G.t;
            G.t_dragging = false;
            G.t_bomb_btn = false;
            if (G.st == ST_TITLE) {
                handle_title_tap(ev.x, ev.y);
            } else if (G.st == ST_LOBBY) {
                handle_lobby_tap(ev.x, ev.y);
            } else if (G.st == ST_PAUSE) {
                handle_pause_tap(ev.x, ev.y);
            } else if (G.st == ST_GAMEOVER) {
                handle_gameover_tap(ev.x, ev.y);
            } else if (G.st == ST_PLAY) {
                /* Instant 0ms bomb drop when tapping the bottom BOMB pill! */
                if (ev.x >= 112.0f && ev.y >= 193.0f) {
                    G.t_bomb_btn = true;
                    drop_local_bomb();
                }
            }
            break;
        case EV_TOUCH_MOVE:
            G.t_x = ev.x;
            G.t_y = ev.y;
            if (G.t_down && !G.t_bomb_btn) {
                float ddx = G.t_x - G.t_x0, ddy = G.t_y - G.t_y0;
                if (ddx * ddx + ddy * ddy >= 64.0f) G.t_dragging = true;
            }
            break;
        case EV_TOUCH_UP:
            if (G.st == ST_PLAY && G.t_down && !G.t_bomb_btn && !G.t_dragging && (G.t - G.t_down_t) < 0.28f) {
                /* Quick tap anywhere on the arena drops a bomb! */
                drop_local_bomb();
            }
            G.t_down = false;
            G.t_dragging = false;
            G.t_bomb_btn = false;
            break;
        default:
            break;
        }
    }
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    G.rng = plat_rand() | 1u;

    bblz_save_t tmp = {0};
    if (plat_load(&tmp, sizeof(tmp)) == sizeof(tmp) && tmp.magic == SAVE_MAGIC) {
        G.save = tmp;
    } else {
        G.save.magic = SAVE_MAGIC;
        G.save.theme = THEME_CLASSIC;
        G.save.sound_mode = 2;
        G.save.gyro_on = 1;
        G.save.duel_1v1 = 0;
        G.save.ble_coop = 0;
    }
    G.theme = G.save.theme % THEME_COUNT;
    plat_set_volume_mode(G.save.sound_mode);
    G.st = ST_TITLE;
    G.gyro_need_zero = true;
    draw_init();
    draw_sync_theme_palette();
}

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int next = (s_qt + 1) % QLEN;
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

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt < 0.0005f) dt = 0.0005f;
    if (dt > 0.05f) dt = 0.05f;
    G.t = t;
    G.dt = dt;

    process_events();
    mp_tick(dt);

    if (G.banner_t > 0.0f) G.banner_t = fmaxf(0.0f, G.banner_t - dt);
    if (G.shake_t > 0.0f)  G.shake_t  = fmaxf(0.0f, G.shake_t - dt);
    if (G.flash_t > 0.0f)  G.flash_t  = fmaxf(0.0f, G.flash_t - dt);

    /* Update particles */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (G.parts[i].life <= 0.0f) continue;
        G.parts[i].life -= dt;
        G.parts[i].x += G.parts[i].vx * dt;
        G.parts[i].y += G.parts[i].vy * dt;
        G.parts[i].vx *= 0.92f;
        G.parts[i].vy *= 0.92f;
    }

    if (G.st == ST_READY) {
        if (m && m->valid && G.gyro_need_zero) {
            G.gx0 = m->gx; G.gy0 = m->gy; G.gyro_need_zero = false;
        }
        G.state_t -= dt;
        if (G.state_t <= 0.0f) G.st = ST_PLAY;
        return;
    }

    if (G.st == ST_ROUND_END) {
        G.state_t -= dt;
        if (G.state_t <= 0.0f) {
            bool is_story = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP);
            if (!is_story) {
                /* Check if anyone reached WINS_TO_CUP */
                int champ = -1;
                for (int i = 0; i < MAX_BOMBERS; i++) {
                    if (G.b[i].active && G.b[i].wins >= WINS_TO_CUP) { champ = i; break; }
                }
                if (champ >= 0) {
                    G.match_winner = (int8_t)champ;
                    if (champ == G.local_idx) {
                        if (G.mode == MODE_BLE_VS) G.save.ble_wins++;
                        else G.save.vs_wins++;
                    }
                    if (G.b[G.local_idx].score > G.save.best_score) {
                        G.save.best_score = G.b[G.local_idx].score;
                        G.new_best = true;
                    }
                    bblz_save_persist();
                    G.st = ST_GAMEOVER;
                } else {
                    G.round_num++;
                    /* Rotate theme every round for variety! */
                    G.theme = (uint8_t)((G.theme + 1) % THEME_COUNT);
                    draw_sync_theme_palette();
                    if (!G.mp_active || G.mp_is_host) {
                        uint32_t seed = plat_rand() | 1u;
                        bblz_start_round(seed);
                        if (G.mp_active && G.mp_is_host) mp_send_round(seed);
                    }
                }
            } else {
                if (G.round_winner == 4) {
                    G.round_num++;
                    G.theme = (uint8_t)((G.round_num - 1) % THEME_COUNT);
                    draw_sync_theme_palette();
                    if (!G.mp_active || G.mp_is_host) {
                        uint32_t seed = plat_rand() | 1u;
                        bblz_start_round(seed);
                        if (G.mp_active && G.mp_is_host) mp_send_round(seed);
                    }
                } else {
                    if (G.b[G.local_idx].score > G.save.best_score) {
                        G.save.best_score = G.b[G.local_idx].score;
                        G.new_best = true;
                    }
                    bblz_save_persist();
                    G.st = ST_GAMEOVER;
                }
            }
        }
        return;
    }

    if (G.st != ST_PLAY) return;

    /* 1. Local bomber steering: Touch Drag overrides Gyro Tilt seamlessly */
    float mx = 0.0f, my = 0.0f;
    if (G.t_down && G.t_dragging && !G.t_bomb_btn) {
        mx = G.t_x - G.t_x0;
        my = G.t_y - G.t_y0;
    } else if (G.save.gyro_on && m && m->valid) {
        if (G.gyro_need_zero) {
            G.gx0 = m->gx; G.gy0 = m->gy; G.gyro_need_zero = false;
        }
        float gx = m->gx - G.gx0;
        float gy = m->gy - G.gy0;
        if (fabsf(gx) > 0.11f || fabsf(gy) > 0.11f) {
            mx = gx;
            my = gy;
        }
    }
    move_bomber(G.local_idx, mx, my, dt);

    /* Smooth interpolation for remote BLE bombers */
    for (int i = 0; i < MAX_BOMBERS; i++) {
        if (!G.b[i].active) continue;
        if (G.b[i].inv_t > 0.0f) G.b[i].inv_t = fmaxf(0.0f, G.b[i].inv_t - dt);
        if (G.b[i].ko_t > 0.0f)  G.b[i].ko_t  = fmaxf(0.0f, G.b[i].ko_t - dt);
        if (G.b[i].curse_t > 0.0f) {
            G.b[i].curse_t = fmaxf(0.0f, G.b[i].curse_t - dt);
            if (i == G.local_idx && G.b[i].alive && G.b[i].curse_kind == 2) {
                drop_local_bomb();
            }
        }
        if (G.b[i].is_remote && G.b[i].alive) {
            float ddx = G.b[i].rx - G.b[i].x;
            float ddy = G.b[i].ry - G.b[i].y;
            float dist = sqrtf(ddx * ddx + ddy * ddy);
            float alpha = fminf(1.0f, dt * 18.0f);
            G.b[i].x += ddx * alpha;
            G.b[i].y += ddy * alpha;
            if (dist > 0.02f) G.b[i].anim += dist * 8.0f;
        }
    }

    /* 2. Rebuild danger map & run smart AI bombers */
    rebuild_danger_map();
    for (int i = 0; i < MAX_BOMBERS; i++) {
        if (G.b[i].active && G.b[i].is_ai && !G.b[i].is_remote) {
            update_ai_bomber(i, dt);
        }
    }

    /* 3. Update active bombs (sliding kicks, pass-through clearing & fuses!) */
    for (int i = 0; i < MAX_BOMBS; i++) {
        bomb_t *bm = &G.bombs[i];
        if (!bm->active) continue;

        /* Update pass-through bits once bomber clears the bomb tile */
        for (int b = 0; b < MAX_BOMBERS; b++) {
            if (!(bm->pass_mask & (1u << b))) continue;
            if (!G.b[b].alive ||
                fabsf(G.b[b].x - (bm->gx + 0.5f)) > 0.78f ||
                fabsf(G.b[b].y - (bm->gy + 0.5f)) > 0.78f) {
                bm->pass_mask &= (uint8_t)~(1u << b);
            }
        }

        /* Sliding kicked bomb physics */
        if (bm->kdx != 0 || bm->kdy != 0) {
            float spd = 6.8f * dt;
            float nx = bm->x + bm->kdx * spd;
            float ny = bm->y + bm->kdy * spd;
            int ngx = clampi((int)nx, 0, GW - 1);
            int ngy = clampi((int)ny, 0, GH - 1);
            int lead_x = clampi((int)(nx + bm->kdx * 0.45f), 0, GW - 1);
            int lead_y = clampi((int)(ny + bm->kdy * 0.45f), 0, GH - 1);
            bool hit = false;
            if (G.tile[lead_y][lead_x] == T_HARD || G.tile[lead_y][lead_x] == T_SOFT) hit = true;
            int ob = find_bomb_at(lead_x, lead_y);
            if (ob >= 0 && ob != i) hit = true;
            for (int b = 0; b < MAX_BOMBERS && !hit; b++) {
                if (!G.b[b].active || !G.b[b].alive) continue;
                if (fabsf(G.b[b].x - nx) < 0.65f && fabsf(G.b[b].y - ny) < 0.65f) hit = true;
            }
            if (hit) {
                bm->kdx = bm->kdy = 0;
                bm->x = bm->gx + 0.5f;
                bm->y = bm->gy + 0.5f;
            } else {
                bm->x = nx;
                bm->y = ny;
                bm->gx = (uint8_t)ngx;
                bm->gy = (uint8_t)ngy;
            }
        }

        bm->fuse -= dt;
        if (bm->fuse <= 0.0f) {
            detonate_bomb(i, false);
        }
    }

    /* 4. Update crumbling bricks (reveal hidden power-ups or Warp Portal safely!) & flames */
    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            if (G.crumble[y][x] > 0.0f) {
                G.crumble[y][x] -= dt;
                if (G.crumble[y][x] <= 0.0f) {
                    G.crumble[y][x] = 0.0f;
                    if (G.hidden_pup[y][x] != PUP_NONE) {
                        G.pup[y][x] = G.hidden_pup[y][x];
                        G.hidden_pup[y][x] = PUP_NONE;
                    }
                    if ((G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) &&
                        x == G.portal_gx && y == G.portal_gy) {
                        G.tile[y][x] = T_PORTAL;
                        G.portal_open = true;
                        bblz_set_banner("PORTAL FOUND!", "CLEAR MOBS & WARP", 1.3f);
                    }
                }
            }
            if (G.flame[y][x].timer > 0.0f) {
                G.flame[y][x].timer -= dt;
                if (G.flame[y][x].timer <= 0.0f) {
                    G.flame[y][x].timer = 0.0f;
                    G.flame[y][x].shape = FL_NONE;
                }
            }
        }
    }

    /* 5. Bomber interactions: power-up pickups, skull curse tag, flame hits, respawn */
    for (int i = 0; i < MAX_BOMBERS; i++) {
        bomber_t *p = &G.b[i];
        if (!p->active) continue;

        /* Auto-respawn in Story/Co-Op if lives remain */
        if (!p->alive && (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) &&
            p->lives > 0 && p->ko_t <= 0.0f && !p->is_remote) {
            reset_bomber_for_round(i, false);
            p->inv_t = 2.4f;
            continue;
        }
        if (!p->alive) continue;

        int gx = clampi((int)p->x, 1, GW - 2);
        int gy = clampi((int)p->y, 1, GH - 2);

        /* Power-up pickup */
        if (G.pup[gy][gx] != PUP_NONE && (!p->is_remote)) {
            bblz_apply_pickup(i, gx, gy, G.pup[gy][gx], false);
        }

        /* Transferable Skull Curse tag on bump! */
        if (p->curse_t > 0.0f && !p->is_remote) {
            for (int j = 0; j < MAX_BOMBERS; j++) {
                if (j == i || !G.b[j].active || !G.b[j].alive || G.b[j].curse_t > 0.0f) continue;
                float ddx = G.b[j].x - p->x, ddy = G.b[j].y - p->y;
                if (ddx * ddx + ddy * ddy < 0.42f) {
                    G.b[j].curse_t = p->curse_t;
                    G.b[j].curse_kind = p->curse_kind;
                    p->curse_t = 0.0f;
                    plat_sfx(SFX_CURSE);
                }
            }
        }

        /* Flame hit detection */
        if (!p->is_remote && G.flame[gy][gx].timer > 0.05f) {
            bblz_kill_bomber(i, (int)G.flame[gy][gx].owner, false);
        }
    }

    /* 6. Adventure monsters & Sudden Death timer */
    G.round_time = fmaxf(0.0f, G.round_time - dt);
    if (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) {
        update_mobs(dt);
    } else {
        update_sudden_death(dt);
    }

    /* 7. Round end checks (Host authoritative in BLE) */
    if (G.mp_active && !G.mp_is_host) return;

    if (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP) {
        int alive_mobs = 0;
        for (int i = 0; i < MAX_MOBS; i++) if (G.mobs[i].alive) alive_mobs++;
        int alive_or_lives = 0;
        bool on_portal = false;
        for (int i = 0; i < MAX_BOMBERS; i++) {
            if (!G.b[i].active) continue;
            if (G.b[i].alive || G.b[i].lives > 0) alive_or_lives++;
            if (G.b[i].alive && G.portal_open &&
                (int)G.b[i].x == G.portal_gx && (int)G.b[i].y == G.portal_gy) {
                on_portal = true;
            }
        }
        if (alive_mobs == 0 && on_portal) {
            finish_round(4, false);
        } else if (alive_or_lives == 0 || G.round_time <= 0.0f) {
            finish_round(-1, false);
        }
    } else {
        int alive_n = 0, last_alive = -1;
        for (int i = 0; i < MAX_BOMBERS; i++) {
            if (G.b[i].active && G.b[i].alive) { alive_n++; last_alive = i; }
        }
        if (alive_n <= 1) {
            finish_round((int8_t)(alive_n == 1 ? last_alive : -1), false);
        } else if (G.round_time <= 0.0f) {
            finish_round(-1, false);
        }
    }
}

void game_frame_begin(void) { draw_prepare(); }
uint32_t game_palette_gen(void) { return G.pal_gen; }
int game_brightness(void) { return 235; }
int game_frame_ms(void) { return 16; }

void game_sound_state(game_sound_t *out)
{
    out->title = (G.st == ST_TITLE);
    out->lobby = (G.st == ST_LOBBY);
    out->playing = (G.st == ST_PLAY || G.st == ST_READY);
    out->paused = (G.st == ST_PAUSE);
    out->gameover = (G.st == ST_GAMEOVER);
    out->hurry = G.hurry;
    out->mode = (uint8_t)G.mode;
    out->theme = G.theme;
    out->sound_mode = G.save.sound_mode;
}

void game_status(char *out, size_t n)
{
    static const char *const STN[] = {"TITLE", "LOBBY", "READY", "PLAY", "ROUND_END", "PAUSE", "GAMEOVER"};
    static const char *const MDN[] = {"VS1P", "STORY", "BLE_VS", "BLE_COOP"};
    int bombs_n = 0, mobs_n = 0, alive_b = 0;
    for (int i = 0; i < MAX_BOMBS; i++) if (G.bombs[i].active) bombs_n++;
    for (int i = 0; i < MAX_MOBS; i++) if (G.mobs[i].alive) mobs_n++;
    for (int i = 0; i < MAX_BOMBERS; i++) if (G.b[i].active && G.b[i].alive) alive_b++;
    const bomber_t *lp = &G.b[G.local_idx];
    snprintf(out, n,
             "st=%s mode=%s rnd=%d thm=%d t=%.1f alive=%d bombs=%d mobs=%d p%d=(%.2f,%.2f) B%d/F%d/S%d sc=%lu wins=%d mp=%d",
             STN[G.st], MDN[G.mode], G.round_num, G.theme, G.round_time,
             alive_b, bombs_n, mobs_n, G.local_idx + 1, lp->x, lp->y,
             lp->max_bombs, lp->fire, lp->speed, (unsigned long)lp->score, lp->wins, (int)G.mp_state);
}
