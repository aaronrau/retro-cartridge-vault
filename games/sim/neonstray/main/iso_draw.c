// NEON STRAY — HD-2D Anime Pixel-Art Isometric Renderer (Stray-Inspired Kowloon Alley + Cute 3D Articulated Cats).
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
    float      depth;   /* Back-to-front isometric depth key */
    drw_kind_t kind;
    int16_t    a, b;    /* TILE: (tx, ty); BOTTLE/CAT: (idx, 0) */
} drw_item_t;

#define MAX_DRW (WORLD_W * WORLD_H + MAX_BOTTLES + CAT_COUNT + 2)
static drw_item_t s_list[MAX_DRW];
static int        s_nlist;

typedef struct {
    uint16_t outline;   /* Warm espresso/slate anime ink outline */
    uint16_t dark;      /* Deep cel-shaded fur shadow */
    uint16_t base;      /* Main coat color */
    uint16_t hi;        /* Warm sunlit top rim highlight */
    uint16_t accent;    /* Tabby stripes / calico ginger / Siamese seal points */
    uint16_t patch2;    /* Secondary patch (calico charcoal / Siamese deep cocoa) */
    uint16_t belly;     /* Fluffy cream muzzle / chest bib / mittens / tail tip */
    uint16_t ear_in;    /* Soft sakura-pink inner ear */
    uint16_t eye_dk;    /* Upper anime iris shade */
    uint16_t eye;       /* Main luminous anime iris */
    uint16_t eye_hi;    /* Lower sparkling iris crescent */
    uint16_t nose;      /* Tiny button nose */
    uint16_t blush;     /* Soft anime cheek blush */
} coat_pal_t;

static coat_pal_t get_coat_pal(cat_coat_t coat)
{
    switch (coat) {
    case CAT_COAT_GINGER: /* RUSTY — Iconic Stray golden-marmalade tabby w/ sparkling emerald eyes! */
        return (coat_pal_t){
            .outline = rgb565(56, 26, 16),
            .dark    = rgb565(184, 86, 28),
            .base    = rgb565(246, 148, 56),
            .hi      = rgb565(255, 200, 112),
            .accent  = rgb565(146, 54, 18),
            .patch2  = rgb565(126, 44, 14),
            .belly   = rgb565(255, 238, 204),
            .ear_in  = rgb565(252, 164, 166),
            .eye_dk  = rgb565(24, 122, 52),
            .eye     = rgb565(78, 218, 90),
            .eye_hi  = rgb565(168, 252, 148),
            .nose    = rgb565(244, 126, 134),
            .blush   = rgb565(252, 152, 148),
        };
    case CAT_COAT_CALICO: /* MOCHI — Fluffy milk-cream calico w/ ginger & charcoal patches! */
        return (coat_pal_t){
            .outline = rgb565(46, 32, 38),
            .dark    = rgb565(204, 192, 184),
            .base    = rgb565(250, 244, 236),
            .hi      = rgb565(255, 255, 252),
            .accent  = rgb565(238, 128, 46),
            .patch2  = rgb565(56, 48, 56),
            .belly   = rgb565(255, 250, 244),
            .ear_in  = rgb565(252, 166, 174),
            .eye_dk  = rgb565(44, 118, 38),
            .eye     = rgb565(124, 214, 72),
            .eye_hi  = rgb565(198, 248, 122),
            .nose    = rgb565(246, 136, 150),
            .blush   = rgb565(254, 158, 174),
        };
    case CAT_COAT_TUXEDO: /* SHADOW — Plush charcoal tuxedo w/ snow-white mittens & emerald eyes! */
        return (coat_pal_t){
            .outline = rgb565(18, 20, 32),
            .dark    = rgb565(38, 42, 58),
            .base    = rgb565(60, 66, 86),
            .hi      = rgb565(96, 104, 130),
            .accent  = rgb565(30, 34, 48),
            .patch2  = rgb565(24, 26, 40),
            .belly   = rgb565(248, 250, 255),
            .ear_in  = rgb565(204, 138, 156),
            .eye_dk  = rgb565(20, 128, 68),
            .eye     = rgb565(68, 232, 122),
            .eye_hi  = rgb565(158, 252, 192),
            .nose    = rgb565(238, 144, 162),
            .blush   = rgb565(244, 152, 172),
        };
    case CAT_COAT_BLUE: /* BLUE — Extra-fluffy powder-silver Russian Blue w/ honey-amber eyes! */
        return (coat_pal_t){
            .outline = rgb565(34, 42, 58),
            .dark    = rgb565(104, 118, 142),
            .base    = rgb565(148, 164, 188),
            .hi      = rgb565(198, 212, 232),
            .accent  = rgb565(116, 130, 154),
            .patch2  = rgb565(94, 108, 132),
            .belly   = rgb565(214, 224, 240),
            .ear_in  = rgb565(224, 166, 178),
            .eye_dk  = rgb565(168, 102, 22),
            .eye     = rgb565(248, 186, 48),
            .eye_hi  = rgb565(255, 232, 124),
            .nose    = rgb565(112, 114, 134),
            .blush   = rgb565(240, 160, 172),
        };
    case CAT_COAT_SIAMESE: /* CREAM — Milk-tea ivory Siamese w/ cocoa mask & sapphire anime eyes! */
    default:
        return (coat_pal_t){
            .outline = rgb565(46, 30, 24),
            .dark    = rgb565(196, 172, 140),
            .base    = rgb565(244, 228, 198),
            .hi      = rgb565(255, 246, 224),
            .accent  = rgb565(88, 60, 46),
            .patch2  = rgb565(64, 42, 34),
            .belly   = rgb565(252, 240, 218),
            .ear_in  = rgb565(172, 124, 114),
            .eye_dk  = rgb565(24, 94, 192),
            .eye     = rgb565(68, 184, 255),
            .eye_hi  = rgb565(164, 234, 255),
            .nose    = rgb565(58, 38, 30),
            .blush   = rgb565(246, 162, 156),
        };
    }
}

