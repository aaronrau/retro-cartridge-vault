// Mini GP 8-bit band renderer: 256-color 16-bit Japanese pixel-art anime arcade karts, sunlit
// Grand Prix title & turntable pit-lane garage, supersampled 360-degree rotated top-down racing
// karts with boost flames & drift sparks, pixel-art scenery/item cubes/rockets, and cel-shaded HUD.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "help.h"
#include "mg_art_data.h"

static struct {
    int cam_x, cam_y;
    bool blink;
    int anim;
    uint8_t ring[NSEG];
    uint8_t preview[MINIMAP_N][MINIMAP_N];
    int preview_course;
} D = {.preview_course = -1};

static uint8_t s_bg_cache[LH][LW];
static int s_bg_loaded = -1;

/* ------------------------------------------------------------------ Background & UI helpers */

static void ensure_bg_art(mg_bg_id_t id)
{
    if (s_bg_loaded != (int)id) {
        mg_decode_bg(id, s_bg_cache);
        s_bg_loaded = (int)id;
    }
}

static void draw_bg_art(const band_t *B, mg_bg_id_t id)
{
    ensure_bg_art(id);
    for (int y = B->y0; y < B->y1; y++) {
        int xa = gfx_xa[y], xb = gfx_xb[y];
        if (xb > xa) memcpy(gfx_row(B, y) + xa, s_bg_cache[y] + xa, (size_t)(xb - xa));
    }
}

static void draw_bg_night(const band_t *B)
{
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t c = (y < 24 || y > 134) ? P_SHADOW : P_DARK;
        hspan(B, y, gfx_xa[y], gfx_xb[y], c);
    }
    /* Crisp subtle checkered racing trim line at top */
    for (int y = gfx_maxi(B->y0, 5); y < gfx_mini(B->y1, 8); y++) {
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            if (((x >> 2) + (y >> 1)) & 1) pset(B, x, y, P_PANEL_HI);
        }
    }
}

static void draw_big(const band_t *B, int row, const char *t, uint8_t tc, const char *v, uint8_t vc)
{
    int x = LC - BIG_BW / 2, y = BIG_Y0 + row * BIG_DY;
    if (y >= B->y1 || y + BIG_BH + 1 <= B->y0) return;
    uint8_t edge = (tc == P_GOLD || vc == P_GREEN) ? P_GOLD : (tc == P_CYAN ? P_CYAN : P_PANEL_EDGE);
    draw_pill(B, x, y, BIG_BW, BIG_BH, P_PANEL, P_PANEL_HI, edge);
    if (v && v[0]) {
        draw_text(B, t, x + 6, y + 4, tc, 1);
        draw_text(B, v, x + BIG_BW - 6 - text_width(v, 1), y + 4, vc, 1);
    } else {
        draw_text(B, t, LC - text_width(t, 1) / 2, y + 4, tc, 1);
    }
}

/* ------------------------------------------------------------------ themed track tiles */

static uint8_t tile_pixel(uint8_t tt, int tx, int ty, int rx, int ry)
{
    uint8_t theme = COURSES[T.course % COURSE_COUNT].theme;
    switch (tt) {
    case TT_ROAD:
        if (theme == TER_DESERT) {
            bool speck = ((tx * 7 + rx * 3 + ty * 5 + ry) & 15) == 0;
            return speck ? P_DIRT_DK : P_DIRT;
        }
        if (theme == TER_NIGHT) {
            bool grid = (rx == 0 || ry == 0) && (((rx + ry) & 3) == 0);
            return grid ? P_NEON_DK : P_NEON_RD;
        }
        return (((rx + ry + tx + ty) & 7) == 0) ? P_ROAD_DK : P_ROAD;

    case TT_ICE: {
        bool sheen = ((rx + ry) == 7) || ((rx + ry) == 19);
        return sheen ? P_ICE_HI : P_ICE;
    }

    case TT_CURB: {
        bool alt = ((tx + ty) & 1) != 0;
        if (theme == TER_NIGHT) return alt ? P_NEON_C : P_NEON_M;
        if (theme == TER_DESERT) return alt ? P_ROCK_HI : P_LINE_Y;
        return alt ? P_CURB_R : P_CURB_W;
    }

    case TT_START:
        return (((rx >> 2) + (ry >> 2)) & 1) ? P_WHITE : P_DARK;

    case TT_BOOST: {
        /* Animated glowing chevrons */
        int phase = (rx + ry + D.anim * 2) & 7;
        if (phase < 3) return P_BOOST_HI;
        if (phase < 6) return P_BOOST;
        return (theme == TER_NIGHT) ? P_NEON_C : P_ROAD_DK;
    }

    case TT_SHORTCUT:
        if (theme == TER_DESERT) return (((rx + ry) & 3) == 0) ? P_MUD_DK : P_MUD;
        if (theme == TER_ICE) return (((rx + ry) & 3) == 0) ? P_WOOD_DK : P_WOOD;
        return (((rx * 3 + ry) & 7) == 0) ? P_DIRT_DK : P_DIRT;

    case TT_OFFROAD:
        if (theme == TER_DESERT) return (((rx + ry * 2) & 7) == 0) ? P_SAND_DK : P_SAND;
        if (theme == TER_ICE) return (((rx * 5 + ry * 3) & 15) == 0) ? P_SNOW_DK : P_SNOW;
        if (theme == TER_NIGHT) return (((rx + ry) & 3) == 0) ? P_DARK : P_NEON_DK;
        return (((rx + tx * 3) & 7) == 0 && (ry & 3) == 0) ? P_GRASS_HI :
               (((rx + ry) & 7) == 0) ? P_GRASS_DK : P_GRASS;

    case TT_WALL:
    default:
        if (theme == TER_DESERT) return (((rx ^ ry) & 3) == 0) ? P_ROCK_DK : (ry < 5 ? P_ROCK_HI : P_ROCK);
        if (theme == TER_ICE) return (((rx + ry) & 7) == 0) ? P_PINE_HI : P_PINE_DK;
        if (theme == TER_NIGHT) return (((rx + D.anim) & 7) == 0 && (ry & 3) == 0) ? P_WATER_HI : P_WATER_DK;
        return (((rx + ry) & 3) == 0) ? P_PINE_DK : P_PINE;
    }
}

