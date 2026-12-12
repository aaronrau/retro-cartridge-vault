// Mini GP palette and 8-bit band drawing primitives (see gfx.h).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BG] = RGB(0, 0, 0),
    /* roads & surfaces */
    [P_ROAD] = RGB(62, 66, 78),       [P_ROAD_DK] = RGB(48, 52, 62),
    [P_LINE_W] = RGB(236, 240, 248),  [P_LINE_Y] = RGB(255, 212, 48),
    [P_CURB_R] = RGB(232, 48, 48),    [P_CURB_W] = RGB(242, 242, 248),
    [P_DIRT] = RGB(178, 120, 62),     [P_DIRT_DK] = RGB(144, 92, 44),
    [P_SAND] = RGB(232, 194, 118),    [P_SAND_DK] = RGB(204, 162, 86),
    [P_MUD] = RGB(96, 62, 34),        [P_MUD_DK] = RGB(70, 44, 22),
    [P_GRASS] = RGB(52, 146, 58),     [P_GRASS_DK] = RGB(36, 112, 44),  [P_GRASS_HI] = RGB(98, 188, 78),
    [P_SNOW] = RGB(214, 232, 246),    [P_SNOW_DK] = RGB(174, 198, 222),
    [P_ICE] = RGB(104, 198, 246),     [P_ICE_HI] = RGB(176, 236, 255),
    [P_NEON_RD] = RGB(30, 32, 52),    [P_NEON_DK] = RGB(22, 22, 38),
    [P_NEON_C] = RGB(36, 242, 255),   [P_NEON_M] = RGB(255, 58, 214),
    [P_WATER] = RGB(22, 68, 162),     [P_WATER_HI] = RGB(84, 152, 242), [P_WATER_DK] = RGB(14, 42, 108),
    [P_ROCK] = RGB(132, 92, 74),      [P_ROCK_HI] = RGB(174, 128, 104), [P_ROCK_DK] = RGB(84, 54, 44),
    [P_PINE] = RGB(30, 116, 58),      [P_PINE_DK] = RGB(18, 76, 38),    [P_PINE_HI] = RGB(76, 164, 92),
    [P_WOOD] = RGB(138, 92, 52),      [P_WOOD_DK] = RGB(96, 62, 32),
    [P_BOOST] = RGB(255, 164, 18),    [P_BOOST_HI] = RGB(255, 246, 112),
    [P_OIL] = RGB(24, 24, 34),        [P_OIL_HI] = RGB(102, 76, 148),
    [P_SHADOW] = RGB(16, 18, 26),
    /* karts: main, shade */
    [P_KART + 0] = RGB(242, 46, 46),   RGB(154, 20, 26),    /* KC_RED: Zipster */
    [P_KART + 2] = RGB(38, 214, 238),  RGB(18, 120, 152),   /* KC_CYAN: Apex GT */
    [P_KART + 4] = RGB(250, 136, 28),  RGB(172, 76, 14),    /* KC_ORANGE: Dune Bug */
    [P_KART + 6] = RGB(178, 74, 244),  RGB(102, 36, 154),   /* KC_PURPLE: Drift X */
    [P_KART + 8] = RGB(252, 214, 40),  RGB(176, 132, 14),   /* KC_YELLOW: Tanker */
    [P_KART + 10] = RGB(68, 224, 92),  RGB(32, 132, 48),    /* KC_GREEN: 6th racer */
    [P_TIRE] = RGB(18, 18, 24),       [P_HELMET] = RGB(248, 248, 255),
    [P_VISOR] = RGB(34, 58, 108),     [P_WHEEL_HI] = RGB(116, 120, 134),
    /* items & FX */
    [P_FIRE] = RGB(255, 128, 16),     [P_FIRE_HI] = RGB(255, 244, 128),
    [P_SMOKE] = RGB(136, 140, 152),   [P_SMOKE_HI] = RGB(210, 214, 224),
    [P_SPARK_B] = RGB(64, 188, 255),  [P_SPARK_G] = RGB(255, 218, 44),  [P_SPARK_W] = RGB(255, 255, 255),
    [P_ITEM_BG] = RGB(248, 198, 32),  [P_ITEM_HI] = RGB(255, 244, 154), [P_ZAP] = RGB(128, 240, 255),
    /* UI & HUD */
    [P_WHITE] = RGB(255, 255, 255),   [P_GREY] = RGB(154, 160, 176),    [P_DGREY] = RGB(76, 82, 98),
    [P_DARK] = RGB(22, 26, 42),
    [P_PANEL] = RGB(18, 24, 48),      [P_PANEL_HI] = RGB(44, 58, 114),  [P_PANEL_EDGE] = RGB(112, 136, 216),
    [P_GOLD] = RGB(255, 212, 44),     [P_GOLD_DK] = RGB(148, 96, 12),
    [P_SILVER] = RGB(212, 222, 236),  [P_BRONZE] = RGB(218, 132, 68),
    [P_GREEN] = RGB(74, 242, 116),    [P_RED] = RGB(255, 74, 68),
    [P_CYAN] = RGB(68, 236, 246),     [P_CYAN_DK] = RGB(24, 118, 138),  [P_MAGENTA] = RGB(246, 86, 224),
};

uint8_t gfx_xa[LH], gfx_xb[LH];
static uint8_t s_ring_xa[LH], s_ring_xb[LH];
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];
static uint16_t s_ring_row[LH + 1];

