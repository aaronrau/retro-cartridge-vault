// Monster Vale Sunny Forest Wilderness Adventure Renderer:
// Bright sunlit Pokemon-inspired meadows, swaying wild grass, fluttering butterflies,
// bouncing following partner monster buddy, lush woodland trees, cheerful daytime skies,
// grassy battle pads, warm cream HP cards, and 32x32 native pixel-art creatures!
#include "game_int.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t s_ring[NSEG];
static int s_cam_x, s_cam_y;

/* Following partner monster buddy trail (bounces behind the hero on the forest trail!) */
static bool s_bud_init;
static int s_bud_last_px, s_bud_last_py;
static int s_bud_fx, s_bud_fy, s_bud_tx, s_bud_ty;

#define MAX_LIGHTS 12
typedef struct {
    int16_t x, y;
    int16_t r_in, r_out;
} hd_light_t;

static hd_light_t s_lights[MAX_LIGHTS];
static int s_nlights;

/* 2x2 Bayer ordered dither thresholds (0..3) for soft sunlight transitions */
static const uint8_t BAYER2[2][2] = { {0, 2}, {3, 1} };

static void draw_rpg_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    draw_box(B, x, y, w, h, fill, edge);
    /* Crisp JRPG brass/gold corner rivets on larger frames */
    if (w >= 26 && h >= 12) {
        uint8_t pin = (edge == P_GOLD) ? P_WHITE : P_GOLD;
        pset(B, x + 1, y + 1, pin);
        pset(B, x + w - 2, y + 1, pin);
        pset(B, x + 1, y + h - 2, pin);
        pset(B, x + w - 2, y + h - 2, pin);
    }
}

static void draw_btn(const band_t *B, int x, int y, int w, int h,
                     uint8_t fill, uint8_t edge, const char *txt, uint8_t tc)
{
    draw_rpg_box(B, x, y, w, h, fill, edge);
    int tw = text_width(txt, 1);
    draw_text(B, txt, x + (w - tw) / 2, y + (h - 7) / 2, tc, 1);
}

static void draw_btn2(const band_t *B, int x, int y, int w, int h,
                      uint8_t fill, uint8_t edge, const char *l1, uint8_t c1,
                      const char *l2, uint8_t c2)
{
    draw_rpg_box(B, x, y, w, h, fill, edge);
    int w1 = text_width(l1, 1), w2 = text_width(l2, 1);
    draw_text(B, l1, x + (w - w1) / 2, y + 3,  c1, 1);
    draw_text(B, l2, x + (w - w2) / 2, y + 12, c2, 1);
}

