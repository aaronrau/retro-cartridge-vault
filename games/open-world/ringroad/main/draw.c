// Ring Road's Early-GTA Almost-Isometric 3D City Renderer:
// Oblique-perspective extruded skyscrapers with storefront awnings, helipads, cast street shadows,
// dynamic X-ray building transparency when the player goes behind tall towers, detailed 3/4 street
// characters with randomized clothing each run, 3D raised-cabin vehicles, and round rim radar.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "help.h"
#include "plat.h"
#include "pixfont.h"

#define CAM_H 255.0f            /* camera height above the street (punchy early-GTA skyscraper flair!) */
#define ISO_X 0.16f             /* oblique almost-isometric horizontal extrusion (exposes east side walls) */
#define ISO_Y 0.44f             /* oblique almost-isometric vertical extrusion (exposes tall south facades) */
#define MAX_VB 112
#define MAX_TREES 96

typedef struct {
    float bx0, by0, bx1, by1;   /* footprint on screen */
    float rx0, ry0, rx1, ry1;   /* oblique-perspective extruded roof on screen */
    uint16_t id;
    uint8_t h;
    bool occlude;               /* true when player/P2 is behind this tall building -> translucent cutaway! */
    float d;                    /* NW->SE oblique depth sort key */
} vb_t;

static struct {
    float cx, cy, z, iz;
    float psx, psy;             /* player's screen position (for tall-building transparency cutaway) */
    bool has_p2;
    float p2sx, p2sy;
    int nb, nt;
    vb_t vb[MAX_VB];
    struct { int16_t gx, gy, x, y, r; uint8_t kind; } tr[MAX_TREES];
    uint8_t ring[NSEG];
    uint16_t stamp;
    int frame;
    bool blink, flash;
} D;

static uint16_t s_seen[MAX_BLD];
#ifdef ESP_PLATFORM
#include "esp_attr.h"
static EXT_RAM_BSS_ATTR uint8_t s_map[LH][LW];   /* the pause map, made once (PSRAM) */
#else
static uint8_t s_map[LH][LW];                    /* the pause map, made once */
#endif
static bool s_map_ok;

static inline uint32_t hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    return h ^ (h >> 15);
}

static inline float sx_of(float wx) { return LC + (wx - D.cx) * D.z; }
static inline float sy_of(float wy) { return LC + (wy - D.cy) * D.z; }

/* ------------------------------------------------------------------ prepare */

static void make_map(void)
{
    for (int y = 0; y < LH; y++)
        for (int x = 0; x < LW; x++) {
            int tx = x - LC + MAP_N / 2, ty = y - LC + MAP_N / 2, t = city_tile(tx, ty);
            uint8_t c;
            switch (t) {
            case T_WATER: c = P_MAP_WATER; break;
            case T_ROAD: case T_BRIDGE: c = P_MAP_ROAD; break;
            case T_BLDG: c = P_MAP_BLD; break;
            case T_GRASS: case T_TREE: c = P_MAP_PARK; break;
            case T_SAND: c = P_SAND_DK; break;
            default: c = P_MAP_LAND; break;
            }
            s_map[y][x] = c;
        }
    s_map_ok = true;
}

static int vb_cmp(const vb_t *a, const vb_t *b)
{
    /* Back-to-front NW -> SE oblique almost-isometric sorting (north/west behind south/east) */
    if (a->d != b->d) return a->d < b->d ? -1 : 1;
    return a->h < b->h ? -1 : a->h > b->h ? 1 : 0;
}

static void sort_vb(void)
{
    for (int i = 1; i < D.nb; i++) {
        vb_t v = D.vb[i];
        int j = i - 1;
        while (j >= 0 && vb_cmp(&D.vb[j], &v) > 0) { D.vb[j + 1] = D.vb[j]; j--; }
        D.vb[j + 1] = v;
    }
}

static bool point_occluded_by(const vb_t *v, float px, float py, float pad)
{
    if (v->h < 12) return false;
    /* Only buildings whose base extends at or south of the player can stand in front of us */
    if (py > v->by1 + 1.0f) return false;
    float top_y = fminf(v->by0, v->ry0);
    if (py < top_y - pad) return false;
    /* Compute the exact sloped screen-space horizontal span of the extruded building at py */
    float hy = py - 4.0f;   /* check upper torso/head midpoint too */
    float x_lo = fminf(v->bx0, v->rx0);
    float x_hi = v->bx1;
    if (hy < v->by0) {
        float denom = v->by0 - v->ry0;
        float t = denom > 1.0f ? clampf((v->by0 - hy) / denom, 0.0f, 1.0f) : 1.0f;
        x_lo = v->bx0 + t * (v->rx0 - v->bx0);
        x_hi = v->bx1 + t * (v->rx1 - v->bx1);
    } else if (px > v->bx1 + 2.0f) {
        /* Strictly east of footprint (roof leans west), so building never covers us */
        return false;
    }
    return px >= x_lo - pad && px <= x_hi + pad;
}

static void ring_mark(float wx, float wy, uint8_t col, int width)
{
    float a = atan2f(wy - D.cy, wx - D.cx);
    int s = ring_seg(a);
    for (int k = -(width / 2); k <= width / 2; k++) D.ring[(s + k + NSEG) % NSEG] = col;
}

void draw_prepare(void)
{
    if (!s_map_ok) make_map();
    D.frame++;
    D.blink = ((int)(W.t * 4)) & 1;
    D.flash = ((int)(W.t * 6)) & 1;
    float jx = W.shake > 0 ? (rndf() - 0.5f) * W.shake : 0, jy = W.shake > 0 ? (rndf() - 0.5f) * W.shake : 0;
    D.cx = W.cx + jx, D.cy = W.cy + jy, D.z = W.z, D.iz = 1 / W.z;
    D.psx = sx_of(player_x());
    D.psy = sy_of(player_y());
    D.has_p2 = (W.mp.linked && W.mp.peer_valid);
    if (D.has_p2) {
        D.p2sx = sx_of(W.mp.px);
        D.p2sy = sy_of(W.mp.py);
    }

    /* buildings and trees in view (extended south/east margin so tall oblique roofs never pop in) */
    D.nb = D.nt = 0;
    if (++D.stamp == 0) { memset(s_seen, 0, sizeof(s_seen)); D.stamp = 1; }
    float R = (VIEW_R + 6) * D.iz;
    int tx0 = (int)floorf((D.cx - R) / TS);
    int tx1 = (int)floorf((D.cx + R) / TS) + 2;
    int ty0 = (int)floorf((D.cy - R) / TS);
    int ty1 = (int)floorf((D.cy + R) / TS) + 3;
    float pad = W.in_car ? 14.0f : 12.0f;
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            if ((unsigned)tx >= MAP_N || (unsigned)ty >= MAP_N) continue;
            int t = city_t[ty * MAP_N + tx];
            if (t == T_TREE && D.nt < MAX_TREES) {
                float s = CAM_H / (CAM_H - 14);
                float wx = tx * TS + 8 + (int)(hash2(tx, ty) % 5) - 2, wy = ty * TS + 8 + (int)(hash2(ty, tx) % 5) - 2;
                D.tr[D.nt].gx = (int16_t)sx_of(wx);
                D.tr[D.nt].gy = (int16_t)sy_of(wy);
                D.tr[D.nt].x = (int16_t)(LC + (wx - D.cx) * D.z * s - 14.0f * ISO_X * D.z);
                D.tr[D.nt].y = (int16_t)(LC + (wy - D.cy) * D.z * s - 14.0f * ISO_Y * D.z);
                D.tr[D.nt].r = (int16_t)(7 * D.z + 0.5f);
                D.tr[D.nt].kind = (uint8_t)(hash2(tx, ty) & 3);
                D.nt++;
                continue;
            }
            int id = city_b[ty * MAP_N + tx];
            if (!id || s_seen[id - 1] == D.stamp || D.nb >= MAX_VB) continue;
            s_seen[id - 1] = D.stamp;
            const bld_t *b = &city_bld[id - 1];
            float h_clamped = b->height > 150 ? 150.0f : (float)b->height;
            float s = CAM_H / (CAM_H - h_clamped);
            float ox = h_clamped * ISO_X * D.z;
            float oy = h_clamped * ISO_Y * D.z;
            float X0 = b->x * TS, Y0 = b->y * TS, X1 = (b->x + b->w) * TS, Y1 = (b->y + b->h) * TS;
            vb_t *v = &D.vb[D.nb];
            v->bx0 = sx_of(X0), v->bx1 = sx_of(X1), v->by0 = sy_of(Y0), v->by1 = sy_of(Y1);
            v->rx0 = LC + (X0 - D.cx) * D.z * s - ox, v->rx1 = LC + (X1 - D.cx) * D.z * s - ox;
            v->ry0 = LC + (Y0 - D.cy) * D.z * s - oy, v->ry1 = LC + (Y1 - D.cy) * D.z * s - oy;
            v->id = (uint16_t)(id - 1);
            v->h = b->height;
            v->d = (v->by0 + v->by1) * 2.0f + (v->bx0 + v->bx1) * 0.70f;
            v->occlude = (W.mode != MODE_TITLE) &&
                         (point_occluded_by(v, D.psx, D.psy, pad) ||
                          (D.has_p2 && point_occluded_by(v, D.p2sx, D.p2sy, 11.0f)));
            D.nb++;
        }
    sort_vb();

    /* the rim: cops, paint shops, beacons, then the target on top */
    memset(D.ring, 0, sizeof(D.ring));
    if (W.mode == MODE_PLAY || W.mode == MODE_DOWN) {
        float px = player_x(), py = player_y();
        if (W.heat > 0) {
            int ps = city_nearest_place(PL_PAINT, px, py);
            if (ps >= 0) ring_mark(city_place[ps].tx * TS + 8, city_place[ps].ty * TS + 8, P_PAINT, 1);
        }
        if (!W.job.type && !W.mp.linked) {
            int best = -1;
            float bd = 1e30f;
            for (int i = 0; i < city_nplace; i++) {
                if (city_place[i].kind != PL_BEACON) continue;
                int tier = city_place[i].tier;
                if ((tier == 1 && W.mult < 2) || (tier == 2 && W.mult < 4)) continue;
                float d = dist2(city_place[i].tx * TS + 8, city_place[i].ty * TS + 8, px, py);
                if (d < bd) { bd = d; best = i; }
            }
            if (best >= 0) {
                static const uint8_t TC[3] = {P_JOB_G, P_JOB_Y, P_JOB_R};
                ring_mark(city_place[best].tx * TS + 8, city_place[best].ty * TS + 8, TC[city_place[best].tier], 1);
            }
        }
        for (int i = 0; i < MAX_CARS; i++) {
            const car_t *c = &W.cars[i];
            if (!c->used || c->role != R_POLICE || !c->driver || c->hp <= 0) continue;
            if (W.heat == 0 && c->ai == AI_LANE) continue;
            if (dist2(c->x, c->y, px, py) > 400.0f * 400.0f) continue;
            ring_mark(c->x, c->y, (D.flash ^ (i & 1)) ? P_HEAT_R : P_HEAT_B, 1);
        }
        if (W.mp.linked && W.mp.peer_valid) {
            uint8_t pc = mp_peer_holds_crown() ? (D.blink ? P_GOLD : P_WHITE) : P_HOME;
            ring_mark(W.mp.px, W.mp.py, pc, 3);
        }
        float gx, gy;
        if (game_target(&gx, &gy)) ring_mark(gx, gy, D.blink ? P_TARGET : P_TARGET_DK, 3);
        if (W.caught_t > 0.05f) {
            int n = (int)(NSEG * clampf(W.caught_t / (W.in_car ? 2.0f : 1.0f), 0, 1));
            for (int s = 0; s < n; s++) D.ring[s] = D.flash ? P_HEAT_B : P_WHITE;
        }
    }
}

