// 8-bit drawing primitives (see gfx.h). Portable C: also built for the PC simulator.
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

const uint16_t gfx_palette[C_COUNT] = {
    [C_BG] = RGB(0, 0, 0),             [C_WHITE] = RGB(255, 255, 255),   [C_EYE] = RGB(25, 24, 32),
    [C_RIM] = RGB(135, 80, 0),         [C_SHINE] = RGB(255, 248, 190),   [C_BLUSH] = RGB(255, 120, 110),
    [C_YEL] = RGB(255, 204, 0),        [C_YEL_SH] = RGB(214, 128, 0),
    [C_RED] = RGB(255, 70, 40),        [C_RED_SH] = RGB(170, 20, 10),
    [C_BLU] = RGB(110, 180, 255),      [C_BLU_SH] = RGB(40, 90, 190),
    [C_PUR] = RGB(190, 100, 255),      [C_PUR_SH] = RGB(110, 40, 170),
    [C_GRN] = RGB(150, 220, 60),       [C_GRN_SH] = RGB(70, 140, 20),
    [C_PNK] = RGB(255, 160, 205),      [C_PNK_SH] = RGB(200, 90, 140),
    [C_GRY] = RGB(175, 170, 160),      [C_GRY_SH] = RGB(110, 105, 100),
    [C_LIME] = RGB(190, 230, 40),      [C_LIME_SH] = RGB(100, 150, 10),
    [C_DOT] = RGB(255, 200, 160),      [C_CYAN] = RGB(40, 220, 255),     [C_CYAN_DK] = RGB(0, 72, 110),
    [C_GOLD] = RGB(255, 196, 32),      [C_GOLD_DK] = RGB(110, 70, 0),    [C_HEART] = RGB(255, 80, 150),
    [C_HEART_DK] = RGB(130, 30, 80),   [C_ZZZ] = RGB(150, 150, 176),     [C_ZZZ_DK] = RGB(70, 70, 90),
    [C_HEARD] = RGB(120, 220, 255),    [C_SAY] = RGB(255, 240, 200),     [C_KEVIN] = RGB(120, 255, 255),
    [C_BROWN] = RGB(150, 85, 30),      [C_BROWN_DK] = RGB(90, 45, 10),   [C_TAN] = RGB(235, 175, 95),
    [C_ORANGE] = RGB(255, 140, 20),    [C_LEAF] = RGB(70, 200, 70),      [C_LEAF_DK] = RGB(20, 110, 30),
    [C_ICE] = RGB(200, 240, 255),      [C_LEMON] = RGB(245, 240, 70),    [C_CREAM] = RGB(255, 245, 215),
    [C_FIZZ] = RGB(255, 255, 200),     [C_PANEL] = RGB(28, 30, 60),      [C_PANEL_HI] = RGB(70, 76, 140),
    [C_ICON] = RGB(235, 235, 255),     [C_DIM] = RGB(90, 90, 100),       [C_HAT] = RGB(230, 60, 200),
    [C_HAT_DK] = RGB(60, 60, 72),      [C_EGG] = RGB(250, 240, 220),     [C_EGG_SP] = RGB(120, 200, 140),
    [C_WATER] = RGB(80, 160, 255),     [C_FLAME] = RGB(255, 170, 0),     [C_STINK] = RGB(130, 170, 60),
    [C_FLY] = RGB(110, 110, 120),      [C_DUST] = RGB(140, 135, 125),    [C_SIGN] = RGB(230, 210, 160),
    [C_BAR_BG] = RGB(50, 50, 70),
};

static uint8_t s_jar_xa[LH], s_jar_xb[LH];   /* jar interior per row: [xa, xb) */
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];   /* seg 0xFF = gap between segments */
static uint16_t s_ring_row[LH + 1];

void gfx_init(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC, q = JAR_R * JAR_R + JAR_R - dy * dy;
        int hw = q > 0 ? (int)sqrtf((float)q) : -1;
        s_jar_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        s_jar_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
    }
    int n = 0;
    for (int y = 0; y < LH; y++) {
        s_ring_row[y] = (uint16_t)n;
        for (int x = 0; x < LW && n < RING_MAX; x++) {
            int dx = x - LC, dy = y - LC, d2 = dx * dx + dy * dy;
            if (d2 < 73 * 73 || d2 >= 76 * 76) continue;
            float a = atan2f((float)dx, (float)-dy);   /* clockwise from 12 o'clock */
            if (a < 0) a += 2 * 3.14159265f;
            float f = a * (NSEG / (2 * 3.14159265f));
            int s = (int)f;
            s_ring_x[n] = (uint8_t)x;
            s_ring_seg[n] = (f - s > 0.75f || s >= NSEG) ? 0xFF : (uint8_t)s;
            n++;
        }
    }
    s_ring_row[LH] = (uint16_t)n;
}

void gfx_clip_jar(bool on) { s_clip = on; }

static inline uint8_t *brow(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }

void hspan(const band_t *B, int y, int xa, int xb, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (s_clip) {
        xa = gfx_maxi(xa, s_jar_xa[y]);
        xb = gfx_mini(xb, s_jar_xb[y]);
    } else {
        xa = gfx_maxi(xa, 0);
        xb = gfx_mini(xb, LW);
    }
    if (xb > xa) memset(brow(B, y) + xa, c, xb - xa);
}

static inline void pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || x < 0 || x >= LW) return;
    if (s_clip && (x < s_jar_xa[y] || x >= s_jar_xb[y])) return;
    brow(B, y)[x] = c;
}

