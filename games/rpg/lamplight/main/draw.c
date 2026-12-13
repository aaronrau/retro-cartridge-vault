// Lamplight's HD-2D / 2.5D Final Fantasy-inspired screens: tilted perspective overworld & extruded
// 3D dungeons with real-time 3-bank lighting, 3-hero party train, royal-blue beveled FF windows,
// 2.5D towns, battles (battle.c), menus, title diorama, dawn ending, rim marker, and iris wipe.
#include <stdio.h>
#include <stdlib.h>
#include "game_int.h"
#include "help.h"

bool game_goal(int *gx, int *gy);
int game_field_spells(uint8_t *out);
bool game_has_save(void);

#define PERSP_P 240.0f

typedef struct {
    int16_t x, y;
    uint8_t dir;
} trail_pt_t;

static struct {
    int cam_x, cam_y;          /* world pixel at the screen's centre */
    uint8_t ring[NSEG];
    bool blink;
    int frame;                 /* tile animation frame */
    int my;                    /* the menu's slide: negative while it comes down */
    /* 2.5D perspective scanline tables (precomputed once) */
    bool persp_ready;
    int16_t wy_off[LH];        /* world Y offset from cam_y at screen row y */
    int32_t dx_fp[LH];         /* 16.16 fixed-point world X step per screen pixel at row y */
    /* 3-hero Final Fantasy party trail behind Bram */
    bool trail_init;
    uint8_t trail_map, trail_floor;
    int16_t last_px, last_py;
    trail_pt_t trail[2];       /* [0]=Sable target tile, [1]=Wren target tile */
    trail_pt_t trail_from[2];  /* [0]=Sable prev tile,   [1]=Wren prev tile */
} D;

static void persp_init(void)
{
    if (D.persp_ready) return;
    for (int y = 0; y < LH; y++) {
        float dy = (float)(y - LC);
        float denom = PERSP_P + dy;
        D.wy_off[y] = (int16_t)lroundf((dy * PERSP_P) / denom);
        D.dx_fp[y] = (int32_t)lroundf((PERSP_P / denom) * 65536.0f);
    }
    D.persp_ready = true;
}

static bool world_to_screen(float wx, float wy, int *sx, int *sy, float *sc)
{
    float dwy = wy - (float)D.cam_y;
    if (dwy >= PERSP_P - 30.0f || dwy <= -PERSP_P * 0.80f) return false;
    float scale = PERSP_P / (PERSP_P - dwy);
    *sy = LC + (int)lroundf(dwy * scale);
    *sx = LC + (int)lroundf((wx - (float)D.cam_x) * scale);
    *sc = scale;
    return true;
}

/* ------------------------------------------------------------------ FF widgets */

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    if (fill == P_PANEL || fill == P_PANEL_HI) {
        uint8_t accent = (edge == P_PANEL_EDGE || edge == P_PANEL_HI) ? 0 : edge;
        draw_ff_window(B, x, y, w, h, accent);
        return;
    }
    for (int r = gfx_maxi(0, B->y0 - y); r < h && y + r < B->y1; r++) {
        bool e = r == 0 || r == h - 1;
        int in = e ? 1 : 0;
        hspan(B, y + r, x + in, x + w - in, e ? edge : fill);
        if (!e) {
            pset(B, x, y + r, edge);
            pset(B, x + w - 1, y + r, edge);
        }
    }
}

void draw_panel(const band_t *B, int x, int y, int w, int h) { draw_ff_window(B, x, y, w, h, 0); }

void draw_bar(const band_t *B, int x, int y, int w, int h, float f, uint8_t c, uint8_t bg)
{
    int n = (int)(clampf(f, 0, 1) * w + 0.5f);
    fill_rect(B, x, y, w, h, bg);
    if (n > 0) {
        fill_rect(B, x, y, n, h, c);
        if (h >= 2) fill_rect(B, x, y, n, 1, px_warm(c));
    }
}

void draw_big(const band_t *B, int row, const char *t, uint8_t tc, const char *v, uint8_t vc)
{
    int y = BIG_Y0 + row * BIG_DY + D.my, x = LC - BIG_BW / 2;
    if (y + BIG_BH <= B->y0 || y >= B->y1) return;
    uint8_t accent = (tc == P_SEL) ? P_GOLD : 0;
    draw_ff_window(B, x, y, BIG_BW, BIG_BH, accent);
    if (v) {
        draw_text(B, t, x + 6, y + 4, tc, 1);
        draw_text(B, v, x + BIG_BW - 6 - text_width(v, 1), y + 4, vc, 1);
    } else {
        int tx = LC - text_width(t, 1) / 2;
        if (tc == P_SEL) draw_ff_cursor(B, tx - 9, y + 4);
        draw_text(B, t, tx, y + 4, tc, 1);
    }
}

/* a grid cell; the label sits at the top (a second line may go under it) or, with on, in the middle */
void draw_grid(const band_t *B, int i, const char *t, uint8_t tc, bool mid)
{
    int x = GRID_X0 + (i & 1) * (GRID_BW + 2), y = GRID_Y0 + (i / 2) * GRID_DY + D.my;
    if (y + GRID_BH <= B->y0 || y >= B->y1) return;
    draw_ff_window(B, x, y, GRID_BW, GRID_BH, tc == P_SEL ? P_GOLD : 0);
    int tx = x + GRID_BW / 2 - text_width(t, 1) / 2;
    int ty = y + (mid ? 7 : 3);
    draw_text(B, t, tx + 1, ty + 1, P_INK, 1);
    draw_text(B, t, tx, ty, tc, 1);
}

static void label(const band_t *B, const char *t, int y, uint8_t c) { draw_label(B, t, y + D.my, c, 1); }

/* ------------------------------------------------------------------ 2.5D HD-2D field */

static int walk_frame(void)
{
    if (W.mv >= 1) return 0;
    return W.mv < 0.5f ? 1 + (W.step_frame & 1) : 0;
}

static bool is_billboard_tile(int t)
{
    switch (t) {
    case T_FOREST: case T_HILLS: case T_MOUNT: case T_TOWN:
    case T_CAVE: case T_PEAK: case T_SPIRE:
    case T_CHEST: case T_CHEST_OPEN: case T_ALTAR: case T_ALTAR_LIT: case T_SPRING:
        return true;
    default:
        return false;
    }
}

static int ground_base_tile(int t)
{
    if (W.map > 0) return (t == T_DOWN || t == T_UP || t == T_WALL) ? t : T_FLOOR;
    switch (t) {
    case T_FOREST: case T_HILLS: case T_MOUNT: case T_TOWN: case T_CAVE: case T_SPIRE:
        return T_GRASS;
    case T_PEAK:
        return T_ASH;
    default:
        return t;
    }
}

/* Blit an upright 16x16 pixel-art sprite anchored at bottom-center (sx, sy_foot) with 2.5D scale */
static void blit_billboard(const band_t *B, const uint8_t *img, int sx, int sy_foot, float scale,
                           float vstretch, bool flip, int light_bank)
{
    int dw = (int)lroundf(16.0f * scale);
    int dh = (int)lroundf(16.0f * scale * vstretch);
    if (dw < 6) dw = 6;
    if (dh < 6) dh = 6;
    int x0 = sx - dw / 2;
    int y0 = sy_foot - dh;
    if (y0 >= B->y1 || y0 + dh <= B->y0) return;
    int ya = gfx_maxi(B->y0, y0), yb = gfx_mini(B->y1, y0 + dh);
    for (int py = ya; py < yb; py++) {
        int sy_src = ((py - y0) * 16) / dh;
        if (sy_src > 15) sy_src = 15;
        const uint8_t *src = img + sy_src * 16;
        uint8_t *row = gfx_row(B, py);
        int xa = gfx_xa[py], xb = gfx_xb[py];
        int px0 = gfx_maxi(xa, x0), px1 = gfx_mini(xb, x0 + dw);
        for (int px = px0; px < px1; px++) {
            int sx_src = ((px - x0) * 16) / dw;
            if (sx_src > 15) sx_src = 15;
            uint8_t c = src[flip ? 15 - sx_src : sx_src];
            if (!c) continue;
            if (light_bank < 0) c = px_shade(c);
            else if (light_bank > 0) c = px_warm(c);
            row[px] = c;
        }
    }
}

