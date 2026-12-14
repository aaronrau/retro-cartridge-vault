// Monster Vale: 60 FPS 16-bit Japanese Pixel-Art Anime JRPG Renderer (155x155 circular AMOLED).
// 256-color pixel-art anime biome arenas, 64 elemental anime creatures (16 archetypes + 6-element
// hue-remap LUTs), Y-sorted 16-bit JRPG overworld with pixel-art trees/fountains/lanterns/hero/buddy,
// cream manga battle cards, cel-shaded anime UI pills & fluttering butterflies!
#include "game_int.h"
#include "mv_art_data.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t s_ring[NSEG];
static int s_cam_x, s_cam_y;

/* Single-slot LZSS decoded background cache (24 KB, decoded only when scene BG changes -> 60 FPS!) */
static uint8_t s_bg_cache[LH][LW];
static int     s_bg_loaded = -1;

/* Following partner monster buddy trail (bounces behind the hero on the forest trail!) */
static bool s_bud_init;
static int s_bud_last_px, s_bud_last_py;
static int s_bud_fx, s_bud_fy, s_bud_tx, s_bud_ty;

static mv_bg_id_t bg_for_biome(int biome)
{
    if (biome == Z_EMBER)  return MV_BG_EMBER;
    if (biome == Z_LAGOON) return MV_BG_LAGOON;
    if (biome == Z_STAR)   return MV_BG_STAR;
    return MV_BG_MEADOW;
}

static mv_bg_id_t bg_for_mode(void)
{
    if (W.mode == MODE_STARTER) return MV_BG_STARTER;
    if (W.mode == MODE_BATTLE)  return bg_for_biome(B.biome);
    if (W.mode == MODE_DEX) {
        uint8_t sp = W.dex_idx % MON_SPECIES;
        return bg_for_biome(mon_sp_biome(sp));
    }
    return MV_BG_STARTER;
}

static void blit_cached_bg(const band_t *B_band, int max_y, bool dim)
{
    int ya = B_band->y0;
    int yb = gfx_mini(B_band->y1, max_y);
    for (int y = ya; y < yb; y++) {
        int xa = gfx_xa[y], xb = gfx_xb[y];
        if (xa >= xb) continue;
        uint8_t *dst = gfx_row(B_band, y);
        const uint8_t *src = s_bg_cache[y];
        if (!dim) {
            memcpy(dst + xa, src + xa, (size_t)(xb - xa));
        } else {
            for (int x = xa; x < xb; x++) {
                dst[x] = ((x + y) & 1) ? P_NIGHT : src[x];
            }
        }
    }
}

static uint8_t btn_hi_color(uint8_t fill)
{
    switch (fill) {
    case P_RED:
    case P_FIRE:
    case P_FIRE_DK:  return P_FIRE_HI;
    case P_LEAF:
    case P_LEAF_DK:  return P_LEAF_HI;
    case P_AQUA:
    case P_AQUA_DK:
    case P_TEAL:     return P_AQUA_HI;
    case P_SHAD:
    case P_SHAD_DK:  return P_SHAD_HI;
    case P_ROAD_DK:  return P_SAND;
    case P_CREAM:    return P_WHITE;
    default:         return P_PANEL_HI;
    }
}

static void draw_btn(const band_t *B_band, int x, int y, int w, int h,
                     uint8_t fill, uint8_t edge, const char *txt, uint8_t tc)
{
    draw_pill(B_band, x, y, w, h, fill, edge, btn_hi_color(fill));
    int tw = text_width(txt, 1);
    int tx = x + (w - tw) / 2;
    int ty = y + (h - 7) / 2;
    if (tc == P_INK || tc == P_DGREY) draw_text(B_band, txt, tx, ty, tc, 1);
    else draw_text_outline(B_band, txt, tx, ty, tc, P_INK, 1);
}

static void draw_btn2(const band_t *B_band, int x, int y, int w, int h,
                      uint8_t fill, uint8_t edge, const char *l1, uint8_t c1,
                      const char *l2, uint8_t c2)
{
    draw_pill(B_band, x, y, w, h, fill, edge, btn_hi_color(fill));
    int w1 = text_width(l1, 1), w2 = text_width(l2, 1);
    if (c1 == P_INK || c1 == P_DGREY) draw_text(B_band, l1, x + (w - w1) / 2, y + 3, c1, 1);
    else draw_text_outline(B_band, l1, x + (w - w1) / 2, y + 3, c1, P_INK, 1);
    if (c2 == P_INK || c2 == P_DGREY) draw_text(B_band, l2, x + (w - w2) / 2, y + 12, c2, 1);
    else draw_text_outline(B_band, l2, x + (w - w2) / 2, y + 12, c2, P_INK, 1);
}

static uint8_t hp_color(int hp, int max_hp)
{
    if (max_hp <= 0) return P_HP;
    float f = (float)hp / (float)max_hp;
    if (f > 0.50f) return P_HP;
    if (f > 0.24f) return P_HP_MID;
    return P_HP_LOW;
}

static void draw_sparkle(const band_t *B_band, int cx, int cy, int r, uint8_t c)
{
    if (cy + r < B_band->y0 || cy - r >= B_band->y1) return;
    for (int i = -r; i <= r; i++) {
        pset(B_band, cx + i, cy, c);
        pset(B_band, cx, cy + i, c);
    }
    pset(B_band, cx, cy, P_WHITE);
}

static uint8_t tile_map_color(uint8_t t)
{
    switch (t) {
    case WT_GRASS:      return P_GRASS;
    case WT_TALL:       return P_TALL;
    case WT_ROAD:       return P_ROAD;
    case WT_PLAZA:      return P_PLAZA;
    case WT_SAND:       return P_SAND;
    case WT_TIDEGRASS:  return P_AQUA;
    case WT_ASH:        return P_ASH;
    case WT_EMBERGRASS: return P_FIRE;
    case WT_STAR:       return P_STAR_G;
    case WT_STARGRASS:  return P_SHAD;
    case WT_WATER:      return P_WATER;
    case WT_LAVA:       return P_LAVA;
    case WT_TREE:       return P_TREE_DK;
    case WT_ROCK:       return P_ROCK_DK;
    case WT_SHRINE:     return P_SHRINE_HI;
    case WT_SIGN:       return P_GOLD;
    case WT_LANTERN:    return P_FIRE_HI;
    default:            return P_BG;
    }
}

/* Lively animated anime wilderness atmosphere: fluttering butterflies, petals, embers & starlight! */
static void draw_anime_particles(const band_t *B_band, int max_y, int zone)
{
    static const uint8_t BFLY_COLS[4] = { P_GOLD, P_CRYSTAL, P_AQUA_HI, P_WHITE };
    if (zone != Z_EMBER) {
        for (int i = 0; i < 4; i++) {
            float t = W.t * (1.1f + (float)i * 0.25f) + (float)i * 2.1f;
            int bx = 24 + (int)fmodf((float)(i * 33) + W.t * (9.0f + (float)i * 2.0f) + sinf(t) * 14.0f + 500.0f, 106.0f);
            int by = 18 + (int)fmodf((float)(i * 21) + cosf(t * 1.4f) * 12.0f + 300.0f, (float)gfx_maxi(22, max_y - 30));
            if (by + 2 < B_band->y0 || by - 2 >= B_band->y1) continue;
            uint8_t wc = BFLY_COLS[i];
            bool open = (((int)(W.t * 9.0f) + i) & 1) == 0;
            pset(B_band, bx, by, P_INK);
            if (open) {
                pset(B_band, bx - 1, by - 1, wc); pset(B_band, bx - 2, by, wc);
                pset(B_band, bx + 1, by - 1, wc); pset(B_band, bx + 2, by, wc);
            } else {
                pset(B_band, bx - 1, by - 1, wc);
                pset(B_band, bx + 1, by - 1, wc);
            }
        }
    }

    uint8_t col1 = P_GOLD, col2 = P_WHITE;
    if (zone == Z_EMBER)       { col1 = P_FIRE_HI; col2 = P_FIRE; }
    else if (zone == Z_LAGOON) { col1 = P_WATER_HI; col2 = P_WHITE; }
    else if (zone == Z_STAR)   { col1 = P_SHAD_HI; col2 = P_GOLD; }

    for (int i = 0; i < 9; i++) {
        uint32_t h = (uint32_t)(i * 2654435761u + 0x13579BDFu);
        int bx = (int)(h % LW);
        int by = (int)((h >> 8) % max_y);
        float ph = W.t * (1.0f + (float)(i & 3) * 0.35f) + (float)i * 1.3f;
        int px = (bx + (int)(sinf(ph) * 9.0f) + (int)(W.t * 4.0f)) % LW;
        int py = (by - (int)(W.t * (zone == Z_EMBER ? 12.0f : 4.5f)) + max_y * 4) % max_y;
        if (py < B_band->y0 || py >= B_band->y1) continue;
        pset(B_band, px, py, (i & 1) ? col1 : col2);
    }
}