/* ------------------------------------------------------------------ ground */

static const uint8_t PAD_COL[PL_COUNT] = {P_HOME, P_GOLD, P_HEAT_B, P_WHITE, P_PAD_HI, P_JOB_G};

static void draw_ground(const band_t *B)
{
    int32_t step = (int32_t)(D.iz * 65536);
    int tq = (int)(W.t * 5);
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        int xa = gfx_xa[y], xb = gfx_xb[y];
        if (xb <= xa) continue;
        float wyf = D.cy + (y + 0.5f - LC) * D.iz;
        int wy = (int)floorf(wyf), ty = wy >> TSH, v = wy & 15;
        int32_t wxf = (int32_t)((D.cx + (xa + 0.5f - LC) * D.iz) * 65536);
        int ltx = -99999, t = T_WATER, f = 0, nb = 0;
        for (int x = xa; x < xb; x++, wxf += step) {
            int wx = wxf >> 16, tx = wx >> TSH, u = wx & 15;
            if (tx != ltx) {
                ltx = tx;
                t = city_tile(tx, ty);
                f = city_info(tx, ty);
                nb = 0;
                if (t == T_WALK || t == T_WATER || t == T_BRIDGE) {
                    for (int d = 0; d < 4; d++) {
                        int n = city_tile(tx + DIR_DX[d], ty + DIR_DY[d]);
                        if (t == T_WATER ? n != T_WATER : t == T_WALK ? city_is_road(n) : n == T_WATER) nb |= 1 << d;
                    }
                }
            }
            uint8_t c;
            switch (t) {
            case T_ROAD:
            case T_BRIDGE:
                c = P_ROAD;
                if (t == T_BRIDGE && (((nb & 8) && u < 2) || ((nb & 2) && u > 13) || ((nb & 1) && v < 2) || ((nb & 4) && v > 13))) {
                    c = P_RAIL;
                    break;
                }
                if (f & RI_LANE) {
                    int d = f & RI_DIR;
                    bool line = (d == DIR_N && u == 0) || (d == DIR_S && u == 15) || (d == DIR_E && v == 0) || (d == DIR_W && v == 15);
                    if (line && (((d & 1) ? wx : wy) >> 3 & 1)) c = P_LINE;
                    if (f & RI_STOP) {
                        /* Classic early-GTA zebra crosswalk bars right before intersections */
                        if ((d == DIR_N && v >= 1 && v <= 4 && (u & 3) >= 1 && (u & 3) <= 2) ||
                            (d == DIR_S && v >= 11 && v <= 14 && (u & 3) >= 1 && (u & 3) <= 2) ||
                            (d == DIR_E && u >= 11 && u <= 14 && (v & 3) >= 1 && (v & 3) <= 2) ||
                            (d == DIR_W && u >= 1 && u <= 4 && (v & 3) >= 1 && (v & 3) <= 2))
                            c = P_LINE_W;
                    }
                } else if (hash2(wx >> 2, wy >> 2) % 23 == 0) {
                    c = P_ROAD_DK;
                }
                break;
            case T_WALK:
                c = ((u & 7) == 0 || (v & 7) == 0) ? P_WALK_DK : P_WALK;
                if (((nb & 1) && v < 2) || ((nb & 4) && v > 13) || ((nb & 8) && u < 2) || ((nb & 2) && u > 13)) c = P_CURB;
                break;
            case T_GRASS:
            case T_TREE: {
                uint32_t h = hash2(wx >> 1, wy >> 1) & 31;
                c = h == 0 ? P_GRASS_HI : h < 4 ? P_GRASS_DK : P_GRASS;
                break;
            }
            case T_WATER:
                c = P_WATER;
                if (((nb & 1) && v < 1) || ((nb & 4) && v > 14) || ((nb & 8) && u < 1) || ((nb & 2) && u > 14)) c = P_WATER_HI;
                else if (((wx + ((wy * 3) >> 1) + tq) & 31) == 0 && (hash2(wx >> 4, wy >> 2) & 1)) c = P_WATER_HI;
                else if ((hash2(wx >> 3, wy >> 3) & 15) == 0) c = P_WATER_DK;
                break;
            case T_SAND: c = (hash2(wx, wy) & 15) == 0 ? P_SAND_DK : P_SAND; break;
            case T_DOCK: c = ((v & 3) == 0 || ((u + (v >> 2) * 5) & 15) == 0) ? P_DOCK_DK : P_DOCK; break;
            case T_LOT: c = (u == 1 && v > 2 && v < 13) ? P_LOT_LINE : P_LOT; break;
            case T_PLAZA: c = (((wx >> 3) + (wy >> 3)) & 1) ? P_PLAZA : P_PLAZA_DK; break;
            case T_PAD: {
                int pl = f - 1, k = pl >= 0 && pl < city_nplace ? city_place[pl].kind : 0;
                bool edge = u < 2 || u > 13 || v < 2 || v > 13;
                c = edge ? ((((u + v) >> 1) + tq / 2) & 1 ? PAD_COL[k] : P_ROAD_DK) : P_ROAD_DK;
                break;
            }
            default: c = P_SHADOW; break;
            }
            row[x] = c;
        }
    }
}

/* ------------------------------------------------------------------ sprites */

static inline void span(uint8_t *row, int a, int b, uint8_t c)
{
    if (b > a) memset(row + a, c, (size_t)(b - a));
}

static void car_shape(const band_t *B, const car_t *c, int ox, int oy, bool shadow)
{
    const model_t *M = &MODELS[c->model];
    float sx = sx_of(c->x) + ox, sy = sy_of(c->y) + oy;
    float hl = M->len * 0.5f, hw = M->wid * 0.5f, r = sqrtf(hl * hl + hw * hw) * D.z + 1;
    int ya = gfx_maxi(B->y0, (int)floorf(sy - r)), yb = gfx_mini(B->y1, (int)ceilf(sy + r) + 1);
    if (ya >= yb) return;
    int xa = (int)floorf(sx - r), xb = (int)ceilf(sx + r) + 1;
    float ca = cosf(c->a), sa = sinf(c->a);
    bool wreck = c->role == R_WRECK;
    uint8_t body = (uint8_t)(P_CAR + c->colour * 2), shade = (uint8_t)(body + 1);
    if (wreck) body = P_SMOKE, shade = P_DARK;
    bool cop = c->model == M_POLICE || c->model == M_RIOT;
    bool lights = cop && (c->role == R_POLICE ? (c->ai == AI_CHASE || c->ai == AI_BLOCK) : c->role == R_PLAYER);
    if (c->model == M_POLICE) body = P_CAR + CC_WHITE * 2, shade = P_CAR + CC_WHITE * 2 + 1;
    if (c->model == M_RIOT) body = P_CAR + CC_BLACK * 2, shade = P_CAR + CC_BLACK * 2 + 1;
    if (wreck) body = P_SMOKE, shade = P_DARK;
    bool dented = c->hp < M->hp * 0.4f;
    /* lu, lv: the pixel in the car's own frame; both are linear in x along a row */
    float du = D.iz * ca, dv = -D.iz * sa;
    for (int y = ya; y < yb; y++) {
        float dy = (y + 0.5f - sy) * D.iz;
        float dx0 = (xa + 0.5f - sx) * D.iz;
        float lu0 = dx0 * ca + dy * sa, lv0 = -dx0 * sa + dy * ca;
        /* the x range (as steps from xa) where |lu| <= hl and |lv| <= hw */
        float k0 = 0, k1 = (float)(xb - xa);
        if (fabsf(du) > 1e-6f) {
            float p = (-hl - lu0) / du, q = (hl - lu0) / du;
            k0 = fmaxf(k0, fminf(p, q)), k1 = fminf(k1, fmaxf(p, q));
        } else if (fabsf(lu0) > hl) continue;
        if (fabsf(dv) > 1e-6f) {
            float p = (-hw - lv0) / dv, q = (hw - lv0) / dv;
            k0 = fmaxf(k0, fminf(p, q)), k1 = fminf(k1, fmaxf(p, q));
        } else if (fabsf(lv0) > hw) continue;
        int x0 = xa + (int)ceilf(k0), x1 = xa + (int)floorf(k1) + 1;
        x0 = gfx_maxi(x0, gfx_xa[y]), x1 = gfx_mini(x1, gfx_xb[y]);
        if (x0 >= x1) continue;
        uint8_t *row = gfx_row(B, y);
        if (shadow) { span(row, x0, x1, P_SHADOW); continue; }
        float lu = lu0 + (x0 - xa) * du, lv = lv0 + (x0 - xa) * dv;
        float ihl = 1.0f / hl, ihw = 1.0f / hw;
        for (int x = x0; x < x1; x++, lu += du, lv += dv) {
            float fu = lu * ihl, afv = fabsf(lv) * ihw;
            uint8_t col = body;
            switch (c->model) {
            case M_VAN:
            case M_RIOT:
                if (fu > 0.9f && afv > 0.4f) col = P_HEADL;
                else if (fu < -0.94f && afv > 0.45f) col = P_TAILL;
                else if (afv > 0.78f) col = shade;
                else if (fu > 0.5f && fu < 0.72f) col = P_GLASS;
                else if (c->model == M_RIOT && fu > 0.25f && fu < 0.42f) col = lights ? (D.flash ^ (lv < 0) ? P_SIREN_R : P_SIREN_B) : P_SIREN_OFF;
                else if (c->model == M_RIOT && afv < 0.2f) col = P_WHITE;
                else if (fu < 0.45f && ((int)((fu + 1) * 9) % 4 == 0)) col = shade;
                break;
            case M_TRUCK:
                if (fu > 0.92f && afv > 0.4f) col = P_HEADL;
                else if (fu > 0.45f) col = (fu > 0.62f && fu < 0.78f && afv < 0.8f) ? P_GLASS : afv > 0.8f ? shade : body;
                else if (fu > 0.38f) col = P_DARK;
                else col = (afv > 0.85f || ((int)((fu + 1) * 12) % 3 == 0)) ? P_GREY : P_WHITE;
                break;
            default: {
                float w0 = c->model == M_SPORTS ? 0.02f : 0.12f, w1 = c->model == M_SPORTS ? 0.36f : 0.42f;
                if (fu > 0.88f && afv > 0.4f) col = P_HEADL;
                else if (fu < -0.9f && afv > 0.45f) col = P_TAILL;
                else if (afv > 0.75f) col = (c->model == M_POLICE && fabsf(fu) < 0.4f) ? P_CAR + CC_BLACK * 2 : shade;
                else if (fu > w0 && fu < w1) col = fu > w1 - 0.08f ? P_GLASS_HI : P_GLASS;
                else if (fu > -0.64f && fu < -0.46f) col = P_GLASS;
                else if (c->model == M_POLICE && fu > -0.2f && fu < 0.04f) col = lights ? ((D.flash ^ (lv < 0)) ? P_SIREN_R : P_SIREN_B) : P_SIREN_OFF;
                else if (c->model == M_TAXI && fu > -0.2f && fu < 0.0f && afv < 0.4f) col = P_WHITE;
                else if (c->model == M_SPORTS && afv < 0.12f && fu > 0.36f) col = P_WHITE;   /* racing stripe */
                break;
            }
            }
            if (dented && col == body && (hash2((int)(lu * 2) + 50, (int)(lv * 2) + 50) & 7) == 0) col = P_SMOKE;
            if (wreck && (hash2((int)lu + 9, (int)lv + 9) & 3) == 0) col = P_SHADOW;
            row[x] = col;
        }
    }
}

