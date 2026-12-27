// Night Heist: Isometric 3D retro stealth-burglary renderer (155x155 circular AMOLED).
// Features 2:1 diamond iso floors, 4 architectural wall themes with automatic foreground cutaway,
// depth-sorted 3D beds/dressers/desks/bookcases/safes/pedestals/breakers, dynamic LOS flashlight &
// CCTV cones, pulsing laser beams, expressive masked burglar with growing loot bag & blueprint map!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ISO_OBJS 320

enum {
    OBJ_WALL = 0,
    OBJ_DOOR_Y,
    OBJ_DOOR_B,
    OBJ_PROP,
    OBJ_PLAYER,
    OBJ_PEER,
    OBJ_GUARD,
};

typedef struct {
    float   depth;   /* gx + gy painter's sort key */
    uint8_t kind;
    uint8_t idx;     /* prop/guard index */
    uint8_t gx, gy;
    int16_t sx, sy;
} iso_obj_t;

static struct {
    float     cam_x, cam_y;
    int       psx, psy;
    bool      blink, fast;
    int       nobjs;
    iso_obj_t objs[MAX_ISO_OBJS];
} D;

static inline void iso_to_scr(float gx, float gy, int *sx, int *sy)
{
    float ix = (gx - gy) * (float)ISO_HW;
    float iy = (gx + gy) * (float)ISO_HH;
    *sx = LC + (int)lroundf(ix - D.cam_x);
    *sy = LC + (int)lroundf(iy - D.cam_y) + 6;
}

static void theme_walls(uint8_t *top, uint8_t *left, uint8_t *right)
{
    switch (G.theme) {
    case THEME_MANOR:  *top = P_MAN_TOP;  *left = P_MAN_L;  *right = P_MAN_R;  break;
    case THEME_MODERN: *top = P_MOD_TOP;  *left = P_MOD_L;  *right = P_MOD_R;  break;
    case THEME_VAULT:  *top = P_VLT_TOP;  *left = P_VLT_L;  *right = P_VLT_R;  break;
    default:           *top = P_HOME_TOP; *left = P_HOME_L; *right = P_HOME_R; break;
    }
}

static void sort_objs(void)
{
    for (int i = 1; i < D.nobjs; i++) {
        iso_obj_t v = D.objs[i];
        int j = i - 1;
        while (j >= 0 && D.objs[j].depth > v.depth) {
            D.objs[j + 1] = D.objs[j];
            j--;
        }
        D.objs[j + 1] = v;
    }
}

void draw_prepare(void)
{
    D.blink = ((int)(G.t * 3.0f) & 1) != 0;
    D.fast  = ((int)(G.t * 8.0f) & 1) != 0;
    float jx = G.shake > 0 ? sinf(G.t * 95.0f) * 2.5f * (G.shake / 0.25f) : 0;
    float jy = G.shake > 0 ? cosf(G.t * 110.0f) * 2.0f * (G.shake / 0.25f) : 0;
    D.cam_x = G.cam_x + jx;
    D.cam_y = G.cam_y + jy;
    iso_to_scr(G.px, G.py, &D.psx, &D.psy);

    /* Build painter-sorted list of all 3D iso objects for world views */
    D.nobjs = 0;
    if (G.mode == MODE_PLAY || G.mode == MODE_TITLE || G.mode == MODE_PAUSE || G.mode == MODE_BUSTED) {
        for (int y = 0; y < G.mh; y++) {
            for (int x = 0; x < G.mw; x++) {
                uint8_t t = G.tiles[y][x];
                if (t != T_WALL && t != T_DOOR_Y && t != T_DOOR_B) continue;
                int sx, sy;
                iso_to_scr(x + 0.5f, y + 0.5f, &sx, &sy);
                if (sx < -24 || sx > LW + 24 || sy < -24 || sy > LH + 32) continue;
                if (D.nobjs < MAX_ISO_OBJS) {
                    D.objs[D.nobjs++] = (iso_obj_t){
                        .depth = (float)(x + y) + 0.50f,
                        .kind  = (uint8_t)(t == T_WALL ? OBJ_WALL : (t == T_DOOR_Y ? OBJ_DOOR_Y : OBJ_DOOR_B)),
                        .gx = (uint8_t)x, .gy = (uint8_t)y,
                        .sx = (int16_t)sx, .sy = (int16_t)sy,
                    };
                }
            }
        }
        for (int i = 0; i < G.nprops; i++) {
            const prop_t *p = &G.props[i];
            int sx, sy;
            iso_to_scr(p->gx + 0.5f, p->gy + 0.5f, &sx, &sy);
            if (sx < -20 || sx > LW + 20 || sy < -20 || sy > LH + 28) continue;
            if (D.nobjs < MAX_ISO_OBJS) {
                D.objs[D.nobjs++] = (iso_obj_t){
                    .depth = (float)(p->gx + p->gy) + 0.52f,
                    .kind = OBJ_PROP, .idx = (uint8_t)i,
                    .gx = p->gx, .gy = p->gy,
                    .sx = (int16_t)sx, .sy = (int16_t)sy,
                };
            }
        }
        if (G.mode != MODE_TITLE) {
            if (D.nobjs < MAX_ISO_OBJS) {
                D.objs[D.nobjs++] = (iso_obj_t){
                    .depth = G.px + G.py - 0.15f,
                    .kind = OBJ_PLAYER,
                    .sx = (int16_t)D.psx, .sy = (int16_t)D.psy,
                };
            }
            if (G.mp.linked && G.mp.peer_valid && G.mp.plevel == (uint8_t)G.level && D.nobjs < MAX_ISO_OBJS) {
                int sx, sy;
                iso_to_scr(G.mp.px, G.mp.py, &sx, &sy);
                D.objs[D.nobjs++] = (iso_obj_t){
                    .depth = G.mp.px + G.mp.py - 0.15f,
                    .kind = OBJ_PEER,
                    .sx = (int16_t)sx, .sy = (int16_t)sy,
                };
            }
        }
        for (int i = 0; i < G.nguards; i++) {
            int sx, sy;
            iso_to_scr(G.guards[i].x, G.guards[i].y, &sx, &sy);
            if (sx < -20 || sx > LW + 20 || sy < -20 || sy > LH + 28) continue;
            if (D.nobjs < MAX_ISO_OBJS) {
                D.objs[D.nobjs++] = (iso_obj_t){
                    .depth = G.guards[i].x + G.guards[i].y - 0.15f,
                    .kind = OBJ_GUARD, .idx = (uint8_t)i,
                    .sx = (int16_t)sx, .sy = (int16_t)sy,
                };
            }
        }
        sort_objs();
    }
}

