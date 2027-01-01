// NEON STRAY — Walled Alley 99: Multi-Level 3D Cyberpunk Alley Layout & Bottle Physics.
#include "world.h"

#include <math.h>
#include <string.h>

static void set_cell(alley_world_t *w, int tx, int ty, tile_kind_t k, float z, uint8_t neon, uint8_t deco)
{
    if (tx < 0 || tx >= WORLD_W || ty < 0 || ty >= WORLD_H) return;
    w->cells[ty][tx].kind = (uint8_t)k;
    w->cells[ty][tx].z = z;
    w->cells[ty][tx].neon_col = neon;
    w->cells[ty][tx].deco = deco;
}

static void add_spot(alley_world_t *w, float x, float y, float z, spot_kind_t kind)
{
    if (w->nspots >= MAX_SPOTS) return;
    world_spot_t *s = &w->spots[w->nspots++];
    s->x = x; s->y = y; s->z = z;
    s->kind = kind;
    s->occupant = -1;
}

static void add_bottle(alley_world_t *w, float x, float y, float z, uint8_t color)
{
    if (w->nbottles >= MAX_BOTTLES) return;
    bottle_t *b = &w->bottles[w->nbottles++];
    memset(b, 0, sizeof(*b));
    b->x = b->home_x = x;
    b->y = b->home_y = y;
    b->z = b->home_z = z;
    b->color = color;
}

