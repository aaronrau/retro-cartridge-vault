// Warp Drift deep-space native RGB565 palette & vector/pixel drawing primitives.
#include "gfx.h"

#include <stdlib.h>
#include <string.h>

/* Native host RGB565 — screen.c byte-swaps ONCE into s_lut[] for CO5300 QSPI! */
#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BLACK]      = RGB565(  0,   0,   0),
    [P_SPACE]      = RGB565(  5,   7,  16),
    [P_NEBULA_DK]  = RGB565( 16,  10,  34),
    [P_NEBULA]     = RGB565( 34,  20,  68),
    [P_PANEL]      = RGB565( 10,  14,  26),
    [P_PANEL_EDGE] = RGB565( 48,  72, 118),
    [P_WHITE]      = RGB565(255, 255, 255),
    [P_SILVER]     = RGB565(202, 214, 232),
    [P_GREY]       = RGB565(120, 130, 148),
    [P_DGREY]      = RGB565( 54,  60,  76),
    [P_ROCK_LT]    = RGB565(168, 162, 152),
    [P_GOLD]       = RGB565(255, 212,  42),
    [P_GOLD_DK]    = RGB565(172, 114,  20),
    [P_ORANGE]     = RGB565(250, 122,  24),
    [P_RED]        = RGB565(242,  48,  60),
    [P_RED_DK]     = RGB565(132,  18,  28),
    [P_CYAN]       = RGB565( 48, 228, 250),
    [P_CYAN_DK]    = RGB565( 16,  94, 128),
    [P_BLUE]       = RGB565( 46, 128, 250),
    [P_BLUE_DK]    = RGB565( 18,  48, 122),
    [P_GREEN]      = RGB565( 44, 218,  92),
    [P_GREEN_DK]   = RGB565( 16,  98,  44),
    [P_PURPLE]     = RGB565(178,  84, 252),
    [P_PURPLE_DK]  = RGB565( 78,  26, 134),
    [P_PINK]       = RGB565(252,  96, 186),
    [P_BROWN]      = RGB565(138,  84,  42),
};

void gfx_init_palette(void) {}

void put_px(const band_t *B, int x, int y, uint8_t c)
{
    if (x < 0 || x >= LW || y < B->y0 || y >= B->y1) return;
    B->px[(y - B->y0) * LWP + x] = c;
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > LW ? LW : x + w;
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = y + h > B->y1 ? B->y1 : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
        memset(B->px + (yy - B->y0) * LWP + x0, c, (size_t)(x1 - x0));
    }
}

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border)
{
    if (w <= 0 || h <= 0) return;
    fill_rect(B, x, y, w, h, fill);
    fill_rect(B, x, y, w, 1, border);
    fill_rect(B, x, y + h - 1, w, 1, border);
    fill_rect(B, x, y, 1, h, border);
    fill_rect(B, x + w - 1, y, 1, h, border);
}

void draw_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r <= 0) { put_px(B, cx, cy, c); return; }
    int y0 = cy - r < B->y0 ? B->y0 : cy - r;
    int y1 = cy + r + 1 > B->y1 ? B->y1 : cy + r + 1;
    int r2 = r * r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int rem = r2 - dy * dy;
        if (rem < 0) continue;
        int dx = 0;
        while ((dx + 1) * (dx + 1) <= rem) dx++;
        int x0 = cx - dx < 0 ? 0 : cx - dx;
        int x1 = cx + dx + 1 > LW ? LW : cx + dx + 1;
        if (x0 < x1) memset(B->px + (y - B->y0) * LWP + x0, c, (size_t)(x1 - x0));
    }
}

void draw_ring(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r <= 0) { put_px(B, cx, cy, c); return; }
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        put_px(B, cx + x, cy + y, c); put_px(B, cx + y, cy + x, c);
        put_px(B, cx - y, cy + x, c); put_px(B, cx - x, cy + y, c);
        put_px(B, cx - x, cy - y, c); put_px(B, cx - y, cy - x, c);
        put_px(B, cx + y, cy - x, c); put_px(B, cx + x, cy - y, c);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

void draw_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int i = 0; i < 240; i++) {
        put_px(B, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void draw_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c)
{
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (maxy < B->y0 || miny >= B->y1) return;
    /* Sort vertices by y */
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 > y2) { int t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    int ys = y0 < B->y0 ? B->y0 : y0;
    int ye = y2 >= B->y1 ? B->y1 - 1 : y2;
    for (int y = ys; y <= ye; y++) {
        float a0 = (y2 != y0) ? (float)(y - y0) / (float)(y2 - y0) : 0.0f;
        int xa = x0 + (int)((x2 - x0) * a0);
        int xb;
        if (y < y1) {
            float a1 = (y1 != y0) ? (float)(y - y0) / (float)(y1 - y0) : 0.0f;
            xb = x0 + (int)((x1 - x0) * a1);
        } else {
            float a2 = (y2 != y1) ? (float)(y - y1) / (float)(y2 - y1) : 0.0f;
            xb = x1 + (int)((x2 - x1) * a2);
        }
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        fill_rect(B, xa, y, xb - xa + 1, 1, c);
    }
}

int text_width(const char *s, int scale)
{
    if (!s || !s[0] || scale <= 0) return 0;
    int len = (int)strlen(s);
    return len * PIXFONT_ADV * scale - scale;
}

void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale)
{
    if (!s || scale <= 0) return;
    if (y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *s; s++, x += PIXFONT_ADV * scale) {
        int ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            int py = y + r * scale;
            if (py + scale <= B->y0 || py >= B->y1) continue;
            for (int col = 0; col < PIXFONT_W; col++) {
                if (bits & (1u << (4 - col))) {
                    if (scale == 1) put_px(B, x + col, py, c);
                    else fill_rect(B, x + col * scale, py, scale, scale, c);
                }
            }
        }
    }
}

void draw_label(const band_t *B, const char *s, int y, uint8_t c, int scale)
{
    int w = text_width(s, scale);
    draw_text(B, s, LC - w / 2, y, c, scale);
}

void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border, const char *txt, uint8_t tc)
{
    draw_box(B, x, y, w, h, fill, border);
    if (txt && txt[0]) {
        int tw = text_width(txt, 1);
        draw_text(B, txt, x + (w - tw) / 2, y + (h - 7) / 2, tc, 1);
    }
}