/* Extruded 3D dungeon wall facade rising straight up from its perspective floor edge */
static void draw_wall_facade(const band_t *B, int tx, int ty)
{
    float wy_bot = (float)((ty + 1) * TS);
    float dwy = wy_bot - (float)D.cam_y;
    if (dwy >= PERSP_P - 30.0f || dwy <= -PERSP_P * 0.80f) return;
    float scale = PERSP_P / (PERSP_P - dwy);
    int sy_bot = LC + (int)lroundf(dwy * scale);
    int wall_h = (int)lroundf(15.0f * scale);
    if (wall_h < 6) wall_h = 6;
    int y_top = sy_bot - wall_h;
    if (y_top >= B->y1 || sy_bot <= B->y0) return;

    int x0 = LC + (int)floorf(((float)(tx * TS) - (float)D.cam_x) * scale);
    int x1 = LC + (int)ceilf(((float)((tx + 1) * TS) - (float)D.cam_x) * scale);
    int w = x1 - x0;
    if (w < 1) return;

    /* Distance from party for real-time dungeon Lamplight falloff */
    int cx_w = tx * TS + 8, cy_w = (ty + 1) * TS;
    int pdx = cx_w - D.cam_x, pdy = cy_w - D.cam_y;
    int pd2 = pdx * pdx + pdy * pdy;
    bool has_torch = (((tx * 5 + ty * 3) & 3) == 1);

    const uint8_t *face = art_tile[T_WALL][1];
    int ya = gfx_maxi(B->y0, y_top), yb = gfx_mini(B->y1, sy_bot);
    for (int py = ya; py < yb; py++) {
        int sy_src = ((py - y_top) * 16) / wall_h;
        if (sy_src > 15) sy_src = 15;
        const uint8_t *src = face + sy_src * 16;
        uint8_t *row = gfx_row(B, py);
        int xa = gfx_xa[py], xb = gfx_xb[py];
        int px0 = gfx_maxi(xa, x0), px1 = gfx_mini(xb, x1);
        for (int px = px0; px < px1; px++) {
            int sx_src = ((px - x0) * 16) / w;
            if (sx_src > 15) sx_src = 15;
            uint8_t c = src[sx_src];
            if (sy_src == 0) c = px_warm(c);               /* chiseled top cornice bevel highlight */
            else if (sy_src >= 14) c = px_shade(c);        /* bottom plinth ambient occlusion */
            if (has_torch) c = px_warm(c);
            else if (pd2 > 54 * 54) c = px_shade(c);
            else if (pd2 < 34 * 34) c = px_warm(c);
            row[px] = c;
        }
    }
    /* Flickering iron dungeon wall sconce casting real-time warm golden torchlight */
    if (has_torch) {
        int tx_s = (x0 + x1) / 2;
        int ty_s = y_top + wall_h / 2;
        int fl = ((int)(W.t * 9.0f) + tx + ty) & 1;
        warm_glow(B, tx_s, ty_s + 4, (int)(13 * scale) + fl, true);
        fill_rect(B, tx_s - 1, ty_s + 1, 2, 3, P_INK);
        fill_rect(B, tx_s - 1, ty_s - 2 - fl, 2, 3 + fl, P_FIRE);
        pset(B, tx_s, ty_s - 1 - fl, P_FIRE_HI);
        pset(B, tx_s, ty_s, P_WHITE);
    }
}

static void persp_ground_row(const band_t *B, int y)
{
    int wy = D.cam_y + D.wy_off[y];
    int ty = wy >> 4, ry = wy & 15;
    int32_t step = D.dx_fp[y];
    int xa = gfx_xa[y], xb = gfx_xb[y];
    int32_t wx_fp = ((int32_t)D.cam_x << 16) + (xa - LC) * step;
    uint8_t *row = gfx_row(B, y);
    bool dungeon = W.map > 0;
    /* Subtle animated diagonal HD-2D sunbeam phase on overworld */
    int sun_shift = (int)(W.t * 4.0f);

    for (int x = xa; x < xb; x++, wx_fp += step) {
        int wx = wx_fp >> 16;
        int tx = wx >> 4, rx = wx & 15;
        int raw_t = map_tile(W.map, tx, ty);
        int t = ground_base_tile(raw_t);
        int f = 0;
        if (t == T_SEA || t == T_DUSK1 || t == T_DUSK2 || t == T_DUSK3 || t == T_ASH) f = D.frame;
        uint8_t c = art_tile[t][f][ry * 16 + rx];

        if (!dungeon) {
            if (t == T_SEA) {
                bool up = ry < 2 && map_tile(0, tx, ty - 1) != T_SEA;
                bool dn = ry > 13 && map_tile(0, tx, ty + 1) != T_SEA;
                bool lf = rx < 2 && map_tile(0, tx - 1, ty) != T_SEA;
                bool rt = rx > 13 && map_tile(0, tx + 1, ty) != T_SEA;
                if (up || dn || lf || rt) c = ((rx + ry + D.frame) & 1) ? P_WATER_HI : P_ICE_HI;
                else if (((wx + wy + sun_shift) & 31) == 0 && (ry & 3) == 1) c = P_ICE_HI;
            }
            /* Diagonal volumetric golden sunbeams drifting softly across sunny Vale */
            if (t != T_DUSK1 && t != T_DUSK2 && t != T_DUSK3) {
                int beam = (x * 2 + y + sun_shift) & 63;
                if (beam < 10 && y < 118 && (((x ^ y) & 1) == 0 || beam < 5))
                    c = px_warm(c);
            }
            /* Tilt-shift depth-of-field atmospheric vignette at far horizon & bottom rim */
            if (y < 16 && (((x + y) & 1) == 0 || y < 10)) c = px_shade(c);
            else if (y > 142 && (((x + y) & 1) == 0 || y > 147)) c = px_shade(c);
        } else {
            if (raw_t == T_WALL) {
                /* Deep shadowed raised dungeon ceiling cap */
                c = px_shade(c);
            } else {
                /* 3D ambient occlusion shadow cast by north & west dungeon walls onto floor */
                if (ry < 5 && map_tile(W.map, tx, ty - 1) == T_WALL) {
                    if (ry < 3 || ((x + y) & 1)) c = px_shade(c);
                }
                if (rx < 3 && map_tile(W.map, tx - 1, ty) == T_WALL) {
                    if (rx < 2 || ((x + y) & 1)) c = px_shade(c);
                }
                /* Real-time party Lamplight dynamic falloff across dungeon flagstones */
                int dx_p = x - LC, dy_p = y - LC;
                int d2 = dx_p * dx_p + dy_p * dy_p;
                if (d2 < 30 * 30 && (d2 < 20 * 20 || ((x + y) & 1) == 0))
                    c = px_warm(c);
                else if (d2 > 50 * 50 && (d2 > 60 * 60 || ((x + y) & 1) == 0))
                    c = px_shade(c);
            }
        }
        row[x] = c;
    }
}

typedef struct {
    float wx, wy;
    const uint8_t *img;
    float vstretch;
    bool flip;
    int8_t light;
    uint8_t glow_kind;  /* 0=none, 1=town/altar warm, 2=spring cyan, 3=p2 halo */
    const char *tag;
    uint8_t tag_col;
    int wave_r;
} actor25_t;

static void draw_actor25(const band_t *B, const actor25_t *a)
{
    int sx, sy;
    float sc;
    if (!world_to_screen(a->wx, a->wy, &sx, &sy, &sc)) return;
    /* Band early-out */
    int h_est = (int)(20.0f * sc * a->vstretch) + 16;
    if (sy - h_est > B->y1 || sy + 14 < B->y0) return;

    /* Translucent Bank-1 2.5D ground shadow beneath feet */
    int srx = gfx_maxi(3, (int)(5.5f * sc));
    int sry = gfx_maxi(1, (int)(2.2f * sc));
    shade_ellipse(B, sx + 1, sy - 1, srx, sry);

    if (a->glow_kind == 1) {
        warm_glow(B, sx, sy - (int)(6 * sc), (int)(14 * sc) + (D.blink ? 2 : 0), true);
    } else if (a->glow_kind == 2) {
        if (D.blink) ring_circle(B, sx, sy - (int)(4 * sc), (int)(7 * sc), P_ICE_HI);
    } else if (a->glow_kind == 3) {
        ring_circle(B, sx, sy - (int)(5 * sc), (int)(8 * sc), a->tag_col);
    }

    blit_billboard(B, a->img, sx, sy, sc, a->vstretch, a->flip, a->light);

    if (a->wave_r > 0) ring_circle(B, sx, sy - (int)(7 * sc), a->wave_r, P_GOLD_HI);
    if (a->tag) {
        int tw = text_width(a->tag, 1);
        int ty = sy - (int)(17.0f * sc) - 8;
        draw_text(B, a->tag, sx - tw / 2 + 1, ty + 1, P_INK, 1);
        draw_text(B, a->tag, sx - tw / 2, ty, a->tag_col, 1);
    }
}