/* Soft dithered 3D diagonal street shadows cast by buildings onto adjacent sidewalks & asphalt */
static void draw_bld_shadows(const band_t *B)
{
    for (int i = 0; i < D.nb; i++) {
        const vb_t *v = &D.vb[i];
        int sx = (int)clampf(v->h * 0.22f * D.z, 2, 13);
        int sy = (int)clampf(v->h * 0.14f * D.z, 2, 9);
        int ya = gfx_maxi(B->y0, (int)floorf(v->by0) + sy);
        int yb = gfx_mini(B->y1, (int)ceilf(v->by1) + sy);
        if (ya >= yb) continue;
        int rx0 = (int)floorf(v->bx0) + sx, rx1 = (int)ceilf(v->bx1) + sx;
        for (int y = ya; y < yb; y++) {
            int xa = gfx_maxi(rx0, gfx_xa[y]), xb = gfx_mini(rx1, gfx_xb[y]);
            uint8_t *row = gfx_row(B, y);
            for (int x = xa; x < xb; x++) {
                if (((x + y) & 1) == 0) row[x] = P_SHADOW;
            }
        }
    }
}

/* ------------------------------------------------------------------ detailed almost-isometric character */

static void draw_person_outfit(const band_t *B, int sx, int sy, float k, float a, const outfit_t *o,
                               int state, float step, bool me)
{
    if (sy + (int)(6 * k) < B->y0 || sy - (int)(14 * k) >= B->y1) return;
    static const uint8_t SKINS[3] = {P_SKIN1, P_SKIN2, P_SKIN3};
    uint8_t skin = SKINS[o->skin % 3];
    uint8_t j_hi = (uint8_t)(P_CAR + (o->jacket % CC_COUNT) * 2);
    uint8_t j_dk = (uint8_t)(j_hi + 1);
    float fx = cosf(a), fy = sinf(a);

    if (state == PS_DOWN) {
        /* Sprawled flat on pavement */
        int hx = sx + (int)lroundf(fx * 4.0f * k), hy = sy + (int)lroundf(fy * 4.0f * k);
        int lx = sx - (int)lroundf(fx * 3.5f * k), ly = sy - (int)lroundf(fy * 3.5f * k);
        fill_circle(B, lx, ly, gfx_maxi(1, (int)(1.7f * k)), o->pants);
        fill_circle(B, sx, sy, gfx_maxi(2, (int)(2.2f * k)), j_hi);
        fill_circle(B, hx, hy, gfx_maxi(1, (int)(1.6f * k)), skin);
        pset(B, hx, hy - 1, o->hair);
        return;
    }

    /* Ground shadow + subtle pulsing player ring beneath sneakers */
    int sr = gfx_maxi(2, (int)(3.0f * k));
    fill_rect(B, sx - sr, sy, sr * 2 + 1, gfx_maxi(1, (int)(1.6f * k)), P_SHADOW);
    if (me) ring_circle(B, sx, sy + 1, gfx_maxi(4, (int)(5.5f * k)), D.blink ? P_WHITE : P_HOME);

    /* Almost-isometric 3/4 character dimensions */
    int sc = k >= 1.15f ? 1 : 0;   /* extra crisp pixel detail when zoomed in on foot */
    float sw = (state == PS_DIVE) ? 0.0f : sinf(step * 0.55f);
    int leg_dy = (int)lroundf(sw * 1.8f * k);
    int arm_dy = -leg_dy;
    int lean = (state == PS_DIVE) ? (int)lroundf(fx * 2.0f * k) : 0;

    /* 1. Animated striding legs & sneakers */
    int lx = sx - 1 - sc + lean, rx = sx + 1 + sc + lean;
    int ly = sy - 1 + (leg_dy > 0 ? 1 : leg_dy < 0 ? -1 : 0);
    int ry = sy - 1 + (leg_dy < 0 ? 1 : leg_dy > 0 ? -1 : 0);
    fill_rect(B, lx, ly - 1 - sc, 2, 2 + sc, o->pants);
    fill_rect(B, rx, ry - 1 - sc, 2, 2 + sc, o->pants);
    fill_rect(B, lx, ly + 1, 2, 1, o->shoes);
    fill_rect(B, rx, ry + 1, 2, 1, o->shoes);

    /* 2. Sculpted 3/4 Torso (Jacket / Hoodie / Track Jacket / Vest + inner shirt!) */
    int tw = 5 + sc * 2;
    int th = 4 + sc * 2;
    int tx0 = sx - tw / 2 + lean;
    int ty0 = sy - 2 - sc - th;
    /* Crisp 1px dark jacket outline + 3D shaded right edge */
    fill_rect(B, tx0 - 1, ty0, tw + 2, th, P_DARK);
    fill_rect(B, tx0, ty0, tw, th, j_hi);
    fill_rect(B, tx0 + tw - 1 - sc, ty0, 1 + sc, th, j_dk);
    if (o->style == 0) {
        /* Open street jacket showing inner tee down the chest */
        fill_rect(B, sx - (sc ? 0 : 0) + lean, ty0, 1 + sc, th, o->shirt);
    } else if (o->style == 1) {
        /* Classic retro track jacket with horizontal chest stripe */
        hspan(B, ty0 + 1 + sc, tx0, tx0 + tw, o->shirt);
    } else if (o->style == 2) {
        /* Street hoodie with contrasting hood rim & front pouch */
        hspan(B, ty0, tx0, tx0 + tw, o->shirt);
        fill_rect(B, tx0 + 1, ty0 + th - 2, tw - 2, 1, j_dk);
    } else {
        /* Street vest over inner shirt collar & sleeves */
        hspan(B, ty0, tx0 + 1, tx0 + tw - 1, o->shirt);
        pset(B, tx0, ty0 + 1, o->shirt);
        pset(B, tx0 + tw - 1, ty0 + 1, o->shirt);
    }

    /* 3. Swinging arms + skin hands */
    uint8_t arm_c = (o->style == 3) ? skin : j_hi;
    int la_y = ty0 + 1 + (arm_dy > 0 ? 1 : 0);
    int ra_y = ty0 + 1 + (arm_dy < 0 ? 1 : 0);
    fill_rect(B, tx0 - 1 - sc, la_y, 1 + sc, 2 + sc, arm_c);
    pset(B, tx0 - 1 - sc, la_y + 2 + sc, skin);
    fill_rect(B, tx0 + tw, ra_y, 1 + sc, 2 + sc, o->style == 3 ? skin : j_dk);
    pset(B, tx0 + tw + sc, ra_y + 2 + sc, skin);

    /* 4. Detailed Head, Directional Shades/Eyes & Randomized Hat / Hair Style! */
    int hr = 2 + sc;
    int hx = sx + lean + (int)lroundf(fx * 0.8f);
    int hy = ty0 - hr;
    /* Head outline + skin face */
    fill_rect(B, hx - hr, hy - hr, hr * 2 + 1, hr * 2 + 1, P_DARK);
    fill_rect(B, hx - hr + 1, hy - hr + 1, hr * 2 - 1, hr * 2 - 1, skin);

    bool facing_back = (fy < -0.45f);
    if (facing_back) {
        /* Back of head covered in hair/cap */
        fill_rect(B, hx - hr + 1, hy - hr + 1, hr * 2 - 1, hr + 1, o->hair);
    } else {
        /* Face eyes or cool retro sunglasses facing walking direction */
        int ex = hx + (fx > 0.35f ? 1 : fx < -0.35f ? -1 : 0);
        if (o->hat == 3) {
            /* Cool dark aviator shades across face! */
            hspan(B, hy, ex - 1 - sc, ex + 2 + sc, P_DARK);
            pset(B, ex - sc, hy, P_GLASS_HI);
        } else {
            pset(B, ex - 1, hy, P_DARK);
            pset(B, ex + 1, hy, P_DARK);
        }
    }

    /* Hair / Hat silhouette on top of head */
    int top_y = hy - hr;
    if (o->hat == 0) {
        /* Classic layered street hair */
        hspan(B, top_y, hx - hr + 1, hx + hr, o->hair);
        hspan(B, top_y + 1, hx - hr + 1, hx + hr, o->hair);
    } else if (o->hat == 1) {
        /* Street Baseball Cap with protruding brim toward facing direction! */
        fill_rect(B, hx - hr, top_y - 1, hr * 2 + 1, 2, o->hair);
        int brim_x = hx + (int)lroundf(fx * (hr + 1));
        int brim_y = top_y + 1 + (fy > 0.35f ? 1 : 0);
        hspan(B, brim_y, gfx_mini(hx - hr, brim_x - 1), gfx_maxi(hx + hr + 1, brim_x + 2), o->shirt);
    } else if (o->hat == 2) {
        /* Cozy Knit Street Beanie */
        hspan(B, top_y - 1, hx - hr + 1, hx + hr, o->hair);
        fill_rect(B, hx - hr, top_y, hr * 2 + 1, 2, o->hair);
        hspan(B, top_y + 1, hx - hr, hx + hr + 1, o->shirt);
    } else if (o->hat == 3) {
        /* Tall Retro Pompadour / Spiky Hair */
        hspan(B, top_y - 1, hx - hr + 1, hx + hr + 1, o->hair);
        fill_rect(B, hx - hr, top_y, hr * 2 + 1, 2, o->hair);
    } else {
        /* Street Bandana / Headband + hair */
        hspan(B, top_y, hx - hr + 1, hx + hr, P_HAIR);
        hspan(B, top_y + 1, hx - hr, hx + hr + 1, o->hair);
        pset(B, hx - hr - 1, top_y + 2, o->hair);
    }
}

static void draw_player_sprite(const band_t *B)
{
    if (!W.in_car && (W.mode == MODE_PLAY || W.mode == MODE_DOWN || W.mode == MODE_PAUSE)) {
        draw_person_outfit(B, (int)floorf(sx_of(W.px)), (int)floorf(sy_of(W.py)), D.z, W.pa, &W.outfit,
                           W.pdown > 0 ? PS_DOWN : PS_WALK, W.t * W.pspeed * 0.45f, true);
    }
    if (W.mp.linked && W.mp.peer_valid && !W.mp.in_car) {
        float spd = sqrtf(W.mp.pvx * W.mp.pvx + W.mp.pvy * W.mp.pvy);
        outfit_t p2o = { .jacket = CC_YELLOW, .shirt = P_WHITE, .pants = P_DARK, .shoes = P_WHITE,
                         .skin = 0, .hair = P_GOLD, .hat = 1, .style = 1 };
        draw_person_outfit(B, (int)floorf(sx_of(W.mp.px)), (int)floorf(sy_of(W.mp.py)), D.z, W.mp.pa, &p2o,
                           PS_WALK, W.t * spd * 0.45f, true);
    }
}

