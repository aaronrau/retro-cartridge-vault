// Retro Cartridge Library 8-bit palette and pixel drawing helpers (155x155 logical AMOLED).
#pragma once

#include <stdint.h>
#include "lib.h"

enum {
    P_BLACK = 0,
    P_BG,
    P_BG2,
    P_PANEL,
    P_PANEL_HI,
    P_PANEL_EDGE,
    P_INK,
    P_WHITE,
    P_CREAM,
    P_GREY,
    P_DGREY,
    P_GOLD,
    P_GOLD_DK,
    P_GREEN,
    P_GREEN_DK,
    P_CYAN,
    P_CYAN_DK,
    P_RED,
    P_RED_DK,
    P_BLUE,
    P_BLUE_DK,
    P_PURPLE,
    P_PURPLE_DK,
    P_ORANGE,
    P_ORANGE_DK,
    P_TEAL,
    P_TEAL_DK,
    P_PIN_GOLD,
    P_PIN_DK,
    P_LABEL_BG,
    P_LABEL_LN,
    P_COUNT
};

extern uint16_t gfx_palette[P_COUNT];

void gfx_init(void);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col);
int  text_width(const char *s, int scale);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t col, int scale);
void draw_label(const band_t *B, const char *s, int y, uint8_t col, int scale);
int  tiny_text_width(const char *s);
void draw_tiny_text(const band_t *B, const char *s, int x, int y, uint8_t col);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t edge);
void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t edge, const char *txt, uint8_t tc);
