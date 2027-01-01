// NEON STRAY — True Depth-Sorted 3D Isometric Pixel-Art Renderer (Walled Alley 99 + Articulated 3D Cats).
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
    uint16_t outline;
    uint16_t dark;
    uint16_t base;
    uint16_t hi;
    uint16_t accent;    /* Stripes / patches / Siamese points */
    uint16_t belly;     /* Chin / chest / paws */
    uint16_t ear_in;
    uint16_t eye;
    uint16_t nose;
} coat_pal_t;

static coat_pal_t get_coat_pal(cat_coat_t coat)
{
    switch (coat) {
    case CAT_COAT_GINGER: /* RUSTY — Classic Stray vibrant orange marmalade tabby! */
        return (coat_pal_t){
            .outline = rgb565(34, 18, 12),
            .dark    = rgb565(172, 74, 24),
            .base    = rgb565(236, 124, 42),
            .hi      = rgb565(255, 168, 76),
            .accent  = rgb565(146, 54, 16),
            .belly   = rgb565(252, 226, 184),
            .ear_in  = rgb565(246, 152, 152),
            .eye     = rgb565(104, 242, 124),
            .nose    = rgb565(244, 134, 136),
        };
    case CAT_COAT_CALICO: /* MOCHI — Crisp white + ginger + charcoal calico! */
        return (coat_pal_t){
            .outline = rgb565(24, 22, 34),
            .dark    = rgb565(184, 184, 198),
            .base    = rgb565(242, 240, 236),
            .hi      = rgb565(255, 255, 252),
            .accent  = rgb565(232, 118, 38),
            .belly   = rgb565(56, 50, 62), /* Charcoal calico patch! */
            .ear_in  = rgb565(248, 164, 174),
            .eye     = rgb565(252, 206, 62),
            .nose    = rgb565(246, 148, 162),
        };
    case CAT_COAT_TUXEDO: /* SHADOW — Sleek obsidian tuxedo w/ snowy paws & emerald eyes! */
        return (coat_pal_t){
            .outline = rgb565(10, 10, 18),
            .dark    = rgb565(24, 28, 44),
            .base    = rgb565(42, 46, 68),
            .hi      = rgb565(72, 78, 108),
            .accent  = rgb565(20, 22, 36),
            .belly   = rgb565(244, 246, 252),
            .ear_in  = rgb565(178, 114, 138),
            .eye     = rgb565(78, 252, 142),
            .nose    = rgb565(224, 142, 160),
        };
    case CAT_COAT_BLUE: /* BLUE — Plush silver-slate Russian Blue! */
        return (coat_pal_t){
            .outline = rgb565(22, 28, 40),
            .dark    = rgb565(82, 98, 122),
            .base    = rgb565(126, 146, 174),
            .hi      = rgb565(172, 192, 218),
            .accent  = rgb565(94, 112, 138),
            .belly   = rgb565(186, 204, 226),
            .ear_in  = rgb565(212, 152, 166),
            .eye     = rgb565(252, 218, 76),
            .nose    = rgb565(92, 98, 118),
        };
    case CAT_COAT_SIAMESE: /* CREAM — Warm ivory Siamese w/ chocolate points & sapphire eyes! */
    default:
        return (coat_pal_t){
            .outline = rgb565(34, 22, 18),
            .dark    = rgb565(184, 158, 126),
            .base    = rgb565(238, 222, 192),
            .hi      = rgb565(252, 242, 218),
            .accent  = rgb565(92, 62, 46), /* Seal points on face/ears/tail/paws */
            .belly   = rgb565(248, 238, 216),
            .ear_in  = rgb565(166, 118, 108),
            .eye     = rgb565(82, 196, 255),
            .nose    = rgb565(74, 48, 38),
        };
    }
}