void world_init(alley_world_t *w)
{
    memset(w, 0, sizeof(*w));

    /* Base wet cyberpunk cobblestone alley (z = 0.0) */
    for (int y = 0; y < WORLD_H; y++) {
        for (int x = 0; x < WORLD_W; x++) {
            set_cell(w, x, y, TILE_ALLEY, 0.0f, 0, (uint8_t)((x * 7 + y * 13) & 7));
        }
    }

    /* Perimeter Walled City 99 neon brick walls on back edges (tx=0, ty=0) */
    for (int i = 0; i < WORLD_W; i++) {
        set_cell(w, i, 0, TILE_WALL, 4.2f, (i == 4 || i == 11) ? 2 : (i == 8 ? 1 : 0), (uint8_t)(i & 3));
        set_cell(w, 0, i, TILE_WALL, 4.2f, (i == 5 || i == 10) ? 1 : (i == 3 ? 3 : 0), (uint8_t)(i & 3));
    }
    /* Low alley boundary walls on far outer edges */
    for (int i = 0; i < WORLD_W; i++) {
        set_cell(w, i, WORLD_H - 1, TILE_WALL, 4.2f, (i == 7) ? 3 : 0, 0);
        set_cell(w, WORLD_W - 1, i, TILE_WALL, 4.2f, (i == 6) ? 2 : 0, 0);
    }

    /* --- 1. NORTHWEST NEON ROOFTOP CLUSTER (Stepped Stray Traversal: Street -> Crate -> AC -> Rooftop!) --- */
    /* High Kowloon Rooftop (z = 2.8) */
    set_cell(w, 1, 1, TILE_ROOF,      2.8f, 2, 1);
    set_cell(w, 2, 1, TILE_ROOF,      2.8f, 2, 2);
    set_cell(w, 3, 1, TILE_SLEEP_BOX, 2.8f, 3, 1); /* Cozy rooftop sleep cushion! */
    set_cell(w, 1, 2, TILE_ROOF,      2.8f, 1, 1);
    set_cell(w, 2, 2, TILE_ROOF,      2.8f, 0, 0);
    /* Mid-level AC units & metal awnings leading up to NW roof (z = 1.8 .. 2.0) */
    set_cell(w, 3, 2, TILE_AWNING,    2.0f, 1, 1);
    set_cell(w, 4, 2, TILE_AC_UNIT,   1.8f, 1, 2);
    set_cell(w, 2, 3, TILE_AC_UNIT,   1.8f, 2, 2);
    /* Low crates & dumpster step-ups (z = 1.0 .. 1.2) */
    set_cell(w, 4, 3, TILE_CRATE,     1.0f, 0, 1);
    set_cell(w, 5, 3, TILE_CRATE,     1.0f, 0, 0);
    set_cell(w, 2, 4, TILE_DUMPSTER,  1.1f, 4, 1);

    /* --- 2. NORTHEAST CYBERPUNK MARKET BALCONY & CATWALK PIPE (z = 1.0 -> 2.0 -> 2.8) --- */
    set_cell(w, 10, 1, TILE_ROOF,     2.8f, 1, 1);
    set_cell(w, 11, 1, TILE_ROOF,     2.8f, 2, 2);
    set_cell(w, 12, 1, TILE_ROOF,     2.8f, 2, 1);
    set_cell(w, 13, 1, TILE_ROOF,     2.8f, 3, 0);
    set_cell(w, 11, 2, TILE_AWNING,   2.0f, 2, 1);
    set_cell(w, 12, 2, TILE_AWNING,   2.0f, 1, 1);
    set_cell(w, 13, 2, TILE_VENDING,  1.8f, 1, 3); /* Glowing neon drink machine! */
    set_cell(w, 10, 2, TILE_PIPE,     2.0f, 3, 0); /* Narrow Stray catwalk pipe! */
    set_cell(w,  9, 2, TILE_PIPE,     2.0f, 3, 0);
    set_cell(w,  8, 2, TILE_PIPE,     2.0f, 3, 0);
    set_cell(w,  7, 2, TILE_AC_UNIT,  1.8f, 1, 2); /* Connects NW & NE upper routes! */
    set_cell(w,  6, 2, TILE_AC_UNIT,  1.8f, 2, 2);
    set_cell(w,  5, 2, TILE_AWNING,   2.0f, 1, 1);
    set_cell(w, 11, 3, TILE_CRATE,    1.0f, 0, 1);
    set_cell(w, 12, 3, TILE_CRATE,    1.0f, 0, 0);

    /* --- 3. CENTRAL PLAZA (HD-2D Kowloon Diorama Focal Area: Vending Machine, Lantern Awnings, Ferns, Puddles, Rugs!) --- */
    /* Iconic glowing retro Japanese drink vending machine + warm lantern awnings framing center plaza! */
    set_cell(w,  4,  4, TILE_VENDING, 1.8f, 1, 3);
    set_cell(w,  3,  4, TILE_AWNING,  2.0f, 3, 1); /* Corrugated tin awning + glowing amber paper lantern! */
    set_cell(w,  3,  5, TILE_CRATE,   1.0f, 0, 1); /* Golden-oak crate with lush potted alley fern! */
    set_cell(w,  6,  3, TILE_AWNING,  2.0f, 2, 1); /* Pink neon sign + lantern awning */
    set_cell(w,  7,  4, TILE_CRATE,   1.0f, 0, 1); /* Stepping crate + fern on east side */

    /* Glowing cyan/pink/amber rain puddles reflecting neon signs & paper lanterns */
    set_cell(w,  6,  6, TILE_PUDDLE,  0.0f, 1, 1);
    set_cell(w,  7,  6, TILE_PUDDLE,  0.0f, 2, 1);
    set_cell(w,  6,  7, TILE_PUDDLE,  0.0f, 3, 0);
    set_cell(w,  9,  9, TILE_PUDDLE,  0.0f, 2, 1);
    set_cell(w, 10,  9, TILE_PUDDLE,  0.0f, 1, 1);
    set_cell(w,  4, 10, TILE_PUDDLE,  0.0f, 3, 0);

    /* Cozy Woven Crimson-Gold Persian Alley Rugs (Stray iconic rug scratching & lounging!) */
    set_cell(w,  8,  5, TILE_RUG,     0.05f, 2, 1);
    set_cell(w,  7,  8, TILE_RUG,     0.05f, 2, 1);
    set_cell(w,  8,  8, TILE_RUG,     0.05f, 3, 1);
    set_cell(w,  5,  9, TILE_RUG,     0.05f, 3, 1);
    set_cell(w, 11,  7, TILE_RUG,     0.05f, 1, 1);

    /* Cozy Cardboard Sleep Boxes & Warm Alley Cushions */
    set_cell(w,  4,  7, TILE_SLEEP_BOX, 0.15f, 3, 0);
    set_cell(w, 12,  5, TILE_SLEEP_BOX, 0.15f, 2, 0);

    /* --- 4. SOUTHWEST & SOUTHEAST ALLEY STEPPING CRATES + OVERLOOKS --- */
    set_cell(w,  1,  9, TILE_AWNING,  2.0f, 3, 1);
    set_cell(w,  1, 10, TILE_AWNING,  2.0f, 2, 1);
    set_cell(w,  2, 10, TILE_CRATE,   1.0f, 0, 1);
    set_cell(w,  1, 11, TILE_SLEEP_BOX, 2.0f, 1, 1); /* Cozy balcony bed */

    set_cell(w, 13,  9, TILE_DUMPSTER, 1.1f, 4, 1);
    set_cell(w, 13, 10, TILE_AC_UNIT,  1.8f, 1, 2);
    set_cell(w, 12, 11, TILE_CRATE,    1.0f, 0, 1);
    set_cell(w,  8, 12, TILE_CRATE,    1.0f, 0, 0);
    set_cell(w,  7, 12, TILE_CRATE,    1.0f, 0, 1);
    set_cell(w,  8, 13, TILE_AWNING,   2.0f, 2, 1);

    /* Register Cozy Sleep, Scratch & Rooftop Vantage Spots for Autonomous Cat Ecosystem */
    add_spot(w,  3.5f,  1.5f, 2.8f,  SPOT_SLEEP);
    add_spot(w,  4.5f,  7.5f, 0.15f, SPOT_SLEEP);
    add_spot(w, 12.5f,  5.5f, 0.15f, SPOT_SLEEP);
    add_spot(w,  1.5f, 11.5f, 2.0f,  SPOT_SLEEP);
    add_spot(w,  8.5f,  5.5f, 0.05f, SPOT_SCRATCH);
    add_spot(w,  5.5f,  9.5f, 0.05f, SPOT_SCRATCH);
    add_spot(w, 11.5f,  7.5f, 0.05f, SPOT_SCRATCH);
    add_spot(w, 11.5f,  1.5f, 2.8f,  SPOT_VANTAGE);

    /* Register 6 Knockable Neon Cans & Paint Bottles perched right on Stray-style ledges! */
    add_bottle(w,  4.6f,  2.6f, 1.8f, 0); /* Cyan soda on NW AC unit */
    add_bottle(w,  2.5f,  2.7f, 2.8f, 1); /* Pink paint can on NW rooftop rim */
    add_bottle(w, 11.5f,  2.6f, 2.0f, 2); /* Amber bottle on NE awning */
    add_bottle(w,  5.4f,  3.5f, 1.0f, 3); /* Lime can on alley crate */
    add_bottle(w,  7.5f, 12.4f, 1.0f, 0); /* Cyan can on SE crate */
    add_bottle(w,  2.5f, 10.5f, 1.0f, 1); /* Pink bottle on SW crate */
}