/* --- Rich Organic 16-bit JRPG Anime Overworld Ground Tiles (Pass 1) --- */
static void draw_ground_tile(const band_t *B_band, uint8_t t, int sx, int sy, int tx, int ty)
{
    uint32_t h = (uint32_t)(tx * 374761393u + ty * 668265263u);
    h ^= h >> 13;

    switch (t) {
    case WT_GRASS:
    case WT_TREE:
    case WT_LANTERN: {
        fill_rect(B_band, sx, sy, TS, TS, P_GRASS);
        /* Organic dappled meadow grass clusters & swaying wildflowers */
        if ((h & 3) == 0) {
            fill_rect(B_band, sx + 2, sy + 3, 5, 2, P_GRASS_HI);
            pset(B_band, sx + 3, sy + 2, P_GRASS_HI);
            pset(B_band, sx + 11, sy + 11, P_GRASS_DK);
            pset(B_band, sx + 12, sy + 12, P_GRASS_DK);
        } else if ((h & 3) == 1) {
            fill_rect(B_band, sx + 9, sy + 5, 4, 2, P_GRASS_HI);
            pset(B_band, sx + 4, sy + 12, P_GRASS_DK);
            pset(B_band, sx + 5, sy + 11, P_GRASS_HI);
        } else {
            pset(B_band, sx + 6, sy + 7, P_GRASS_DK);
            pset(B_band, sx + 7, sy + 6, P_GRASS_HI);
        }
        if (t == WT_GRASS && ((h & 7) == 2 || (h & 7) == 5)) {
            int sway = (((int)(W.t * 2.5f) + tx + ty) & 1);
            static const uint8_t FCOL[4] = { P_WHITE, P_RED, P_GOLD, P_CRYSTAL };
            uint8_t fc = FCOL[(h >> 4) & 3];
            int fx = sx + 4 + (int)((h >> 6) & 3) * 2;
            int fy = sy + 4 + (int)((h >> 8) & 3) * 2;
            pset(B_band, fx, fy + 2, P_GRASS_DK);
            pset(B_band, fx - 1 + sway, fy, fc);
            pset(B_band, fx + 1 + sway, fy, fc);
            pset(B_band, fx + sway, fy - 1, fc);
            pset(B_band, fx + sway, fy + 1, fc);
            pset(B_band, fx + sway, fy, (fc == P_GOLD) ? P_WHITE : P_GOLD);
        }
        break;
    }

    case WT_TALL: {
        int sway = (int)roundf(sinf(W.t * 3.4f + (float)tx * 0.7f + (float)ty * 0.4f));
        fill_rect(B_band, sx, sy, TS, TS, P_GRASS);
        for (int row = 0; row < 2; row++) {
            int gy = sy + 2 + row * 7;
            for (int col = 0; col < 4; col++) {
                int gx = sx + 1 + col * 4 + (row & 1);
                fill_rect(B_band, gx, gy + 3, 2, 4, P_TREE_DK);
                fill_rect(B_band, gx, gy + 1, 2, 3, P_TALL);
                pset(B_band, gx + sway, gy, P_TALL_HI);
                if (((col + row + tx) & 3) == 0) pset(B_band, gx + 1 + sway, gy, P_LEAF_HI);
            }
        }
        break;
    }

    case WT_ROAD:
        /* Warm sunlit woodland sandy trail with organic pebble highlights & soft grass edge tufts */
        fill_rect(B_band, sx, sy, TS, TS, P_ROAD);
        if ((h & 1) == 0) {
            fill_rect(B_band, sx + 2, sy + 3, 5, 3, P_SAND);
            hspan(B_band, sy + 6, sx + 3, sx + 7, P_ROAD_DK);
            fill_rect(B_band, sx + 10, sy + 10, 4, 3, P_SAND);
            hspan(B_band, sy + 13, sx + 10, sx + 14, P_ROAD_DK);
        } else {
            fill_rect(B_band, sx + 8, sy + 2, 5, 3, P_SAND);
            fill_rect(B_band, sx + 3, sy + 9, 4, 3, P_SAND);
            pset(B_band, sx + 12, sy + 11, P_ROAD_DK);
        }
        pset(B_band, sx + 5 + (int)(h & 7), sy + 4 + (int)((h >> 3) & 7), P_CREAM);
        /* Soft grass fringes where footpath borders meadow */
        if (world_tile(tx - 1, ty) == WT_GRASS) { pset(B_band, sx, sy + 3, P_GRASS); pset(B_band, sx, sy + 11, P_GRASS_HI); }
        if (world_tile(tx + 1, ty) == WT_GRASS) { pset(B_band, sx + 15, sy + 5, P_GRASS); pset(B_band, sx + 15, sy + 13, P_GRASS_HI); }
        if (world_tile(tx, ty - 1) == WT_GRASS) { pset(B_band, sx + 4, sy, P_GRASS); pset(B_band, sx + 12, sy, P_GRASS_HI); }
        if (world_tile(tx, ty + 1) == WT_GRASS) { pset(B_band, sx + 6, sy + 15, P_GRASS); pset(B_band, sx + 13, sy + 15, P_GRASS_HI); }
        break;

    case WT_PLAZA:
    case WT_SHRINE:
    case WT_SIGN: {
        /* Seamless cozy sunlit anime sanctuary courtyard stone (smooth warm paving, zero checkerboard!) */
        fill_rect(B_band, sx, sy, TS, TS, P_PLAZA);
        /* Delicate staggered flagstone mortar lines & subtle sunlit highlights */
        hspan(B_band, sy + 8, sx, sx + TS, P_PLAZA_DK);
        for (int y = sy; y < sy + 8; y++) pset(B_band, sx + 8, y, P_PLAZA_DK);
        for (int y = sy + 9; y < sy + 16; y++) pset(B_band, sx + 2, y, P_PLAZA_DK);
        if ((h & 3) == 0) hspan(B_band, sy + 1, sx + 2, sx + 7, P_CREAM);
        else if ((h & 3) == 1) hspan(B_band, sy + 9, sx + 5, sx + 13, P_CREAM);
        /* Soft green meadow borders only along outer edges of the plaza! */
        bool n_g = world_tile(tx, ty - 1) == WT_GRASS || world_tile(tx, ty - 1) == WT_TREE;
        bool s_g = world_tile(tx, ty + 1) == WT_GRASS || world_tile(tx, ty + 1) == WT_TREE;
        bool w_g = world_tile(tx - 1, ty) == WT_GRASS || world_tile(tx - 1, ty) == WT_TREE;
        bool e_g = world_tile(tx + 1, ty) == WT_GRASS || world_tile(tx + 1, ty) == WT_TREE;
        if (n_g) { hspan(B_band, sy, sx, sx + TS, P_GRASS); hspan(B_band, sy + 1, sx + 1, sx + 15, P_PLAZA_DK); }
        if (s_g) { hspan(B_band, sy + 15, sx, sx + TS, P_GRASS); hspan(B_band, sy + 14, sx + 1, sx + 15, P_PLAZA_DK); }
        if (w_g) { fill_rect(B_band, sx, sy, 1, TS, P_GRASS); fill_rect(B_band, sx + 1, sy + 1, 1, 14, P_PLAZA_DK); }
        if (e_g) { fill_rect(B_band, sx + 15, sy, 1, TS, P_GRASS); fill_rect(B_band, sx + 14, sy + 1, 1, 14, P_PLAZA_DK); }
        break;
    }

    case WT_SAND:
        fill_rect(B_band, sx, sy, TS, TS, P_SAND);
        if ((h & 3) == 0) hspan(B_band, sy + 5, sx + 3, sx + 10, P_SAND_DK);
        if ((h & 7) == 2) pset(B_band, sx + 11, sy + 11, P_WHITE);
        if ((h & 15) == 7) { pset(B_band, sx + 5, sy + 10, P_CRYSTAL); pset(B_band, sx + 6, sy + 10, P_WHITE); }
        break;

    case WT_TIDEGRASS: {
        int sway = (int)roundf(sinf(W.t * 3.6f + (float)tx * 0.9f));
        fill_rect(B_band, sx, sy, TS, TS, P_SAND);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B_band, sx + i, sy + 5, 2, 8, P_TEAL);
            fill_rect(B_band, sx + i, sy + 3, 2, 4, P_AQUA);
            pset(B_band, sx + i + sway, sy + 2, P_AQUA_HI);
        }
        break;
    }

    case WT_ASH:
    case WT_ROCK:
        fill_rect(B_band, sx, sy, TS, TS, P_ASH);
        if ((h & 3) == 0) fill_rect(B_band, sx + 3, sy + 4, 5, 3, P_STONE_HI);
        if ((h & 7) == 3) fill_rect(B_band, sx + 9, sy + 10, 4, 2, P_ASH_DK);
        break;

    case WT_EMBERGRASS: {
        int sway = (int)roundf(sinf(W.t * 4.0f + (float)tx * 0.8f));
        fill_rect(B_band, sx, sy, TS, TS, P_ASH);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B_band, sx + i, sy + 5, 2, 8, P_FIRE_DK);
            fill_rect(B_band, sx + i, sy + 4, 2, 3, P_FIRE);
            pset(B_band, sx + i + sway, sy + 2, P_GOLD);
        }
        break;
    }

    case WT_STAR:
        fill_rect(B_band, sx, sy, TS, TS, P_STAR_G);
        if ((h & 3) == 0) fill_rect(B_band, sx + 4, sy + 5, 4, 2, P_STAR_HI);
        if ((h & 7) == 1) { pset(B_band, sx + 11, sy + 10, P_GOLD); pset(B_band, sx + 10, sy + 10, P_WHITE); }
        break;

    case WT_STARGRASS: {
        int twk = ((int)(W.t * 4.0f) + tx * 3 + ty) & 3;
        fill_rect(B_band, sx, sy, TS, TS, P_STAR_G);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B_band, sx + i, sy + 4, 2, 9, P_STAR_DK);
            fill_rect(B_band, sx + i, sy + 3, 2, 3, P_SHAD);
            pset(B_band, sx + i, sy + 2, (twk == 0) ? P_GOLD : P_SHAD_HI);
        }
        break;
    }

    case WT_WATER: {
        int wave = ((int)(W.t * 3.5f) + tx + ty) & 3;
        fill_rect(B_band, sx, sy, TS, TS, P_WATER);
        fill_rect(B_band, sx, sy + 10, TS, 3, P_WATER_DK);
        hspan(B_band, sy + 3 + wave, sx + 2, sx + 8, P_WATER_HI);
        pset(B_band, sx + 4 + wave, sy + 3 + wave, P_WHITE);
        hspan(B_band, sy + 11 - wave, sx + 8, sx + 14, P_WATER_HI);
        break;
    }

    case WT_LAVA: {
        int pulse = ((int)(W.t * 4.0f) + tx + ty) & 1;
        fill_rect(B_band, sx, sy, TS, TS, P_FIRE);
        fill_rect(B_band, sx + 1, sy + 2, 14, 12, P_LAVA);
        fill_rect(B_band, sx + 3, sy + 4 + pulse, 6, 3, P_LAVA_HI);
        fill_rect(B_band, sx + 9, sy + 9 - pulse, 4, 3, P_GOLD);
        pset(B_band, sx + 5, sy + 5 + pulse, P_WHITE);
        break;
    }

    default:
        fill_rect(B_band, sx, sy, TS, TS, P_GRASS);
        break;
    }
}