static uint16_t neon_rgb(uint8_t nc)
{
    switch (nc) {
    case 1: return rgb565(58, 232, 255);  /* Cyberpunk cyan */
    case 2: return rgb565(252, 72, 176);  /* Neon magenta-pink */
    case 3: return rgb565(255, 188, 64);  /* Warm Kowloon amber */
    case 4: return rgb565(72, 238, 138);  /* Acid emerald */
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
    /* Add visible 3D alley tiles (cull tiles well outside circular 232x232 viewport!) */
    for (int ty = 0; ty < WORLD_H; ty++) {
        for (int tx = 0; tx < WORLD_W; tx++) {
            float sx, sy;
            world_iso_project((float)tx + 0.5f, (float)ty + 0.5f, G.world.cells[ty][tx].z,
                              G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
            if (sx < -42.0f || sx > (float)LW + 42.0f || sy < -78.0f || sy > (float)LH + 78.0f) continue;
            if (s_nlist < MAX_DRW) {
                /* Floor/tile depth sorts slightly behind entities standing on top of the same cell! */
                float d = (float)tx + (float)ty + 0.50f + G.world.cells[ty][tx].z * 0.04f;
                s_list[s_nlist++] = (drw_item_t){d, DRW_TILE, (int16_t)tx, (int16_t)ty};
            }
        }
    }
    /* Knockable 3D bottles */
    for (int i = 0; i < G.world.nbottles; i++) {
        const bottle_t *b = &G.world.bottles[i];
        float d = b->x + b->y + 0.35f + b->z * 0.14f;
        if (s_nlist < MAX_DRW) s_list[s_nlist++] = (drw_item_t){d, DRW_BOTTLE, (int16_t)i, 0};
    }
    /* All 5 articulated 3D cats */
    for (int i = 0; i < CAT_COUNT; i++) {
        const cat_t *c = &G.cats[i];
        float d = c->x + c->y + 0.42f + c->z * 0.15f;
        if (s_nlist < MAX_DRW) s_list[s_nlist++] = (drw_item_t){d, DRW_CAT, (int16_t)i, 0};
    }
    /* Orbiting B-12 buddy drone */
    if (s_nlist < MAX_DRW) {
        float d = G.drone_x + G.drone_y + 0.50f + G.drone_z * 0.15f;
        s_list[s_nlist++] = (drw_item_t){d, DRW_DRONE, 0, 0};
    }
    qsort(s_list, (size_t)s_nlist, sizeof(drw_item_t), cmp_drw);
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

    /* Quick band visibility reject */
    int top_y = cy - hh - 10;
    int bot_y = cy + hh + h_px + 6;
    if (bot_y < B->y0 || top_y >= B->y1) return;

    uint16_t top_c = rgb565(32, 34, 52);
    uint16_t rim_c = rgb565(46, 50, 74);
    uint16_t l_top = rgb565(26, 28, 44), l_bot = rgb565(14, 16, 28);
    uint16_t r_top = rgb565(18, 20, 34), r_bot = rgb565(10, 11, 20);

    switch ((tile_kind_t)c->kind) {
    case TILE_ALLEY: {
        bool alt = ((tx + ty) & 1) != 0;
        top_c = alt ? rgb565(34, 36, 56) : rgb565(28, 30, 48);
        rim_c = rgb565(44, 48, 72);
        gfx_iso_diamond(B, cx, cy, hw, hh, top_c, rim_c);
        if ((c->deco & 3) == 0) {
            gfx_hspan(B, cy, cx - 5, cx + 4, rgb565(22, 24, 38));
        }
        return;
    }
    case TILE_PUDDLE: {
        top_c = rgb565(22, 30, 52);
        rim_c = rgb565(40, 54, 82);
        gfx_iso_diamond(B, cx, cy, hw, hh, top_c, rim_c);
        /* Shimmering cyberpunk neon reflection in rain puddle! */
        uint16_t nc = neon_rgb(c->neon_col ? c->neon_col : 1);
        float sh = sinf(G.t * 3.2f + (float)(tx * 2 + ty));
        int ox = (int)(sh * 2.5f);
        gfx_fill_oval(B, cx, cy, 11, 5, blend565(rgb565(14, 24, 46), nc, 88));
        gfx_hspan(B, cy - 1, cx - 5 + ox, cx + 4 + ox, blend565(nc, rgb565(255, 255, 255), 75));
        gfx_hspan(B, cy + 2, cx - 3 - ox, cx + 5 - ox, nc);
        return;
    }
    case TILE_RUG: {
        gfx_iso_diamond(B, cx, cy + 1, hw, hh, rgb565(30, 32, 50), rgb565(44, 46, 70));
        uint16_t rc = (c->neon_col == 2) ? rgb565(168, 48, 96)
                    : (c->neon_col == 3) ? rgb565(174, 112, 42) : rgb565(42, 134, 152);
        gfx_iso_diamond(B, cx, cy, hw - 4, hh - 2, rc, rgb565(238, 198, 114));
        gfx_iso_diamond(B, cx, cy, hw - 9, hh - 4, rgb565(226, 178, 92), rc);
        return;
    }
    case TILE_CRATE:
        top_c = rgb565(138, 92, 54); rim_c = rgb565(178, 126, 78);
        l_top = rgb565(108, 68, 38); l_bot = rgb565(68, 42, 24);
        r_top = rgb565(82, 50, 28);  r_bot = rgb565(50, 30, 18);
        break;
    case TILE_DUMPSTER:
        top_c = rgb565(44, 96, 78);  rim_c = rgb565(74, 142, 114);
        l_top = rgb565(34, 78, 64);  l_bot = rgb565(20, 48, 40);
        r_top = rgb565(26, 58, 48);  r_bot = rgb565(14, 34, 30);
        break;
    case TILE_AC_UNIT:
        top_c = rgb565(126, 138, 156); rim_c = rgb565(178, 194, 214);
        l_top = rgb565(94, 106, 124);  l_bot = rgb565(52, 60, 74);
        r_top = rgb565(74, 84, 100);   r_bot = rgb565(40, 46, 58);
        break;
    case TILE_VENDING:
        top_c = rgb565(54, 72, 112);   rim_c = rgb565(94, 224, 255);
        l_top = rgb565(42, 58, 94);    l_bot = rgb565(24, 32, 56);
        r_top = rgb565(32, 44, 76);    r_bot = rgb565(18, 24, 44);
        break;
    case TILE_AWNING:
        top_c = (c->neon_col == 2) ? rgb565(132, 48, 96) : rgb565(44, 96, 124);
        rim_c = neon_rgb(c->neon_col ? c->neon_col : 1);
        l_top = rgb565(52, 48, 72); l_bot = rgb565(28, 26, 42);
        r_top = rgb565(38, 36, 58); r_bot = rgb565(20, 20, 34);
        break;
    case TILE_PIPE:
        /* Elevated metallic catwalk pipe on slim struts! */
        gfx_iso_diamond(B, cx, cy + h_px, hw, hh, rgb565(28, 30, 48), rgb565(38, 42, 64));
        gfx_fill_rect(B, cx - 2, cy + 4, 4, h_px - 2, rgb565(58, 66, 84));
        gfx_iso_left_face(B, cx, cy, hw - 4, hh - 2, 5, rgb565(154, 118, 68), rgb565(92, 68, 38));
        gfx_iso_right_face(B, cx, cy, hw - 4, hh - 2, 5, rgb565(120, 90, 50), rgb565(72, 52, 28));
        gfx_iso_diamond(B, cx, cy, hw - 4, hh - 2, rgb565(188, 146, 86), rgb565(242, 202, 130));
        return;
    case TILE_ROOF:
        top_c = rgb565(56, 62, 86);  rim_c = rgb565(92, 102, 134);
        l_top = rgb565(42, 44, 66);  l_bot = rgb565(22, 24, 38);
        r_top = rgb565(32, 34, 52);  r_bot = rgb565(16, 18, 30);
        break;
    case TILE_SLEEP_BOX:
        if (c->z > 0.5f) {
            /* Rooftop / balcony base beneath sleep cushion */
            gfx_iso_left_face(B, cx, cy, hw, hh, h_px, rgb565(44, 46, 68), rgb565(22, 24, 38));
            gfx_iso_right_face(B, cx, cy, hw, hh, h_px, rgb565(34, 36, 54), rgb565(16, 18, 30));
            gfx_iso_diamond(B, cx, cy, hw, hh, rgb565(56, 62, 86), rgb565(92, 102, 134));
        } else {
            gfx_iso_diamond(B, cx, cy + 2, hw, hh, rgb565(30, 32, 50), rgb565(42, 46, 68));
        }
        /* Cozy Stray cardboard box with warm amber cushion inside! */
        gfx_iso_left_face(B, cx, cy - 2, hw - 5, hh - 2, 5, rgb565(164, 118, 72), rgb565(116, 80, 46));
        gfx_iso_right_face(B, cx, cy - 2, hw - 5, hh - 2, 5, rgb565(134, 94, 54), rgb565(92, 62, 34));
        gfx_iso_diamond(B, cx, cy - 2, hw - 5, hh - 2, rgb565(196, 146, 92), rgb565(226, 178, 120));
        gfx_fill_oval(B, cx, cy - 2, 8, 4, rgb565(234, 144, 88));
        return;
    case TILE_WALL:
        /* Only draw back perimeter walls tall; front walls low rim so they never block the view! */
        if (tx == WORLD_W - 1 || ty == WORLD_H - 1) {
            h_px = 6;
            cy += (int)(c->z * ISO_Z_STEP) - h_px;
        }
        top_c = rgb565(38, 34, 58);  rim_c = rgb565(66, 60, 96);
        l_top = rgb565(44, 38, 66);  l_bot = rgb565(20, 18, 34);
        r_top = rgb565(32, 28, 52);  r_bot = rgb565(14, 12, 26);
        break;
    }

    gfx_iso_left_face(B, cx, cy, hw, hh, h_px, l_top, l_bot);
    gfx_iso_right_face(B, cx, cy, hw, hh, h_px, r_top, r_bot);
    gfx_iso_diamond(B, cx, cy, hw, hh, top_c, rim_c);

    /* Cyberpunk Stray Architectural Details (AC fans, glowing vending glass, neon signs!) */
    if (c->kind == TILE_AC_UNIT) {
        /* Spinning pixel AC fan grille on right face + blinking green LED */
        int fx = cx + 8, fy = cy + 12;
        gfx_fill_circle(B, fx, fy, 5, rgb565(26, 30, 42));
        bool spin = ((int)(G.t * 10.0f) & 1) != 0;
        if (spin) {
            gfx_line(B, fx - 3, fy, fx + 3, fy, rgb565(94, 108, 126));
            gfx_line(B, fx, fy - 3, fx, fy + 3, rgb565(94, 108, 126));
        } else {
            gfx_line(B, fx - 2, fy - 2, fx + 2, fy + 2, rgb565(94, 108, 126));
            gfx_line(B, fx - 2, fy + 2, fx + 2, fy - 2, rgb565(94, 108, 126));
        }
        gfx_pset(B, cx - 8, cy + 8, ((int)(G.t * 2.0f) & 1) ? rgb565(64, 248, 132) : rgb565(24, 90, 52));
    } else if (c->kind == TILE_VENDING) {
        /* Glowing cyan cyberpunk vending display panel! */
        gfx_fill_rect(B, cx - 12, cy + 8, 9, 13, rgb565(34, 198, 242));
        gfx_fill_rect(B, cx - 11, cy + 10, 7, 2, rgb565(255, 112, 186));
        gfx_fill_rect(B, cx - 11, cy + 14, 7, 2, rgb565(255, 224, 86));
        gfx_fill_rect(B, cx - 11, cy + 18, 7, 2, rgb565(120, 255, 174));
        gfx_add_glow(B, cx - 8, cy + 14, 18, 24, 76, 98);
    } else if (c->kind == TILE_CRATE) {
        gfx_line(B, cx - hw + 2, cy + 3, cx - 2, cy + hh + h_px - 3, rgb565(74, 44, 22));
        gfx_line(B, cx + 2, cy + hh + 2, cx + hw - 2, cy + h_px - 2, rgb565(52, 32, 16));
    } else if (c->neon_col && (c->kind == TILE_WALL || c->kind == TILE_ROOF || c->kind == TILE_AWNING)) {
        uint16_t nc = neon_rgb(c->neon_col);
        bool pulse = ((int)(G.t * 2.4f + (float)tx) & 3) != 0;
        if (c->kind == TILE_WALL && h_px > 20) {
            /* Bright vertical hanging Kowloon cyberpunk neon signboard with atmospheric alley bloom! */
            int sx = (ty == 0) ? (cx + 6) : (cx - 11);
            int sy = cy + 12;
            gfx_fill_rect(B, sx - 2, sy - 2, 9, 24, rgb565(14, 12, 26));
            gfx_fill_rect(B, sx, sy, 5, 20, pulse ? nc : mul565(nc, 165));
            gfx_fill_rect(B, sx + 2, sy + 2, 1, 16, rgb565(255, 255, 255));
            if (pulse) {
                uint8_t r8 = (c->neon_col == 2) ? 115 : (c->neon_col == 3 ? 110 : 28);
                uint8_t g8 = (c->neon_col == 1) ? 95  : (c->neon_col == 3 ? 78  : 30);
                uint8_t b8 = (c->neon_col == 1) ? 120 : (c->neon_col == 2 ? 96  : 22);
                gfx_add_glow(B, sx + 2, sy + 10, 28, r8, g8, b8);
            }
        } else {
            /* Glowing neon edge trim strip along rooftop / awning lip! */
            gfx_line(B, cx - hw + 1, cy + 1, cx, cy + hh + 1, nc);
            gfx_line(B, cx, cy + hh + 1, cx + hw - 1, cy + 1, nc);
        }
    }
}

static void draw_bottle_3d(const band_t *B, const bottle_t *b)
{
    float sx, sy;
    world_iso_project(b->x, b->y, b->z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
    int bx = (int)floorf(sx + 0.5f);
    int by = (int)floorf(sy + 0.5f);
    if (by + 8 < B->y0 || by - 14 >= B->y1) return;

    float fz = world_height_at(&G.world, b->x, b->y);
    float shx, shy;
    world_iso_project(b->x, b->y, fz, G.cam_x, G.cam_y, G.cam_z, &shx, &shy);
    gfx_shade_oval(B, (int)shx, (int)shy, 4, 2, 110);

    uint16_t col = (b->color == 0) ? rgb565(64, 232, 255)
                 : (b->color == 1) ? rgb565(252, 82, 178)
                 : (b->color == 2) ? rgb565(255, 190, 62) : rgb565(96, 242, 128);
    uint16_t dk = mul565(col, 150);

    if (b->knocked) {
        /* Tumbling horizontal can! */
        float c = cosf(b->spin), s = sinf(b->spin);
        gfx_capsule_outlined(B, sx - c * 3.0f, sy - 2.0f - s * 2.0f,
                             sx + c * 3.0f, sy - 2.0f + s * 2.0f, 2.0f, 2.0f, col, rgb565(18, 16, 28));
    } else {
        /* Perched upright glowing neon soda can / paint bottle */
        gfx_fill_rect(B, bx - 3, by - 8, 6, 8, rgb565(18, 16, 28));
        gfx_fill_rect(B, bx - 2, by - 7, 4, 6, col);
        gfx_fill_rect(B, bx,     by - 7, 2, 6, dk);
        gfx_hspan(B, by - 7, bx - 2, bx + 2, rgb565(245, 250, 255));
        gfx_pset(B, bx - 1, by - 5, rgb565(255, 255, 255));
    }
}

static inline void proj3(v3_t v, float *sx, float *sy)
{
    world_iso_project(v.x, v.y, v.z, G.cam_x, G.cam_y, G.cam_z, sx, sy);
}

/* Draw ONE full 3D articulated pixel-art cat with true per-limb depth sorting! */
static void draw_cat_3d(const band_t *B, const cat_t *c)
{
    const cat_pose_t *p = &c->pose;
    coat_pal_t pal = get_coat_pal(c->coat);

    float cx, cy;
    proj3((v3_t){c->x, c->y, c->z}, &cx, &cy);
    if ((int)cy + 14 < B->y0 || (int)cy - 36 >= B->y1) return;

    /* 1. Ground contact shadow directly on the surface below the cat (shrinks smoothly in mid-air!) */
    float floor_z = world_height_at(&G.world, c->x, c->y);
    float air_h = fmaxf(0.0f, c->z - floor_z);
    float shx, shy;
    world_iso_project(c->x, c->y, floor_z, G.cam_x, G.cam_y, G.cam_z, &shx, &shy);
    float sh_s = fmaxf(0.45f, 1.0f - air_h * 0.25f);
    gfx_shade_oval(B, (int)shx, (int)shy + 1, (int)(11.0f * sh_s), (int)(5.5f * sh_s), (uint8_t)(122.0f * sh_s));

    /* Project all 3D skeleton joints into 232x232 isometric pixel coordinates */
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

    float lt_x[4], lt_y[4], lm_x[4], lm_y[4], lp_x[4], lp_y[4];
    float leg_d[4];
    for (int i = 0; i < 4; i++) {
        proj3(p->leg_top[i], &lt_x[i], &lt_y[i]);
        proj3(p->leg_mid[i], &lm_x[i], &lm_y[i]);
        proj3(p->leg_paw[i], &lp_x[i], &lp_y[i]);
        leg_d[i] = p->leg_paw[i].x + p->leg_paw[i].y;
    }

    float tx[5], ty[5];
    float tail_d = 0.0f;
    for (int i = 0; i < 5; i++) {
        proj3(p->tail[i], &tx[i], &ty[i]);
        tail_d += p->tail[i].x + p->tail[i].y;
    }
    tail_d *= 0.2f;

    float body_d = p->mid_spine.x + p->mid_spine.y;
    float head_d = p->head.x + p->head.y;

    /* Helper macro to draw the 5-joint spring-physics tail */
    #define DRAW_TAIL() do { \
        for (int ti = 0; ti < 4; ti++) { \
            float r0 = 2.0f - (float)ti * 0.22f; \
            float r1 = 2.0f - (float)(ti + 1) * 0.22f; \
            uint16_t tc = (c->coat == CAT_COAT_SIAMESE && ti >= 2) ? pal.accent \
                        : (c->coat == CAT_COAT_CALICO && ti >= 2)  ? pal.belly \
                        : ((c->coat == CAT_COAT_GINGER && (ti & 1)) ? pal.accent : pal.base); \
            gfx_capsule_outlined(B, tx[ti], ty[ti], tx[ti + 1], ty[ti + 1], r0, r1, tc, pal.outline); \
        } \
    } while (0)

    /* Helper macro to draw one 2-segment articulated leg (darkened slightly if far-side for 3D depth!) */
    #define DRAW_LEG(li, is_far) do { \
        uint16_t lc = (is_far) ? pal.dark : pal.base; \
        uint16_t pc = (c->coat == CAT_COAT_TUXEDO || c->coat == CAT_COAT_GINGER) ? pal.belly \
                    : (c->coat == CAT_COAT_SIAMESE ? pal.accent : lc); \
        gfx_capsule_outlined(B, lt_x[li], lt_y[li], lm_x[li], lm_y[li], 2.1f, 1.7f, lc, pal.outline); \
        gfx_capsule_outlined(B, lm_x[li], lm_y[li], lp_x[li], lp_y[li], 1.6f, 1.5f, lc, pal.outline); \
        gfx_fill_circle(B, (int)(lp_x[li] + 0.5f), (int)(lp_y[li] + 0.5f), 2, pc); \
    } while (0)

    /* 2. Far-side tail (if behind torso) */
    if (tail_d < body_d) DRAW_TAIL();

    /* 3. Far-side legs (depth < body_d) */
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] < body_d) DRAW_LEG(i, true);
        }
    }

    /* 4. Flexible 3-point sculpted lithe feline torso (Pelvis -> Mid-Spine -> Chest) */
    float r_pel = p->curled ? 4.9f : 3.9f;
    float r_mid = p->curled ? 5.3f : 4.2f;
    float r_ch  = p->curled ? 4.5f : 3.9f;
    /* Draw outer ink silhouette first, then warm fur body, then coat markings + highlight! */
    gfx_capsule(B, pel_x, pel_y, mid_x, mid_y, r_pel + 1.0f, r_mid + 1.0f, pal.outline);
    gfx_capsule(B, mid_x, mid_y, ch_x,  ch_y,  r_mid + 1.0f, r_ch  + 1.0f, pal.outline);

    gfx_capsule(B, pel_x, pel_y, mid_x, mid_y, r_pel, r_mid, pal.base);
    gfx_capsule(B, mid_x, mid_y, ch_x,  ch_y,  r_mid, r_ch,  pal.base);

    /* Top sunlight / neon rim highlight along spine */
    gfx_capsule(B, pel_x, pel_y - 1.6f, mid_x, mid_y - 1.8f, r_pel * 0.48f, r_mid * 0.48f, pal.hi);
    gfx_capsule(B, mid_x, mid_y - 1.8f, ch_x,  ch_y  - 1.6f, r_mid * 0.48f, r_ch  * 0.48f, pal.hi);

    /* Coat-specific markings: Ginger stripes, Calico patches, Tuxedo white bib, Rusty's cyan Stray harness! */
    if (c->coat == CAT_COAT_GINGER) {
        gfx_capsule(B, (pel_x + mid_x) * 0.5f, (pel_y + mid_y) * 0.5f - 2.2f,
                    (pel_x + mid_x) * 0.5f, (pel_y + mid_y) * 0.5f + 1.5f, 1.0f, 1.0f, pal.accent);
        gfx_capsule(B, mid_x, mid_y - 2.5f, mid_x, mid_y + 1.5f, 1.1f, 1.1f, pal.accent);
        /* Iconic Stray cyan B-12 shoulder harness strap on Rusty so player always spots their cat! */
        uint16_t hcol = c->cmd_active ? rgb565(96, 255, 198) : rgb565(58, 224, 255);
        gfx_capsule(B, ch_x, ch_y - 3.4f, ch_x, ch_y + 2.8f, 1.05f, 1.05f, hcol);
        gfx_pset(B, (int)ch_x, (int)ch_y - 2, rgb565(255, 255, 255));
    } else if (c->coat == CAT_COAT_CALICO) {
        gfx_fill_circle(B, (int)pel_x, (int)pel_y - 1, 3, pal.accent);
        gfx_fill_circle(B, (int)mid_x + 1, (int)mid_y - 1, 2, pal.belly);
    } else if (c->coat == CAT_COAT_TUXEDO) {
        gfx_fill_circle(B, (int)ch_x, (int)ch_y + 2, 2, pal.belly);
    }

    /* 5. Near-side legs (depth >= body_d) */
    if (!p->curled) {
        for (int i = 0; i < 4; i++) {
            if (leg_d[i] >= body_d) DRAW_LEG(i, false);
        }
    }

    /* 6. Near-side tail (when curled forward or pointing toward viewer) */
    if (tail_d >= body_d) DRAW_TAIL();

    /* 7. Neck, Head, Pointed Ears & Expressive Feline Face! */
    gfx_capsule_outlined(B, ch_x, ch_y, hd_x, hd_y, 3.0f, 3.2f, pal.base, pal.outline);

    /* Pointed triangular pixel ears behind/atop head */
    uint16_t ear_c = (c->coat == CAT_COAT_SIAMESE) ? pal.accent
                   : (c->coat == CAT_COAT_CALICO ? pal.accent : pal.base);
    gfx_capsule_outlined(B, hd_x - 2.4f, hd_y - 2.0f, el_x, el_y, 2.2f, 0.8f, ear_c, pal.outline);
    gfx_capsule_outlined(B, hd_x + 2.4f, hd_y - 2.0f, er_x, er_y, 2.2f, 0.8f,
                         (c->coat == CAT_COAT_CALICO) ? pal.belly : ear_c, pal.outline);
    gfx_pset(B, (int)((hd_x - 2.0f + el_x) * 0.5f), (int)((hd_y - 1.5f + el_y) * 0.5f), pal.ear_in);
    gfx_pset(B, (int)((hd_x + 2.0f + er_x) * 0.5f), (int)((hd_y - 1.5f + er_y) * 0.5f), pal.ear_in);

    /* Round sculpted cat head */
    int ihx = (int)floorf(hd_x + 0.5f), ihy = (int)floorf(hd_y + 0.5f);
    gfx_fill_circle(B, ihx, ihy, 5, pal.outline);
    gfx_fill_circle(B, ihx, ihy, 4, pal.base);
    gfx_fill_circle(B, ihx, ihy - 1, 2, pal.hi);

    /* Only draw eyes/nose/mouth when head is facing generally toward camera (not fully facing away) */
    bool face_visible = (p->nose.x + p->nose.y >= p->head.x + p->head.y - 0.04f) || p->curled;
    if (face_visible) {
        if (c->coat == CAT_COAT_SIAMESE) {
            gfx_fill_oval(B, (int)ns_x, (int)ns_y, 3, 2, pal.accent);
        }
        float fdx = ns_x - hd_x, fdy = ns_y - hd_y;
        float flen = sqrtf(fdx * fdx + fdy * fdy);
        float px = flen > 0.2f ? (-fdy / flen) : 1.0f;
        float py = flen > 0.2f ? ( fdx / flen) : 0.0f;
        int ex1 = (int)floorf(hd_x + fdx * 0.42f - px * 2.0f + 0.5f);
        int ey1 = (int)floorf(hd_y + fdy * 0.42f - py * 0.6f - 0.6f + 0.5f);
        int ex2 = (int)floorf(hd_x + fdx * 0.42f + px * 2.0f + 0.5f);
        int ey2 = (int)floorf(hd_y + fdy * 0.42f + py * 0.6f - 0.6f + 0.5f);

        if (p->eye_open > 0.5f) {
            gfx_pset(B, ex1, ey1, pal.eye);
            gfx_pset(B, ex2, ey2, pal.eye);
            gfx_pset(B, ex1, ey1 - 1, blend565(pal.eye, rgb565(255, 255, 255), 110));
            gfx_pset(B, ex2, ey2 - 1, blend565(pal.eye, rgb565(255, 255, 255), 110));
        } else {
            /* Closed sleepy/happy crescent eyes */
            gfx_hspan(B, ey1, ex1 - 1, ex1 + 1, pal.outline);
            gfx_hspan(B, ey2, ex2 - 1, ex2 + 1, pal.outline);
        }
        /* Cute tiny pink/dark nose */
        int inx = (int)floorf(ns_x + 0.5f), iny = (int)floorf(ns_y + 0.5f);
        gfx_pset(B, inx, iny, pal.nose);
        if (p->mouth_open > 0.2f) {
            gfx_fill_rect(B, inx - 1, iny + 1, 2, 2, rgb565(236, 94, 118));
        }
    } else if (head_d < body_d) {
        /* Subtle forehead stripe on back of head */
        gfx_pset(B, ihx, ihy - 2, pal.accent);
    }

    /* Tiny crisp speech/name indicator when meowing or player cat in CMD mode */
    if (c->meow_t > 0.05f) {
        int my = ihy - 15;
        gfx_glass_pill(B, ihx - 16, my, 32, 10, rgb565(18, 22, 44),
                       c->is_player ? rgb565(72, 236, 255) : rgb565(255, 200, 88), 215);
        gfx_text_centered(B, "MEOW!", ihx, my + 2, rgb565(255, 255, 255), 1);
    } else if (!c->is_player) {
        /* Ultra-subtle dim tiny tag above NPC cats so you know who Mochi/Shadow/Blue/Cream are! */
        int ny = ihy - 12;
        if (ny >= 28 && ny < LH - 26 && ihx >= 32 && ihx < LW - 32) {
            gfx_text_centered(B, c->name, ihx, ny, rgb565(166, 186, 212), 1);
        }
    }

    #undef DRAW_TAIL
    #undef DRAW_LEG
}