static uint8_t hp_color(int hp, int max_hp)
{
    if (max_hp <= 0) return P_HP;
    float f = (float)hp / (float)max_hp;
    if (f > 0.50f) return P_HP;
    if (f > 0.24f) return P_HP_MID;
    return P_HP_LOW;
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

/* --- Sunny Wilderness Daylight Post-Process (Warm Sunbeams & Soft Sparkle, ZERO Dark Vignette!) --- */
static void hd2d_post_band(const band_t *B, int max_y, bool sunbeams, bool vignette, int zone)
{
    (void)vignette;
    (void)zone;
    int ya = B->y0;
    int yb = gfx_mini(B->y1, max_y);
    if (ya >= yb) return;

    int ray_shift = (int)(W.t * 6.0f) % 92;
    for (int y = ya; y < yb; y++) {
        uint8_t *row = gfx_row(B, y);
        int xa = gfx_xa[y], xb = gfx_xb[y];

        for (int x = xa; x < xb; x++) {
            uint8_t c = row[x];
            if (c == 0 || c >= P_COUNT) continue;
            if (c == P_INK || c == P_WHITE || c == P_SHRINE_HI) continue;

            uint8_t bayer = BAYER2[y & 1][x & 1];

            /* 1. Warm sunny point highlights (Healing Fountain, Flower Lamps, Sunlit Pedestals) */
            int warm_lv = 0;
            for (int i = 0; i < s_nlights; i++) {
                int lx = x - s_lights[i].x;
                int ly = y - s_lights[i].y;
                int d2 = lx * lx + ly * ly;
                int ro = s_lights[i].r_out;
                if (d2 < ro * ro) {
                    int ri = s_lights[i].r_in;
                    if (d2 < ri * ri) { warm_lv = 3; break; }
                    int span = ro * ro - ri * ri;
                    int lv = 2 - ((d2 - ri * ri) * 2) / (span > 0 ? span : 1);
                    if (lv > warm_lv) warm_lv = lv;
                }
            }

            /* 2. Gentle cheerful diagonal sunshine ribbons across the meadow */
            if (sunbeams && warm_lv < 2) {
                int diag = (x + y - ray_shift + 256) % 92;
                if (diag >= 10 && diag < 18) {
                    if (warm_lv < 2 && diag >= 12 && diag < 16) warm_lv = 2;
                    else if (warm_lv < 1) warm_lv = 1;
                }
            }

            if (warm_lv > (int)bayer) {
                row[x] = hd2d_warm(c);
            }
        }
    }
}

/* Lively animated wilderness creatures: fluttering colorful butterflies, blossoms & sunlit sparkles! */
static void draw_hd2d_particles(const band_t *B, int max_y, int zone)
{
    static const uint8_t BFLY_COLS[4] = { P_GOLD, P_CRYSTAL, P_AQUA_HI, P_WHITE };
    /* 1. 4 animated flapping butterflies weaving cheerfully across the sunlit forest */
    if (zone != Z_EMBER) {
        for (int i = 0; i < 4; i++) {
            float t = W.t * (1.1f + i * 0.25f) + i * 2.1f;
            int bx = 26 + (int)fmodf((float)(i * 33) + W.t * (9.0f + i * 2.0f) + sinf(t) * 14.0f + 500.0f, 102.0f);
            int by = 22 + (int)fmodf((float)(i * 21) + cosf(t * 1.4f) * 12.0f + 300.0f, (float)gfx_maxi(24, max_y - 36));
            if (by + 2 < B->y0 || by - 2 >= B->y1) continue;
            uint8_t wc = BFLY_COLS[i];
            bool open = (((int)(W.t * 9.0f) + i) & 1) == 0;
            pset(B, bx, by, P_INK);
            if (open) {
                pset(B, bx - 1, by - 1, wc); pset(B, bx - 2, by, wc);
                pset(B, bx + 1, by - 1, wc); pset(B, bx + 2, by, wc);
            } else {
                pset(B, bx - 1, by - 1, wc);
                pset(B, bx + 1, by - 1, wc);
            }
        }
    }

    /* 2. Floating sunny pollen motes / blossom petals / ocean spray / volcano sparks */
    uint8_t col1 = P_GOLD, col2 = P_WHITE;
    if (zone == Z_EMBER)       { col1 = P_FIRE_HI; col2 = P_GOLD; }
    else if (zone == Z_LAGOON) { col1 = P_WATER_HI; col2 = P_WHITE; }
    else if (zone == Z_STAR)   { col1 = P_SHAD_HI; col2 = P_GOLD; }

    for (int i = 0; i < 10; i++) {
        uint32_t h = (uint32_t)(i * 2654435761u + 0x13579BDFu);
        int bx = (int)(h % LW);
        int by = (int)((h >> 8) % max_y);
        float ph = W.t * (1.0f + (float)(i & 3) * 0.35f) + (float)i * 1.3f;
        int px = (bx + (int)(sinf(ph) * 9.0f) + (int)(W.t * 4.0f)) % LW;
        int py = (by - (int)(W.t * (zone == Z_EMBER ? 10.0f : 4.0f)) + max_y * 4) % max_y;
        if (py < B->y0 || py >= B->y1) continue;
        pset(B, px, py, (i & 1) ? col1 : col2);
    }
}

/* --- Bright, Lively Pokemon-Style Forest Wilderness Overworld Tiles --- */
static void draw_tile(const band_t *B, uint8_t t, int sx, int sy, int tx, int ty)
{
    uint32_t h = (uint32_t)(tx * 374761393u + ty * 668265263u);
    h ^= h >> 13;

    switch (t) {
    case WT_GRASS: {
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        /* Sunny spring meadow clover blades & cheerful swaying wildflowers! */
        if ((h & 3) == 0) {
            fill_rect(B, sx + 2, sy + 3, 4, 2, P_GRASS_HI);
            pset(B, sx + 10, sy + 11, P_GRASS_DK);
            pset(B, sx + 11, sy + 12, P_GRASS_DK);
        } else if ((h & 3) == 1) {
            fill_rect(B, sx + 9, sy + 4, 3, 2, P_GRASS_HI);
            pset(B, sx + 4, sy + 11, P_GRASS_DK);
            pset(B, sx + 5, sy + 10, P_GRASS_HI);
        }
        /* Colorful blooming meadow flowers (white daisies, sunny gold, berry red, sky blue!) */
        if ((h & 7) == 2 || (h & 7) == 5) {
            int sway = (((int)(W.t * 2.5f) + tx + ty) & 1);
            static const uint8_t FCOL[4] = { P_WHITE, P_RED, P_GOLD, P_AQUA_HI };
            uint8_t fc = FCOL[(h >> 4) & 3];
            int fx = sx + 4 + (int)((h >> 6) & 3) * 2;
            int fy = sy + 4 + (int)((h >> 8) & 3) * 2;
            pset(B, fx, fy + 2, P_GRASS_DK);
            pset(B, fx - 1 + sway, fy, fc);
            pset(B, fx + 1 + sway, fy, fc);
            pset(B, fx + sway, fy - 1, fc);
            pset(B, fx + sway, fy + 1, fc);
            pset(B, fx + sway, fy, (fc == P_GOLD) ? P_WHITE : P_GOLD);
        }
        break;
    }

    case WT_TALL: {
        /* Classic Pokemon swaying wild tall grass with bright sunlit tips */
        int sway = (int)roundf(sinf(W.t * 3.4f + (float)tx * 0.7f + (float)ty * 0.4f));
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        for (int row = 0; row < 2; row++) {
            int gy = sy + 2 + row * 7;
            for (int col = 0; col < 4; col++) {
                int gx = sx + 1 + col * 4 + (row & 1);
                fill_rect(B, gx, gy + 3, 2, 4, P_GRASS_DK);
                fill_rect(B, gx, gy + 1, 2, 3, P_TALL);
                pset(B, gx + sway, gy, P_TALL_HI);
                if (((col + row + tx) & 3) == 0) pset(B, gx + 1 + sway, gy, P_LEAF_HI);
            }
        }
        break;
    }

    case WT_ROAD:
        /* Warm sunlit sandy woodland footpath with sunny pebbles */
        fill_rect(B, sx, sy, TS, TS, P_ROAD);
        fill_rect(B, sx + 2, sy + 2, 5, 4, P_SAND);
        fill_rect(B, sx + 9, sy + 8, 5, 5, P_SAND);
        hspan(B, sy + 6, sx + 2, sx + 7, P_ROAD_DK);
        hspan(B, sy + 13, sx + 9, sx + 14, P_ROAD_DK);
        pset(B, sx + 12, sy + 3, P_CREAM);
        pset(B, sx + 3, sy + 11, P_ROAD_DK);
        break;

    case WT_PLAZA:
        /* Sunny Camp stepping-stone courtyard nestled in bright green clover lawn! */
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        fill_rect(B, sx + 1, sy + 1, 14, 14, P_PLAZA);
        hspan(B, sy + 1, sx + 2, sx + 14, P_CREAM);
        hspan(B, sy + 14, sx + 2, sx + 14, P_PLAZA_DK);
        hspan(B, sy + 8, sx + 1, sx + 15, P_PLAZA_DK);
        pset(B, sx + 1, sy + 1, P_GRASS_HI);
        pset(B, sx + 14, sy + 14, P_GRASS_HI);
        if ((h & 3) == 0) {
            pset(B, sx + 3, sy + 4, P_WHITE);
            pset(B, sx + 12, sy + 11, P_GRASS_HI);
        }
        break;

    case WT_SAND:
        fill_rect(B, sx, sy, TS, TS, P_SAND);
        if ((h & 3) == 0) hspan(B, sy + 5, sx + 3, sx + 9, P_SAND_DK);
        if ((h & 7) == 2) pset(B, sx + 11, sy + 11, P_WHITE);
        if ((h & 15) == 7) { pset(B, sx + 5, sy + 10, P_CRYSTAL); pset(B, sx + 6, sy + 10, P_WHITE); } /* cute seashell */
        break;

    case WT_TIDEGRASS: {
        int sway = (int)roundf(sinf(W.t * 3.6f + (float)tx * 0.9f));
        fill_rect(B, sx, sy, TS, TS, P_SAND);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 5, 2, 8, P_TEAL);
            fill_rect(B, sx + i, sy + 3, 2, 4, P_AQUA);
            pset(B, sx + i + sway, sy + 2, P_AQUA_HI);
        }
        break;
    }

    case WT_ASH:
        /* Sunny red-rock highlands & warm autumn trail! */
        fill_rect(B, sx, sy, TS, TS, P_ASH);
        if ((h & 3) == 0) fill_rect(B, sx + 3, sy + 4, 5, 3, P_STONE_HI);
        if ((h & 7) == 3) fill_rect(B, sx + 9, sy + 10, 4, 2, P_ASH_DK);
        break;

    case WT_EMBERGRASS: {
        int sway = (int)roundf(sinf(W.t * 4.0f + (float)tx * 0.8f));
        fill_rect(B, sx, sy, TS, TS, P_ASH);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 5, 2, 8, P_FIRE_DK);
            fill_rect(B, sx + i, sy + 4, 2, 3, P_FIRE);
            pset(B, sx + i + sway, sy + 2, P_GOLD);
        }
        break;
    }

    case WT_STAR:
        /* Bright enchanting lavender blossom glade */
        fill_rect(B, sx, sy, TS, TS, P_STAR_G);
        if ((h & 3) == 0) fill_rect(B, sx + 4, sy + 5, 4, 2, P_STAR_HI);
        if ((h & 7) == 1) { pset(B, sx + 11, sy + 10, P_GOLD); pset(B, sx + 10, sy + 10, P_WHITE); }
        break;

    case WT_STARGRASS: {
        int twk = ((int)(W.t * 4.0f) + tx * 3 + ty) & 3;
        fill_rect(B, sx, sy, TS, TS, P_STAR_G);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 4, 2, 9, P_STAR_DK);
            fill_rect(B, sx + i, sy + 3, 2, 3, P_SHAD);
            pset(B, sx + i, sy + 2, (twk == 0) ? P_GOLD : P_SHAD_HI);
        }
        break;
    }

    case WT_WATER: {
        int wave = ((int)(W.t * 3.5f) + tx + ty) & 3;
        fill_rect(B, sx, sy, TS, TS, P_WATER);
        fill_rect(B, sx, sy + 10, TS, 3, P_WATER_DK);
        hspan(B, sy + 3 + wave, sx + 2, sx + 8, P_WATER_HI);
        pset(B, sx + 4 + wave, sy + 3 + wave, P_WHITE);
        hspan(B, sy + 11 - wave, sx + 8, sx + 14, P_WATER_HI);
        break;
    }

    case WT_LAVA: {
        int pulse = ((int)(W.t * 4.0f) + tx + ty) & 1;
        fill_rect(B, sx, sy, TS, TS, P_FIRE);
        fill_rect(B, sx + 1, sy + 2, 14, 12, P_LAVA);
        fill_rect(B, sx + 3, sy + 4 + pulse, 6, 3, P_LAVA_HI);
        fill_rect(B, sx + 9, sy + 9 - pulse, 4, 3, P_GOLD);
        pset(B, sx + 5, sy + 5 + pulse, P_WHITE);
        break;
    }

    case WT_TREE: {
        /* Lush bright Pokemon forest tree with sunny lime canopy & cute red berries! */
        int rustle = (((int)(W.t * 2.5f) + tx + ty) & 3) == 0 ? 1 : 0;
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        fill_oval(B, sx + 9, sy + 13, 6, 2, P_SHADOW);
        fill_rect(B, sx + 6, sy + 9, 4, 6, P_WOOD_DK);
        fill_rect(B, sx + 6, sy + 9, 2, 5, P_WOOD);
        fill_circle(B, sx + 8, sy + 7, 6, P_TREE_DK);
        fill_circle(B, sx + 8, sy + 6, 5, P_TREE);
        fill_circle(B, sx + 6 + rustle, sy + 4, 3, P_TREE_HI);
        pset(B, sx + 5, sy + 3, P_LEAF_HI);
        if ((h & 3) == 0) { /* cute red wild berries peeking in the foliage! */
            pset(B, sx + 11, sy + 6, P_RED);
            pset(B, sx + 5, sy + 8, P_RED);
        }
        break;
    }

    case WT_ROCK:
        /* Warm sunlit canyon boulder with bright highlights */
        fill_rect(B, sx, sy, TS, TS, P_ASH);
        fill_oval(B, sx + 9, sy + 13, 6, 2, P_ASH_DK);
        fill_rect(B, sx + 2, sy + 6, 12, 8, P_ROCK_DK);
        fill_rect(B, sx + 3, sy + 3, 10, 6, P_ROCK);
        hspan(B, sy + 3, sx + 4, sx + 12, P_ROCK_HI);
        hspan(B, sy + 4, sx + 3, sx + 9, P_CREAM);
        break;

    case WT_SHRINE: {
        /* Cheerful Sunny Forest Healing Fountain with sparkling turquoise spring & golden rim! */
        int pulse = ((int)(W.t * 5.0f)) & 1;
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        fill_oval(B, sx + 8, sy + 13, 7, 2, P_SHADOW);
        fill_oval(B, sx + 8, sy + 10, 6, 4, P_STONE);
        fill_oval(B, sx + 8, sy + 9, 5, 3, P_WATER);
        fill_oval(B, sx + 8, sy + 9, 3, 2, P_WATER_HI);
        /* Golden center spout + dancing crystal healing droplets */
        fill_rect(B, sx + 7, sy + 4, 2, 5, P_GOLD);
        fill_circle(B, sx + 8, sy + 3 - pulse, 2, P_AQUA_HI);
        pset(B, sx + 8, sy + 2 - pulse, P_WHITE);
        pset(B, sx + 5, sy + 5 + pulse, P_WATER_HI);
        pset(B, sx + 11, sy + 5 + pulse, P_WATER_HI);
        /* Cute flowers flanking the healing fountain */
        pset(B, sx + 2, sy + 12, P_RED);
        pset(B, sx + 13, sy + 12, P_GOLD);
        break;
    }

    case WT_LANTERN: {
        /* Cozy Sunny Trail Flower-Lamp Post (warm lantern + colorful flower planter at base!) */
        int flk = ((int)(W.t * 6.0f) + tx * 3 + ty) & 1;
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        fill_oval(B, sx + 8, sy + 13, 6, 2, P_SHADOW);
        /* Wooden flower box + bright red & gold blossoms */
        fill_rect(B, sx + 3, sy + 10, 10, 4, P_WOOD);
        hspan(B, sy + 10, sx + 3, sx + 13, P_WOOD_DK);
        pset(B, sx + 4, sy + 9, P_RED);
        pset(B, sx + 6, sy + 9, P_GOLD);
        pset(B, sx + 10, sy + 9, P_CRYSTAL);
        pset(B, sx + 12, sy + 9, P_GOLD);
        /* Wooden post + warm glowing golden lantern */
        fill_rect(B, sx + 7, sy + 6, 2, 5, P_WOOD_DK);
        draw_box(B, sx + 5, sy + 1, 6, 6, P_GOLD, P_WOOD_DK);
        fill_rect(B, sx + 6, sy + 2, 4, 4, flk ? P_SHRINE_HI : P_GOLD);
        pset(B, sx + 7, sy + 3, P_WHITE);
        hspan(B, sy + 1, sx + 5, sx + 11, P_ROOF);
        break;
    }

    case WT_SIGN:
        /* Cute Pokemon Route Wooden Signpost on sunny clover */
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        fill_oval(B, sx + 9, sy + 13, 5, 2, P_SHADOW);
        fill_rect(B, sx + 7, sy + 10, 2, 4, P_WOOD_DK);
        draw_box(B, sx + 2, sy + 2, 12, 9, P_WOOD, P_WOOD_DK);
        hspan(B, sy + 2, sx + 2, sx + 14, P_GOLD);
        hspan(B, sy + 5, sx + 4, sx + 12, P_CREAM);
        hspan(B, sy + 8, sx + 4, sx + 10, P_CREAM);
        break;

    default:
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        break;
    }
}

