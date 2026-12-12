// 8-bit drawing for Ring Road's 155 x 155 logical screen (3x on the 466 px panel), shared by the
// board renderer (screen.c) and the PC simulator. Everything draws into a band of TILE rows of
// palette indices and is clipped to the round view (radius VIEW_R) unless clipping is off; the
// rim outside it (radius 73-76) is the radar ring.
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

/* Palette. Car bodies come in pairs: colour, then its shade. Building styles in fours:
 * roof, roof edge, lit wall, dark wall. */
enum {
    P_BG,
    /* ground */
    P_ROAD, P_ROAD_DK, P_LINE, P_LINE_W, P_WALK, P_WALK_DK, P_CURB, P_GRASS, P_GRASS_DK, P_GRASS_HI,
    P_TREE, P_TREE_DK, P_TREE_HI, P_WATER, P_WATER_HI, P_WATER_DK, P_SAND, P_SAND_DK, P_DOCK, P_DOCK_DK,
    P_LOT, P_LOT_LINE, P_PLAZA, P_PLAZA_DK, P_RAIL, P_PAD, P_PAD_HI, P_SHADOW,
    /* buildings: 8 styles x 4 */
    P_BLD,
    P_BLD_END = P_BLD + 8 * 4,
    P_WIN_ON = P_BLD_END, P_WIN_OFF, P_WIN_WARM,
    /* cars: 9 bodies x 2 */
    P_CAR,
    P_CAR_END = P_CAR + 9 * 2,
    P_GLASS = P_CAR_END, P_GLASS_HI, P_TIRE, P_HEADL, P_TAILL, P_SIREN_R, P_SIREN_B, P_SIREN_OFF,
    /* people */
    P_SKIN1, P_SKIN2, P_SKIN3, P_HAIR, P_HAIR2,
    /* effects */
    P_FIRE, P_FIRE_HI, P_SMOKE, P_SMOKE_HI, P_SPARK, P_FLASH,
    /* HUD */
    P_WHITE, P_GREY, P_DARK, P_CASH, P_HEAT_R, P_HEAT_B, P_HEAT_OFF, P_TARGET, P_TARGET_DK, P_JOB_G, P_JOB_Y,
    P_JOB_R, P_PAINT, P_HOME, P_PANEL, P_PANEL_HI, P_GOLD, P_GOLD_DK,
    /* map */
    P_MAP_LAND, P_MAP_ROAD, P_MAP_BLD, P_MAP_PARK, P_MAP_WATER,
    P_COUNT
};
extern const uint16_t gfx_palette[P_COUNT];   /* RGB565 */

/* car body colours: index into P_CAR pairs */
enum { CC_RED, CC_BLUE, CC_YELLOW, CC_GREEN, CC_WHITE, CC_BLACK, CC_ORANGE, CC_PURPLE, CC_TEAL, CC_COUNT };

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
void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c);
/** 5x7 text; scale 1 or 2. */
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
int text_width(const char *t, int scale);
/** Centred text with a 1 px black shadow. */
void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
/** Rim ring: seg_col[s] = colour of segment s (0 = off), clockwise from 12 o'clock. */
void ring_draw(const band_t *B, const uint8_t *seg_col);
/** Segment index for a direction (radians, screen axes: 0 = right, y down). */
int ring_seg(float ang);