/* ------------------------------------------------------------------ Pass 1: Isometric Floors */

static void draw_iso_floors(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_BG);

    for (int y = 0; y < G.mh; y++) {
        for (int x = 0; x < G.mw; x++) {
            int sx, sy;
            iso_to_scr(x + 0.5f, y + 0.5f, &sx, &sy);
            if (sx + ISO_HW < 0 || sx - ISO_HW >= LW || sy + ISO_HH < B->y0 || sy - ISO_HH >= B->y1) continue;

            uint8_t t = G.tiles[y][x];
            uint8_t fill = P_GRASS_DK, edge = P_NIGHT_BG;
            bool checker = ((x + y) & 1) != 0;

            switch (t) {
            case T_VOID:
                fill = checker ? P_GRASS_DK : P_GRASS;
                edge = P_NIGHT_BG;
                break;
            case T_PORCH:
                fill = checker ? P_PAVE : P_PAVE_DK;
                edge = P_INK;
                break;
            case T_WOOD:
                fill = checker ? P_WOOD : P_WOOD_DK;
                edge = P_FURN_DK;
                break;
            case T_TILE:
                if (G.theme == THEME_VAULT) {
                    fill = checker ? P_SAFE_DK : P_TILE_DK;
                    edge = P_INK;
                } else {
                    fill = checker ? P_TILE_LT : P_TILE;
                    edge = P_TILE_DK;
                }
                break;
            case T_RUG:
                if (G.theme == THEME_MODERN || G.theme == THEME_VAULT) {
                    fill = checker ? P_CARP : P_CARP_DK;
                    edge = P_CARP_LT;
                } else {
                    fill = checker ? P_RUG : P_RUG_DK;
                    edge = P_GOLD_DK;
                }
                break;
            case T_SHADOW:
                fill = P_SHADOW_FL;
                edge = P_INK;
                break;
            case T_PLATE:
                fill = P_SAFE_DK;
                edge = G.switch_off[1] ? P_EMERALD_DK : (D.blink ? P_RED : P_ORANGE);
                break;
            case T_EXIT:
                fill = G.has_target ? (D.fast ? P_EMERALD : P_EMERALD_DK) : P_PAVE;
                edge = G.has_target ? P_WHITE : P_EMERALD;
                break;
            default: /* T_WALL, T_DOOR_Y, T_DOOR_B base footprint */
                fill = P_INK;
                edge = P_INK;
                break;
            }
            draw_iso_diamond(B, sx, sy, ISO_HW, ISO_HH, fill, edge);

            /* Extra retro floor micro-details */
            if (t == T_PLATE) {
                draw_iso_diamond(B, sx, sy, 5, 2, G.switch_off[1] ? P_DGREY : P_SAFE,
                                 G.switch_off[1] ? P_EMERALD_DK : P_RED);
            } else if (t == T_SHADOW) {
                put_px(B, sx - 2, sy, P_CYAN_DK);
                put_px(B, sx + 2, sy, P_CYAN_DK);
            } else if (t == T_EXIT && G.has_target) {
                draw_text(B, "OUT", sx - 8, sy - 3, P_WHITE, 1);
            } else if (t == T_WOOD && !checker) {
                put_px(B, sx - 3, sy, P_WOOD_LT);
                put_px(B, sx + 3, sy, P_WOOD_LT);
            }
        }
    }
}

/* ------------------------------------------------------------------ Pass 2: Translucent LOS Vision Cones */

static void draw_vision_cone(const band_t *B, float ox, float oy, float dir, float half_ang,
                             float range, uint8_t col)
{
    /* Fast isometric ray-fan projected onto floor with dither transparency */
    for (int r = -3; r <= 3; r++) {
        float a = dir + ((float)r / 3.0f) * half_ang;
        float ca = cosf(a), sa = sinf(a);
        for (int s = 2; s <= 12; s++) {
            float d = range * ((float)s / 12.0f);
            float gx = ox + ca * d, gy = oy + sa * d;
            if (level_tile_opaque((int)floorf(gx), (int)floorf(gy))) break;
            int sx, sy;
            iso_to_scr(gx, gy, &sx, &sy);
            if (sy < B->y0 - 2 || sy >= B->y1 + 2 || sx < 0 || sx >= LW) continue;
            /* Translucent checkerboard dithered cone glow! */
            int rad = (s > 6) ? 2 : 1;
            for (int dy = -rad; dy <= rad; dy++) {
                int py = sy + dy;
                if (py < B->y0 || py >= B->y1) continue;
                for (int dx = -rad; dx <= rad; dx++) {
                    int px = sx + dx;
                    if (px < 0 || px >= LW) continue;
                    if (((px + py) & 1) == 0) B->px[(py - B->y0) * LWP + px] = col;
                }
            }
        }
    }
}

static void draw_all_cones(const band_t *B)
{
    for (int i = 0; i < G.ncams; i++) {
        const cam_t *c = &G.cams[i];
        if (c->disabled || c->emp_t > 0) continue;
        uint8_t col = (G.alert_meter > 0.35f) ? P_CONE_R : P_CONE_Y;
        draw_vision_cone(B, c->x, c->y, c->cur_a, 0.36f, c->range, col);
    }
    for (int i = 0; i < G.nguards; i++) {
        const guard_t *g = &G.guards[i];
        if (g->stun_t > 0) continue;
        uint8_t col = (g->alert_t > 0 || G.alert_meter > 0.45f) ? P_CONE_R : P_CONE_Y;
        draw_vision_cone(B, g->x, g->y, g->dir, g->half_ang, g->range, col);
    }
}

/* ------------------------------------------------------------------ Pass 3: 3D Walls, Furniture & Characters */

