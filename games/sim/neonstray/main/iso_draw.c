// NEON STRAY — Authentic HD-2D Pixel-Art Isometric Renderer (Stray-Inspired Kowloon Alley + Round Anime Cat Sprites).
// Combines crisp hand-pixelled 2D anime cat sprites (56x50 L1-DRAM indexed canvas + 1-px outer silhouette outline,
// driven by our full 3D biomechanical feline rig!) with textured pixel-art 3D isometric architecture (brick, wood
// planks, Bayer-dithered steel, corrugated tin, mossy cobblestones) and real-time HD-2D bloom & volumetric sunbeams.
#include "game_int.h"
#include "gfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    DRW_TILE = 0,
    DRW_BOTTLE,
    DRW_CAT,
    DRW_DRONE,
} drw_kind_t;

typedef struct {
    float      depth;
    drw_kind_t kind;
    int16_t    a, b;
} drw_item_t;

#define MAX_DRW (WORLD_W * WORLD_H + MAX_BOTTLES + CAT_COUNT + 2)
static drw_item_t s_list[MAX_DRW];
static int        s_nlist;

/* Precomputed static tile lighting + circular rim spans (zero sqrtf/div in hot frame loops!) */
typedef struct {
    uint16_t base;
    uint16_t alt;
    uint16_t dark;
    uint16_t seam;
    uint16_t hi;
    uint8_t  hash;
    uint8_t  moss;
} cobble_lut_t;

static cobble_lut_t s_cob[WORLD_H][WORLD_W];
static uint16_t     s_cx0[LH], s_cx1[LH];
static uint16_t     s_vx0[LH], s_vx1[LH];
static uint16_t     s_bg_row[LH];
static bool         s_lut_ready;

static const uint8_t BAYER2[2][2] = {{0, 2}, {3, 1}};

static void init_luts(void)
{
    if (s_lut_ready) return;
    for (int ty = 0; ty < WORLD_H; ty++) {
        for (int tx = 0; tx < WORLD_W; tx++) {
            float pd = sqrtf(((float)tx - 5.8f) * ((float)tx - 5.8f) + ((float)ty - 5.8f) * ((float)ty - 5.8f));
            /* Quantized 4-step HD-2D warm lantern light pool so floor reads as crisp pixel art! */
            int wstep = (pd < 2.2f) ? 3 : (pd < 3.4f ? 2 : (pd < 4.7f ? 1 : 0));
            uint8_t warm = (uint8_t)(wstep * 42);
            unsigned h = (unsigned)((tx * 73u) ^ (ty * 151u) ^ (G.world.cells[ty][tx].deco * 29u));
            uint16_t sa = blend565(rgb565(64, 68, 86),   rgb565(152, 120, 92), warm);
            uint16_t sb = blend565(rgb565(78, 84, 104),  rgb565(176, 140, 106), warm);
            uint16_t sc = blend565(rgb565(52, 56, 74),   rgb565(126, 96, 76), warm);
            uint16_t sm = blend565(rgb565(30, 32, 46),   rgb565(64, 46, 40), warm);
            uint16_t hi = blend565(rgb565(96, 104, 128), rgb565(204, 168, 128), warm);
            s_cob[ty][tx] = (cobble_lut_t){
                .base = (h & 3u) == 0 ? sb : ((h & 3u) == 1 ? sc : sa),
                .alt  = (h & 4u) ? sa : sb,
                .dark = sc,
                .seam = sm,
                .hi   = hi,
                .hash = (uint8_t)(h & 0xFFu),
                .moss = (uint8_t)(((h % 6u) == 0 || tx <= 2 || ty <= 2) ? 1 : 0),
            };
        }
    }
    for (int y = 0; y < LH; y++) {
        /* Quantized 6-band pixel-art dusk sky backdrop */
        uint8_t t = (uint8_t)(((y / 32) * 32) * 255 / LH);
        s_bg_row[y] = blend565(rgb565(58, 44, 52), rgb565(24, 24, 42), t);
        float dy = (float)y + 0.5f - (float)LC;
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0.0f) {
            s_cx0[y] = LW; s_cx1[y] = 0;
            s_vx0[y] = LW; s_vx1[y] = 0;
        } else {
            float dx = sqrtf(d2);
            int a = (int)floorf((float)LC - dx); if (a < 0) a = 0;
            int b = (int)ceilf((float)LC + dx);  if (b > LW) b = LW;
            s_cx0[y] = (uint16_t)a; s_cx1[y] = (uint16_t)b;
            float vd2 = 98.0f * 98.0f - dy * dy;
            if (vd2 <= 0.0f) {
                s_vx0[y] = (uint16_t)b; s_vx1[y] = (uint16_t)b;
            } else {
                float vdx = sqrtf(vd2);
                int va = (int)floorf((float)LC - vdx); if (va < a) va = a;
                int vb = (int)ceilf((float)LC + vdx);  if (vb > b) vb = b;
                s_vx0[y] = (uint16_t)va; s_vx1[y] = (uint16_t)vb;
            }
        }
    }
    s_lut_ready = true;
}

static uint16_t neon_rgb(uint8_t nc)
{
    switch (nc) {
    case 1: return rgb565(74, 238, 255);
    case 2: return rgb565(255, 104, 196);
    case 3: return rgb565(255, 188, 72);
    case 4: return rgb565(94, 236, 148);
    default: return 0;
    }
}

static int cmp_drw(const void *pa, const void *pb)
{
    const drw_item_t *a = (const drw_item_t *)pa;
    const drw_item_t *b = (const drw_item_t *)pb;
    if (a->depth < b->depth) return -1;
    if (a->depth > b->depth) return  1;
    return (int)a->kind - (int)b->kind;
}

