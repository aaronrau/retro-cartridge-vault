// Lamplight's palette and 8-bit primitives (see gfx.h).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

/* A storybook Vale under a creeping dusk: warm greens and earth, clear water, bright magic.
 * AMOLED black outside the round view. */
const uint16_t gfx_palette[P_COUNT] = {
    [P_BG] = RGB(0, 0, 0),
    [P_INK] = RGB(20, 16, 30),        [P_WHITE] = RGB(255, 255, 255),   [P_LGREY] = RGB(200, 200, 212),
    [P_GREY] = RGB(140, 140, 156),    [P_DGREY] = RGB(84, 84, 100),     [P_SHADOW] = RGB(30, 34, 44),
    [P_GRASS_HI] = RGB(150, 210, 90), [P_GRASS] = RGB(92, 172, 72),     [P_GRASS_DK] = RGB(56, 126, 60),
    [P_LEAF_HI] = RGB(96, 176, 80),   [P_LEAF] = RGB(44, 122, 66),      [P_LEAF_DK] = RGB(24, 78, 52),
    [P_MOSS] = RGB(118, 140, 60),
    [P_DIRT_HI] = RGB(214, 170, 110), [P_DIRT] = RGB(170, 122, 76),     [P_DIRT_DK] = RGB(118, 80, 52),
    [P_WOOD_HI] = RGB(190, 130, 76),  [P_WOOD] = RGB(140, 88, 50),      [P_WOOD_DK] = RGB(90, 54, 34),
    [P_SAND_HI] = RGB(250, 232, 170), [P_SAND] = RGB(232, 204, 136),    [P_SAND_DK] = RGB(196, 164, 102),
    [P_WATER_HI] = RGB(150, 214, 255),[P_WATER] = RGB(60, 140, 230),    [P_WATER_DK] = RGB(36, 92, 186),
    [P_DEEP] = RGB(24, 56, 140),
    [P_STONE_HI] = RGB(188, 184, 196),[P_STONE] = RGB(132, 128, 146),   [P_STONE_DK] = RGB(88, 84, 104),
    [P_STONE_DEEP] = RGB(52, 50, 66),
    [P_ICE_HI] = RGB(240, 252, 255),  [P_ICE] = RGB(170, 226, 250),     [P_ICE_DK] = RGB(100, 170, 220),
    [P_RED_HI] = RGB(255, 120, 110),  [P_RED] = RGB(220, 52, 52),       [P_RED_DK] = RGB(132, 24, 40),
    [P_FIRE_HI] = RGB(255, 236, 120), [P_FIRE] = RGB(255, 150, 40),     [P_FIRE_DK] = RGB(206, 76, 20),
    [P_GOLD_HI] = RGB(255, 240, 150), [P_GOLD] = RGB(250, 200, 50),     [P_GOLD_DK] = RGB(170, 120, 20),
    [P_BLUE_HI] = RGB(130, 170, 255), [P_BLUE] = RGB(64, 96, 220),      [P_BLUE_DK] = RGB(36, 48, 140),
    [P_PURP_HI] = RGB(210, 150, 255), [P_PURP] = RGB(150, 84, 210),     [P_PURP_DK] = RGB(86, 44, 140),
    [P_TEAL_HI] = RGB(120, 240, 220), [P_TEAL] = RGB(40, 180, 170),     [P_TEAL_DK] = RGB(20, 110, 116),
    [P_PINK] = RGB(255, 150, 190),    [P_PINK_DK] = RGB(200, 80, 130),
    [P_SKIN_HI] = RGB(255, 222, 190), [P_SKIN] = RGB(240, 180, 140),    [P_SKIN_DK] = RGB(190, 120, 90),
    [P_HAIR_BR] = RGB(120, 70, 40),   [P_HAIR_BK] = RGB(44, 36, 52),    [P_HAIR_RD] = RGB(210, 90, 50),
    [P_HAIR_BL] = RGB(250, 214, 110),
    [P_FOG_HI] = RGB(176, 150, 210),  [P_FOG] = RGB(110, 84, 150),      [P_FOG_DK] = RGB(64, 46, 96),
    [P_LAVA_HI] = RGB(255, 210, 80),  [P_LAVA] = RGB(240, 90, 30),
    [P_BONE] = RGB(236, 228, 204),    [P_BONE_DK] = RGB(170, 160, 136),
    [P_PANEL] = RGB(16, 20, 52),      [P_PANEL_HI] = RGB(40, 52, 120),  [P_PANEL_EDGE] = RGB(170, 180, 230),
    [P_TEXT] = RGB(255, 255, 255),    [P_TEXT_DIM] = RGB(140, 146, 180),[P_HP] = RGB(90, 230, 110),
    [P_HP_LOW] = RGB(255, 90, 70),    [P_MP] = RGB(90, 170, 255),       [P_ATB] = RGB(200, 180, 80),
    [P_ATB_FULL] = RGB(255, 236, 90), [P_SEL] = RGB(255, 214, 40),      [P_HEAL] = RGB(110, 255, 140),
    [P_DMG] = RGB(255, 255, 255),     [P_NIGHT] = RGB(14, 12, 34),      [P_NIGHT_HI] = RGB(40, 34, 80),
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

void blit_img(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip)
{
    if (y >= B->y1 || y + h * scale <= B->y0) return;
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + h * scale);
    for (int yy = ya; yy < yb; yy++) {
        const uint8_t *src = img + ((yy - y) / scale) * w;
        uint8_t *row = gfx_row(B, yy);
        int xa = s_clip ? gfx_xa[yy] : 0, xb = s_clip ? gfx_xb[yy] : LW;
        for (int i = 0; i < w; i++) {
            uint8_t c = src[flip ? w - 1 - i : i];
            if (!c) continue;
            for (int k = 0; k < scale; k++) {
                int px = x + i * scale + k;
                if (px >= xa && px < xb) row[px] = c;
            }
        }
    }
}

void blit_img_tint(const band_t *B, const uint8_t *img, int w, int h, int x, int y, int scale, bool flip, uint8_t c)
{
    if (y >= B->y1 || y + h * scale <= B->y0) return;
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + h * scale);
    for (int yy = ya; yy < yb; yy++) {
        const uint8_t *src = img + ((yy - y) / scale) * w;
        uint8_t *row = gfx_row(B, yy);
        int xa = s_clip ? gfx_xa[yy] : 0, xb = s_clip ? gfx_xb[yy] : LW;
        for (int i = 0; i < w; i++) {
            if (!src[flip ? w - 1 - i : i]) continue;
            for (int k = 0; k < scale; k++) {
                int px = x + i * scale + k;
                if (px >= xa && px < xb) row[px] = c;
            }
        }
    }
}

void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale)
{
    if (y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *t; t++, x += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*t;   /* the font has lower case too: the story text uses it */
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