static uint16_t neon_rgb(uint8_t nc)
{
    switch (nc) {
    case 1: return rgb565(74, 238, 255);  /* Stray cyan neon */
    case 2: return rgb565(255, 104, 196); /* Kowloon pink-magenta neon */
    case 3: return rgb565(255, 188, 72);  /* Warm paper lantern amber */
    case 4: return rgb565(94, 236, 148);  /* Soft alley emerald */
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
    s_nlist = 0;
    for (int ty = 0; ty < WORLD_H; ty++) {
        for (int tx = 0; tx < WORLD_W; tx++) {
            float sx, sy;
            world_iso_project((float)tx + 0.5f, (float)ty + 0.5f, G.world.cells[ty][tx].z,
                              G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
            if (sx < -56.0f || sx > (float)LW + 56.0f || sy < -98.0f || sy > (float)LH + 98.0f) continue;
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

/* Organic HD-2D Kowloon wet cobblestone paver tile (aligned mortar seams, warm lantern light pool, mossy cracks!) */
static void draw_cobble_diamond(const band_t *B, int cx, int cy, int hw, int hh, int tx, int ty, uint8_t deco)
{
    /* Warm golden alley lantern spill near plaza (4..8, 4..8), cool wet dusk indigo around outer alley */
    float pd = sqrtf(((float)tx - 5.8f) * ((float)tx - 5.8f) + ((float)ty - 5.8f) * ((float)ty - 5.8f));
    uint8_t warm = (pd < 4.4f) ? (uint8_t)((4.4f - pd) * 34.0f) : 0;
    unsigned h = (unsigned)((tx * 73u) ^ (ty * 151u) ^ (deco * 29u));

    uint16_t stone_a = blend565(rgb565(64, 68, 86),   rgb565(146, 118, 94), warm);
    uint16_t stone_b = blend565(rgb565(76, 82, 102),  rgb565(168, 136, 106), warm);
    uint16_t stone_c = blend565(rgb565(56, 60, 78),   rgb565(126, 98, 80), warm);
    uint16_t seam_c  = blend565(rgb565(34, 36, 50),   rgb565(68, 52, 46), warm);
    uint16_t hi_c    = blend565(rgb565(104, 112, 136), rgb565(204, 174, 136), warm);

    uint16_t base = (h & 3u) == 0 ? stone_b : ((h & 3u) == 1 ? stone_c : stone_a);
    gfx_iso_diamond(B, cx, cy, hw, hh, base, seam_c);

    /* Organic 2x2 isometric cobblestone courses subdivided cleanly along the 2:1 axes! */
    int qx = hw / 2, qy = hh / 2;
    gfx_iso_diamond(B, cx,      cy - qy, qx, qy, ((h & 4u) ? stone_b : stone_a), seam_c);
    gfx_iso_diamond(B, cx - qx, cy,      qx, qy, ((h & 8u) ? stone_c : stone_b), seam_c);
    gfx_iso_diamond(B, cx + qx, cy,      qx, qy, ((h & 16u) ? stone_a : stone_c), seam_c);
    gfx_iso_diamond(B, cx,      cy + qy, qx, qy, ((h & 32u) ? stone_b : stone_a), seam_c);

    /* Soft subtle wet cobblestone bevel shimmer (never harsh horizontal dashes!) */
    uint16_t soft_hi = blend565(stone_b, hi_c, 92);
    if (h & 2u) gfx_hspan(B, cy - qy - 1, cx - 2, cx + 1, soft_hi);
    if (h & 4u) gfx_hspan(B, cy - 1, cx - qx - 2, cx - qx + 1, soft_hi);
    if (h & 8u) gfx_hspan(B, cy + qy - 1, cx - 1, cx + 2, soft_hi);

    /* Subtle emerald moss tufts tucked naturally along stone seams */
    if ((h % 7u) == 0 || tx <= 2 || ty <= 2) {
        uint16_t moss1 = rgb565(64, 126, 66);
        uint16_t moss2 = rgb565(108, 176, 82);
        int mx = cx + ((h & 1u) ? -qx + 2 : qx - 2);
        int my = cy + ((h & 2u) ? -3 : 3);
        gfx_hspan(B, my,     mx - 2, mx + 2, moss1);
        gfx_hspan(B, my - 1, mx - 1, mx + 1, moss2);
    }
}

/* Draw tiny lush terracotta potted alley fern tucked on the back corner of a wooden crate! */
static void draw_potted_fern(const band_t *B, int px, int py)
{
    if (py + 4 < B->y0 || py - 14 >= B->y1) return;
    uint16_t pot_dk = rgb565(124, 60, 40);
    uint16_t pot_lt = rgb565(184, 96, 62);
    uint16_t ink    = rgb565(36, 24, 22);
    uint16_t f_dk   = rgb565(42, 108, 52);
    uint16_t f_md   = rgb565(76, 158, 68);
    uint16_t f_hi   = rgb565(136, 210, 96);

    gfx_fill_rect(B, px - 3, py - 4, 6, 5, ink);
    gfx_fill_rect(B, px - 2, py - 3, 4, 3, pot_lt);
    gfx_fill_rect(B, px,     py - 3, 2, 3, pot_dk);
    gfx_hspan(B, py - 4, px - 3, px + 3, pot_lt);

    gfx_fill_tri(B, px, py - 5, px - 7, py - 9,  px - 2, py - 10, f_dk);
    gfx_fill_tri(B, px, py - 5, px + 7, py - 9,  px + 2, py - 10, f_dk);
    gfx_fill_tri(B, px, py - 5, px - 5, py - 10, px - 1, py - 8,  f_md);
    gfx_fill_tri(B, px, py - 5, px + 5, py - 10, px + 1, py - 8,  f_md);
    gfx_fill_tri(B, px, py - 5, px - 2, py - 13, px + 2, py - 12, f_md);
    gfx_pset(B, px - 4, py - 9,  f_hi);
    gfx_pset(B, px + 4, py - 9,  f_hi);
    gfx_pset(B, px,     py - 11, f_hi);
    gfx_pset(B, px - 1, py - 8,  f_hi);
}

/* Draw glowing warm Kowloon paper lantern hanging under an awning! */
static void draw_paper_lantern(const band_t *B, int lx, int ly, uint8_t ncol)
{
    if (ly + 14 < B->y0 || ly - 10 >= B->y1) return;
    float flick = 0.88f + 0.12f * sinf(G.t * 3.8f + (float)lx * 0.2f);
    uint16_t core = (ncol == 2) ? rgb565(255, 174, 218) : rgb565(255, 224, 124);
    uint16_t rim  = (ncol == 2) ? rgb565(228, 76, 152)  : rgb565(242, 134, 42);
    uint16_t cap  = rgb565(56, 32, 24);

    if (ncol == 2) {
        gfx_add_glow(B, lx, ly + 4, 20, (uint8_t)(86 * flick), (uint8_t)(30 * flick), (uint8_t)(66 * flick));
    } else {
        gfx_add_glow(B, lx, ly + 4, 24, (uint8_t)(112 * flick), (uint8_t)(68 * flick), (uint8_t)(22 * flick));
    }
    gfx_line(B, lx, ly - 3, lx, ly, cap);
    gfx_fill_oval(B, lx, ly + 4, 5, 6, rgb565(48, 24, 18));
    gfx_fill_oval(B, lx, ly + 4, 4, 5, rim);
    gfx_fill_oval(B, lx, ly + 4, 3, 4, core);
    gfx_hspan(B, ly + 2, lx - 3, lx + 4, rim);
    gfx_hspan(B, ly + 5, lx - 3, lx + 4, rim);
    gfx_fill_rect(B, lx - 1, ly + 2, 2, 3, rgb565(255, 250, 226));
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

    uint16_t top_c = rgb565(64, 68, 86);
    uint16_t rim_c = rgb565(92, 98, 122);
    uint16_t l_top = rgb565(52, 54, 72), l_bot = rgb565(28, 30, 44);
    uint16_t r_top = rgb565(38, 40, 56), r_bot = rgb565(20, 22, 34);

    switch ((tile_kind_t)c->kind) {
    case TILE_ALLEY:
        draw_cobble_diamond(B, cx, cy, hw, hh, tx, ty, c->deco);
        return;

    case TILE_PUDDLE: {
        draw_cobble_diamond(B, cx, cy, hw, hh, tx, ty, c->deco);
        /* Translucent organic wet mirror puddle blended smoothly into cobblestones! */
        uint16_t nc = neon_rgb(c->neon_col ? c->neon_col : 1);
        uint16_t warm_c = rgb565(255, 206, 112);
        uint16_t water  = blend565(rgb565(24, 34, 58), nc, 48);
        float sh = sinf(G.t * 2.6f + (float)(tx * 2 + ty));
        int ox = (int)(sh * 2.2f);
        /* Soft wet darkened stone margin + irregular multi-span water mirror */
        gfx_shade_oval(B, cx, cy, 18, 8, 64);
        for (int dy = -6; dy <= 6; dy++) {
            int span = (int)(sqrtf(fmaxf(0.0f, 1.0f - (float)(dy * dy) / 40.0f)) * 15.0f);
            int jitter = ((dy * 3 + tx) & 1) ? 2 : -1;
            gfx_hspan_alpha(B, cy + dy, cx - span + jitter, cx + span + 1, water, 168);
        }
        /* Shimmering pink neon, cyan sky & amber lantern reflections in water */
        gfx_hspan_alpha(B, cy - 3, cx - 7 + ox, cx + 5 + ox, blend565(nc, rgb565(255, 255, 255), 110), 195);
        gfx_hspan_alpha(B, cy - 1, cx - 10 - ox, cx + 2 - ox, warm_c, 165);
        gfx_hspan_alpha(B, cy + 1, cx - 4 + ox, cx + 9 + ox, nc, 185);
        gfx_hspan_alpha(B, cy + 3, cx - 6 - ox, cx + 3 - ox, blend565(warm_c, nc, 90), 150);
        return;
    }

    case TILE_RUG: {
        draw_cobble_diamond(B, cx, cy + 1, hw, hh, tx, ty, c->deco);
        /* Cozy woven crimson-terracotta & cream Persian alley rug with fringed border! */
        uint16_t rc = (c->neon_col == 2) ? rgb565(172, 62, 66)
                    : (c->neon_col == 3) ? rgb565(184, 114, 52) : rgb565(56, 128, 138);
        uint16_t cream = rgb565(234, 202, 144);
        uint16_t gold  = rgb565(218, 164, 84);
        uint16_t dark  = rgb565(84, 34, 38);
        gfx_iso_diamond(B, cx, cy, hw - 2, hh - 1, cream, dark);
        gfx_iso_diamond(B, cx, cy, hw - 5, hh - 2, rc, gold);
        gfx_iso_diamond(B, cx, cy, hw - 10, hh - 5, cream, rc);
        gfx_iso_diamond(B, cx, cy, hw - 15, hh - 7, gold, dark);
        gfx_pset(B, cx, cy, rgb565(72, 174, 178));
        return;
    }

    case TILE_CRATE:
        top_c = rgb565(164, 112, 62); rim_c = rgb565(206, 152, 92);
        l_top = rgb565(136, 88, 46);  l_bot = rgb565(86, 52, 26);
        r_top = rgb565(104, 64, 32);  r_bot = rgb565(64, 38, 20);
        break;

    case TILE_DUMPSTER:
        top_c = rgb565(66, 114, 102);  rim_c = rgb565(104, 158, 142);
        l_top = rgb565(52, 94, 84);    l_bot = rgb565(30, 56, 52);
        r_top = rgb565(40, 72, 66);    r_bot = rgb565(22, 42, 40);
        break;

    case TILE_AC_UNIT:
        /* Weathered Kowloon warm-grey steel AC housing (never glaring white!) */
        top_c = rgb565(146, 146, 144); rim_c = rgb565(184, 184, 180);
        l_top = rgb565(122, 122, 124); l_bot = rgb565(74, 74, 80);
        r_top = rgb565(98, 98, 104);   r_bot = rgb565(58, 58, 66);
        break;

    case TILE_VENDING:
        /* Weathered warm retro steel-cream Japanese drink vending machine! */
        top_c = rgb565(156, 148, 142); rim_c = rgb565(198, 190, 182);
        l_top = rgb565(138, 130, 128); l_bot = rgb565(84, 76, 78);
        r_top = rgb565(108, 102, 104); r_bot = rgb565(64, 58, 64);
        break;

    case TILE_AWNING:
        /* Weathered corrugated tin & rust market awning over brick walls! */
        top_c = rgb565(124, 120, 130);
        rim_c = rgb565(174, 138, 110);
        l_top = rgb565(126, 68, 52);  l_bot = rgb565(64, 34, 30);
        r_top = rgb565(94, 50, 42);   r_bot = rgb565(46, 24, 24);
        break;

    case TILE_PIPE:
        draw_cobble_diamond(B, cx, cy + h_px, hw, hh, tx, ty, c->deco);
        gfx_fill_rect(B, cx - 2, cy + 5, 4, h_px - 3, rgb565(74, 78, 92));
        gfx_fill_rect(B, cx - 1, cy + 5, 1, h_px - 3, rgb565(122, 126, 140));
        gfx_iso_left_face(B, cx, cy, hw - 4, hh - 2, 7, rgb565(162, 124, 84), rgb565(92, 68, 42));
        gfx_iso_right_face(B, cx, cy, hw - 4, hh - 2, 7, rgb565(128, 96, 62), rgb565(72, 50, 32));
        gfx_iso_diamond(B, cx, cy, hw - 4, hh - 2, rgb565(192, 154, 104), rgb565(240, 208, 152));
        gfx_line(B, cx - 6, cy - 3, cx + 6, cy + 3, rgb565(84, 60, 42));
        return;

    case TILE_ROOF:
        top_c = rgb565(90, 90, 106);   rim_c = rgb565(142, 130, 128);
        l_top = rgb565(126, 68, 54);   l_bot = rgb565(60, 34, 32);
        r_top = rgb565(94, 50, 44);    r_bot = rgb565(44, 26, 26);
        break;

    case TILE_SLEEP_BOX:
        if (c->z > 0.5f) {
            gfx_iso_left_face(B, cx, cy, hw, hh, h_px, rgb565(118, 64, 50), rgb565(56, 32, 30));
            gfx_iso_right_face(B, cx, cy, hw, hh, h_px, rgb565(88, 48, 40), rgb565(42, 24, 24));
            gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(94, 94, 110), rgb565(144, 134, 134));
        } else {
            draw_cobble_diamond(B, cx, cy + 2, hw, hh, tx, ty, c->deco);
        }
        gfx_iso_left_face(B, cx, cy - 2, hw - 6, hh - 3, 7, rgb565(180, 130, 78), rgb565(126, 86, 48));
        gfx_iso_right_face(B, cx, cy - 2, hw - 6, hh - 3, 7, rgb565(146, 102, 58), rgb565(98, 66, 36));
        gfx_iso_diamond(B, cx, cy - 2, hw - 6, hh - 3, rgb565(208, 158, 100), rgb565(238, 192, 132));
        gfx_fill_oval(B, cx, cy - 2, 12, 6, rgb565(234, 128, 84));
        gfx_fill_oval(B, cx - 1, cy - 3, 8, 3, rgb565(252, 174, 116));
        return;

    case TILE_WALL:
        if (tx == WORLD_W - 1 || ty == WORLD_H - 1) {
            h_px = 7;
            cy += (int)(c->z * ISO_Z_STEP) - h_px;
        }
        top_c = rgb565(80, 72, 84);    rim_c = rgb565(134, 106, 94);
        l_top = rgb565(146, 76, 58);   l_bot = rgb565(72, 38, 36);
        r_top = rgb565(110, 56, 46);   r_bot = rgb565(52, 28, 28);
        break;
    }

    gfx_iso_left_face(B, cx, cy, hw, hh, h_px, l_top, l_bot);
    gfx_iso_right_face(B, cx, cy, hw, hh, h_px, r_top, r_bot);
    gfx_iso_diamond(B, cx, cy, hw, hh, top_c, rim_c);

    /* Crisp dark pixel-art corner edge ink lines on architectural blocks for authentic HD-2D readability! */
    if (c->kind == TILE_CRATE || c->kind == TILE_VENDING || c->kind == TILE_AC_UNIT) {
        uint16_t edge = rgb565(44, 34, 34);
        gfx_line(B, cx, cy + hh, cx, cy + hh + h_px, edge);
        gfx_line(B, cx - hw, cy, cx - hw, cy + h_px, edge);
        gfx_line(B, cx + hw, cy, cx + hw, cy + h_px, edge);
    }

    /* --- HD-2D Anime Architectural Detail Pass --- */
    if (c->kind == TILE_CRATE) {
        uint16_t br = rgb565(72, 42, 20);
        uint16_t hi = rgb565(198, 142, 82);
        gfx_line(B, cx - hw + 3, cy + 4, cx - 2, cy + hh + h_px - 3, br);
        gfx_line(B, cx - hw + 3, cy + h_px - 2, cx - 2, cy + hh + 3, br);
        gfx_line(B, cx + 2, cy + hh + 3, cx + hw - 3, cy + h_px - 2, rgb565(54, 32, 16));
        gfx_line(B, cx - hw + 4, cy, cx, cy + hh - 2, hi);
        if (c->deco & 1) {
            draw_potted_fern(B, cx, cy - hh + 5);
        }
    } else if (c->kind == TILE_AWNING) {
        for (int k = -hw + 5; k < hw - 4; k += 5) {
            int span_y = (hw > 0) ? (hh * (hw - abs(k)) / hw) : hh;
            uint16_t rib = ((k / 5) & 1) ? rgb565(154, 90, 60) : rgb565(92, 94, 110);
            gfx_line(B, cx + k, cy - span_y + 2, cx + k, cy + span_y - 2, rib);
        }
        gfx_hspan(B, cy - 3, cx - 9, cx - 4, rgb565(88, 152, 72));
        for (int b = 0; b < 3; b++) {
            int bx = cx - hw + 6 + b * 14;
            int by = cy + hh - abs(bx - cx) * hh / hw + 3;
            gfx_pset(B, bx, by, rgb565(255, 244, 174));
            gfx_add_glow(B, bx, by, 7, 68, 46, 16);
        }
        draw_paper_lantern(B, cx + 10, cy + hh + 3, c->neon_col ? c->neon_col : 3);
    } else if (c->kind == TILE_AC_UNIT) {
        int fx = cx + 11, fy = cy + 16;
        gfx_fill_circle(B, fx, fy, 7, rgb565(40, 42, 50));
        gfx_fill_circle(B, fx, fy, 6, rgb565(26, 28, 36));
        bool spin = ((int)(G.t * 10.0f) & 1) != 0;
        if (spin) {
            gfx_line(B, fx - 4, fy, fx + 4, fy, rgb565(126, 134, 144));
            gfx_line(B, fx, fy - 4, fx, fy + 4, rgb565(126, 134, 144));
        } else {
            gfx_line(B, fx - 3, fy - 3, fx + 3, fy + 3, rgb565(126, 134, 144));
            gfx_line(B, fx - 3, fy + 3, fx + 3, fy - 3, rgb565(126, 134, 144));
        }
        for (int s = 0; s < 4; s++) {
            gfx_line(B, cx - 18, cy + 10 + s * 4, cx - 6, cy + 16 + s * 4, rgb565(70, 70, 78));
        }
        gfx_pset(B, cx - 10, cy + 9, ((int)(G.t * 2.0f) & 1) ? rgb565(84, 252, 148) : rgb565(34, 108, 62));
    } else if (c->kind == TILE_VENDING) {
        /* Luminous retro Japanese drink vending machine casting warm amber-cyan glow onto alley! */
        int vx = cx - 19, vy = cy + 5;
        gfx_fill_rect(B, vx - 1, vy - 1, 17, 25, rgb565(46, 40, 46));
        /* Bright sunlit cyan-white drink showcase glass */
        gfx_fill_rect(B, vx, vy, 15, 16, rgb565(178, 244, 255));
        gfx_fill_rect(B, vx, vy, 15, 2,  rgb565(232, 78, 90));
        /* 3 colorful glowing rows of Japanese soda cans! */
        gfx_fill_rect(B, vx + 1,  vy + 4, 3, 2, rgb565(242, 82, 92));
        gfx_fill_rect(B, vx + 6,  vy + 4, 3, 2, rgb565(255, 198, 68));
        gfx_fill_rect(B, vx + 11, vy + 4, 3, 2, rgb565(74, 224, 136));
        gfx_fill_rect(B, vx + 1,  vy + 8, 3, 2, rgb565(68, 194, 255));
        gfx_fill_rect(B, vx + 6,  vy + 8, 3, 2, rgb565(255, 128, 184));
        gfx_fill_rect(B, vx + 11, vy + 8, 3, 2, rgb565(255, 218, 92));
        gfx_fill_rect(B, vx + 1,  vy + 12, 3, 2, rgb565(92, 236, 128));
        gfx_fill_rect(B, vx + 6,  vy + 12, 3, 2, rgb565(242, 118, 72));
        gfx_fill_rect(B, vx + 11, vy + 12, 3, 2, rgb565(82, 216, 255));
        /* Dispensing chute + warm sticker + subtle rust patina at bottom */
        gfx_fill_rect(B, vx + 2, vy + 18, 11, 4, rgb565(30, 34, 44));
        gfx_fill_rect(B, cx + 6, cy + 16, 9, 6, rgb565(222, 112, 68));
        gfx_add_glow(B, vx + 7, vy + 9, 30, 56, 86, 96);
        /* Cozy warm amber hanging lantern tucked on the right upper corner of the vending nook! */
        draw_paper_lantern(B, cx + 19, cy + 6, 3);
    } else if (c->kind == TILE_WALL && h_px > 20) {
        uint16_t mort_l = rgb565(84, 42, 36);
        uint16_t mort_r = rgb565(62, 30, 28);
        for (int row = 8; row < h_px - 4; row += 8) {
            gfx_line(B, cx - hw + 1, cy + row, cx, cy + hh + row, mort_l);
            gfx_line(B, cx, cy + hh + row, cx + hw - 1, cy + row, mort_r);
        }
        if ((c->deco & 1) && !c->neon_col) {
            int wx = (ty == 0) ? (cx + 6) : (cx - 15);
            int wy = cy + 18;
            gfx_fill_rect(B, wx - 1, wy - 1, 10, 12, rgb565(42, 28, 28));
            gfx_fill_rect(B, wx, wy, 8, 10, ((tx + ty) & 1) ? rgb565(228, 174, 96) : rgb565(68, 92, 112));
            gfx_line(B, wx + 4, wy, wx + 4, wy + 9, rgb565(48, 34, 32));
            gfx_hspan(B, wy + 5, wx, wx + 8, rgb565(48, 34, 32));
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
                if (pulse) gfx_add_glow(B, sx + 4, sy + 8, 22, 26, 92, 112);
            } else {
                gfx_fill_rect(B, sx - 2, sy - 2, 11, 26, rgb565(34, 20, 32));
                gfx_fill_rect(B, sx - 1, sy - 1, 9, 24, pulse ? nc : mul565(nc, 165));
                gfx_fill_rect(B, sx + 1, sy + 1, 5, 20, rgb565(255, 232, 246));
                gfx_hspan(B, sy + 4,  sx + 2, sx + 6, nc);
                gfx_hspan(B, sy + 8,  sx + 2, sx + 5, nc);
                gfx_hspan(B, sy + 13, sx + 2, sx + 6, nc);
                gfx_hspan(B, sy + 17, sx + 2, sx + 6, nc);
                if (pulse) {
                    uint8_t r8 = (c->neon_col == 2) ? 112 : (c->neon_col == 3 ? 110 : 28);
                    uint8_t g8 = (c->neon_col == 1) ? 94  : (c->neon_col == 3 ? 72  : 36);
                    uint8_t b8 = (c->neon_col == 1) ? 116 : (c->neon_col == 2 ? 96  : 24);
                    gfx_add_glow(B, sx + 3, sy + 11, 30, r8, g8, b8);
                }
            }
        }
    } else if (c->kind == TILE_ROOF && c->neon_col) {
        uint16_t nc = neon_rgb(c->neon_col);
        gfx_line(B, cx - hw + 1, cy + 1, cx, cy + hh + 1, nc);
        gfx_line(B, cx, cy + hh + 1, cx + hw - 1, cy + 1, nc);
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

static inline void proj3(v3_t v, float *sx, float *sy)
{
    world_iso_project(v.x, v.y, v.z, G.cam_x, G.cam_y, G.cam_z, sx, sy);
}

/* Draw ONE ultra-cute HD-2D anime 3D articulated cat (matching stray_cats_sprite_sheet!) */
static void draw_cat_3d(const band_t *B, const cat_t *c)
{
    const cat_pose_t *p = &c->pose;
    coat_pal_t pal = get_coat_pal(c->coat);

    float cx, cy;
    proj3((v3_t){c->x, c->y, c->z}, &cx, &cy);
    if ((int)cy + 20 < B->y0 || (int)cy - 48 >= B->y1) return;

    /* 1. Soft grounded contact shadow right on the surface below the cat */
    float floor_z = world_height_at(&G.world, c->x, c->y);
    float air_h = fmaxf(0.0f, c->z - floor_z);
    float shx, shy;
    world_iso_project(c->x, c->y, floor_z, G.cam_x, G.cam_y, G.cam_z, &shx, &shy);
    float sh_s = fmaxf(0.45f, 1.0f - air_h * 0.24f);
    gfx_shade_oval(B, (int)shx, (int)shy + 1, (int)(15.0f * sh_s), (int)(7.2f * sh_s), (uint8_t)(112.0f * sh_s));

    /* Project full 3D biomechanical skeleton joints into zoomed HD-2D isometric pixels */
    float pel_x, pel_y, mid_x, mid_y, ch_x, ch_y, nk_x, nk_y, hd_x, hd_y, ns_x, ns_y;
    float el_x, el_y, er_x, er_y;
    proj3(p->pelvis,    &pel_x, &pel_y);
    proj3(p->mid_spine, &mid_x, &mid_y);
    proj3(p->chest,     &ch_x,  &ch_y);
    proj3(p->neck,      &nk_x,  &nk_y);
    proj3(p->head,      &hd_x,  &hd_y);
    proj3(p->nose,      &ns_x,  &ns_y);
    proj3(p->ear_l,     &el_x,  &el_y);
    proj3(p->ear_r,     &er_x,  &er_y);

    /* Gently compact spine/head visually (16%) for plush cute anime proportions while keeping 100% 3D motion! */
    if (!p->curled && c->act != CAT_ACT_STRETCH && c->act != CAT_ACT_JUMP) {
        pel_x = mid_x + (pel_x - mid_x) * 0.84f;
        pel_y = mid_y + (pel_y - mid_y) * 0.84f;
        ch_x  = mid_x + (ch_x  - mid_x) * 0.84f;
        ch_y  = mid_y + (ch_y  - mid_y) * 0.84f;
        hd_x  = ch_x  + (hd_x  - ch_x)  * 0.78f;
        hd_y  = ch_y  + (hd_y  - ch_y)  * 0.82f;
    }

    float lt_x[4], lt_y[4], lm_x[4], lm_y[4], lp_x[4], lp_y[4];
    float leg_d[4];
    for (int i = 0; i < 4; i++) {
        proj3(p->leg_top[i], &lt_x[i], &lt_y[i]);
        proj3(p->leg_mid[i], &lm_x[i], &lm_y[i]);
        proj3(p->leg_paw[i], &lp_x[i], &lp_y[i]);
        if (!p->curled && c->act != CAT_ACT_STRETCH && c->act != CAT_ACT_JUMP) {
            lt_x[i] = mid_x + (lt_x[i] - mid_x) * 0.84f;
            lm_x[i] = mid_x + (lm_x[i] - mid_x) * 0.86f;
            lp_x[i] = mid_x + (lp_x[i] - mid_x) * 0.88f;
        }
        leg_d[i] = p->leg_paw[i].x + p->leg_paw[i].y;
    }

    float tx[5], ty[5];
    float tail_d = 0.0f;
    for (int i = 0; i < 5; i++) {
        proj3(p->tail[i], &tx[i], &ty[i]);
        tail_d += p->tail[i].x + p->tail[i].y;
    }
    tail_d *= 0.2f;
    /* Anchor tail base right to compacted pelvis so it never separates! */
    float tdx = pel_x - tx[0], tdy = pel_y - ty[0];
    for (int i = 0; i < 5; i++) { tx[i] += tdx * 0.65f; ty[i] += tdy * 0.65f; }

    float body_d = p->mid_spine.x + p->mid_spine.y;
    bool plush = (c->coat == CAT_COAT_BLUE || c->coat == CAT_COAT_CALICO);

    /* Fluffy 5-joint spring-physics ringed/tipped anime tail! */
    #define DRAW_TAIL() do { \
        for (int ti = 0; ti < 4; ti++) { \
            float r0 = (plush ? 3.2f : 2.7f) - (float)ti * 0.20f; \
            float r1 = (plush ? 3.2f : 2.7f) - (float)(ti + 1) * 0.20f; \
            uint16_t tc = pal.base; \
            if (c->coat == CAT_COAT_GINGER) { \
                tc = (ti == 3) ? pal.belly : ((ti & 1) ? pal.accent : pal.base); \
            } else if (c->coat == CAT_COAT_SIAMESE) { \
                tc = (ti >= 1) ? pal.accent : pal.base; \
            } else if (c->coat == CAT_COAT_CALICO) { \
                tc = (ti == 1) ? pal.accent : (ti >= 2 ? pal.patch2 : pal.base); \
            } \
            gfx_capsule_outlined(B, tx[ti], ty[ti], tx[ti + 1], ty[ti + 1], r0, r1, tc, pal.outline); \
            if (ti == 3 && c->coat == CAT_COAT_GINGER) { \
                gfx_fill_circle(B, (int)(tx[4] + 0.5f), (int)(ty[4] + 0.5f), 2, pal.belly); \
            } \
        } \
    } while (0)

    /* Articulated 2-segment cute feline legs with plump rounded paw mittens (no '+' oval artifact!) */
    #define DRAW_LEG(li, is_far) do { \
        uint16_t lc = (is_far) ? pal.dark : pal.base; \
        uint16_t pc = (c->coat == CAT_COAT_TUXEDO || c->coat == CAT_COAT_GINGER || c->coat == CAT_COAT_CALICO) \
                    ? pal.belly : (c->coat == CAT_COAT_SIAMESE ? pal.accent : lc); \
        float lr = plush ? 2.7f : 2.4f; \
        gfx_capsule_outlined(B, lt_x[li], lt_y[li], lm_x[li], lm_y[li], lr, lr - 0.30f, lc, pal.outline); \
        gfx_capsule_outlined(B, lm_x[li], lm_y[li], lp_x[li], lp_y[li], lr - 0.35f, lr - 0.45f, lc, pal.outline); \
        int ipx = (int)(lp_x[li] + 0.5f), ipy = (int)(lp_y[li] + 0.5f); \
        gfx_fill_rect(B, ipx - 3, ipy - 1, 6, 3, pal.outline); \
        gfx_hspan(B, ipy - 1, ipx - 1, ipx + 2, pc); \
        gfx_hspan(B, ipy,     ipx - 2, ipx + 2, pc); \
        gfx_hspan(B, ipy + 1, ipx - 1, ipx + 2, pal.outline); \
    } while (0)

    /* 2. Far-side tail */
    if (tail_d < body_d) DRAW_TAIL();

    /* 3. Far-side articulated legs */
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] < body_d) DRAW_LEG(i, true);
        }
    }

    /* 4. Sculpted Plush Cel-Shaded Feline Torso (Pelvis -> Mid-Spine -> Chest) */
    float r_pel = p->curled ? 7.2f : (plush ? 6.2f : 5.6f);
    float r_mid = p->curled ? 7.6f : (plush ? 6.5f : 5.9f);
    float r_ch  = p->curled ? 6.6f : (plush ? 6.0f : 5.4f);

    gfx_capsule(B, pel_x, pel_y, mid_x, mid_y, r_pel + 1.1f, r_mid + 1.1f, pal.outline);
    gfx_capsule(B, mid_x, mid_y, ch_x,  ch_y,  r_mid + 1.1f, r_ch  + 1.1f, pal.outline);
    gfx_capsule(B, pel_x, pel_y, mid_x, mid_y, r_pel, r_mid, pal.dark);
    gfx_capsule(B, mid_x, mid_y, ch_x,  ch_y,  r_mid, r_ch,  pal.dark);
    gfx_capsule(B, pel_x, pel_y - 0.9f, mid_x, mid_y - 1.0f, r_pel * 0.92f, r_mid * 0.92f, pal.base);
    gfx_capsule(B, mid_x, mid_y - 1.0f, ch_x,  ch_y  - 0.9f, r_mid * 0.92f, r_ch  * 0.92f, pal.base);
    gfx_capsule(B, pel_x, pel_y - 2.5f, mid_x, mid_y - 2.7f, r_pel * 0.44f, r_mid * 0.44f, pal.hi);
    gfx_capsule(B, mid_x, mid_y - 2.7f, ch_x,  ch_y  - 2.5f, r_mid * 0.44f, r_ch  * 0.44f, pal.hi);

    /* Coat markings & Rusty's Stray Mini B-12 Backpack! */
    if (c->coat == CAT_COAT_GINGER) {
        gfx_fill_oval(B, (int)ch_x, (int)ch_y + 2, 4, 3, pal.belly);
        float sx1 = (pel_x + mid_x) * 0.5f, sy1 = (pel_y + mid_y) * 0.5f;
        gfx_capsule(B, sx1, sy1 - 3.6f, sx1, sy1 + 1.4f, 1.3f, 1.1f, pal.accent);
        gfx_capsule(B, pel_x, pel_y - 3.2f, pel_x, pel_y + 1.2f, 1.2f, 1.0f, pal.accent);
        gfx_capsule(B, mid_x, mid_y - 3.6f, mid_x, mid_y + 1.6f, 1.3f, 1.1f, pal.accent);

        /* Iconic Stray Mini B-12 Charcoal Harness & Glowing Cyan Backpack! */
        float bkx = (mid_x + ch_x) * 0.5f;
        float bky = (mid_y + ch_y) * 0.5f;
        uint16_t str_c = rgb565(48, 56, 70);
        uint16_t scr_c = c->cmd_active ? rgb565(98, 255, 188) : rgb565(64, 242, 255);
        gfx_capsule(B, bkx, bky - 4.2f, bkx, bky + 4.4f, 1.3f, 1.2f, pal.outline);
        gfx_capsule(B, bkx, bky - 3.8f, bkx, bky + 4.0f, 0.8f, 0.8f, str_c);
        gfx_capsule(B, ch_x, ch_y - 1.5f, bkx, bky - 2.0f, 1.0f, 1.0f, str_c);
        int bx = (int)floorf(bkx + 0.5f), by = (int)floorf(bky - 4.8f);
        gfx_fill_oval(B, bx, by, 5, 4, pal.outline);
        gfx_fill_oval(B, bx, by, 4, 3, rgb565(62, 74, 92));
        gfx_hspan(B, by - 2, bx - 2, bx + 3, rgb565(116, 134, 156));
        gfx_fill_rect(B, bx - 2, by - 1, 4, 2, scr_c);
        gfx_pset(B, bx - 2, by - 1, rgb565(255, 255, 255));
        gfx_add_glow(B, bx, by, 10, 16, 66, 78);
    } else if (c->coat == CAT_COAT_CALICO) {
        gfx_fill_oval(B, (int)pel_x, (int)pel_y - 1, 4, 3, pal.accent);
        gfx_fill_oval(B, (int)mid_x + 1, (int)mid_y - 2, 4, 3, pal.patch2);
        gfx_fill_oval(B, (int)ch_x, (int)ch_y + 2, 4, 3, pal.belly);
    } else if (c->coat == CAT_COAT_TUXEDO) {
        gfx_fill_oval(B, (int)ch_x, (int)ch_y + 2, 4, 3, pal.belly);
    } else if (c->coat == CAT_COAT_BLUE) {
        gfx_fill_oval(B, (int)ch_x, (int)ch_y + 1, 4, 3, pal.belly);
    }

    /* 5. Near-side articulated legs */
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] >= body_d) DRAW_LEG(i, false);
        }
    }

    /* 6. Near-side tail */
    if (tail_d >= body_d) DRAW_TAIL();

    /* 7. Soft plush neck connection */
    gfx_capsule_outlined(B, ch_x, ch_y, hd_x, hd_y, 4.2f, 4.4f, pal.base, pal.outline);

    /* 8. ULTRA-CUTE HD-2D ANIME CAT HEAD (Seamless Ears + Fluffy Cheeks + Big Sparkling Eyes!) */
    int ihx = (int)floorf(hd_x + 0.5f);
    int ihy = (int)floorf(hd_y - 1.2f);
    int hrx = plush ? 9 : 8;
    int hry = 7;

    float face_cam = (p->nose.x - p->head.x) + (p->nose.y - p->head.y);
    float fx_s = ns_x - hd_x;
    if (fx_s < -4.0f) fx_s = -4.0f; else if (fx_s > 4.0f) fx_s = 4.0f;
    float fy_s = (ns_y - hd_y) * 0.38f;
    if (fy_s < -1.4f) fy_s = -1.4f; else if (fy_s > 2.0f) fy_s = 2.0f;

    /* Broad, adorable anime cat ears gently angled outward & SEAMLESSLY fused with head outline! */
    int tw = (int)(c->ear_twitch * 1.2f);
    int elx_t = ihx - 7 + tw;
    int ely_t = ihy - 10 - (c->meow_t > 0.0f ? 1 : 0);
    int erx_t = ihx + 7 + tw;
    int ery_t = ihy - 10 - (c->meow_t > 0.0f ? 1 : 0);
    elx_t = (elx_t * 4 + (int)el_x) / 5;
    erx_t = (erx_t * 4 + (int)er_x) / 5;

    uint16_t lear_c = (c->coat == CAT_COAT_SIAMESE || c->coat == CAT_COAT_CALICO) ? pal.accent : pal.base;
    uint16_t rear_c = (c->coat == CAT_COAT_SIAMESE) ? pal.accent
                    : (c->coat == CAT_COAT_CALICO ? pal.patch2 : pal.base);

    /* PASS A: Full united dark anime ink silhouette (ears + round head + fluffy cheek tufts!) */
    gfx_fill_tri(B, ihx - 9, ihy - 1, ihx - 1, ihy - 7, elx_t - 1, ely_t - 1, pal.outline);
    gfx_fill_tri(B, ihx + 1, ihy - 7, ihx + 9, ihy - 1, erx_t + 1, ery_t - 1, pal.outline);
    gfx_fill_oval(B, ihx, ihy, hrx + 1, hry + 1, pal.outline);
    gfx_fill_tri(B, ihx - hrx - 2, ihy + 2, ihx - hrx + 2, ihy - 1, ihx - hrx + 3, ihy + 5, pal.outline);
    gfx_fill_tri(B, ihx + hrx + 2, ihy + 2, ihx + hrx - 2, ihy - 1, ihx + hrx - 3, ihy + 5, pal.outline);

    /* PASS B: Seamless warm fur fills (no dark seam cutting across ear bases!) */
    gfx_fill_oval(B, ihx, ihy,     hrx, hry,     pal.dark);
    gfx_fill_oval(B, ihx, ihy - 1, hrx, hry - 1, pal.base);
    gfx_fill_tri(B, ihx - hrx - 1, ihy + 2, ihx - hrx + 2, ihy, ihx - hrx + 3, ihy + 4, pal.base);
    gfx_fill_tri(B, ihx + hrx + 1, ihy + 2, ihx + hrx - 2, ihy, ihx + hrx - 3, ihy + 4, pal.base);
    gfx_fill_tri(B, ihx - 8, ihy - 2, ihx - 2, ihy - 6, elx_t, ely_t, lear_c);
    gfx_fill_tri(B, ihx + 2, ihy - 6, ihx + 8, ihy - 2, erx_t, ery_t, rear_c);
    gfx_fill_oval(B, ihx, ihy - 3, hrx - 3, 2, pal.hi);

    bool face_visible = (face_cam > -0.09f) || p->curled;
    if (face_visible) {
        /* Cute soft sakura-pink inner ear triangles */
        gfx_fill_tri(B, ihx - 6, ihy - 3, ihx - 3, ihy - 5, elx_t + 1, ely_t + 2, pal.ear_in);
        gfx_fill_tri(B, ihx + 3, ihy - 5, ihx + 6, ihy - 3, erx_t - 1, ery_t + 2, pal.ear_in);
    }

    /* Forehead / crown coat markings */
    if (c->coat == CAT_COAT_GINGER) {
        gfx_fill_rect(B, ihx - 3, ihy - 6, 1, 3, pal.accent);
        gfx_fill_rect(B, ihx,     ihy - 6, 1, 3, pal.accent);
        gfx_fill_rect(B, ihx + 3, ihy - 6, 1, 3, pal.accent);
        gfx_hspan(B, ihy - 1, ihx - hrx + 1, ihx - hrx + 3, pal.accent);
        gfx_hspan(B, ihy - 1, ihx + hrx - 2, ihx + hrx,     pal.accent);
    } else if (c->coat == CAT_COAT_CALICO) {
        gfx_fill_oval(B, ihx - 4, ihy - 4, 4, 3, pal.accent);
        gfx_fill_oval(B, ihx + 4, ihy - 4, 3, 2, pal.patch2);
    }

    if (face_visible) {
        int fcx = ihx + (int)floorf(fx_s * 0.45f + 0.5f);
        int fcy = ihy + 1 + (int)floorf(fy_s * 0.42f + 0.5f);
        if (fcx < ihx - 2) fcx = ihx - 2; else if (fcx > ihx + 2) fcx = ihx + 2;

        /* Muzzle puff / Siamese cocoa mask / Tuxedo snow-white muzzle */
        if (c->coat == CAT_COAT_SIAMESE) {
            gfx_fill_oval(B, fcx, fcy + 1, 6, 4, pal.accent);
            gfx_fill_oval(B, fcx, fcy + 2, 4, 2, pal.patch2);
        } else if (c->coat == CAT_COAT_TUXEDO) {
            gfx_fill_oval(B, fcx, fcy + 3, 5, 2, pal.belly);
            gfx_fill_tri(B, fcx, fcy - 1, fcx - 3, fcy + 3, fcx + 3, fcy + 3, pal.belly);
        } else {
            gfx_fill_oval(B, fcx, fcy + 2, 5, 2, pal.belly);
        }

        /* Sparkling 2-Tone Anime Eyes (3x3 luminous iris + curved lash + crisp white catchlight!) */
        int esp = (fabsf(fx_s) > 2.8f) ? 3 : 4;
        int ex1 = fcx - esp;
        int ex2 = fcx + esp;
        int ey  = fcy - 1;
        bool happy_sq = (c->act == CAT_ACT_NUZZLE);

        if (p->eye_open > 0.5f && !happy_sq) {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                gfx_hspan(B, ey - 2, ex - 1, ex + 2, pal.outline);
                gfx_pset(B, (ei == 0) ? (ex - 2) : (ex + 2), ey - 1, pal.outline);

                gfx_pset(B, ex - 1, ey - 1, rgb565(255, 255, 255)); /* Pure white anime catchlight! */
                gfx_pset(B, ex,     ey - 1, pal.outline);
                gfx_pset(B, ex + 1, ey - 1, pal.eye_dk);

                gfx_pset(B, ex - 1, ey,     pal.eye);
                gfx_pset(B, ex,     ey,     pal.outline);
                gfx_pset(B, ex + 1, ey,     pal.eye);

                gfx_pset(B, ex - 1, ey + 1, pal.eye_hi);
                gfx_pset(B, ex,     ey + 1, pal.eye);
                gfx_pset(B, ex + 1, ey + 1, pal.eye_hi);
            }
        } else if (happy_sq) {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                gfx_pset(B, ex - 1, ey,     pal.outline);
                gfx_pset(B, ex,     ey - 1, pal.outline);
                gfx_pset(B, ex + 1, ey,     pal.outline);
            }
        } else {
            for (int ei = 0; ei < 2; ei++) {
                int ex = (ei == 0) ? ex1 : ex2;
                gfx_pset(B, ex - 1, ey,     pal.outline);
                gfx_pset(B, ex,     ey + 1, pal.outline);
                gfx_pset(B, ex + 1, ey,     pal.outline);
            }
        }

        /* Soft rosy anime cheek blush */
        if (c->mood > 0.72f || c->act == CAT_ACT_NUZZLE || c->act == CAT_ACT_SLEEP || c->meow_t > 0.05f) {
            gfx_hspan_alpha(B, ey + 2, ex1 - 2, ex1,     pal.blush, 175);
            gfx_hspan_alpha(B, ey + 2, ex2 + 1, ex2 + 3, pal.blush, 175);
        }

        /* Tiny sweet pink button nose + gentle anime ':3' cat smile (or open meow mouth / tongue blep!) */
        uint16_t smile_c = blend565(pal.outline, pal.dark, 70);
        gfx_hspan(B, fcy + 1, fcx, fcx + 2, pal.nose);
        if (p->mouth_open > 0.2f || (c->act == CAT_ACT_JUMP && c->jphase == CAT_JUMP_AIR)) {
            gfx_fill_rect(B, fcx - 1, fcy + 2, 3, 2, pal.outline);
            gfx_fill_rect(B, fcx,     fcy + 2, 2, 2, rgb565(246, 114, 134));
            gfx_pset(B, fcx, fcy + 2, rgb565(255, 198, 206));
        } else if (c->act == CAT_ACT_GROOM) {
            gfx_pset(B, fcx - 1, fcy + 2, smile_c);
            gfx_pset(B, fcx + 1, fcy + 2, smile_c);
            gfx_fill_rect(B, fcx, fcy + 2, 2, 2, rgb565(248, 128, 148));
        } else {
            gfx_pset(B, fcx - 1, fcy + 2, smile_c);
            gfx_pset(B, fcx,     fcy + 2, pal.nose);
            gfx_pset(B, fcx + 1, fcy + 2, smile_c);
            gfx_pset(B, fcx - 2, fcy + 2, pal.belly);
        }

        /* Delicate airy anime whiskers */
        uint16_t wh_c = rgb565(255, 248, 238);
        gfx_hspan_alpha(B, fcy + 1, ihx - hrx - 3, ihx - hrx,     wh_c, 150);
        gfx_hspan_alpha(B, fcy + 3, ihx - hrx - 2, ihx - hrx + 1, wh_c, 130);
        gfx_hspan_alpha(B, fcy + 1, ihx + hrx + 1, ihx + hrx + 4, wh_c, 150);
        gfx_hspan_alpha(B, fcy + 3, ihx + hrx,     ihx + hrx + 3, wh_c, 130);
    } else {
        gfx_fill_rect(B, ihx - 2, ihy - 4, 1, 4, pal.accent);
        gfx_fill_rect(B, ihx,     ihy - 5, 1, 5, pal.accent);
        gfx_fill_rect(B, ihx + 2, ihy - 4, 1, 4, pal.accent);
    }

    /* Clean uncluttered HD-2D diorama: ONLY show speech bubble when actually meowing! */
    if (c->meow_t > 0.05f) {
        int my = ihy - 22;
        if (my < 28) my = 28;
        gfx_glass_pill(B, ihx - 16, my, 32, 10, rgb565(28, 24, 42),
                       c->is_player ? rgb565(88, 242, 255) : rgb565(255, 206, 102), 220);
        gfx_text_centered(B, "MEOW!", ihx, my + 2, rgb565(255, 250, 238), 1);
    }

    #undef DRAW_TAIL
    #undef DRAW_LEG
}