static void draw_people(const band_t *B)
{
    static const uint8_t NP_PANTS[4] = {P_CAR + CC_BLUE * 2 + 1, P_DARK, P_SAND_DK, P_ROAD};
    for (int i = 0; i < MAX_PEDS; i++) {
        const ped_t *p = &W.peds[i];
        if (!p->used) continue;
        outfit_t po = {
            .jacket = p->shirt,
            .shirt  = (i & 1) ? P_WHITE : P_SAND,
            .pants  = NP_PANTS[i & 3],
            .shoes  = P_WHITE,
            .skin   = p->skin,
            .hair   = (p->skin == 0 && (i & 1)) ? P_HAIR2 : P_HAIR,
            .hat    = (uint8_t)((i % 5 == 0) ? 1 : (i % 7 == 0) ? 2 : 0),
            .style  = (uint8_t)(i & 3),
        };
        draw_person_outfit(B, (int)floorf(sx_of(p->x)), (int)floorf(sy_of(p->y)), D.z, p->a, &po, p->state, p->step, false);
    }
    draw_player_sprite(B);
}

static void draw_car_lights(const band_t *B, const car_t *c)
{
    if (c->hp <= 0 || c->fire > 0) return;
    /* Subtle glowing early-GTA headlight beam cone on the dark asphalt ahead of driving cars */
    float ca = cosf(c->a), sa = sinf(c->a);
    float hl = MODELS[c->model].len * 0.5f;
    bool player_car = (W.in_car && W.car == (int)(c - W.cars) && W.mode == MODE_PLAY);
    if (player_car || c->role == R_POLICE) {
        int steps = player_car ? 11 : 7;
        for (int s = 2; s <= steps; s += 2) {
            float dist = hl + (float)s * 1.4f;
            float spread = 1.5f + (float)s * 0.35f;
            int hx = (int)sx_of(c->x + ca * dist), hy = (int)sy_of(c->y + sa * dist);
            if (hy < B->y0 - 3 || hy >= B->y1 + 3) continue;
            int lx = (int)sx_of(c->x + ca * dist - sa * spread), ly = (int)sy_of(c->y + sa * dist + ca * spread);
            int rx = (int)sx_of(c->x + ca * dist + sa * spread), ry = (int)sy_of(c->y + sa * dist - ca * spread);
            if (((hx + hy) & 1) == 0) pset(B, hx, hy, P_HEADL);
            if (((lx + ly) & 1) == 0) pset(B, lx, ly, P_HEADL);
            if (((rx + ry) & 1) == 0) pset(B, rx, ry, P_HEADL);
        }
    }
    /* Flashing red/blue siren street glow beneath active police cruisers */
    if ((c->model == M_POLICE || c->model == M_RIOT) && (c->ai == AI_CHASE || c->ai == AI_BLOCK || player_car)) {
        int sx = (int)sx_of(c->x), sy = (int)sy_of(c->y);
        int sr = (int)(11 * D.z);
        if (sy + sr >= B->y0 && sy - sr < B->y1)
            ring_circle(B, sx, sy, sr, D.flash ? P_SIREN_R : P_SIREN_B);
    }
}

static void draw_cars(const band_t *B)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MAX_CARS; i++) {
            const car_t *c = &W.cars[i];
            if (!c->used) continue;
            float sy = sy_of(c->y);
            if (sy < B->y0 - 18 || sy > B->y1 + 18) continue;
            if (pass == 0) {
                car_shape(B, c, 2, 2, true);
                draw_car_lights(B, c);
            } else {
                /* Lower chassis + subtle 3D oblique raised cabin silhouette! */
                car_shape(B, c, 0, 0, false);
                car_shape(B, c, 0, -1, false);
            }
        }
        /* Remote Bluetooth player (P2) car */
        if (W.mp.linked && W.mp.peer_valid && W.mp.in_car) {
            float sy = sy_of(W.mp.py);
            if (sy >= B->y0 - 18 && sy <= B->y1 + 18) {
                car_t pc;
                memset(&pc, 0, sizeof(pc));
                pc.used = 1;
                pc.model = W.mp.model < M_COUNT ? W.mp.model : M_SEDAN;
                pc.colour = W.mp.colour < CC_COUNT ? W.mp.colour : CC_TEAL;
                pc.role = W.mp.wreck ? R_WRECK : (W.mp.siren ? R_PLAYER : R_PARKED);
                pc.x = W.mp.px;
                pc.y = W.mp.py;
                pc.a = W.mp.pa;
                pc.hp = W.mp.hp;
                if (pass == 0) car_shape(B, &pc, 2, 2, true);
                else {
                    car_shape(B, &pc, 0, 0, false);
                    car_shape(B, &pc, 0, -1, false);
                }
            }
        }
    }
}

static void draw_fire(const band_t *B)
{
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (!c->used || c->fire <= 0) continue;
        int sx = (int)sx_of(c->x), sy = (int)sy_of(c->y);
        if (sy < B->y0 - 12 || sy > B->y1 + 12) continue;
        for (int k = 0; k < 5; k++) {
            uint32_t h = hash2(D.frame / 3 + k * 7, i);
            int fx = sx + (int)(h % 9) - 4, fy = sy + (int)((h >> 8) % 7) - 4;
            fill_circle(B, fx, fy, 1 + (int)((h >> 16) % 2), (h >> 20) & 1 ? P_FIRE : P_FIRE_HI);
        }
    }
    if (W.mp.linked && W.mp.peer_valid && W.mp.in_car && W.mp.fire) {
        int sx = (int)sx_of(W.mp.px), sy = (int)sy_of(W.mp.py);
        if (sy >= B->y0 - 12 && sy <= B->y1 + 12) {
            for (int k = 0; k < 5; k++) {
                uint32_t h = hash2(D.frame / 3 + k * 7, 99);
                int fx = sx + (int)(h % 9) - 4, fy = sy + (int)((h >> 8) % 7) - 4;
                fill_circle(B, fx, fy, 1 + (int)((h >> 16) % 2), (h >> 20) & 1 ? P_FIRE : P_FIRE_HI);
            }
        }
    }
}

static void draw_fx(const band_t *B, bool text)
{
    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &W.fx[i];
        if (!f->used || (f->kind == FX_TEXT) != text) continue;
        int sx = (int)sx_of(f->x), sy = (int)sy_of(f->y);
        float k = f->t / f->life;
        switch (f->kind) {
        case FX_BOOM: {
            int r = (int)((5 + 20 * k) * D.z);
            uint8_t c = k < 0.15f ? P_FLASH : k < 0.4f ? P_FIRE_HI : k < 0.7f ? P_FIRE : P_SMOKE;
            fill_circle(B, sx, sy, r, c);
            if (k > 0.2f) fill_circle(B, sx, sy, r * 2 / 3, k < 0.6f ? P_FIRE : P_SMOKE_HI);
            break;
        }
        case FX_SMOKE:
            fill_circle(B, sx + (int)(k * 4), sy, (int)((2 + 4 * k) * D.z), f->value ? P_SMOKE : P_SMOKE_HI);
            break;
        case FX_SPARK:
            for (int s = 0; s < 4; s++) {
                uint32_t h = hash2(i * 9 + s, (int)(f->t * 30));
                pset(B, sx + (int)(h % 7) - 3, sy + (int)((h >> 4) % 7) - 3, P_SPARK);
            }
            break;
        case FX_TEXT: {
            char t[16];
            snprintf(t, sizeof(t), "+$%d", f->value);
            int w = text_width(t, 1);
            draw_text(B, t, sx - w / 2 + 1, sy + 1, P_BG, 1);
            draw_text(B, t, sx - w / 2, sy, P_CASH, 1);
            break;
        }
        }
    }
}

static void draw_trees(const band_t *B)
{
    for (int i = 0; i < D.nt; i++) {
        int gx = D.tr[i].gx, gy = D.tr[i].gy;
        int x = D.tr[i].x, y = D.tr[i].y, r = D.tr[i].r;
        if (gfx_maxi(gy, y) + r + 2 < B->y0 || gfx_mini(gy, y) - r - 2 >= B->y1) continue;
        /* Soft ground shadow + visible brown 3D tree trunk + elevated oblique leafy crown */
        fill_circle(B, gx + 2, gy + 1, gfx_maxi(2, r - 2), P_SHADOW);
        int tx0 = gfx_mini(gx, x), tx1 = gfx_maxi(gx, x);
        fill_rect(B, (tx0 + tx1) / 2 - 1, y, 2, gfx_maxi(2, gy - y + 1), P_DOCK_DK);
        fill_circle(B, x + 1, y + 1, r, P_TREE_DK);
        fill_circle(B, x, y, r, D.tr[i].kind == 3 ? P_GRASS : P_TREE);
        fill_circle(B, x - r / 3, y - r / 3, gfx_maxi(1, r / 3), P_TREE_HI);
    }
}

/* ------------------------------------------------------------------ markers */

static void marker_ring(const band_t *B, float wx, float wy, float wr, uint8_t c, bool pulse)
{
    int sx = (int)sx_of(wx), sy = (int)sy_of(wy);
    int r = (int)(wr * D.z + (pulse ? (D.frame / 4) % 3 : 0));
    if (sy + r + 2 < B->y0 || sy - r - 2 >= B->y1) return;
    ring_circle(B, sx, sy, r, c);
    ring_circle(B, sx, sy, r - 1, c);
}