static void draw_track_row(const band_t *B, int y)
{
    int wy = D.cam_y - LC + y;
    int ty = wy >> TSH, ry = wy & 15;
    uint8_t *row = gfx_row(B, y);
    int xa = gfx_xa[y], xb = gfx_xb[y];
    int x = xa;
    while (x < xb) {
        int wx = D.cam_x - LC + x;
        int tx = wx >> TSH, rx = wx & 15;
        int n = gfx_mini(TS - rx, xb - x);
        uint8_t tt = (tx >= 0 && ty >= 0 && tx < MAP_N && ty < MAP_N) ? T.tiles[ty][tx] : TT_WALL;
        for (int k = 0; k < n; k++) {
            row[x + k] = tile_pixel(tt, tx, ty, rx + k, ry);
        }
        x += n;
    }
}

/* ------------------------------------------------------------------ race scene & HUD */

static void draw_minimap(const band_t *B, int mx0, int my0, const uint8_t mm[MINIMAP_N][MINIMAP_N], int scale, bool show_karts)
{
    int sz = MINIMAP_N * scale;
    if (my0 - 2 >= B->y1 || my0 + sz + 3 <= B->y0) return;
    draw_pill(B, mx0 - 2, my0 - 2, sz + 4, sz + 4, P_SHADOW, P_DARK, P_PANEL_EDGE);
    uint8_t theme = COURSES[show_karts ? T.course : W.course].theme;
    uint8_t rd_col = (theme == TER_ICE) ? P_ICE : (theme == TER_NIGHT) ? P_NEON_C :
                     (theme == TER_DESERT) ? P_SAND : P_SILVER;
    for (int my = 0; my < MINIMAP_N; my++) {
        int sy = my0 + my * scale;
        if (sy + scale <= B->y0 || sy >= B->y1) continue;
        for (int mx = 0; mx < MINIMAP_N; mx++) {
            uint8_t v = mm[my][mx];
            if (!v) continue;
            uint8_t c = (v == 2) ? P_WHITE : (v == 3) ? P_GOLD : rd_col;
            if (scale == 1) pset(B, mx0 + mx, sy, c);
            else fill_rect(B, mx0 + mx * scale, sy, scale, scale, c);
        }
    }
    if (show_karts) {
        for (int i = W.nkarts - 1; i >= 0; i--) {
            const kart_t *k = &W.karts[i];
            if (!k->used) continue;
            int kx = mx0 + clampi((int)(k->x * MINIMAP_N / WORLD_SZ), 0, MINIMAP_N - 1) * scale;
            int ky = my0 + clampi((int)(k->y * MINIMAP_N / WORLD_SZ), 0, MINIMAP_N - 1) * scale;
            uint8_t c = k->is_human ? (D.blink ? P_WHITE : P_GOLD) :
                        k->is_peer ? P_CYAN : P_RED;
            fill_rect(B, kx - (k->is_human || k->is_peer ? 1 : 0), ky - (k->is_human || k->is_peer ? 1 : 0),
                      k->is_human || k->is_peer ? 3 : 2, k->is_human || k->is_peer ? 3 : 2, c);
        }
    }
}

