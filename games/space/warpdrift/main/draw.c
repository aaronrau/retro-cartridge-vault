// Warp Drift circular AMOLED renderer (155x155, VIEW_R=74): Stars, Gravity Planet, Ships, FTL Map.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

static float s_shake_x, s_shake_y;

static float wrap_delta(float d, float maxv)
{
    float half = maxv * 0.5f;
    if (d >  half) d -= maxv;
    if (d < -half) d += maxv;
    return d;
}

static void world_to_screen(float wx, float wy, int *sx, int *sy)
{
    float dx = wrap_delta(wx - W.cam_x, ARENA_W);
    float dy = wrap_delta(wy - W.cam_y, ARENA_H);
    *sx = LC + (int)(dx + s_shake_x);
    *sy = LC + (int)(dy + s_shake_y);
}

static void rot_pt(float cx, float cy, float ang, float lx, float ly, int *ox, int *oy)
{
    float c = cosf(ang), s = sinf(ang);
    *ox = (int)(cx + lx * c - ly * s);
    *oy = (int)(cy + lx * s + ly * c);
}

void draw_prepare(void)
{
    if (W.shake_t > 0.0f) {
        s_shake_x = sinf(W.t * 68.0f) * 2.2f;
        s_shake_y = cosf(W.t * 74.0f) * 2.2f;
    } else {
        s_shake_x = 0.0f;
        s_shake_y = 0.0f;
    }
}

/* Crisp deep-space parallax starfield */
static void draw_starfield(const band_t *B, float ox, float oy, bool nebula)
{
    if (nebula) {
        draw_circle(B, 52, 58, 38, P_NEBULA_DK);
        draw_circle(B, 102, 92, 34, P_NEBULA_DK);
        draw_circle(B, 62, 66, 20, P_NEBULA);
    }
    for (int i = 0; i < 42; i++) {
        uint32_t h = (uint32_t)(i * 2654435761u + 0x9E3779B9u);
        float par = (i & 1) ? 0.45f : 0.22f;
        int sx = (int)(h % LW) - (int)(ox * par);
        int sy = (int)((h >> 9) % LH) - (int)(oy * par);
        sx = ((sx % LW) + LW) % LW;
        sy = ((sy % LH) + LH) % LH;
        if (sy < B->y0 || sy >= B->y1) continue;
        uint8_t col = ((i % 7) == 0) ? P_CYAN : (((i % 5) == 0) ? P_WHITE : P_SILVER);
        if ((i % 4) == 0 && (((int)(W.t * 4.0f) + i) & 3) == 0) col = P_DGREY;
        put_px(B, sx, sy, col);
    }
}

/* Classic 1990 DOS top-down starship 19x19 pixel-art sprites (facing RIGHT +X, center = (9, 9)) */
#define SHIP_SPR_SZ 19

static const char *const SHIP_SPR[SHIP_COUNT][SHIP_SPR_SZ] = {
    [SHIP_VANGUARD] = {
        /* Starter Industrial Cruiser: twin forward cannon pylons, silver/steel-blue plating,
         * red tactical wing stripes, gold point-defense nodes, cyan bridge & twin rear nacelles */
        "....DDD............",
        "...DRRGD...........",
        "..DDSSGGD..........",
        ".DGGSSBBGD.........",
        "DbbGSDGSBGD........",
        "DccSSDGSSGGD.......",
        "DbbSYWGGSSGDDGGYC..",
        "..DDWSWDCCDSSWWSD..",
        ".DDGWSWcCWSSSWWSSD.",
        "DDGGSSWcCWSSSWWWSSD",
        ".DDGWSWcCWSSSWWSSD.",
        "..DDWSWDCCDSSWWSD..",
        "DbbSYWGGSSGDDGGYC..",
        "DccSSDGSSGGD.......",
        "DbbGSDGSBGD........",
        ".DGGSSBBGD.........",
        "..DDSSGGD..........",
        "...DRRGD...........",
        "....DDD............",
    },
    [SHIP_PYROCLAST] = {
        /* Heavy Assault Dreadnought: armored twin-prong siege bow, bronze/orange/crimson hull,
         * glowing molten solar core & triple rear fusion nozzles */
        "...................",
        "....DDDD...........",
        "..DDrrOODD.........",
        ".DrOOyOOOrDDD......",
        "DrOyDDyOOrGGDD.....",
        "DyyODDDyOOrSSGOD...",
        "DccDDGDDyOOrSSYYOC.",
        ".DDrGDDyYOYrGDDDD..",
        "DccrGDYOWOYrGD.....",
        "DccrGDYWWWYrGGD....",
        "DccrGDYOWOYrGD.....",
        ".DDrGDDyYOYrGDDDD..",
        "DccDDGDDyOOrSSYYOC.",
        "DyyODDDyOOrSSGOD...",
        "DrOyDDyOOrGGDD.....",
        ".DrOOyOOOrDDD......",
        "..DDrrOODD.........",
        "....DDDD...........",
        "...................",
    },
    [SHIP_SPECTRE] = {
        /* Stealth Crescent Blade: swept-forward obsidian/violet wings, razor pink/white energy
         * leading edge, glowing cyan phase core & twin needle thrusters */
        ".........DDD.......",
        ".......DDppKD......",
        "......DppPPWKD.....",
        ".....DpPPDWWKD.....",
        "....DpPPDDPKD......",
        "...DpPPDDPKD.......",
        "..DDpPDCPKD........",
        ".DccPPCCPD..DDD....",
        ".DppPCWWPDDPPWWK...",
        "..DpPCWWPPPPPWWWK..",
        ".DppPCWWPDDPPWWK...",
        ".DccPPCCPD..DDD....",
        "..DDpPDCPKD........",
        "...DpPPDDPKD.......",
        "....DpPPDDPKD......",
        ".....DpPPDWWKD.....",
        "......DppPPWKD.....",
        ".......DDppKD......",
        ".........DDD.......",
    },
    [SHIP_AEGIS] = {
        /* Support Carrier: emerald/titanium twin catamaran wing booms with golden drone bays,
         * ion cannon tips & central glowing cyan shield dome */
        "...................",
        "...DDDDDDDDD.......",
        "..DeeEEEEEGGDD.....",
        ".DeEESSYYSSGGCD....",
        ".DccEEDDDDDGGDD....",
        "..DeeEED..DD.......",
        "....DeEGDD.........",
        "..DDeeEScCCSD......",
        ".DccEEScCWWCSD.....",
        ".DccEEScCWWCSSD....",
        ".DccEEScCWWCSD.....",
        "..DDeeEScCCSD......",
        "....DeEGDD.........",
        "..DeeEED..DD.......",
        ".DccEEDDDDDGGDD....",
        ".DeEESSYYSSGGCD....",
        "..DeeEEEEEGGDD.....",
        "...DDDDDDDDD.......",
        "...................",
    },
};