static void draw_markers(const band_t *B)
{
    if (W.mode == MODE_TITLE) return;
    static const uint8_t TC[3] = {P_JOB_G, P_JOB_Y, P_JOB_R};
    /* beacons, when free for a job */
    if (!W.job.type && !W.mp.linked)
        for (int i = 0; i < city_nplace; i++) {
            const place_t *p = &city_place[i];
            if (p->kind != PL_BEACON) continue;
            float wx = p->tx * TS + 8, wy = p->ty * TS + 8;
            marker_ring(B, wx, wy, 7, TC[p->tier], true);
            int sx = (int)sx_of(wx), sy = (int)sy_of(wy);
            if (sy - 3 < B->y1 && sy + 4 >= B->y0) draw_text(B, "!", sx - 2, sy - 3, TC[p->tier], 1);
        }
    /* pad letters */
    for (int i = 0; i < city_nplace; i++) {
        const place_t *p = &city_place[i];
        if (p->kind == PL_BEACON) continue;
        static const char *const L[PL_COUNT] = {"G", "$", "P", "+", "S", ""};
        int sx = (int)sx_of(p->tx * TS + 8), sy = (int)sy_of(p->ty * TS + 8);
        if (sy - 3 < B->y1 && sy + 4 >= B->y0) draw_text(B, L[p->kind], sx - 2, sy - 3, PAD_COL[p->kind], 1);
    }
    /* the job's goal */
    const job_t *J = &W.job;
    if (J->type == J_COURIER) marker_ring(B, J->gx * TS + 8, J->gy * TS + 8, 9, P_TARGET, true);
    if (J->type == J_RACE && J->cp < J->ncp) {
        marker_ring(B, J->cpx[J->cp] * TS + 8, J->cpy[J->cp] * TS + 8, 12, P_TARGET, true);
        if (J->cp + 1 < J->ncp) marker_ring(B, J->cpx[J->cp + 1] * TS + 8, J->cpy[J->cp + 1] * TS + 8, 8, P_TARGET_DK, false);
    }
    float gx, gy;
    if ((J->type == J_GETAWAY || J->type == J_BOOST) && game_target(&gx, &gy) && !(J->type == J_BOOST && J->stage == 0))
        marker_ring(B, gx, gy, 10, P_TARGET, true);
    /* Bluetooth multiplayer markers: race checkpoints, crown glow, honk ripples */
    if (W.mp.linked) {
        if (W.mp.mode == MP_MODE_RACE && (W.mp.phase == MP_PH_COUNTDOWN || W.mp.phase == MP_PH_ACTIVE) &&
            W.mp.my_cp < W.mp.ncp) {
            marker_ring(B, W.mp.cpx[W.mp.my_cp] * TS + 8, W.mp.cpy[W.mp.my_cp] * TS + 8, 13, P_TARGET, true);
            if (W.mp.my_cp + 1 < W.mp.ncp) {
                marker_ring(B, W.mp.cpx[W.mp.my_cp + 1] * TS + 8, W.mp.cpy[W.mp.my_cp + 1] * TS + 8, 8, P_TARGET_DK, false);
            }
        }
        if (mp_i_hold_crown()) {
            marker_ring(B, player_x(), player_y(), 11, D.blink ? P_GOLD : P_TARGET, true);
        }
        if (mp_peer_holds_crown() && W.mp.peer_valid) {
            marker_ring(B, W.mp.px, W.mp.py, 11, D.blink ? P_GOLD : P_TARGET, true);
        }
        if (W.mp.peer_valid && W.mp.horn_t > 0) {
            float r = 10 + (0.7f - W.mp.horn_t) * 26;
            marker_ring(B, W.mp.px, W.mp.py, r, P_HOME, false);
        }
        if (W.mp.my_horn_t > 0) {
            float r = 10 + (0.5f - W.mp.my_horn_t) * 26;
            marker_ring(B, player_x(), player_y(), r, P_WHITE, false);
        }
    }
    /* cash */
    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &W.drops[i];
        if (!d->used) continue;
        int sx = (int)sx_of(d->x), sy = (int)sy_of(d->y) - (D.frame / 6) % 2;
        if (sy + 4 < B->y0 || sy - 4 >= B->y1) continue;
        fill_circle(B, sx + 1, sy + 1, 3, P_SHADOW);
        fill_circle(B, sx, sy, 3, P_GOLD);
        draw_text(B, "$", sx - 2, sy - 3, P_GOLD_DK, 1);
    }
}

static void draw_target_arrow(const band_t *B)
{
    const job_t *J = &W.job;
    if ((J->type == J_BOOST || J->type == J_TAKEDOWN) && J->car >= 0 && !(W.in_car && W.car == J->car)) {
        const car_t *c = &W.cars[J->car];
        int sx = (int)sx_of(c->x), sy = (int)sy_of(c->y) - (int)(12 * D.z) - (D.blink ? 1 : 0);
        static const uint8_t arrow[4] = {0x1F, 0x0E, 0x04, 0x00};
        if (sy + 4 >= B->y0 && sy - 1 < B->y1) blit8(B, sx - 2, sy - 1, arrow, 5, 3, P_TARGET);
    }
    /* Bluetooth P2 floating tag (above buildings so always visible) */
    if (W.mp.linked && W.mp.peer_valid) {
        int sx = (int)sx_of(W.mp.px), sy = (int)sy_of(W.mp.py) - (int)(15 * D.z) - (D.blink ? 1 : 0);
        if (sy + 9 >= B->y0 && sy - 1 < B->y1) {
            const char *tag = mp_peer_holds_crown() ? "P2*" : "P2";
            uint8_t col = mp_peer_holds_crown() ? P_GOLD : P_HOME;
            int w = text_width(tag, 1);
            draw_text(B, tag, sx - w / 2 + 1, sy + 1, P_BG, 1);
            draw_text(B, tag, sx - w / 2, sy, col, 1);
        }
    }
}

/* ------------------------------------------------------------------ buildings */

static inline uint8_t window_col(const bld_t *b, uint32_t h)
{
    return (b->flags & BF_LIT) ? ((h & 3) ? P_WIN_ON : P_WIN_OFF) : ((h & 7) ? P_WIN_OFF : P_WIN_WARM);
}

/* A row of a lit (north or south) face: t is fixed for the row, with storefront awnings & cornice detail. */
static void face_ns(uint8_t *row, int x0, int x1, float yc, const vb_t *v, const bld_t *b, int floors, float tw,
                    bool windows, uint8_t lit, uint8_t dark)
{
    if (x1 <= x0) return;
    bool north = yc < v->ry0;
    float e0 = north ? v->by0 : v->by1, e1 = north ? v->ry0 : v->ry1;
    float t = (e1 - e0) != 0 ? (yc - e0) / (e1 - e0) : 0;
    float fl = t * floors, ff = fl - floorf(fl);
    /* Crisp architectural cornice ledge near the top of tall downtown skyscrapers */
    if (!north && b->height >= 36 && fl > floors - 0.14f) {
        span(row, x0, x1, dark);
        return;
    }
    /* Street-level storefront awnings & bright shopfront windows on commercial south faces */
    bool shop = !north && windows && b->height >= 16 && b->style != BS_HOUSE && b->style != BS_SHED && fl < 0.96f;
    if (shop) {
        float fx0 = v->bx0 + t * (v->rx0 - v->bx0), fx1 = v->bx1 + t * (v->rx1 - v->bx1);
        if (fx1 - fx0 <= 0) { span(row, x0, x1, lit); return; }
        if (fl >= 0.72f) {
            static const uint8_t AWNING[5] = {
                P_CAR + CC_RED * 2, P_CAR + CC_TEAL * 2, P_CAR + CC_BLUE * 2,
                P_CAR + CC_YELLOW * 2, P_CAR + CC_GREEN * 2
            };
            uint8_t ac = AWNING[hash2(v->id, 13) % 5];
            for (int x = x0; x < x1; x++) {
                int stripe = (int)floorf((x - fx0) * 0.5f);
                row[x] = (stripe & 1) ? P_WHITE : ac;
            }
            return;
        }
        if (fl > 0.14f) {
            float k = tw / (fx1 - fx0), col = (x0 + 0.5f - fx0) * k;
            uint8_t sw = (b->flags & BF_LIT) ? P_WIN_WARM : P_GLASS_HI;
            for (int x = x0; x < x1; x++, col += k) {
                uint8_t c = lit;
                if (col > 0.1f && col < tw - 0.1f) {
                    float cf = col - floorf(col);
                    if (cf > 0.12f && cf < 0.88f) c = sw;
                }
                row[x] = c;
            }
            return;
        }
        span(row, x0, x1, dark);   /* dark sidewalk plinth base */
        return;
    }
    if (!windows || !(ff > 0.3f && ff < 0.8f)) { span(row, x0, x1, lit); return; }
    float fx0 = v->bx0 + t * (v->rx0 - v->bx0), fx1 = v->bx1 + t * (v->rx1 - v->bx1);
    if (fx1 - fx0 <= 0) { span(row, x0, x1, lit); return; }
    float k = tw / (fx1 - fx0), col = (x0 + 0.5f - fx0) * k;
    int last = -1;
    uint8_t wc = lit;
    for (int x = x0; x < x1; x++, col += k) {
        uint8_t c = lit;
        if (col > 0 && col < tw) {
            int ci = (int)col;
            float cf = col - ci;
            if (cf > 0.25f && cf < 0.75f) {
                if (ci != last) { last = ci; wc = window_col(b, hash2(v->id * 31 + (int)fl, ci + (north ? 300 : 400))); }
                c = wc;
            }
        }
        row[x] = c;
    }
}

/* A row of a dark (east or west) side face: narrow, so per pixel. */
static void face_ew(uint8_t *row, int x0, int x1, float yc, bool west, const vb_t *v, const bld_t *b, int floors,
                    float th, bool windows, uint8_t dark)
{
    if (x1 <= x0) return;
    if (!windows) { span(row, x0, x1, dark); return; }
    float e0 = west ? v->bx0 : v->bx1, e1 = west ? v->rx0 : v->rx1;
    float inv = (e1 - e0) != 0 ? 1.0f / (e1 - e0) : 0;
    for (int x = x0; x < x1; x++) {
        float t = (x + 0.5f - e0) * inv;
        float fy0 = v->by0 + t * (v->ry0 - v->by0), fy1 = v->by1 + t * (v->ry1 - v->by1);
        float fl = t * floors, ff = fl - floorf(fl);
        uint8_t c = dark;
        if (ff > 0.3f && ff < 0.8f && fy1 > fy0) {
            float col = (yc - fy0) / (fy1 - fy0) * th, cf = col - floorf(col);
            if (cf > 0.25f && cf < 0.75f && col > 0 && col < th)
                c = window_col(b, hash2(v->id * 31 + (int)fl, (int)col + (west ? 100 : 200)));
        }
        row[x] = c;
    }
}