static void draw_wall_obj(const band_t *B, const iso_obj_t *o)
{
    uint8_t top, left, right;
    theme_walls(&top, &left, &right);

    /* Smart isometric dollhouse cutaway:
     * - South/East exterior perimeter walls stay low (5px) so every room stays wide open.
     * - Interior walls directly in front of the burglar drop to cutaway (4px) so you NEVER get hidden! */
    bool front_edge = (o->gx == G.mw - 1 || o->gy == G.mh - 1);
    bool blocks_player = (G.mode != MODE_TITLE) &&
                         (o->depth > (G.px + G.py) + 0.15f) &&
                         (abs(o->sx - D.psx) < 26) &&
                         (o->sy >= D.psy - 4 && o->sy <= D.psy + 34);
    int h = (front_edge || blocks_player) ? 5 : 15;

    if (o->kind == OBJ_DOOR_Y) {
        draw_iso_box(B, o->sx, o->sy, ISO_HW, ISO_HH, blocks_player ? 6 : 14,
                     P_GOLD, P_GOLD_DK, P_FURN_DK, P_INK);
        /* Gleaming brass keyhole emblem */
        fill_rect(B, o->sx - 1, o->sy - (blocks_player ? 4 : 9), 3, 3, P_GOLD_HI);
        return;
    }
    if (o->kind == OBJ_DOOR_B) {
        draw_iso_box(B, o->sx, o->sy, ISO_HW, ISO_HH, blocks_player ? 6 : 14,
                     P_CYAN, P_BLUE, P_BLUE_DK, P_INK);
        fill_rect(B, o->sx - 1, o->sy - (blocks_player ? 4 : 9), 3, 3, D.blink ? P_CYAN : P_WHITE);
        return;
    }

    draw_iso_box(B, o->sx, o->sy, ISO_HW, ISO_HH, h, top, left, right, P_INK);

    /* Architectural wall decor on tall back walls (baseboard trim + framed art/windows!) */
    if (h >= 14) {
        uint8_t hash = (uint8_t)((o->gx * 37 + o->gy * 17) & 7);
        if (hash == 1 && (o->gx == 0 || o->gy == 0)) {
            /* Moonlit window pane on exterior north/west wall */
            fill_rect(B, o->sx + (o->gy == 0 ? 2 : -6), o->sy - 10, 4, 5, P_BLUE_DK);
            fill_rect(B, o->sx + (o->gy == 0 ? 3 : -5), o->sy - 9, 2, 3, P_CYAN);
        } else if (hash == 3 && G.theme != THEME_VAULT) {
            /* Framed golden miniature painting on interior home/manor wall */
            fill_rect(B, o->sx - 5, o->sy - 10, 4, 4, P_GOLD_DK);
            fill_rect(B, o->sx - 4, o->sy - 9, 2, 2, P_RUG);
        }
    }
}

static void draw_prop_obj(const band_t *B, const iso_obj_t *o)
{
    const prop_t *p = &G.props[o->idx];
    int sx = o->sx, sy = o->sy;
    bool glint = !p->searched && (p->loot != LK_NONE || p->kind == PR_SWITCH);

    switch (p->kind) {
    case PR_BED:
        draw_iso_box(B, sx, sy, 8, 4, 5, P_BLANKET, P_FURN, P_FURN_DK, P_INK);
        draw_iso_diamond(B, sx - 2, sy - 6, 4, 2, P_SHEET, P_GREY);
        /* Wooden headboard */
        fill_rect(B, sx - 7, sy - 11, 4, 6, P_FURN);
        fill_rect(B, sx - 7, sy - 11, 4, 1, P_FURN_LT);
        break;

    case PR_DRESSER:
        draw_iso_box(B, sx, sy, 7, 4, 8, P_FURN_LT, P_FURN, P_FURN_DK, P_INK);
        /* Brass drawer handles (ajar if searched!) */
        put_px(B, sx - 3, sy - 3, p->searched ? P_INK : P_GOLD);
        put_px(B, sx - 3, sy - 6, p->searched ? P_INK : P_GOLD);
        put_px(B, sx + 3, sy - 3, p->searched ? P_INK : P_GOLD);
        break;

    case PR_DESK:
        draw_iso_box(B, sx, sy, 8, 4, 7, P_WOOD_LT, P_FURN, P_FURN_DK, P_INK);
        /* Small paper / lamp / monitor on top of desk */
        fill_rect(B, sx - 2, sy - 9, 4, 2, G.theme == THEME_MODERN ? P_CYAN : P_CREAM);
        if (!p->searched) put_px(B, sx + 2, sy - 9, P_GOLD);
        break;

    case PR_BOOKSHELF:
        draw_iso_box(B, sx, sy, 7, 4, 13, P_FURN_LT, P_FURN, P_FURN_DK, P_INK);
        /* Colorful pixel book spines */
        for (int r = 0; r < 2; r++) {
            int by = sy - 9 + r * 4;
            put_px(B, sx - 5, by, P_RED);
            put_px(B, sx - 3, by, P_GOLD);
            put_px(B, sx - 1, by, P_BLUE);
            put_px(B, sx + 2, by, P_EMERALD);
            put_px(B, sx + 4, by, P_PURPLE);
        }
        break;

    case PR_SAFE:
        draw_iso_box(B, sx, sy, 7, 4, 10, P_SAFE_LT, P_SAFE, P_SAFE_DK, P_INK);
        /* Steel vault combination dial */
        draw_circle(B, sx + 3, sy - 4, 2, p->searched ? P_INK : P_SILVER);
        put_px(B, sx + 3, sy - 4, p->searched ? P_DGREY : P_GOLD);
        break;

    case PR_PEDESTAL:
        draw_iso_box(B, sx, sy, 6, 3, 8, P_RUG, P_MAN_L, P_MAN_R, P_INK);
        if (!p->searched) {
            /* Gleaming Mission Target / Jewel floating inside glass dome! */
            int bob = D.blink ? -1 : 0;
            uint8_t jc = (p->loot == LK_TARGET) ? P_GOLD_HI : P_CYAN;
            uint8_t j2 = (p->loot == LK_TARGET) ? P_GOLD : P_EMERALD;
            draw_iso_diamond(B, sx, sy - 11 + bob, 3, 2, jc, j2);
            /* Subtle glass display corners */
            put_px(B, sx - 4, sy - 13, P_CYAN);
            put_px(B, sx + 4, sy - 13, P_CYAN);
        }
        break;

    case PR_SWITCH:
        draw_iso_box(B, sx, sy, 5, 3, 9, P_SAFE_LT, P_SAFE, P_SAFE_DK, P_INK);
        /* Security breaker status LED: blinking RED (armed) -> bright CYAN (disabled!) */
        fill_rect(B, sx - 2, sy - 6, 4, 3, p->searched ? P_EMERALD : (D.fast ? P_RED : P_RED_DK));
        put_px(B, sx, sy - 5, P_WHITE);
        break;

    case PR_PLANT:
        if (G.theme == THEME_MANOR || G.theme == THEME_VAULT) {
            /* Fluted marble/steel cover pillar */
            draw_iso_box(B, sx, sy, 5, 3, 14, P_SILVER, P_TILE_LT, P_TILE_DK, P_INK);
        } else {
            draw_iso_box(B, sx, sy, 4, 2, 4, P_FURN_LT, P_FURN, P_FURN_DK, P_INK);
            draw_circle(B, sx, sy - 8, 4, P_EMERALD_DK);
            draw_circle(B, sx - 1, sy - 9, 3, P_EMERALD);
            put_px(B, sx - 2, sy - 10, P_WHITE);
        }
        break;

    default:
        break;
    }

    /* Animated loot glint star on unsearched containers so players spot hiding spots naturally! */
    if (glint && p->kind != PR_PEDESTAL && p->kind != PR_SWITCH) {
        if (((int)(G.t * 4.0f) + o->idx) % 3 == 0) {
            uint8_t gc = (p->loot == LK_TARGET) ? P_GOLD_HI : P_GOLD;
            int gy = sy - (p->kind == PR_BOOKSHELF ? 14 : 11);
            put_px(B, sx, gy - 1, gc);
            put_px(B, sx - 1, gy, gc);
            put_px(B, sx + 1, gy, gc);
            put_px(B, sx, gy + 1, gc);
            put_px(B, sx, gy, P_WHITE);
        }
    }
}