static inline uint8_t ship_char_col(char ch, bool hit_flash, bool is_p2)
{
    if (ch == '.') return 0;
    if (hit_flash) return P_WHITE;
    switch (ch) {
    case 'W': return P_WHITE;
    case 'S': return P_SILVER;
    case 'G': return P_GREY;
    case 'D': return P_DGREY;
    case 'C': return P_CYAN;
    case 'c': return P_CYAN_DK;
    case 'B': return is_p2 ? P_GOLD_DK : P_BLUE;
    case 'b': return P_BLUE_DK;
    case 'R': return is_p2 ? P_GOLD : P_RED;
    case 'r': return P_RED_DK;
    case 'Y': return P_GOLD;
    case 'y': return P_GOLD_DK;
    case 'O': return P_ORANGE;
    case 'E': return P_GREEN;
    case 'e': return P_GREEN_DK;
    case 'P': return P_PURPLE;
    case 'p': return P_PURPLE_DK;
    case 'K': return P_PINK;
    default:  return P_SILVER;
    }
}

/* Fast band-clipped inverse-rotated pixel-art starship blitter (zero gaps at any angle!) */
static void draw_ship_bitmap(const band_t *B, float cx, float cy, float ang,
                             uint8_t ship_id, float sc, bool hit_flash, bool is_p2)
{
    if (ship_id >= SHIP_COUNT) ship_id = SHIP_VANGUARD;
    const float half = (float)(SHIP_SPR_SZ - 1) * 0.5f; /* 9.0f */
    int rad = (int)ceilf(half * 1.42f * sc) + 1;
    int y0 = (int)floorf(cy) - rad;
    int y1 = (int)ceilf(cy) + rad;
    if (y1 < B->y0 || y0 >= B->y1) return;
    if (y0 < B->y0) y0 = B->y0;
    if (y1 >= B->y1) y1 = B->y1 - 1;

    int x0 = (int)floorf(cx) - rad;
    int x1 = (int)ceilf(cx) + rad;
    if (x1 < 0 || x0 >= LW) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= LW) x1 = LW - 1;

    float inv_sc = 1.0f / sc;
    float ca = cosf(ang) * inv_sc;
    float sa = sinf(ang) * inv_sc;
    const char *const *spr = SHIP_SPR[ship_id];

    for (int py = y0; py <= y1; py++) {
        float dy = ((float)py + 0.5f) - cy;
        float dx0 = ((float)x0 + 0.5f) - cx;
        /* Inverse rotate screen offset (dx, dy) by -ang into sprite local (u, v) */
        float u =  dx0 * ca + dy * sa + half + 0.5f;
        float v = -dx0 * sa + dy * ca + half + 0.5f;
        uint8_t *row = B->px + (py - B->y0) * LWP;
        for (int px = x0; px <= x1; px++, u += ca, v -= sa) {
            int iu = (int)floorf(u);
            int iv = (int)floorf(v);
            if ((unsigned)iu < SHIP_SPR_SZ && (unsigned)iv < SHIP_SPR_SZ) {
                char ch = spr[iv][iu];
                if (ch != '.') row[px] = ship_char_col(ch, hit_flash, is_p2);
            }
        }
    }
}

static void draw_thruster_plume(const band_t *B, float cx, float cy, float ang,
                                float sc, float lx, float ly, float fl, bool whip)
{
    int tx0, ty0, tx1, ty1, tx2, ty2;
    rot_pt(cx, cy, ang, lx * sc, (ly - 1.3f) * sc, &tx0, &ty0);
    rot_pt(cx, cy, ang, lx * sc, (ly + 1.3f) * sc, &tx1, &ty1);
    rot_pt(cx, cy, ang, lx * sc - fl, ly * sc, &tx2, &ty2);
    draw_tri(B, tx0, ty0, tx1, ty1, tx2, ty2, whip ? P_CYAN : P_ORANGE);
    rot_pt(cx, cy, ang, lx * sc - fl * 0.55f, ly * sc, &tx2, &ty2);
    draw_tri(B, tx0, ty0, tx1, ty1, tx2, ty2, whip ? P_WHITE : P_GOLD);
}