/* A row of the roof: a flat fill, then the style's details as spans, then the rim. */
static void roof_row(uint8_t *row, int ra, int rb, float yc, const vb_t *v, const bld_t *b, uint8_t roof, uint8_t edge,
                     uint8_t lit, uint8_t dark)
{
    if (rb <= ra) return;
    float rw = v->rx1 - v->rx0, rh = v->ry1 - v->ry0, fy = (yc - v->ry0) / rh;
    /* screen x where the roof's fraction across is f */
    #define RX(f) ((int)ceilf(v->rx0 + (f) * rw - 0.5f))
    if (yc - v->ry0 < 1) { span(row, ra, rb, edge); return; }
    if (v->ry1 - yc < 1) { span(row, ra, rb, dark); return; }
    span(row, ra, rb, roof);
    if (b->style == BS_SHED && !(b->flags & BF_CRATE)) {
        if (rw > rh) {   /* stripes across: every other 2-pixel column */
            for (int x = ra; x < rb; x++)
                if ((((int)((x + 0.5f - v->rx0) / 2)) & 1) == 0) row[x] = edge;
        } else if ((((int)((yc - v->ry0) / 2)) & 1) == 0) {
            span(row, ra, rb, edge);
        }
    } else if (b->style == BS_HOUSE || (b->style == BS_SAND && b->height < 24)) {
        uint8_t back = lit == P_BLD + BS_HOUSE * 4 + 2 ? (uint8_t)(P_BLD + BS_BRICK * 4 + 0) : dark;
        if (rw > rh) {   /* ridge along x: the whole row is one colour */
            if (fabsf(fy - 0.5f) < 0.08f) span(row, ra, rb, edge);
            else if (fy > 0.5f) span(row, ra, rb, back);
        } else {         /* ridge along y: columns */
            int r0 = gfx_maxi(ra, RX(0.42f)), r1 = gfx_mini(rb, RX(0.58f)), h0 = gfx_maxi(ra, RX(0.5f));
            span(row, h0, rb, back);
            span(row, r0, r1, edge);
        }
    } else if (b->height > 54) {   /* rooftop helipad or elevator penthouse on tall towers */
        bool helipad = ((v->id & 1) == 0) && !(b->flags & (BF_BANK | BF_PRECINCT | BF_CLINIC | BF_GARAGE | BF_PAINT)) &&
                       rw >= 14.0f && rh >= 14.0f;
        if (helipad) {
            if (fy > 0.22f && fy < 0.78f) {
                int p0 = gfx_maxi(ra, RX(0.22f)), p1 = gfx_mini(rb, RX(0.78f));
                int q0 = gfx_maxi(ra, RX(0.27f)), q1 = gfx_mini(rb, RX(0.73f));
                if (fy < 0.27f || fy > 0.73f) span(row, p0, p1, P_LINE);
                else {
                    span(row, p0, p1, dark);
                    span(row, p0, gfx_mini(p1, q0), P_LINE);
                    span(row, gfx_maxi(p0, q1), p1, P_LINE);
                }
            }
        } else if (fy > 0.3f && fy < 0.7f) {
            int f0 = RX(0.3f), f1 = RX(0.7f), i0 = RX(0.34f), i1 = RX(0.66f);
            if (fy < 0.34f || fy > 0.66f) span(row, gfx_maxi(ra, f0), gfx_mini(rb, f1), edge);
            else {
                span(row, gfx_maxi(ra, f0), gfx_mini(rb, i0), edge);
                span(row, gfx_maxi(ra, i1), gfx_mini(rb, f1), edge);
            }
        }
    } else if ((b->flags & BF_LIT) && b->height > 24) {   /* a roof unit */
        uint32_t h = hash2(v->id, 7);
        float ax = 0.2f + (h % 50) / 100.0f, ay = 0.2f + ((h >> 8) % 50) / 100.0f;
        if (fy > ay && fy < ay + 0.12f) span(row, gfx_maxi(ra, RX(ax)), gfx_mini(rb, RX(ax + 0.15f)), dark);
    }
    /* the rim: lit on the west, dark on the east */
    int w = (int)ceilf(v->rx0 - 0.5f), e = (int)ceilf(v->rx1 - 0.5f) - 1;
    if (w >= ra && w < rb) row[w] = edge;
    if (e >= ra && e < rb && e != w) row[e] = dark;
    #undef RX
}

static void draw_building(const band_t *B, const vb_t *v)
{
    const bld_t *b = &city_bld[v->id];
    int base = P_BLD + b->style * 4;
    uint8_t roof = (uint8_t)base, edge = (uint8_t)(base + 1), lit = (uint8_t)(base + 2), dark = (uint8_t)(base + 3);
    if (b->flags & BF_CRATE) {
        roof = (uint8_t)(P_CAR + (b->colour % CC_COUNT) * 2), edge = roof, lit = (uint8_t)(roof + 1), dark = lit;
    }
    float ymin = fminf(v->by0, v->ry0), ymax = fmaxf(v->by1, v->ry1);
    int ya = gfx_maxi(B->y0, (int)floorf(ymin)), yb = gfx_mini(B->y1, (int)ceilf(ymax));
    if (ya >= yb) return;
    int floors = b->height / 9;
    if (floors < 1) floors = 1;
    bool windows = !(b->flags & BF_CRATE) && b->height >= 14;
    float tw = b->w * 2.0f, th = b->h * 2.0f;   /* window columns along each face */
    int wa = (int)ceilf(v->rx0 - 0.5f), wb = (int)ceilf(v->rx1 - 0.5f);   /* roof columns [wa, wb) */
    int rya = (int)ceilf(v->ry0 - 0.5f), ryb = (int)ceilf(v->ry1 - 0.5f) - 1;
    uint8_t tmp[LW];
    for (int y = ya; y < yb; y++) {
        float yc = y + 0.5f, lo = 0, hi = 1;
        /* the hull between footprint and roof: top edge by0 + t (ry0 - by0) <= yc */
        float A = v->by0, Bv = v->ry0 - v->by0;
        if (Bv > 1e-4f) hi = fminf(hi, (yc - A) / Bv);
        else if (Bv < -1e-4f) lo = fmaxf(lo, (yc - A) / Bv);
        else if (A > yc) continue;
        /* bottom edge: by1 + t (ry1 - by1) > yc */
        A = v->by1, Bv = v->ry1 - v->by1;
        if (Bv > 1e-4f) lo = fmaxf(lo, (yc - A) / Bv);
        else if (Bv < -1e-4f) hi = fminf(hi, (yc - A) / Bv);
        else if (A <= yc) continue;
        if (lo > hi) continue;
        float a0 = v->bx0 + lo * (v->rx0 - v->bx0), a1 = v->bx0 + hi * (v->rx0 - v->bx0);
        float b0 = v->bx1 + lo * (v->rx1 - v->bx1), b1 = v->bx1 + hi * (v->rx1 - v->bx1);
        int xa = (int)ceilf(fminf(a0, a1) - 0.5f), xb = (int)ceilf(fmaxf(b0, b1) - 0.5f);
        xa = gfx_maxi(xa, gfx_xa[y]), xb = gfx_mini(xb, gfx_xb[y]);
        if (xa >= xb) continue;
        uint8_t *row = gfx_row(B, y);
        uint8_t *dst = v->occlude ? tmp : row;
        int ma = gfx_maxi(xa, wa), mb = gfx_mini(xb, wb);
        face_ew(dst, xa, gfx_mini(xb, wa), yc, true, v, b, floors, th, windows, dark);
        face_ew(dst, gfx_maxi(xa, wb), xb, yc, false, v, b, floors, th, windows, dark);
        if (yc >= v->ry0 && yc < v->ry1) roof_row(dst, ma, mb, yc, v, b, roof, edge, lit, dark);
        else face_ns(dst, ma, mb, yc, v, b, floors, tw, windows, lit, dark);
        if (v->occlude) {
            /* Dynamic early-GTA X-ray cutaway: ghost-transparent building + crystal-clear spotlight over player! */
            float dy1 = (float)y - (D.psy - 4.0f);
            float dy2 = (float)y - (D.p2sy - 4.0f);
            bool on_roof_y = (y == rya || y == ryb);
            bool in_roof_y = (yc >= v->ry0 && yc < v->ry1);
            for (int x = xa; x < xb; x++) {
                bool rim = (x == xa || x == xb - 1) ||
                           (on_roof_y && x >= wa && x < wb) ||
                           (in_roof_y && (x == wa || x == wb - 1));
                float dx1 = (float)x - D.psx;
                float d2 = dx1 * dx1 + dy1 * dy1;
                if (D.has_p2) {
                    float dx2 = (float)x - D.p2sx;
                    float d2b = dx2 * dx2 + dy2 * dy2;
                    if (d2b < d2) d2 = d2b;
                }
                if (d2 < 15.0f * 15.0f) {
                    /* 100% clear X-ray window right around player & character outfit */
                } else if (rim) {
                    if (((x + y) & 1) == 0) row[x] = edge;
                } else if (d2 < 32.0f * 32.0f) {
                    /* 25% sparse translucent fade ring */
                    if ((x & 1) == 0 && (y & 1) == 0) row[x] = tmp[x];
                } else {
                    /* 50% ghosted glass dither across the rest of the tall skyscraper */
                    if (((x + y) & 1) == 0) row[x] = tmp[x];
                }
            }
        }
    }
    /* signs on special roofs (and "H" helipad emblems on tall towers) */
    const char *sign = (b->flags & BF_BANK) ? "$" : (b->flags & BF_PRECINCT) ? "P" : (b->flags & BF_CLINIC) ? "+" :
                       (b->flags & BF_GARAGE) ? "G" : (b->flags & BF_PAINT) ? "S" : NULL;
    uint8_t sc = (b->flags & BF_BANK) ? P_GOLD_DK : (b->flags & BF_PRECINCT) ? P_HEAT_B :
                 (b->flags & BF_CLINIC) ? P_CASH : (b->flags & BF_GARAGE) ? P_HOME : P_PAD_HI;
    if (!sign && b->height > 54 && (v->id & 1) == 0 && (v->rx1 - v->rx0) >= 14.0f && (v->ry1 - v->ry0) >= 14.0f) {
        sign = "H";
        sc = P_LINE;
    }
    if (sign) {
        int cx = (int)((v->rx0 + v->rx1) / 2), cy = (int)((v->ry0 + v->ry1) / 2);
        bool skip_sign = v->occlude && (dist2((float)cx, (float)cy, D.psx, D.psy - 4.0f) < 22.0f * 22.0f);
        if (!skip_sign && cy - 3 < B->y1 && cy + 4 >= B->y0) draw_text(B, sign, cx - 2, cy - 3, sc, 1);
    }
}

/* ------------------------------------------------------------------ HUD */

static void panel(const band_t *B, int y, int h, int w, uint8_t c)
{
    int x = LC - w / 2;
    if (y + h <= B->y0 || y >= B->y1) return;
    for (int r = 0; r < h; r++) {
        int inset = (r == 0 || r == h - 1) ? 1 : 0;
        hspan(B, y + r, x + inset, x + w - inset, c);
    }
}