static void draw_drone_3d(const band_t *B)
{
    float sx, sy;
    world_iso_project(G.drone_x, G.drone_y, G.drone_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
    int dx = (int)floorf(sx + 0.5f), dy = (int)floorf(sy + 0.5f);
    if (dy + 12 < B->y0 || dy - 12 >= B->y1) return;

    /* B-12 Micro-Drone Companion: glows cyan idle, pulses bright gold when listening, emerald on command! */
    uint16_t eye = G.listening ? rgb565(255, 216, 68)
                 : (G.drone_pulse > 0.0f ? rgb565(96, 255, 168) : rgb565(64, 234, 255));
    gfx_add_glow(B, dx, dy, G.listening ? 14 : 9,
                 G.listening ? 80 : 18, G.listening ? 68 : 74, G.listening ? 18 : 96);
    gfx_fill_circle(B, dx, dy, 4, rgb565(26, 30, 44));
    gfx_fill_circle(B, dx, dy, 3, rgb565(184, 196, 214));
    gfx_fill_rect(B, dx - 2, dy - 1, 4, 2, rgb565(16, 22, 34));
    gfx_fill_rect(B, dx - 1, dy - 1, 2, 2, eye);
}

static void draw_particles_and_rain(const band_t *B)
{
    /* Gentle Stray neon alley diagonal rain streaks */
    if (G.save.rain_on) {
        uint16_t rcol = rgb565(82, 134, 178);
        for (int i = 0; i < 16; i++) {
            float ph = fmodf(G.t * 1.45f + (float)i * 0.273f, 1.0f);
            int rx = ((i * 53 + 19) % 190) + 21 - (int)(ph * 26.0f);
            int ry = (int)(ph * 212.0f) + 10;
            if (ry + 6 < B->y0 || ry >= B->y1) continue;
            gfx_pset_alpha(B, rx,     ry,     rcol, 110);
            gfx_pset_alpha(B, rx - 1, ry + 2, rcol, 135);
            gfx_pset_alpha(B, rx - 2, ry + 4, rcol, 95);
        }
    }

    /* Tap target 3D ground ripple */
    if (G.tap_ring_t > 0.0f) {
        float sx, sy;
        world_iso_project(G.tap_ring_x, G.tap_ring_y, G.tap_ring_z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
        int r = (int)((1.0f - G.tap_ring_t / 0.65f) * 10.0f) + 3;
        gfx_ring(B, (int)sx, (int)sy, r, rgb565(72, 236, 255));
    }

    /* Floating pixel particles (hearts, meow waves, zzz, dust puffs, claw sparks) */
    for (int i = 0; i < MAX_FX; i++) {
        const fx_part_t *f = &G.fx[i];
        if (!f->active) continue;
        float sx, sy;
        world_iso_project(f->x, f->y, f->z, G.cam_x, G.cam_y, G.cam_z, &sx, &sy);
        int px = (int)floorf(sx + 0.5f), py = (int)floorf(sy + 0.5f);
        if (py + 18 < B->y0 || py - 18 >= B->y1) continue;

        float u = f->t / (f->dur + 1e-4f);
        switch (f->kind) {
        case FX_MEOW_RING:
            gfx_ring(B, px, py, 4 + (int)(u * 16.0f), f->col);
            break;
        case FX_HEART:
            gfx_pset(B, px - 1, py - 1, f->col); gfx_pset(B, px + 1, py - 1, f->col);
            gfx_hspan(B, py, px - 2, px + 3, f->col);
            gfx_hspan(B, py + 1, px - 1, px + 2, f->col);
            gfx_pset(B, px, py + 2, f->col);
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
            gfx_fill_circle(B, px, py, (u < 0.5f) ? 2 : 1, f->col);
            break;
        case FX_SPARK:
            gfx_pset(B, px, py, rgb565(255, 255, 255));
            gfx_pset(B, px - 1, py, f->col);
            gfx_pset(B, px + 1, py, f->col);
            break;
        }
    }
}

static void draw_hud(const band_t *B)
{
    /* Compact top status pill strictly inside circular safe zone (y = 14..26): [AUTO/CMD] + live MIC meter! */
    if (B->y0 < 30 && B->y1 > 12) {
        bool is_cmd = G.cats[0].cmd_active;
        bool v_rdy  = plat_voice_ready();
        const char *mode_s = is_cmd ? "CMD" : "AUTO";
        uint16_t bcol = G.listening ? rgb565(255, 216, 68)
                      : (is_cmd ? rgb565(255, 190, 74) : rgb565(64, 224, 255));
        gfx_glass_pill(B, LC - 44, 14, 88, 12, rgb565(12, 16, 32), bcol, 208);
        gfx_text(B, mode_s, LC - 38, 17, is_cmd ? rgb565(255, 212, 92) : rgb565(96, 236, 255), 1);
        /* Tiny 3-bar live mic / voice indicator */
        int mx = LC + 2;
        if (G.save.voice_on && v_rdy) {
            int bars = G.listening ? 3 : (G.mic_lv > 0.30f ? 2 : (G.mic_lv > 0.14f ? 1 : 0));
            gfx_text(B, "MIC", mx, 17, G.listening ? rgb565(255, 226, 86) : rgb565(132, 232, 184), 1);
            for (int i = 0; i < 3; i++) {
                int bh = 3 + i * 2;
                uint16_t bc = (i < bars) ? (G.listening ? rgb565(255, 220, 72) : rgb565(82, 246, 152))
                                         : rgb565(46, 56, 78);
                gfx_fill_rect(B, mx + 22 + i * 4, 23 - bh, 2, bh, bc);
            }
        } else {
            gfx_text(B, "TAP", mx + 6, 17, rgb565(146, 166, 196), 1);
        }
    }

    /* Fleeting bottom spoken-command pill strictly inside circular safe zone (y = 198..213) */
    if (G.cmd_banner_t > 0.0f && B->y0 < 216 && B->y1 > 194) {
        int tw = gfx_text_width(G.cmd_text, 1);
        int pw = tw + 16;
        if (pw < 72) pw = 72;
        if (pw > 144) pw = 144;
        gfx_glass_pill(B, LC - pw / 2, 198, pw, 13, rgb565(14, 18, 36), rgb565(72, 234, 255), 220);
        gfx_text_centered(B, G.cmd_text, LC, 201, rgb565(255, 255, 255), 1);
    }
}

static void draw_menu(const band_t *B)
{
    gfx_fill_rect_alpha(B, 0, 0, LW, LH, rgb565(8, 10, 22), 196);
    /* Nested strictly inside circular safe radius r <= 99 (x=50..182, y=42..190)! */
    gfx_glass_pill(B, 50, 42, 132, 148, rgb565(16, 20, 38), rgb565(72, 228, 255), 238);
    gfx_text_centered(B, "NEON STRAY", LC, 49, rgb565(255, 194, 78), 1);

    char rows[6][24];
    snprintf(rows[0], sizeof(rows[0]), "MODE: %s", G.cats[0].cmd_active ? "COMMAND" : "AUTO CATS");
    snprintf(rows[1], sizeof(rows[1]), "VOICE: %s", G.save.voice_on ? "ON (TALK!)" : "OFF");
    snprintf(rows[2], sizeof(rows[2]), "RAIN:  %s", G.save.rain_on ? "ON" : "OFF");
    snprintf(rows[3], sizeof(rows[3]), "SOUND: %s", G.save.sound_on ? "ON" : "MUTED");
    snprintf(rows[4], sizeof(rows[4]), "MEOWS:%u JUMPS:%u", G.save.meows, G.save.jumps);
    snprintf(rows[5], sizeof(rows[5]), "EXIT TO LIBRARY");

    for (int i = 0; i < 6; i++) {
        int ry = 63 + i * 20;
        uint16_t fill = (i == 5) ? rgb565(76, 28, 52) : rgb565(26, 34, 62);
        uint16_t brd  = (i == 5) ? rgb565(252, 92, 146) : rgb565(64, 134, 178);
        gfx_glass_pill(B, 58, ry, 116, 17, fill, brd, 222);
        gfx_text_centered(B, rows[i], LC, ry + 5,
                          (i == 4) ? rgb565(255, 214, 96) : rgb565(242, 248, 255), 1);
    }
}

void iso_draw_band(const band_t *B)
{
    /* Deep atmospheric Kowloon cyberpunk dusk backdrop gradient */
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t t = (uint8_t)(y * 255 / LH);
        uint16_t bg = blend565(rgb565(10, 12, 28), rgb565(20, 16, 40), t);
        gfx_hspan(B, y, 0, LW, bg);
    }

    /* Render all depth-sorted 3D tiles, bottles, cats & B-12 drone back-to-front */
    for (int i = 0; i < s_nlist; i++) {
        const drw_item_t *it = &s_list[i];
        switch (it->kind) {
        case DRW_TILE:   draw_tile_3d(B, it->a, it->b); break;
        case DRW_BOTTLE: draw_bottle_3d(B, &G.world.bottles[it->a]); break;
        case DRW_CAT:    draw_cat_3d(B, &G.cats[it->a]); break;
        case DRW_DRONE:  draw_drone_3d(B); break;
        }
    }

    draw_particles_and_rain(B);
    if (G.ui == UI_MENU) draw_menu(B);
    else draw_hud(B);

    gfx_apply_circle_mask(B);
}