/* Draw any of the 4 detailed classic pixel-art starships at (cx, cy) rotated by ang */
static void draw_ship_sprite(const band_t *B, float cx, float cy, float ang, uint8_t ship_id,
                             float sc, bool thrusting, int shields, float hit_t, bool cloaked,
                             bool whip, bool is_p2)
{
    if (cloaked && (((int)(W.t * 14.0f)) & 1)) {
        /* Translucent stealth shimmer */
        draw_ring(B, (int)cx, (int)cy, (int)(9.0f * sc), P_PURPLE_DK);
        return;
    }

    /* Gravity Whip cyan speed ring */
    if (whip) {
        draw_ring(B, (int)cx, (int)cy, (int)(12.5f * sc), P_CYAN);
    }

    /* Engine exhaust plumes aligned to each ship's real rear nacelles! */
    if (thrusting) {
        float fl = (5.2f + sinf(W.t * 42.0f) * 1.9f) * sc;
        switch (ship_id) {
        case SHIP_VANGUARD:
            /* Twin armored rear engine nacelles */
            draw_thruster_plume(B, cx, cy, ang, sc, -8.2f, -4.0f, fl, whip);
            draw_thruster_plume(B, cx, cy, ang, sc, -8.2f,  4.0f, fl, whip);
            break;
        case SHIP_PYROCLAST:
            /* Heavy triple fusion exhausts */
            draw_thruster_plume(B, cx, cy, ang, sc, -8.0f, -3.0f, fl * 0.85f, whip);
            draw_thruster_plume(B, cx, cy, ang, sc, -8.5f,  0.0f, fl * 1.10f, whip);
            draw_thruster_plume(B, cx, cy, ang, sc, -8.0f,  3.0f, fl * 0.85f, whip);
            break;
        case SHIP_SPECTRE:
            /* Twin stealth phase needles */
            draw_thruster_plume(B, cx, cy, ang, sc, -7.2f, -2.0f, fl, true);
            draw_thruster_plume(B, cx, cy, ang, sc, -7.2f,  2.0f, fl, true);
            break;
        case SHIP_AEGIS:
        default:
            /* Twin catamaran + central drive */
            draw_thruster_plume(B, cx, cy, ang, sc, -7.5f, -5.0f, fl * 0.85f, whip);
            draw_thruster_plume(B, cx, cy, ang, sc, -7.5f,  0.0f, fl * 0.95f, whip);
            draw_thruster_plume(B, cx, cy, ang, sc, -7.5f,  5.0f, fl * 0.85f, whip);
            break;
        }
    }

    /* Detailed 19x19 pixel-art hull */
    draw_ship_bitmap(B, cx, cy, ang, ship_id, sc, hit_t > 0.0f, is_p2);

    /* Shield Bubble ring(s) wrapping around the hull */
    if (shields > 0) {
        int sr = (int)(11.0f * sc);
        draw_ring(B, (int)cx, (int)cy, sr, shields >= 2 ? P_CYAN : P_CYAN_DK);
        if (shields >= 3) draw_ring(B, (int)cx, (int)cy, sr + 2, P_WHITE);
    }
}

/* Central Planetary Gravity Well */
static void draw_planet(const band_t *B)
{
    if (!W.planet.active) return;
    int px, py;
    world_to_screen(W.planet.x, W.planet.y, &px, &py);
    int r = (int)W.planet.r;
    if (py + r + 24 < B->y0 || py - r - 24 >= B->y1) return;

    /* Subtle Gravity Well orbital guide rings */
    draw_ring(B, px, py, r + 14, P_BLUE_DK);
    if (((int)(W.t * 3.0f)) & 1) draw_ring(B, px, py, r + 24, P_SPACE);

    uint8_t base = P_BLUE, band1 = P_GREEN, hi = P_CYAN;
    if (W.planet.kind == 1)      { base = P_GOLD_DK; band1 = P_ORANGE; hi = P_GOLD; }
    else if (W.planet.kind == 2) { base = P_RED_DK;  band1 = P_ORANGE; hi = P_GOLD; }
    else if (W.planet.kind == 3) { base = P_CYAN_DK; band1 = P_CYAN;   hi = P_WHITE; }

    draw_circle(B, px, py, r, base);
    /* Planetary bands & highlight crescent */
    fill_rect(B, px - r + 3, py - 3, (r - 3) * 2, 2, band1);
    fill_rect(B, px - r + 5, py + 3, (r - 5) * 2, 2, band1);
    draw_circle(B, px - r / 3, py - r / 3, r / 3, hi);

    /* Diagonal ring for Gas Giant */
    if (W.planet.kind == 1) {
        draw_line(B, px - r - 6, py + 4, px + r + 6, py - 4, P_GOLD);
        draw_line(B, px - r - 5, py + 5, px + r + 5, py - 3, P_GOLD_DK);
    }
}

/* Faceted rotating Asteroids */
static void draw_roids(const band_t *B)
{
    for (int i = 0; i < MAX_ROIDS; i++) {
        const roid_t *r = &W.roids[i];
        if (!r->active) continue;
        int sx, sy;
        world_to_screen(r->x, r->y, &sx, &sy);
        int ir = (int)r->r;
        if (sy + ir + 3 < B->y0 || sy - ir - 3 >= B->y1) continue;
        if (sx < -20 || sx > LW + 20) continue;

        uint8_t fill = (r->hit_t > 0.0f) ? P_WHITE : (r->rich ? P_BROWN : P_DGREY);
        uint8_t edge = r->rich ? P_GOLD : P_ROCK_LT;

        /* 6-sided irregular jagged polygon */
        static const float RAD[6] = { 1.00f, 0.80f, 1.05f, 0.78f, 0.96f, 0.86f };
        int vx[6], vy[6];
        for (int k = 0; k < 6; k++) {
            float a = r->ang + (float)k * (2.0f * M_PI / 6.0f);
            float rr = r->r * RAD[k];
            vx[k] = sx + (int)(cosf(a) * rr);
            vy[k] = sy + (int)(sinf(a) * rr);
        }
        for (int k = 0; k < 6; k++) {
            int nxt = (k + 1) % 6;
            draw_tri(B, sx, sy, vx[k], vy[k], vx[nxt], vy[nxt], fill);
        }
        for (int k = 0; k < 6; k++) {
            int nxt = (k + 1) % 6;
            draw_line(B, vx[k], vy[k], vx[nxt], vy[nxt], edge);
        }
        if (r->rich) {
            put_px(B, sx - 1, sy, P_GOLD);
            put_px(B, sx + 2, sy - 1, P_GOLD);
        }
    }
}