/* --- 2.5D Pixel-Art Anime Overworld Props (Pass 2, Y-Sorted!) --- */
static void draw_tile_prop(const band_t *B_band, uint8_t t, int sx, int sy, int tx, int ty)
{
    int cx = sx + 8, by = sy + 15;
    switch (t) {
    case WT_TREE:
        fill_oval(B_band, cx, by - 1, 7, 2, P_SHADOW);
        mv_draw_sprite(B_band, MV_SPR_TREE, cx, by + 1, ((tx + ty) & 1) != 0, NULL, 0);
        break;
    case WT_ROCK:
        fill_oval(B_band, cx, by - 1, 7, 2, P_ASH_DK);
        mv_draw_sprite(B_band, MV_SPR_ROCK, cx, by, ((tx * 3 + ty) & 1) != 0, NULL, 0);
        break;
    case WT_SHRINE: {
        int pulse = ((int)(W.t * 4.5f)) & 1;
        fill_oval(B_band, cx, by, 9, 3, P_SHADOW);
        mv_draw_sprite(B_band, MV_SPR_FOUNTAIN, cx, by + 1, false, NULL, 0);
        draw_sparkle(B_band, cx, by - 19 - pulse, 2, P_WATER_HI);
        break;
    }
    case WT_LANTERN: {
        int flk = ((int)(W.t * 6.0f) + tx * 3 + ty) & 1;
        fill_oval(B_band, cx, by - 1, 5, 2, P_SHADOW);
        mv_draw_sprite(B_band, MV_SPR_LANTERN, cx, by, false, NULL, 0);
        if (flk) draw_sparkle(B_band, cx + 2, by - 11, 2, P_GOLD);
        break;
    }
    case WT_SIGN:
        fill_oval(B_band, sx + 8, sy + 14, 5, 2, P_SHADOW);
        fill_rect(B_band, sx + 7, sy + 10, 2, 4, P_WOOD_DK);
        draw_pill(B_band, sx + 1, sy + 1, 14, 10, P_WOOD, P_WOOD_DK, P_GOLD);
        hspan(B_band, sy + 4, sx + 4, sx + 12, P_CREAM);
        hspan(B_band, sy + 7, sx + 4, sx + 10, P_CREAM);
        break;
    default:
        break;
    }
}

void draw_prepare(void)
{
    float wx = ((float)W.fx + (float)(W.px - W.fx) * W.mv) * (float)TS + 8.0f;
    float wy = ((float)W.fy + (float)(W.py - W.fy) * W.mv) * (float)TS + 8.0f;
    s_cam_x = (int)(wx + 0.5f) - LC;
    s_cam_y = (int)(wy + 0.5f) - LC;

    /* Decode active LZSS pixel-art anime background ONCE whenever scene/biome changes! */
    mv_bg_id_t want = bg_for_mode();
    if ((int)want != s_bg_loaded) {
        mv_decode_bg(want, s_bg_cache);
        s_bg_loaded = (int)want;
    }

    /* Update following partner monster buddy position behind the Hero */
    if (!s_bud_init || abs(W.px - s_bud_last_px) + abs(W.py - s_bud_last_py) > 2) {
        s_bud_init = true;
        s_bud_last_px = W.px;
        s_bud_last_py = W.py;
        static const int8_t OFF[4][2] = { {-1, 0}, {1, 0}, {0, 1}, {0, -1} };
        s_bud_tx = W.px; s_bud_ty = W.py;
        for (int i = 0; i < 4; i++) {
            int nx = W.px + OFF[i][0], ny = W.py + OFF[i][1];
            if (world_walkable(nx, ny) && world_npc_at(nx, ny) < 0) {
                s_bud_tx = nx; s_bud_ty = ny; break;
            }
        }
        s_bud_fx = s_bud_tx;
        s_bud_fy = s_bud_ty;
    } else if (W.px != s_bud_last_px || W.py != s_bud_last_py) {
        s_bud_fx = s_bud_tx;
        s_bud_fy = s_bud_ty;
        s_bud_tx = s_bud_last_px;
        s_bud_ty = s_bud_last_py;
        s_bud_last_px = W.px;
        s_bud_last_py = W.py;
    }

    memset(s_ring, 0, sizeof(s_ring));
    if (W.mode == MODE_FIELD) {
        int best_npc = -1, best_d = 999999;
        for (int i = 0; i < NPC_CNT; i++) {
            int dx = NPCS[i].x - W.px, dy = NPCS[i].y - W.py;
            int d = dx * dx + dy * dy;
            if (d > 9 && d < best_d) { best_d = d; best_npc = i; }
        }
        if (best_npc >= 0) {
            float ang = atan2f((float)(NPCS[best_npc].y - W.py), (float)(NPCS[best_npc].x - W.px));
            s_ring[ring_seg(ang)] = P_GOLD;
        }
        if (W.mp.linked && W.mp.peer_valid) {
            float dx = (float)(W.mp.px - W.px), dy = (float)(W.mp.py - W.py);
            if (dx * dx + dy * dy > 4.0f) {
                int seg = ring_seg(atan2f(dy, dx));
                s_ring[seg] = P_TEAL_HI;
                s_ring[(seg + 1) % NSEG] = P_TEAL;
            }
        }
    }
}