void iso_draw_prepare(void)
{
    init_luts();
    s_nlist = 0;
    for (int ty = 0; ty < WORLD_H; ty++) {
        for (int tx = 0; tx < WORLD_W; tx++) {
            float sx, sy;
            world_iso_project((float)tx + 0.5f, (float)ty + 0.5f, G.world.cells[ty][tx].z,
                              G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
            if (sx < -40.0f || sx > (float)LW + 40.0f || sy < -72.0f || sy > (float)LH + 72.0f) continue;
            if (s_nlist < MAX_DRW) {
                float d = (float)tx + (float)ty + 0.50f + G.world.cells[ty][tx].z * 0.04f;
                s_list[s_nlist++] = (drw_item_t){d, DRW_TILE, (int16_t)tx, (int16_t)ty};
            }
        }
    }
    for (int i = 0; i < G.world.nbottles; i++) {
        const bottle_t *b = &G.world.bottles[i];
        float d = b->x + b->y + 0.35f + b->z * 0.14f;
        if (s_nlist < MAX_DRW) s_list[s_nlist++] = (drw_item_t){d, DRW_BOTTLE, (int16_t)i, 0};
    }
    for (int i = 0; i < CAT_COUNT; i++) {
        const cat_t *c = &G.cats[i];
        float d = c->x + c->y + 0.42f + c->z * 0.15f;
        if (s_nlist < MAX_DRW) s_list[s_nlist++] = (drw_item_t){d, DRW_CAT, (int16_t)i, 0};
    }
    if (s_nlist < MAX_DRW) {
        float d = G.drone_x + G.drone_y + 0.50f + G.drone_z * 0.15f;
        s_list[s_nlist++] = (drw_item_t){d, DRW_DRONE, 0, 0};
    }
    qsort(s_list, (size_t)s_nlist, sizeof(drw_item_t), cmp_drw);
}

/* ============================================================================
 * 1. HAND-PIXELLED TEXTURED ISOMETRIC ARCHITECTURE (ZERO SMOOTH 3DS GRADIENTS!)
 * ============================================================================ */
typedef enum {
    TEX_BRICK = 0,  /* Staggered Kowloon terracotta pixel bricks + mortar + moss */
    TEX_WOOD,       /* Slatted golden-oak wooden planks + dark seams + grain */
    TEX_METAL,      /* Stepped 3-tone Bayer-dithered retro metal panels + rust */
    TEX_BOX,        /* Kraft cardboard box panels + tape seam */
} iso_tex_t;

/* Blazing-fast ZERO-DIVISION pixel-art textured isometric face (pure bitshifts & masks!) */
static void draw_iso_face_tex(const band_t *B, int cx, int cy, int hw, int hh, int h_px,
                              bool is_right, iso_tex_t tex, const uint16_t pal[4])
{
    if (h_px <= 0 || hw <= 0) return;
    int top_min = cy;
    int bot_max = cy + hh + h_px;
    if (bot_max < B->y0 || top_min >= B->y1) return;
    int y0 = top_min < B->y0 ? B->y0 : top_min;
    int y1 = bot_max > B->y1 ? B->y1 : bot_max;
    int x_min = is_right ? cx : (cx - hw);
    int x_max = is_right ? (cx + hw) : cx;
    /* Precomputed metal shading bands outside loops (zero per-pixel division!) */
    int m1 = h_px >> 2;
    int m2 = h_px >> 1;
    int m3 = h_px - m1;
    int damp_y = h_px - 7;
    uint16_t p0 = pal[0], p1 = pal[1], p2 = pal[2], p3 = pal[3];

    for (int y = y0; y < y1; y++) {
        int xa, xb;
        int dy = y - cy;
        if (!is_right) {
            xa = (dy - h_px <= 0) ? x_min : (x_min + ((dy - h_px) << 1));
            xb = (dy >= hh)       ? x_max : (x_min + (dy << 1) + 1);
            if (xa < x_min) xa = x_min;
            if (xb > x_max + 1) xb = x_max + 1;
        } else {
            xa = (dy >= hh)       ? x_min : (x_max - (dy << 1));
            xb = (dy - h_px <= 0) ? x_max : (x_max - ((dy - h_px) << 1));
            if (xa < x_min) xa = x_min;
            if (xb > x_max) xb = x_max;
            xb++;
        }
        if (xa < 0) xa = 0;
        if (xb > LW) xb = LW;
        if (xa >= xb) continue;

        uint16_t *row = B->px + (y - B->y0) * LWP;
        int by = y & 1;

        if (tex == TEX_BRICK) {
            for (int x = xa; x < xb; x++) {
                int u = is_right ? (x - cx) : (x - x_min);
                int v = dy - (is_right ? ((hw - u) >> 1) : (u >> 1));
                if (u == 0 || u == hw || v <= 0 || v >= h_px - 1) {
                    row[x] = p0;
                } else {
                    int brow = v >> 2;
                    int bv   = v & 3;
                    int su   = u + ((brow & 1) << 2);
                    if (bv == 0 || (su & 7) == 0) {
                        row[x] = p0;
                    } else {
                        unsigned bh = (unsigned)((brow * 19 + (su >> 3) * 31) & 7u);
                        if (v > damp_y && ((x ^ y) & 1)) row[x] = p1;
                        else if (bv == 1 && (bh & 1u))   row[x] = p3;
                        else if (bh < 3u)                row[x] = p1;
                        else if (bh < 6u)                row[x] = p2;
                        else                             row[x] = p3;
                    }
                }
            }
        } else if (tex == TEX_WOOD) {
            for (int x = xa; x < xb; x++) {
                int u = is_right ? (x - cx) : (x - x_min);
                int v = dy - (is_right ? ((hw - u) >> 1) : (u >> 1));
                if (u == 0 || u == hw || v <= 0 || v >= h_px - 1 ||
                    u == 2 || u == hw - 2 || v == 2 || v == h_px - 3 || (v & 3) == 0) {
                    row[x] = p0;
                } else if (u == 1 || u == hw - 1 || v == 1 || v == h_px - 2) {
                    row[x] = p3;
                } else {
                    int g = ((u * 3 + (v >> 2) * 7) & 7);
                    row[x] = (g == 0) ? p1 : ((g == 4 && (v & 1)) ? p3 : p2);
                }
            }
        } else if (tex == TEX_METAL) {
            const uint8_t *brow_b = BAYER2[by];
            for (int x = xa; x < xb; x++) {
                int u = is_right ? (x - cx) : (x - x_min);
                int v = dy - (is_right ? ((hw - u) >> 1) : (u >> 1));
                if (u == 0 || u == hw || v <= 0 || v >= h_px - 1) {
                    row[x] = p0;
                } else if (v <= m1) {
                    row[x] = p3;
                } else if (v <= m2) {
                    row[x] = (brow_b[x & 1] < 2) ? p3 : p2;
                } else if (v <= m3) {
                    row[x] = p2;
                } else {
                    row[x] = (brow_b[x & 1] < 2) ? p2 : p1;
                }
            }
        } else {
            for (int x = xa; x < xb; x++) {
                int u = is_right ? (x - cx) : (x - x_min);
                int v = dy - (is_right ? ((hw - u) >> 1) : (u >> 1));
                if (u == 0 || u == hw || v <= 0 || v >= h_px - 1) row[x] = p0;
                else row[x] = (v <= 2) ? p3 : ((v >= h_px - 2) ? p1 : p2);
            }
        }
    }
}

/* Crisp pixel-art rounded cobblestone tile with mortar seams, Bayer dither warmth & pixel moss! */
static void draw_cobble_diamond(const band_t *B, int cx, int cy, int hw, int hh, int tx, int ty)
{
    const cobble_lut_t *L = &s_cob[ty][tx];
    gfx_iso_diamond(B, cx, cy, hw, hh, L->base, L->seam);

    int qx = hw >> 1, qy = hh >> 1;
    if (L->hash & 1u) gfx_iso_diamond(B, cx, cy - qy, qx, qy, L->alt, L->seam);
    else              gfx_iso_diamond(B, cx - qx, cy, qx, qy, L->alt, L->seam);
    if (L->hash & 4u) gfx_iso_diamond(B, cx + qx, cy, qx, qy, L->dark, L->seam);

    /* Crisp 1-px pixel mortar cross dividing each tile into 4 hand-crafted cobbles */
    gfx_line(B, cx - qx, cy - qy, cx + qx, cy + qy, L->seam);
    gfx_line(B, cx - qx, cy + qy, cx + qx, cy - qy, L->seam);

    /* Tiny crisp 2-px top-edge stone pixel glints (pixel-art stone bevels!) */
    if (L->hash & 2u) gfx_hspan(B, cy - qy - 1, cx - 2, cx + 1, L->hi);
    if (L->hash & 8u) gfx_hspan(B, cy + qy - 1, cx - 1, cx + 2, L->hi);

    /* Clustered 2-tone pixel emerald moss tufts */
    if (L->moss) {
        int mx = cx + ((L->hash & 1u) ? -qx + 2 : qx - 2);
        int my = cy + ((L->hash & 2u) ? -3 : 3);
        gfx_hspan(B, my,     mx - 2, mx + 2, rgb565(46, 108, 54));
        gfx_hspan(B, my - 1, mx - 1, mx + 1, rgb565(104, 178, 82));
        gfx_pset(B, mx, my - 2, rgb565(146, 212, 104));
    }
}

static void draw_potted_fern(const band_t *B, int px, int py)
{
    if (py + 4 < B->y0 || py - 14 >= B->y1) return;
    uint16_t ink    = rgb565(34, 22, 20);
    uint16_t pot_dk = rgb565(122, 58, 38);
    uint16_t pot_lt = rgb565(186, 98, 62);
    uint16_t f_dk   = rgb565(38, 102, 48);
    uint16_t f_md   = rgb565(74, 158, 66);
    uint16_t f_hi   = rgb565(142, 214, 98);

    gfx_fill_rect(B, px - 3, py - 4, 6, 5, ink);
    gfx_fill_rect(B, px - 2, py - 3, 4, 3, pot_lt);
    gfx_fill_rect(B, px,     py - 3, 2, 3, pot_dk);
    gfx_hspan(B, py - 4, px - 3, px + 3, pot_lt);

    /* Crisp pixel-art arching fern fronds */
    gfx_fill_tri(B, px, py - 5, px - 7, py - 9,  px - 2, py - 10, f_dk);
    gfx_fill_tri(B, px, py - 5, px + 7, py - 9,  px + 2, py - 10, f_dk);
    gfx_fill_tri(B, px, py - 5, px - 5, py - 10, px - 1, py - 8,  f_md);
    gfx_fill_tri(B, px, py - 5, px + 5, py - 10, px + 1, py - 8,  f_md);
    gfx_fill_tri(B, px, py - 5, px - 2, py - 13, px + 2, py - 12, f_md);
    gfx_pset(B, px - 5, py - 9,  f_hi);
    gfx_pset(B, px + 5, py - 9,  f_hi);
    gfx_pset(B, px,     py - 11, f_hi);
}

static void draw_paper_lantern(const band_t *B, int lx, int ly, uint8_t ncol)
{
    if (ly + 14 < B->y0 || ly - 10 >= B->y1) return;
    uint16_t core = (ncol == 2) ? rgb565(255, 178, 220) : rgb565(255, 228, 128);
    uint16_t rim  = (ncol == 2) ? rgb565(228, 76, 152)  : rgb565(242, 134, 42);
    uint16_t cap  = rgb565(48, 26, 20);

    if (ncol == 2) gfx_add_glow(B, lx, ly + 4, 15, 84, 30, 64);
    else           gfx_add_glow(B, lx, ly + 4, 17, 108, 66, 22);
    gfx_line(B, lx, ly - 3, lx, ly, cap);
    gfx_fill_oval(B, lx, ly + 4, 5, 6, cap);
    gfx_fill_oval(B, lx, ly + 4, 4, 5, rim);
    gfx_fill_oval(B, lx, ly + 4, 3, 4, core);
    gfx_hspan(B, ly + 2, lx - 3, lx + 4, rim);
    gfx_hspan(B, ly + 5, lx - 3, lx + 4, rim);
    gfx_fill_rect(B, lx - 1, ly + 2, 2, 3, rgb565(255, 252, 232));
    gfx_hspan(B, ly - 1, lx - 2, lx + 3, cap);
    gfx_hspan(B, ly + 9, lx - 2, lx + 3, cap);
}

static void draw_tile_3d(const band_t *B, int tx, int ty)
{
    const world_cell_t *c = &G.world.cells[ty][tx];
    float fsx, fsy;
    world_iso_project((float)tx + 0.5f, (float)ty + 0.5f, c->z, G.cam_x, G.cam_y, G.cam_z, &fsx, &fsy);
    int cx = (int)floorf(fsx + 0.5f);
    int cy = (int)floorf(fsy + 0.5f);
    const int hw = (int)ISO_HALF_W;
    const int hh = (int)ISO_HALF_H;
    int h_px = (int)floorf(c->z * ISO_Z_STEP + 0.5f);

    int top_y = cy - hh - 16;
    int bot_y = cy + hh + h_px + 20;
    if (bot_y < B->y0 || top_y >= B->y1) return;

    /* Crisp hand-pixelled 4-color palettes for left (lit) and right (shaded) isometric faces! */
    static const uint16_t P_BRICK_L[4] = {0x3924, 0x6A06, 0x9267, 0xB329}; /* Ink, dark rust, terracotta, sunlit brick */
    static const uint16_t P_BRICK_R[4] = {0x28C4, 0x5185, 0x71E6, 0x8A67};
    static const uint16_t P_WOOD_L[4]  = {0x3942, 0x6A24, 0x8AE6, 0xB3E8}; /* Ink, dark oak, honey oak, sunlit plank */
    static const uint16_t P_WOOD_R[4]  = {0x28E2, 0x5183, 0x6A04, 0x8AA5};
    static const uint16_t P_STEEL_L[4] = {0x2946, 0x5AAB, 0x7BCE, 0xA514}; /* Ink, dark steel, brushed grey, highlight */
    static const uint16_t P_STEEL_R[4] = {0x2105, 0x4228, 0x5AEB, 0x7BCE};
    static const uint16_t P_VEND_L[4]  = {0x2926, 0x630C, 0x8C51, 0xB596}; /* Warm retro Japanese cream-steel */
    static const uint16_t P_VEND_R[4]  = {0x20E5, 0x4A49, 0x6B4D, 0x8C51};
    static const uint16_t P_DUMP_L[4]  = {0x1945, 0x22A8, 0x33CA, 0x4CED}; /* Weathered teal dumpster */
    static const uint16_t P_DUMP_R[4]  = {0x1104, 0x1A06, 0x2A88, 0x3BA9};
    static const uint16_t P_BOX_L[4]   = {0x41A3, 0x7AE5, 0xA3C8, 0xCCE9}; /* Cozy kraft cardboard */
    static const uint16_t P_BOX_R[4]   = {0x3142, 0x6224, 0x8AE6, 0xABC7};

    switch ((tile_kind_t)c->kind) {
    case TILE_ALLEY:
        draw_cobble_diamond(B, cx, cy, hw, hh, tx, ty);
        return;

    case TILE_PUDDLE: {
        draw_cobble_diamond(B, cx, cy, hw, hh, tx, ty);
        uint16_t nc = neon_rgb(c->neon_col ? c->neon_col : 1);
        uint16_t warm_c = rgb565(255, 206, 112);
        uint16_t water  = blend565(rgb565(22, 32, 56), nc, 50);
        int ox = (((int)(G.t * 4.0f) + tx + ty) & 3) - 1;
        static const uint8_t PS[13] = {5, 9, 12, 14, 15, 16, 16, 16, 15, 14, 12, 9, 5};
        for (int dy = -6; dy <= 6; dy++) {
            int sp = PS[dy + 6];
            int jt = ((dy + tx) & 1) ? 1 : -1;
            gfx_hspan_alpha(B, cy + dy, cx - sp + jt, cx + sp + 1, water, 174);
        }
        gfx_hspan_alpha(B, cy - 3, cx - 7 + ox, cx + 5 + ox, blend565(nc, rgb565(255, 255, 255), 110), 205);
        gfx_hspan_alpha(B, cy - 1, cx - 10 - ox, cx + 2 - ox, warm_c, 170);
        gfx_hspan_alpha(B, cy + 1, cx - 4 + ox, cx + 9 + ox, nc, 190);
        gfx_hspan_alpha(B, cy + 3, cx - 6 - ox, cx + 3 - ox, blend565(warm_c, nc, 90), 155);
        return;
    }

    case TILE_RUG: {
        draw_cobble_diamond(B, cx, cy + 1, hw, hh, tx, ty);
        uint16_t rc = (c->neon_col == 2) ? rgb565(172, 62, 66)
                    : (c->neon_col == 3) ? rgb565(184, 114, 52) : rgb565(56, 128, 138);
        uint16_t cream = rgb565(234, 202, 144);
        uint16_t gold  = rgb565(218, 164, 84);
        uint16_t dark  = rgb565(74, 28, 34);
        gfx_iso_diamond(B, cx, cy, hw - 2, hh - 1, cream, dark);
        gfx_iso_diamond(B, cx, cy, hw - 5, hh - 2, rc, gold);
        gfx_iso_diamond(B, cx, cy, hw - 10, hh - 5, cream, rc);
        gfx_iso_diamond(B, cx, cy, hw - 15, hh - 7, gold, dark);
        gfx_pset(B, cx, cy, rgb565(72, 174, 178));
        return;
    }

    case TILE_CRATE:
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_WOOD, P_WOOD_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_WOOD, P_WOOD_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(166, 114, 62), rgb565(64, 38, 20));
        /* Crisp pixel wooden top plank lines & bevel */
        gfx_line(B, cx - hw + 4, cy, cx, cy + hh - 2, rgb565(204, 150, 88));
        gfx_line(B, cx - hw + 8, cy - 4, cx + 8, cy + 4, rgb565(96, 60, 30));
        gfx_line(B, cx - 8, cy - 4, cx + hw - 8, cy + 4, rgb565(96, 60, 30));
        gfx_line(B, cx - hw + 4, cy + 5, cx - 3, cy + hh + h_px - 4, rgb565(78, 46, 22));
        if (c->deco & 1) draw_potted_fern(B, cx, cy - hh + 5);
        return;

    case TILE_DUMPSTER:
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_METAL, P_DUMP_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_METAL, P_DUMP_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(66, 114, 102), rgb565(32, 54, 50));
        gfx_line(B, cx - hw + 5, cy, cx + hw - 5, cy, rgb565(38, 68, 62));
        return;

    case TILE_AC_UNIT: {
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_METAL, P_STEEL_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_METAL, P_STEEL_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(146, 148, 152), rgb565(46, 48, 56));
        int fx = cx + 11, fy = cy + 16;
        gfx_fill_circle(B, fx, fy, 7, rgb565(34, 36, 44));
        gfx_fill_circle(B, fx, fy, 6, rgb565(22, 24, 32));
        if (((int)(G.t * 10.0f) & 1) != 0) {
            gfx_line(B, fx - 4, fy, fx + 4, fy, rgb565(126, 134, 144));
            gfx_line(B, fx, fy - 4, fx, fy + 4, rgb565(126, 134, 144));
        } else {
            gfx_line(B, fx - 3, fy - 3, fx + 3, fy + 3, rgb565(126, 134, 144));
            gfx_line(B, fx - 3, fy + 3, fx + 3, fy - 3, rgb565(126, 134, 144));
        }
        for (int s = 0; s < 4; s++) {
            gfx_line(B, cx - 18, cy + 10 + s * 4, cx - 6, cy + 16 + s * 4, rgb565(56, 58, 68));
        }
        gfx_pset(B, cx - 10, cy + 9, ((int)(G.t * 2.0f) & 1) ? rgb565(84, 252, 148) : rgb565(34, 108, 62));
        return;
    }

    case TILE_VENDING: {
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_METAL, P_VEND_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_METAL, P_VEND_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(156, 148, 142), rgb565(48, 42, 46));
        int vx = cx - 19, vy = cy + 5;
        gfx_fill_rect(B, vx - 1, vy - 1, 17, 25, rgb565(42, 36, 44));
        gfx_fill_rect(B, vx, vy, 15, 16, rgb565(184, 246, 255));
        gfx_fill_rect(B, vx, vy, 15, 2,  rgb565(232, 76, 88));
        gfx_fill_rect(B, vx + 1,  vy + 4, 3, 2, rgb565(242, 82, 92));
        gfx_fill_rect(B, vx + 6,  vy + 4, 3, 2, rgb565(255, 198, 68));
        gfx_fill_rect(B, vx + 11, vy + 4, 3, 2, rgb565(74, 224, 136));
        gfx_fill_rect(B, vx + 1,  vy + 8, 3, 2, rgb565(68, 194, 255));
        gfx_fill_rect(B, vx + 6,  vy + 8, 3, 2, rgb565(255, 128, 184));
        gfx_fill_rect(B, vx + 11, vy + 8, 3, 2, rgb565(255, 218, 92));
        gfx_fill_rect(B, vx + 1,  vy + 12, 3, 2, rgb565(92, 236, 128));
        gfx_fill_rect(B, vx + 6,  vy + 12, 3, 2, rgb565(242, 118, 72));
        gfx_fill_rect(B, vx + 11, vy + 12, 3, 2, rgb565(82, 216, 255));
        gfx_fill_rect(B, vx + 2, vy + 18, 11, 4, rgb565(28, 32, 42));
        gfx_fill_rect(B, cx + 6, cy + 16, 9, 6, rgb565(222, 112, 68));
        gfx_add_glow(B, vx + 7, vy + 9, 18, 52, 82, 92);
        draw_paper_lantern(B, cx + 19, cy + 6, 3);
        return;
    }

    case TILE_AWNING:
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_BRICK, P_BRICK_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_BRICK, P_BRICK_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(122, 118, 128), rgb565(56, 44, 44));
        for (int k = -hw + 4; k < hw - 3; k += 4) {
            int span_y = (hh * (hw - abs(k))) / hw;
            uint16_t rib = ((k >> 2) & 1) ? rgb565(154, 88, 58) : rgb565(88, 90, 108);
            gfx_line(B, cx + k, cy - span_y + 1, cx + k, cy + span_y - 1, rib);
        }
        gfx_hspan(B, cy - 3, cx - 9, cx - 4, rgb565(88, 152, 72));
        for (int b = 0; b < 3; b++) {
            int bx = cx - hw + 6 + b * 14;
            int by = cy + hh - abs(bx - cx) * hh / hw + 3;
            gfx_pset(B, bx, by, rgb565(255, 244, 174));
            gfx_add_glow(B, bx, by, 5, 62, 42, 14);
        }
        draw_paper_lantern(B, cx + 10, cy + hh + 3, c->neon_col ? c->neon_col : 3);
        return;

    case TILE_PIPE:
        draw_cobble_diamond(B, cx, cy + h_px, hw, hh, tx, ty);
        gfx_fill_rect(B, cx - 2, cy + 5, 4, h_px - 3, rgb565(68, 72, 86));
        gfx_fill_rect(B, cx - 1, cy + 5, 1, h_px - 3, rgb565(122, 126, 140));
        draw_iso_face_tex(B, cx, cy, hw - 4, hh - 2, 7, false, TEX_BOX, P_BOX_L);
        draw_iso_face_tex(B, cx, cy, hw - 4, hh - 2, 7, true,  TEX_BOX, P_BOX_R);
        gfx_iso_diamond(B, cx, cy, hw - 4, hh - 2, rgb565(192, 154, 104), rgb565(68, 46, 28));
        gfx_line(B, cx - 6, cy - 3, cx + 6, cy + 3, rgb565(84, 60, 42));
        return;

    case TILE_ROOF:
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_BRICK, P_BRICK_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_BRICK, P_BRICK_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(90, 90, 106), rgb565(46, 42, 52));
        if (c->neon_col) {
            uint16_t nc = neon_rgb(c->neon_col);
            gfx_line(B, cx - hw + 1, cy + 1, cx, cy + hh + 1, nc);
            gfx_line(B, cx, cy + hh + 1, cx + hw - 1, cy + 1, nc);
        }
        return;

    case TILE_SLEEP_BOX:
        if (c->z > 0.5f) {
            draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_BRICK, P_BRICK_L);
            draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_BRICK, P_BRICK_R);
            gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(92, 92, 108), rgb565(46, 42, 52));
        } else {
            draw_cobble_diamond(B, cx, cy + 2, hw, hh, tx, ty);
        }
        draw_iso_face_tex(B, cx, cy - 2, hw - 6, hh - 3, 7, false, TEX_BOX, P_BOX_L);
        draw_iso_face_tex(B, cx, cy - 2, hw - 6, hh - 3, 7, true,  TEX_BOX, P_BOX_R);
        gfx_iso_diamond(B, cx, cy - 2, hw - 6, hh - 3, rgb565(208, 158, 100), rgb565(78, 52, 28));
        gfx_fill_oval(B, cx, cy - 2, 12, 6, rgb565(234, 128, 84));
        gfx_fill_oval(B, cx - 1, cy - 3, 8, 3, rgb565(252, 174, 116));
        return;

    case TILE_WALL: {
        if (tx == WORLD_W - 1 || ty == WORLD_H - 1) {
            h_px = 7;
            cy += (int)(c->z * ISO_Z_STEP) - h_px;
        }
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, false, TEX_BRICK, P_BRICK_L);
        draw_iso_face_tex(B, cx, cy, hw, hh, h_px, true,  TEX_BRICK, P_BRICK_R);
        gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(78, 70, 82), rgb565(42, 34, 42));
        if (h_px > 20) {
            if ((c->deco & 1) && !c->neon_col) {
                int wx = (ty == 0) ? (cx + 6) : (cx - 15);
                int wy = cy + 18;
                gfx_fill_rect(B, wx - 1, wy - 1, 10, 12, rgb565(38, 24, 24));
                gfx_fill_rect(B, wx, wy, 8, 10, ((tx + ty) & 1) ? rgb565(232, 178, 96) : rgb565(64, 88, 108));
                gfx_line(B, wx + 4, wy, wx + 4, wy + 9, rgb565(44, 30, 28));
                gfx_hspan(B, wy + 5, wx, wx + 8, rgb565(44, 30, 28));
            }
            if (c->neon_col) {
                uint16_t nc = neon_rgb(c->neon_col);
                bool pulse = ((int)(G.t * 2.4f + (float)tx) & 7) != 0;
                int sx = (ty == 0) ? (cx + 6) : (cx - 14);
                int sy = cy + 14;
                if (c->neon_col == 1 && (tx == 8 || ty == 5)) {
                    uint16_t ccol = pulse ? rgb565(88, 246, 255) : rgb565(48, 152, 176);
                    gfx_line(B, sx + 1, sy, sx + 2, sy + 4, ccol);
                    gfx_line(B, sx + 7, sy, sx + 6, sy + 4, ccol);
                    gfx_ring(B, sx + 4, sy + 5, 3, ccol);
                    gfx_pset(B, sx + 3, sy + 5, rgb565(255, 255, 255));
                    gfx_pset(B, sx + 5, sy + 5, rgb565(255, 255, 255));
                    gfx_fill_rect(B, sx + 2, sy + 9, 5, 5, ccol);
                    gfx_line(B, sx + 7, sy + 13, sx + 9, sy + 9, ccol);
                    if (pulse) gfx_add_glow(B, sx + 4, sy + 8, 15, 24, 88, 108);
                } else {
                    gfx_fill_rect(B, sx - 2, sy - 2, 11, 26, rgb565(34, 20, 32));
                    gfx_fill_rect(B, sx - 1, sy - 1, 9, 24, pulse ? nc : mul565(nc, 165));
                    gfx_fill_rect(B, sx + 1, sy + 1, 5, 20, rgb565(255, 232, 246));
                    gfx_hspan(B, sy + 4,  sx + 2, sx + 6, nc);
                    gfx_hspan(B, sy + 8,  sx + 2, sx + 5, nc);
                    gfx_hspan(B, sy + 13, sx + 2, sx + 6, nc);
                    gfx_hspan(B, sy + 17, sx + 2, sx + 6, nc);
                    if (pulse) {
                        uint8_t r8 = (c->neon_col == 2) ? 102 : (c->neon_col == 3 ? 100 : 26);
                        uint8_t g8 = (c->neon_col == 1) ? 88  : (c->neon_col == 3 ? 68  : 34);
                        uint8_t b8 = (c->neon_col == 1) ? 108 : (c->neon_col == 2 ? 90  : 22);
                        gfx_add_glow(B, sx + 3, sy + 11, 18, r8, g8, b8);
                    }
                }
            }
        }
        return;
    }
    }
}