static void draw_hud(const band_t *B)
{
    /* heat pips: five little lights along the top */
    if (B->y0 <= 13) {
        for (int i = 0; i < 5; i++) {
            int x = LC - 18 + i * 8, y = 9;
            uint8_t c = P_HEAT_OFF;
            if (i < W.heat) c = (W.seen || W.heat_flash > 0) ? ((D.flash ^ (i & 1)) ? P_HEAT_R : P_HEAT_B) : P_HEAT_R;
            hspan(B, y, x + 1, x + 4, c);
            hspan(B, y + 1, x, x + 5, c);
            hspan(B, y + 2, x, x + 5, c);
        }
    }
    /* cash and multiplier */
    char t[24];
    if (B->y0 <= 24 && B->y1 >= 15) {
        char m[8];
        snprintf(t, sizeof(t), "$%ld", (long)W.cash);
        snprintf(m, sizeof(m), " X%d", W.mult);
        int w = text_width(t, 1) + text_width(m, 1) + 1, x = LC - w / 2;
        draw_text(B, t, x + 1, 16, P_BG, 1);
        draw_text(B, t, x, 15, P_CASH, 1);
        draw_text(B, m, x + text_width(t, 1) + 2, 16, P_BG, 1);
        draw_text(B, m, x + text_width(t, 1) + 1, 15, P_GOLD, 1);
    }
    /* banner */
    if (W.banner_t > 0 && (W.banner[0] || W.sub[0])) {
        int lines = (W.banner[0] ? 1 : 0) + (W.sub[0] ? 1 : 0);
        int w = gfx_maxi(text_width(W.banner, 1), text_width(W.sub, 1)) + 8;
        int y = 28;
        panel(B, y, lines * 9 + 3, w, P_PANEL);
        if (W.banner[0]) draw_label(B, W.banner, y + 2, P_WHITE, 1), y += 9;
        if (W.sub[0]) draw_label(B, W.sub, y + 2, P_TARGET, 1);
    }
    if (W.big_t > 0 && W.big[0]) draw_label(B, W.big, 58, W.big_col, 2);
    /* the job or Bluetooth multiplayer HUD, at the bottom */
    const job_t *J = &W.job;
    if (W.mp.linked && B->y1 >= 118) {
        if (W.mp.mode == MP_MODE_RACE && W.mp.phase != MP_PH_IDLE) {
            if (W.mp.phase == MP_PH_COUNTDOWN) draw_label(B, "GET READY!", 118, P_TARGET, 1);
            else if (W.mp.phase == MP_PH_FINISH) draw_label(B, "RACE OVER!", 118, P_GOLD, 1);
            else {
                snprintf(t, sizeof(t), "%d:%02d", (int)W.mp.timer / 60, (int)W.mp.timer % 60);
                draw_label(B, t, 118, P_TARGET, 1);
            }
            snprintf(t, sizeof(t), "YOU %d/%d P2 %d/%d", W.mp.my_cp, W.mp.ncp, W.mp.peer_cp, W.mp.ncp);
            draw_label(B, t, 127, P_WHITE, 1);
        } else if (W.mp.mode == MP_MODE_CROWN && W.mp.phase != MP_PH_IDLE) {
            if (W.mp.phase == MP_PH_COUNTDOWN) {
                draw_label(B, "CROWN TAG!", 118, P_GOLD, 1);
            } else if (W.mp.phase == MP_PH_FINISH) {
                draw_label(B, "TIME UP!", 118, P_GOLD, 1);
            } else {
                snprintf(t, sizeof(t), "%d:%02d %s", (int)W.mp.timer / 60, (int)W.mp.timer % 60,
                         mp_i_hold_crown() ? "HOLD!" : "RAM P2");
                draw_label(B, t, 118, mp_i_hold_crown() ? P_GOLD : P_HOME, 1);
            }
            int my_p = (int)(W.mp.is_host ? W.mp.host_pts : W.mp.guest_pts);
            int p2_p = (int)(W.mp.is_host ? W.mp.guest_pts : W.mp.host_pts);
            snprintf(t, sizeof(t), "YOU %d  P2 %d", my_p, p2_p);
            draw_label(B, t, 127, mp_i_hold_crown() ? P_GOLD : P_WHITE, 1);
        } else {
            draw_label(B, "P2 LINKED  ROAM", 127, P_HOME, 1);
        }
    } else if (J->type && B->y1 >= 118) {
        if (J->timer > 0) {
            snprintf(t, sizeof(t), "%d:%02d", (int)J->timer / 60, (int)J->timer % 60);
            draw_label(B, t, 118, J->timer < 10 && D.blink ? P_JOB_R : P_TARGET, 1);
        }
        const char *hint = "";
        char hb[20];
        switch (J->type) {
        case J_COURIER: hint = "DELIVER"; break;
        case J_RACE: snprintf(hb, sizeof(hb), "CHECK %d/%d", J->cp, J->ncp); hint = hb; break;
        case J_BOOST: hint = J->stage ? (W.in_car && W.car == J->car ? "TO GARAGE" : "GET BACK IN") : "STEAL IT"; break;
        case J_TAKEDOWN: hint = "WRECK IT"; break;
        case J_GETAWAY: hint = J->stage ? "TO GARAGE" : W.in_car ? "TO THE BANK" : "GET A CAR"; break;
        }
        draw_label(B, hint, 127, P_WHITE, 1);
    } else if ((W.mp.state == PLAT_MP_HOSTING || W.mp.state == PLAT_MP_SCANNING) && B->y1 >= 127) {
        draw_label(B, W.mp.state == PLAT_MP_HOSTING ? "BLE: HOSTING..." : "BLE: SCANNING...", 127,
                   D.blink ? P_HOME : P_GREY, 1);
    } else if (W.mode == MODE_PLAY && W.mode_t < 8 && B->y1 >= 127) {
        draw_label(B, "PWR: MENU + HELP", 127, P_WHITE, 1);
    }
    if (W.god && B->y1 >= 143) draw_label(B, "TEST", 143, P_JOB_R, 1);   /* never leave the board like this */
    /* the car's damage */
    if (W.in_car && B->y1 >= 138 && B->y0 <= 141) {
        const car_t *c = &W.cars[W.car];
        float f = clampf(c->hp / MODELS[c->model].hp, 0, 1);
        int w = 30, x = LC - w / 2, n = (int)(w * f + 0.5f);
        uint8_t col = f > 0.6f ? P_CASH : f > 0.3f ? P_TARGET : P_JOB_R;
        fill_rect(B, x - 1, 138, w + 2, 4, P_BG);
        fill_rect(B, x, 139, w, 2, P_HEAT_OFF);
        fill_rect(B, x, 139, n, 2, col);
    } else if (!W.in_car && W.php < 99 && B->y1 >= 138) {
        int w = 20, x = LC - w / 2, n = (int)(w * W.php / 100);
        fill_rect(B, x, 139, w, 2, P_HEAT_OFF);
        fill_rect(B, x, 139, n, 2, P_JOB_R);
    }
}

/* centred text with a 2-pixel dark outline, readable over any roof: each lit pixel of the glyphs
 * is first drawn as a dark square 2 pixels bigger all round, then the text on top */
static void outlined(const band_t *B, const char *t, int y, uint8_t c, int scale)
{
    int x = LC - text_width(t, scale) / 2;
    if (y - 2 >= B->y1 || y + PIXFONT_H * scale + 2 <= B->y0) return;
    for (const char *p = t; *p; p++, x += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*p;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch <= 32 || ch >= 127) continue;
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            int ry = y + r * scale;
            if (ry - 2 >= B->y1 || ry + scale + 2 <= B->y0) continue;
            for (int i = 0; i < PIXFONT_W; i++)
                if ((g[r] >> (PIXFONT_W - 1 - i)) & 1) fill_rect(B, x + i * scale - 2, ry - 2, scale + 4, scale + 4, P_BG);
        }
    }
    draw_text(B, t, LC - text_width(t, scale) / 2, y, c, scale);
}

static void draw_title(const band_t *B)
{
    outlined(B, "RING", 34, P_GOLD, 3);
    outlined(B, "ROAD", 58, P_GOLD, 3);
    outlined(B, "STEAL. DRIVE. GET PAID.", 86, P_WHITE, 1);
    if (D.blink) outlined(B, "TAP TO DRIVE", 100, P_TARGET, 1);
    outlined(B, "PWR: MENU + HELP", 114, P_GREY, 1);
    if (W.cash) {
        char t[24];
        snprintf(t, sizeof(t), "$%ld  X%d", (long)W.cash, W.mult);
        outlined(B, t, 128, P_CASH, 1);
    }
}

static void map_dot(const band_t *B, float wx, float wy, uint8_t c, int r)
{
    int x = (int)(wx / TS) - MAP_N / 2 + LC, y = (int)(wy / TS) - MAP_N / 2 + LC;
    fill_rect(B, x - r, y - r, 2 * r + 1, 2 * r + 1, c);
}

static void draw_map(const band_t *B)
{
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) row[x] = s_map[y][x];
    }
    static const uint8_t PC[PL_COUNT] = {P_HOME, P_GOLD, P_HEAT_B, P_WHITE, P_PAINT, P_JOB_G};
    static const uint8_t TC[3] = {P_JOB_G, P_JOB_Y, P_JOB_R};
    for (int i = 0; i < city_nplace; i++) {
        const place_t *p = &city_place[i];
        if (p->kind == PL_BEACON && (W.job.type || W.mp.linked)) continue;
        map_dot(B, p->tx * TS + 8, p->ty * TS + 8, p->kind == PL_BEACON ? TC[p->tier] : PC[p->kind], 1);
    }
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (c->used && c->role == R_POLICE && c->ai == AI_CHASE) map_dot(B, c->x, c->y, D.flash ? P_HEAT_R : P_HEAT_B, 0);
    }
    if (W.mp.linked && W.mp.mode == MP_MODE_RACE && W.mp.phase != MP_PH_IDLE) {
        for (int i = W.mp.my_cp; i < W.mp.ncp; i++)
            map_dot(B, W.mp.cpx[i] * TS + 8, W.mp.cpy[i] * TS + 8, i == W.mp.my_cp ? P_TARGET : P_TARGET_DK, 1);
    }
    float gx, gy;
    if (game_target(&gx, &gy) && D.blink) map_dot(B, gx, gy, P_TARGET, 2);
    if (W.mp.linked && W.mp.peer_valid && D.blink)
        map_dot(B, W.mp.px, W.mp.py, mp_peer_holds_crown() ? P_GOLD : P_HOME, 1);
    if (D.blink) map_dot(B, player_x(), player_y(), P_WHITE, 1);
    draw_label(B, "MAP", 8, P_WHITE, 1);
    draw_label(B, "TAP: BACK", 140, P_TARGET, 1);
}

/* ------------------------------------------------------------------ the menu */

static int s_my;   /* the menu's vertical offset: negative while it slides down */

/* One of the menu's buttons: a centred word, or a name on the left and its value on the right. */
static void mbutton(const band_t *B, int row, const char *t, uint8_t tc, const char *v, uint8_t vc)
{
    int y = MENU_Y0 + row * MENU_DY + s_my, x = LC - MENU_BW / 2;
    if (y + MENU_BH <= B->y0 || y >= B->y1) return;
    for (int r = 0; r < MENU_BH; r++) {
        int e = r == 0 || r == MENU_BH - 1;
        hspan(B, y + r, x + e, x + MENU_BW - e, r == 0 ? P_PANEL_HI : P_PANEL);
    }
    if (v) {
        draw_text(B, t, x + 5, y + 4, tc, 1);
        draw_text(B, v, x + MENU_BW - 5 - text_width(v, 1), y + 4, vc, 1);
    } else {
        draw_text(B, t, LC - text_width(t, 1) / 2, y + 4, tc, 1);
    }
}

static void mlabel(const band_t *B, const char *t, int y, uint8_t c) { draw_label(B, t, y + s_my, c, 1); }