static void draw_enemies(const band_t *B)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_ship_t *e = &W.enemies[i];
        if (!e->active) continue;
        int sx, sy;
        world_to_screen(e->x, e->y, &sx, &sy);
        int rad = e->is_boss ? 18 : 11;
        if (sy + rad < B->y0 || sy - rad >= B->y1) continue;
        if (sx < -24 || sx > LW + 24) continue;

        uint8_t hull_c = (e->hit_t > 0.0f) ? P_WHITE : (e->is_boss ? P_RED_DK : (e->kind == 2 ? P_RED : P_ORANGE));
        uint8_t trim_c = e->is_boss ? (e->phase == 3 ? P_PINK : P_GOLD) : P_RED;

        if (e->is_boss) {
            /* Imposing multi-wing Void Flagship Boss */
            int x0, y0, x1, y1, x2, y2, x3, y3;
            rot_pt((float)sx, (float)sy, e->ang,  14.0f,  0.0f,  &x0, &y0);
            rot_pt((float)sx, (float)sy, e->ang,  -8.0f, -13.0f, &x1, &y1);
            rot_pt((float)sx, (float)sy, e->ang,  -8.0f,  13.0f, &x2, &y2);
            draw_tri(B, x0, y0, x1, y1, x2, y2, hull_c);
            rot_pt((float)sx, (float)sy, e->ang,   5.0f, -10.0f, &x3, &y3);
            draw_tri(B, x0, y0, x1, y1, x3, y3, trim_c);
            rot_pt((float)sx, (float)sy, e->ang,   5.0f,  10.0f, &x3, &y3);
            draw_tri(B, x0, y0, x2, y2, x3, y3, trim_c);
            draw_circle(B, sx, sy, 4, e->phase == 3 ? P_PINK : P_GOLD);
            if (e->shields > 0) draw_ring(B, sx, sy, 16, P_CYAN);
        } else {
            int x0, y0, x1, y1, x2, y2;
            float sc = (e->kind == 2) ? 1.25f : 0.95f;
            rot_pt((float)sx, (float)sy, e->ang,  7.0f * sc,  0.0f,      &x0, &y0);
            rot_pt((float)sx, (float)sy, e->ang, -5.0f * sc, -5.0f * sc, &x1, &y1);
            rot_pt((float)sx, (float)sy, e->ang, -5.0f * sc,  5.0f * sc, &x2, &y2);
            draw_tri(B, x0, y0, x1, y1, x2, y2, hull_c);
            draw_line(B, x0, y0, x1, y1, trim_c);
            draw_line(B, x0, y0, x2, y2, trim_c);
            if (e->shields > 0) draw_ring(B, sx, sy, (int)(8.5f * sc), P_CYAN_DK);
        }
    }
}