static void draw_burglar(const band_t *B, int sx, int sy, float dir, float step,
                         bool is_p2, bool hidden, int loot_cnt, bool has_target)
{
    if (sy + 6 < B->y0 || sy - 20 >= B->y1) return;

    /* Shadow oval + stealth ring when hiding in dark alcove */
    draw_iso_diamond(B, sx, sy + 1, 5, 2, P_INK, P_INK);
    if (hidden) draw_ring(B, sx, sy, 6, D.blink ? P_CYAN : P_CYAN_DK);

    int leg = (int)lroundf(sinf(step) * 1.5f);
    uint8_t suit = is_p2 ? P_TEAL : P_SUIT;
    uint8_t suit_dk = is_p2 ? P_TEAL_DK : P_SUIT_DK;
    uint8_t stripe = (!is_p2 && G.save.up_cloak >= 2) ? P_GOLD : P_SILVER;

    /* Growing brown thief loot sack slung on burglar's back! */
    int bag_r = (loot_cnt >= 3 || has_target) ? 4 : (loot_cnt >= 1 ? 3 : 2);
    int bx = sx + (cosf(dir - 0.78f) > 0 ? -4 : 4);
    draw_circle(B, bx, sy - 7, bag_r, P_FURN_DK);
    draw_circle(B, bx, sy - 7, bag_r - 1, P_FURN);
    if (has_target || loot_cnt > 0) {
        put_px(B, bx, sy - 8, has_target ? P_GOLD_HI : P_GOLD);
    }

    /* Animated tiptoe legs & sneakers */
    fill_rect(B, sx - 3, sy - 3 + leg, 2, 4, suit_dk);
    fill_rect(B, sx + 1, sy - 3 - leg, 2, 4, suit_dk);
    put_px(B, sx - 3, sy + 1 + leg, P_WHITE);
    put_px(B, sx + 2, sy + 1 - leg, P_WHITE);

    /* Classic striped midnight burglar sweater torso */
    fill_rect(B, sx - 4, sy - 9, 9, 6, P_INK);
    fill_rect(B, sx - 3, sy - 8, 7, 5, suit);
    fill_rect(B, sx - 3, sy - 7, 7, 1, stripe);
    fill_rect(B, sx - 3, sy - 5, 7, 1, stripe);

    /* Head + domino eye mask + dark knit burglar beanie! */
    fill_rect(B, sx - 3, sy - 15, 7, 6, P_INK);
    fill_rect(B, sx - 2, sy - 14, 5, 4, P_SKIN);
    /* Knit burglar cap on top */
    fill_rect(B, sx - 3, sy - 16, 7, 3, suit_dk);
    fill_rect(B, sx - 2, sy - 17, 5, 1, suit);
    /* Classic black domino burglar mask with white eyes */
    fill_rect(B, sx - 2, sy - 13, 5, 2, P_INK);
    put_px(B, sx - 1, sy - 12, P_WHITE);
    put_px(B, sx + 1, sy - 12, P_WHITE);
}

static void draw_guard_obj(const band_t *B, const iso_obj_t *o)
{
    const guard_t *g = &G.guards[o->idx];
    int sx = o->sx, sy = o->sy;
    if (sy + 6 < B->y0 || sy - 22 >= B->y1) return;

    draw_iso_diamond(B, sx, sy + 1, 5, 2, P_INK, P_INK);
    int leg = (g->stun_t > 0) ? 0 : (int)lroundf(sinf(g->step_ph) * 1.4f);

    uint8_t top_c = (g->kind == GK_OWNER) ? P_BLANKET : (g->kind == GK_ELITE ? P_RED_DK : P_BLUE);
    uint8_t hat_c = (g->kind == GK_OWNER) ? P_FURN    : (g->kind == GK_ELITE ? P_SAFE   : P_BLUE_DK);
    uint8_t trim  = (g->kind == GK_OWNER) ? P_CREAM   : (g->kind == GK_ELITE ? P_RED    : P_GOLD);

    /* Legs */
    fill_rect(B, sx - 3, sy - 3 + leg, 2, 4, P_SUIT_DK);
    fill_rect(B, sx + 1, sy - 3 - leg, 2, 4, P_SUIT_DK);

    /* Uniform / pajama torso */
    fill_rect(B, sx - 4, sy - 9, 9, 6, P_INK);
    fill_rect(B, sx - 3, sy - 8, 7, 5, top_c);
    put_px(B, sx + 1, sy - 7, trim); /* security badge / armor stripe */

    /* Head + cap / helmet */
    fill_rect(B, sx - 3, sy - 15, 7, 6, P_INK);
    fill_rect(B, sx - 2, sy - 14, 5, 4, P_SKIN);
    fill_rect(B, sx - 3, sy - 16, 7, 2, hat_c);
    if (g->kind == GK_ELITE) {
        /* Glowing crimson tactical visor */
        fill_rect(B, sx - 2, sy - 13, 5, 2, P_RED);
    } else {
        put_px(B, sx - 1, sy - 12, P_INK);
        put_px(B, sx + 1, sy - 12, P_INK);
    }

    /* Status badge above guard head */
    if (g->stun_t > 0) {
        int ox = (int)lroundf(cosf(G.t * 8.0f) * 4.0f);
        put_px(B, sx + ox, sy - 19, P_CYAN);
        put_px(B, sx - ox, sy - 19, P_WHITE);
    } else if (g->alert_t > 0) {
        draw_text_shadow(B, "!", sx - 2, sy - 24, D.fast ? P_RED : P_GOLD, 1);
    }
}