/* Cute Rounded Twin-Antenna B-12 Micro-Drone Companion with Cyan Sparkle Trail! */
static void draw_drone_3d(const band_t *B)
{
    float sx, sy;
    world_iso_project(G.drone_x, G.drone_y, G.drone_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
    int dx = (int)floorf(sx + 0.5f), dy = (int)floorf(sy + 0.5f);
    if (dy + 16 < B->y0 || dy - 16 >= B->y1) return;

    uint16_t eye = G.listening ? rgb565(255, 220, 74)
                 : (G.drone_pulse > 0.0f ? rgb565(104, 255, 182) : rgb565(82, 246, 255));
    uint16_t ink = rgb565(30, 36, 52);

    gfx_add_glow(B, dx, dy, G.listening ? 18 : 13,
                 G.listening ? 88 : 24, G.listening ? 72 : 84, G.listening ? 22 : 104);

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

/* HD-2D Overhead Warm Edison String Lights, Golden Alley Sunbeams, Bokeh Dust Motes & Particles! */
static void draw_atmosphere_and_fx(const band_t *B)
{
    /* 1. Overhead hanging Kowloon Edison string light wire draped across upper alley arch! */
    if (B->y0 < 52 && B->y1 > 22) {
        for (int i = 0; i < 6; i++) {
            int x0 = 42 + i * 24;
            int x1 = 42 + (i + 1) * 24;
            int y0 = 27 + (int)(sinf((float)i * 3.14159f / 6.0f) * 14.0f);
            int y1 = 27 + (int)(sinf((float)(i + 1) * 3.14159f / 6.0f) * 14.0f);
            gfx_line(B, x0, y0, x1, y1, rgb565(36, 30, 38));
            if (i > 0) {
                gfx_fill_circle(B, x0, y0 + 2, 2, rgb565(255, 212, 108));
                gfx_pset(B, x0, y0 + 1, rgb565(255, 252, 232));
                gfx_add_glow(B, x0, y0 + 2, 10, 74, 48, 16);
            }
        }
    }

    /* 2. Soft diagonal warm golden HD-2D volumetric light shaft from upper-left Kowloon alley! */
    for (int y = B->y0; y < B->y1; y++) {
        int beam_c = 54 + (y * 74) / LH;
        int half_w = 26 + (y * 14) / LH;
        int x0 = beam_c - half_w;
        int x1 = beam_c + half_w;
        if (x0 < 0) x0 = 0;
        if (x1 > LW) x1 = LW;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int fade_y = 255 - (y * 115) / LH;
        for (int x = x0; x < x1; x++) {
            int d = abs(x - beam_c);
            int w = ((half_w - d) * fade_y) / (half_w * 10);
            if (w > 0) {
                row[x] = add565(row[x], w + (w >> 1), w, w >> 2);
            }
        }
    }

    /* 3. Twinkling golden HD-2D floating dust / bokeh motes! */
    for (int i = 0; i < 14; i++) {
        float ph = G.t * 0.45f + (float)i * 0.87f;
        int mx = 30 + ((i * 37 + (int)(sinf(ph * 0.7f) * 14.0f)) % 172);
        int my = 26 + ((i * 53 + 220 - (int)fmodf(G.t * 8.0f + (float)i * 19.0f, 180.0f)) % 180);
        if (my + 2 < B->y0 || my - 2 >= B->y1) continue;
        float tw = 0.45f + 0.55f * sinf(ph * 2.6f);
        uint8_t al = (uint8_t)(tw * 190.0f);
        uint16_t col = (i & 1) ? rgb565(255, 232, 148) : rgb565(184, 246, 255);
        gfx_pset_alpha(B, mx, my, col, al);
        if (tw > 0.78f) {
            gfx_pset_alpha(B, mx - 1, my, col, al >> 1);
            gfx_pset_alpha(B, mx + 1, my, col, al >> 1);
        }
    }

    /* 4. Delicate optional diagonal alley rain droplets */
    if (G.save.rain_on) {
        uint16_t rcol = rgb565(142, 198, 232);
        for (int i = 0; i < 14; i++) {
            float ph = fmodf(G.t * 1.40f + (float)i * 0.273f, 1.0f);
            int rx = ((i * 53 + 19) % 190) + 21 - (int)(ph * 26.0f);
            int ry = (int)(ph * 212.0f) + 10;
            if (ry + 6 < B->y0 || ry >= B->y1) continue;
            gfx_pset_alpha(B, rx,     ry,     rcol, 68);
            gfx_pset_alpha(B, rx - 1, ry + 2, rcol, 92);
            gfx_pset_alpha(B, rx - 2, ry + 4, rcol, 58);
        }
    }

    /* 5. Tap target 3D ground ripple */
    if (G.tap_ring_t > 0.0f) {
        float sx, sy;
        world_iso_project(G.tap_ring_x, G.tap_ring_y, G.tap_ring_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
        int r = (int)((1.0f - G.tap_ring_t / 0.65f) * 13.0f) + 3;
        gfx_ring(B, (int)sx, (int)sy, r, rgb565(104, 246, 255));
    }

    /* 6. Floating anime particles */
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

    /* 7. Subtle HD-2D circular diorama outer rim vignette (r = 98..114) */
    for (int y = B->y0; y < B->y1; y++) {
        int dy = y - LC;
        int dy2 = dy * dy;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = 0; x < LW; x++) {
            int dx = x - LC;
            int d2 = dx * dx + dy2;
            if (d2 > 9604 && d2 < VIEW_R * VIEW_R) {
                int over = (d2 - 9604) * 110 / (VIEW_R * VIEW_R - 9604);
                row[x] = mul565(row[x], (uint16_t)(256 - over));
            }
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
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t t = (uint8_t)(y * 255 / LH);
        uint16_t bg = blend565(rgb565(58, 46, 54), rgb565(26, 26, 44), t);
        gfx_hspan(B, y, 0, LW, bg);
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