static void draw_field(const band_t *B)
{
    persp_init();
    for (int y = B->y0; y < B->y1; y++) persp_ground_row(B, y);

    /* Visible world tile bounds for back-to-front 2.5D rendering */
    int ty_min = ((D.cam_y + D.wy_off[0]) >> 4) - 1;
    int ty_max = ((D.cam_y + D.wy_off[LH - 1]) >> 4) + 2;
    int tx_min = (D.cam_x >> 4) - 8;
    int tx_max = (D.cam_x >> 4) + 8;

    /* Build character list (3-Hero FF Party Train + optional P2 Companion) */
    actor25_t chars[4];
    int nchar = 0;

    /* Leader: Bram (Knight) */
    float bwx = (W.fx + (W.px - W.fx) * W.mv) * TS + 8.0f;
    float bwy = (W.fy + (W.py - W.fy) * W.mv) * TS + 13.0f;
    int bd = W.dir == DIR_DOWN ? 0 : W.dir == DIR_UP ? 1 : 2;
    int wf = walk_frame();
    chars[nchar++] = (actor25_t){
        .wx = bwx, .wy = bwy,
        .img = art_party_walk[HERO_BRAM][bd][wf],
        .vstretch = 1.0f, .flip = (W.dir == DIR_LEFT),
        .light = W.map > 0 ? 1 : 0,
        .wave_r = W.mp.my_wave_t > 0 ? 10 + (int)((1.4f - W.mp.my_wave_t) * 14) : 0,
    };

    /* Trailing FF Party Members: Sable (Black Mage) & Wren (White Mage) */
    for (int m = 0; m < 2; m++) {
        int h = m == 0 ? HERO_SABLE : HERO_WREN;
        const trail_pt_t *from = &D.trail_from[m];
        const trail_pt_t *to   = &D.trail[m];
        float mx = (from->x + (to->x - from->x) * W.mv) * TS + 8.0f;
        float my = (from->y + (to->y - from->y) * W.mv) * TS + 13.0f;
        if (fabsf(mx - bwx) < 3.0f && fabsf(my - bwy) < 3.0f) continue;
        int dx = to->x - from->x, dy = to->y - from->y;
        uint8_t mdir = (dx < 0) ? DIR_LEFT : (dx > 0) ? DIR_RIGHT : (dy < 0) ? DIR_UP : (dy > 0) ? DIR_DOWN : to->dir;
        int md = mdir == DIR_DOWN ? 0 : mdir == DIR_UP ? 1 : 2;
        chars[nchar++] = (actor25_t){
            .wx = mx, .wy = my,
            .img = art_party_walk[h][md][wf],
            .vstretch = 1.0f, .flip = (mdir == DIR_LEFT),
            .light = (W.map > 0 && h == HERO_WREN) ? 1 : 0,
            .glow_kind = (W.map > 0 && h == HERO_WREN) ? 1 : 0,
        };
    }

    /* Remote Bluetooth Companion (P2) */
    if (mp_peer_same_map()) {
        int pwx, pwy;
        mp_peer_world_xy(&pwx, &pwy);
        int pd = W.mp.dir == DIR_DOWN ? 0 : W.mp.dir == DIR_UP ? 1 : 2;
        chars[nchar++] = (actor25_t){
            .wx = (float)pwx, .wy = (float)(pwy + 5),
            .img = art_walk[pd][mp_peer_walk_frame()],
            .vstretch = 1.0f, .flip = (W.mp.dir == DIR_LEFT),
            .glow_kind = 3,
            .tag = W.mp.in_battle ? (D.blink ? "P2!" : "P2") : "P2",
            .tag_col = W.mp.in_battle ? P_GOLD_HI : P_TEAL_HI,
            .wave_r = W.mp.wave_t > 0 ? 10 + (int)((1.6f - W.mp.wave_t) * 14) : 0,
        };
    }

    /* Simple insertion sort of up to 4 characters by world Y (back-to-front) */
    for (int i = 1; i < nchar; i++) {
        actor25_t tmp = chars[i];
        int j = i - 1;
        while (j >= 0 && chars[j].wy > tmp.wy) { chars[j + 1] = chars[j]; j--; }
        chars[j + 1] = tmp;
    }

    int ci = 0;
    /* Back-to-front row sweep: extruded dungeon walls, 2.5D upright landmarks, and sorted heroes */
    for (int ty = ty_min; ty <= ty_max; ty++) {
        float row_bot = (float)((ty + 1) * TS);

        /* Draw any characters whose feet are north of this row's bottom */
        while (ci < nchar && chars[ci].wy <= row_bot - 1.0f) {
            draw_actor25(B, &chars[ci++]);
        }

        for (int tx = tx_min; tx <= tx_max; tx++) {
            int t = map_tile(W.map, tx, ty);
            if (W.map > 0 && t == T_WALL) {
                if (map_tile(W.map, tx, ty + 1) != T_WALL)
                    draw_wall_facade(B, tx, ty);
                continue;
            }
            if (!is_billboard_tile(t)) continue;
            int f = (t == T_ALTAR_LIT || t == T_SPRING) ? D.frame : 0;
            float vs = (t == T_MOUNT || t == T_SPIRE || t == T_PEAK) ? 1.18f
                     : (t == T_FOREST || t == T_TOWN) ? 1.08f : 1.0f;
            int8_t lb = 0;
            uint8_t gk = 0;
            if (t == T_TOWN || t == T_ALTAR_LIT || t == T_PEAK) { gk = 1; lb = 1; }
            else if (t == T_SPRING) { gk = 2; lb = 1; }
            else if (W.map > 0) {
                int dx_p = (tx * TS + 8) - D.cam_x, dy_p = (ty * TS + 8) - D.cam_y;
                if (dx_p * dx_p + dy_p * dy_p > 52 * 52) lb = -1;
            }
            actor25_t obj = {
                .wx = (float)(tx * TS + 8),
                .wy = row_bot,
                .img = art_obj[t][f],
                .vstretch = vs,
                .light = lb,
                .glow_kind = gk,
            };
            draw_actor25(B, &obj);
        }
    }
    while (ci < nchar) draw_actor25(B, &chars[ci++]);

    /* Atmospheric floating HD-2D particles (golden sun motes / dungeon spores / embers / wisps) */
    static const uint8_t MOTE_COL[5] = {P_GOLD_HI, P_GRASS_HI, P_ICE_HI, P_FIRE_HI, P_PURP_HI};
    uint8_t mc = MOTE_COL[W.map < 5 ? W.map : 0];
    for (int i = 0; i < 8; i++) {
        int mx = (int)(fmodf((float)(i * 37 + 19) + W.t * (3.5f + (i & 3)), 124.0f)) + 15;
        int my = (int)(fmodf((float)(i * 29 + 11) - W.t * (4.0f + (i & 1) * 2.0f) + 1200.0f, 124.0f)) + 15;
        if (my >= B->y0 && my < B->y1) pset(B, mx, my, (i & 1) ? mc : P_WHITE);
    }
}