/* ------------------------------------------------------------------ Pass 4: Lasers, CCTV, Prompts & FX */

static void draw_lasers_and_cams(const band_t *B)
{
    /* Security Laser Beams (elevated 6px above floor) */
    for (int i = 0; i < G.nlasers; i++) {
        const laser_t *l = &G.lasers[i];
        int x0, y0, x1, y1;
        iso_to_scr(l->x0, l->y0, &x0, &y0);
        iso_to_scr(l->x1, l->y1, &x1, &y1);
        /* Emitter posts on both walls */
        fill_rect(B, x0 - 1, y0 - 7, 3, 6, P_SAFE);
        fill_rect(B, x1 - 1, y1 - 7, 3, 6, P_SAFE);
        if (l->disabled || l->emp_t > 0) {
            put_px(B, x0, y0 - 6, l->emp_t > 0 ? P_CYAN : P_EMERALD);
            put_px(B, x1, y1 - 6, l->emp_t > 0 ? P_CYAN : P_EMERALD);
            continue;
        }
        put_px(B, x0, y0 - 6, P_RED);
        put_px(B, x1, y1 - 6, P_RED);
        if (l->active) {
            draw_line(B, x0, y0 - 6, x1, y1 - 6, P_LASER);
            draw_line(B, x0, y0 - 5, x1, y1 - 5, D.fast ? P_LASER_HI : P_LASER_DK);
        }
    }

    /* Wall-mounted CCTV Cameras */
    for (int i = 0; i < G.ncams; i++) {
        const cam_t *c = &G.cams[i];
        int sx, sy;
        iso_to_scr(c->x, c->y, &sx, &sy);
        int cy = sy - 13;
        draw_box(B, sx - 3, cy - 2, 7, 5, P_SAFE_DK, P_INK);
        put_px(B, sx, cy, c->disabled ? P_EMERALD_DK : (c->emp_t > 0 ? P_CYAN : (D.fast ? P_RED : P_ORANGE)));
    }

    /* Active EMP pulse shockwave */
    if (G.emp_ring_t > 0) {
        float u = 1.0f - (G.emp_ring_t / 0.55f);
        int r = (int)(6.0f + u * 54.0f);
        draw_ring(B, D.psx, D.psy - 4, r, P_CYAN);
        if (r > 3) draw_ring(B, D.psx, D.psy - 4, r - 2, P_WHITE);
    }

    /* Active lockpick progress bar OR nearby search prompt */
    if (G.mode == MODE_PLAY) {
        if (G.pick_prop >= 0 && G.pick_prop < G.nprops) {
            int bw = 24, bx = D.psx - bw / 2, by = D.psy - 24;
            draw_box(B, bx, by, bw, 5, P_INK, P_GOLD);
            int fw = (int)((float)(bw - 2) * (G.pick_prog > 1.0f ? 1.0f : G.pick_prog));
            fill_rect(B, bx + 1, by + 1, fw, 3, P_EMERALD);
        } else if (G.near_prop >= 0 && G.near_prop < G.nprops) {
            const prop_t *p = &G.props[G.near_prop];
            int sx, sy;
            iso_to_scr(p->gx + 0.5f, p->gy + 0.5f, &sx, &sy);
            const char *tag = (p->kind == PR_SWITCH) ? "SWITCH" :
                              (p->loot == LK_TARGET) ? "STEAL!" :
                              (p->kind == PR_SAFE)   ? "CRACK"  : "SEARCH";
            uint8_t tc = (p->loot == LK_TARGET) ? P_GOLD_HI : (p->kind == PR_SWITCH ? P_CYAN : P_GOLD);
            int tw = text_width(tag, 1) + 4;
            int tx = sx - tw / 2;
            int ty = sy - 24 - (D.blink ? 1 : 0);
            if (tx < 18) tx = 18;
            if (tx + tw > LW - 18) tx = LW - 18 - tw;
            if (ty < 24) ty = 24;
            draw_box(B, tx, ty, tw, 9, P_INK, tc);
            draw_text(B, tag, tx + 2, ty + 1, tc, 1);
        }
    }

    /* Floating FX sparkles & text popups */
    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &G.fx[i];
        if (!f->active) continue;
        int sx, sy;
        iso_to_scr(f->x, f->y, &sx, &sy);
        float u = f->t / f->dur;
        if (f->kind == 0) {
            int r = (int)(2.0f + u * 10.0f);
            put_px(B, sx - r, sy - 8, f->col);
            put_px(B, sx + r, sy - 8, f->col);
            put_px(B, sx, sy - 8 - r, P_WHITE);
            put_px(B, sx, sy - 8 + r, f->col);
        } else if (f->kind == 2 || f->kind == 3) {
            int fy = sy - 18 - (int)(u * 12.0f);
            int w = text_width(f->text, 1);
            draw_text_shadow(B, f->text, sx - w / 2, fy, f->col, 1);
        }
    }
}

