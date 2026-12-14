// Night Heist palette & 8-bit band drawing primitives (155x155 circular AMOLED).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

enum {
    P_BLACK = 0,
    P_INK,
    P_NIGHT_BG,
    P_GRASS_DK,
    P_GRASS,
    P_PAVE_DK,
    P_PAVE,

    /* Interior floor materials */
    P_WOOD_DK,
    P_WOOD,
    P_WOOD_LT,
    P_TILE_DK,
    P_TILE,
    P_TILE_LT,
    P_RUG_DK,
    P_RUG,
    P_RUG_LT,
    P_CARP_DK,
    P_CARP,
    P_CARP_LT,
    P_SHADOW_FL,

    /* 4 Architectural 3D Isometric Wall Themes (Top Cap, Left Lit Face, Right Shaded Face) */
    P_HOME_TOP,
    P_HOME_L,
    P_HOME_R,
    P_MAN_TOP,
    P_MAN_L,
    P_MAN_R,
    P_MOD_TOP,
    P_MOD_L,
    P_MOD_R,
    P_VLT_TOP,
    P_VLT_L,
    P_VLT_R,

    /* Furniture, Safes, Beds & Security Props */
    P_FURN_DK,
    P_FURN,
    P_FURN_LT,
    P_SHEET,
    P_BLANKET,
    P_SAFE_DK,
    P_SAFE,
    P_SAFE_LT,

    /* Security Lasers, Cones, Stealth & Loot */
    P_LASER_DK,
    P_LASER,
    P_LASER_HI,
    P_CONE_Y,
    P_CONE_R,
    P_GOLD_DK,
    P_GOLD,
    P_GOLD_HI,
    P_EMERALD_DK,
    P_EMERALD,
    P_CYAN_DK,
    P_CYAN,
    P_RED_DK,
    P_RED,
    P_BLUE_DK,
    P_BLUE,
    P_PURPLE_DK,
    P_PURPLE,
    P_ORANGE,

    /* Characters & UI */
    P_SUIT_DK,
    P_SUIT,
    P_SUIT_HI,
    P_TEAL_DK,
    P_TEAL,
    P_SKIN_DK,
    P_SKIN,
    P_WHITE,
    P_CREAM,
    P_SILVER,
    P_GREY,
    P_DGREY,

    P_COUNT
};

extern const uint16_t gfx_palette[P_COUNT];

void gfx_init_palette(void);
void put_px(const band_t *B, int x, int y, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border);
void draw_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_ring(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c);
void draw_iso_diamond(const band_t *B, int cx, int cy, int hw, int hh, uint8_t fill, uint8_t edge);
void draw_iso_box(const band_t *B, int cx, int cy, int hw, int hh, int h,
                  uint8_t top_c, uint8_t left_c, uint8_t right_c, uint8_t edge_c);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale);
void draw_text_shadow(const band_t *B, const char *s, int x, int y, uint8_t c, int scale);
int  text_width(const char *s, int scale);
void draw_text_center(const band_t *B, const char *s, int y, uint8_t c, int scale);
