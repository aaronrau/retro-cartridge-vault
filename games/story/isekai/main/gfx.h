// Hero Story: 256-color pixel-art anime palette & comic drawing primitives (155x155 AMOLED).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "art_data.h"
#include "game.h"

enum {
    P_BLACK = 0,
    P_INK,          /* Deep manga ink outline */
    P_WHITE,        /* Pure manga highlight / sparkle */
    P_CREAM,        /* Warm anime paper / speech bubble */
    P_SILVER,
    P_GREY,
    P_DGREY,

    /* Vivid Anime Sky & Sunset */
    P_SKY_TOP,
    P_SKY_MID,
    P_SKY_LO,
    P_SUNSET_HI,
    P_SUNSET_LO,
    P_NIGHT_HI,
    P_NIGHT_LO,

    /* Fantasy Meadow, Clouds, Lava & Castle */
    P_GRASS_HI,
    P_GRASS,
    P_GRASS_DK,
    P_WOOD_LT,
    P_WOOD,
    P_WOOD_DK,
    P_STONE_LT,
    P_STONE,
    P_STONE_DK,
    P_CASTLE_HI,
    P_CASTLE,
    P_CASTLE_DK,

    /* Expressive Anime Characters */
    P_SKIN_HI,
    P_SKIN,
    P_SKIN_DK,
    P_HAIR_HI,
    P_HAIR,
    P_LUMI_HI,
    P_LUMI,
    P_LUMI_DK,
    P_BLUSH,
    P_PINK,
    P_PINK_DK,

    /* Bold Comic Action Colors */
    P_RED_HI,
    P_RED,
    P_RED_DK,
    P_ORANGE_HI,
    P_ORANGE,
    P_GOLD_HI,
    P_GOLD,
    P_GOLD_DK,
    P_GREEN_HI,
    P_GREEN,
    P_GREEN_DK,
    P_CYAN_HI,
    P_CYAN,
    P_CYAN_DK,
    P_BLUE_HI,
    P_BLUE,
    P_BLUE_DK,
    P_PURPLE_HI,
    P_PURPLE,
    P_PURPLE_DK,
    P_BROWN_HI,
    P_BROWN,
    P_BROWN_DK,

    /* Extra Anime Effects (60..63) */
    P_SAKURA_LT,
    P_SAKURA,
    P_SHADE,
    P_FLASH,

    P_CORE_COUNT = 64,
    P_COUNT      = ART_PAL_COUNT
};

#define gfx_palette art_palette

void gfx_init_palette(void);
void put_px(const band_t *B, int x, int y, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border);
void draw_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border, uint8_t hi);
void draw_manga_bubble(const band_t *B, int x, int y, int w, int h, uint8_t accent);
void draw_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_ring(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c);
void draw_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c);
void draw_arc_rim(const band_t *B, float frac, uint8_t col);
void draw_speedlines(const band_t *B, float phase, uint8_t col, int density);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale);
void draw_text_outline(const band_t *B, const char *s, int x, int y, uint8_t c, uint8_t out_c, int scale);
void draw_text_bold_outline(const band_t *B, const char *s, int x, int y, uint8_t c, uint8_t hi_c, uint8_t out_c, int scale);
int  text_width(const char *s, int scale);
void draw_text_center(const band_t *B, const char *s, int y, uint8_t c, int scale);