static void draw_play_world(const band_t *B)
{
    draw_starfield(B, W.cam_x, W.cam_y, W.in_nebula);
    draw_planet(B);
    draw_roids(B);

    /* Pickups */
    for (int i = 0; i < MAX_PICKUPS; i++) {
        const pickup_t *pk = &W.pickups[i];
        if (!pk->active) continue;
        int sx, sy;
        world_to_screen(pk->x, pk->y, &sx, &sy);
        if (sy + 4 < B->y0 || sy - 4 >= B->y1) continue;
        uint8_t c = (pk->kind == 0) ? P_GOLD : (pk->kind == 1 ? P_CYAN : P_GREEN);
        draw_circle(B, sx, sy, 2, c);
        put_px(B, sx, sy - 1, P_WHITE);
    }

    /* Drones & Gravity Mines */
    for (int i = 0; i < MAX_DRONES; i++) {
        const drone_t *d = &W.drones[i];
        if (!d->active) continue;
        int sx, sy;
        world_to_screen(d->x, d->y, &sx, &sy);
        if (sy + 6 < B->y0 || sy - 6 >= B->y1) continue;
        if (d->kind == 0) {
            draw_circle(B, sx, sy, 2, P_GREEN);
            put_px(B, sx, sy, P_WHITE);
        } else {
            draw_circle(B, sx, sy, 3, P_PURPLE);
            draw_ring(B, sx, sy, 5 + (((int)(W.t * 8.0f)) & 1), P_PINK);
        }
    }

    draw_enemies(B);

    /* Players */
    for (int p = 1; p >= 0; p--) {
        const craft_t *c = &W.p[p];
        if (!c->active || !c->alive) continue;
        int sx, sy;
        world_to_screen(c->x, c->y, &sx, &sy);
        if (sy + 14 < B->y0 || sy - 14 >= B->y1) continue;
        draw_ship_sprite(B, (float)sx, (float)sy, c->ang, c->ship, 1.0f,
                         c->thrusting, c->shields, c->hit_t, c->cloak_t > 0.0f,
                         c->whip_t > 0.0f, p == 1);
    }

    /* Projectiles */
    for (int i = 0; i < MAX_PROJS; i++) {
        const proj_t *pr = &W.projs[i];
        if (!pr->active) continue;
        int sx, sy;
        world_to_screen(pr->x, pr->y, &sx, &sy);
        if (sy + 4 < B->y0 || sy - 4 >= B->y1) continue;
        uint8_t c = P_CYAN;
        int r = 1;
        switch (pr->kind) {
        case PROJ_LASER:   c = P_CYAN;   break;
        case PROJ_PLASMA:  c = P_ORANGE; r = 2; break;
        case PROJ_SEEKER:  c = P_PINK;   break;
        case PROJ_ION:     c = P_GREEN;  r = 2; break;
        case PROJ_MISSILE: c = P_GOLD;   r = 2; break;
        case PROJ_ENEMY:   c = P_RED;    break;
        default: break;
        }
        draw_circle(B, sx, sy, r, c);
        put_px(B, sx, sy, P_WHITE);
    }

    /* VFX (Sparks, Rings, Floating Combat Text) */
    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &W.fx[i];
        if (!f->active) continue;
        int sx, sy;
        world_to_screen(f->x, f->y, &sx, &sy);
        if (f->kind == 0) {
            put_px(B, sx, sy, f->col);
            put_px(B, sx + 1, sy, f->col);
        } else if (f->kind == 1) {
            draw_ring(B, sx, sy, (int)f->r, f->col);
        } else if (f->kind == 2) {
            int tw = text_width(f->text, 1);
            draw_text(B, f->text, sx - tw / 2, sy, f->col, 1);
        }
    }

    /* Circular edge radar pips for off-screen enemies / duel rival */
    if (W.duel_mode && W.p[1].active && W.p[1].alive && W.p[1].cloak_t <= 0.0f) {
        float dx = wrap_delta(W.p[1].x - W.cam_x, ARENA_W);
        float dy = wrap_delta(W.p[1].y - W.cam_y, ARENA_H);
        if (dx * dx + dy * dy > 66.0f * 66.0f) {
            float a = atan2f(dy, dx);
            draw_circle(B, LC + (int)(cosf(a) * 68.0f), LC + (int)(sinf(a) * 68.0f), 2, P_RED);
        }
    } else {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!W.enemies[i].active) continue;
            float dx = wrap_delta(W.enemies[i].x - W.cam_x, ARENA_W);
            float dy = wrap_delta(W.enemies[i].y - W.cam_y, ARENA_H);
            if (dx * dx + dy * dy > 66.0f * 66.0f) {
                float a = atan2f(dy, dx);
                draw_circle(B, LC + (int)(cosf(a) * 68.0f), LC + (int)(sinf(a) * 68.0f),
                            W.enemies[i].is_boss ? 3 : 2, W.enemies[i].is_boss ? P_PINK : P_RED);
            }
        }
    }

    /* --- Clean Circular Top HUD (inside safe chord y=12..26) --- */
    const craft_t *p0 = &W.p[0];
    fill_rect(B, 34, 11, 87, 15, P_PANEL);
    /* Hull bar */
    int hw = (p0->max_hull > 0) ? (p0->hull * 46) / p0->max_hull : 0;
    fill_rect(B, 37, 13, 46, 4, P_RED_DK);
    fill_rect(B, 37, 13, hw, 4, (p0->hull * 3 < p0->max_hull) ? P_RED : P_GREEN);
    /* Energy bar */
    int ew = (p0->max_energy > 0.0f) ? (int)((p0->energy / p0->max_energy) * 46.0f) : 0;
    fill_rect(B, 37, 19, 46, 3, P_BLUE_DK);
    fill_rect(B, 37, 19, ew, 3, P_GOLD);

    /* FTL Shield Bubble Pips (top-right of pill) */
    for (int s = 0; s < p0->max_shields; s++) {
        int bx = 89 + s * 8;
        draw_circle(B, bx, 15, 2, (s < p0->shields) ? P_CYAN : P_DGREY);
    }
    /* Scrap or Duel Score */
    char top_r[32];
    if (W.duel_mode) {
        snprintf(top_r, sizeof(top_r), "%d-%d", W.duel_score[0], W.duel_score[1]);
        draw_text(B, top_r, 87, 19, P_GOLD, 1);
    } else {
        snprintf(top_r, sizeof(top_r), "S:%d", W.scrap);
        draw_text(B, top_r, 87, 19, P_GOLD, 1);
    }

    /* Boss HP Bar if a Boss is active */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (W.enemies[i].active && W.enemies[i].is_boss) {
            int bw = (W.enemies[i].hull * 70) / (W.enemies[i].max_hull > 0 ? W.enemies[i].max_hull : 1);
            draw_box(B, 42, 28, 71, 6, P_PANEL, P_PINK);
            fill_rect(B, 43, 29, bw, 4, P_RED);
            break;
        }
    }

    /* --- Lower-Left 1-Tap Reactor Shift & Lower-Right SPEC Button (NO ship name text at bottom!) --- */
    static const char *PWR_LBL[PWR_COUNT] = { "WEP", "SHD", "ENG" };
    static const uint8_t PWR_COL[PWR_COUNT] = { P_ORANGE, P_CYAN, P_GREEN };
    draw_btn(B, 32, 116, 40, 15, P_PANEL, PWR_COL[p0->pwr], PWR_LBL[p0->pwr], PWR_COL[p0->pwr]);

    const ship_spec_t *sp = ship_spec(p0->ship);
    bool spec_ready = (p0->spec_cd <= 0.0f && p0->energy >= sp->spec_cost);
    draw_btn(B, 83, 116, 40, 15, spec_ready ? P_BLUE_DK : P_PANEL,
             spec_ready ? P_GOLD : P_DGREY, "SPEC", spec_ready ? P_GOLD : P_GREY);
}