static void draw_world(const band_t *B)
{
    draw_iso_floors(B);
    draw_all_cones(B);
    for (int i = 0; i < D.nobjs; i++) {
        const iso_obj_t *o = &D.objs[i];
        switch (o->kind) {
        case OBJ_WALL:
        case OBJ_DOOR_Y:
        case OBJ_DOOR_B: draw_wall_obj(B, o); break;
        case OBJ_PROP:   draw_prop_obj(B, o); break;
        case OBJ_PLAYER: draw_burglar(B, o->sx, o->sy, G.pdir, G.step_ph, false, G.hidden, G.loot_count, G.has_target); break;
        case OBJ_PEER:   draw_burglar(B, o->sx, o->sy, G.mp.pdir, G.t * 4.0f, true, G.mp.pstate == 3, G.mp.ploot, false); break;
        case OBJ_GUARD:  draw_guard_obj(B, o); break;
        }
    }
    draw_lasers_and_cams(B);
}

/* ------------------------------------------------------------------ HUD & Screens (Safe inside r <= 72!) */

static void draw_hud(const band_t *B)
{
    /* Top loot bag cash & key badges (safely inside circular bezel r <= 72) */
    char buf[28];
    snprintf(buf, sizeof(buf), "$%d", G.run_cash);
    draw_box(B, 46, 12, 63, 11, P_INK, G.has_target ? P_EMERALD : P_GOLD_DK);
    draw_text(B, buf, 49, 14, P_GOLD, 1);

    /* Mini key & target badges inside top bar */
    if (G.has_key_y) fill_rect(B, 82, 15, 5, 4, P_GOLD);
    if (G.has_key_b) fill_rect(B, 89, 15, 5, 4, P_CYAN);
    if (G.has_target) fill_rect(B, 96, 14, 6, 6, D.blink ? P_EMERALD : P_GOLD_HI);
    else {
        snprintf(buf, sizeof(buf), "%d/%d", G.loot_count, G.loot_total);
        draw_text(B, buf, 88, 14, P_SILVER, 1);
    }

    /* Compact MAP button top-right (100% inside r <= 68) */
    draw_box(B, 96, 25, 24, 10, P_BLUE_DK, P_CYAN);
    draw_text(B, "MAP", 99, 27, P_CYAN, 1);

    /* Alert danger bar (left of MAP pill when spotted / alarm active) */
    if (G.alert_meter > 0.04f || G.alarm_t > 0.0f) {
        int bw = 52, bx = 38;
        draw_box(B, bx, 27, bw, 6, P_INK, G.alarm_t > 0 ? P_RED : P_GOLD);
        float fill = G.alarm_t > 0 ? (G.alarm_t / 6.5f) : G.alert_meter;
        if (fill > 1.0f) fill = 1.0f;
        fill_rect(B, bx + 1, 28, (int)((float)(bw - 2) * fill), 4,
                  (G.alarm_t > 0 || G.alert_meter > 0.65f) ? (D.fast ? P_RED : P_ORANGE) : P_GOLD);
    }

    /* Floating virtual thumbstick guide while dragging */
    if (G.touch_down && G.touch_moved) {
        draw_ring(B, (int)G.tx0, (int)G.ty0, 10, P_GREY);
        draw_circle(B, (int)G.tx, (int)G.ty, 3, P_WHITE);
    }

    /* Toast banner */
    if (G.toast_t > 0.0f && G.toast[0]) {
        int tw = text_width(G.toast, 1) + 8;
        if (tw > 118) tw = 118;
        draw_box(B, LC - tw / 2, 112, tw, 11, P_INK, G.toast_col);
        draw_text(B, G.toast, LC - text_width(G.toast, 1) / 2, 114, G.toast_col, 1);
    }

    /* Bottom status pill: Objective OR EMP Ready (strictly inside r <= 70) */
    if (G.has_target) {
        draw_text_center(B, "ESCAPE TO EXIT!", 127, D.blink ? P_EMERALD : P_WHITE, 1);
    } else if (G.hidden) {
        draw_text_center(B, "HIDDEN!", 127, P_CYAN, 1);
    } else if (G.save.up_emp > 0) {
        if (G.emp_cd <= 0) draw_text_center(B, "TAP:USE / EMP", 127, P_CYAN, 1);
        else {
            snprintf(buf, sizeof(buf), "EMP: %ds", (int)ceilf(G.emp_cd));
            draw_text_center(B, buf, 127, P_GREY, 1);
        }
    } else {
        draw_text_center(B, "DRAG + TAP", 127, P_CREAM, 1);
    }
}

static void draw_blueprint_map(const band_t *B)
{
    /* Classic architectural cyan-and-white heist blueprint! */
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_BLUE_DK);
    for (int y = B->y0; y < B->y1; y += 8) fill_rect(B, 0, y, LW, 1, P_CARP_DK);
    for (int x = 0; x < LW; x += 8) fill_rect(B, x, B->y0, 1, B->y1 - B->y0, P_CARP_DK);

    draw_text_center(B, "BLUEPRINT", 12, P_CYAN, 1);

    int cell = 6;
    int ox = LC - (G.mw * cell) / 2;
    int oy = LC - (G.mh * cell) / 2 + 2;

    for (int y = 0; y < G.mh; y++) {
        for (int x = 0; x < G.mw; x++) {
            uint8_t t = G.tiles[y][x];
            if (t == T_VOID) continue;
            uint8_t c = P_CARP_DK;
            if (t == T_WALL) c = P_CYAN;
            else if (t == T_EXIT) c = P_EMERALD;
            else if (t == T_DOOR_Y) c = P_GOLD;
            else if (t == T_DOOR_B) c = P_CYAN;
            else if (t == T_PLATE) c = G.switch_off[1] ? P_DGREY : P_RED;
            else if (t == T_SHADOW) c = P_INK;
            else c = G.seen[y][x] ? P_BLUE : P_CARP_DK;
            fill_rect(B, ox + x * cell, oy + y * cell, cell - 1, cell - 1, c);
        }
    }

    /* Unsearched loot, switches & mission target dots */
    for (int i = 0; i < G.nprops; i++) {
        const prop_t *p = &G.props[i];
        if (p->searched) continue;
        int px = ox + p->gx * cell + 1, py = oy + p->gy * cell + 1;
        if (p->loot == LK_TARGET) fill_rect(B, px, py, 4, 4, D.blink ? P_GOLD_HI : P_GOLD);
        else if (p->kind == PR_SWITCH) fill_rect(B, px, py, 3, 3, P_CYAN);
        else if (p->loot == LK_KEY_Y || p->loot == LK_KEY_B) fill_rect(B, px, py, 3, 3, p->loot == LK_KEY_Y ? P_GOLD : P_WHITE);
        else if (p->loot == LK_CASH) fill_rect(B, px + 1, py + 1, 2, 2, P_GOLD_DK);
    }

    /* Guards & Player */
    for (int i = 0; i < G.nguards; i++) {
        int gx = ox + (int)(G.guards[i].x * cell);
        int gy = oy + (int)(G.guards[i].y * cell);
        fill_rect(B, gx - 1, gy - 1, 3, 3, P_RED);
    }
    int px = ox + (int)(G.px * cell), py = oy + (int)(G.py * cell);
    fill_rect(B, px - 1, py - 1, 3, 3, D.fast ? P_WHITE : P_EMERALD);

    draw_text_center(B, "TAP: BACK", 132, P_CREAM, 1);
}