/* r*r + r instead of r*r gives round pixel circles without single-pixel nubs */
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r < 0) return;
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy, hw = (int)sqrtf((float)(r * r + r - dy * dy));
        hspan(B, y, cx - hw, cx + hw + 1, c);
    }
}

void fill_ellipse(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c)
{
    if (rx < 0) return;
    if (ry <= 0) {
        hspan(B, cy, cx - rx, cx + rx + 1, c);
        return;
    }
    float k = 1.0f / ((ry + 0.5f) * (ry + 0.5f)), w = rx + 0.5f;
    int ya = gfx_maxi(B->y0, cy - ry), yb = gfx_mini(B->y1, cy + ry + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy, hw = (int)(w * sqrtf(1.0f - dy * dy * k));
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

void thick_line(const band_t *B, float ax, float ay, float bx, float by, float rad, uint8_t c)
{
    int ya = gfx_maxi(B->y0, (int)floorf(fminf(ay, by) - rad)), yb = gfx_mini(B->y1, (int)ceilf(fmaxf(ay, by) + rad) + 1);
    if (ya >= yb) return;
    int xa = gfx_maxi(0, (int)floorf(fminf(ax, bx) - rad)), xb = gfx_mini(LW, (int)ceilf(fmaxf(ax, bx) + rad) + 1);
    float vx = bx - ax, vy = by - ay, vv = vx * vx + vy * vy, ivv = vv > 0 ? 1.0f / vv : 0, r2 = rad * rad + 0.25f;
    for (int y = ya; y < yb; y++) {
        float py = y - ay;
        for (int x = xa; x < xb; x++) {
            float px = x - ax, t = gfx_clampf((px * vx + py * vy) * ivv, 0, 1);
            float dx = px - t * vx, dy = py - t * vy;
            if (dx * dx + dy * dy <= r2) pset(B, x, y, c);
        }
    }
}

void blit(const band_t *B, int x, int y, const uint16_t *rows, int w, int h, uint8_t c, int scale)
{
    if (scale < 1) scale = 1;
    if (y >= B->y1 || y + h * scale <= B->y0) return;
    for (int r = 0; r < h; r++) {
        for (int sy = 0; sy < scale; sy++) {
            int yy = y + r * scale + sy;
            if (yy < B->y0 || yy >= B->y1) continue;
            uint16_t bits = rows[r];
            for (int i = 0; i < w; i++) {
                if ((bits >> (w - 1 - i)) & 1) {
                    for (int sx = 0; sx < scale; sx++) pset(B, x + i * scale + sx, yy, c);
                }
            }
        }
    }
}

void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    int ra = gfx_maxi(0, B->y0 - y), rb = gfx_mini(h, B->y1 - y);
    for (int r = ra; r < rb; r++) {
        uint8_t bits = rows[r];
        for (int i = 0; i < w; i++) {
            if ((bits >> (w - 1 - i)) & 1) pset(B, x + i, y + r, c);
        }
    }
}

void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c)
{
    if (y >= B->y1 || y + PIXFONT_H <= B->y0) return;
    for (; *t; t++, x += PIXFONT_ADV) {
        unsigned ch = (unsigned char)*t;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch > 32 && ch < 127) blit8(B, x, y, pixfont[ch - 32], PIXFONT_W, PIXFONT_H, c);
    }
}

int text_width(const char *t) { int n = (int)strlen(t); return n ? n * PIXFONT_ADV - 1 : 0; }

void draw_ball(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c)
{
    if (rx < 1 || ry < 1) return;
    float kx = 1.0f / ((ry + 0.5f) * (ry + 0.5f)), w = rx + 0.5f;
    int ya = gfx_maxi(B->y0, cy - ry), yb = gfx_mini(B->y1, cy + ry + 1);
    int R = (rx + ry) / 2;
    for (int y = ya; y < yb; y++) {
        int dy = y - cy, hw = (int)(w * sqrtf(fmaxf(0, 1.0f - dy * dy * kx)));
        int xa = cx - hw, xb = cx + hw + 1;
        hspan(B, y, xa, xb, c);
        if (ry < 4 || rx < 4) continue;
        /* lower-right rim, 2 px deep, facing away from the light */
        int iry = ry - 2, irx = rx - 2, ady = dy < 0 ? -dy : dy;
        int ihw = ady <= iry ? (int)((irx + 0.5f) * sqrtf(fmaxf(0, 1.0f - dy * dy / ((iry + 0.5f) * (iry + 0.5f))))) : -1;
        int lim = (R * 3) / 5;
        for (int x = xa; x < xb; x++) {
            int ax = x - cx;
            if (ihw >= 0 && ax >= -ihw && ax <= ihw) { x = cx + ihw; continue; }
            if (ax + 2 * dy > lim) pset(B, x, y, c + 1);
        }
    }
    if (R >= 8) {
        static const uint8_t shine[3] = {0x6, 0x3, 0x1};   /* .XX / XX. / X.. */
        blit8(B, cx - rx * 2 / 3, cy - ry / 2 - 2, shine, 3, 3, C_SHINE);
    } else if (R >= 4) {
        pset(B, cx - rx / 2, cy - ry / 2, C_SHINE);
    }
}

void ring_draw(const band_t *B, const uint8_t *seg_col)
{
    for (int y = B->y0; y < B->y1 && y < LH; y++) {
        uint8_t *row = brow(B, y);
        for (int k = s_ring_row[y]; k < s_ring_row[y + 1]; k++) {
            uint8_t s = s_ring_seg[k];
            if (s != 0xFF && seg_col[s]) row[s_ring_x[k]] = seg_col[s];
        }
    }
}