static void draw_bottle_3d(const band_t *B, const bottle_t *b)
{
    float sx, sy;
    world_iso_project(b->x, b->y, b->z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
    int bx = (int)floorf(sx + 0.5f);
    int by = (int)floorf(sy + 0.5f);
    if (by + 10 < B->y0 || by - 16 >= B->y1) return;

    float fz = world_height_at(&G.world, b->x, b->y);
    float shx, shy;
    world_iso_project(b->x, b->y, fz, G.cam_x, G.cam_y, G.cam_z, &shx, &shy);
    gfx_shade_oval(B, (int)shx, (int)shy, 5, 2, 108);

    uint16_t col = (b->color == 0) ? rgb565(74, 226, 255)
                 : (b->color == 1) ? rgb565(252, 98, 174)
                 : (b->color == 2) ? rgb565(255, 192, 68) : rgb565(104, 238, 132);
    uint16_t dk = mul565(col, 156);

    if (b->knocked) {
        float cs = cosf(b->spin), sn = sinf(b->spin);
        gfx_capsule_outlined(B, sx - cs * 3.8f, sy - 2.5f - sn * 2.2f,
                             sx + cs * 3.8f, sy - 2.5f + sn * 2.2f, 2.3f, 2.3f, col, rgb565(34, 24, 30));
    } else {
        gfx_fill_rect(B, bx - 4, by - 10, 8, 10, rgb565(36, 26, 30));
        gfx_fill_rect(B, bx - 3, by - 9, 6, 8, col);
        gfx_fill_rect(B, bx,     by - 9, 3, 8, dk);
        gfx_hspan(B, by - 9, bx - 3, bx + 3, rgb565(242, 246, 252));
        gfx_fill_rect(B, bx - 2, by - 7, 1, 4, rgb565(255, 255, 255));
    }
}

/* ============================================================================
 * 2. STUDIO-GRADE HD-2D PIXEL-ART ANIME CAT SPRITE CANVAS (56x50 DRAM + 1-PX OUTER INK!)
 * Zero internal 3DS balloon/capsule outlines: draws whole articulated cat cleanly,
 * then wraps ONE crisp pixel-art outer ink silhouette & blits with 20-color LUT!
 * ============================================================================ */
#define CW 56
#define CH 50
#define CAX 28
#define CAY 36

enum {
    T_NONE = 0,
    T_INK,
    T_DARK,
    T_BASE,
    T_HI,
    T_ACCENT,
    T_PATCH2,
    T_BELLY,
    T_EAR_IN,
    T_EYE_DK,
    T_EYE,
    T_EYE_HI,
    T_WHITE,
    T_NOSE,
    T_BLUSH,
    T_MOUTH,
    T_SMILE,
    T_PACK_DK,
    T_PACK_HI,
    T_PACK_SCR,
    T_COUNT
};

static uint8_t s_cat[CH][CW];

static inline void cp(int x, int y, uint8_t tok)
{
    if ((unsigned)x < CW && (unsigned)y < CH) s_cat[y][x] = tok;
}

static void chspan(int y, int x0, int x1, uint8_t tok)
{
    if ((unsigned)y >= CH) return;
    if (x0 < 0) x0 = 0;
    if (x1 > CW) x1 = CW;
    for (int x = x0; x < x1; x++) s_cat[y][x] = tok;
}

static void crect(int x, int y, int w, int h, uint8_t tok)
{
    for (int py = y; py < y + h; py++) chspan(py, x, x + w, tok);
}

static void coval(int cx, int cy, int rx, int ry, uint8_t tok)
{
    if (rx <= 0 || ry <= 0) { cp(cx, cy, tok); return; }
    int y0 = cy - ry < 0 ? 0 : cy - ry;
    int y1 = cy + ry >= CH ? CH - 1 : cy + ry;
    float iry = 1.0f / (float)ry;
    for (int py = y0; py <= y1; py++) {
        float ny = (float)(py - cy) * iry;
        float t = 1.0f - ny * ny;
        if (t < 0.0f) continue;
        int dx = (int)(sqrtf(t) * (float)rx + 0.45f);
        chspan(py, cx - dx, cx + dx + 1, tok);
    }
}

static void ctri(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t tok)
{
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 > y2) { int t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y0 == y2) return;
    for (int y = y0; y <= y2; y++) {
        int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb = (y < y1)
               ? (y1 != y0 ? x0 + (x1 - x0) * (y - y0) / (y1 - y0) : x1)
               : (y2 != y1 ? x1 + (x2 - x1) * (y - y1) / (y2 - y1) : x1);
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        chspan(y, xa, xb + 1, tok);
    }
}