void draw_prepare(void)
{
    float wx = ((float)W.fx + (float)(W.px - W.fx) * W.mv) * (float)TS + 8.0f;
    float wy = ((float)W.fy + (float)(W.py - W.fy) * W.mv) * (float)TS + 8.0f;
    s_cam_x = (int)(wx + 0.5f) - LC;
    s_cam_y = (int)(wy + 0.5f) - LC;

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

    /* Collect dynamic HD-2D point lights (Lanterns, Sanctuary Shrine, Lava Pools) for this frame */
    s_nlights = 0;
    if (W.mode == MODE_FIELD) {
        int tx0 = (s_cam_x / TS) - 1;
        int ty0 = (s_cam_y / TS) - 1;
        int tx1 = ((s_cam_x + LW) / TS) + 1;
        int ty1 = ((s_cam_y + LH) / TS) + 1;
        for (int ty = ty0; ty <= ty1 && s_nlights < MAX_LIGHTS; ty++) {
            for (int tx = tx0; tx <= tx1 && s_nlights < MAX_LIGHTS; tx++) {
                uint8_t t = world_tile(tx, ty);
                if (t == WT_SHRINE || t == WT_LANTERN || t == WT_LAVA) {
                    int lx = tx * TS - s_cam_x + 8;
                    int ly = ty * TS - s_cam_y + 6;
                    int flk = (int)(sinf(W.t * 7.5f + (float)(tx * 3 + ty)) * 2.0f);
                    s_lights[s_nlights].x = (int16_t)lx;
                    s_lights[s_nlights].y = (int16_t)ly;
                    if (t == WT_SHRINE) {
                        s_lights[s_nlights].r_in  = (int16_t)(20 + flk);
                        s_lights[s_nlights].r_out = (int16_t)(42 + flk);
                    } else if (t == WT_LANTERN) {
                        s_lights[s_nlights].r_in  = (int16_t)(16 + flk);
                        s_lights[s_nlights].r_out = (int16_t)(34 + flk);
                    } else {
                        s_lights[s_nlights].r_in  = (int16_t)(12 + flk);
                        s_lights[s_nlights].r_out = (int16_t)(26 + flk);
                    }
                    s_nlights++;
                }
            }
        }
    } else if (W.mode == MODE_STARTER) {
        /* Warm sanctuary pedestal torches on Starter Select */
        s_lights[0] = (hd_light_t){ LC, 54, 24, 52 };
        s_nlights = 1;
    } else if (W.mode == MODE_BATTLE) {
        /* Dramatic twin stage spotlights on enemy & player battle pedestals */
        s_lights[0] = (hd_light_t){ 112, 38, 16, 36 };
        s_lights[1] = (hd_light_t){ 42,  66, 18, 38 };
        s_nlights = 2;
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

/* Helper: fluffy drifting daytime pixel clouds across sunny sky */
static void draw_cloud(const band_t *B, int cx, int cy, int r)
{
    fill_circle(B, cx - r, cy + 1, r - 1, P_WHITE);
    fill_circle(B, cx,     cy - 1, r,     P_WHITE);
    fill_circle(B, cx + r, cy + 1, r - 1, P_WHITE);
    hspan(B, cy + r - 1, cx - r - 2, cx + r + 3, P_SKY_MID);
}

/* --- 1. Sunny Forest Clearing Starter Selection! --- */
static void draw_starter(const band_t *B)
{
    uint8_t sp = W.starter_idx % 3;
    uint8_t ec = EL_COLORS[mon_sp_elem(sp)];

    /* Bright daytime sky gradient + fluffy drifting white clouds */
    fill_rect(B, 0, 0,  LW, 26, P_SKY_TOP);
    fill_rect(B, 0, 26, LW, 18, P_SKY_MID);
    fill_rect(B, 0, 44, LW, 12, P_SKY_WARM);
    int cshift = (int)(W.t * 4.0f) % 160;
    draw_cloud(B, (34 + cshift) % 156, 23, 5);
    draw_cloud(B, (116 + cshift) % 156, 30, 4);

    /* Sunlit rolling emerald forest hills along horizon (y = 42..60) */
    for (int x = 6; x < LW - 6; x++) {
        int h1 = 8 + (int)(sinf((float)x * 0.09f) * 5.0f + cosf((float)x * 0.19f) * 3.0f);
        int hy = 58 - h1;
        if (hy < B->y1 && 58 > B->y0) {
            fill_rect(B, x, hy, 1, 58 - hy, P_TREE);
            pset(B, x, hy, P_TREE_HI);
        }
    }

    /* Lush sunny flower meadow foreground + cozy emerald-teal bottom card */
    fill_rect(B, 0, 58, LW, 26, P_GRASS);
    fill_rect(B, 0, 68, LW, 16, P_GRASS_HI);
    /* Cute colorful flowers across the sunlit starter meadow */
    pset(B, 22, 65, P_WHITE); pset(B, 23, 65, P_GOLD);
    pset(B, 34, 72, P_RED);   pset(B, 35, 72, P_GOLD);
    pset(B, 124, 64, P_WHITE);pset(B, 125, 64, P_GOLD);
    pset(B, 114, 74, P_CRYSTAL); pset(B, 115, 74, P_WHITE);
    hspan(B, 84, 0, LW, P_GOLD);
    fill_rect(B, 0, 85, LW, LH - 85, P_NIGHT);

    /* Sunlit mossy-grass & sand starter pad + glowing golden halo */
    fill_oval(B, LC, 72, 30, 7, P_SHADOW);
    fill_oval(B, LC, 70, 28, 6, P_SAND);
    fill_oval(B, LC, 69, 25, 5, P_GRASS_HI);
    fill_circle(B, LC, 52, 22, P_CREAM);
    ring_circle(B, LC, 52, 22, ec);
    ring_circle(B, LC, 52, 23, P_GOLD);

    int bob = (int)(sinf(W.t * 5.0f) * 2.5f);
    blit_img(B, mons_sprite(sp), MON_SPR_SZ, MON_SPR_SZ, LC - 16, 36 + bob, 1, false, 0);

    /* Cheerful sunshine shimmer & fluttering butterflies (NO dark vignette!) */
    hd2d_post_band(B, 84, true, false, Z_CAMP);
    draw_hd2d_particles(B, 84, Z_CAMP);

    draw_rpg_box(B, 46, 10, 63, 13, P_NIGHT, P_GOLD);
    draw_label(B, "PICK ONE!", 13, P_GOLD, 1);
    draw_btn(B, 22, 43, 20, 18, P_CREAM, P_GOLD_DK, "<", P_INK);
    draw_btn(B, 113, 43, 20, 18, P_CREAM, P_GOLD_DK, ">", P_INK);

    for (int i = 0; i < 3; i++)
        fill_circle(B, LC - 10 + i * 10, 79, i == sp ? 3 : 2, i == sp ? ec : P_WHITE);

    draw_label(B, mon_sp_name(sp), 88, ec, 1);
    draw_label(B, EL_NAMES[mon_sp_elem(sp)], 97, P_CREAM, 1);

    draw_btn(B, 38, 108, 79, 19, P_LEAF, P_GOLD, "GO!", P_INK);
}

/* --- 2. Sunny Lively Wilderness Overworld (Tiles + Following Partner Monster + Butterflies!) --- */
static void draw_field(const band_t *B)
{
    int zone = world_zone(W.px, W.py);
    int tx0 = (s_cam_x / TS) - 1;
    int ty0 = (s_cam_y / TS) - 1;
    int tx1 = ((s_cam_x + LW) / TS) + 1;
    int ty1 = ((s_cam_y + LH) / TS) + 1;
    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * TS - s_cam_y;
        if (sy + TS <= B->y0 || sy >= B->y1) continue;
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TS - s_cam_x;
            if (sx + TS <= 0 || sx >= LW) continue;
            draw_tile(B, world_tile(tx, ty), sx, sy, tx, ty);
        }
    }

    /* 4 Named Friendly Tamer NPCs with soft woodland shadows & cheerful bounce */
    for (int i = 0; i < NPC_CNT; i++) {
        int nx = NPCS[i].x * TS - s_cam_x;
        int ny = NPCS[i].y * TS - s_cam_y;
        if (nx > -16 && nx < LW && ny > -16 && ny < LH) {
            int idle = (((int)(W.t * 2.5f) + i) & 1) ? -1 : 0;
            fill_oval(B, nx + 8, ny + 14, 5, 2, P_SHADOW);
            blit_img(B, art_npc[i], 16, 16, nx, ny + idle, 1, false, 0);
        }
    }

    /* Live Walking Player 2 Companion */
    if (W.mp.linked && W.mp.peer_valid) {
        int p2wx, p2wy;
        mp_peer_world_xy(&p2wx, &p2wy);
        int sx = p2wx - s_cam_x;
        int sy = p2wy - s_cam_y;
        if (sx > -16 && sx < LW && sy > -16 && sy < LH) {
            int pose = (W.mp.dir == DIR_UP) ? 1 : (W.mp.dir == DIR_DOWN ? 0 : 2);
            bool flip = (W.mp.dir == DIR_LEFT);
            fill_oval(B, sx + 8, sy + 14, 5, 2, P_SHADOW);
            blit_img(B, art_p2[pose], 16, 16, sx, sy, 1, flip, 0);
        }
    }

    /* Bouncing Following Partner Monster Buddy (your #1 creature walks right behind you!) */
    if (W.nmon > 0) {
        float bwx = ((float)s_bud_fx + (float)(s_bud_tx - s_bud_fx) * W.mv) * (float)TS;
        float bwy = ((float)s_bud_fy + (float)(s_bud_ty - s_bud_fy) * W.mv) * (float)TS;
        int bsx = (int)(bwx + 0.5f) - s_cam_x;
        int bsy = (int)(bwy + 0.5f) - s_cam_y;
        if (abs(bsx - (LC - 8)) > 3 || abs(bsy - (LC - 8)) > 3) {
            int hop = (int)(fabsf(sinf(W.t * 6.5f)) * 2.5f);
            bool bflip = (bsx < LC - 8);
            fill_oval(B, bsx + 8, bsy + 14, 5, 2, P_SHADOW);
            blit_img_half(B, mons_sprite(W.box[0].sp), MON_SPR_SZ, MON_SPR_SZ, bsx, bsy - hop, bflip, 0);
            if (((int)(W.t * 3.0f) & 7) == 0) pset(B, bsx + 8, bsy - 3 - hop, P_GOLD);
        }
    }

    /* Local Hero Adventurer with lively stride + sandy trail puffs! */
    int ppose = (W.dir == DIR_UP) ? 1 : (W.dir == DIR_DOWN ? 0 : 2);
    bool pflip = (W.dir == DIR_LEFT);
    bool walking = (W.px != W.fx || W.py != W.fy);
    bool stride = walking && ((((int)(W.mv * 4.0f)) & 1) != 0);
    int bob = stride ? -1 : 0;
    fill_oval(B, LC, LC + 6, 5, 2, P_SHADOW);
    if (walking && (((int)(W.mv * 6.0f)) & 1)) {
        pset(B, LC + (pflip ? 5 : -5), LC + 6, P_CREAM);
    }
    const uint8_t *hero_img = stride ? art_player_walk[ppose] : art_player[ppose];
    blit_img(B, hero_img, 16, 16, LC - 8, LC - 8 + bob, 1, pflip, 0);

    /* Bright Sunlight Beams + Fluttering Butterflies (ZERO Dark Vignette!) */
    hd2d_post_band(B, LH, true, false, zone);
    draw_hd2d_particles(B, LH, zone);

    /* Crisp unshaded NPC nameplates & P2 tag over the lit world */
    for (int i = 0; i < NPC_CNT; i++) {
        int nx = NPCS[i].x * TS - s_cam_x;
        int ny = NPCS[i].y * TS - s_cam_y;
        if (nx > -16 && nx < LW && ny > -16 && ny < LH) {
            int tw = text_width(NPCS[i].name, 1);
            int bx = nx + 8 - (tw + 4) / 2;
            draw_box(B, bx, ny - 10, tw + 4, 9, P_NIGHT, P_GOLD_DK);
            draw_text(B, NPCS[i].name, bx + 2, ny - 9, P_GOLD, 1);
        }
    }
    if (W.mp.linked && W.mp.peer_valid) {
        int p2wx, p2wy;
        mp_peer_world_xy(&p2wx, &p2wy);
        int sx = p2wx - s_cam_x;
        int sy = p2wy - s_cam_y;
        if (sx > -16 && sx < LW && sy > -16 && sy < LH) {
            draw_box(B, sx, sy - 10, 16, 9, P_NIGHT, P_GOLD);
            draw_text(B, "P2", sx + 3, sy - 9, P_GOLD, 1);
        }
    }

    ring_draw(B, s_ring);

    /* Top Zone pill + green HP bar */
    draw_rpg_box(B, 44, 11, 67, 11, P_NIGHT, W.mp.linked ? P_TEAL_HI : P_GOLD);
    char top[16];
    if (W.mp.linked) snprintf(top, sizeof(top), "%s 2P", ZONE_NAMES[zone]);
    else snprintf(top, sizeof(top), "%s", ZONE_NAMES[zone]);
    top[10] = '\0';
    draw_label(B, top, 13, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);
    if (W.nmon > 0) {
        const mon_t *lead = &W.box[0];
        int mhp = mon_max_hp(lead->sp, lead->lv);
        draw_bar(B, 48, 23, 59, 3, (float)lead->hp / (float)(mhp > 0 ? mhp : 1),
                 hp_color(lead->hp, mhp), P_DGREY);
    }

    /* Slim Lower Rim Buttons: Left = MAP, Right = MENU (Side BOOT button opens DEX!) */
    draw_btn(B, 38, 126, 37, 12, P_PANEL, P_AQUA_HI, "MAP", P_AQUA_HI);
    draw_btn(B, 80, 126, 37, 12, W.mp.linked ? P_TEAL : P_PANEL,
             W.mp.linked ? P_GOLD : P_GOLD, "MENU", W.mp.linked ? P_INK : P_CREAM);
}

