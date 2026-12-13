// Warp Drift 8-bit deep-space AMOLED palette (native RGB565; screen.c swaps once for CO5300 QSPI).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "pixfont.h"

#define LW      155
#define LH      155
#define LWP     160
#define LC      77
#define VIEW_R  74
#define TILE    8

typedef struct {
    uint8_t *px;
    int      y0, y1;
} band_t;

enum {
    P_BLACK = 0,    /* pitch-black AMOLED deep space */
    P_SPACE,        /* dark cosmos navy */
    P_NEBULA_DK,    /* subtle deep-space nebula cloud */
    P_NEBULA,       /* violet-blue nebula tint */
    P_PANEL,        /* sleek cockpit dark panel */
    P_PANEL_EDGE,   /* metallic HUD border */
    P_WHITE,        /* crisp starlight / hull gleam */
    P_SILVER,       /* bright titanium hull */
    P_GREY,         /* asteroid rock mid */
    P_DGREY,        /* asteroid shadow / dark metal */
    P_ROCK_LT,      /* asteroid sunlit ridge */
    P_GOLD,         /* scrap / solar flame / legendary */
    P_GOLD_DK,      /* bronze / gas-giant band */
    P_ORANGE,       /* plasma thrust / lava planet */
    P_RED,          /* enemy laser / hull danger / armada */
    P_RED_DK,       /* crimson shadow */
    P_CYAN,         /* FTL shield bubbles / vanguard */
    P_CYAN_DK,      /* deep shield glow */
    P_BLUE,         /* starship wing / terran ocean */
    P_BLUE_DK,      /* deep cobalt orbit */
    P_GREEN,        /* aegis / repair / safe beacon */
    P_GREEN_DK,     /* dark emerald */
    P_PURPLE,       /* spectre stealth / warp beacon */
    P_PURPLE_DK,    /* dark void violet */
    P_PINK,         /* plasma beam / overload spark */
    P_BROWN,        /* bronze asteroid ore */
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
void draw_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c);
int  text_width(const char *s, int scale);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale);
void draw_label(const band_t *B, const char *s, int y, uint8_t c, int scale);
void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border, const char *txt, uint8_t tc);