/* Crisp integer thick pixel-art limb/tail segment into scratch canvas (no floats!) */
static void cseg(int x0, int y0, int x1, int y1, int r, uint8_t tok)
{
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int steps = dx > dy ? dx : dy;
    if (steps < 1) { coval(x0, y0, r, r, tok); return; }
    for (int i = 0; i <= steps; i++) {
        int x = x0 + (x1 - x0) * i / steps;
        int y = y0 + (y1 - y0) * i / steps;
        coval(x, y, r, r, tok);
    }
}

/* Apply ONE crisp 1-px outer-only pixel-art anime silhouette ink pass! */
static void coutline(void)
{
    for (int y = 1; y < CH - 1; y++) {
        uint8_t *cur = s_cat[y];
        const uint8_t *up = s_cat[y - 1];
        const uint8_t *dn = s_cat[y + 1];
        for (int x = 1; x < CW - 1; x++) {
            if (cur[x]) continue;
            if ((up[x] | dn[x] | cur[x - 1] | cur[x + 1]) > T_INK) {
                cur[x] = T_INK;
            }
        }
    }
}

static void build_cat_lut(cat_coat_t coat, bool cmd_active, uint16_t lut[T_COUNT])
{
    lut[T_NONE]     = 0;
    lut[T_WHITE]    = rgb565(255, 255, 255);
    lut[T_MOUTH]    = rgb565(246, 118, 138);
    lut[T_PACK_DK]  = rgb565(56, 68, 86);
    lut[T_PACK_HI]  = rgb565(118, 138, 162);
    lut[T_PACK_SCR] = cmd_active ? rgb565(98, 255, 188) : rgb565(64, 242, 255);

    switch (coat) {
    case CAT_COAT_GINGER:
        lut[T_INK]    = rgb565(52, 24, 14);
        lut[T_DARK]   = rgb565(184, 86, 28);
        lut[T_BASE]   = rgb565(246, 148, 56);
        lut[T_HI]     = rgb565(255, 204, 118);
        lut[T_ACCENT] = rgb565(146, 54, 18);
        lut[T_PATCH2] = rgb565(126, 44, 14);
        lut[T_BELLY]  = rgb565(255, 240, 208);
        lut[T_EAR_IN] = rgb565(252, 164, 166);
        lut[T_EYE_DK] = rgb565(22, 120, 50);
        lut[T_EYE]    = rgb565(76, 218, 90);
        lut[T_EYE_HI] = rgb565(172, 254, 150);
        lut[T_NOSE]   = rgb565(244, 124, 134);
        lut[T_BLUSH]  = rgb565(252, 152, 148);
        break;
    case CAT_COAT_CALICO:
        lut[T_INK]    = rgb565(44, 30, 36);
        lut[T_DARK]   = rgb565(204, 192, 184);
        lut[T_BASE]   = rgb565(250, 244, 236);
        lut[T_HI]     = rgb565(255, 255, 252);
        lut[T_ACCENT] = rgb565(238, 128, 46);
        lut[T_PATCH2] = rgb565(56, 48, 56);
        lut[T_BELLY]  = rgb565(255, 250, 244);
        lut[T_EAR_IN] = rgb565(252, 166, 174);
        lut[T_EYE_DK] = rgb565(44, 118, 38);
        lut[T_EYE]    = rgb565(124, 214, 72);
        lut[T_EYE_HI] = rgb565(198, 248, 122);
        lut[T_NOSE]   = rgb565(246, 136, 150);
        lut[T_BLUSH]  = rgb565(254, 158, 174);
        break;
    case CAT_COAT_TUXEDO:
        lut[T_INK]    = rgb565(16, 18, 30);
        lut[T_DARK]   = rgb565(38, 42, 58);
        lut[T_BASE]   = rgb565(62, 68, 88);
        lut[T_HI]     = rgb565(102, 110, 136);
        lut[T_ACCENT] = rgb565(30, 34, 48);
        lut[T_PATCH2] = rgb565(24, 26, 40);
        lut[T_BELLY]  = rgb565(248, 250, 255);
        lut[T_EAR_IN] = rgb565(204, 138, 156);
        lut[T_EYE_DK] = rgb565(20, 128, 68);
        lut[T_EYE]    = rgb565(68, 232, 122);
        lut[T_EYE_HI] = rgb565(162, 252, 194);
        lut[T_NOSE]   = rgb565(238, 144, 162);
        lut[T_BLUSH]  = rgb565(244, 152, 172);
        break;
    case CAT_COAT_BLUE:
        lut[T_INK]    = rgb565(32, 40, 56);
        lut[T_DARK]   = rgb565(104, 118, 142);
        lut[T_BASE]   = rgb565(152, 168, 192);
        lut[T_HI]     = rgb565(204, 218, 238);
        lut[T_ACCENT] = rgb565(116, 130, 154);
        lut[T_PATCH2] = rgb565(94, 108, 132);
        lut[T_BELLY]  = rgb565(216, 226, 242);
        lut[T_EAR_IN] = rgb565(224, 166, 178);
        lut[T_EYE_DK] = rgb565(168, 102, 22);
        lut[T_EYE]    = rgb565(248, 186, 48);
        lut[T_EYE_HI] = rgb565(255, 234, 128);
        lut[T_NOSE]   = rgb565(112, 114, 134);
        lut[T_BLUSH]  = rgb565(240, 160, 172);
        break;
    case CAT_COAT_SIAMESE:
    default:
        lut[T_INK]    = rgb565(44, 28, 22);
        lut[T_DARK]   = rgb565(196, 172, 140);
        lut[T_BASE]   = rgb565(244, 228, 198);
        lut[T_HI]     = rgb565(255, 246, 226);
        lut[T_ACCENT] = rgb565(88, 60, 46);
        lut[T_PATCH2] = rgb565(64, 42, 34);
        lut[T_BELLY]  = rgb565(252, 240, 218);
        lut[T_EAR_IN] = rgb565(172, 124, 114);
        lut[T_EYE_DK] = rgb565(24, 94, 192);
        lut[T_EYE]    = rgb565(68, 184, 255);
        lut[T_EYE_HI] = rgb565(168, 236, 255);
        lut[T_NOSE]   = rgb565(58, 38, 30);
        lut[T_BLUSH]  = rgb565(246, 162, 156);
        break;
    }
    lut[T_SMILE] = blend565(lut[T_INK], lut[T_DARK], 75);
}