/* --- 1. Sunlit Anime Forest Sanctuary Starter Selection! --- */
static void draw_starter(const band_t *B_band)
{
    uint8_t sp = W.starter_idx % 3;
    uint8_t ec = EL_COLORS[mon_sp_elem(sp)];

    /* Full painted 16-bit pixel-art anime sunlit clearing with god-rays & stone pedestal! */
    blit_cached_bg(B_band, 85, false);
    hspan(B_band, 84, 0, LW, P_INK);
    hspan(B_band, 85, 0, LW, P_GOLD);
    fill_rect(B_band, 0, 86, LW, LH - 86, P_NIGHT);

    /* Soft contact shadow on the sunlit sanctuary stone pedestal + animated 40x40 anime starter! */
    fill_oval(B_band, LC, 72, 17, 4, P_SHADOW);
    int bob = (int)roundf(sinf(W.t * 5.0f) * 2.0f);
    mv_draw_mon(B_band, sp, LC, 73 + bob, false, 0);

    /* Elemental sparkles & fluttering butterflies over the clearing */
    draw_sparkle(B_band, LC - 22, 46 - bob, 3, ec);
    draw_sparkle(B_band, LC + 22, 42 + bob, 2, P_GOLD);
    draw_anime_particles(B_band, 84, Z_CAMP);

    /* Bold floating anime header + crisp arrow pills (exact hitboxes preserved!) */
    draw_label_outline(B_band, "PICK ONE!", 12, P_GOLD, P_INK, 1);
    draw_btn(B_band, 22, 43, 20, 18, P_CREAM, P_GOLD_DK, "<", P_INK);
    draw_btn(B_band, 113, 43, 20, 18, P_CREAM, P_GOLD_DK, ">", P_INK);

    for (int i = 0; i < 3; i++) {
        int dx = LC - 10 + i * 10;
        fill_circle(B_band, dx, 80, i == sp ? 4 : 3, P_INK);
        fill_circle(B_band, dx, 80, i == sp ? 3 : 2, i == sp ? ec : P_WHITE);
    }

    draw_label(B_band, mon_sp_name(sp), 89, ec, 1);
    draw_label(B_band, EL_NAMES[mon_sp_elem(sp)], 98, P_CREAM, 1);

    draw_btn(B_band, 38, 108, 79, 19, P_LEAF, P_GOLD, "GO!", P_INK);
}

/* --- 2. 16-Bit Pixel-Art Anime Wilderness Overworld (Y-Sorted Trees, Hero, Buddy & NPCs!) --- */
static void draw_field(const band_t *B_band)
{
    int zone = world_zone(W.px, W.py);
    int tx0 = (s_cam_x / TS) - 1;
    int ty0 = (s_cam_y / TS) - 1;
    int tx1 = ((s_cam_x + LW) / TS) + 1;
    int ty1 = ((s_cam_y + LH) / TS) + 2;

    /* Pass 1: Organic 16-bit ground tiles */
    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * TS - s_cam_y;
        if (sy + TS <= B_band->y0 || sy >= B_band->y1) continue;
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TS - s_cam_x;
            if (sx + TS <= 0 || sx >= LW) continue;
            draw_ground_tile(B_band, world_tile(tx, ty), sx, sy, tx, ty);
        }
    }

    /* Precompute hero, buddy & P2 screen positions for Y-sorted depth pass */
    int hero_by = LC + 7; /* feet strictly inside W.py tile row [69..85) so head is never clipped! */
    int bud_cx = -999, bud_by = -999;
    bool bud_draw = false, bud_flip = false;
    int bud_hop = 0;
    if (W.nmon > 0) {
        float bwx = ((float)s_bud_fx + (float)(s_bud_tx - s_bud_fx) * W.mv) * (float)TS;
        float bwy = ((float)s_bud_fy + (float)(s_bud_ty - s_bud_fy) * W.mv) * (float)TS;
        int bsx = (int)(bwx + 0.5f) - s_cam_x;
        int bsy = (int)(bwy + 0.5f) - s_cam_y;
        if (abs(bsx - (LC - 8)) > 3 || abs(bsy - (LC - 8)) > 3) {
            bud_draw = true;
            bud_cx = bsx + 8;
            bud_by = bsy + 15;
            bud_hop = (int)(fabsf(sinf(W.t * 6.5f)) * 2.5f);
            bud_flip = (bsx < LC - 8);
        }
    }

    int p2_cx = -999, p2_by = -999;
    bool p2_draw = false;
    if (W.mp.linked && W.mp.peer_valid) {
        int p2wx, p2wy;
        mp_peer_world_xy(&p2wx, &p2wy);
        p2_cx = p2wx - s_cam_x + 8;
        p2_by = p2wy - s_cam_y + 15;
        p2_draw = (p2_cx > -16 && p2_cx < LW + 16 && p2_by > -16 && p2_by < LH + 24);
    }

    static const uint8_t NPC_EL[NPC_CNT] = { EL_LEAF, EL_FIRE, EL_WATER, EL_SHADOW };

    /* Pass 2: Y-Sorted 2.5D Props, NPCs, Buddy Monster & Hero Adventurer! */
    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * TS - s_cam_y;
        int row_by = sy + 15;
        if (row_by < B_band->y0 - 4 || row_by - 38 >= B_band->y1) continue;

        /* 2a. Tile props on this row (trees, healing fountains, lanterns, rocks, signs) */
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TS - s_cam_x;
            if (sx + 24 <= 0 || sx - 8 >= LW) continue;
            uint8_t t = world_tile(tx, ty);
            if (t == WT_TREE || t == WT_ROCK || t == WT_SHRINE || t == WT_LANTERN || t == WT_SIGN) {
                draw_tile_prop(B_band, t, sx, sy, tx, ty);
            }
        }

        /* 2b. Named Anime NPC Tamers on this row */
        for (int i = 0; i < NPC_CNT; i++) {
            if (NPCS[i].y != ty) continue;
            int ncx = NPCS[i].x * TS - s_cam_x + 8;
            if (ncx > -16 && ncx < LW + 16) {
                int idle = (((int)(W.t * 2.5f) + i) & 1) ? -1 : 0;
                fill_oval(B_band, ncx, row_by - 1, 5, 2, P_SHADOW);
                mv_draw_sprite(B_band, MV_SPR_NPC, ncx, row_by + idle, false, mv_elem_remap[NPC_EL[i]], 0);
            }
        }

        /* 2c. P2 Explorer if its feet lie in this tile row */
        if (p2_draw && p2_by >= sy && p2_by < sy + TS) {
            bool flip = (W.mp.dir == DIR_LEFT);
            mv_spr_id_t ps = (W.mp.dir == DIR_LEFT || W.mp.dir == DIR_RIGHT) ? MV_SPR_HERO_SIDE : MV_SPR_HERO_FRONT;
            fill_oval(B_band, p2_cx, p2_by - 1, 5, 2, P_SHADOW);
            mv_draw_sprite(B_band, ps, p2_cx, p2_by, flip, mv_elem_remap[EL_WATER], 0);
        }

        /* 2d. Following Partner Anime Buddy Monster if its feet lie in this tile row */
        if (bud_draw && bud_by >= sy && bud_by < sy + TS) {
            fill_oval(B_band, bud_cx, bud_by - 1, 6, 2, P_SHADOW);
            mv_draw_mon_mini(B_band, W.box[0].sp, bud_cx, bud_by - bud_hop, bud_flip);
            if (((int)(W.t * 3.0f) & 7) == 0) pset(B_band, bud_cx, bud_by - 19 - bud_hop, P_GOLD);
        }

        /* 2e. Local Anime Hero Adventurer if his feet lie in this tile row */
        if (hero_by >= sy && hero_by < sy + TS) {
            bool pflip = (W.dir == DIR_LEFT);
            bool walking = (W.px != W.fx || W.py != W.fy);
            bool stride = walking && ((((int)(W.mv * 4.0f)) & 1) != 0);
            int bob = stride ? -2 : 0;
            mv_spr_id_t hs = (W.dir == DIR_LEFT || W.dir == DIR_RIGHT) ? MV_SPR_HERO_SIDE : MV_SPR_HERO_FRONT;
            fill_oval(B_band, LC, hero_by - 1, 6, 2, P_SHADOW);
            if (walking && (((int)(W.mv * 6.0f)) & 1)) {
                pset(B_band, LC + (pflip ? 6 : -6), hero_by - 1, P_CREAM);
            }
            mv_draw_sprite(B_band, hs, LC, hero_by + bob, pflip, NULL, 0);
        }
    }

    draw_anime_particles(B_band, LH, zone);

    /* Crisp NPC nameplates & P2 tag */
    for (int i = 0; i < NPC_CNT; i++) {
        int nx = NPCS[i].x * TS - s_cam_x;
        int ny = NPCS[i].y * TS - s_cam_y;
        if (nx > -16 && nx < LW && ny > -16 && ny < LH) {
            int tw = text_width(NPCS[i].name, 1);
            int bx = nx + 8 - (tw + 6) / 2;
            draw_pill(B_band, bx, ny - 14, tw + 6, 10, P_NIGHT, P_GOLD, P_PANEL);
            draw_text(B_band, NPCS[i].name, bx + 3, ny - 12, P_GOLD, 1);
        }
    }
    if (p2_draw) {
        draw_pill(B_band, p2_cx - 9, p2_by - 31, 18, 10, P_NIGHT, P_TEAL_HI, P_PANEL);
        draw_text(B_band, "P2", p2_cx - 6, p2_by - 29, P_TEAL_HI, 1);
    }

    ring_draw(B_band, s_ring);

    /* Top Anime Zone Pill + smooth HP bar */
    draw_pill(B_band, 44, 10, 67, 12, P_NIGHT, W.mp.linked ? P_TEAL_HI : P_GOLD, P_PANEL);
    char top[16];
    if (W.mp.linked) snprintf(top, sizeof(top), "%s 2P", ZONE_NAMES[zone]);
    else snprintf(top, sizeof(top), "%s", ZONE_NAMES[zone]);
    top[10] = '\0';
    draw_label(B_band, top, 13, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);
    if (W.nmon > 0) {
        const mon_t *lead = &W.box[0];
        int mhp = mon_max_hp(lead->sp, lead->lv);
        fill_rect(B_band, 47, 23, 61, 5, P_INK);
        draw_bar(B_band, 48, 24, 59, 3, (float)lead->hp / (float)(mhp > 0 ? mhp : 1),
                 hp_color(lead->hp, mhp), P_DGREY);
    }

    /* Sleek Lower Rim Anime Pills (exact hitboxes preserved!) */
    draw_btn(B_band, 38, 126, 37, 12, P_PANEL, P_AQUA_HI, "MAP", P_AQUA_HI);
    draw_btn(B_band, 80, 126, 37, 12, W.mp.linked ? P_TEAL : P_PANEL,
             P_GOLD, "MENU", W.mp.linked ? P_INK : P_CREAM);
}