static void menu_main(const band_t *B)
{
    char t[32];
    mlabel(B, W.menu_from == MODE_TITLE ? "RING ROAD" : "PAUSED", 11, P_GOLD);
    snprintf(t, sizeof(t), "$%ld  X%d", (long)W.cash, W.mult);
    mlabel(B, t, 22, P_CASH);
    if (W.menu_from == MODE_PLAY) {
        /* Compact mini-portrait of your randomized character's current street outfit */
        draw_person_outfit(B, 37, 28 + s_my, 1.0f, 0.35f, &W.outfit, PS_WALK, 0.0f, false);
    }
    mbutton(B, 0, W.menu_from == MODE_TITLE ? "BACK" : "RESUME", P_CASH, NULL, 0);
    mbutton(B, 1, "MAP", P_WHITE, NULL, 0);
    mbutton(B, 2, "HELP", P_WHITE, NULL, 0);
    mbutton(B, 3, "SETTINGS", P_WHITE, NULL, 0);
    uint8_t mpc = W.mp.linked ? P_CASH : W.mp.state != PLAT_MP_OFF ? P_TARGET : P_GREY;
    if (W.job.type && W.menu_from == MODE_PLAY) {
        mbutton(B, 4, "QUIT JOB", P_JOB_R, NULL, 0);
        mbutton(B, 5, "BLUETOOTH", P_HOME, mp_state_name(), mpc);
    } else {
        mbutton(B, 4, "BLUETOOTH", P_HOME, mp_state_name(), mpc);
    }
    if (W.god) mlabel(B, "TEST MODE ON", 124, P_JOB_R);
    mlabel(B, "PWR: CLOSE", 136, P_GREY);
}

static void menu_help(const band_t *B)
{
    const help_page_t *h = &HELP[W.help_page % HELP_PAGES];
    mlabel(B, h->title, 16, P_GOLD);
    for (int i = 0; i < HELP_LINES && h->line[i]; i++) mlabel(B, h->line[i], 30 + i * 11, P_WHITE);
    /* where you are: a dot per page */
    int w = HELP_PAGES * 7 - 3, x = LC - w / 2, y = 112 + s_my;
    for (int i = 0; i < HELP_PAGES; i++) fill_rect(B, x + i * 7, y, 4, 4, i == W.help_page ? P_TARGET : P_HEAT_OFF);
    if (W.help_page > 0) draw_text(B, "<", 6, 72 + s_my, P_TARGET, 1);
    draw_text(B, ">", LW - 11, 72 + s_my, P_TARGET, 1);
    mlabel(B, W.help_page + 1 < HELP_PAGES ? "TAP: NEXT" : "TAP: DONE", 123, P_TARGET);
}

static void menu_settings(const band_t *B)
{
    static const char *const SND[3] = {"MUTE", "QUIET", "LOUD"};
    static const char *const HOW[3] = {"FINGER STEERING", "TIP TO STEER", "TURN TO STEER"};
    mlabel(B, "SETTINGS", 11, P_GOLD);
    mlabel(B, HOW[W.steer_mode % 3], 22, P_TARGET);
    bool gyro = W.steer_mode == STEER_GYRO, tilt = W.steer_mode == STEER_TILT;
    mbutton(B, 0, "GYRO STEER", P_WHITE, gyro ? "ON" : "OFF", gyro ? P_CASH : P_GREY);
    mbutton(B, 1, "TILT STEER", P_WHITE, tilt ? "ON" : "OFF", tilt ? P_CASH : P_GREY);
    mbutton(B, 2, "SOUND", P_WHITE, SND[W.sound % 3], W.sound ? P_CASH : P_GREY);
    mbutton(B, 3, "SET LEVEL", P_WHITE, NULL, 0);
    {
        int y = MENU_Y0 + 4 * MENU_DY + s_my, x = LC - MENU_BW / 2;
        if (y + MENU_BH > B->y0 && y < B->y1) {
            int hw = MENU_BW / 2 - 2;
            for (int r = 0; r < MENU_BH; r++) {
                int e = r == 0 || r == MENU_BH - 1;
                hspan(B, y + r, x + e, x + hw - e, r == 0 ? P_GOLD : P_PANEL);
                hspan(B, y + r, x + hw + 4 + e, x + MENU_BW - e, r == 0 ? P_PANEL_HI : P_PANEL);
            }
            draw_text(B, "LIBRARY", x + hw / 2 - text_width("LIBRARY", 1) / 2, y + 4, P_GOLD, 1);
            draw_text(B, "BACK", x + hw + 4 + hw / 2 - text_width("BACK", 1) / 2, y + 4, P_TARGET, 1);
        }
    }
    /* live: where the wheel (or the tilt) is now, as a slider */
    if (gyro || tilt) {
        float v = gyro ? wheel_steer() : clampf((W.gx - W.gx0) / 0.42f, -1, 1);
        int w = 70, x = LC - w / 2, y = 124 + s_my, m = LC + (int)(v * (w / 2 - 2));
        fill_rect(B, x, y, w, 2, P_HEAT_OFF);
        fill_rect(B, LC, y - 2, 1, 6, P_GREY);
        fill_rect(B, m - 1, y - 3, 3, 8, P_TARGET);
        mlabel(B, "MOVE IT TO TRY", 131, P_GREY);
    }
}

static void menu_mp(const band_t *B)
{
    char sub[24];
    mlabel(B, "BLUETOOTH", 11, P_HOME);
    if (W.mp.linked) {
        if (W.mp.rssi < 0) snprintf(sub, sizeof(sub), "%s %d DBM", W.mp.is_host ? "HOST" : "GUEST", (int)W.mp.rssi);
        else snprintf(sub, sizeof(sub), "YOU ARE %s", W.mp.is_host ? "HOST" : "GUEST");
        mlabel(B, sub, 22, P_CASH);
        mbutton(B, 0, "RESUME", P_CASH, NULL, 0);
        mbutton(B, 1, "GAME", P_WHITE, mp_mode_name(W.mp.mode), P_GOLD);
        mbutton(B, 2, "WARP TO P2", P_HOME, NULL, 0);
        mbutton(B, 3, "DISCONNECT", P_JOB_R, NULL, 0);
        mbutton(B, 4, "BACK", P_WHITE, NULL, 0);
        if (W.mp.my_wins || W.mp.peer_wins) {
            snprintf(sub, sizeof(sub), "WINS %u - %u", (unsigned)W.mp.my_wins, (unsigned)W.mp.peer_wins);
            mlabel(B, sub, 124, P_GOLD);
        } else {
            mlabel(B, "TAP GAME TO PLAY", 124, P_GREY);
        }
        mlabel(B, "ROAM/RACE/TAG", 134, P_GREY);
    } else {
        bool a = W.mp.state == PLAT_MP_AUTO;
        bool h = W.mp.state == PLAT_MP_HOSTING;
        bool j = W.mp.state == PLAT_MP_SCANNING || W.mp.state == PLAT_MP_CONNECTING;
        bool o = W.mp.state == PLAT_MP_OFF;

        if (a) mlabel(B, "AUTO: FINDING", 22, P_CASH);
        else if (h) mlabel(B, "HOSTING: WAIT", 22, D.blink ? P_HOME : P_WHITE);
        else if (W.mp.state == PLAT_MP_CONNECTING) mlabel(B, "CONNECTING...", 22, P_GOLD);
        else if (j) mlabel(B, "JOINING: SCAN", 22, D.blink ? P_TARGET : P_WHITE);
        else mlabel(B, "OFF (SOLO)", 22, P_GREY);

        mbutton(B, 0, a ? "> AUTO LINK" : "  AUTO LINK", a ? P_CASH : P_WHITE, a ? "ON" : "", P_CASH);
        mbutton(B, 1, h ? "> HOST GAME" : "  HOST GAME", h ? P_HOME : P_WHITE, h ? "ON" : "", P_CASH);
        mbutton(B, 2, j ? "> JOIN GAME" : "  JOIN GAME", j ? P_TARGET : P_WHITE, j ? "ON" : "", P_CASH);
        mbutton(B, 3, o ? "> OFF (SOLO)" : "  TURN OFF", o ? P_GREY : P_JOB_R, "", P_GREY);
        mbutton(B, 4, "BACK", P_TARGET, NULL, 0);

        if (a) {
            mlabel(B, "PUT 2 BOARDS NEAR", 124, P_HOME);
            mlabel(B, "LINKS ITSELF", 134, P_GREY);
        } else if (h) {
            mlabel(B, "YOU ARE HOST (P1)", 124, P_HOME);
            mlabel(B, "P2: TAP JOIN", 134, P_TARGET);
        } else if (j) {
            mlabel(B, "LOOKING FOR HOST", 124, P_TARGET);
            mlabel(B, "P1: TAP HOST", 134, P_HOME);
        } else {
            mlabel(B, "1:HOST  2:JOIN", 124, P_WHITE);
            mlabel(B, "OR AUTO LINK", 134, P_HOME);
        }
    }
}

/* The menu over the city: it slides down from the top when it opens. */
static void draw_menu(const band_t *B, int edge)
{
    for (int y = B->y0; y < B->y1 && y < edge; y++) hspan(B, y, gfx_xa[y], gfx_xb[y], P_BG);
    if (edge < LH && edge - 1 >= B->y0 && edge - 1 < B->y1) hspan(B, edge - 1, gfx_xa[edge - 1], gfx_xb[edge - 1], P_GOLD);
    s_my = edge - LH;
    switch (W.menu) {
    case MENU_HELP: menu_help(B); break;
    case MENU_SET: menu_settings(B); break;
    case MENU_MP: menu_mp(B); break;
    default: menu_main(B); break;
    }
}

/* ------------------------------------------------------------------ the band */

extern uint32_t draw_prof_us[8];
void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;
    int edge = LH;
    if (W.mode == MODE_PAUSE) {
        if (W.menu == MENU_MAP) { draw_map(B); return; }
        edge = (int)(clampf(W.menu_anim, 0, 1) * LH + 0.5f);
        if (B->y1 <= edge) { draw_menu(B, edge); return; }
    }
    int64_t t0 = plat_now_us(), t1;
#define PROF(k) (t1 = plat_now_us(), draw_prof_us[k] += (uint32_t)(t1 - t0), t0 = t1)
    draw_ground(B);
    draw_bld_shadows(B);
    PROF(0);
    draw_markers(B);
    draw_cars(B);
    draw_people(B);
    draw_fire(B);
    draw_fx(B, false);
    PROF(1);
    draw_trees(B);
    PROF(2);
    /* Two-pass oblique depth split: buildings north of player draw behind the character's head,
     * while tall buildings south/beside the player draw after (with X-ray cutaway transparency!). */
    bool split_player = !W.in_car && (W.mode == MODE_PLAY || W.mode == MODE_DOWN || W.mode == MODE_PAUSE);
    for (int i = 0; i < D.nb; i++) {
        const vb_t *v = &D.vb[i];
        if (split_player && v->by1 > D.psy + 0.5f) continue;
        if (fmaxf(v->by1, v->ry1) < B->y0 || fminf(v->by0, v->ry0) >= B->y1) continue;
        draw_building(B, v);
    }
    if (split_player) {
        draw_player_sprite(B);
        for (int i = 0; i < D.nb; i++) {
            const vb_t *v = &D.vb[i];
            if (v->by1 <= D.psy + 0.5f) continue;
            if (fmaxf(v->by1, v->ry1) < B->y0 || fminf(v->by0, v->ry0) >= B->y1) continue;
            draw_building(B, v);
        }
    }
    PROF(3);
    draw_target_arrow(B);
    draw_fx(B, true);
    if (W.mode == MODE_PAUSE) { draw_menu(B, edge); return; }   /* the city still shows below it */
    if (W.mode == MODE_TITLE) draw_title(B);
    else draw_hud(B);
    PROF(4);
    gfx_clip(false);
    ring_draw(B, D.ring);
    gfx_clip(true);
    PROF(5);
}
uint32_t draw_prof_us[8];
