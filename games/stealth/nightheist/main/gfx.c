// Night Heist palette (native RGB565; screen.c swaps once for CO5300) & isometric 3D drawing primitives.
#include "gfx.h"

#include <stdlib.h>
#include <string.h>
#include "pixfont.h"

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BLACK]      = RGB565(  0,   0,   0),
    [P_INK]        = RGB565( 10,  12,  22),
    [P_NIGHT_BG]   = RGB565( 12,  18,  34),
    [P_GRASS_DK]   = RGB565( 16,  38,  28),
    [P_GRASS]      = RGB565( 26,  60,  42),
    [P_PAVE_DK]    = RGB565( 38,  46,  62),
    [P_PAVE]       = RGB565( 58,  70,  90),

    /* Warm interior floors */
    [P_WOOD_DK]    = RGB565( 96,  60,  32),
    [P_WOOD]       = RGB565(142,  92,  48),
    [P_WOOD_LT]    = RGB565(184, 126,  72),
    [P_TILE_DK]    = RGB565( 62,  76,  92),
    [P_TILE]       = RGB565( 96, 118, 138),
    [P_TILE_LT]    = RGB565(144, 168, 190),
    [P_RUG_DK]     = RGB565(108,  30,  46),
    [P_RUG]        = RGB565(168,  46,  68),
    [P_RUG_LT]     = RGB565(220,  78, 102),
    [P_CARP_DK]    = RGB565( 28,  58,  86),
    [P_CARP]       = RGB565( 46,  94, 134),
    [P_CARP_LT]    = RGB565( 78, 138, 182),
    [P_SHADOW_FL]  = RGB565( 20,  26,  44),

    /* 4 Architectural 3D Isometric Wall Themes */
    [P_HOME_TOP]   = RGB565(228, 214, 182),
    [P_HOME_L]     = RGB565(188, 166, 132),
    [P_HOME_R]     = RGB565(126, 108,  84),
    [P_MAN_TOP]    = RGB565(234, 208, 186),
    [P_MAN_L]      = RGB565(194, 156, 126),
    [P_MAN_R]      = RGB565(132,  98,  76),
    [P_MOD_TOP]    = RGB565(172, 190, 210),
    [P_MOD_L]      = RGB565(102, 126, 154),
    [P_MOD_R]      = RGB565( 62,  82, 106),
    [P_VLT_TOP]    = RGB565(184, 198, 212),
    [P_VLT_L]      = RGB565( 92, 106, 124),
    [P_VLT_R]      = RGB565( 50,  60,  74),

    /* Furniture, Safes & Beds */
    [P_FURN_DK]    = RGB565( 74,  40,  18),
    [P_FURN]       = RGB565(124,  68,  32),
    [P_FURN_LT]    = RGB565(174, 104,  54),
    [P_SHEET]      = RGB565(226, 234, 244),
    [P_BLANKET]    = RGB565( 54, 136, 178),
    [P_SAFE_DK]    = RGB565( 54,  62,  76),
    [P_SAFE]       = RGB565( 96, 110, 128),
    [P_SAFE_LT]    = RGB565(154, 170, 190),

    /* Security, Stealth & Treasure */
    [P_LASER_DK]   = RGB565(146,  16,  32),
    [P_LASER]      = RGB565(250,  42,  64),
    [P_LASER_HI]   = RGB565(255, 196, 204),
    [P_CONE_Y]     = RGB565(242, 210,  72),
    [P_CONE_R]     = RGB565(244,  64,  68),
    [P_GOLD_DK]    = RGB565(176, 118,  20),
    [P_GOLD]       = RGB565(255, 208,  42),
    [P_GOLD_HI]    = RGB565(255, 248, 186),
    [P_EMERALD_DK] = RGB565( 18, 122,  68),
    [P_EMERALD]    = RGB565( 46, 224, 118),
    [P_CYAN_DK]    = RGB565( 18, 116, 148),
    [P_CYAN]       = RGB565( 56, 226, 250),
    [P_RED_DK]     = RGB565(142,  24,  34),
    [P_RED]        = RGB565(240,  52,  62),
    [P_BLUE_DK]    = RGB565( 18,  42,  82),
    [P_BLUE]       = RGB565( 46, 118, 232),
    [P_PURPLE_DK]  = RGB565( 74,  30, 118),
    [P_PURPLE]     = RGB565(164,  82, 242),
    [P_ORANGE]     = RGB565(246, 138,  34),

    /* Characters & UI */
    [P_SUIT_DK]    = RGB565( 26,  30,  44),
    [P_SUIT]       = RGB565( 46,  54,  76),
    [P_SUIT_HI]    = RGB565( 96, 108, 134),
    [P_TEAL_DK]    = RGB565( 16,  94,  92),
    [P_TEAL]       = RGB565( 36, 194, 178),
    [P_SKIN_DK]    = RGB565(192, 134,  92),
    [P_SKIN]       = RGB565(244, 196, 150),
    [P_WHITE]      = RGB565(255, 255, 255),
    [P_CREAM]      = RGB565(244, 234, 208),
    [P_SILVER]     = RGB565(198, 210, 226),
    [P_GREY]       = RGB565(126, 140, 160),
    [P_DGREY]      = RGB565( 54,  62,  78),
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
    for (int yy = y0; yy < y1; yy++)
        memset(B->px + (yy - B->y0) * LWP + x0, c, (size_t)(x1 - x0));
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
    int x = r, y = 0, err = 1 - x;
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
    for (;;) {
        put_px(B, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Filled 2:1 isometric diamond centered at (cx, cy) with half-width hw and half-height hh */
void draw_iso_diamond(const band_t *B, int cx, int cy, int hw, int hh, uint8_t fill, uint8_t edge)
{
    if (cy + hh < B->y0 || cy - hh >= B->y1) return;
    int ya = cy - hh < B->y0 ? B->y0 : cy - hh;
    int yb = cy + hh + 1 > B->y1 ? B->y1 : cy + hh + 1;
    for (int y = ya; y < yb; y++) {
        int dy = abs(y - cy);
        int span = hw - (dy * hw) / (hh > 0 ? hh : 1);
        int x0 = cx - span;
        int x1 = cx + span;
        int c0 = x0 < 0 ? 0 : x0;
        int c1 = x1 + 1 > LW ? LW : x1 + 1;
        if (c0 < c1) memset(B->px + (y - B->y0) * LWP + c0, fill, (size_t)(c1 - c0));
        if (edge != fill) {
            if (x0 >= 0 && x0 < LW) B->px[(y - B->y0) * LWP + x0] = edge;
            if (x1 >= 0 && x1 < LW) B->px[(y - B->y0) * LWP + x1] = edge;
        }
    }
}

/* True 3D extruded isometric box: base diamond at (cx, cy), top diamond at (cx, cy - h) */
void draw_iso_box(const band_t *B, int cx, int cy, int hw, int hh, int h,
                  uint8_t top_c, uint8_t left_c, uint8_t right_c, uint8_t edge_c)
{
    if (cy + hh < B->y0 || cy - h - hh >= B->y1) return;
    int top_y = cy - h;

    /* Vertical left & right isometric faces: sweep column dx in [-hw .. +hw] */
    int x0 = cx - hw < 0 ? 0 : cx - hw;
    int x1 = cx + hw > LW - 1 ? LW - 1 : cx + hw;
    for (int x = x0; x <= x1; x++) {
        int dx = x - cx;
        int adx = abs(dx);
        int off = hh - (adx * hh) / (hw > 0 ? hw : 1);
        int fy0 = top_y + off;
        int fy1 = cy + off;
        uint8_t col = (dx < 0) ? left_c : right_c;
        if (dx == -hw || dx == hw || dx == 0) col = edge_c;
        int ya = fy0 < B->y0 ? B->y0 : fy0;
        int yb = fy1 + 1 > B->y1 ? B->y1 : fy1 + 1;
        for (int y = ya; y < yb; y++) {
            B->px[(y - B->y0) * LWP + x] = (y == fy1) ? edge_c : col;
        }
    }

    /* Crisp top isometric cap */
    draw_iso_diamond(B, cx, top_y, hw, hh, top_c, edge_c);
}

int text_width(const char *s, int scale)
{
    int len = (int)strlen(s);
    if (len <= 0) return 0;
    return len * PIXFONT_ADV * scale - scale;
}

void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale)
{
    if (y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *s; s++, x += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch >= 127) continue;
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            int ry = y + r * scale;
            if (ry + scale <= B->y0 || ry >= B->y1) continue;
            uint8_t bits = g[r];
            for (int i = 0; i < PIXFONT_W; i++) {
                if ((bits >> (PIXFONT_W - 1 - i)) & 1)
                    fill_rect(B, x + i * scale, ry, scale, scale, c);
            }
        }
    }
}

void draw_text_shadow(const band_t *B, const char *s, int x, int y, uint8_t c, int scale)
{
    draw_text(B, s, x + 1, y + 1, P_INK, scale);
    draw_text(B, s, x, y, c, scale);
}

void draw_text_center(const band_t *B, const char *s, int y, uint8_t c, int scale)
{
    int w = text_width(s, scale);
    draw_text_shadow(B, s, LC - w / 2, y, c, scale);
}
