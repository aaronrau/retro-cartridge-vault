// Monster Vale palette and 8-bit band drawing primitives (see gfx.h).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BG] = RGB(0, 0, 0),
    /* biomes */
    [P_GRASS] = RGB(66, 158, 68),     [P_GRASS_DK] = RGB(44, 122, 48),   [P_GRASS_HI] = RGB(114, 200, 92),
    [P_TALL] = RGB(36, 108, 44),      [P_TALL_HI] = RGB(84, 178, 72),
    [P_ROAD] = RGB(194, 162, 114),    [P_ROAD_DK] = RGB(156, 124, 82),
    [P_PLAZA] = RGB(168, 170, 184),   [P_PLAZA_DK] = RGB(126, 130, 146),
    [P_WATER] = RGB(34, 108, 206),    [P_WATER_HI] = RGB(104, 186, 250), [P_WATER_DK] = RGB(20, 66, 146),
    [P_SAND] = RGB(234, 206, 134),    [P_SAND_DK] = RGB(198, 166, 98),
    [P_ASH] = RGB(84, 72, 76),        [P_ASH_DK] = RGB(58, 48, 54),
    [P_LAVA] = RGB(238, 92, 24),      [P_LAVA_HI] = RGB(255, 212, 68),
    [P_STAR_G] = RGB(62, 46, 104),    [P_STAR_DK] = RGB(42, 30, 76),     [P_STAR_HI] = RGB(134, 96, 206),
    [P_TREE] = RGB(34, 118, 52),      [P_TREE_DK] = RGB(20, 76, 36),     [P_TREE_HI] = RGB(86, 174, 84),
    [P_ROCK] = RGB(118, 106, 102),    [P_ROCK_DK] = RGB(76, 66, 66),     [P_ROCK_HI] = RGB(164, 152, 144),
    [P_WOOD] = RGB(136, 86, 48),      [P_WOOD_DK] = RGB(88, 52, 28),
    [P_SHRINE] = RGB(248, 208, 74),   [P_SHRINE_HI] = RGB(255, 246, 184),
    [P_SHADOW] = RGB(20, 22, 32),
    /* 6 elements */
    [P_FIRE] = RGB(244, 76, 36),      [P_FIRE_HI] = RGB(255, 198, 64),   [P_FIRE_DK] = RGB(154, 34, 18),
    [P_AQUA] = RGB(48, 162, 246),     [P_AQUA_HI] = RGB(154, 232, 255),  [P_AQUA_DK] = RGB(24, 92, 172),
    [P_LEAF] = RGB(68, 204, 88),      [P_LEAF_HI] = RGB(166, 246, 126),  [P_LEAF_DK] = RGB(30, 124, 48),
    [P_BOLT] = RGB(252, 216, 40),     [P_BOLT_HI] = RGB(255, 250, 168),  [P_BOLT_DK] = RGB(176, 128, 14),
    [P_STONE] = RGB(176, 134, 92),    [P_STONE_HI] = RGB(226, 192, 146), [P_STONE_DK] = RGB(112, 78, 48),
    [P_SHAD] = RGB(162, 82, 236),     [P_SHAD_HI] = RGB(224, 158, 255),  [P_SHAD_DK] = RGB(88, 36, 146),
    /* characters */
    [P_INK] = RGB(14, 16, 24),        [P_WHITE] = RGB(255, 255, 255),    [P_CREAM] = RGB(248, 236, 208),
    [P_SKIN] = RGB(246, 204, 166),    [P_RED] = RGB(238, 62, 62),        [P_BLUE] = RGB(58, 118, 242),
    [P_TEAL] = RGB(40, 188, 192),     [P_TEAL_HI] = RGB(104, 246, 244),
    /* UI */
    [P_GREY] = RGB(154, 160, 176),    [P_DGREY] = RGB(74, 80, 98),       [P_NIGHT] = RGB(18, 22, 42),
    [P_PANEL] = RGB(22, 28, 56),      [P_PANEL_HI] = RGB(48, 62, 122),   [P_PANEL_EDGE] = RGB(128, 150, 224),
    [P_GOLD] = RGB(255, 210, 48),     [P_GOLD_DK] = RGB(154, 102, 14),
    [P_HP] = RGB(72, 236, 112),       [P_HP_MID] = RGB(252, 206, 44),    [P_HP_LOW] = RGB(252, 68, 64),
    [P_XP] = RGB(96, 196, 255),       [P_CRYSTAL] = RGB(244, 112, 246),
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
        if (in < 0) hspan(B, y, cx - o, cx + o + 1, c);
        else { hspan(B, y, cx - o, cx - in, c); hspan(B, y, cx + in + 1, cx + o + 1, c); }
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

void draw_bar(const band_t *B, int x, int y, int w, int h, float frac, uint8_t c, uint8_t bg)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    fill_rect(B, x, y, w, h, bg);
    int fw = (int)(gfx_clampf(frac, 0.0f, 1.0f) * w + 0.5f);
    if (fw > 0) fill_rect(B, x, y, fw, h, c);
}

void blit_img(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip, uint8_t tint)
{
    int sh = h * scale;
    if (y >= B->y1 || y + sh <= B->y0) return;
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + sh);
    for (int sy = ya; sy < yb; sy++) {
        int ry = (sy - y) / scale;
        const uint8_t *src = img + ry * w;
        for (int ix = 0; ix < w; ix++) {
            uint8_t c = src[flip ? (w - 1 - ix) : ix];
            if (!c) continue;
            if (tint) c = tint;
            int sx = x + ix * scale;
            if (scale == 1) pset(B, sx, sy, c);
            else hspan(B, sy, sx, sx + scale, c);
        }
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
        if (scale == 1) { blit8(B, x, y, g, PIXFONT_W, PIXFONT_H, c); continue; }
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