bool world_in_bounds(int tx, int ty)
{
    return tx >= 1 && tx < WORLD_W - 1 && ty >= 1 && ty < WORLD_H - 1;
}

bool world_is_walkable_tile(const alley_world_t *w, int tx, int ty)
{
    if (!world_in_bounds(tx, ty)) return false;
    return w->cells[ty][tx].kind != TILE_WALL;
}

float world_height_at(const alley_world_t *w, float wx, float wy)
{
    int tx = (int)floorf(wx);
    int ty = (int)floorf(wy);
    if (tx < 0) tx = 0; else if (tx >= WORLD_W) tx = WORLD_W - 1;
    if (ty < 0) ty = 0; else if (ty >= WORLD_H) ty = WORLD_H - 1;
    return w->cells[ty][tx].z;
}

/* Smooth walking only crosses level changes <= 0.35 (e.g. rug/box lip); higher ledges require a 3D Jump! */
bool world_can_step(const alley_world_t *w, float from_z, float nx, float ny)
{
    int tx = (int)floorf(nx);
    int ty = (int)floorf(ny);
    if (!world_is_walkable_tile(w, tx, ty)) return false;
    /* Small safety margin from impassable outer walls */
    if (nx < 1.15f || nx > (float)(WORLD_W - 1) - 0.15f) return false;
    if (ny < 1.15f || ny > (float)(WORLD_H - 1) - 0.15f) return false;
    float tz = w->cells[ty][tx].z;
    return fabsf(tz - from_z) <= 0.35f;
}

/* Stray-style contextual 3D jump solver: finds the best reachable nearby ledge!
 * want_dir: +1 = jump UP, -1 = jump DOWN, 0 = smart (prefer UP if near higher ledge, else forward/down). */
bool world_find_jump_target(const alley_world_t *w, float x, float y, float z,
                            float dir_x, float dir_y, int want_dir,
                            float *out_x, float *out_y, float *out_z)
{
    float best_score = -1e9f;
    bool found = false;
    float bx = x, by = y, bz = z;
    int cx = (int)floorf(x);
    int cy = (int)floorf(y);

    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -2; dx <= 2; dx++) {
            if (dx == 0 && dy == 0) continue;
            int tx = cx + dx, ty = cy + dy;
            if (!world_is_walkable_tile(w, tx, ty)) continue;
            float gx = (float)tx + 0.5f;
            float gy = (float)ty + 0.5f;
            float gz = w->cells[ty][tx].z;
            float rx = gx - x, ry = gy - y;
            float dist = sqrtf(rx * rx + ry * ry);
            if (dist < 0.55f || dist > 2.35f) continue;

            float dz = gz - z;
            if (want_dir > 0) {
                if (dz < 0.45f || dz > 1.45f) continue;
            } else if (want_dir < 0) {
                if (dz > -0.45f || dz < -2.95f) continue;
            } else {
                if (fabsf(dz) < 0.45f || dz > 1.45f || dz < -2.95f) continue;
            }

            float align = (rx * dir_x + ry * dir_y) / (dist + 1e-4f);
            float score = align * 1.6f - dist * 0.85f;
            if (want_dir == 0 && dz > 0.4f) score += 0.9f; /* Cats naturally love climbing higher! */
            if (score > best_score) {
                best_score = score;
                bx = gx; by = gy; bz = gz;
                found = true;
            }
        }
    }

    if (found) {
        if (out_x) *out_x = bx;
        if (out_y) *out_y = by;
        if (out_z) *out_z = bz;
    }
    return found;
}

