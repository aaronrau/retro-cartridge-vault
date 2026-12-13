// 8-bit drawing for Lamplight's 155 x 155 logical screen (3x on the 466 px panel), shared by the
// board renderer (screen.c) and the PC simulator. Everything draws into a band of TILE rows of
// palette indices and is clipped to the round view (radius VIEW_R) unless clipping is off; the
// rim outside it (radius 73-76) carries the marker toward the next goal.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LW     155          /* logical size: 155 * 3 = 465 of the 466 screen pixels */
#define LH     155
#define LWP    160          /* band row stride, a multiple of 16 bytes */
#define TILE   8            /* band height (and the renderer's dirty-tile size) */
#define LC     77           /* centre pixel */
#define VIEW_R 72           /* the world is drawn inside this circle */
#define NSEG   48           /* rim segments */

typedef struct {
    uint8_t *px;            /* LWP * TILE bytes */
    int y0, y1;             /* logical rows [y0, y1) */
} band_t;

/* Palette: ramps of three or four shades (highlight, base, shade, deep) that the pixel art in
 * art.c maps its letters onto; monsters come in palette swaps of the same drawing. */
enum {
    P_BG,
    P_INK, P_WHITE, P_LGREY, P_GREY, P_DGREY, P_SHADOW,
    P_GRASS_HI, P_GRASS, P_GRASS_DK, P_LEAF_HI, P_LEAF, P_LEAF_DK, P_MOSS,
    P_DIRT_HI, P_DIRT, P_DIRT_DK, P_WOOD_HI, P_WOOD, P_WOOD_DK,
    P_SAND_HI, P_SAND, P_SAND_DK,
    P_WATER_HI, P_WATER, P_WATER_DK, P_DEEP,
    P_STONE_HI, P_STONE, P_STONE_DK, P_STONE_DEEP,
    P_ICE_HI, P_ICE, P_ICE_DK,
    P_RED_HI, P_RED, P_RED_DK,
    P_FIRE_HI, P_FIRE, P_FIRE_DK,
    P_GOLD_HI, P_GOLD, P_GOLD_DK,
    P_BLUE_HI, P_BLUE, P_BLUE_DK,
    P_PURP_HI, P_PURP, P_PURP_DK,
    P_TEAL_HI, P_TEAL, P_TEAL_DK,
    P_PINK, P_PINK_DK,
    P_SKIN_HI, P_SKIN, P_SKIN_DK,
    P_HAIR_BR, P_HAIR_BK, P_HAIR_RD, P_HAIR_BL,
    P_FOG_HI, P_FOG, P_FOG_DK,
    P_LAVA_HI, P_LAVA,
    P_BONE, P_BONE_DK,
    /* the interface */
    P_PANEL, P_PANEL_HI, P_PANEL_EDGE, P_TEXT, P_TEXT_DIM, P_HP, P_HP_LOW, P_MP, P_ATB, P_ATB_FULL, P_SEL,
    P_HEAL, P_DMG, P_NIGHT, P_NIGHT_HI,
    P_WIN_TOP, P_WIN_BOT,
    P_COUNT
};
#define P_BANK_STRIDE 85
#define P_SHADE_OFF   85
#define P_WARM_OFF    170
_Static_assert(P_COUNT <= P_BANK_STRIDE, "Lamplight base palette must fit in 85 colors for 3 HD-2D banks");
extern uint16_t gfx_palette[256];             /* RGB565: Bank 0 base, Bank 1 cool shadow, Bank 2 warm glow */

static inline uint8_t px_base(uint8_t c)
{
    if (c >= P_WARM_OFF) return (uint8_t)(c - P_WARM_OFF);
    if (c >= P_SHADE_OFF) return (uint8_t)(c - P_SHADE_OFF);
    return c;
}
static inline uint8_t px_shade(uint8_t c)
{
    if (c == P_BG) return P_BG;
    if (c >= P_WARM_OFF) return (uint8_t)(c - P_WARM_OFF);
    if (c >= P_SHADE_OFF) return c;
    return (uint8_t)(c + P_SHADE_OFF);
}
static inline uint8_t px_warm(uint8_t c)
{
    if (c == P_BG) return P_BG;
    if (c >= P_WARM_OFF) return c;
    if (c >= P_SHADE_OFF) return (uint8_t)(c - P_SHADE_OFF);
    return (uint8_t)(c + P_WARM_OFF);
}

static inline int gfx_maxi(int a, int b) { return a > b ? a : b; }
static inline int gfx_mini(int a, int b) { return a < b ? a : b; }
static inline float gfx_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* the round view: row y covers columns [gfx_xa[y], gfx_xb[y]) */
extern uint8_t gfx_xa[LH], gfx_xb[LH];

void gfx_init(void);
/** Clip drawing to the round view (default on). */
void gfx_clip(bool on);

static inline uint8_t *gfx_row(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }
void pset(const band_t *B, int x, int y, uint8_t c);
void hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
/** Real-time translucent 2.5D cast ground shadow (shifts existing terrain pixels to Bank 1). */
void shade_ellipse(const band_t *B, int cx, int cy, int rx, int ry);
/** Real-time HD-2D golden warm light bloom (shifts existing pixels toward Bank 2 with dithered falloff). */
void warm_glow(const band_t *B, int cx, int cy, int r, bool soft);
/** Classic Final Fantasy royal-blue gradient beveled window (accent = 0 for default silver, else highlight). */
void draw_ff_window(const band_t *B, int x, int y, int w, int h, uint8_t accent);
/** Iconic compact Final Fantasy white gloved pointer arrow pointing right at (x, y). */
void draw_ff_cursor(const band_t *B, int x, int y);
void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c);
/** An 8-bit image (0 = see-through) at x, y; scale 1..3; flip mirrors it left to right. */
void blit_img(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip);
/** The same image in one colour (a flash, a shadow). */
void blit_img_tint(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip, uint8_t c);
/** 5x7 text; scale 1 or 2. */
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
int text_width(const char *t, int scale);
/** Centred text with a 1 px black shadow. */
void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
/** Rim ring: seg_col[s] = colour of segment s (0 = off), clockwise from 12 o'clock. */
void ring_draw(const band_t *B, const uint8_t *seg_col);
/** Segment index for a direction (radians, screen axes: 0 = right, y down). */
int ring_seg(float ang);