static void draw_title(const band_t *B)
{
    draw_world(B);
    /* Dark vignette card framing Title cleanly over live isometric cottage diorama! */
    draw_box(B, 22, 28, 111, 46, P_INK, P_GOLD);
    draw_text_center(B, "NIGHT", 34, P_GOLD, 2);
    draw_text_center(B, "HEIST", 52, P_WHITE, 2);

    draw_box(B, 22, 82, 111, 17, P_INK, P_CYAN);
    draw_text_center(B, "3D STEALTH PUZZLE", 87, P_CYAN, 1);

    if (D.blink) {
        draw_box(B, 34, 108, 87, 15, P_EMERALD_DK, P_EMERALD);
        draw_text_center(B, "TAP TO PLAY", 112, P_WHITE, 1);
    }
    draw_text_center(B, "PWR: MENU", 131, P_SILVER, 1);
}

static void draw_select(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_BG);
    const level_meta_t *m = &LEVEL_META[G.sel_level];
    bool locked = G.sel_level > G.save.unlocked;

    draw_text_center(B, "SELECT TARGET", 12, P_GOLD, 1);
    char buf[32];
    snprintf(buf, sizeof(buf), "CASH: $%lu", (unsigned long)G.save.cash);
    draw_text_center(B, buf, 23, P_EMERALD, 1);

    /* Main Target Card */
    draw_box(B, 24, 36, 107, 70, P_INK, locked ? P_RED_DK : P_GOLD);
    snprintf(buf, sizeof(buf), "JOB %d / %d", G.sel_level + 1, NUM_LEVELS);
    draw_text_center(B, buf, 41, locked ? P_GREY : P_CYAN, 1);
    draw_text_center(B, m->name, 52, locked ? P_GREY : P_WHITE, 1);

    /* Mini isometric building preview badge */
    int bx = LC, by = 78;
    uint8_t top, left, right;
    theme_t old = G.theme;
    G.theme = (theme_t)m->theme;
    theme_walls(&top, &left, &right);
    G.theme = old;
    draw_iso_box(B, bx, by, 14, 7, 10 + G.sel_level, top, left, right, P_INK);
    if (locked) {
        draw_text_center(B, "LOCKED", 68, P_RED, 1);
    } else {
        snprintf(buf, sizeof(buf), "$%u", (unsigned)m->target_val);
        draw_text_center(B, buf, 86, P_GOLD, 1);
        /* Earned 1..3 stars */
        int st = G.save.stars[G.sel_level];
        for (int i = 0; i < 3; i++) {
            int sx = LC - 11 + i * 9;
            fill_rect(B, sx, 96, 5, 5, i < st ? P_GOLD : P_DGREY);
        }
    }

    /* Left / Right arrows */
    draw_text(B, "<", 12, 66, P_GOLD, 2);
    draw_text(B, ">", LW - 22, 66, P_GOLD, 2);

    /* Bottom buttons: GEAR SHOP | BREAK IN */
    draw_box(B, 26, 114, 48, 16, P_BLUE_DK, P_CYAN);
    draw_text(B, "GEAR", 38, 119, P_CYAN, 1);
    draw_box(B, 80, 114, 49, 16, locked ? P_DGREY : P_EMERALD_DK, locked ? P_GREY : P_EMERALD);
    draw_text(B, locked ? "LOCK" : "CASE", 92, 119, P_WHITE, 1);

    if (G.toast_t > 0 && G.toast[0]) draw_text_center(B, G.toast, 134, G.toast_col, 1);
}

static void draw_brief(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_BG);
    const level_meta_t *m = &LEVEL_META[G.sel_level];
    char buf[32];

    draw_text_center(B, "HEIST CONTRACT", 14, P_GOLD, 1);
    draw_box(B, 18, 28, 119, 76, P_INK, P_GOLD_DK);
    draw_text_center(B, m->name, 34, P_WHITE, 1);

    draw_text_center(B, "STEAL TARGET:", 48, P_GREY, 1);
    draw_text_center(B, m->target_name, 58, P_GOLD_HI, 1);

    snprintf(buf, sizeof(buf), "PAYOUT: $%u+", (unsigned)m->target_val);
    draw_text_center(B, buf, 72, P_EMERALD, 1);
    draw_text_center(B, m->intel, 84, P_CYAN, 1);
    draw_text_center(B, "SEARCH & ESCAPE!", 94, P_CREAM, 1);

    draw_box(B, 26, 112, 42, 16, P_DGREY, P_GREY);
    draw_text(B, "BACK", 35, 117, P_WHITE, 1);
    draw_box(B, 72, 112, 57, 16, P_EMERALD_DK, P_EMERALD);
    draw_text(B, "BREAK IN", 77, 117, P_WHITE, 1);
}