static void draw_field_hud(const band_t *B)
{
    /* little FF HP/MP bars while anyone is hurt */
    bool hurt = false;
    for (int h = 0; h < NHERO; h++) hurt |= W.hero[h].hp < hero_max(h, ST_HP) || W.hero[h].poison;
    if (hurt && B->y1 > 135 && B->y0 < 143) {
        draw_ff_window(B, LC - 35, 134, 70, 9, 0);
        for (int h = 0; h < NHERO; h++) {
            int x = LC - 32 + h * 22;
            float r = (float)W.hero[h].hp / hero_max(h, ST_HP);
            draw_bar(B, x, 136, 20, 2, r, W.hero[h].poison ? P_PURP_HI : r < 0.25f ? P_HP_LOW : P_HP, P_WIN_BOT);
            draw_bar(B, x, 139, 20, 1, (float)W.hero[h].mp / gfx_maxi(1, hero_max(h, ST_MP)), P_MP, P_WIN_BOT);
        }
    }
    if (W.mp.linked && !W.msg_n && B->y0 < 24) {
        char p[24];
        mp_peer_place(p, sizeof(p));
        draw_label(B, p, 14, W.mp.in_battle && D.blink ? P_GOLD_HI : P_TEAL_HI, 1);
    }
}

/* ------------------------------------------------------------------ 2.5D Final Fantasy towns */

typedef struct { uint8_t sky0, sky1, mtn, roof, wall, ground; } town_look_t;
static const town_look_t TOWN_LOOK[NTOWN] = {
    {P_BLUE,    P_WATER_HI, P_LEAF_DK,   P_RED,     P_BONE,     P_GRASS},      /* Hearth: sunlit valley */
    {P_BLUE_DK, P_WATER_HI, P_TEAL_DK,   P_TEAL_DK, P_SAND_HI,  P_SAND},       /* Brineport: coastal harbor */
    {P_NIGHT,   P_FIRE_DK,  P_STONE_DEEP,P_RED_DK,  P_STONE_HI, P_STONE_DK},   /* Emberhold: volcanic citadel */
};

static void draw_town_scene(const band_t *B)
{
    const town_look_t *L = &TOWN_LOOK[W.town % NTOWN];
    const int hz = 104;
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            if (y < hz) {
                /* Multi-band atmospheric sky + distant 2.5D mountain ridge silhouette */
                int ridge = hz - 12 - (int)(sinf(x * 0.08f + W.town * 2.1f) * 8.0f + cosf(x * 0.17f) * 4.0f);
                if (y >= ridge) {
                    row[x] = (y - ridge < 3) ? L->mtn : px_shade(L->mtn);
                } else {
                    int k = y * 4 / hz;
                    bool second = (((x & 1) << 1) | ((x ^ y) & 1)) < k;
                    row[x] = second ? L->sky1 : L->sky0;
                }
            } else {
                /* 3D Perspective cobbled town plaza receding toward horizon */
                int dy = y - hz + 1;
                int pz = (240 / (dy + 8));
                int px_w = (x - LC) * pz / 28;
                bool line = ((dy == 0) || (pz & 7) == 0 || ((px_w + (pz >> 3)) & 7) == 0);
                uint8_t base = (W.town == 0) ? P_STONE_DK : L->ground;
                uint8_t c = line ? px_shade(base) : base;
                if (dy < 6 || y > 122) c = px_shade(c);
                row[x] = c;
            }
        }
    }
    /* Row of 2.5D timbered cottages with shaded eaves & warm glowing windows */
    for (int i = 0; i < 6; i++) {
        int hx = 12 + i * 22, hw = 19, hy = 98 + (i % 3) * 3;
        shade_ellipse(B, hx + hw / 2 + 2, 118, hw / 2 + 1, 3);
        fill_rect(B, hx, hy, hw - 4, 118 - hy, L->wall);
        fill_rect(B, hx + hw - 4, hy, 4, 118 - hy, px_shade(L->wall));   /* shaded 3D side wall */
        for (int k = 0; k < 8; k++) {
            hspan(B, hy - 8 + k, hx + 8 - k - 1, hx + hw - 8 + k + 1, k < 3 ? L->roof : px_shade(L->roof));
        }
        bool lit = ((i + W.town) & 1) != 0;
        fill_rect(B, hx + 3, hy + 4, 4, 4, lit ? P_GOLD_HI : P_INK);
        if (lit) warm_glow(B, hx + 5, hy + 12, 7, true);
        fill_rect(B, hx + 10, hy + 7, 4, 118 - hy - 7, P_WOOD_DK);
    }
    /* Central ornate town lantern casting real-time warm Bank-2 light pool on cobblestones */
    warm_glow(B, LC, 116, 18 + (D.blink ? 2 : 0), true);
    fill_rect(B, LC - 1, 106, 2, 18, P_INK);
    fill_circle(B, LC, 103, 4 + (D.blink ? 1 : 0), P_GOLD_HI);
    fill_circle(B, LC, 103, 2, P_WHITE);
}

static void draw_town(const band_t *B)
{
    const town_t *T = &TOWNS[W.town];
    draw_town_scene(B);
    char t[32], v[16];
    snprintf(t, sizeof(t), "GOLD %lu", (unsigned long)W.gold);
    if (W.town_page == TOWN_MAIN) {
        label(B, T->name, 16, P_GOLD);
        snprintf(v, sizeof(v), "%dG", T->inn);
        draw_big(B, 0, "INN", P_WHITE, v, P_GOLD);
        draw_big(B, 1, "SHOP", P_WHITE, NULL, 0);
        draw_big(B, 2, "TALK", P_WHITE, NULL, 0);
        draw_big(B, 3, "LEAVE", P_SEL, NULL, 0);
        label(B, t, 140, P_GOLD_HI);
        return;
    }
    if (W.town_page == TOWN_SHOP_GEAR) {
        int h = W.shop_hero % NHERO, tier = T->tier;
        char title[24];
        snprintf(title, sizeof(title), "SHOP: %s", CLASSES[h].name);
        label(B, title, 16, P_GOLD);
        for (int slot = 0; slot < 2; slot++) {
            const equip_t *e = &EQUIP[h][slot][tier];
            int have = slot == EQ_WEAPON ? W.hero[h].weapon : W.hero[h].armor;
            if (have >= tier) snprintf(v, sizeof(v), have == tier ? "WORN" : "-");
            else snprintf(v, sizeof(v), "%dG", e->price);
            draw_big(B, slot, e->name, have >= tier ? P_TEXT_DIM : P_WHITE, v, have >= tier ? P_TEXT_DIM : W.gold >= e->price ? P_GOLD : P_HP_LOW);
        }
        char nx[24];
        snprintf(nx, sizeof(nx), "NEXT: %s", CLASSES[(h + 1) % NHERO].name);
        draw_big(B, 2, nx, P_WHITE, NULL, 0);
        draw_big(B, 3, "ITEMS", P_WHITE, NULL, 0);
        draw_big(B, 4, "BACK", P_SEL, NULL, 0);
        /* what the weapon would change */
        const equip_t *w0 = &EQUIP[h][EQ_WEAPON][W.hero[h].weapon], *w1 = &EQUIP[h][EQ_WEAPON][tier];
        if (W.hero[h].weapon < tier) {
            if (h == HERO_SABLE) snprintf(v, sizeof(v), "MAG +%d", w1->mag - w0->mag);
            else snprintf(v, sizeof(v), "ATK +%d", w1->atk - w0->atk);
            label(B, v, 124, P_HEAL);
        }
        label(B, t, 140, P_GOLD_HI);
        return;
    }
    label(B, "SHOP: ITEMS", 16, P_GOLD);
    for (int i = 0; i < IT_COUNT; i++) {
        char n[24];
        snprintf(n, sizeof(n), "%s x%d", ITEMS[i].tag, W.items[i]);
        snprintf(v, sizeof(v), "%dG", ITEMS[i].price);
        draw_big(B, i, n, P_WHITE, v, W.gold >= ITEMS[i].price ? P_GOLD : P_HP_LOW);
    }
    draw_big(B, IT_COUNT, "BACK", P_SEL, NULL, 0);
    label(B, t, 124, P_GOLD_HI);
}

/* ------------------------------------------------------------------ the menu */