/* --- 3. Live 48x48 World Map (MODE_MAP) --- */
static void draw_map(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "WORLD MAP", 11, P_GOLD, 1);

    const int ox = 29, oy = 22;
    draw_box(B, ox - 1, oy - 1, 98, 98, P_BG, P_GOLD);
    for (int ty = 0; ty < MAP_H; ty++) {
        int sy = oy + ty * 2;
        if (sy + 2 <= B->y0 || sy >= B->y1) continue;
        for (int tx = 0; tx < MAP_W; tx++)
            fill_rect(B, ox + tx * 2, sy, 2, 2, tile_map_color(world_tiles[ty][tx]));
    }

    for (int i = 0; i < NPC_CNT; i++)
        fill_rect(B, ox + NPCS[i].x * 2 - 1, oy + NPCS[i].y * 2 - 1, 3, 3, P_GOLD);

    bool blink = (((int)(W.t * 5.0f)) & 1) != 0;
    if (W.mp.linked && W.mp.peer_valid) {
        int p2x = ox + clampi(W.mp.px, 0, MAP_W - 1) * 2;
        int p2y = oy + clampi(W.mp.py, 0, MAP_H - 1) * 2;
        fill_rect(B, p2x - 1, p2y - 1, 4, 4, blink ? P_TEAL_HI : P_WHITE);
    }

    int px = ox + clampi(W.px, 0, MAP_W - 1) * 2;
    int py = oy + clampi(W.py, 0, MAP_H - 1) * 2;
    fill_rect(B, px - 1, py - 1, 4, 4, blink ? P_WHITE : P_RED);

    draw_btn(B, 34, 122, 41, 14, P_SHAD_DK, P_GOLD, "DEX", P_GOLD);
    draw_btn(B, 80, 122, 41, 14, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

/* --- 4. 64-Creature Encyclopedia (MODE_DEX — Bit-Packed ROM Reference!) --- */
static void draw_dex(const band_t *B)
{
    uint8_t sp = W.dex_idx % MON_SPECIES;
    bool seen = dex_is_seen(sp);
    bool caught = dex_is_caught(sp);
    uint8_t el = mon_sp_elem(sp);
    uint8_t ec = EL_COLORS[el];

    fill_rect(B, 0, 0, LW, LH, P_NIGHT);

    char hdr[20];
    snprintf(hdr, sizeof(hdr), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    draw_label(B, hdr, 12, P_GOLD, 1);

    char nm[24];
    if (seen) snprintf(nm, sizeof(nm), "#%02u %s%s", (unsigned)(sp + 1), mon_sp_name(sp), caught ? "*" : "");
    else      snprintf(nm, sizeof(nm), "#%02u ???", (unsigned)(sp + 1));
    draw_label(B, nm, 22, seen ? (caught ? P_GOLD : P_WHITE) : P_GREY, 1);

    /* Sunny sky-and-meadow nature portrait window in the Creature Encyclopedia! */
    fill_circle(B, LC, 51, 19, seen ? P_SKY_MID : P_PANEL);
    if (seen) {
        fill_oval(B, LC, 62, 16, 6, P_GRASS);
        fill_oval(B, LC, 61, 13, 4, P_GRASS_HI);
    }
    ring_circle(B, LC, 51, 19, seen ? ec : P_DGREY);
    int bob = seen ? (int)(sinf(W.t * 4.5f) * 1.5f) : 0;
    blit_img(B, mons_sprite(sp), MON_SPR_SZ, MON_SPR_SZ, LC - 16, 35 + bob, 1, false, seen ? 0 : P_DGREY);
    draw_btn(B, 22, 43, 18, 16, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B, 115, 43, 18, 16, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);

    if (seen) {
        char info[28];
        snprintf(info, sizeof(info), "%s %s %s", EL_SHORT[el], RAR_NAMES[mon_sp_rarity(sp)],
                 ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B, info, 72, ec, 1);

        char st1[24], st2[24];
        snprintf(st1, sizeof(st1), "HP%d  ATK%d", mon_sp_base_hp(sp), mon_sp_base_atk(sp));
        snprintf(st2, sizeof(st2), "DEF%d SPD%d", mon_sp_base_def(sp), mon_sp_base_spd(sp));
        draw_label(B, st1, 82, P_WHITE, 1);
        draw_label(B, st2, 90, P_CREAM, 1);

        char sm[16], wm[16], l1[24], l2[24];
        elem_mask_str(ELEM_STRONG_MASK[el], sm, sizeof(sm));
        elem_mask_str(ELEM_WEAK_MASK[el], wm, sizeof(wm));
        snprintf(l1, sizeof(l1), "+%s", sm);
        snprintf(l2, sizeof(l2), "-%s", wm);
        draw_text(B, l1, 26, 100, P_HP, 1);
        draw_text(B, l2, 82, 100, P_FIRE_HI, 1);
    } else {
        draw_label(B, "NOT FOUND YET", 74, P_GREY, 1);
        char bio[24];
        snprintf(bio, sizeof(bio), "IN: %s", ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B, bio, 86, P_GOLD, 1);
        char rr[20];
        snprintf(rr, sizeof(rr), "TIER: %s", RAR_NAMES[mon_sp_rarity(sp)]);
        draw_label(B, rr, 97, P_AQUA_HI, 1);
    }

    draw_btn(B, 30, 114, 27, 15, P_PANEL, P_PANEL_EDGE, "<<", P_GOLD);
    draw_btn(B, 60, 114, 35, 15, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
    draw_btn(B, 98, 114, 27, 15, P_PANEL, P_PANEL_EDGE, ">>", P_GOLD);
}

/* --- 5. System Menu (MODE_MENU) --- */
static void draw_menu(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "SYSTEM", 13, P_GOLD, 1);

    char dex_l[20], bt_l[20];
    snprintf(dex_l, sizeof(dex_l), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    snprintf(bt_l, sizeof(bt_l), "2P: %s", mp_state_name());
    const char *snd = (W.sound == 0) ? "SND: OFF" : (W.sound == 1 ? "SND: LOW" : "SND: ON");

    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 0 * BIG_DY, BIG_BW, BIG_BH, P_SHAD_DK, P_GOLD, dex_l, P_GOLD);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 1 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, "MY TEAM", P_WHITE);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 2 * BIG_DY, BIG_BW, BIG_BH, W.mp.linked ? P_TEAL : P_PANEL,
             W.mp.linked ? P_GOLD : P_PANEL_EDGE, bt_l, W.mp.linked ? P_INK : P_AQUA_HI);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 3 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_FIRE_DK, P_GOLD, "LIBRARY", P_GOLD);
    draw_btn(B, LC + 2,          BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_LEAF_DK, P_GOLD, "BACK",    P_WHITE);
}