static void draw_race(const band_t *B)
{
    /* Lightning zap full-screen flash */
    if (W.zap_flash > 0.25f) {
        for (int y = B->y0; y < B->y1; y++) hspan(B, y, gfx_xa[y], gfx_xb[y], P_ZAP);
    } else {
        for (int y = B->y0; y < B->y1; y++) draw_track_row(B, y);
    }

    /* Pixel-art course scenery props */
    uint8_t theme = COURSES[T.course % COURSE_COUNT].theme;
    for (int i = 0; i < T.nprops; i++) {
        int sx = LC + T.props[i].x - D.cam_x;
        int sy = LC + T.props[i].y - D.cam_y;
        if (sy + 12 < B->y0 || sy - 12 >= B->y1 || sx < -12 || sx > LW + 12) continue;
        bool flip = (i & 1) != 0;
        if (theme == TER_DESERT) {
            fill_circle(B, sx + 1, sy + 2, 7, P_SHADOW);
            mg_draw_sprite_center(B, MG_SPR_ROCK, sx, sy, flip, NULL);
        } else if (theme == TER_ICE) {
            fill_circle(B, sx + 1, sy + 2, 7, P_SHADOW);
            mg_draw_sprite_center(B, T.props[i].kind ? MG_SPR_SNOW_PINE : MG_SPR_PINE, sx, sy, flip, NULL);
        } else if (theme == TER_NIGHT) {
            mg_draw_sprite_center(B, MG_SPR_PYLON, sx, sy, false, NULL);
            uint8_t glow = ((D.anim + i) & 2) ? (T.props[i].kind ? P_NEON_M : P_NEON_C) : P_WHITE;
            fill_circle(B, sx, sy, 1, glow);
        } else {
            fill_circle(B, sx + 1, sy + 2, 7, P_SHADOW);
            mg_draw_sprite_center(B, MG_SPR_PINE, sx, sy, flip, NULL);
        }
    }

    /* Dropped Oil Slicks */
    for (int i = 0; i < MAX_HAZ; i++) {
        if (!W.haz[i].used) continue;
        int sx = LC + (int)W.haz[i].x - D.cam_x;
        int sy = LC + (int)W.haz[i].y - D.cam_y;
        if (sy + 8 < B->y0 || sy - 8 >= B->y1 || sx < -8 || sx > LW + 8) continue;
        fill_circle(B, sx, sy, 6, P_OIL);
        fill_circle(B, sx - 2, sy - 1, 2, P_OIL_HI);
        pset(B, sx - 2, sy - 2, P_WHITE);
    }

    /* Glowing Pixel-Art '?' Mystery Item Cubes */
    for (int i = 0; i < T.nibox; i++) {
        if (T.ibox[i].cool > 0) continue;
        int sx = LC + (int)T.ibox[i].x - D.cam_x;
        int sy = LC + (int)T.ibox[i].y - D.cam_y;
        if (sy + 11 < B->y0 || sy - 11 >= B->y1 || sx < -11 || sx > LW + 11) continue;
        int bob = ((D.anim + i * 2) >> 2) & 1;
        fill_circle(B, sx + 1, sy + 5, 4, P_SHADOW);
        mg_draw_sprite_center(B, MG_SPR_ITEMBOX, sx, sy - bob, false, NULL);
        /* Sparkling corner glints */
        int sp = (D.anim + i) & 3;
        if (sp == 0) pset(B, sx - 6, sy - 6 - bob, P_WHITE);
        else if (sp == 2) pset(B, sx + 6, sy - 4 - bob, P_GOLD);
    }

    /* FX particles (below karts/missiles) */
    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &W.fx[i];
        if (!f->used) continue;
        int sx = LC + (int)f->x - D.cam_x;
        int sy = LC + (int)f->y - D.cam_y;
        if (sy + 6 < B->y0 || sy - 6 >= B->y1 || sx < -6 || sx > LW + 6) continue;
        int r = f->t < f->len * 0.5f ? 2 : 1;
        uint8_t c = f->kind == 1 ? P_SPARK_B : f->kind == 2 ? P_SPARK_G :
                    f->kind == 3 ? P_FIRE_HI : f->kind == 4 ? P_RED :
                    f->kind == 5 ? P_ZAP : P_SMOKE_HI;
        fill_circle(B, sx, sy, r, c);
    }

    /* Supersampled 360-degree Pixel-Art Arcade Karts (NPCs first, then P2, then Player on top) */
    for (int i = W.nkarts - 1; i >= 0; i--) {
        const kart_t *k = &W.karts[i];
        if (!k->used) continue;
        int sx = LC + (int)k->x - D.cam_x;
        int sy = LC + (int)k->y - D.cam_y;
        float kscale = 1.0f;
        if (k->hop_t > 0) {
            sy -= 2;
            kscale = 1.08f;
        }
        if (sy + 26 < B->y0 || sy - 26 >= B->y1 || sx < -26 || sx > LW + 26) continue;
        int dl = k->drift_t >= 1.25f ? 2 : k->drift_t >= 0.55f ? 1 : 0;
        mg_draw_top_kart(B, sx, sy, k->a + k->spin_ang, k->spec, k->col,
                         KARTS[k->spec % KART_COUNT].col, kscale,
                         k->star_t > 0, k->boost_t > 0, dl, D.anim);
        if (k->horn_t > 0) ring_circle(B, sx, sy, 12 + (int)((0.4f - k->horn_t) * 28), P_GOLD);
        if (k->is_peer) {
            const char *tag = k->name;
            int tw = text_width(tag, 1);
            draw_text_outline(B, tag, sx - tw / 2, sy - 18, P_CYAN, P_SHADOW, 1);
        }
    }

    /* Flaming Rotated Pixel-Art Homing Rockets */
    for (int i = 0; i < MAX_PROJ; i++) {
        const proj_t *p = &W.proj[i];
        if (!p->used) continue;
        int sx = LC + (int)p->x - D.cam_x;
        int sy = LC + (int)p->y - D.cam_y;
        if (sy + 12 < B->y0 || sy - 12 >= B->y1 || sx < -12 || sx > LW + 12) continue;
        mg_draw_rocket(B, sx, sy, p->a, D.anim);
    }

    /* --- Arcade HUD --- */
    const kart_t *me = &W.karts[0];
    static const char *const ORD[6] = {"1ST", "2ND", "3RD", "4TH", "5TH", "6TH"};
    char hud[24];
    snprintf(hud, sizeof(hud), "%s/%d L%d/%d", ORD[clampi(me->rank - 1, 0, 5)], W.nkarts,
             clampi(me->lap, 1, RACE_LAPS), RACE_LAPS);
    uint8_t rcol = me->rank == 1 ? P_GOLD : me->rank <= 3 ? P_CYAN : P_WHITE;
    int hw = text_width(hud, 1);
    draw_pill(B, LC - hw / 2 - 4, 12, hw + 8, 11, P_PANEL, P_PANEL_HI, rcol);
    draw_text(B, hud, LC - hw / 2, 14, rcol, 1);

    /* Held Item Box Pill (tappable or press BOOT) */
    if (me->roulette_t > 0 || me->item != ITEM_NONE) {
        uint8_t show_it = me->roulette_t > 0 ? (uint8_t)(1 + (D.anim % (ITEM_COUNT - 1))) : me->item;
        const char *iname = ITEM_NAMES[show_it];
        int w = text_width(iname, 1) + 10;
        uint8_t edge = me->roulette_t > 0 ? ((D.anim & 1) ? P_GOLD : P_WHITE) :
                       (show_it == ITEM_STAR ? P_CYAN : show_it == ITEM_ROCKET ? P_RED : P_GOLD);
        draw_pill(B, LC - w / 2, 24, w, 11, P_PANEL, P_PANEL_HI, edge);
        draw_text(B, iname, LC - text_width(iname, 1) / 2, 26, edge, 1);
    }

    /* Compact live Minimap on right-center (x=114..146, y=61..93 — 100% inside round bezel) */
    draw_minimap(B, 114, 61, T.minimap, 1, true);

    /* Wrong Way warning or Race Timer pill at bottom */
    if (me->wrong_way && D.blink) {
        draw_label_outline(B, "WRONG WAY!", 44, P_RED, P_SHADOW, 1);
    }
    int mins = (int)(W.race_t / 60.0f);
    float secs = W.race_t - mins * 60.0f;
    snprintf(hud, sizeof(hud), "%d:%04.1f", mins, secs);
    int tw = text_width(hud, 1);
    draw_pill(B, LC - tw / 2 - 4, 130, tw + 8, 11, P_PANEL, 0, P_PANEL_EDGE);
    draw_text(B, hud, LC - tw / 2, 132, P_WHITE, 1);
}