bool world_find_nearest_spot(const alley_world_t *w, spot_kind_t kind,
                             float x, float y, int cat_idx,
                             float *out_x, float *out_y, float *out_z, int *spot_idx)
{
    float best_d = 1e9f;
    int best = -1;
    for (int i = 0; i < w->nspots; i++) {
        const world_spot_t *s = &w->spots[i];
        if (s->kind != kind) continue;
        if (s->occupant >= 0 && s->occupant != cat_idx) continue;
        float dx = s->x - x, dy = s->y - y;
        float d = dx * dx + dy * dy;
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (best < 0) return false;
    if (out_x) *out_x = w->spots[best].x;
    if (out_y) *out_y = w->spots[best].y;
    if (out_z) *out_z = w->spots[best].z;
    if (spot_idx) *spot_idx = best;
    return true;
}

int world_find_near_bottle(const alley_world_t *w, float x, float y, float z, float max_d)
{
    int best = -1;
    float best_d = max_d * max_d;
    for (int i = 0; i < w->nbottles; i++) {
        const bottle_t *b = &w->bottles[i];
        if (fabsf(b->z - z) > 0.7f) continue;
        float dx = b->x - x, dy = b->y - y;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d) {
            best_d = d2;
            best = i;
        }
    }
    return best;
}

void world_bat_bottle(alley_world_t *w, int idx, float dir_x, float dir_y)
{
    if (idx < 0 || idx >= w->nbottles) return;
    bottle_t *b = &w->bottles[idx];
    float len = sqrtf(dir_x * dir_x + dir_y * dir_y);
    if (len < 0.05f) { dir_x = 0.7f; dir_y = 0.7f; len = 1.0f; }
    b->vx = (dir_x / len) * 2.4f;
    b->vy = (dir_y / len) * 2.4f;
    b->vz = 2.6f;
    b->knocked = true;
    b->grounded = false;
    b->respawn_t = 22.0f;
}

void world_tick(alley_world_t *w, float dt, bool *clattered)
{
    if (clattered) *clattered = false;
    for (int i = 0; i < w->nbottles; i++) {
        bottle_t *b = &w->bottles[i];
        if (!b->knocked) continue;

        if (!b->grounded) {
            b->vz -= 11.5f * dt;
            float nx = b->x + b->vx * dt;
            float ny = b->y + b->vy * dt;
            if (world_in_bounds((int)floorf(nx), (int)floorf(ny)) &&
                w->cells[(int)floorf(ny)][(int)floorf(nx)].kind != TILE_WALL) {
                b->x = nx;
                b->y = ny;
            } else {
                b->vx = -b->vx * 0.45f;
                b->vy = -b->vy * 0.45f;
            }
            b->z += b->vz * dt;
            b->spin += dt * 11.0f;

            float floor_z = world_height_at(w, b->x, b->y);
            if (b->z <= floor_z) {
                b->z = floor_z;
                if (fabsf(b->vz) > 0.75f) {
                    b->vz = -b->vz * 0.42f;
                    b->vx *= 0.68f;
                    b->vy *= 0.68f;
                    if (clattered) *clattered = true;
                } else {
                    b->vz = 0.0f;
                    b->vx *= 0.6f;
                    b->vy *= 0.6f;
                    if (fabsf(b->vx) + fabsf(b->vy) < 0.08f) {
                        b->vx = b->vy = 0.0f;
                        b->grounded = true;
                    }
                }
            }
        } else {
            b->respawn_t -= dt;
            if (b->respawn_t <= 0.0f) {
                /* Quietly reset perched bottle on its ledge so cats can knock it again! */
                b->x = b->home_x;
                b->y = b->home_y;
                b->z = b->home_z;
                b->vx = b->vy = b->vz = 0.0f;
                b->spin = 0.0f;
                b->knocked = false;
                b->grounded = false;
            }
        }
    }
}