/* --- 6. Bright Daytime Pokemon-Style Forest Wilderness Battle Arena! --- */
static void draw_battle_backdrop(const band_t *B_band)
{
    uint8_t sky0 = P_SKY_TOP, sky1 = P_SKY_MID, sky2 = P_SKY_WARM;
    uint8_t hill_far = P_TREE, hill_near = P_TREE_HI;
    uint8_t flr_top = P_GRASS, flr_bot = P_GRASS_HI;
    uint8_t pad_rim = P_SAND, pad_top = P_LEAF_HI;

    if (B.biome == Z_EMBER) {
        sky0 = P_FIRE; sky1 = P_FIRE_HI; sky2 = P_SKY_WARM;
        hill_far = P_ASH_DK; hill_near = P_ASH;
        flr_top = P_ASH; flr_bot = P_STONE;
        pad_rim = P_GOLD; pad_top = P_STONE_HI;
    } else if (B.biome == Z_LAGOON) {
        sky0 = P_SKY_TOP; sky1 = P_SKY_MID; sky2 = P_WATER_HI;
        hill_far = P_TEAL; hill_near = P_WATER;
        flr_top = P_SAND; flr_bot = P_SAND_DK;
        pad_rim = P_WATER_HI; pad_top = P_SAND;
    } else if (B.biome == Z_STAR) {
        sky0 = P_STAR_DK; sky1 = P_STAR_G; sky2 = P_STAR_HI;
        hill_far = P_SHAD_DK; hill_near = P_STAR_G;
        flr_top = P_STAR_G; flr_bot = P_STAR_HI;
        pad_rim = P_GOLD; pad_top = P_CREAM;
    }

    /* Cheerful multi-band daytime sky gradient + drifting fluffy white clouds! */
    fill_rect(B_band, 0, 0,  LW, 22, sky0);
    fill_rect(B_band, 0, 22, LW, 16, sky1);
    fill_rect(B_band, 0, 38, LW, 12, sky2);

    int cshift = (int)(W.t * 4.5f) % 160;
    if (B.biome == Z_STAR) {
        fill_circle(B_band, 76, 18, 6, P_SHRINE_HI);
        fill_circle(B_band, 79, 16, 5, sky0);
        pset(B_band, 38, 16, P_WHITE); pset(B_band, 112, 15, P_GOLD);
        pset(B_band, 56, 26, P_AQUA_HI); pset(B_band, 96, 24, P_WHITE);
    } else {
        draw_cloud(B_band, (32 + cshift) % 156, 20, 5);
        draw_cloud(B_band, (110 + cshift) % 156, 27, 4);
        fill_circle(B_band, 78, 34, 6, P_SHRINE_HI);
        fill_circle(B_band, 78, 34, 4, P_WHITE);
    }

    /* Sunlit layered rolling forest treetops / canyon ridges along horizon (y = 34..50) */
    for (int x = 6; x < LW - 6; x++) {
        int h1 = 7 + (int)(sinf((float)x * 0.08f) * 5.0f + cosf((float)x * 0.17f) * 3.0f);
        int my = 50 - h1;
        if (my < B_band->y1 && 50 > B_band->y0) {
            fill_rect(B_band, x, my, 1, 50 - my, hill_far);
            pset(B_band, x, my, hill_near);
            if (B.biome == Z_LAGOON && my + 4 < 50 && ((x + cshift) & 7) == 0)
                pset(B_band, x, my + 4, P_WHITE);
        }
    }

    /* Bright sunny meadow battleground (y = 50..84) + cheerful forest-emerald command deck */
    fill_rect(B_band, 0, 50, LW, 17, flr_top);
    fill_rect(B_band, 0, 67, LW, 17, flr_bot);
    /* Cute wildflowers & grass tufts scattered across sunny meadow arena */
    if (B.biome == Z_MEADOW || B.biome == Z_CAMP) {
        pset(B_band, 18, 56, P_WHITE); pset(B_band, 19, 56, P_GOLD);
        pset(B_band, 134, 64, P_RED);  pset(B_band, 135, 64, P_GOLD);
        pset(B_band, 86, 54, P_GRASS_DK); pset(B_band, 16, 76, P_GRASS_DK);
    }
    hspan(B_band, 50, 0, LW, P_GRASS_HI);
    hspan(B_band, 84, 0, LW, P_GOLD);
    fill_rect(B_band, 0, 85, LW, LH - 85, P_NIGHT);

    /* Classic Pokemon-Style Oval Grassy Battle Pads with warm sandy border! */
    fill_oval(B_band, 112, 48, 20, 6, P_SHADOW);
    fill_oval(B_band, 112, 46, 19, 5, pad_rim);
    fill_oval(B_band, 112, 45, 16, 4, pad_top);

    fill_oval(B_band, 42, 78, 22, 6, P_SHADOW);
    fill_oval(B_band, 42, 76, 21, 5, pad_rim);
    fill_oval(B_band, 42, 75, 18, 4, pad_top);
}

