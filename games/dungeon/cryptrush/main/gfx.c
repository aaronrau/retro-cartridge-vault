// Crypt Rush dark gothic arcade dungeon palette (native RGB565; screen.c swaps once for CO5300 QSPI).
#include "gfx.h"

#include <stdlib.h>
#include <string.h>

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BLACK]    = RGB565(  0,   0,   0),
    [P_INK]      = RGB565(  6,   7,  12),
    [P_VOID]     = RGB565(  8,  10,  16),

    /* Floor 1: Dark Gothic Cobalt-Slate Crypt */
    [P_STONE_DK] = RGB565( 11,  13,  21),
    [P_STONE]    = RGB565( 18,  21,  34),
    [P_STONE_LT] = RGB565( 30,  36,  54),
    [P_WALL_DK]  = RGB565( 15,  22,  46),
    [P_WALL]     = RGB565( 32,  50, 102),
    [P_WALL_LT]  = RGB565( 68, 102, 174),

    /* Floor 2: Dark Moss & Aged Bronze-Sandstone Catacomb */
    [P_MOSS_DK]  = RGB565(  9,  16,  12),
    [P_MOSS]     = RGB565( 15,  26,  20),
    [P_MOSS_LT]  = RGB565( 68, 206,  82),
    [P_SAND_DK]  = RGB565( 48,  28,  10),
    [P_SAND]     = RGB565(106,  66,  18),
    [P_SAND_LT]  = RGB565(172, 118,  40),

    /* Floor 3: Black Basalt & Deep Crimson-Iron Foundry */
    [P_LAVA_DK]  = RGB565( 16,   8,  10),
    [P_LAVA]     = RGB565(228,  74,  20),
    [P_LAVA_LT]  = RGB565(255, 192,  48),
    [P_BRICK_DK] = RGB565( 54,  10,  14),
    [P_BRICK]    = RGB565(118,  24,  32),
    [P_BRICK_LT] = RGB565(186,  56,  62),

    /* Floor 4: Midnight Obsidian & Dark Arcane Teal Citadel */
    [P_OBSID_DK] = RGB565( 10,   8,  20),
    [P_OBSID]    = RGB565( 18,  14,  34),
    [P_OBSID_LT] = RGB565( 48, 152, 174),
    [P_CITE_DK]  = RGB565( 10,  40,  54),
    [P_CITE]     = RGB565( 18,  84, 106),

    /* Crisp High-Contrast Arcade Heroes, Monsters, Treasure & UI */
    [P_WHITE]    = RGB565(255, 255, 255),
    [P_CREAM]    = RGB565(242, 232, 204),
    [P_SILVER]   = RGB565(198, 208, 224),
    [P_GREY]     = RGB565(128, 140, 160),
    [P_DGREY]    = RGB565( 56,  62,  78),
    [P_GOLD]     = RGB565(255, 206,  34),
    [P_GOLD_DK]  = RGB565(168, 110,  18),
    [P_RED]      = RGB565(234,  44,  54),
    [P_RED_DK]   = RGB565(132,  18,  26),
    [P_BLUE]     = RGB565( 40, 118, 244),
    [P_BLUE_DK]  = RGB565( 20,  58, 138),
    [P_CYAN]     = RGB565( 52, 224, 246),
    [P_TEAL]     = RGB565( 26, 184, 156),
    [P_TEAL_DK]  = RGB565( 12,  94,  82),
    [P_GREEN]    = RGB565( 38, 198,  68),
    [P_GREEN_DK] = RGB565( 18, 104,  36),
    [P_PURPLE]   = RGB565(166,  68, 242),
    [P_PURPLE_DK]= RGB565( 78,  24, 126),
    [P_ORANGE]   = RGB565(246, 132,  24),
    [P_BROWN]    = RGB565(146,  80,  32),
    [P_BROWN_DK] = RGB565( 76,  40,  14),
    [P_SKIN]     = RGB565(244, 192, 146),
    [P_SKIN_DK]  = RGB565(192, 132,  90),
    [P_PINK]     = RGB565(244,  96, 170),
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