void gfx_init(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC, q = VIEW_R * VIEW_R + VIEW_R - dy * dy;
        int hw = q > 0 ? (int)sqrtf((float)q) : -1;
        gfx_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        gfx_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
        q = 76 * 76 - dy * dy;
        hw = q > 0 ? (int)sqrtf((float)q) : -1;
        s_ring_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        s_ring_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
    }
    int n = 0;
    for (int y = 0; y < LH; y++) {
        s_ring_row[y] = (uint16_t)n;
        for (int x = 0; x < LW && n < RING_MAX; x++) {
            int dx = x - LC, dy = y - LC, d2 = dx * dx + dy * dy;
            if (d2 < 73 * 73 || d2 >= 76 * 76) continue;
            float a = atan2f((float)dx, (float)-dy);
            if (a < 0) a += 2 * 3.14159265f;
            float f = a * (NSEG / (2 * 3.14159265f));
            int s = (int)f;
            s_ring_x[n] = (uint8_t)x;
            s_ring_seg[n] = (f - s > 0.8f || s >= NSEG) ? 0xFF : (uint8_t)s;
            n++;
        }
    }
    s_ring_row[LH] = (uint16_t)n;
}

void gfx_clip(bool on) { s_clip = on; }

void pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || x < 0 || x >= LW) return;
    if (s_clip && (x < gfx_xa[y] || x >= gfx_xb[y])) return;
    gfx_row(B, y)[x] = c;
}

void hspan(const band_t *B, int y, int xa, int xb, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (s_clip) {
        xa = gfx_maxi(xa, gfx_xa[y]);
        xb = gfx_mini(xb, gfx_xb[y]);
    } else {
        xa = gfx_maxi(xa, s_ring_xa[y]);
        xb = gfx_mini(xb, s_ring_xb[y]);
    }
    if (xb > xa) memset(gfx_row(B, y) + xa, c, (size_t)(xb - xa));
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + h);
    for (int yy = ya; yy < yb; yy++) hspan(B, yy, x, x + w, c);
}

void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r < 0) return;
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy, hw = (int)sqrtf((float)(r * r + r - dy * dy));
        hspan(B, y, cx - hw, cx + hw + 1, c);
    }
}

void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int o = (int)sqrtf((float)gfx_maxi(0, r * r + r - dy * dy));
        int i2 = (r - 1) * (r - 1) + (r - 1) - dy * dy;
        int in = i2 >= 0 ? (int)sqrtf((float)i2) : -1;
        if (in < 0) {
            hspan(B, y, cx - o, cx + o + 1, c);
        } else {
            hspan(B, y, cx - o, cx - in, c);
            hspan(B, y, cx + in + 1, cx + o + 1, c);
        }
    }
}

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    fill_rect(B, x, y, w, h, fill);
    hspan(B, y, x, x + w, edge);
    hspan(B, y + h - 1, x, x + w, edge);
    for (int yy = gfx_maxi(B->y0, y); yy < gfx_mini(B->y1, y + h); yy++) {
        pset(B, x, yy, edge);
        pset(B, x + w - 1, yy, edge);
    }
}

void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    int ra = gfx_maxi(0, B->y0 - y), rb = gfx_mini(h, B->y1 - y);
    for (int r = ra; r < rb; r++) {
        uint8_t bits = rows[r];
        for (int i = 0; i < w; i++)
            if ((bits >> (w - 1 - i)) & 1) pset(B, x + i, y + r, c);
    }
}

void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale)
{
    if (y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *t; t++, x += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*t;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch <= 32 || ch >= 127) continue;
        const uint8_t *g = pixfont[ch - 32];
        if (scale == 1) {
            blit8(B, x, y, g, PIXFONT_W, PIXFONT_H, c);
            continue;
        }
        for (int r = 0; r < PIXFONT_H; r++)
            for (int i = 0; i < PIXFONT_W; i++)
                if ((g[r] >> (PIXFONT_W - 1 - i)) & 1) fill_rect(B, x + i * scale, y + r * scale, scale, scale, c);
    }
}

int text_width(const char *t, int scale)
{
    int n = (int)strlen(t);
    return n ? (n * PIXFONT_ADV - 1) * scale : 0;
}

void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale)
{
    if (y >= B->y1 + 1 || y + PIXFONT_H * scale + 1 <= B->y0) return;
    int x = LC - text_width(t, scale) / 2;
    draw_text(B, t, x + 1, y + 1, P_BG, scale);
    draw_text(B, t, x, y, c, scale);
}

void ring_draw(const band_t *B, const uint8_t *seg_col)
{
    for (int y = B->y0; y < B->y1 && y < LH; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int k = s_ring_row[y]; k < s_ring_row[y + 1]; k++) {
            uint8_t s = s_ring_seg[k];
            if (s != 0xFF && seg_col[s]) row[s_ring_x[k]] = seg_col[s];
        }
    }
}

int ring_seg(float ang)
{
    float a = ang + 3.14159265f / 2;
    while (a < 0) a += 2 * 3.14159265f;
    while (a >= 2 * 3.14159265f) a -= 2 * 3.14159265f;
    int s = (int)(a * NSEG / (2 * 3.14159265f));
    return s >= NSEG ? 0 : s;
}
