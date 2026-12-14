// 8-bit drawing for Mini GP's 155 x 155 logical screen (3x on the 466 px AMOLED panel), shared by
// the board band renderer (screen.c) and the PC simulator. Draws into a band of TILE rows clipped
// to the round view (radius VIEW_R), plus a 48-segment outer LED rim ring.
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

typedef struct {
    uint8_t *px;
    int y0, y1;
} band_t;

enum {
    P_BG,
    /* roads & surfaces */
    P_ROAD, P_ROAD_DK, P_LINE_W, P_LINE_Y,
    P_CURB_R, P_CURB_W,
    P_DIRT, P_DIRT_DK, P_SAND, P_SAND_DK, P_MUD, P_MUD_DK,
    P_GRASS, P_GRASS_DK, P_GRASS_HI,
    P_SNOW, P_SNOW_DK, P_ICE, P_ICE_HI,
    P_NEON_RD, P_NEON_DK, P_NEON_C, P_NEON_M,
    P_WATER, P_WATER_HI, P_WATER_DK,
    P_ROCK, P_ROCK_HI, P_ROCK_DK,
    P_PINE, P_PINE_DK, P_PINE_HI,
    P_WOOD, P_WOOD_DK,
    P_BOOST, P_BOOST_HI,
    P_OIL, P_OIL_HI,
    P_SHADOW,
    /* karts: 6 vibrant bodies x 2 (main, shade) */
    P_KART,
    P_KART_END = P_KART + 6 * 2,
    P_TIRE = P_KART_END, P_HELMET, P_VISOR, P_WHEEL_HI,
    /* items & FX */
    P_FIRE, P_FIRE_HI, P_SMOKE, P_SMOKE_HI,
    P_SPARK_B, P_SPARK_G, P_SPARK_W,
    P_ITEM_BG, P_ITEM_HI, P_ZAP,
    /* UI & HUD */
    P_WHITE, P_GREY, P_DGREY, P_DARK,
    P_PANEL, P_PANEL_HI, P_PANEL_EDGE,
    P_GOLD, P_GOLD_DK, P_SILVER, P_BRONZE,
    P_GREEN, P_RED, P_CYAN, P_CYAN_DK, P_MAGENTA,
    P_COUNT
};
extern const uint16_t mg_art_palette[256];
#define gfx_palette mg_art_palette

/* Kart palette indices (into P_KART pairs) */
enum { KC_RED, KC_CYAN, KC_ORANGE, KC_PURPLE, KC_YELLOW, KC_GREEN, KC_COUNT };

static inline int gfx_maxi(int a, int b) { return a > b ? a : b; }
static inline int gfx_mini(int a, int b) { return a < b ? a : b; }
static inline float gfx_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

extern uint8_t gfx_xa[LH], gfx_xb[LH];

void gfx_init(void);
void gfx_clip(bool on);

static inline uint8_t *gfx_row(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }
void pset(const band_t *B, int x, int y, uint8_t c);
void hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge);
void draw_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t hi, uint8_t edge);
void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c);
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
void draw_text_outline(const band_t *B, const char *t, int x, int y, uint8_t c, uint8_t out, int scale);
int text_width(const char *t, int scale);
void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
void draw_label_outline(const band_t *B, const char *t, int y, uint8_t c, uint8_t out, int scale);
void ring_draw(const band_t *B, const uint8_t *seg_col);
int ring_seg(float ang);