static void menu_main(const band_t *B)
{
    char t[32];
    label(B, "LAMPLIGHT", 11, P_GOLD);
    snprintf(t, sizeof(t), "LAMPS %d/3", (W.lamps & 1) + (W.lamps >> 1 & 1) + (W.lamps >> 2 & 1));
    label(B, t, 21, P_GOLD_HI);
    bool fight = W.menu_from == MODE_BATTLE, title = W.menu_from == MODE_TITLE;
    static const char *const N[8] = {"RESUME", "PARTY", "ITEMS", "MAGIC", "MAP", "HELP", "SETTINGS", "SAVE"};
    for (int i = 0; i < 8; i++) {
        bool off = ((i == 2 || i == 3) && (fight || title)) || (i == 7 && title);
        draw_grid(B, i, i == 0 && title ? "BACK" : N[i], off ? P_TEXT_DIM : i == 0 ? P_SEL : P_TEXT, true);
    }
    int m = (int)(W.play_s / 60);
    snprintf(t, sizeof(t), "%luG  %d:%02d", (unsigned long)W.gold, m / 60, m % 60);
    label(B, t, 124, P_GOLD_HI);
    if (W.god) label(B, "TEST MODE", 135, P_HP_LOW);
    else if (W.mp.linked && W.mp.peer_valid && W.mp.in_battle && !fight) {
        label(B, "JOIN P2!", 135, D.blink ? P_GOLD_HI : P_HEAL);
    } else {
        snprintf(t, sizeof(t), W.mp.linked ? "2P LINKED!" : "BLE: %s", mp_state_name());
        label(B, t, 135, W.mp.linked ? P_HEAL : P_TEAL_HI);
    }
}

static void menu_party(const band_t *B)
{
    char t[40];
    if (W.menu_hero < NHERO) {
        int h = W.menu_hero;
        const hero_t *x = &W.hero[h];
        snprintf(t, sizeof(t), "%s THE %s", CLASSES[h].name, CLASSES[h].cls);
        label(B, t, 22, P_GOLD);
        blit_img(B, art_hero[h][0], 16, 16, LC - 8, 31 + D.my, 1, false);
        int y = 49;
        snprintf(t, sizeof(t), "LEVEL %d  NEXT %lu", x->lv,
                 (unsigned long)(x->lv < 30 ? exp_for_level(x->lv + 1) - x->exp : 0));
        label(B, t, y, P_WHITE);
        snprintf(t, sizeof(t), "HP %d/%d  MP %d/%d", x->hp, hero_max(h, ST_HP), x->mp, hero_max(h, ST_MP));
        label(B, t, y + 10, P_HP);
        snprintf(t, sizeof(t), "ATK %d  DEF %d", hero_stat(h, ST_ATK), hero_stat(h, ST_DEF));
        label(B, t, y + 20, P_WHITE);
        snprintf(t, sizeof(t), "MAG %d  SPD %d", hero_stat(h, ST_MAG), hero_stat(h, ST_SPD));
        label(B, t, y + 30, P_WHITE);
        label(B, EQUIP[h][EQ_WEAPON][x->weapon].name, y + 42, P_GOLD_HI);
        label(B, EQUIP[h][EQ_ARMOR][x->armor].name, y + 52, P_GOLD_HI);
        if (x->poison) label(B, "POISONED", y + 63, P_PURP_HI);
        else label(B, "TAP: BACK", y + 65, P_GREY);
        return;
    }
    label(B, "PARTY", 14, P_GOLD);
    for (int h = 0; h < NHERO; h++) {
        const hero_t *x = &W.hero[h];
        int y = 28 + h * 32 + D.my;
        blit_img(B, art_hero[h][0], 16, 16, 26, y + 6, 1, false);
        snprintf(t, sizeof(t), "%s  L%d", CLASSES[h].name, x->lv);
        draw_text(B, t, 48, y + 2, P_WHITE, 1);
        snprintf(t, sizeof(t), "HP %d/%d", x->hp, hero_max(h, ST_HP));
        draw_text(B, t, 48, y + 11, x->hp * 4 < hero_max(h, ST_HP) ? P_HP_LOW : P_HP, 1);
        snprintf(t, sizeof(t), "MP %d/%d", x->mp, hero_max(h, ST_MP));
        draw_text(B, t, 48, y + 20, P_MP, 1);
    }
    label(B, "TAP A HERO", 128, P_GREY);
}

static void menu_items(const band_t *B)
{
    char v[8];
    label(B, "ITEMS", 16, P_GOLD);
    for (int i = 0; i < IT_COUNT; i++) {
        snprintf(v, sizeof(v), "x%d", W.items[i]);
        draw_big(B, i, ITEMS[i].name, W.items[i] ? P_WHITE : P_TEXT_DIM, v, W.items[i] ? P_GOLD : P_TEXT_DIM);
    }
    draw_big(B, IT_COUNT, "BACK", P_SEL, NULL, 0);
}

static void menu_cast(const band_t *B)
{
    char t[32], v[8];
    const hero_t *w = &W.hero[HERO_WREN];
    snprintf(t, sizeof(t), "WREN  MP %d/%d", w->mp, hero_max(HERO_WREN, ST_MP));
    label(B, t, 16, P_GOLD);
    uint8_t sp[4];
    int n = game_field_spells(sp);
    for (int i = 0; i < n; i++) {
        snprintf(v, sizeof(v), "%d MP", SPELLS[sp[i]].mp);
        bool ok = w->hp > 0 && w->mp >= SPELLS[sp[i]].mp;
        draw_big(B, i, SPELLS[sp[i]].name, ok ? P_WHITE : P_TEXT_DIM, v, ok ? P_MP : P_TEXT_DIM);
    }
    draw_big(B, n, "BACK", P_SEL, NULL, 0);
}

static void menu_pick(const band_t *B)
{
    char t[32], v[16];
    snprintf(t, sizeof(t), "%s: WHO?", W.menu_ret == MENU_ITEMS ? ITEMS[W.menu_item].name : SPELLS[W.menu_spell].name);
    label(B, t, 16, P_GOLD);
    for (int h = 0; h < NHERO; h++) {
        const hero_t *x = &W.hero[h];
        if (x->hp <= 0) snprintf(v, sizeof(v), "FALLEN");
        else if (W.menu_ret == MENU_ITEMS && W.menu_item == IT_DEW) snprintf(v, sizeof(v), "MP %d/%d", x->mp, hero_max(h, ST_MP));
        else snprintf(v, sizeof(v), "%d/%d%s", x->hp, hero_max(h, ST_HP), x->poison ? "*" : "");
        draw_big(B, h, CLASSES[h].name, P_WHITE, v, x->hp <= 0 ? P_HP_LOW : x->poison ? P_PURP_HI : P_HP);
    }
    draw_big(B, NHERO, "BACK", P_SEL, NULL, 0);
    if (W.menu_ret == MENU_ITEMS) {
        snprintf(t, sizeof(t), "YOU HAVE %d", W.items[W.menu_item]);
        label(B, t, 112, P_GOLD_HI);
    } else {
        snprintf(t, sizeof(t), "WREN MP %d", W.hero[HERO_WREN].mp);
        label(B, t, 112, P_MP);
    }
}

static uint8_t map_colour(int t)
{
    switch (t) {
    case T_SEA: return P_WATER_DK;
    case T_GRASS: case T_FLOWERS: return P_GRASS;
    case T_FOREST: return P_LEAF_DK;
    case T_HILLS: return P_MOSS;
    case T_MOUNT: return P_STONE;
    case T_SAND: return P_SAND;
    case T_ROAD: case T_BRIDGE: return P_DIRT_HI;
    case T_SWAMP: return P_GRASS_DK;
    case T_ASH: return P_DGREY;
    case T_DUSK1: case T_DUSK2: case T_DUSK3: return P_PURP;
    case T_TOWN: return P_WHITE;
    case T_CAVE: case T_PEAK: case T_SPIRE: return P_GOLD;
    case T_WALL: return P_STONE_DEEP;
    case T_FLOOR: return P_STONE;
    case T_UP: case T_DOWN: return P_WHITE;
    case T_CHEST: return P_GOLD;
    case T_CHEST_OPEN: return P_WOOD;
    case T_ALTAR: case T_ALTAR_LIT: return P_FIRE_HI;
    case T_SPRING: return P_WATER_HI;
    default: return P_INK;
    }
}

