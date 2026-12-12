// 8-bit drawing primitives for Chomp's 155x155 logical screen, shared by the device renderer
// (ui.c) and the PC simulator (host/). Everything draws into a band of TILE rows; coordinates
// are logical pixel indices and everything is clipped to the band and to the jar (the round
// glass, radius JAR_R) unless clipping is switched off.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LW     155          /* logical size: 155 * 3 = 465 of the 466 screen pixels */
#define LH     155
#define LWP    160          /* band row stride, a multiple of 16 bytes */
#define TILE   8            /* tile size and band height */
#define LC     77           /* centre pixel */
#define JAR_R  72           /* inside of the glass */
#define NSEG   48           /* edge-ring segments */

typedef struct {
    uint8_t *px;            /* LWP * TILE bytes */
    int y0, y1;             /* logical rows [y0, y1) */
} band_t;

/* Palette indices. Body colours come in pairs: colour, then its shade. */
enum {
    C_BG, C_WHITE, C_EYE, C_RIM, C_SHINE, C_BLUSH,
    C_YEL, C_YEL_SH, C_RED, C_RED_SH, C_BLU, C_BLU_SH, C_PUR, C_PUR_SH, C_GRN, C_GRN_SH,
    C_PNK, C_PNK_SH, C_GRY, C_GRY_SH, C_LIME, C_LIME_SH,
    C_DOT, C_CYAN, C_CYAN_DK, C_GOLD, C_GOLD_DK, C_HEART, C_HEART_DK, C_ZZZ, C_ZZZ_DK,
    C_HEARD, C_SAY, C_KEVIN, C_BROWN, C_BROWN_DK, C_TAN, C_ORANGE, C_LEAF, C_LEAF_DK,
    C_ICE, C_LEMON, C_CREAM, C_FIZZ, C_PANEL, C_PANEL_HI, C_ICON, C_DIM, C_HAT, C_HAT_DK,
    C_EGG, C_EGG_SP, C_WATER, C_FLAME, C_STINK, C_FLY, C_DUST, C_SIGN, C_BAR_BG,
    C_COUNT
};
extern const uint16_t gfx_palette[C_COUNT];   /* RGB565 */

/* Body colours for the colour channel (index of the colour; shade = +1). */
enum { BODY_YELLOW = C_YEL, BODY_RED = C_RED, BODY_BLUE = C_BLU, BODY_PURPLE = C_PUR, BODY_GREEN = C_GRN,
       BODY_PINK = C_PNK, BODY_GREY = C_GRY, BODY_LIME = C_LIME };

static inline int gfx_maxi(int a, int b) { return a > b ? a : b; }
static inline int gfx_mini(int a, int b) { return a < b ? a : b; }
static inline float gfx_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void gfx_init(void);
/** Clip drawing to the jar (default on). */
void gfx_clip_jar(bool on);

void hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void fill_ellipse(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c);
void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c);   /* 1 px outline */
void thick_line(const band_t *B, float ax, float ay, float bx, float by, float rad, uint8_t c);
/** 1-bit sprite up to 16 wide: bit (w-1) = leftmost pixel. scale 1 or 2. */
void blit(const band_t *B, int x, int y, const uint16_t *rows, int w, int h, uint8_t c, int scale);
void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c);
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c);
int text_width(const char *t);
/** Ball lit from the upper left, as an ellipse rx x ry: body colour c, shade c + 1. */
void draw_ball(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c);

/** Edge ring: seg_col[s] = colour of segment s (0 = off), clockwise from 12 o'clock. */
void ring_draw(const band_t *B, const uint8_t *seg_col);