static void draw_battle(const band_t *B_band)
{
    draw_battle_backdrop(B_band);

    const mon_t *fm = &B.foe[B.foe_cur];
    const mon_t *pm = &B.my[B.my_cur];
    int fmax = mon_max_hp(fm->sp, fm->lv);
    int pmax = mon_max_hp(pm->sp, pm->lv);

    /* Hero Adventurer standing enthusiastically beside your monster on the sunny meadow! */
    blit_img(B_band, art_player[2], 16, 16, 11, 58, 1, false, 0);

    /* Enemy Sprite (native 32x32 pixel art with lively bouncy idle!) */
    int fbob = (int)(sinf(W.t * 4.2f) * 1.5f);
    int fx = 96, fy = 18 + fbob;
    if (B.foe_hit_t > 0) fx += (((int)(B.foe_hit_t * 30.0f)) & 1) ? 3 : -3;
    if (B.foe_act_t > 0) { fx -= 5; fy += 3; }
    uint8_t ftint = (B.foe_hit_t > 0 && (((int)(B.foe_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;
    if (B.stage == BST_TAME && B.tame_t > 0.28f) {
        int shk = (int)(sinf(B.tame_t * 26.0f) * 3.0f);
        /* Classic cheerful red-and-white capture orb wiggling with sparkles! */
        fill_circle(B_band, 112 + shk, 37, 7, P_WHITE);
        fill_rect(B_band, 105 + shk, 30, 15, 7, P_RED);
        ring_circle(B_band, 112 + shk, 37, 7, P_INK);
        hspan(B_band, 37, 105 + shk, 120 + shk, P_INK);
        fill_circle(B_band, 112 + shk, 37, 2, P_WHITE);
        pset(B_band, 112 + shk, 37, P_GOLD);
    } else if (fm->hp > 0) {
        blit_img(B_band, mons_sprite(fm->sp), MON_SPR_SZ, MON_SPR_SZ, fx, fy, 1, false, ftint);
    }

    if (B.stage == BST_TAME && B.tame_t <= 0.28f) {
        float u = B.tame_t / 0.28f;
        int cx = (int)(44.0f + (112.0f - 44.0f) * u);
        int cy = (int)(68.0f + (37.0f - 68.0f) * u - sinf(u * PI_F) * 22.0f);
        fill_circle(B_band, cx, cy, 4, P_RED);
        fill_rect(B_band, cx - 3, cy + 1, 7, 3, P_WHITE);
        pset(B_band, cx, cy, P_WHITE);
    }

    /* Player Creature Sprite (native 32x32 pixel art!) */
    int pbob = (int)(sinf(W.t * 4.2f + 1.6f) * 1.5f);
    int px = 28, py = 47 + pbob;
    if (B.my_hit_t > 0) px += (((int)(B.my_hit_t * 30.0f)) & 1) ? -3 : 3;
    if (B.my_act_t > 0) { px += 5; py -= 3; }
    uint8_t ptint = (B.my_hit_t > 0 && (((int)(B.my_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;
    if (pm->hp > 0)
        blit_img(B_band, mons_sprite(pm->sp), MON_SPR_SZ, MON_SPR_SZ, px, py, 1, true, ptint);

    /* Bright Sunlight Beams + Fluttering Butterflies over Arena (ZERO Dark Vignette!) */
    hd2d_post_band(B_band, 84, B.biome != Z_STAR, false, B.biome);
    draw_hd2d_particles(B_band, 84, B.biome);

    if (B.fx_t > 0) {
        int ecx = B.fx_on_foe ? 112 : 42;
        int ecy = B.fx_on_foe ? 35 : 64;
        int r = (int)((1.0f - B.fx_t / 0.42f) * 18.0f) + 3;
        ring_circle(B_band, ecx, ecy, r, EL_COLORS[B.fx_el]);
        ring_circle(B_band, ecx, ecy, r > 3 ? r - 3 : 1, P_WHITE);
    }

    if (B.type == BTYPE_PVP)
        draw_label(B_band, B.pvp_has_bet ? "PVP BET!" : "VS P2", 11, B.pvp_has_bet ? P_GOLD : P_TEAL_HI, 1);
    else if (B.type == BTYPE_NPC)
        draw_label(B_band, "TRAINER", 11, P_GOLD, 1);
    else
        draw_label(B_band, "WILD!", 11, P_GOLD, 1);

    /* Crisp Warm Cream Pokemon-Style Enemy HP Card! */
    draw_rpg_box(B_band, 33, 21, 61, 22, P_CREAM, EL_COLORS[mon_sp_elem(fm->sp)]);
    char fn[16];
    snprintf(fn, sizeof(fn), fm->lv >= 10 ? "%.5s L%d" : "%.6s L%d", mon_sp_name(fm->sp), fm->lv);
    draw_text(B_band, fn, 36, 23, P_INK, 1);
    for (int i = 0; i < B.foe_n; i++) {
        uint8_t dc = (B.foe[i].hp > 0) ? (i == B.foe_cur ? P_RED : P_LEAF) : P_GREY;
        fill_circle(B_band, 39 + i * 7, 33, 2, dc);
    }
    draw_bar(B_band, 36, 37, 55, 4, (float)fm->hp / (float)(fmax > 0 ? fmax : 1),
             hp_color(fm->hp, fmax), P_DGREY);

    /* Crisp Warm Cream Pokemon-Style Player HP + XP Card! */
    draw_rpg_box(B_band, 63, 56, 70, 24, P_CREAM, EL_COLORS[mon_sp_elem(pm->sp)]);
    char pn[16];
    snprintf(pn, sizeof(pn), "%.7s L%d", mon_sp_name(pm->sp), pm->lv);
    draw_text(B_band, pn, 66, 58, P_INK, 1);
    for (int i = 0; i < B.my_n; i++) {
        uint8_t dc = (B.my[i].hp > 0) ? (i == B.my_cur ? P_RED : P_LEAF) : P_GREY;
        fill_circle(B_band, 69 + i * 7, 68, 2, dc);
    }
    draw_bar(B_band, 66, 72, 64, 4, (float)pm->hp / (float)(pmax > 0 ? pmax : 1),
             hp_color(pm->hp, pmax), P_DGREY);
    uint16_t xpn = mon_xp_next(pm->lv);
    draw_bar(B_band, 66, 77, 64, 2, (float)pm->xp / (float)(xpn > 0 ? xpn : 1), P_XP, P_DGREY);

    if (B.pop_t > 0 && B.pop[0])
        draw_label(B_band, B.pop, 88, B.pop_col, 1);

    /* 3 Big Cheerful Bottom Buttons */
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

/* --- 7. 1-Tap Team Picker (supports all 64 owned creatures!) --- */
static void draw_team(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "TEAM %u/%d", (unsigned)W.nmon, MAX_OWNED);
    draw_label(B, hdr, 12, P_GOLD, 1);
    draw_label(B, "TAP TO USE #1", 22, P_CREAM, 1);

    int base = W.team_scroll * 4;
    for (int r = 0; r < 4; r++) {
        int idx = base + r;
        int y = 33 + r * 19;
        if (idx >= W.nmon) {
            draw_box(B, 20, y, 115, 16, P_PANEL, P_DGREY);
            draw_text(B, "--- EMPTY ---", 38, y + 4, P_DGREY, 1);
            continue;
        }
        const mon_t *m = &W.box[idx];
        uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
        draw_rpg_box(B, 20, y, 115, 16, idx == 0 ? P_PANEL_HI : P_PANEL, idx == 0 ? P_GOLD : (idx < 3 ? ec : P_DGREY));
        fill_circle(B, 28, y + 8, 4, ec);
        char line[24];
        snprintf(line, sizeof(line), "%s%-7.7s L%d%s",
                 idx == 0 ? "#1 " : "   ", mon_sp_name(m->sp), m->lv, m->won_pvp ? "+" : "");
        draw_text(B, line, 34, y + 4, m->won_pvp ? P_GOLD : P_WHITE, 1);
    }

    draw_btn(B, 28, 113, 28, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B, 59, 113, 37, 15, P_LEAF_DK, P_GOLD, "DONE", P_WHITE);
    draw_btn(B, 99, 113, 28, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
}

/* --- 8. Streamlined 1-Tap P2 / 2-Tap P1 Monster-Betting Flow --- */
static void draw_wager(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);

    if (W.mp.wager_stage == WAGER_PICK) {
        if (W.mp.peer_in_lobby && W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            char hdr[20];
            snprintf(hdr, sizeof(hdr), "WIN %.7s", mon_sp_name(W.mp.peer_bet_mon.sp));
            draw_label(B, hdr, 14, P_GOLD, 1);
            draw_label(B, "TAP 1 TO BET:", 23, P_FIRE_HI, 1);
        } else if (W.mp.peer_in_lobby) {
            draw_label(B, "FUN FIGHT!", 14, P_AQUA_HI, 1);
            draw_label(B, "TAP 1 OR FUN:", 23, P_CREAM, 1);
        } else {
            draw_label(B, "BET WHICH?", 14, P_GOLD, 1);
            draw_label(B, "LOSER GIVES IT", 23, P_FIRE_HI, 1);
        }

        int base = W.wager_scroll * 3;
        for (int r = 0; r < 3; r++) {
            int idx = base + r;
            int y = 33 + r * 19;
            if (idx >= W.nmon) {
                draw_box(B, 22, y, 111, 16, P_PANEL, P_DGREY);
                continue;
            }
            const mon_t *m = &W.box[idx];
            uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
            draw_rpg_box(B, 22, y, 111, 16, P_PANEL, ec);
            fill_circle(B, 30, y + 8, 4, ec);
            char lbl[24];
            snprintf(lbl, sizeof(lbl), "%-7.7s L%d", mon_sp_name(m->sp), m->lv);
            draw_text(B, lbl, 39, y + 4, P_WHITE, 1);
        }
        draw_btn(B, 28, 92, 99, 15, P_TEAL, P_AQUA_HI, "FOR FUN", P_INK);
        draw_btn(B, 30, 111, 26, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
        draw_btn(B, 59, 111, 37, 15, P_FIRE_DK, P_RED, "NO", P_WHITE);
        draw_btn(B, 99, 111, 26, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
    } else {
        draw_label(B, "THE DEAL", 13, P_GOLD, 1);

        bool my_has = (W.mp.my_bet_slot >= 0 && W.mp.my_bet_slot < W.nmon);
        draw_rpg_box(B, 17, 28, 58, 57, P_PANEL, W.mp.my_accepted ? P_HP : P_FIRE_HI);
        draw_text(B, "U LOSE", 28, 30, P_FIRE_HI, 1);
        if (my_has) {
            const mon_t *mb = &W.box[W.mp.my_bet_slot];
            blit_img_half(B, mons_sprite(mb->sp), MON_SPR_SZ, MON_SPR_SZ, 38, 39, false, 0);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(mb->sp));
            snprintf(lv, sizeof(lv), "LV %d", mb->lv);
            draw_text(B, mn, 24, 57, EL_COLORS[mon_sp_elem(mb->sp)], 1);
            draw_text(B, lv, 32, 66, P_WHITE, 1);
        } else {
            draw_text(B, "SAFE!", 30, 50, P_AQUA_HI, 1);
        }
        if (W.mp.my_accepted) draw_text(B, "READY!", 28, 75, P_HP, 1);

        draw_rpg_box(B, 79, 28, 58, 57, P_PANEL, W.mp.peer_accepted ? P_HP : P_GOLD);
        draw_text(B, "U WIN!", 90, 30, P_GOLD, 1);
        if (!W.mp.peer_in_lobby) {
            draw_text(B, "WAIT", 96, 48, P_GREY, 1);
            draw_text(B, "P2...", 93, 59, P_GREY, 1);
        } else if (W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            const mon_t *pb = &W.mp.peer_bet_mon;
            blit_img_half(B, mons_sprite(pb->sp), MON_SPR_SZ, MON_SPR_SZ, 100, 39, false, 0);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(pb->sp));
            snprintf(lv, sizeof(lv), "LV %d", pb->lv);
            draw_text(B, mn, 86, 57, EL_COLORS[mon_sp_elem(pb->sp)], 1);
            draw_text(B, lv, 94, 66, P_WHITE, 1);
        } else {
            draw_text(B, "FUN!", 96, 50, P_AQUA_HI, 1);
        }
        if (W.mp.peer_accepted) draw_text(B, "READY!", 90, 75, P_HP, 1);

        const char *acc_lbl = W.mp.my_accepted ? "WAIT P2..." :
                              (W.mp.peer_in_lobby ? "GO!" : "WAIT P2...");
        uint8_t acc_bg = W.mp.my_accepted ? P_TEAL : (W.mp.peer_in_lobby ? P_LEAF_DK : P_DGREY);
        draw_btn(B, 28, 90, 99, 17, acc_bg, P_GOLD, acc_lbl, P_WHITE);
        draw_btn(B, 30, 111, 45, 16, P_PANEL, P_PANEL_EDGE, "CHANGE", P_CREAM);
        draw_btn(B, 79, 111, 45, 16, P_FIRE_DK, P_RED, "NO", P_WHITE);
    }
}

/* --- 9. Simple Bluetooth Screen --- */
static void draw_bt(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "2P LINK", 12, P_GOLD, 1);
    draw_label(B, mp_state_name(), 22, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);

    const char *rows[4] = { "AUTO", "HOST", "JOIN", "OFF" };
    for (int i = 0; i < 4; i++) {
        bool active = (i == 0 && W.mp.state == PLAT_MP_AUTO) ||
                      (i == 1 && (W.mp.state == PLAT_MP_HOSTING || (W.mp.linked && W.mp.is_host))) ||
                      (i == 2 && (W.mp.state == PLAT_MP_SCANNING || (W.mp.linked && !W.mp.is_host))) ||
                      (i == 3 && W.mp.state == PLAT_MP_OFF);
        draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + i * BIG_DY, BIG_BW, BIG_BH,
                 active ? P_TEAL : P_PANEL, active ? P_GOLD : P_PANEL_EDGE,
                 rows[i], active ? P_INK : P_WHITE);
    }
    const char *snd = (W.sound == 0) ? "SND:OFF" : (W.sound == 1 ? "SND:LOW" : "SND:ON");
    draw_btn(B, 28, 108, 47, 16, P_PANEL, P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B, 79, 108, 47, 16, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) { fill_rect(B, 0, 0, LW, LH, P_BG); return; }

    switch (W.mode) {
    case MODE_STARTER: draw_starter(B); break;
    case MODE_FIELD:   draw_field(B); break;
    case MODE_BATTLE:  draw_battle(B); break;
    case MODE_MAP:     draw_map(B); break;
    case MODE_DEX:     draw_dex(B); break;
    case MODE_MENU:    draw_menu(B); break;
    case MODE_TEAM:    draw_team(B); break;
    case MODE_WAGER:   draw_wager(B); break;
    case MODE_BT:      draw_bt(B); break;
    default:           fill_rect(B, 0, 0, LW, LH, P_BG); break;
    }

    if (W.banner_t > 0 && W.mode == MODE_FIELD) {
        if (W.banner_b[0]) {
            draw_rpg_box(B, 24, 58, 107, 26, P_NIGHT, P_GOLD);
            draw_label(B, W.banner_a, 61, P_GOLD, 1);
            draw_label(B, W.banner_b, 71, P_WHITE, 1);
        } else {
            draw_rpg_box(B, 36, 62, 83, 18, P_NIGHT, P_GOLD);
            draw_label(B, W.banner_a, 67, P_GOLD, 1);
        }
    }
}