/* ------------------------------------------------------------------ Menus & Selectors */

static void draw_showcase_shadow(const band_t *B, int cx, int y0, int rx)
{
    if (y0 + 3 <= B->y0 || y0 >= B->y1) return;
    hspan(B, y0,     cx - rx + 4, cx + rx - 4, P_SHADOW);
    hspan(B, y0 + 1, cx - rx,     cx + rx,     P_SHADOW);
    hspan(B, y0 + 2, cx - rx + 5, cx + rx - 5, P_SHADOW);
}

static void draw_title(const band_t *B)
{
    draw_bg_art(B, MG_BG_TITLE);

    /* Bold double-outlined golden Japanese arcade title logo (100% inside top circular arc) */
    int tw = text_width("MINI GP", 2);
    int tx = LC - tw / 2;
    draw_text(B, "MINI GP", tx + 1, 19, P_SHADOW, 2);
    draw_text(B, "MINI GP", tx - 1, 18, P_SHADOW, 2);
    draw_text_outline(B, "MINI GP", tx, 17, P_GOLD, P_GOLD_DK, 2);

    /* Hero 3/4 pixel-art showcase kart with lively idle engine rumble & exhaust sparks */
    int bob = ((int)(W.t * 14.0f) & 1);
    draw_showcase_shadow(B, LC, 64, 24);
    mg_draw_sprite(B, (mg_spr_id_t)(MG_SPR_SHOW_0 + (W.my_kart % KART_COUNT)), LC, 67 + bob, false, NULL);
    /* Subtle lively exhaust flame glint behind rear tail on right */
    int ex = LC + 28 + (D.anim & 3);
    int ey = 52 + bob - ((D.anim >> 1) & 1);
    if ((D.anim & 3) < 2) {
        fill_circle(B, ex, ey, 2, P_FIRE);
        pset(B, ex - 1, ey, P_FIRE_HI);
    }

    /* 3 sleek cel-shaded touch pills matching exact hitboxes (64..84, 84..103, 103..124) */
    int y0 = 67;
    const char *btns[3] = {"SINGLE RACE", "GRAND PRIX", W.mp.linked ? "2P LINKED!" : "2P BLUETOOTH"};
    uint8_t cols[3]  = {P_GOLD, P_CYAN, W.mp.linked ? P_GREEN : P_WHITE};
    uint8_t edges[3] = {P_GOLD, P_CYAN, W.mp.linked ? P_GREEN : P_PANEL_EDGE};
    for (int i = 0; i < 3; i++) {
        int y = y0 + i * 19;
        draw_pill(B, LC - 52, y, 104, 15, P_PANEL, P_PANEL_HI, edges[i]);
        draw_text(B, btns[i], LC - text_width(btns[i], 1) / 2, y + 4, cols[i], 1);
    }
    draw_label_outline(B, "PWR: MENU", 128, P_SILVER, P_SHADOW, 1);
}