static void draw_title(const band_t *B)
{
    draw_starfield(B, W.t * 14.0f, W.t * 5.0f, true);
    /* Decorative ringed planet & orbiting starships */
    draw_circle(B, 110, 62, 12, P_BLUE_DK);
    draw_circle(B, 106, 58, 5, P_CYAN_DK);
    draw_line(B, 93, 67, 127, 57, P_GOLD);

    float bob = sinf(W.t * 3.0f) * 2.5f;
    draw_ship_sprite(B, 41.0f, 68.0f + bob, -0.18f, SHIP_VANGUARD, 1.25f, true, 1, 0, false, false, false);
    draw_ship_sprite(B, 79.0f, 73.0f - bob * 0.6f, 0.14f, SHIP_PYROCLAST, 0.96f, true, 0, 0, false, false, false);

    draw_label(B, "WARP DRIFT", 31, P_CYAN, 2);
    draw_label(B, "GRAVITY + SECTOR OPS", 48, P_GOLD, 1);

    draw_btn(B, 28, 88, 99, 19, P_BLUE_DK, P_CYAN, "PLAY CAMPAIGN", P_WHITE);
    draw_btn(B, 29, 111, 47, 17, P_PURPLE_DK, P_PURPLE, "2P BLE", P_WHITE);
    draw_btn(B, 79, 111, 47, 17, P_PANEL, P_GOLD_DK, "GUIDE", P_GOLD);
}

static void draw_ship_select(const band_t *B)
{
    draw_starfield(B, W.t * 8.0f, 0.0f, false);
    const ship_spec_t *sp = ship_spec((uint8_t)W.ui_ship);

    draw_label(B, W.mp_want_duel ? "DUEL SHIP" : "PICK SHIP", 14, P_GOLD, 1);
    draw_label(B, sp->name, 26, sp->col_main, 2);

    /* Large classic pixel-art starship showcase in center */
    draw_circle(B, LC, 63, 22, P_PANEL);
    draw_ring(B, LC, 63, 22, sp->col_main);
    draw_ship_sprite(B, (float)LC + 4.0f, 63.0f, -0.10f + sinf(W.t * 1.4f) * 0.16f,
                     (uint8_t)W.ui_ship, 1.62f, true, 0, 0, false, false, false);

    /* Left / Right selector arrows */
    draw_btn(B, 14, 52, 22, 22, P_PANEL, P_PANEL_EDGE, "<", P_WHITE);
    draw_btn(B, 119, 52, 22, 22, P_PANEL, P_PANEL_EDGE, ">", P_WHITE);

    char stat1[32], stat2[32];
    snprintf(stat1, sizeof(stat1), "%s - SHD:%d", sp->role, sp->base_shields);
    snprintf(stat2, sizeof(stat2), "SP: %s", sp->spec_name);
    draw_label(B, stat1, 88, P_SILVER, 1);
    draw_label(B, stat2, 98, P_CYAN, 1);

    draw_btn(B, 30, 112, 95, 19, P_GREEN_DK, P_GREEN, W.mp_want_duel ? "LAUNCH DUEL" : "LAUNCH WARP", P_WHITE);
}

static void draw_sector_map(const band_t *B)
{
    draw_starfield(B, 0.0f, 0.0f, false);

    /* Advancing Red Armada Wave on left side of Star Map! */
    int ax = (int)W.armada_x;
    if (ax > 6) {
        int x1 = ax > LW ? LW : ax;
        fill_rect(B, 0, 26, x1, 94, P_RED_DK);
        fill_rect(B, x1 - 1, 26, 2, 94, P_RED);
    }

    draw_label(B, sector_name(W.sector), 13, P_CYAN, 1);
    char hdr[40];
    snprintf(hdr, sizeof(hdr), "HULL:%d  SCRAP:%d", W.p[0].hull, W.scrap);
    draw_label(B, hdr, 23, P_GOLD, 1);

    /* Warp lane links */
    for (int i = 0; i < MAX_BEACONS; i++) {
        const beacon_t *a = &W.beacons[i];
        for (int k = 0; k < 3; k++) {
            uint8_t j = a->links[k];
            if (j >= MAX_BEACONS) continue;
            bool active_link = (i == W.cur_bcn || j == W.cur_bcn);
            draw_line(B, a->x, a->y, W.beacons[j].x, W.beacons[j].y,
                      active_link ? P_CYAN_DK : P_DGREY);
        }
    }

    /* Beacon nodes */
    for (int i = 0; i < MAX_BEACONS; i++) {
        const beacon_t *b = &W.beacons[i];
        uint8_t col = P_SILVER;
        switch (b->kind) {
        case BCN_START:     col = P_CYAN;   break;
        case BCN_COMBAT:    col = P_RED;    break;
        case BCN_ASTEROIDS: col = P_GOLD;   break;
        case BCN_NEBULA:    col = P_PURPLE; break;
        case BCN_SHOP:      col = P_GREEN;  break;
        case BCN_BOSS:      col = P_PINK;   break;
        default: break;
        }
        if (b->cleared && i != W.cur_bcn) col = P_GREY;
        draw_circle(B, b->x, b->y, (b->kind == BCN_BOSS) ? 6 : 5, col);
        if (i == W.cur_bcn) {
            draw_ring(B, b->x, b->y, 8, P_WHITE);
        } else if (i == W.sel_bcn && sector_can_jump(W.cur_bcn, i)) {
            draw_ring(B, b->x, b->y, 7 + (((int)(W.t * 6.0f)) & 1), P_GOLD);
        }
    }

    /* Selected beacon info */
    if (W.sel_bcn >= 0 && W.sel_bcn < MAX_BEACONS) {
        char info[32];
        snprintf(info, sizeof(info), "NEXT: %s", beacon_label(W.beacons[W.sel_bcn].kind));
        draw_label(B, info, 108, P_WHITE, 1);
    }

    draw_btn(B, 32, 118, 43, 15, P_PANEL, P_GOLD, "SHOP", P_GOLD);
    draw_btn(B, 80, 118, 43, 15, P_BLUE_DK, P_CYAN, "WARP!", P_WHITE);
}

