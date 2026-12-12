// Retro Cartridge Library palette (authentic 16-bit console plastic colors + brass edge pins).
#include "gfx.h"
#include "lib.h"
#include "pixfont.h"
#include <string.h>

uint16_t gfx_palette[P_COUNT];

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void gfx_init(void)
{
    gfx_palette[P_BLACK]      = rgb565(0, 0, 0);
    gfx_palette[P_BG]         = rgb565(14, 17, 32);
    gfx_palette[P_BG2]        = rgb565(22, 27, 48);
    gfx_palette[P_PANEL]      = rgb565(28, 36, 62);
    gfx_palette[P_PANEL_HI]   = rgb565(46, 58, 96);
    gfx_palette[P_PANEL_EDGE] = rgb565(108, 128, 186);
    gfx_palette[P_INK]        = rgb565(12, 14, 24);
    gfx_palette[P_WHITE]      = rgb565(250, 250, 255);
    gfx_palette[P_CREAM]      = rgb565(242, 236, 214);
    gfx_palette[P_GREY]       = rgb565(152, 160, 182);
    gfx_palette[P_DGREY]      = rgb565(68, 74, 96);
    gfx_palette[P_GOLD]       = rgb565(255, 214, 62);
    gfx_palette[P_GOLD_DK]    = rgb565(184, 132, 18);
    gfx_palette[P_GREEN]      = rgb565(68, 224, 118);
    gfx_palette[P_GREEN_DK]   = rgb565(26, 126, 64);
    gfx_palette[P_CYAN]       = rgb565(64, 224, 236);
    gfx_palette[P_CYAN_DK]    = rgb565(22, 116, 138);
    gfx_palette[P_RED]        = rgb565(232, 62, 68);
    gfx_palette[P_RED_DK]     = rgb565(146, 26, 36);
    gfx_palette[P_BLUE]       = rgb565(58, 134, 242);
    gfx_palette[P_BLUE_DK]    = rgb565(26, 68, 152);
    gfx_palette[P_PURPLE]     = rgb565(156, 86, 236);
    gfx_palette[P_PURPLE_DK]  = rgb565(84, 38, 148);
    gfx_palette[P_ORANGE]     = rgb565(246, 134, 42);
    gfx_palette[P_ORANGE_DK]  = rgb565(166, 72, 16);
    gfx_palette[P_TEAL]       = rgb565(42, 198, 174);
    gfx_palette[P_TEAL_DK]    = rgb565(18, 108, 98);
    gfx_palette[P_PIN_GOLD]   = rgb565(236, 190, 74);
    gfx_palette[P_PIN_DK]     = rgb565(128, 92, 24);
    gfx_palette[P_LABEL_BG]   = rgb565(238, 234, 222);
    gfx_palette[P_LABEL_LN]   = rgb565(184, 180, 168);
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col)
{
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LW ? LW : (x + w);
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int ry = y0; ry < y1; ry++)
        memset(B->px + (ry - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
}

int text_width(const char *s, int scale)
{
    if (!s || !*s) return 0;
    int n = (int)strlen(s);
    return (n * PIXFONT_ADV - 1) * scale;
}

void draw_text(const band_t *B, const char *s, int x, int y, uint8_t col, int scale)
{
    if (!s) return;
    if (y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *s; s++, x += PIXFONT_ADV * scale) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            for (int c = 0; c < PIXFONT_W; c++) {
                if (bits & (1u << (4 - c)))
                    fill_rect(B, x + c * scale, y + r * scale, scale, scale, col);
            }
        }
    }
}

void draw_label(const band_t *B, const char *s, int y, uint8_t col, int scale)
{
    int w = text_width(s, scale);
    draw_text(B, s, LC - w / 2, y, col, scale);
}

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t edge)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    fill_rect(B, x, y, w, h, bg);
    fill_rect(B, x, y, w, 1, edge);
    fill_rect(B, x, y + h - 1, w, 1, edge);
    fill_rect(B, x, y, 1, h, edge);
    fill_rect(B, x + w - 1, y, 1, h, edge);
}

void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t edge, const char *txt, uint8_t tc)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    draw_box(B, x, y, w, h, bg, edge);
    if (txt && txt[0]) {
        int tw = text_width(txt, 1);
        draw_text(B, txt, x + (w - tw) / 2, y + (h - 7) / 2, tc, 1);
    }
}
