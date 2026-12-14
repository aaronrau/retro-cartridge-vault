// 8-bit band drawing primitives and 3-bank HD-2D JRPG lighting palette for Monster Vale
// (155x155 logical, 3x enlarged to 466x466 AMOLED):
//   Bank 0 [0..79]:     Base rich fantasy JRPG palette
//   Bank 1 [80..159]:   Cool atmospheric twilight shadow / tilt-shift depth-of-field vignette
//   Bank 2 [160..239]:  Warm golden-hour sunlight god-rays & flickering lantern bloom
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LW     155
#define LH     155
#define LWP    160
#define TILE   8
#define LC     77
#define VIEW_R 72
#define NSEG   48

#define P_BANK_STRIDE 85
#define P_SHADE_OFF   85
#define P_WARM_OFF    170

typedef struct {
    uint8_t *px;
    int y0, y1;
} band_t;

enum {
    P_BG = 0,
    /* biomes & 2.5D tiles */
    P_GRASS, P_GRASS_DK, P_GRASS_HI,
    P_TALL, P_TALL_HI,
    P_ROAD, P_ROAD_DK,
    P_PLAZA, P_PLAZA_DK,
    P_WATER, P_WATER_HI, P_WATER_DK,
    P_SAND, P_SAND_DK,
    P_ASH, P_ASH_DK, P_LAVA, P_LAVA_HI,
    P_STAR_G, P_STAR_DK, P_STAR_HI,
    P_TREE, P_TREE_DK, P_TREE_HI,
    P_ROCK, P_ROCK_DK, P_ROCK_HI,
    P_WOOD, P_WOOD_DK,
    P_SHRINE, P_SHRINE_HI,
    P_SHADOW,
    /* 6 elemental colours (main + highlight + dark) */
    P_FIRE, P_FIRE_HI, P_FIRE_DK,
    P_AQUA, P_AQUA_HI, P_AQUA_DK,
    P_LEAF, P_LEAF_HI, P_LEAF_DK,
    P_BOLT, P_BOLT_HI, P_BOLT_DK,
    P_STONE, P_STONE_HI, P_STONE_DK,
    P_SHAD, P_SHAD_HI, P_SHAD_DK,
    /* characters & JRPG sprites */
    P_INK, P_WHITE, P_CREAM, P_SKIN, P_SKIN_DK,
    P_HAIR, P_HAIR_HI, P_RED, P_RED_DK,
    P_BLUE, P_BLUE_DK, P_TEAL, P_TEAL_HI,
    /* atmospheric sky & warm accents */
    P_SKY_TOP, P_SKY_MID, P_SKY_WARM, P_ROOF, P_ROOF_DK,
    /* UI & HUD */
    P_GREY, P_DGREY, P_NIGHT, P_PANEL, P_PANEL_HI, P_PANEL_EDGE,
    P_GOLD, P_GOLD_DK, P_HP, P_HP_MID, P_HP_LOW, P_XP, P_CRYSTAL,
    P_COUNT
};

_Static_assert(P_COUNT == 82, "Base palette count must match mv_art_palette[0..81]!");

/* Full 256-entry RGB565 LUT: Base (0..81) + 174 Studio Anime Pixel-Art Colors (82..255) */
extern uint16_t gfx_palette[256];

static inline int gfx_maxi(int a, int b) { return a > b ? a : b; }
static inline int gfx_mini(int a, int b) { return a < b ? a : b; }
static inline float gfx_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline uint8_t hd2d_shade(uint8_t c)
{
    return (c > 0 && c < P_COUNT) ? (uint8_t)(c + P_SHADE_OFF) : c;
}

static inline uint8_t hd2d_warm(uint8_t c)
{
    return (c > 0 && c < P_COUNT) ? (uint8_t)(c + P_WARM_OFF) : c;
}

extern uint8_t gfx_xa[LH], gfx_xb[LH];

void gfx_init(void);
void gfx_clip(bool on);

static inline uint8_t *gfx_row(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }
void pset(const band_t *B, int x, int y, uint8_t c);
void hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void fill_oval(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c);
void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge);
void draw_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge, uint8_t hi);
void draw_manga_card(const band_t *B, int x, int y, int w, int h, uint8_t accent);
void draw_bar(const band_t *B, int x, int y, int w, int h, float frac, uint8_t c, uint8_t bg);
void blit_img(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip, uint8_t tint);
void blit_img_half(const band_t *B, const uint8_t *img, int w, int h, int x, int y, bool flip, uint8_t tint);
void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c);
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
void draw_text_outline(const band_t *B, const char *t, int x, int y, uint8_t c, uint8_t out_c, int scale);
void draw_label_outline(const band_t *B, const char *t, int y, uint8_t c, uint8_t out_c, int scale);
int  text_width(const char *t, int scale);
void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
void ring_draw(const band_t *B, const uint8_t *seg_col);
int  ring_seg(float ang);