static void menu_map(const band_t *B)
{
    int s = W.map == 0 ? 2 : 3, w = W.map == 0 ? OW_W : DG_N, h = W.map == 0 ? OW_H : DG_N;
    int x0 = LC - w * s / 2, y0 = LC - h * s / 2 + 6;
    draw_ff_window(B, x0 - 2, y0 - 2, w * s + 4, h * s + 4, 0);
    for (int y = gfx_maxi(B->y0, y0); y < gfx_mini(B->y1, y0 + h * s); y++) {
        int ty = (y - y0) / s;
        for (int tx = 0; tx < w; tx++) {
            int t = map_tile(W.map, tx, ty);
            hspan(B, y, x0 + tx * s, x0 + tx * s + s, map_colour(t));
        }
    }
    if (mp_peer_same_map() && D.blink) fill_rect(B, x0 + W.mp.px * s - 1, y0 + W.mp.py * s - 1, s + 2, s + 2, P_TEAL_HI);
    if (D.blink) fill_rect(B, x0 + W.px * s - 1, y0 + W.py * s - 1, s + 2, s + 2, P_HP_LOW);
    char t[32];
    if (W.map == 0) snprintf(t, sizeof(t), "THE VALE");
    else snprintf(t, sizeof(t), "%s %d", PLACES[PL_MOSS + W.map - 1].name, W.floor + 1);
    label(B, t, 16, P_GOLD_HI);
    label(B, "TAP: BACK", 136, P_GREY);
}

static void menu_help(const band_t *B)
{
    const help_page_t *h = &HELP[W.help_page % HELP_PAGES];
    label(B, h->title, 16, P_GOLD);
    for (int i = 0; i < HELP_LINES && h->line[i]; i++) label(B, h->line[i], 30 + i * 11, P_WHITE);
    int w = HELP_PAGES * 7 - 3, x = LC - w / 2, y = 112 + D.my;
    for (int i = 0; i < HELP_PAGES; i++) fill_rect(B, x + i * 7, y, 4, 4, i == W.help_page ? P_SEL : P_DGREY);
    label(B, W.help_page + 1 < HELP_PAGES ? "TAP: NEXT" : "TAP: DONE", 123, P_SEL);
}

static void menu_settings(const band_t *B)
{
    static const char *const SND[3] = {"OFF", "QUIET", "LOUD"};
    label(B, "SETTINGS", 16, P_GOLD);
    draw_big(B, 0, "SOUND", P_WHITE, SND[W.sound % 3], W.sound ? P_HEAL : P_GREY);
    draw_big(B, 1, "BATTLE", P_WHITE, W.battle_active ? "ACTIVE" : "WAIT", P_HEAL);
    draw_big(B, 2, "FIGHTS", P_WHITE, W.enc_fewer ? "FEWER" : "NORMAL", P_HEAL);
    draw_big(B, 3, "BLUETOOTH", P_TEAL_HI, mp_state_name(), W.mp.linked ? P_HEAL : W.mp.state != PLAT_MP_OFF ? P_GOLD : P_GREY);
    {
        int y = BIG_Y0 + 4 * BIG_DY + D.my, x = LC - BIG_BW / 2;
        if (y + BIG_BH > B->y0 && y < B->y1) {
            int hw = BIG_BW / 2 - 2;
            draw_box(B, x, y, hw, BIG_BH, P_PANEL, P_GOLD);
            draw_text(B, "LIBRARY", x + hw / 2 - text_width("LIBRARY", 1) / 2, y + 4, P_GOLD, 1);
            draw_box(B, x + hw + 4, y, hw, BIG_BH, P_PANEL, P_PANEL_HI);
            draw_text(B, "BACK", x + hw + 4 + hw / 2 - text_width("BACK", 1) / 2, y + 4, P_SEL, 1);
        }
    }
    label(B, W.battle_active ? "TIME KEEPS RUNNING" : "TIME STOPS TO PICK", 124, P_GREY);
}

static void menu_mp(const band_t *B)
{
    char sub[24];
    label(B, "BLUETOOTH", 11, P_TEAL_HI);
    if (W.mp.linked) {
        if (W.mp.rssi < 0) snprintf(sub, sizeof(sub), "%s %d DBM", W.mp.is_host ? "HOST" : "GUEST", (int)W.mp.rssi);
        else snprintf(sub, sizeof(sub), "YOU ARE %s", W.mp.is_host ? "HOST" : "GUEST");
        label(B, sub, 21, P_HEAL);
        draw_big(B, 0, "RESUME", P_SEL, NULL, 0);
        bool in_fight = W.menu_from == MODE_BATTLE;
        draw_big(B, 1, "WARP TO P2", in_fight ? P_TEXT_DIM : P_TEAL_HI, NULL, 0);
        if (W.mp.peer_valid && W.mp.in_battle && !in_fight) {
            draw_big(B, 2, "JOIN FIGHT", P_GOLD_HI, NULL, 0);
        } else {
            char v[8];
            snprintf(v, sizeof(v), "x%d", W.items[IT_TONIC]);
            draw_big(B, 2, "SEND TONIC", W.items[IT_TONIC] ? P_HEAL : P_TEXT_DIM, v, W.items[IT_TONIC] ? P_GOLD : P_TEXT_DIM);
        }
        draw_big(B, 3, "DISCONNECT", P_HP_LOW, NULL, 0);
        draw_big(B, 4, "BACK", P_WHITE, NULL, 0);
        mp_peer_place(sub, sizeof(sub));
        label(B, sub, 124, P_GOLD_HI);
        label(B, "CO-OP READY", 134, P_GREY);
    } else {
        bool a = W.mp.state == PLAT_MP_AUTO;
        bool h = W.mp.state == PLAT_MP_HOSTING;
        bool j = W.mp.state == PLAT_MP_SCANNING || W.mp.state == PLAT_MP_CONNECTING;
        bool o = W.mp.state == PLAT_MP_OFF;

        if (a) label(B, "AUTO: FINDING", 21, P_HEAL);
        else if (h) label(B, "HOSTING: WAIT", 21, D.blink ? P_TEAL_HI : P_WHITE);
        else if (W.mp.state == PLAT_MP_CONNECTING) label(B, "CONNECTING...", 21, P_GOLD);
        else if (j) label(B, "JOINING: SCAN", 21, D.blink ? P_GOLD_HI : P_WHITE);
        else label(B, "OFF (SOLO)", 21, P_GREY);

        draw_big(B, 0, a ? "> AUTO LINK" : "  AUTO LINK", a ? P_HEAL : P_WHITE, a ? "ON" : "", P_HEAL);
        draw_big(B, 1, h ? "> HOST GAME" : "  HOST GAME", h ? P_TEAL_HI : P_WHITE, h ? "ON" : "", P_HEAL);
        draw_big(B, 2, j ? "> JOIN GAME" : "  JOIN GAME", j ? P_GOLD_HI : P_WHITE, j ? "ON" : "", P_HEAL);
        draw_big(B, 3, o ? "> OFF (SOLO)" : "  TURN OFF", o ? P_GREY : P_HP_LOW, "", P_GREY);
        draw_big(B, 4, "BACK", P_SEL, NULL, 0);

        if (a) {
            label(B, "PUT 2 BOARDS NEAR", 124, P_TEAL_HI);
            label(B, "LINKS ITSELF", 134, P_GREY);
        } else if (h) {
            label(B, "YOU ARE HOST (P1)", 124, P_TEAL_HI);
            label(B, "P2: TAP JOIN", 134, P_GOLD_HI);
        } else if (j) {
            label(B, "LOOKING FOR HOST", 124, P_GOLD_HI);
            label(B, "P1: TAP HOST", 134, P_TEAL_HI);
        } else {
            label(B, "1:HOST  2:JOIN", 124, P_WHITE);
            label(B, "OR AUTO LINK", 134, P_TEAL_HI);
        }
    }
}

static void draw_menu(const band_t *B, int edge)
{
    for (int y = B->y0; y < B->y1 && y < edge; y++) {
        uint8_t *row = gfx_row(B, y);
        uint8_t c0 = y < 56 ? P_WIN_BOT : P_NIGHT;
        uint8_t c1 = y < 56 ? P_NIGHT : px_shade(P_NIGHT);
        int frac = (y < 56) ? (y * 4 / 56) : ((y - 56) * 4 / 100);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++)
            row[x] = (((x + y) & 3) < frac) ? c1 : c0;
    }
    if (edge < LH && edge - 1 >= B->y0 && edge - 1 < B->y1) hspan(B, edge - 1, gfx_xa[edge - 1], gfx_xb[edge - 1], P_GOLD_HI);
    D.my = edge - LH;
    switch (W.menu) {
    case MENU_PARTY: menu_party(B); break;
    case MENU_ITEMS: menu_items(B); break;
    case MENU_CAST: menu_cast(B); break;
    case MENU_PICK: menu_pick(B); break;
    case MENU_MAP: menu_map(B); break;
    case MENU_HELP: menu_help(B); break;
    case MENU_SET: menu_settings(B); break;
    case MENU_MP: menu_mp(B); break;
    default: menu_main(B); break;
    }
    D.my = 0;
}