static void draw_shop(const band_t *B)
{
    draw_starfield(B, 0.0f, 0.0f, false);
    draw_label(B, "UPGRADES", 14, P_GOLD, 1);
    char sc[40];
    snprintf(sc, sizeof(sc), "S:%d  HP:%d/%d", W.scrap, W.p[0].hull, W.p[0].max_hull);
    draw_label(B, sc, 25, P_CYAN, 1);

    const craft_t *c = &W.p[0];
    char b0[32], b1[32], b2[32], b3[32];
    int c0 = ship_upgrade_cost(c->lv_wep), c1 = ship_upgrade_cost(c->lv_shd);
    int c2 = ship_upgrade_cost(c->lv_eng), c3 = ship_upgrade_cost(c->lv_rct);
    if (c0) snprintf(b0, sizeof(b0), "WEP%d %dS", c->lv_wep, c0); else snprintf(b0, sizeof(b0), "WEP MAX");
    if (c1) snprintf(b1, sizeof(b1), "SHD%d %dS", c->lv_shd, c1); else snprintf(b1, sizeof(b1), "SHD MAX");
    if (c2) snprintf(b2, sizeof(b2), "ENG%d %dS", c->lv_eng, c2); else snprintf(b2, sizeof(b2), "ENG MAX");
    if (c3) snprintf(b3, sizeof(b3), "RCT%d %dS", c->lv_rct, c3); else snprintf(b3, sizeof(b3), "RCT MAX");

    draw_btn(B, 17, 40, 58, 22, P_PANEL, (c0 && W.scrap >= c0) ? P_ORANGE : P_DGREY, b0, P_WHITE);
    draw_btn(B, 80, 40, 58, 22, P_PANEL, (c1 && W.scrap >= c1) ? P_CYAN : P_DGREY,   b1, P_WHITE);
    draw_btn(B, 17, 66, 58, 22, P_PANEL, (c2 && W.scrap >= c2) ? P_GREEN : P_DGREY,  b2, P_WHITE);
    draw_btn(B, 80, 66, 58, 22, P_PANEL, (c3 && W.scrap >= c3) ? P_GOLD : P_DGREY,   b3, P_WHITE);

    draw_btn(B, 22, 92, 111, 18, P_GREEN_DK, P_GREEN, "REPAIR +35 (10S)", P_WHITE);
    draw_btn(B, 36, 115, 83, 17, P_BLUE_DK, P_CYAN, "BACK TO MAP", P_WHITE);
}

static void draw_menu(const band_t *B)
{
    draw_starfield(B, 0.0f, 0.0f, false);
    draw_label(B, "WARP DRIFT MENU", 16, P_CYAN, 1);

    draw_btn(B, 18, 32, 58, 20, P_GREEN_DK, P_GREEN, "RESUME", P_WHITE);
    draw_btn(B, 79, 32, 58, 20, P_PANEL, P_GOLD, "UPGRADE", P_GOLD);
    draw_btn(B, 18, 56, 58, 20, P_PANEL, P_CYAN, W.gyro_ctrl ? "GYRO:ON" : "DRAG:ON", P_CYAN);
    draw_btn(B, 79, 56, 58, 20, P_PANEL, P_GREEN, "ZERO TILT", P_WHITE);
    draw_btn(B, 18, 80, 58, 20, P_PURPLE_DK, P_PURPLE, "2P BLE", P_WHITE);
    const char *snd = (W.sound_mode == 2) ? "SFX:ALL" : (W.sound_mode == 1 ? "SFX:LOW" : "SFX:OFF");
    draw_btn(B, 79, 80, 58, 20, P_PANEL, P_SILVER, snd, P_WHITE);
    draw_btn(B, 18, 104, 58, 18, P_PANEL, P_GOLD_DK, "GUIDE", P_GOLD);
    draw_btn(B, 79, 104, 58, 18, P_RED_DK, P_RED, "LIBRARY", P_WHITE);
}

static void draw_mp(const band_t *B)
{
    draw_starfield(B, 0.0f, 0.0f, true);
    draw_label(B, "2P BLE LINK", 15, P_PURPLE, 1);
    const char *st = "READY";
    uint8_t sc = P_SILVER;
    switch (plat_mp_state()) {
    case PLAT_MP_ADVERTISING: st = "HOSTING BLE..."; sc = P_CYAN; break;
    case PLAT_MP_SCANNING:    st = "PAIRING BLE..."; sc = P_GOLD; break;
    case PLAT_MP_CONNECTING:  st = "LINKING...";     sc = P_ORANGE; break;
    case PLAT_MP_CONNECTED:   st = W.mp_is_host ? "LINKED (HOST)" : "LINKED (P2)"; sc = P_GREEN; break;
    default: break;
    }
    draw_label(B, st, 27, sc, 1);

    draw_btn(B, 18, 42, 58, 22, !W.mp_want_duel ? P_BLUE_DK : P_PANEL, P_CYAN, "CO-OP", P_WHITE);
    draw_btn(B, 79, 42, 58, 22,  W.mp_want_duel ? P_RED_DK  : P_PANEL, P_GOLD, "1V1 DUEL", P_GOLD);
    draw_btn(B, 18, 68, 58, 20, P_PANEL, P_GREEN, "HOST", P_WHITE);
    draw_btn(B, 79, 68, 58, 20, P_PANEL, P_PURPLE, "JOIN", P_WHITE);
    draw_btn(B, 20, 92, 115, 20, P_GREEN_DK, P_GREEN, W.mp_want_duel ? "START 1V1 DUEL" : "PICK CO-OP SHIP", P_WHITE);
    draw_btn(B, 42, 116, 71, 18, P_PANEL, P_DGREY, "BACK", P_SILVER);
}