static void draw_stat_bar(const band_t *B, const char *lbl, int y, int val, uint8_t col)
{
    if (y >= B->y1 || y + 6 <= B->y0) return;
    draw_text(B, lbl, 29, y, P_SILVER, 1);
    for (int i = 0; i < 5; i++) {
        int bx = 54 + i * 14;
        if (i < val) {
            fill_rect(B, bx, y + 1, 11, 4, col);
            hspan(B, y + 1, bx, bx + 11, P_WHITE);
            hspan(B, y + 1, bx + 1, bx + 10, col);
        } else {
            fill_rect(B, bx, y + 1, 11, 4, P_DARK);
        }
    }
}

static void draw_garage(const band_t *B)
{
    draw_bg_art(B, MG_BG_GARAGE);
    const kart_spec_t *k = &KARTS[W.my_kart % KART_COUNT];
    draw_label_outline(B, "PICK KART", 11, P_GOLD, P_SHADOW, 1);

    /* Left/right selector arrows flanking the gleaming spotlight turntable */
    draw_text_outline(B, "<", 20, 35, P_GOLD, P_SHADOW, 2);
    draw_text_outline(B, ">", LW - 30, 35, P_GOLD, P_SHADOW, 2);

    /* Grounded hero 3/4 pixel-art kart sitting right on top of the checkered podium */
    int bob = ((int)(W.t * 12.0f) & 1);
    draw_showcase_shadow(B, LC, 60, 24);
    mg_draw_sprite(B, (mg_spr_id_t)(MG_SPR_SHOW_0 + (W.my_kart % KART_COUNT)), LC, 63 + bob, false, NULL);

    draw_label_outline(B, k->name, 67, P_GOLD, P_SHADOW, 1);
    draw_label_outline(B, k->tag, 76, P_CYAN, P_SHADOW, 1);

    /* Sleek cel-shaded stats card on dark showroom floor (crisp 8px row pitch) */
    draw_pill(B, 24, 85, 107, 36, P_PANEL, P_PANEL_HI, P_PANEL_EDGE);
    draw_stat_bar(B, "SPD", 88,  k->s_spd,  P_RED);
    draw_stat_bar(B, "ACC", 96,  k->s_acc,  P_GOLD);
    draw_stat_bar(B, "GRP", 104, k->s_grip, P_CYAN);
    draw_stat_bar(B, "OFF", 112, k->s_off,  P_GREEN);

    const char *ok = W.mp.linked && W.menu_from == MODE_MENU ? "DONE" : "NEXT >";
    draw_pill(B, LC - 44, 123, 88, 14, P_PANEL, P_PANEL_HI, P_GOLD);
    draw_text(B, ok, LC - text_width(ok, 1) / 2, 127, P_GOLD, 1);
}

static void draw_course_select(const band_t *B)
{
    draw_bg_night(B);
    const course_spec_t *c = &COURSES[W.course % COURSE_COUNT];
    draw_label_outline(B, W.cup_mode ? "GRAND PRIX" : "PICK COURSE", 11, P_GOLD, P_SHADOW, 1);

    if (D.preview_course != W.course) {
        track_preview_minimap(W.course, D.preview);
        D.preview_course = W.course;
    }
    draw_text_outline(B, "<", 20, 44, P_GOLD, P_SHADOW, 2);
    draw_text_outline(B, ">", LW - 30, 44, P_GOLD, P_SHADOW, 2);
    draw_minimap(B, LC - MINIMAP_N / 2, 27, D.preview, 1, false);

    draw_label_outline(B, c->name, 66, P_WHITE, P_SHADOW, 1);
    draw_label(B, c->terrain, 77, P_CYAN, 1);
    draw_label(B, c->tip, 88, P_SILVER, 1);

    char rec[24];
    uint16_t bds = W.save.best_ds[W.course % COURSE_COUNT];
    if (bds > 0) snprintf(rec, sizeof(rec), "BEST %d:%04.1f", bds / 600, (bds % 600) / 10.0f);
    else snprintf(rec, sizeof(rec), "3 LAPS  %d KARTS", W.npcs_on ? MAX_KARTS : (W.mp.linked ? 2 : 1));
    draw_label(B, rec, 100, P_GOLD, 1);

    const char *go = W.mp.linked ? "START 2P!" : "RACE!";
    draw_pill(B, LC - 46, 114, 92, 16, P_PANEL, P_PANEL_HI, P_GREEN);
    draw_text(B, go, LC - text_width(go, 1) / 2, 119, P_GREEN, 1);
}