/* --- 3. Live 48x48 World Map (MODE_MAP) --- */
static void draw_map(const band_t *B_band)
{
    fill_rect(B_band, 0, 0, LW, LH, P_NIGHT);
    draw_label(B_band, "WORLD MAP", 11, P_GOLD, 1);

    const int ox = 29, oy = 22;
    draw_box(B_band, ox - 2, oy - 2, 100, 100, P_INK, P_GOLD);
    draw_box(B_band, ox - 1, oy - 1, 98, 98, P_BG, P_GOLD_DK);
    for (int ty = 0; ty < MAP_H; ty++) {
        int sy = oy + ty * 2;
        if (sy + 2 <= B_band->y0 || sy >= B_band->y1) continue;
        for (int tx = 0; tx < MAP_W; tx++)
            fill_rect(B_band, ox + tx * 2, sy, 2, 2, tile_map_color(world_tiles[ty][tx]));
    }

    for (int i = 0; i < NPC_CNT; i++)
        fill_rect(B_band, ox + NPCS[i].x * 2 - 1, oy + NPCS[i].y * 2 - 1, 3, 3, P_GOLD);

    bool blink = (((int)(W.t * 5.0f)) & 1) != 0;
    if (W.mp.linked && W.mp.peer_valid) {
        int p2x = ox + clampi(W.mp.px, 0, MAP_W - 1) * 2;
        int p2y = oy + clampi(W.mp.py, 0, MAP_W - 1) * 2;
        fill_rect(B_band, p2x - 1, p2y - 1, 4, 4, blink ? P_TEAL_HI : P_WHITE);
    }

    int px = ox + clampi(W.px, 0, MAP_W - 1) * 2;
    int py = oy + clampi(W.py, 0, MAP_H - 1) * 2;
    fill_rect(B_band, px - 1, py - 1, 4, 4, blink ? P_WHITE : P_RED);

    draw_btn(B_band, 34, 122, 41, 14, P_SHAD_DK, P_GOLD, "DEX", P_GOLD);
    draw_btn(B_band, 80, 122, 41, 14, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

/* --- 4. 64-Creature Anime Encyclopedia (MODE_DEX — Biome Portrait Window + 40x40 Anime Art!) --- */
static void draw_dex(const band_t *B_band)
{
    uint8_t sp = W.dex_idx % MON_SPECIES;
    bool seen = dex_is_seen(sp);
    bool caught = dex_is_caught(sp);
    uint8_t el = mon_sp_elem(sp);
    uint8_t ec = EL_COLORS[el];

    fill_rect(B_band, 0, 0, LW, LH, P_NIGHT);

    char hdr[20];
    snprintf(hdr, sizeof(hdr), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    draw_label(B_band, hdr, 11, P_GOLD, 1);

    char nm[24];
    if (seen) snprintf(nm, sizeof(nm), "#%02u %s%s", (unsigned)(sp + 1), mon_sp_name(sp), caught ? "*" : "");
    else      snprintf(nm, sizeof(nm), "#%02u ???", (unsigned)(sp + 1));
    draw_label(B_band, nm, 21, seen ? (caught ? P_GOLD : P_WHITE) : P_GREY, 1);

    /* Circular Anime Biome Portrait Window (r=21 at (LC, 51)) showing actual biome BG! */
    const int pcx = LC, pcy = 51, pr = 21;
    for (int y = gfx_maxi(B_band->y0, pcy - pr); y < gfx_mini(B_band->y1, pcy + pr + 1); y++) {
        int dy = y - pcy;
        int hw = (int)sqrtf((float)gfx_maxi(0, pr * pr - dy * dy));
        uint8_t *dst = gfx_row(B_band, y);
        if (seen) {
            int src_y = gfx_clampf((float)(y + 6), 0.0f, (float)(LH - 1));
            for (int x = pcx - hw; x <= pcx + hw; x++) {
                if (x >= gfx_xa[y] && x < gfx_xb[y]) dst[x] = s_bg_cache[src_y][x];
            }
        } else {
            hspan(B_band, y, pcx - hw, pcx + hw + 1, P_PANEL);
        }
    }
    ring_circle(B_band, pcx, pcy, pr + 1, P_INK);
    ring_circle(B_band, pcx, pcy, pr,     seen ? ec : P_DGREY);
    if (seen && caught) ring_circle(B_band, pcx, pcy, pr + 2, P_GOLD);

    int bob = seen ? (int)roundf(sinf(W.t * 4.5f) * 1.5f) : 0;
    mv_draw_mon_center(B_band, sp, pcx, pcy + 1 + bob, false, seen ? 0 : P_DGREY);
    if (seen && mon_sp_rarity(sp) == RAR_MYTHIC) {
        draw_sparkle(B_band, pcx - 15, pcy - 12, 2, P_GOLD);
        draw_sparkle(B_band, pcx + 15, pcy - 10, 2, P_WHITE);
    }

    draw_btn(B_band, 22, 43, 18, 16, P_PANEL, P_GOLD_DK, "<", P_GOLD);
    draw_btn(B_band, 115, 43, 18, 16, P_PANEL, P_GOLD_DK, ">", P_GOLD);

    if (seen) {
        char info[28];
        snprintf(info, sizeof(info), "%s %s %s", EL_SHORT[el], RAR_NAMES[mon_sp_rarity(sp)],
                 ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B_band, info, 74, ec, 1);

        char st1[24], st2[24];
        snprintf(st1, sizeof(st1), "HP%d  ATK%d", mon_sp_base_hp(sp), mon_sp_base_atk(sp));
        snprintf(st2, sizeof(st2), "DEF%d SPD%d", mon_sp_base_def(sp), mon_sp_base_spd(sp));
        draw_label(B_band, st1, 83, P_WHITE, 1);
        draw_label(B_band, st2, 91, P_CREAM, 1);

        char sm[16], wm[16], l1[24], l2[24];
        elem_mask_str(ELEM_STRONG_MASK[el], sm, sizeof(sm));
        elem_mask_str(ELEM_WEAK_MASK[el], wm, sizeof(wm));
        snprintf(l1, sizeof(l1), "+%s", sm);
        snprintf(l2, sizeof(l2), "-%s", wm);
        draw_text_outline(B_band, l1, 26, 100, P_HP, P_INK, 1);
        draw_text_outline(B_band, l2, 82, 100, P_FIRE_HI, P_INK, 1);
    } else {
        draw_label(B_band, "NOT FOUND YET", 75, P_GREY, 1);
        char bio[24];
        snprintf(bio, sizeof(bio), "IN: %s", ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B_band, bio, 86, P_GOLD, 1);
        char rr[20];
        snprintf(rr, sizeof(rr), "TIER: %s", RAR_NAMES[mon_sp_rarity(sp)]);
        draw_label(B_band, rr, 97, P_AQUA_HI, 1);
    }

    draw_btn(B_band, 30, 114, 27, 15, P_PANEL, P_PANEL_EDGE, "<<", P_GOLD);
    draw_btn(B_band, 60, 114, 35, 15, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
    draw_btn(B_band, 98, 114, 27, 15, P_PANEL, P_PANEL_EDGE, ">>", P_GOLD);
}

/* --- 5. System Menu (MODE_MENU) --- */
static void draw_menu(const band_t *B_band)
{
    blit_cached_bg(B_band, LH, true);
    draw_label(B_band, "SYSTEM", 13, P_GOLD, 1);

    char dex_l[20], bt_l[20];
    snprintf(dex_l, sizeof(dex_l), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    snprintf(bt_l, sizeof(bt_l), "2P: %s", mp_state_name());
    const char *snd = (W.sound == 0) ? "SND: OFF" : (W.sound == 1 ? "SND: LOW" : "SND: ON");

    draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + 0 * BIG_DY, BIG_BW, BIG_BH, P_SHAD_DK, P_GOLD, dex_l, P_GOLD);
    draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + 1 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, "MY TEAM", P_WHITE);
    draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + 2 * BIG_DY, BIG_BW, BIG_BH, W.mp.linked ? P_TEAL : P_PANEL,
             W.mp.linked ? P_GOLD : P_PANEL_EDGE, bt_l, W.mp.linked ? P_INK : P_AQUA_HI);
    draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + 3 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_FIRE_DK, P_GOLD, "LIBRARY", P_GOLD);
    draw_btn(B_band, LC + 2,          BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_LEAF_DK, P_GOLD, "BACK",    P_WHITE);
}

/* --- 6. 16-Bit Pixel-Art Anime Biome Battle Arena! --- */
static void draw_battle(const band_t *B_band)
{
    /* Painted 16-bit Japanese pixel-art anime biome arena (y=0..84) + sleek command deck (y=86..155) */
    blit_cached_bg(B_band, 85, false);
    hspan(B_band, 84, 0, LW, P_INK);
    hspan(B_band, 85, 0, LW, P_GOLD);
    fill_rect(B_band, 0, 86, LW, LH - 86, P_NIGHT);

    const mon_t *fm = &B.foe[B.foe_cur];
    const mon_t *pm = &B.my[B.my_cur];
    int fmax = mon_max_hp(fm->sp, fm->lv);
    int pmax = mon_max_hp(pm->sp, pm->lv);

    /* Subtle ground contact shadows only beneath active fighters */
    if (fm->hp > 0 || B.stage == BST_TAME) fill_oval(B_band, 114, 54, 17, 4, P_INK);
    if (pm->hp > 0) fill_oval(B_band, 48, 82, 18, 4, P_INK);

    /* Anime Hero Tamer cheering enthusiastically from left edge beside your monster! */
    mv_draw_sprite(B_band, MV_SPR_HERO_BATTLE, 22, 85, false, NULL, 0);

    /* Enemy 40x40 Pixel-Art Anime Monster (upper-right clearing) */
    int fbob = (int)roundf(sinf(W.t * 4.2f) * 1.5f);
    int fcx = 114, fby = 55 + fbob;
    if (B.foe_hit_t > 0) fcx += (((int)(B.foe_hit_t * 30.0f)) & 1) ? 3 : -3;
    if (B.foe_act_t > 0) { fcx -= 7; fby += 4; }
    uint8_t ftint = (B.foe_hit_t > 0 && (((int)(B.foe_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;

    if (B.stage == BST_TAME && B.tame_t > 0.28f) {
        int shk = (int)roundf(sinf(B.tame_t * 26.0f) * 3.0f);
        /* Cel-shaded glowing crimson-and-white capture orb wiggling with sparkles! */
        fill_circle(B_band, 114 + shk, 42, 8, P_INK);
        fill_circle(B_band, 114 + shk, 42, 7, P_WHITE);
        fill_rect(B_band,   107 + shk, 35, 15, 7, P_RED);
        fill_circle(B_band, 112 + shk, 38, 2, P_FIRE_HI);
        hspan(B_band, 42, 107 + shk, 122 + shk, P_INK);
        fill_circle(B_band, 114 + shk, 42, 3, P_INK);
        fill_circle(B_band, 114 + shk, 42, 2, P_WHITE);
        pset(B_band, 114 + shk, 42, P_GOLD);
        draw_sparkle(B_band, 102 + shk, 32, 3, P_GOLD);
        draw_sparkle(B_band, 125 + shk, 34, 2, P_WHITE);
    } else if (fm->hp > 0) {
        mv_draw_mon(B_band, fm->sp, fcx, fby, false, ftint);
        if (mon_sp_rarity(fm->sp) == RAR_MYTHIC && !ftint) {
            draw_sparkle(B_band, fcx - 17, fby - 32, 2, P_GOLD);
            draw_sparkle(B_band, fcx + 17, fby - 26, 2, P_WHITE);
        }
    }

    if (B.stage == BST_TAME && B.tame_t <= 0.28f) {
        float u = B.tame_t / 0.28f;
        int cx = (int)(36.0f + (114.0f - 36.0f) * u);
        int cy = (int)(66.0f + (42.0f - 66.0f) * u - sinf(u * PI_F) * 24.0f);
        fill_circle(B_band, cx, cy, 5, P_INK);
        fill_circle(B_band, cx, cy, 4, P_RED);
        fill_rect(B_band, cx - 3, cy + 1, 7, 3, P_WHITE);
        pset(B_band, cx, cy, P_WHITE);
    }

    /* Player 40x40 Pixel-Art Anime Monster (lower-left clearing, flipped facing right!) */
    int pbob = (int)roundf(sinf(W.t * 4.2f + 1.6f) * 1.5f);
    int pcx = 48, pby = 83 + pbob;
    if (B.my_hit_t > 0) pcx += (((int)(B.my_hit_t * 30.0f)) & 1) ? -3 : 3;
    if (B.my_act_t > 0) { pcx += 7; pby -= 4; }
    uint8_t ptint = (B.my_hit_t > 0 && (((int)(B.my_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;
    if (pm->hp > 0) {
        mv_draw_mon(B_band, pm->sp, pcx, pby, true, ptint);
        if (mon_sp_rarity(pm->sp) == RAR_MYTHIC && !ptint) {
            draw_sparkle(B_band, pcx - 16, pby - 32, 2, P_GOLD);
        }
    }

    draw_anime_particles(B_band, 84, B.biome);

    /* Elemental anime impact burst rings */
    if (B.fx_t > 0) {
        int ecx = B.fx_on_foe ? 114 : 48;
        int ecy = B.fx_on_foe ? 38  : 64;
        int r = (int)((1.0f - B.fx_t / 0.42f) * 20.0f) + 3;
        ring_circle(B_band, ecx, ecy, r + 1, P_INK);
        ring_circle(B_band, ecx, ecy, r,     EL_COLORS[B.fx_el]);
        ring_circle(B_band, ecx, ecy, r > 3 ? r - 3 : 1, P_WHITE);
        draw_sparkle(B_band, ecx - r / 2, ecy - r / 2, 3, P_WHITE);
    }

    /* Bold floating anime header in upper sky */
    if (B.type == BTYPE_PVP)
        draw_label_outline(B_band, B.pvp_has_bet ? "PVP BET!" : "VS P2", 10, B.pvp_has_bet ? P_GOLD : P_TEAL_HI, P_INK, 1);
    else if (B.type == BTYPE_NPC)
        draw_label_outline(B_band, "TRAINER", 10, P_GOLD, P_INK, 1);
    else
        draw_label_outline(B_band, "WILD!", 10, P_GOLD, P_INK, 1);

    /* Cream-Paper Anime Enemy HP Card (left of Enemy Monster, zero overlap!) */
    draw_manga_card(B_band, 28, 20, 62, 22, EL_COLORS[mon_sp_elem(fm->sp)]);
    char fn[16];
    snprintf(fn, sizeof(fn), fm->lv >= 10 ? "%.5s L%d" : "%.6s L%d", mon_sp_name(fm->sp), fm->lv);
    draw_text(B_band, fn, 32, 23, P_INK, 1);
    for (int i = 0; i < B.foe_n; i++) {
        uint8_t dc = (B.foe[i].hp > 0) ? (i == B.foe_cur ? P_RED : P_LEAF) : P_GREY;
        fill_circle(B_band, 35 + i * 7, 32, 2, dc);
    }
    draw_bar(B_band, 32, 36, 54, 4, (float)fm->hp / (float)(fmax > 0 ? fmax : 1),
             hp_color(fm->hp, fmax), P_DGREY);

    /* Cream-Paper Anime Player HP + XP Card (right of Player Monster, zero overlap!) */
    draw_manga_card(B_band, 69, 55, 68, 24, EL_COLORS[mon_sp_elem(pm->sp)]);
    char pn[16];
    snprintf(pn, sizeof(pn), pm->lv >= 10 ? "%.6s L%d" : "%.7s L%d", mon_sp_name(pm->sp), pm->lv);
    draw_text(B_band, pn, 73, 58, P_INK, 1);
    for (int i = 0; i < B.my_n; i++) {
        uint8_t dc = (B.my[i].hp > 0) ? (i == B.my_cur ? P_RED : P_LEAF) : P_GREY;
        fill_circle(B_band, 76 + i * 7, 67, 2, dc);
    }
    draw_bar(B_band, 73, 71, 60, 4, (float)pm->hp / (float)(pmax > 0 ? pmax : 1),
             hp_color(pm->hp, pmax), P_DGREY);
    uint16_t xpn = mon_xp_next(pm->lv);
    draw_bar(B_band, 73, 76, 60, 2, (float)pm->xp / (float)(xpn > 0 ? xpn : 1), P_XP, P_DGREY);

    if (B.pop_t > 0 && B.pop[0])
        draw_label(B_band, B.pop, 88, B.pop_col, 1);

    /* 3 Sleek Cel-Shaded Anime Command Buttons (exact hitboxes preserved!) */
    if (B.stage == BST_DONE) {
        draw_btn(B_band, 42, 102, 71, 20, P_LEAF, P_GOLD, "OK!", P_INK);
    } else if (B.stage == BST_WAIT_P2) {
        draw_btn(B_band, 34, 102, 87, 20, P_PANEL, P_TEAL_HI, "WAIT P2...", P_TEAL_HI);
    } else if (B.stage == BST_CMD) {
        float eff = elem_eff(mon_sp_elem(pm->sp), mon_sp_elem(fm->sp));
        draw_btn(B_band, 22, 100, 34, 23, P_RED, eff > 1.2f ? P_GOLD : P_FIRE_HI,
                 eff > 1.2f ? "HIT!" : "HIT", eff > 1.2f ? P_GOLD : P_WHITE);

        if (B.type == BTYPE_WILD) {
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", battle_catch_pct());
            draw_btn2(B_band, 59, 100, 37, 23, P_AQUA_DK, P_GOLD, "CATCH", P_WHITE, pct, P_GOLD);
        } else {
            bool healer = battle_is_healer(pm->sp);
            if (healer) draw_btn(B_band, 59, 100, 37, 23, P_LEAF, P_GOLD, "HEAL", P_INK);
            else if (B.my_cd > 0) draw_btn(B_band, 59, 100, 37, 23, P_DGREY, P_GREY, "WAIT", P_GREY);
            else draw_btn(B_band, 59, 100, 37, 23, P_SHAD, P_GOLD, "POWER", P_WHITE);
        }

        if (B.type == BTYPE_WILD || B.type == BTYPE_NPC)
            draw_btn(B_band, 99, 100, 34, 23, P_ROAD_DK, P_CREAM, "RUN", P_WHITE);
        else
            draw_btn(B_band, 99, 100, 34, 23, P_TEAL, P_GOLD, "SWAP", P_INK);
    } else if (B.stage == BST_SWITCH) {
        const int bx[3] = { 22, 59, 99 };
        const int bw[3] = { 34, 37, 34 };
        for (int i = 0; i < 3; i++) {
            if (i < B.my_n) {
                char n1[12], n2[12];
                snprintf(n1, sizeof(n1), "%.5s", mon_sp_name(B.my[i].sp));
                snprintf(n2, sizeof(n2), "HP%d", B.my[i].hp);
                uint8_t ec = (B.my[i].hp <= 0) ? P_DGREY : (i == B.my_cur ? P_GOLD : EL_COLORS[mon_sp_elem(B.my[i].sp)]);
                draw_btn2(B_band, bx[i], 101, bw[i], 22, P_NIGHT, ec, n1,
                          B.my[i].hp <= 0 ? P_DGREY : P_WHITE, n2, B.my[i].hp <= 0 ? P_DGREY : P_CREAM);
            } else {
                draw_btn(B_band, bx[i], 101, bw[i], 22, P_NIGHT, P_DGREY, "---", P_DGREY);
            }
        }
    }
}

/* --- 7. 1-Tap Team Picker with Live Mini Anime Creature Portraits! --- */
static void draw_team(const band_t *B_band)
{
    fill_rect(B_band, 0, 0, LW, LH, P_NIGHT);
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "TEAM %u/%d", (unsigned)W.nmon, MAX_OWNED);
    draw_label(B_band, hdr, 12, P_GOLD, 1);
    draw_label(B_band, "TAP TO USE #1", 22, P_CREAM, 1);

    int base = W.team_scroll * 4;
    for (int r = 0; r < 4; r++) {
        int idx = base + r;
        int y = 33 + r * 19;
        if (idx >= W.nmon) {
            draw_pill(B_band, 20, y, 115, 16, P_PANEL, P_DGREY, P_PANEL);
            draw_text(B_band, "--- EMPTY ---", 38, y + 4, P_DGREY, 1);
            continue;
        }
        const mon_t *m = &W.box[idx];
        uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
        draw_pill(B_band, 20, y, 115, 16, idx == 0 ? P_PANEL_HI : P_PANEL,
                  idx == 0 ? P_GOLD : (idx < 3 ? ec : P_DGREY), P_PANEL_HI);
        mv_draw_mon_mini(B_band, m->sp, 30, y + 15, false);
        char line[24];
        snprintf(line, sizeof(line), "%s%-7.7s L%d%s",
                 idx == 0 ? "#1 " : "   ", mon_sp_name(m->sp), m->lv, m->won_pvp ? "+" : "");
        draw_text_outline(B_band, line, 40, y + 4, m->won_pvp ? P_GOLD : P_WHITE, P_INK, 1);
    }

    draw_btn(B_band, 28, 113, 28, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B_band, 59, 113, 37, 15, P_LEAF_DK, P_GOLD, "DONE", P_WHITE);
    draw_btn(B_band, 99, 113, 28, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
}

/* --- 8. Streamlined 1-Tap P2 / 2-Tap P1 Monster-Betting Flow --- */
static void draw_wager(const band_t *B_band)
{
    fill_rect(B_band, 0, 0, LW, LH, P_NIGHT);

    if (W.mp.wager_stage == WAGER_PICK) {
        if (W.mp.peer_in_lobby && W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            char hdr[20];
            snprintf(hdr, sizeof(hdr), "WIN %.7s", mon_sp_name(W.mp.peer_bet_mon.sp));
            draw_label(B_band, hdr, 14, P_GOLD, 1);
            draw_label(B_band, "TAP 1 TO BET:", 23, P_FIRE_HI, 1);
        } else if (W.mp.peer_in_lobby) {
            draw_label(B_band, "FUN FIGHT!", 14, P_AQUA_HI, 1);
            draw_label(B_band, "TAP 1 OR FUN:", 23, P_CREAM, 1);
        } else {
            draw_label(B_band, "BET WHICH?", 14, P_GOLD, 1);
            draw_label(B_band, "LOSER GIVES IT", 23, P_FIRE_HI, 1);
        }

        int base = W.wager_scroll * 3;
        for (int r = 0; r < 3; r++) {
            int idx = base + r;
            int y = 33 + r * 19;
            if (idx >= W.nmon) {
                draw_pill(B_band, 22, y, 111, 16, P_PANEL, P_DGREY, P_PANEL);
                continue;
            }
            const mon_t *m = &W.box[idx];
            uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
            draw_pill(B_band, 22, y, 111, 16, P_PANEL, ec, P_PANEL_HI);
            mv_draw_mon_mini(B_band, m->sp, 32, y + 15, false);
            char lbl[24];
            snprintf(lbl, sizeof(lbl), "%-7.7s L%d", mon_sp_name(m->sp), m->lv);
            draw_text_outline(B_band, lbl, 42, y + 4, P_WHITE, P_INK, 1);
        }
        draw_btn(B_band, 28, 92, 99, 15, P_TEAL, P_AQUA_HI, "FOR FUN", P_INK);
        draw_btn(B_band, 30, 111, 26, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
        draw_btn(B_band, 59, 111, 37, 15, P_FIRE_DK, P_RED, "NO", P_WHITE);
        draw_btn(B_band, 99, 111, 26, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
    } else {
        draw_label(B_band, "THE DEAL", 13, P_GOLD, 1);

        bool my_has = (W.mp.my_bet_slot >= 0 && W.mp.my_bet_slot < W.nmon);
        draw_pill(B_band, 17, 28, 58, 57, P_PANEL, W.mp.my_accepted ? P_HP : P_FIRE_HI, P_PANEL_HI);
        draw_text_outline(B_band, "U LOSE", 28, 30, P_FIRE_HI, P_INK, 1);
        if (my_has) {
            const mon_t *mb = &W.box[W.mp.my_bet_slot];
            mv_draw_mon_mini(B_band, mb->sp, 46, 56, false);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(mb->sp));
            snprintf(lv, sizeof(lv), "LV %d", mb->lv);
            draw_text_outline(B_band, mn, 24, 58, EL_COLORS[mon_sp_elem(mb->sp)], P_INK, 1);
            draw_text(B_band, lv, 32, 67, P_WHITE, 1);
        } else {
            draw_text_outline(B_band, "SAFE!", 30, 50, P_AQUA_HI, P_INK, 1);
        }
        if (W.mp.my_accepted) draw_text_outline(B_band, "READY!", 28, 75, P_HP, P_INK, 1);

        draw_pill(B_band, 79, 28, 58, 57, P_PANEL, W.mp.peer_accepted ? P_HP : P_GOLD, P_PANEL_HI);
        draw_text_outline(B_band, "U WIN!", 90, 30, P_GOLD, P_INK, 1);
        if (!W.mp.peer_in_lobby) {
            draw_text(B_band, "WAIT", 96, 48, P_GREY, 1);
            draw_text(B_band, "P2...", 93, 59, P_GREY, 1);
        } else if (W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            const mon_t *pb = &W.mp.peer_bet_mon;
            mv_draw_mon_mini(B_band, pb->sp, 108, 56, false);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(pb->sp));
            snprintf(lv, sizeof(lv), "LV %d", pb->lv);
            draw_text_outline(B_band, mn, 86, 58, EL_COLORS[mon_sp_elem(pb->sp)], P_INK, 1);
            draw_text(B_band, lv, 94, 67, P_WHITE, 1);
        } else {
            draw_text_outline(B_band, "FUN!", 96, 50, P_AQUA_HI, P_INK, 1);
        }
        if (W.mp.peer_accepted) draw_text_outline(B_band, "READY!", 90, 75, P_HP, P_INK, 1);

        const char *acc_lbl = W.mp.my_accepted ? "WAIT P2..." :
                              (W.mp.peer_in_lobby ? "GO!" : "WAIT P2...");
        uint8_t acc_bg = W.mp.my_accepted ? P_TEAL : (W.mp.peer_in_lobby ? P_LEAF_DK : P_DGREY);
        draw_btn(B_band, 28, 90, 99, 17, acc_bg, P_GOLD, acc_lbl, P_WHITE);
        draw_btn(B_band, 30, 111, 45, 16, P_PANEL, P_PANEL_EDGE, "CHANGE", P_CREAM);
        draw_btn(B_band, 79, 111, 45, 16, P_FIRE_DK, P_RED, "NO", P_WHITE);
    }
}

/* --- 9. Simple Bluetooth Screen --- */
static void draw_bt(const band_t *B_band)
{
    fill_rect(B_band, 0, 0, LW, LH, P_NIGHT);
    draw_label(B_band, "2P LINK", 12, P_GOLD, 1);
    draw_label(B_band, mp_state_name(), 22, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);

    const char *rows[4] = { "AUTO", "HOST", "JOIN", "OFF" };
    for (int i = 0; i < 4; i++) {
        bool active = (i == 0 && W.mp.state == PLAT_MP_AUTO) ||
                      (i == 1 && (W.mp.state == PLAT_MP_HOSTING || (W.mp.linked && W.mp.is_host))) ||
                      (i == 2 && (W.mp.state == PLAT_MP_SCANNING || (W.mp.linked && !W.mp.is_host))) ||
                      (i == 3 && W.mp.state == PLAT_MP_OFF);
        draw_btn(B_band, LC - BIG_BW / 2, BIG_Y0 + i * BIG_DY, BIG_BW, BIG_BH,
                 active ? P_TEAL : P_PANEL, active ? P_GOLD : P_PANEL_EDGE,
                 rows[i], active ? P_INK : P_WHITE);
    }
    const char *snd = (W.sound == 0) ? "SND:OFF" : (W.sound == 1 ? "SND:LOW" : "SND:ON");
    draw_btn(B_band, 28, 108, 47, 16, P_PANEL, P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B_band, 79, 108, 47, 16, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

void draw_band(const band_t *B_band)
{
    if (W.mode == MODE_DARK) { fill_rect(B_band, 0, 0, LW, LH, P_BG); return; }

    switch (W.mode) {
    case MODE_STARTER: draw_starter(B_band); break;
    case MODE_FIELD:   draw_field(B_band); break;
    case MODE_BATTLE:  draw_battle(B_band); break;
    case MODE_MAP:     draw_map(B_band); break;
    case MODE_DEX:     draw_dex(B_band); break;
    case MODE_MENU:    draw_menu(B_band); break;
    case MODE_TEAM:    draw_team(B_band); break;
    case MODE_WAGER:   draw_wager(B_band); break;
    case MODE_BT:      draw_bt(B_band); break;
    default:           fill_rect(B_band, 0, 0, LW, LH, P_BG); break;
    }

    if (W.banner_t > 0 && W.mode == MODE_FIELD) {
        if (W.banner_b[0]) {
            draw_manga_card(B_band, 22, 56, 111, 27, P_GOLD);
            draw_text(B_band, W.banner_a, LC - text_width(W.banner_a, 1) / 2, 60, P_RED_DK, 1);
            draw_text(B_band, W.banner_b, LC - text_width(W.banner_b, 1) / 2, 71, P_INK, 1);
        } else {
            draw_manga_card(B_band, 34, 61, 87, 18, P_GOLD);
            draw_text(B_band, W.banner_a, LC - text_width(W.banner_a, 1) / 2, 67, P_INK, 1);
        }
    }
}