static void draw_help(const band_t *B)
{
    draw_starfield(B, 0.0f, 0.0f, false);
    char ttl[32];
    snprintf(ttl, sizeof(ttl), "FLIGHT GUIDE %d/3", W.help_page + 1);
    draw_label(B, ttl, 15, P_GOLD, 1);

    if (W.help_page == 0) {
        draw_label(B, "TILT WATCH TO FLY", 34, P_CYAN, 1);
        draw_label(B, "TAP SPACE TO FIRE", 47, P_WHITE, 1);
        draw_label(B, "LEFT BTN: WEP/SHD/ENG", 60, P_ORANGE, 1);
        draw_label(B, "RIGHT/BOOT: SPECIAL", 73, P_GOLD, 1);
        draw_label(B, "SKIM PLANET: GRAV WHIP", 86, P_CYAN, 1);
        draw_label(B, "PWR TAP: MENU / ZERO", 99, P_SILVER, 1);
    } else if (W.help_page == 1) {
        draw_label(B, "FTL REACTOR SHIFT", 34, P_ORANGE, 1);
        draw_label(B, "WEP: FAST FIRE+ENERGY", 48, P_ORANGE, 1);
        draw_label(B, "SHD: RECHARGE BUBBLES", 62, P_CYAN, 1);
        draw_label(B, "ENG: SPEED + DODGE!", 76, P_GREEN, 1);
        draw_label(B, "MISSILES PIERCE SHD!", 92, P_RED, 1);
    } else {
        draw_label(B, "SECTORS & 2P BLE", 34, P_PURPLE, 1);
        draw_label(B, "OUTRUN RED ARMADA!", 48, P_RED, 1);
        draw_label(B, "CRUSH ROCKS FOR SCRAP", 62, P_GOLD, 1);
        draw_label(B, "2P CO-OP OR 1V1 DUEL", 76, P_CYAN, 1);
        draw_label(B, "BEAT SECTOR 5 BOSS!", 92, P_PINK, 1);
    }

    draw_btn(B, 22, 118, 52, 18, P_BLUE_DK, P_CYAN, "NEXT", P_WHITE);
    draw_btn(B, 81, 118, 52, 18, P_PANEL, P_GOLD, "DONE", P_GOLD);
}

static void draw_clear_end(const band_t *B)
{
    draw_starfield(B, W.t * 6.0f, 0.0f, true);
    if (W.mode == MODE_CLEAR) {
        draw_label(B, "BEACON CLEAR!", 28, P_GREEN, 1);
        char s1[40], s2[40];
        snprintf(s1, sizeof(s1), "SCRAP HAUL: +%d", W.beacon_scrap);
        snprintf(s2, sizeof(s2), "TOTAL SCRAP: %d", W.scrap);
        draw_label(B, s1, 52, P_GOLD, 1);
        draw_label(B, s2, 66, P_CYAN, 1);
        draw_label(B, "TAP TO CHART WARP", 94, P_WHITE, 1);
    } else if (W.mode == MODE_VICTORY) {
        draw_label(B, W.duel_mode ? "DUEL CHAMPION!" : "GALAXY SAVED!", 26, P_GOLD, 1);
        draw_ship_sprite(B, (float)LC, 64.0f, -0.5f, W.p[0].ship, 1.8f, true, 2, 0, false, false, false);
        char s1[40];
        snprintf(s1, sizeof(s1), "KILLS:%d ROCKS:%d", W.run_kills, W.run_rocks);
        draw_label(B, s1, 94, P_CYAN, 1);
        draw_label(B, "TAP FOR TITLE", 112, P_SILVER, 1);
    } else {
        draw_label(B, "HULL BREACHED", 34, P_RED, 1);
        char s1[40];
        snprintf(s1, sizeof(s1), "SEC %d - SCRAP %d", W.sector + 1, W.scrap);
        draw_label(B, s1, 62, P_GOLD, 1);
        draw_label(B, "TAP TO RELAUNCH", 98, P_WHITE, 1);
    }
}

void draw_band(const band_t *B)
{
    switch (W.mode) {
    case MODE_TITLE:    draw_title(B); break;
    case MODE_SHIP:     draw_ship_select(B); break;
    case MODE_SECTOR:   draw_sector_map(B); break;
    case MODE_SHOP:     draw_shop(B); break;
    case MODE_PLAY:     draw_play_world(B); break;
    case MODE_MENU:     draw_menu(B); break;
    case MODE_MP:       draw_mp(B); break;
    case MODE_HELP:     draw_help(B); break;
    case MODE_CLEAR:
    case MODE_GAMEOVER:
    case MODE_VICTORY:  draw_clear_end(B); break;
    default: break;
    }

    /* Compact Overlay Toast Banner (sits cleanly near top, never covers ship/menus) */
    if (W.banner_t > 0.0f && (W.mode == MODE_PLAY || W.mode == MODE_SECTOR)) {
        draw_box(B, 22, 30, 111, 20, P_PANEL, W.banner_col);
        draw_label(B, W.banner_a, 33, W.banner_col, 1);
        draw_label(B, W.banner_b, 42, P_WHITE, 1);
    }
}