static inline void proj3(v3_t v, float *sx, float *sy)
{
    world_iso_project(v.x, v.y, v.z, G.cam_x, G.cam_y, G.cam_z, sx, sy);
}

/* Draw ONE cohesive, round, hand-pixelled-look HD-2D anime cat sprite driven by 3D feline kinematics! */
static void draw_cat_3d(const band_t *B, const cat_t *c)
{
    const cat_pose_t *p = &c->pose;
    float ox_f, oy_f;
    proj3((v3_t){c->x, c->y, c->z}, &ox_f, &oy_f);
    int ox = (int)floorf(ox_f + 0.5f);
    int oy = (int)floorf(oy_f + 0.5f);
    if (oy + 16 < B->y0 || oy - 48 >= B->y1) return;

    /* 1. Grounded contact shadow on surface below cat */
    float floor_z = world_height_at(&G.world, c->x, c->y);
    float air_h = fmaxf(0.0f, c->z - floor_z);
    float shx, shy;
    world_iso_project(c->x, c->y, floor_z, G.cam_x, G.cam_y, G.cam_z, &shx, &shy);
    float sh_s = fmaxf(0.45f, 1.0f - air_h * 0.24f);
    gfx_shade_oval(B, (int)shx, (int)shy + 1, (int)(15.0f * sh_s), (int)(7.0f * sh_s), (uint8_t)(108.0f * sh_s));

    /* Clear 56x50 L1-DRAM pixel-art sprite canvas */
    memset(s_cat, 0, sizeof(s_cat));

    /* Helper converting projected screen coord -> local sprite canvas coord */
    #define LX(sx) (CAX + (int)floorf((sx) - ox_f + 0.5f))
    #define LY(sy) (CAY + (int)floorf((sy) - oy_f + 0.5f))

    float pel_x, pel_y, mid_x, mid_y, ch_x, ch_y, hd_x, hd_y, ns_x, ns_y;
    proj3(p->pelvis,    &pel_x, &pel_y);
    proj3(p->mid_spine, &mid_x, &mid_y);
    proj3(p->chest,     &ch_x,  &ch_y);
    proj3(p->head,      &hd_x,  &hd_y);
    proj3(p->nose,      &ns_x,  &ns_y);

    bool stretched = (c->act == CAT_ACT_STRETCH || c->act == CAT_ACT_JUMP);
    if (!p->curled && !stretched) {
        /* Plump round compact anime kitten proportions */
        pel_x = mid_x + (pel_x - mid_x) * 0.58f;
        pel_y = mid_y + (pel_y - mid_y) * 0.65f;
        ch_x  = mid_x + (ch_x  - mid_x) * 0.58f;
        ch_y  = mid_y + (ch_y  - mid_y) * 0.65f;
        hd_x  = ch_x  + (hd_x  - ch_x)  * 0.50f;
        hd_y  = ch_y  + (hd_y  - ch_y)  * 0.68f - 1.5f;
    }

    int px_l = LX(pel_x), py_l = LY(pel_y);
    int mx_l = LX(mid_x), my_l = LY(mid_y);
    int cx_l = LX(ch_x),  cy_l = LY(ch_y);
    int hx_l = LX(hd_x),  hy_l = LY(hd_y) - 1;

    int lt_x[4], lt_y[4], lm_x[4], lm_y[4], lp_x[4], lp_y[4];
    float leg_d[4];
    for (int i = 0; i < 4; i++) {
        float x0, y0, x1, y1, x2, y2;
        proj3(p->leg_top[i], &x0, &y0);
        proj3(p->leg_mid[i], &x1, &y1);
        proj3(p->leg_paw[i], &x2, &y2);
        if (!p->curled && !stretched) {
            x0 = mid_x + (x0 - mid_x) * 0.62f;
            x1 = mid_x + (x1 - mid_x) * 0.68f;
            x2 = mid_x + (x2 - mid_x) * 0.72f;
        }
        lt_x[i] = LX(x0); lt_y[i] = LY(y0);
        lm_x[i] = LX(x1); lm_y[i] = LY(y1);
        lp_x[i] = LX(x2); lp_y[i] = LY(y2);
        leg_d[i] = p->leg_paw[i].x + p->leg_paw[i].y;
    }

    int tx[5], ty[5];
    float tail_d = 0.0f;
    for (int i = 0; i < 5; i++) {
        float fx, fy;
        proj3(p->tail[i], &fx, &fy);
        tx[i] = LX(fx); ty[i] = LY(fy);
        tail_d += p->tail[i].x + p->tail[i].y;
    }
    tail_d *= 0.2f;
    int tdx = px_l - tx[0], tdy = py_l - ty[0];
    for (int i = 0; i < 5; i++) { tx[i] += tdx; ty[i] += tdy; }

    float body_d = p->mid_spine.x + p->mid_spine.y;
    bool plush = (c->coat == CAT_COAT_BLUE || c->coat == CAT_COAT_CALICO);

    #define DRAW_CANVAS_TAIL() do { \
        for (int ti = 0; ti < 4; ti++) { \
            uint8_t tc = T_BASE; \
            if (c->coat == CAT_COAT_GINGER)       tc = (ti == 3) ? T_BELLY : ((ti & 1) ? T_ACCENT : T_BASE); \
            else if (c->coat == CAT_COAT_SIAMESE) tc = (ti >= 1) ? T_ACCENT : T_BASE; \
            else if (c->coat == CAT_COAT_CALICO)  tc = (ti == 1) ? T_ACCENT : (ti >= 2 ? T_PATCH2 : T_BASE); \
            cseg(tx[ti], ty[ti], tx[ti + 1], ty[ti + 1], (ti < 2 || plush) ? 2 : 2, tc); \
        } \
        if (c->coat == CAT_COAT_GINGER) coval(tx[4], ty[4], 2, 2, T_BELLY); \
    } while (0)

    #define DRAW_CANVAS_LEG(li, is_far) do { \
        uint8_t lc = (is_far) ? T_DARK : T_BASE; \
        uint8_t pc = (c->coat == CAT_COAT_TUXEDO || c->coat == CAT_COAT_GINGER || c->coat == CAT_COAT_CALICO) \
                   ? T_BELLY : (c->coat == CAT_COAT_SIAMESE ? T_ACCENT : lc); \
        cseg(lt_x[li], lt_y[li], lm_x[li], lm_y[li], 2, lc); \
        cseg(lm_x[li], lm_y[li], lp_x[li], lp_y[li], 2, lc); \
        coval(lp_x[li], lp_y[li], 2, 2, pc); \
    } while (0)

    /* 2. Far-side tail & far-side legs */
    if (tail_d < body_d) DRAW_CANVAS_TAIL();
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] < body_d) DRAW_CANVAS_LEG(i, true);
        }
    }

    /* 3. ROUND, PLUSH, SEAMLESS PIXEL-ART CAT BODY (ZERO interior outline cuts!) */
    if (p->curled) {
        coval(mx_l, my_l,     12, 9, T_DARK);
        coval(mx_l, my_l - 1, 11, 8, T_BASE);
        coval(mx_l, my_l - 3,  8, 4, T_HI);
    } else if (stretched) {
        cseg(px_l, py_l, mx_l, my_l, 6, T_DARK);
        cseg(mx_l, my_l, cx_l, cy_l, 6, T_DARK);
        cseg(px_l, py_l - 1, mx_l, my_l - 1, 5, T_BASE);
        cseg(mx_l, my_l - 1, cx_l, cy_l - 1, 5, T_BASE);
        cseg(px_l, py_l - 3, mx_l, my_l - 3, 2, T_HI);
    } else {
        int r = plush ? 9 : 8;
        coval(px_l, py_l,     r - 1, r - 2, T_DARK);
        coval(mx_l, my_l,     r,     r - 1, T_DARK);
        coval(cx_l, cy_l,     r - 1, r - 2, T_DARK);
        coval(px_l, py_l - 1, r - 1, r - 2, T_BASE);
        coval(mx_l, my_l - 1, r,     r - 2, T_BASE);
        coval(cx_l, cy_l - 1, r - 1, r - 2, T_BASE);
        coval(mx_l, my_l - 4, r - 3, 3,     T_HI);
    }

    /* Coat markings & Rusty's Stray Mini B-12 Backpack (clean pixel art inside silhouette!) */
    int pack_screen_x = -1, pack_screen_y = -1;
    if (c->coat == CAT_COAT_GINGER) {
        coval(cx_l, cy_l + 3, 5, 3, T_BELLY);
        crect((px_l + mx_l) / 2 - 1, (py_l + my_l) / 2 - 5, 2, 5, T_ACCENT);
        crect(mx_l - 1, my_l - 5, 2, 5, T_ACCENT);
        crect(px_l - 1, py_l - 4, 2, 4, T_ACCENT);

        int bx = (mx_l + cx_l) / 2;
        int by = (my_l + cy_l) / 2 - 5;
        crect(bx - 1, by + 2, 2, 8, T_PACK_DK);
        coval(bx, by, 4, 3, T_PACK_DK);
        chspan(by - 2, bx - 2, bx + 3, T_PACK_HI);
        crect(bx - 2, by - 1, 4, 2, T_PACK_SCR);
        cp(bx - 2, by - 1, T_WHITE);
        pack_screen_x = ox + (bx - CAX);
        pack_screen_y = oy + (by - CAY);
    } else if (c->coat == CAT_COAT_CALICO) {
        coval(px_l, py_l - 2, 5, 4, T_ACCENT);
        coval(mx_l + 1, my_l - 2, 4, 3, T_PATCH2);
        coval(cx_l, cy_l + 2, 5, 3, T_BELLY);
    } else if (c->coat == CAT_COAT_TUXEDO || c->coat == CAT_COAT_BLUE) {
        coval(cx_l, cy_l + 2, 5, 3, T_BELLY);
    }

    /* 4. Near-side legs & near-side tail */
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] >= body_d) DRAW_CANVAS_LEG(i, false);
        }
    }
    if (tail_d >= body_d) DRAW_CANVAS_TAIL();

    /* 5. BIG, ULTRA-ROUND MOCHI ANIME CAT HEAD (Seamless Ears + Plump Cheeks + Glossy 4x4 Eyes!) */
    int hrx = plush ? 10 : 10;
    int hry = 9;
    float face_cam = (p->nose.x - p->head.x) + (p->nose.y - p->head.y);
    float fx_s = ns_x - hd_x;
    if (fx_s < -4.0f) fx_s = -4.0f; else if (fx_s > 4.0f) fx_s = 4.0f;
    float fy_s = (ns_y - hd_y) * 0.35f;
    if (fy_s < -1.2f) fy_s = -1.2f; else if (fy_s > 1.8f) fy_s = 1.8f;

    /* Subtle dark fur chin-drop shadow onto chest (separates head from body softly like pixel art!) */
    coval(hx_l, hy_l + 6, hrx - 2, 3, T_DARK);

    /* Broad cute cat ears seamlessly merged into round head (NO dark cut line!) */
    int tw = (int)(c->ear_twitch * 1.2f);
    int elx_t = hx_l - 8 + tw;
    int ely_t = hy_l - 12 - (c->meow_t > 0.0f ? 1 : 0);
    int erx_t = hx_l + 8 + tw;
    int ery_t = hy_l - 12 - (c->meow_t > 0.0f ? 1 : 0);
    uint8_t lear = (c->coat == CAT_COAT_SIAMESE || c->coat == CAT_COAT_CALICO) ? T_ACCENT : T_BASE;
    uint8_t rear = (c->coat == CAT_COAT_SIAMESE) ? T_ACCENT
                 : (c->coat == CAT_COAT_CALICO ? T_PATCH2 : T_BASE);

    ctri(hx_l - 9, hy_l - 2, hx_l - 2, hy_l - 7, elx_t, ely_t, lear);
    ctri(hx_l + 2, hy_l - 7, hx_l + 9, hy_l - 2, erx_t, ery_t, rear);

    /* Super-round mochi head + soft lower cheek fluff! */
    coval(hx_l, hy_l,     hrx,     hry,     T_DARK);
    coval(hx_l, hy_l + 2, hrx + 1, hry - 4, T_DARK);
    coval(hx_l, hy_l - 1, hrx,     hry - 1, T_BASE);
    coval(hx_l, hy_l + 1, hrx + 1, hry - 4, T_BASE);
    coval(hx_l, hy_l - 4, hrx - 4, 3,       T_HI);

    bool face_visible = (face_cam > -0.09f) || p->curled;
    if (face_visible) {
        ctri(hx_l - 7, hy_l - 4, hx_l - 4, hy_l - 6, elx_t + 1, ely_t + 3, T_EAR_IN);
        ctri(hx_l + 4, hy_l - 6, hx_l + 7, hy_l - 4, erx_t - 1, ery_t + 3, T_EAR_IN);
    }

    if (c->coat == CAT_COAT_GINGER) {
        crect(hx_l - 3, hy_l - 8, 1, 3, T_ACCENT);
        crect(hx_l,     hy_l - 8, 1, 3, T_ACCENT);
        crect(hx_l + 3, hy_l - 8, 1, 3, T_ACCENT);
        chspan(hy_l - 1, hx_l - hrx + 1, hx_l - hrx + 3, T_ACCENT);
        chspan(hy_l - 1, hx_l + hrx - 2, hx_l + hrx,     T_ACCENT);
    } else if (c->coat == CAT_COAT_CALICO) {
        coval(hx_l - 5, hy_l - 5, 5, 3, T_ACCENT);
        coval(hx_l + 5, hy_l - 5, 4, 3, T_PATCH2);
    }

    int fcx_l = hx_l + (int)floorf(fx_s * 0.40f + 0.5f);
    int fcy_l = hy_l + 1 + (int)floorf(fy_s * 0.38f + 0.5f);
    if (fcx_l < hx_l - 2) fcx_l = hx_l - 2; else if (fcx_l > hx_l + 2) fcx_l = hx_l + 2;

    if (face_visible) {
        if (c->coat == CAT_COAT_SIAMESE) {
            coval(fcx_l, fcy_l + 1, 7, 5, T_ACCENT);
            coval(fcx_l, fcy_l + 2, 5, 3, T_PATCH2);
        } else if (c->coat == CAT_COAT_TUXEDO) {
            coval(fcx_l, fcy_l + 3, 6, 3, T_BELLY);
            ctri(fcx_l, fcy_l - 2, fcx_l - 4, fcy_l + 3, fcx_l + 4, fcy_l + 3, T_BELLY);
        } else {
            coval(fcx_l, fcy_l + 3, 6, 3, T_BELLY);
        }

        int esp = (fabsf(fx_s) > 2.8f) ? 4 : 5;
        int ex1 = fcx_l - esp, ex2 = fcx_l + esp, ey = fcy_l - 1;
        bool happy_sq = (c->act == CAT_ACT_NUZZLE);

        if (p->eye_open > 0.5f && !happy_sq) {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                chspan(ey - 2, ex - 1, ex + 2, T_INK);
                cp((ei == 0) ? (ex - 2) : (ex + 2), ey - 1, T_INK);
                cp(ex - 1, ey - 1, T_WHITE);
                cp(ex,     ey - 1, T_INK);
                cp(ex + 1, ey - 1, T_EYE_DK);
                cp((ei == 0) ? (ex - 2) : (ex + 2), ey, T_EYE_DK);
                cp(ex - 1, ey,     T_EYE);
                cp(ex,     ey,     T_INK);
                cp(ex + 1, ey,     T_EYE);
                cp(ex - 1, ey + 1, T_EYE_HI);
                cp(ex,     ey + 1, T_EYE);
                cp(ex + 1, ey + 1, T_EYE_HI);
                chspan(ey + 2, ex - 1, ex + 2, T_EYE_HI);
            }
        } else if (happy_sq) {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                cp(ex - 2, ey, T_INK); cp(ex - 1, ey - 1, T_INK);
                cp(ex, ey - 1, T_INK); cp(ex + 1, ey, T_INK);
            }
        } else {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                cp(ex - 2, ey, T_INK); cp(ex - 1, ey + 1, T_INK);
                cp(ex, ey + 1, T_INK); cp(ex + 1, ey, T_INK);
            }
        }

        if (c->mood > 0.70f || c->act == CAT_ACT_NUZZLE || c->act == CAT_ACT_SLEEP || c->meow_t > 0.05f) {
            chspan(ey + 3, ex1 - 3, ex1,     T_BLUSH);
            chspan(ey + 3, ex2 + 1, ex2 + 4, T_BLUSH);
        }

        chspan(fcy_l + 2, fcx_l - 1, fcx_l + 1, T_NOSE);
        if (p->mouth_open > 0.2f || (c->act == CAT_ACT_JUMP && c->jphase == CAT_JUMP_AIR)) {
            crect(fcx_l - 2, fcy_l + 3, 4, 2, T_INK);
            crect(fcx_l - 1, fcy_l + 3, 2, 2, T_MOUTH);
            cp(fcx_l - 1, fcy_l + 3, T_WHITE);
        } else if (c->act == CAT_ACT_GROOM) {
            cp(fcx_l - 2, fcy_l + 3, T_SMILE);
            cp(fcx_l + 1, fcy_l + 3, T_SMILE);
            crect(fcx_l - 1, fcy_l + 3, 2, 2, T_MOUTH);
        } else {
            cp(fcx_l - 2, fcy_l + 3, T_SMILE);
            cp(fcx_l - 1, fcy_l + 4, T_SMILE);
            cp(fcx_l,     fcy_l + 3, T_SMILE);
            cp(fcx_l + 1, fcy_l + 4, T_SMILE);
            cp(fcx_l + 2, fcy_l + 3, T_SMILE);
        }
    } else {
        crect(hx_l - 3, hy_l - 5, 1, 5, T_ACCENT);
        crect(hx_l,     hy_l - 6, 1, 6, T_ACCENT);
        crect(hx_l + 3, hy_l - 5, 1, 5, T_ACCENT);
    }

    /* 6. ONE CRISP 1-PX OUTER PIXEL-ART SILHOUETTE OUTLINE PASS! */
    coutline();

    /* 7. Blit finished HD-2D anime sprite to framebuffer via fast 20-entry RGB565 LUT! */
    uint16_t lut[T_COUNT];
    build_cat_lut(c->coat, c->cmd_active, lut);
    int dst_x0 = ox - CAX;
    int dst_y0 = oy - CAY;
    int gy0 = (B->y0 > dst_y0) ? (B->y0 - dst_y0) : 0;
    int gy1 = (B->y1 - dst_y0 < CH) ? (B->y1 - dst_y0) : CH;
    for (int gy = gy0; gy < gy1; gy++) {
        uint16_t *row = B->px + (dst_y0 + gy - B->y0) * LWP;
        const uint8_t *src = s_cat[gy];
        for (int gx = 0; gx < CW; gx++) {
            uint8_t tok = src[gx];
            if (!tok) continue;
            int px = dst_x0 + gx;
            if ((unsigned)px < (unsigned)LW) row[px] = lut[tok];
        }
    }

    /* Airy translucent whiskers & Rusty's tiny B-12 cyan glow */
    if (face_visible) {
        int ihx = ox + (hx_l - CAX);
        int ifcy = oy + (fcy_l - CAY);
        uint16_t wh_c = rgb565(255, 248, 238);
        gfx_hspan_alpha(B, ifcy + 2, ihx - hrx - 4, ihx - hrx - 1, wh_c, 155);
        gfx_hspan_alpha(B, ifcy + 4, ihx - hrx - 3, ihx - hrx,     wh_c, 130);
        gfx_hspan_alpha(B, ifcy + 2, ihx + hrx + 2, ihx + hrx + 5, wh_c, 155);
        gfx_hspan_alpha(B, ifcy + 4, ihx + hrx + 1, ihx + hrx + 4, wh_c, 130);
    }
    if (pack_screen_x >= 0) {
        gfx_add_glow(B, pack_screen_x, pack_screen_y, 7, 14, 58, 70);
    }

    if (c->meow_t > 0.05f) {
        int ihx = ox + (hx_l - CAX);
        int my = oy + (hy_l - CAY) - 24;
        if (my < 28) my = 28;
        gfx_glass_pill(B, ihx - 16, my, 32, 10, rgb565(28, 24, 42),
                       c->is_player ? rgb565(88, 242, 255) : rgb565(255, 206, 102), 220);
        gfx_text_centered(B, "MEOW!", ihx, my + 2, rgb565(255, 250, 238), 1);
    }

    #undef LX
    #undef LY
    #undef DRAW_CANVAS_TAIL
    #undef DRAW_CANVAS_LEG
}