/* ------------------------------------------------------------------ 2.5D title diorama and dawn ending */

static void draw_title(const band_t *B)
{
    const int hz = 86;
    /* 1. Twilight starry sky + layered silhouettes of distant mountains & Hollow Spire + 3D cobbled terrace */
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        int xa = gfx_xa[y], xb = gfx_xb[y];
        for (int x = xa; x < xb; x++) {
            if (y < hz) {
                /* Distant mountain skyline + silhouetted Hollow Spire on right horizon */
                int mtn = hz - 7 - (int)(sinf(x * 0.065f) * 9.0f + cosf(x * 0.14f) * 4.0f);
                bool spire = (x >= 111 && x <= 121 && y >= hz - 32 + abs(x - 116) * 4);
                if (spire) {
                    row[x] = (x == 116 && ((y & 7) == 2)) ? P_PURP_HI : P_NIGHT;
                } else if (y >= mtn) {
                    row[x] = (y - mtn < 3) ? P_NIGHT_HI : P_NIGHT;
                } else {
                    /* Deep starry indigo-to-violet gradient sky */
                    int k = y * 4 / hz;
                    uint8_t bg = (((x + y) & 3) < k) ? P_WIN_BOT : P_NIGHT;
                    uint32_t h = (uint32_t)(x * 73856093u) ^ (uint32_t)(y * 19349663u) ^ 7u;
                    h = (h ^ (h >> 13)) * 0x5bd1e995u;
                    row[x] = (h >> 24) < 3 ? ((h >> 20) & 1 ? P_WHITE : P_BLUE_HI) : bg;
                }
            } else {
                /* 3D Perspective cobbled sanctuary terrace converging toward the horizon */
                int dy = y - hz + 1;
                int pz = 320 / (dy + 9);
                int px_w = (x - LC) * pz / 28;
                bool grout = (dy == 0) || ((pz & 7) == 0) || (((px_w + (pz >> 3)) & 7) == 0);
                uint8_t c = grout ? P_STONE_DEEP : P_STONE_DK;
                if (dy < 10) c = px_shade(c);
                row[x] = c;
            }
        }
    }

    /* 2. Warm real-time Bank-2 golden Lamplight pool illuminating the 3D stone plaza & sky */
    int fl = (int)(sinf(W.t * 8.0f) * 2.0f + sinf(W.t * 19.0f));
    warm_glow(B, LC, 70, 34 + fl, true);
    warm_glow(B, LC, 108, 30 + fl, true);

    /* 3. Ornate wrought-iron Great Lamp rising from the 3D terrace */
    shade_ellipse(B, LC + 2, 116, 12, 4);
    fill_rect(B, LC - 7, 113, 15, 3, P_STONE);
    fill_rect(B, LC - 5, 111, 11, 2, P_STONE_HI);
    fill_rect(B, LC - 1, 75, 3, 37, P_INK);
    pset(B, LC, 76, P_STONE);
    fill_rect(B, LC - 7, 56, 15, 2, P_INK);
    fill_rect(B, LC - 5, 54, 11, 2, P_GOLD_DK);
    fill_rect(B, LC - 6, 58, 13, 16, P_INK);
    fill_rect(B, LC - 5, 59, 11, 14, P_GOLD_HI);
    {
        int fh = 7 + (fl > 0 ? 1 : 0);
        fill_rect(B, LC - 2, 70 - fh, 5, fh, P_FIRE);
        fill_rect(B, LC - 1, 71 - fh, 3, fh - 2, P_WHITE);
    }
    fill_rect(B, LC - 6, 74, 13, 2, P_INK);

    /* 4. The 3 Final Fantasy heroes standing on the 3D terrace bathed in warm Lamplight */
    shade_ellipse(B, LC - 26, 113, 6, 2);
    blit_billboard(B, art_hero[HERO_BRAM][0], LC - 26, 114, 1.0f, 1.0f, false, 1);
    shade_ellipse(B, LC + 26, 113, 6, 2);
    blit_billboard(B, art_hero[HERO_SABLE][0], LC + 26, 114, 1.0f, 1.0f, true, 1);
    shade_ellipse(B, LC - 14, 102, 5, 2);
    blit_billboard(B, art_hero[HERO_WREN][0], LC - 14, 103, 0.85f, 1.0f, false, 1);

    /* Floating golden fireflies drifting around the Great Lamp */
    for (int i = 0; i < 6; i++) {
        float a = W.t * (0.9f + i * 0.25f) + i * 1.1f;
        int fx = LC + (int)(cosf(a) * (20 + (i % 3) * 14));
        int fy = 78 + (int)(sinf(a * 1.4f) * 20);
        if (fy >= B->y0 && fy < B->y1) pset(B, fx, fy, (i & 1) ? P_GOLD_HI : P_WHITE);
    }

    /* 5. Classic Final Fantasy-style embossed gold crest title (generously inside top circular chord) */
    fill_rect(B, LC - 44, 44, 88, 1, P_GOLD_DK);
    fill_rect(B, LC - 32, 45, 64, 1, P_GOLD_HI);
    draw_label(B, "LAMPLIGHT", 26, P_GOLD_DK, 2);
    draw_label(B, "LAMPLIGHT", 25, P_GOLD_HI, 2);

    if (game_has_save()) {
        D.my = 64;
        draw_big(B, 0, "CONTINUE", P_SEL, NULL, 0);
        draw_big(B, 1, W.title_sure ? "TAP AGAIN: ERASE" : "NEW GAME", W.title_sure ? P_HP_LOW : P_WHITE, NULL, 0);
        D.my = 0;
    } else if (D.blink) {
        draw_label(B, "TAP TO BEGIN", 121, P_WHITE, 1);
    }
    draw_label(B, "PWR: MENU", 134, P_GREY, 1);
}

static void draw_end(const band_t *B)
{
    /* HD-2D Dawn over the Vale: purple night giving way to sunlit gold + volumetric sunbeams + 3D lake reflection */
    static const uint8_t SKY[6] = {P_NIGHT, P_PURP_DK, P_PURP, P_PINK_DK, P_FIRE, P_GOLD_HI};
    const int hz = 112;
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        float f = clampf((y - 8) / 104.0f + W.end_t / 120.0f, 0, 0.999f);
        int k = (int)(f * 5), frac = (int)((f * 5 - k) * 4);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            if (y < hz) {
                uint8_t c = (((x + y) & 3) < frac) ? SKY[k + 1] : SKY[k];
                /* Fanning volumetric sunrise rays radiating from the rising sun at (LC, hz) */
                int dx = x - LC, dy = hz - y;
                if (dy > 0 && (((abs(dx) * 3 / (dy + 6)) + (int)(W.end_t)) & 3) == 0 && ((x ^ y) & 1))
                    c = px_warm(c);
                row[x] = c;
            } else if (y < 126) {
                /* Shimmering 3D perspective lake reflecting the sunrise */
                int dy = y - hz + 1;
                int dist = abs(x - LC);
                bool shimmer = dist < 10 + dy * 2 && (((x + (int)(W.end_t * 6) + dy * 3) & 3) == 0);
                row[x] = shimmer ? P_GOLD_HI : (dy < 5 ? P_WATER_DK : P_DEEP);
            } else {
                row[x] = y < 130 ? P_LEAF : P_LEAF_DK;
            }
        }
    }
    fill_circle(B, LC, hz + 2, 13, P_GOLD_HI);
    fill_circle(B, LC, hz + 2, 8, P_WHITE);
    /* Distant layered mountains framing the sunrise */
    for (int y = gfx_maxi(B->y0, hz - 16); y < gfx_mini(B->y1, hz); y++) {
        uint8_t *row = gfx_row(B, y);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            int dx = abs(x - LC);
            if (dx < 18) continue;
            int mh = (int)(sinf(x * 0.09f) * 6.0f + (dx - 18) * 0.22f);
            if (y >= hz - mh) row[x] = P_PURP_DK;
        }
    }
    /* The 3 heroes standing on the foreground overlook watching dawn break */
    blit_billboard(B, art_party_walk[HERO_BRAM][1][0], LC - 16, 141, 1.0f, 1.0f, false, -1);
    blit_billboard(B, art_party_walk[HERO_WREN][1][0], LC,      140, 1.0f, 1.0f, false, -1);
    blit_billboard(B, art_party_walk[HERO_SABLE][1][0], LC + 16, 141, 1.0f, 1.0f, false, -1);

    static const char *const LINES[] = {
        "The Hollow King", "is gone.", "", "Dawn breaks over", "the Vale.", "", "The three Great", "Lamps burn bright",
        "once more.", "", "BRAM, SABLE and", "WREN walk home", "to Hearth.", "", "", "THANK YOU", "FOR PLAYING",
        "LAMPLIGHT", "",
    };
    int n = (int)(sizeof(LINES) / sizeof(LINES[0]));
    int y0 = 150 - (int)(W.end_t * 9);
    for (int i = 0; i < n; i++) {
        int y = y0 + i * 12;
        if (y < 8 || y > 104) continue;
        draw_label(B, LINES[i], y, i >= 15 ? P_GOLD_HI : P_WHITE, 1);
    }
    int ys = y0 + n * 12;
    if (ys < 8) ys = 8;
    if (ys < 104) {
        char t[32];
        int m = (int)(W.play_s / 60);
        snprintf(t, sizeof(t), "LEVEL %d  TIME %d:%02d", W.hero[0].lv, m / 60, m % 60);
        draw_label(B, t, gfx_maxi(ys, 40), P_WHITE, 1);
        snprintf(t, sizeof(t), "%lu BATTLES", (unsigned long)W.battles);
        draw_label(B, t, gfx_maxi(ys, 40) + 12, P_WHITE, 1);
    }
}