static void draw_shop(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_BG);
    draw_text_center(B, "HIDEOUT GEAR", 11, P_GOLD, 1);
    char buf[32];
    snprintf(buf, sizeof(buf), "CASH: $%lu", (unsigned long)G.save.cash);
    draw_text_center(B, buf, 22, P_EMERALD, 1);

    static const char *const NAMES[4] = {"BOOTS", "PICKS", "EMP", "CLOAK"};
    static const int BASE[4] = {350, 400, 500, 450};
    uint8_t lvs[4] = {G.save.up_boots, G.save.up_picks, G.save.up_emp, G.save.up_cloak};

    for (int i = 0; i < 4; i++) {
        int y = 34 + i * 21;
        int cost = lvs[i] >= 3 ? -1 : BASE[i] * (lvs[i] + 1);
        bool afford = cost > 0 && (int)G.save.cash >= cost;
        draw_box(B, 20, y, 115, 18, P_INK, afford ? P_EMERALD : P_DGREY);
        draw_text(B, NAMES[i], 25, y + 5, P_WHITE, 1);
        /* Level pips */
        for (int k = 0; k < 3; k++)
            fill_rect(B, 63 + k * 6, y + 6, 4, 5, k < lvs[i] ? P_GOLD : P_DGREY);
        if (cost < 0) {
            draw_text(B, "MAX", 104, y + 5, P_GOLD, 1);
        } else {
            snprintf(buf, sizeof(buf), "$%d", cost);
            draw_text(B, buf, 96, y + 5, afford ? P_EMERALD : P_GREY, 1);
        }
    }

    draw_box(B, 48, 122, 59, 15, P_BLUE_DK, P_CYAN);
    draw_text_center(B, "DONE", 126, P_WHITE, 1);
    if (G.toast_t > 0 && G.toast[0]) draw_text_center(B, G.toast, 140, G.toast_col, 1);
}

static void draw_pause(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_INK);
    draw_text_center(B, "PAUSED", 14, P_GOLD, 1);
    static const char *const SND[3] = {"SOUND: OFF", "SOUND: LOW", "SOUND: ON"};
    const char *rows[4] = {
        "RESUME",
        (G.prev_mode == MODE_PLAY) ? "BLUEPRINT MAP" : "HIDEOUT GEAR",
        "SELECT TARGET",
        SND[G.save.sound % 3],
    };
    for (int i = 0; i < 4; i++) {
        int y = 34 + i * 20;
        draw_box(B, 24, y, 107, 16, P_NIGHT_BG, i == 0 ? P_EMERALD : P_GREY);
        draw_text_center(B, rows[i], y + 4, i == 0 ? P_EMERALD : P_WHITE, 1);
    }
    int y4 = 34 + 4 * 20;
    draw_box(B, 24, y4, 51, 16, P_BLUE_DK, P_CYAN);
    draw_text(B, "CO-OP", 34, y4 + 4, P_CYAN, 1);
    draw_box(B, 80, y4, 51, 16, P_NIGHT_BG, P_GOLD);
    draw_text(B, "LOBBY", 90, y4 + 4, P_GOLD, 1);
    draw_text_center(B, "HOLD PWR: OFF", 136, P_GREY, 1);
}

static void draw_mp_menu(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_INK);
    draw_text_center(B, "CO-OP HEIST", 14, P_CYAN, 1);
    draw_text_center(B, mp_state_str(), 25, G.mp.linked ? P_EMERALD : P_GOLD, 1);
    static const char *const L[5] = {"AUTO LINK", "HOST (P1)", "JOIN (P2)", "OFF (SOLO)", "BACK"};
    for (int i = 0; i < 5; i++) {
        int y = 38 + i * 20;
        draw_box(B, 26, y, 103, 16, P_NIGHT_BG, i == 4 ? P_GOLD : P_CYAN_DK);
        draw_text_center(B, L[i], y + 4, i == 4 ? P_GOLD : P_WHITE, 1);
    }
}

static void draw_complete(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_BG);
    draw_text_center(B, "HEIST CLEAN!", 16, P_EMERALD, 1);
    draw_text_center(B, LEVEL_META[G.level].name, 28, P_WHITE, 1);

    /* Stars earned */
    for (int i = 0; i < 3; i++) {
        int sx = LC - 22 + i * 18;
        draw_box(B, sx, 40, 12, 12, i < G.last_stars ? P_GOLD : P_DGREY, P_WHITE);
        if (i < G.last_stars) draw_text(B, "*", sx + 4, 43, P_INK, 1);
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "PAYOUT +$%d", G.last_payout);
    draw_text_center(B, buf, 58, P_GOLD, 1);
    snprintf(buf, sizeof(buf), "LOOT %d/%d  ALERTS %d", G.loot_count, G.loot_total, G.alerts_triggered);
    draw_text_center(B, buf, 72, P_CREAM, 1);
    if (G.last_new_unlock) {
        draw_text_center(B, "NEW TARGET OPEN!", 86, P_CYAN, 1);
    } else if (G.level == NUM_LEVELS - 1) {
        draw_text_center(B, "MASTER THIEF!", 86, P_GOLD_HI, 1);
    }

    draw_box(B, 26, 108, 48, 17, P_BLUE_DK, P_CYAN);
    draw_text(B, "GEAR", 38, 113, P_CYAN, 1);
    draw_box(B, 80, 108, 49, 17, P_EMERALD_DK, P_EMERALD);
    draw_text(B, "NEXT", 92, 113, P_WHITE, 1);
}

static void draw_busted(const band_t *B)
{
    draw_world(B);
    draw_box(B, 22, 34, 111, 56, P_INK, P_RED);
    draw_text_center(B, "BUSTED!", 42, P_RED, 2);
    draw_text_center(B, "SECURITY CAUGHT YOU", 64, P_CREAM, 1);
    draw_text_center(B, "LOOT DROPPED!", 76, P_GREY, 1);

    draw_box(B, 26, 106, 48, 17, P_DGREY, P_GREY);
    draw_text(B, "MENU", 38, 111, P_WHITE, 1);
    draw_box(B, 80, 106, 49, 17, P_RED_DK, P_GOLD);
    draw_text(B, "RETRY", 90, 111, P_WHITE, 1);
}

void draw_band(const band_t *B)
{
    switch (G.mode) {
    case MODE_TITLE:    draw_title(B); break;
    case MODE_SELECT:   draw_select(B); break;
    case MODE_BRIEF:    draw_brief(B); break;
    case MODE_PLAY:     draw_world(B); draw_hud(B); break;
    case MODE_MAP:      draw_blueprint_map(B); break;
    case MODE_SHOP:     draw_shop(B); break;
    case MODE_PAUSE:    draw_pause(B); break;
    case MODE_MP_MENU:  draw_mp_menu(B); break;
    case MODE_COMPLETE: draw_complete(B); break;
    case MODE_BUSTED:   draw_busted(B); break;
    }
}
