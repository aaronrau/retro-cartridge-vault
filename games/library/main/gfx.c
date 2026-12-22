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

/* Crisp 3x5 micro-pixel font (5x5 for '%') for compact bottom OS version + battery readout */
static int tiny_glyph(char ch, uint8_t rows[5])
{
    static const uint8_t DIG[10][5] = {
        {7, 5, 5, 5, 7}, /* 0 */
        {2, 6, 2, 2, 7}, /* 1 */
        {7, 1, 7, 4, 7}, /* 2 */
        {7, 1, 7, 1, 7}, /* 3 */
        {5, 5, 7, 1, 1}, /* 4 */
        {7, 4, 7, 1, 7}, /* 5 */
        {7, 4, 7, 5, 7}, /* 6 */
        {7, 1, 1, 2, 2}, /* 7 */
        {7, 5, 7, 5, 7}, /* 8 */
        {7, 5, 7, 1, 7}, /* 9 */
    };
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch >= '0' && ch <= '9') { memcpy(rows, DIG[ch - '0'], 5); return 3; }
    switch (ch) {
    case 'A': { static const uint8_t g[5] = {2, 5, 7, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'B': { static const uint8_t g[5] = {6, 5, 6, 5, 6}; memcpy(rows, g, 5); return 3; }
    case 'C': { static const uint8_t g[5] = {7, 4, 4, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'D': { static const uint8_t g[5] = {6, 5, 5, 5, 6}; memcpy(rows, g, 5); return 3; }
    case 'E': { static const uint8_t g[5] = {7, 4, 6, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'F': { static const uint8_t g[5] = {7, 4, 6, 4, 4}; memcpy(rows, g, 5); return 3; }
    case 'G': { static const uint8_t g[5] = {7, 4, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'H': { static const uint8_t g[5] = {5, 5, 7, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'I': { static const uint8_t g[5] = {7, 2, 2, 2, 7}; memcpy(rows, g, 5); return 3; }
    case 'K': { static const uint8_t g[5] = {5, 5, 6, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'L': { static const uint8_t g[5] = {4, 4, 4, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'M': { static const uint8_t g[5] = {0x11, 0x1B, 0x15, 0x11, 0x11}; memcpy(rows, g, 5); return 5; }
    case 'N': { static const uint8_t g[5] = {0x09, 0x0D, 0x0B, 0x09, 0x09}; memcpy(rows, g, 5); return 4; }
    case 'O': { static const uint8_t g[5] = {7, 5, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'P': { static const uint8_t g[5] = {6, 5, 6, 4, 4}; memcpy(rows, g, 5); return 3; }
    case 'R': { static const uint8_t g[5] = {6, 5, 6, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'S': { static const uint8_t g[5] = {7, 4, 7, 1, 7}; memcpy(rows, g, 5); return 3; }
    case 'T': { static const uint8_t g[5] = {7, 2, 2, 2, 2}; memcpy(rows, g, 5); return 3; }
    case 'U': { static const uint8_t g[5] = {5, 5, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'V': { static const uint8_t g[5] = {5, 5, 5, 5, 2}; memcpy(rows, g, 5); return 3; }
    case 'W': { static const uint8_t g[5] = {0x11, 0x11, 0x15, 0x1B, 0x11}; memcpy(rows, g, 5); return 5; }
    case 'X': { static const uint8_t g[5] = {5, 5, 2, 5, 5}; memcpy(rows, g, 5); return 3; }
    case '/': { static const uint8_t g[5] = {1, 1, 2, 4, 4}; memcpy(rows, g, 5); return 3; }
    case '*': { static const uint8_t g[5] = {0, 5, 2, 5, 0}; memcpy(rows, g, 5); return 3; }
    case ':': { static const uint8_t g[5] = {0, 1, 0, 1, 0}; memcpy(rows, g, 5); return 1; }
    case '.': { static const uint8_t g[5] = {0, 0, 0, 0, 1}; memcpy(rows, g, 5); return 1; }
    case '-': { static const uint8_t g[5] = {0, 0, 7, 0, 0}; memcpy(rows, g, 5); return 3; }
    case '%': { static const uint8_t g[5] = {0x11, 0x02, 0x04, 0x08, 0x11}; memcpy(rows, g, 5); return 5; }
    case ' ': { memset(rows, 0, 5); return 2; }
    default:  { static const uint8_t g[5] = {7, 1, 2, 0, 2}; memcpy(rows, g, 5); return 3; }
    }
}

int tiny_text_width(const char *s)
{
    if (!s || !*s) return 0;
    uint8_t rows[5];
    int w = 0;
    for (; *s; s++) {
        w += tiny_glyph(*s, rows);
        if (s[1]) w += 1;
    }
    return w;
}

void draw_tiny_text(const band_t *B, const char *s, int x, int y, uint8_t col)
{
    if (!s || y >= B->y1 || y + 5 <= B->y0) return;
    uint8_t rows[5];
    for (; *s; s++) {
        int gw = tiny_glyph(*s, rows);
        for (int r = 0; r < 5; r++) {
            uint8_t bits = rows[r];
            if (!bits) continue;
            for (int c = 0; c < gw; c++) {
                if (bits & (1u << (gw - 1 - c)))
                    fill_rect(B, x + c, y + r, 1, 1, col);
            }
        }
        x += gw + 1;
    }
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