/* ------------------------------------------------------------------ text box, banner, iris */

void draw_msgbox(const band_t *B)
{
    if (!W.msg_n) return;
    const int y0 = 28, h = 38;
    if (B->y1 <= y0 || B->y0 >= y0 + h) return;
    draw_box(B, 12, y0, LW - 24, h, P_PANEL, P_PANEL_EDGE);
    const char *s = W.msg[0];
    int line = 0;
    char buf[24];
    while (*s && line < 3) {
        int n = 0;
        while (s[n] && s[n] != '\n' && n < 20) n++;
        memcpy(buf, s, (size_t)n);
        buf[n] = 0;
        draw_text(B, buf, LC - text_width(buf, 1) / 2, y0 + 5 + line * 10, P_TEXT, 1);
        s += n;
        if (*s == '\n') s++;
        line++;
    }
    if (D.blink && W.msg_t > 0.15f) {   /* more to read: a little arrow */
        int x = LC + 50, y = y0 + h - 7;
        for (int k = 0; k < 3; k++) hspan(B, y + k, x - 2 + k, x + 3 - k, P_SEL);
    }
}

static void draw_banner(const band_t *B)
{
    if (W.banner_t <= 0 || W.msg_n) return;
    int y = W.mode == MODE_BATTLE ? 66 : 112, w = text_width(W.banner, 1) + 10;
    if (B->y1 <= y - 3 || B->y0 >= y + 10) return;
    draw_box(B, LC - w / 2, y - 3, w, 13, P_INK, P_GOLD);
    draw_text(B, W.banner, LC - text_width(W.banner, 1) / 2, y, P_GOLD_HI, 1);
}

static void draw_iris(const band_t *B)
{
    if (W.wipe <= 0) return;
    float r = VIEW_R * (1 - W.wipe) + 0.5f;
    for (int y = B->y0; y < B->y1; y++) {
        float dy = y - LC, q = r * r - dy * dy;
        int hw = q > 0 ? (int)sqrtf(q) : -1;
        if (hw < 0) {
            hspan(B, y, 0, LW, P_BG);
            continue;
        }
        hspan(B, y, 0, LC - hw, P_BG);
        hspan(B, y, LC + hw + 1, LW, P_BG);
    }
}

/* ------------------------------------------------------------------ the frame */

static void update_party_trail(void)
{
    bool reset = !D.trail_init || W.map != D.trail_map || W.floor != D.trail_floor ||
                 abs(W.px - D.last_px) + abs(W.py - D.last_py) > 2;
    if (reset) {
        D.trail_init = true;
        D.trail_map = W.map;
        D.trail_floor = W.floor;
        D.last_px = W.px;
        D.last_py = W.py;
        /* Place Sable & Wren on walkable neighboring tiles behind Bram so the 3-hero party is visible immediately */
        static const int8_t OFF[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int16_t sx = W.px, sy = W.py;
        for (int i = 0; i < 4; i++) {
            int nx = W.px + OFF[i][0], ny = W.py + OFF[i][1];
            if (tile_walkable(map_tile(W.map, nx, ny))) { sx = (int16_t)nx; sy = (int16_t)ny; break; }
        }
        int16_t wx = sx, wy = sy;
        for (int i = 0; i < 4; i++) {
            int nx = sx + OFF[i][0], ny = sy + OFF[i][1];
            if ((nx != W.px || ny != W.py) && tile_walkable(map_tile(W.map, nx, ny))) { wx = (int16_t)nx; wy = (int16_t)ny; break; }
        }
        D.trail[0] = D.trail_from[0] = (trail_pt_t){sx, sy, W.dir};
        D.trail[1] = D.trail_from[1] = (trail_pt_t){wx, wy, W.dir};
    } else if (W.px != D.last_px || W.py != D.last_py) {
        D.trail_from[1] = D.trail[1];
        D.trail[1] = D.trail[0];
        D.trail_from[0] = D.trail[0];
        D.trail[0] = (trail_pt_t){D.last_px, D.last_py, W.dir};
        D.last_px = W.px;
        D.last_py = W.py;
    }
}

void draw_prepare(void)
{
    persp_init();
    update_party_trail();
    float fx = W.fx + (W.px - W.fx) * W.mv, fy = W.fy + (W.py - W.fy) * W.mv;
    D.cam_x = (int)lroundf(fx * TS) + TS / 2;
    D.cam_y = (int)lroundf(fy * TS) + TS / 2;
    D.blink = ((int)(W.t * 2.5f) & 1) == 0;
    D.frame = (int)(W.t * 1.6f) & 1;
    memset(D.ring, 0, sizeof(D.ring));
    int gx, gy;
    if (W.mode == MODE_FIELD && !W.msg_n) {
        if (mp_peer_same_map()) {
            int pwx, pwy;
            mp_peer_world_xy(&pwx, &pwy);
            float pdx = (float)(pwx - D.cam_x), pdy = (float)(pwy - D.cam_y);
            if (pdx * pdx + pdy * pdy > 2 * TS * TS) {
                int s = ring_seg(atan2f(pdy, pdx));
                D.ring[s] = P_TEAL_HI;
                D.ring[(s + 1) % NSEG] = P_TEAL;
                D.ring[(s + NSEG - 1) % NSEG] = P_TEAL;
            }
        }
        if (game_goal(&gx, &gy)) {
            float dx = gx * TS + TS / 2 - D.cam_x, dy = gy * TS + TS / 2 - D.cam_y;
            if (dx * dx + dy * dy > 4 * TS * TS) {   /* near enough to see: no marker */
                int s = ring_seg(atan2f(dy, dx));
                D.ring[s] = P_GOLD;
                D.ring[(s + 1) % NSEG] = P_GOLD_DK;
                D.ring[(s + NSEG - 1) % NSEG] = P_GOLD_DK;
            }
        }
    }
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;
    if (W.mode == MODE_MENU) {
        int edge = (int)(clampf(W.menu_anim, 0, 1) * LH + 0.5f);
        draw_menu(B, edge);
        draw_banner(B);
        return;
    }
    switch (W.mode) {
    case MODE_TITLE: draw_title(B); break;
    case MODE_FIELD:
        draw_field(B);
        draw_field_hud(B);
        break;
    case MODE_TOWN: draw_town(B); break;
    case MODE_BATTLE: battle_draw(B); break;
    case MODE_END: draw_end(B); break;
    default: break;
    }
    draw_msgbox(B);
    draw_banner(B);
    draw_iris(B);
    gfx_clip(false);
    ring_draw(B, D.ring);
    gfx_clip(true);
}
