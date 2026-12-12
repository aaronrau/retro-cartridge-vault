// Ring Road's palette and 8-bit primitives (see gfx.h).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

/* An early-evening city: dark asphalt, lit windows, bright cars. AMOLED black outside the view. */
const uint16_t gfx_palette[P_COUNT] = {
    [P_BG] = RGB(0, 0, 0),
    [P_ROAD] = RGB(54, 56, 66),       [P_ROAD_DK] = RGB(44, 46, 54),    [P_LINE] = RGB(232, 196, 60),
    [P_LINE_W] = RGB(196, 198, 206),  [P_WALK] = RGB(124, 122, 132),    [P_WALK_DK] = RGB(100, 98, 108),
    [P_CURB] = RGB(160, 158, 168),    [P_GRASS] = RGB(48, 122, 54),     [P_GRASS_DK] = RGB(34, 96, 42),
    [P_GRASS_HI] = RGB(96, 166, 74),  [P_TREE] = RGB(40, 142, 62),      [P_TREE_DK] = RGB(22, 92, 42),
    [P_TREE_HI] = RGB(112, 192, 82),  [P_WATER] = RGB(26, 66, 152),     [P_WATER_HI] = RGB(90, 150, 234),
    [P_WATER_DK] = RGB(16, 42, 104),  [P_SAND] = RGB(214, 192, 134),    [P_SAND_DK] = RGB(186, 162, 108),
    [P_DOCK] = RGB(124, 86, 52),      [P_DOCK_DK] = RGB(86, 58, 34),    [P_LOT] = RGB(66, 68, 78),
    [P_LOT_LINE] = RGB(184, 184, 194),[P_PLAZA] = RGB(156, 134, 122),   [P_PLAZA_DK] = RGB(128, 106, 98),
    [P_RAIL] = RGB(176, 180, 196),    [P_PAD] = RGB(120, 50, 140),      [P_PAD_HI] = RGB(220, 110, 230),
    [P_SHADOW] = RGB(18, 18, 24),
    /* buildings: roof, roof edge, lit wall, dark wall */
    [P_BLD + 0] = RGB(150, 152, 162), RGB(196, 198, 208), RGB(104, 104, 118), RGB(76, 76, 90),     /* concrete */
    [P_BLD + 4] = RGB(150, 72, 52),   RGB(194, 104, 72),  RGB(122, 58, 42),   RGB(90, 40, 30),     /* brick */
    [P_BLD + 8] = RGB(58, 132, 146),  RGB(118, 196, 206), RGB(40, 92, 112),   RGB(28, 66, 86),     /* glass */
    [P_BLD + 12] = RGB(204, 172, 112),RGB(232, 208, 152), RGB(162, 132, 86),  RGB(124, 100, 64),   /* sandstone */
    [P_BLD + 16] = RGB(112, 82, 152), RGB(164, 124, 204), RGB(86, 62, 122),   RGB(62, 44, 94),     /* violet */
    [P_BLD + 20] = RGB(108, 128, 148),RGB(150, 170, 190), RGB(80, 96, 114),   RGB(60, 72, 88),     /* steel shed */
    [P_BLD + 24] = RGB(192, 64, 50),  RGB(232, 112, 80),  RGB(222, 212, 192), RGB(180, 170, 152),  /* house */
    [P_BLD + 28] = RGB(212, 170, 40), RGB(255, 224, 96),  RGB(150, 120, 40),  RGB(110, 86, 26),    /* gold (bank) */
    [P_WIN_ON] = RGB(255, 222, 124),  [P_WIN_OFF] = RGB(38, 44, 70),    [P_WIN_WARM] = RGB(255, 170, 90),
    /* cars: body, shade */
    [P_CAR + 0] = RGB(224, 44, 44),   RGB(140, 20, 26),     /* red */
    [P_CAR + 2] = RGB(52, 112, 232),  RGB(26, 60, 150),     /* blue */
    [P_CAR + 4] = RGB(244, 204, 44),  RGB(172, 132, 20),    /* yellow */
    [P_CAR + 6] = RGB(62, 182, 92),   RGB(30, 110, 50),     /* green */
    [P_CAR + 8] = RGB(232, 232, 238), RGB(158, 160, 172),   /* white */
    [P_CAR + 10] = RGB(46, 46, 56),   RGB(22, 22, 28),      /* black */
    [P_CAR + 12] = RGB(244, 132, 32), RGB(172, 80, 16),     /* orange */
    [P_CAR + 14] = RGB(152, 72, 204), RGB(90, 40, 132),     /* purple */
    [P_CAR + 16] = RGB(40, 190, 190), RGB(20, 110, 116),    /* teal */
    [P_GLASS] = RGB(46, 74, 116),     [P_GLASS_HI] = RGB(140, 182, 224),[P_TIRE] = RGB(14, 14, 18),
    [P_HEADL] = RGB(255, 250, 204),   [P_TAILL] = RGB(255, 40, 40),     [P_SIREN_R] = RGB(255, 34, 34),
    [P_SIREN_B] = RGB(48, 104, 255),  [P_SIREN_OFF] = RGB(70, 30, 40),
    [P_SKIN1] = RGB(244, 204, 164),   [P_SKIN2] = RGB(194, 134, 92),    [P_SKIN3] = RGB(112, 72, 46),
    [P_HAIR] = RGB(52, 36, 26),       [P_HAIR2] = RGB(230, 200, 110),
    [P_FIRE] = RGB(255, 140, 20),     [P_FIRE_HI] = RGB(255, 236, 110), [P_SMOKE] = RGB(84, 84, 92),
    [P_SMOKE_HI] = RGB(140, 140, 150),[P_SPARK] = RGB(255, 255, 210),   [P_FLASH] = RGB(255, 255, 255),
    [P_WHITE] = RGB(255, 255, 255),   [P_GREY] = RGB(150, 150, 162),    [P_DARK] = RGB(30, 30, 40),
    [P_CASH] = RGB(96, 236, 116),     [P_HEAT_R] = RGB(255, 40, 40),    [P_HEAT_B] = RGB(50, 112, 255),
    [P_HEAT_OFF] = RGB(62, 62, 74),   [P_TARGET] = RGB(255, 220, 40),   [P_TARGET_DK] = RGB(130, 100, 10),
    [P_JOB_G] = RGB(60, 240, 120),    [P_JOB_Y] = RGB(255, 214, 40),    [P_JOB_R] = RGB(255, 70, 60),
    [P_PAINT] = RGB(230, 90, 230),    [P_HOME] = RGB(60, 220, 240),     [P_PANEL] = RGB(18, 20, 38),
    [P_PANEL_HI] = RGB(60, 66, 120),  [P_GOLD] = RGB(255, 196, 32),     [P_GOLD_DK] = RGB(120, 70, 0),
    [P_MAP_LAND] = RGB(70, 72, 82),   [P_MAP_ROAD] = RGB(170, 170, 180),[P_MAP_BLD] = RGB(44, 46, 62),
    [P_MAP_PARK] = RGB(44, 120, 56),  [P_MAP_WATER] = RGB(18, 40, 104),
};

uint8_t gfx_xa[LH], gfx_xb[LH];
static uint8_t s_ring_xa[LH], s_ring_xb[LH];
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];   /* seg 0xFF = gap between segments */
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
            float a = atan2f((float)dx, (float)-dy);   /* clockwise from 12 o'clock */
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
    if (xb > xa) memset(gfx_row(B, y) + xa, c, xb - xa);
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + h);
    for (int yy = ya; yy < yb; yy++) hspan(B, yy, x, x + w, c);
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
    /* screen angle (0 = right, clockwise because y is down) -> clockwise from 12 o'clock */
    float a = ang + 3.14159265f / 2;
    while (a < 0) a += 2 * 3.14159265f;
    while (a >= 2 * 3.14159265f) a -= 2 * 3.14159265f;
    int s = (int)(a * NSEG / (2 * 3.14159265f));
    return s >= NSEG ? 0 : s;
}