static void draw_results(const band_t *B)
{
    draw_bg_night(B);
    static const char *const ORD[6] = {"1ST", "2ND", "3RD", "4TH", "5TH", "6TH"};
    const kart_t *me = &W.karts[0];
    bool cup_done = W.cup_mode && (W.cup_race + 1 >= COURSE_COUNT);

    char hdr[24];
    if (cup_done) snprintf(hdr, sizeof(hdr), "CUP FINISH!");
    else snprintf(hdr, sizeof(hdr), "%s PLACE!", ORD[clampi(me->rank - 1, 0, 5)]);
    draw_label_outline(B, hdr, 12, me->rank == 1 ? P_GOLD : me->rank <= 3 ? P_CYAN : P_WHITE, P_SHADOW, 1);

    /* Compact sorted standings (up to 6 rows) */
    int order[MAX_KARTS];
    for (int i = 0; i < W.nkarts; i++) order[i] = i;
    for (int i = 1; i < W.nkarts; i++) {
        int key = order[i], j = i - 1;
        while (j >= 0) {
            bool better = cup_done ? (W.cup_pts[key] > W.cup_pts[order[j]]) : (W.karts[key].rank < W.karts[order[j]].rank);
            if (!better) break;
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }
    int nshow = gfx_mini(W.nkarts, 6);
    for (int r = 0; r < nshow; r++) {
        int ki = order[r];
        int y = 26 + r * 12;
        if (y >= B->y1 || y + 10 <= B->y0) continue;
        char row[40];
        if (W.cup_mode) snprintf(row, sizeof(row), "%d.%-5s %2u PTS", r + 1, W.karts[ki].name, (unsigned)W.cup_pts[ki]);
        else if (W.karts[ki].finished) snprintf(row, sizeof(row), "%d.%-5s %4.1fS", r + 1, W.karts[ki].name, W.karts[ki].finish_t);
        else snprintf(row, sizeof(row), "%d.%-5s  ---", r + 1, W.karts[ki].name);
        uint8_t col = ki == 0 ? P_GOLD : W.karts[ki].is_peer ? P_CYAN : P_WHITE;
        draw_text(B, row, 32, y, col, 1);
    }

    const char *act = (W.cup_mode && !cup_done) ? "NEXT TRACK" : "RACE AGAIN";
    draw_pill(B, LC - 48, 102, 96, 15, P_PANEL, P_PANEL_HI, P_GREEN);
    draw_text(B, act, LC - text_width(act, 1) / 2, 106, P_GREEN, 1);
    draw_pill(B, LC - 38, 121, 76, 14, P_PANEL, P_PANEL_HI, P_PANEL_EDGE);
    draw_text(B, "TITLE", LC - text_width("TITLE", 1) / 2, 125, P_WHITE, 1);
}

static void draw_menu_main(const band_t *B)
{
    draw_label_outline(B, "MINI GP", 14, P_GOLD, P_SHADOW, 1);
    draw_big(B, 0, "RESUME", P_GOLD, NULL, 0);
    draw_big(B, 1, "KART", P_WHITE, KARTS[W.my_kart].name, P_CYAN);
    draw_big(B, 2, "COURSES", P_WHITE, NULL, 0);
    draw_big(B, 3, "BLUETOOTH", P_CYAN, mp_state_name(), W.mp.linked ? P_GREEN : P_GOLD);
    draw_big(B, 4, "SETTINGS", P_WHITE, NULL, 0);
    draw_label(B, "BOOT: HELP", 128, P_GREY, 1);
}

static void draw_menu_mp(const band_t *B)
{
    static const char *const CSHORT[COURSE_COUNT] = {"SUNNY", "DUST", "FROST", "NEON"};
    char sub[28];
    draw_label_outline(B, "BLUETOOTH", 11, P_CYAN, P_SHADOW, 1);
    if (W.mp.linked) {
        if (W.mp.rssi < 0) snprintf(sub, sizeof(sub), "%s %d DBM", W.mp.is_host ? "HOST" : "GUEST", (int)W.mp.rssi);
        else snprintf(sub, sizeof(sub), "YOU ARE %s", W.mp.is_host ? "HOST" : "GUEST");
        draw_label(B, sub, 21, P_GREEN, 1);
        draw_big(B, 0, "START 2P RACE", P_GREEN, NULL, 0);
        draw_big(B, 1, "2P GRAND PRIX", P_GOLD, NULL, 0);
        draw_big(B, 2, "COURSE", P_WHITE, CSHORT[W.course % COURSE_COUNT], P_CYAN);
        draw_big(B, 3, "NPCS", P_WHITE, W.mp.npcs_on ? "ON (6P)" : "OFF (1V1)", W.mp.npcs_on ? P_GREEN : P_GOLD);
        draw_big(B, 4, "DISCONNECT", P_RED, NULL, 0);
        snprintf(sub, sizeof(sub), "P1:%u  P2:%u", (unsigned)W.mp.my_wins, (unsigned)W.mp.peer_wins);
        draw_label(B, sub, 125, P_GOLD, 1);
        draw_label(B, "PWR: BACK", 135, P_GREY, 1);
    } else {
        bool a = W.mp.state == PLAT_MP_AUTO;
        bool h = W.mp.state == PLAT_MP_HOSTING;
        bool j = W.mp.state == PLAT_MP_SCANNING || W.mp.state == PLAT_MP_CONNECTING;
        bool o = W.mp.state == PLAT_MP_OFF;

        if (a) draw_label(B, "AUTO: FINDING", 21, P_GREEN, 1);
        else if (h) draw_label(B, "HOSTING: WAIT", 21, D.blink ? P_CYAN : P_WHITE, 1);
        else if (W.mp.state == PLAT_MP_CONNECTING) draw_label(B, "CONNECTING...", 21, P_GOLD, 1);
        else if (j) draw_label(B, "JOINING: SCAN", 21, D.blink ? P_GOLD : P_WHITE, 1);
        else draw_label(B, "OFF (SOLO)", 21, P_GREY, 1);

        draw_big(B, 0, a ? "> AUTO LINK" : "  AUTO LINK", a ? P_GREEN : P_WHITE, a ? "ON" : "", P_GREEN);
        draw_big(B, 1, h ? "> HOST GAME" : "  HOST GAME", h ? P_CYAN : P_WHITE, h ? "ON" : "", P_GREEN);
        draw_big(B, 2, j ? "> JOIN GAME" : "  JOIN GAME", j ? P_GOLD : P_WHITE, j ? "ON" : "", P_GREEN);
        draw_big(B, 3, o ? "> OFF (SOLO)" : "  TURN OFF", o ? P_GREY : P_RED, "", P_GREY);
        draw_big(B, 4, "BACK", P_GOLD, NULL, 0);

        if (a) {
            draw_label(B, "2 WATCHES NEAR", 125, P_CYAN, 1);
            draw_label(B, "LINKS ITSELF", 135, P_GREY, 1);
        } else if (h) {
            draw_label(B, "YOU ARE HOST", 125, P_CYAN, 1);
            draw_label(B, "P2: TAP JOIN", 135, P_GOLD, 1);
        } else if (j) {
            draw_label(B, "SCANNING...", 125, P_GOLD, 1);
            draw_label(B, "P1: TAP HOST", 135, P_CYAN, 1);
        } else {
            draw_label(B, "1:HOST 2:JOIN", 125, P_WHITE, 1);
            draw_label(B, "OR AUTO LINK", 135, P_CYAN, 1);
        }
    }
}

static void draw_menu_settings(const band_t *B)
{
    static const char *const SND[3] = {"OFF", "QUIET", "LOUD"};
    static const char *const STR[STEER_COUNT] = {"GYRO", "TILT", "TOUCH"};
    draw_label_outline(B, "SETTINGS", 14, P_GOLD, P_SHADOW, 1);
    draw_big(B, 0, "STEER", P_WHITE, STR[W.steer % STEER_COUNT], P_CYAN);
    draw_big(B, 1, "SOUND", P_WHITE, SND[W.sound % 3], W.sound ? P_GREEN : P_GREY);
    draw_big(B, 2, "NPCS", P_WHITE, W.npcs_on ? "ON (6P)" : "SOLO", W.npcs_on ? P_GREEN : P_GOLD);
    draw_big(B, 3, "HELP GUIDE", P_CYAN, NULL, 0);
    {
        int x = LC - BIG_BW / 2, y = BIG_Y0 + 4 * BIG_DY;
        if (y < B->y1 && y + BIG_BH + 1 > B->y0) {
            int hw = BIG_BW / 2 - 2;
            draw_pill(B, x, y, hw, BIG_BH, P_PANEL, P_PANEL_HI, P_GOLD);
            draw_text(B, "LIBRARY", x + hw / 2 - text_width("LIBRARY", 1) / 2, y + 4, P_GOLD, 1);
            draw_pill(B, x + hw + 4, y, hw, BIG_BH, P_PANEL, P_PANEL_HI, P_PANEL_EDGE);
            draw_text(B, "BACK", x + hw + 4 + hw / 2 - text_width("BACK", 1) / 2, y + 4, P_WHITE, 1);
        }
    }
}

static void draw_menu_help(const band_t *B)
{
    const help_page_t *h = &HELP[W.help_page % HELP_PAGES];
    draw_label_outline(B, h->title, 15, P_GOLD, P_SHADOW, 1);
    for (int i = 0; i < HELP_LINES && h->line[i]; i++) {
        draw_label(B, h->line[i], 30 + i * 12, P_WHITE, 1);
    }
    int w = HELP_PAGES * 9 - 4, x = LC - w / 2;
    for (int i = 0; i < HELP_PAGES; i++) {
        fill_rect(B, x + i * 9, 112, 5, 5, i == W.help_page ? P_GOLD : P_DGREY);
    }
    draw_label(B, W.help_page + 1 < HELP_PAGES ? "TAP: NEXT" : "TAP: DONE", 124, P_CYAN, 1);
}

/* ------------------------------------------------------------------ overlays & frame */

static void draw_overlays(const band_t *B)
{
    if (W.big_t > 0 && W.big[0]) {
        draw_label_outline(B, W.big, 52, W.big_col, P_SHADOW, 2);
    }
    if (W.banner_t > 0 && W.banner_a[0]) {
        int wa = text_width(W.banner_a, 1);
        int wb = W.banner_b[0] ? text_width(W.banner_b, 1) : 0;
        int w = gfx_maxi(wa, wb) + 14;
        int h = W.banner_b[0] ? 22 : 13;
        int y = 104;
        if (B->y1 > y && B->y0 < y + h + 1) {
            draw_pill(B, LC - w / 2, y, w, h, P_PANEL, P_PANEL_HI, P_GOLD);
            draw_text(B, W.banner_a, LC - wa / 2, y + 3, P_GOLD, 1);
            if (W.banner_b[0]) draw_text(B, W.banner_b, LC - wb / 2, y + 12, P_WHITE, 1);
        }
    }
}

void draw_prepare(void)
{
    D.blink = ((int)(W.t * 3.0f) & 1) == 0;
    D.anim = (int)(W.t * 10.0f);

    if (W.mode == MODE_TITLE) ensure_bg_art(MG_BG_TITLE);
    else if (W.mode == MODE_GARAGE) ensure_bg_art(MG_BG_GARAGE);

    float shx = 0, shy = 0;
    if (W.shake > 0.2f) {
        shx = sinf(W.t * 67.0f) * W.shake;
        shy = cosf(W.t * 53.0f) * W.shake;
    }
    D.cam_x = (int)lroundf(W.cx + shx);
    D.cam_y = (int)lroundf(W.cy + shy);

    memset(D.ring, 0, sizeof(D.ring));
    if (W.mode == MODE_RACE) {
        const kart_t *me = &W.karts[0];
        if (me->star_t > 0) {
            static const uint8_t RB[4] = {P_RED, P_GOLD, P_GREEN, P_CYAN};
            for (int s = 0; s < NSEG; s++) D.ring[s] = RB[(s + D.anim) & 3];
        } else if (me->drift_t > 0.35f) {
            uint8_t c = me->drift_t >= 1.25f ? P_SPARK_G : P_SPARK_B;
            int arc = clampi((int)(me->drift_t * 12), 2, 14);
            for (int i = -arc; i <= arc; i++) D.ring[(NSEG / 2 + i + NSEG) % NSEG] = c;
        }
        /* Subtle top-rim steering wheel pip when using GYRO wheel */
        if (W.steer == STEER_GYRO && W.tilt_valid && me->star_t <= 0) {
            float ws = wheel_steer();
            int seg = (int)lroundf(ws * 6.0f);
            int s = (seg + NSEG) % NSEG;
            D.ring[s] = fabsf(ws) > 0.75f ? P_GOLD : P_WHITE;
        }
        /* Cyan rim direction indicator toward P2 in 2P mode */
        if (W.mp.linked && W.nkarts >= 2 && W.karts[1].is_peer) {
            float dx = W.karts[1].x - me->x, dy = W.karts[1].y - me->y;
            if (dx * dx + dy * dy > 45.0f * 45.0f) {
                int s = ring_seg(atan2f(dy, dx));
                D.ring[s] = P_CYAN;
                D.ring[(s + 1) % NSEG] = P_CYAN_DK;
                D.ring[(s + NSEG - 1) % NSEG] = P_CYAN_DK;
            }
        }
    }
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;
    switch (W.mode) {
    case MODE_TITLE:   draw_title(B); break;
    case MODE_GARAGE:  draw_garage(B); break;
    case MODE_COURSE:  draw_course_select(B); break;
    case MODE_RACE:    draw_race(B); break;
    case MODE_RESULTS: draw_results(B); break;
    case MODE_MENU:
        draw_bg_night(B);
        switch (W.menu) {
        case MENU_MP:   draw_menu_mp(B); break;
        case MENU_SET:  draw_menu_settings(B); break;
        case MENU_HELP: draw_menu_help(B); break;
        default:        draw_menu_main(B); break;
        }
        break;
    default: break;
    }
    draw_overlays(B);
    gfx_clip(false);
    ring_draw(B, D.ring);
    gfx_clip(true);
}