static void draw_drone_3d(const band_t *B)
{
    float sx, sy;
    world_iso_project(G.drone_x, G.drone_y, G.drone_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
    int dx = (int)floorf(sx + 0.5f), dy = (int)floorf(sy + 0.5f);
    if (dy + 16 < B->y0 || dy - 16 >= B->y1) return;

    uint16_t eye = G.listening ? rgb565(255, 220, 74)
                 : (G.drone_pulse > 0.0f ? rgb565(104, 255, 182) : rgb565(82, 246, 255));
    uint16_t ink = rgb565(30, 36, 52);

    gfx_add_glow(B, dx, dy, G.listening ? 14 : 10,
                 G.listening ? 82 : 22, G.listening ? 68 : 78, G.listening ? 20 : 98);

    float tx = -sinf(G.drone_t), ty = cosf(G.drone_t);
    for (int i = 1; i <= 3; i++) {
        int px = dx + (int)(tx * (float)(i * 5));
        int py = dy + (int)(ty * (float)(i * 2)) - i;
        gfx_pset_alpha(B, px, py, eye, (uint8_t)(210 - i * 50));
        if (i == 1) gfx_pset_alpha(B, px, py - 1, rgb565(255, 255, 255), 180);
    }

    gfx_line(B, dx - 2, dy - 4, dx - 4, dy - 8, ink);
    gfx_line(B, dx + 2, dy - 4, dx + 4, dy - 8, ink);
    gfx_pset(B, dx - 4, dy - 8, eye);
    gfx_pset(B, dx + 4, dy - 8, eye);

    gfx_fill_oval(B, dx, dy, 6, 5, ink);
    gfx_fill_oval(B, dx, dy, 5, 4, rgb565(146, 174, 198));
    gfx_fill_oval(B, dx, dy - 1, 4, 3, rgb565(198, 218, 234));
    gfx_hspan(B, dy - 3, dx - 2, dx + 3, rgb565(242, 250, 255));

    gfx_fill_rect(B, dx - 3, dy - 1, 6, 3, rgb565(20, 28, 42));
    gfx_fill_rect(B, dx - 2, dy,     2, 2, eye);
    gfx_fill_rect(B, dx + 1, dy,     2, 2, eye);
    gfx_pset(B, dx - 2, dy, rgb565(255, 255, 255));
    gfx_pset(B, dx + 1, dy, rgb565(255, 255, 255));
}

/* Fast HD-2D Atmosphere: Edison String Lights, Volumetric Sunbeams, Bokeh, Rain & LUT Rim Vignette! */
static void draw_atmosphere_and_fx(const band_t *B)
{
    if (B->y0 < 52 && B->y1 > 22) {
        static const int8_t SAG[7] = {0, 7, 12, 14, 12, 7, 0};
        for (int i = 0; i < 6; i++) {
            int x0 = 42 + i * 24, x1 = 42 + (i + 1) * 24;
            int y0 = 27 + SAG[i], y1 = 27 + SAG[i + 1];
            gfx_line(B, x0, y0, x1, y1, rgb565(36, 30, 38));
            if (i > 0) {
                gfx_fill_circle(B, x0, y0 + 2, 2, rgb565(255, 212, 108));
                gfx_pset(B, x0, y0 + 1, rgb565(255, 252, 232));
                gfx_add_glow(B, x0, y0 + 2, 8, 70, 46, 14);
            }
        }
    }

    for (int y = B->y0; y < B->y1; y++) {
        int beam_c = 54 + ((y * 82) >> 8);
        int half_w = 24 + ((y * 16) >> 8);
        int x0 = beam_c - half_w; if (x0 < s_cx0[y]) x0 = s_cx0[y];
        int x1 = beam_c + half_w; if (x1 > s_cx1[y]) x1 = s_cx1[y];
        if (x0 >= x1) continue;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int scale = ((255 - (y >> 1)) << 6) / (half_w * 10);
        for (int x = x0; x < x1; x++) {
            int w = ((half_w - abs(x - beam_c)) * scale) >> 6;
            if (w > 1) row[x] = add565(row[x], w + (w >> 1), w, w >> 2);
        }
    }

    for (int i = 0; i < 12; i++) {
        float ph = G.t * 0.45f + (float)i * 0.87f;
        int mx = 30 + ((i * 37 + (int)(sinf(ph * 0.7f) * 14.0f)) % 172);
        int my = 26 + ((i * 53 + 220 - (int)fmodf(G.t * 8.0f + (float)i * 19.0f, 180.0f)) % 180);
        if (my + 2 < B->y0 || my - 2 >= B->y1) continue;
        uint16_t col = (i & 1) ? rgb565(255, 232, 148) : rgb565(184, 246, 255);
        gfx_pset_alpha(B, mx, my, col, 170);
    }

    if (G.save.rain_on) {
        uint16_t rcol = rgb565(142, 198, 232);
        for (int i = 0; i < 12; i++) {
            float ph = fmodf(G.t * 1.40f + (float)i * 0.273f, 1.0f);
            int rx = ((i * 53 + 19) % 190) + 21 - (int)(ph * 26.0f);
            int ry = (int)(ph * 212.0f) + 10;
            if (ry + 6 < B->y0 || ry >= B->y1) continue;
            gfx_pset_alpha(B, rx,     ry,     rcol, 68);
            gfx_pset_alpha(B, rx - 1, ry + 2, rcol, 92);
            gfx_pset_alpha(B, rx - 2, ry + 4, rcol, 58);
        }
    }

    if (G.tap_ring_t > 0.0f) {
        float sx, sy;
        world_iso_project(G.tap_ring_x, G.tap_ring_y, G.tap_ring_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
        int r = (int)((1.0f - G.tap_ring_t / 0.65f) * 13.0f) + 3;
        gfx_ring(B, (int)sx, (int)sy, r, rgb565(104, 246, 255));
    }

    for (int i = 0; i < MAX_FX; i++) {
        const fx_part_t *f = &G.fx[i];
        if (!f->active) continue;
        float sx, sy;
        world_iso_project(f->x, f->y, f->z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
        int px = (int)floorf(sx + 0.5f), py = (int)floorf(sy + 0.5f);
        if (py + 22 < B->y0 || py - 22 >= B->y1) continue;

        float u = f->t / (f->dur + 1e-4f);
        switch (f->kind) {
        case FX_MEOW_RING:
            gfx_ring(B, px, py, 5 + (int)(u * 18.0f), f->col);
            break;
        case FX_HEART:
            gfx_pset(B, px - 2, py - 2, rgb565(64, 22, 42));
            gfx_pset(B, px + 2, py - 2, rgb565(64, 22, 42));
            gfx_hspan(B, py - 1, px - 2, px,     f->col);
            gfx_hspan(B, py - 1, px + 1, px + 3, f->col);
            gfx_hspan(B, py,     px - 2, px + 3, f->col);
            gfx_hspan(B, py + 1, px - 1, px + 2, f->col);
            gfx_pset(B, px, py + 2, f->col);
            gfx_pset(B, px - 1, py - 1, rgb565(255, 226, 236));
            break;
        case FX_ZZZ:
            gfx_text(B, "Z", px - 2, py - 3, f->col, 1);
            break;
        case FX_NOTE:
            gfx_fill_rect(B, px, py - 3, 1, 5, f->col);
            gfx_fill_rect(B, px, py - 3, 3, 1, f->col);
            gfx_fill_rect(B, px - 1, py + 1, 2, 2, f->col);
            break;
        case FX_DUST:
            gfx_fill_circle(B, px, py, (u < 0.5f) ? 3 : 1, f->col);
            break;
        case FX_SPARK:
            gfx_pset(B, px, py, rgb565(255, 255, 255));
            gfx_pset(B, px - 1, py, f->col);
            gfx_pset(B, px + 1, py, f->col);
            gfx_pset(B, px, py - 1, f->col);
            gfx_pset(B, px, py + 1, f->col);
            break;
        }
    }

    const int inv_ring = (105 << 12) / (VIEW_R * VIEW_R - 9604);
    for (int y = B->y0; y < B->y1; y++) {
        int dy = y - LC;
        int dy2 = dy * dy;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int a0 = s_cx0[y], a1 = s_vx0[y];
        for (int x = a0; x < a1; x++) {
            int dx = x - LC;
            int over = ((dx * dx + dy2 - 9604) * inv_ring) >> 12;
            if (over > 0) row[x] = mul565(row[x], (uint16_t)(256 - over));
        }
        int b0 = s_vx1[y], b1 = s_cx1[y];
        for (int x = b0; x < b1; x++) {
            int dx = x - LC;
            int over = ((dx * dx + dy2 - 9604) * inv_ring) >> 12;
            if (over > 0) row[x] = mul565(row[x], (uint16_t)(256 - over));
        }
    }
}

static void draw_hud(const band_t *B)
{
    if (B->y0 < 30 && B->y1 > 12) {
        bool is_cmd = G.cats[0].cmd_active;
        bool v_rdy  = plat_voice_ready();
        const char *mode_s = is_cmd ? "CMD" : "AUTO";
        uint16_t bcol = G.listening ? rgb565(255, 218, 82)
                      : (is_cmd ? rgb565(255, 192, 92) : rgb565(96, 232, 248));
        gfx_glass_pill(B, LC - 44, 14, 88, 12, rgb565(22, 20, 36), bcol, 212);
        gfx_text(B, mode_s, LC - 38, 17, is_cmd ? rgb565(255, 216, 112) : rgb565(126, 242, 255), 1);
        int mx = LC + 2;
        if (G.save.voice_on && v_rdy) {
            int bars = G.listening ? 3 : (G.mic_lv > 0.30f ? 2 : (G.mic_lv > 0.14f ? 1 : 0));
            gfx_text(B, "MIC", mx, 17, G.listening ? rgb565(255, 228, 96) : rgb565(156, 238, 186), 1);
            for (int i = 0; i < 3; i++) {
                int bh = 3 + i * 2;
                uint16_t bc = (i < bars) ? (G.listening ? rgb565(255, 222, 78) : rgb565(98, 246, 158))
                                         : rgb565(58, 56, 78);
                gfx_fill_rect(B, mx + 22 + i * 4, 23 - bh, 2, bh, bc);
            }
        } else {
            gfx_text(B, "TAP", mx + 6, 17, rgb565(198, 188, 178), 1);
        }
    }

    if (G.cmd_banner_t > 0.0f && B->y0 < 216 && B->y1 > 194) {
        int tw = gfx_text_width(G.cmd_text, 1);
        int pw = tw + 16;
        if (pw < 72) pw = 72;
        if (pw > 144) pw = 144;
        gfx_glass_pill(B, LC - pw / 2, 198, pw, 13, rgb565(26, 22, 38), rgb565(255, 196, 98), 220);
        gfx_text_centered(B, G.cmd_text, LC, 201, rgb565(255, 248, 236), 1);
    }
}

static void draw_menu(const band_t *B)
{
    gfx_fill_rect_alpha(B, 0, 0, LW, LH, rgb565(14, 12, 24), 196);
    gfx_glass_pill(B, 50, 42, 132, 148, rgb565(26, 22, 40), rgb565(255, 196, 98), 238);
    gfx_text_centered(B, "NEON STRAY", LC, 49, rgb565(255, 204, 96), 1);

    char rows[6][24];
    snprintf(rows[0], sizeof(rows[0]), "MODE: %s", G.cats[0].cmd_active ? "COMMAND" : "AUTO CATS");
    snprintf(rows[1], sizeof(rows[1]), "VOICE: %s", G.save.voice_on ? "ON (TALK!)" : "OFF");
    snprintf(rows[2], sizeof(rows[2]), "RAIN:  %s", G.save.rain_on ? "ON" : "OFF");
    snprintf(rows[3], sizeof(rows[3]), "SOUND: %s", G.save.sound_on ? "ON" : "MUTED");
    snprintf(rows[4], sizeof(rows[4]), "MEOWS:%u JUMPS:%u", G.save.meows, G.save.jumps);
    snprintf(rows[5], sizeof(rows[5]), "EXIT TO LIBRARY");

    for (int i = 0; i < 6; i++) {
        int ry = 63 + i * 20;
        uint16_t fill = (i == 5) ? rgb565(84, 32, 52) : rgb565(38, 34, 58);
        uint16_t brd  = (i == 5) ? rgb565(252, 102, 148) : rgb565(112, 156, 186);
        gfx_glass_pill(B, 58, ry, 116, 17, fill, brd, 224);
        gfx_text_centered(B, rows[i], LC, ry + 5,
                          (i == 4) ? rgb565(255, 214, 106) : rgb565(252, 246, 236), 1);
    }
}

void iso_draw_band(const band_t *B)
{
    init_luts();
    for (int y = B->y0; y < B->y1; y++) {
        int xa = s_cx0[y], xb = s_cx1[y];
        uint16_t *row = B->px + (y - B->y0) * LWP;
        uint16_t bg = s_bg_row[y];
        for (int x = xa; x < xb; x++) row[x] = bg;
    }

    for (int i = 0; i < s_nlist; i++) {
        const drw_item_t *it = &s_list[i];
        switch (it->kind) {
        case DRW_TILE:   draw_tile_3d(B, it->a, it->b); break;
        case DRW_BOTTLE: draw_bottle_3d(B, &G.world.bottles[it->a]); break;
        case DRW_CAT:    draw_cat_3d(B, &G.cats[it->a]); break;
        case DRW_DRONE:  draw_drone_3d(B); break;
        }
    }

    draw_atmosphere_and_fx(B);
    if (G.ui == UI_MENU) draw_menu(B);
    else draw_hud(B);

    gfx_apply_circle_mask(B);
}
