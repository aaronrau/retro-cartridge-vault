// Lamplight's palette and 8-bit primitives (see gfx.h).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

/* A rich HD-2D Final Fantasy storybook Vale: warm greens and earth, crystal water, radiant magic,
 * and iconic royal-cobalt beveled windows. Bank 0 = base, Bank 1 = cool shadow, Bank 2 = warm bloom. */
static const uint16_t BASE_PAL[P_COUNT] = {
    [P_BG] = RGB(0, 0, 0),
    [P_INK] = RGB(18, 14, 30),        [P_WHITE] = RGB(255, 255, 255),   [P_LGREY] = RGB(206, 208, 224),
    [P_GREY] = RGB(144, 148, 168),    [P_DGREY] = RGB(84, 86, 108),     [P_SHADOW] = RGB(26, 30, 44),
    [P_GRASS_HI] = RGB(154, 218, 96), [P_GRASS] = RGB(88, 174, 76),     [P_GRASS_DK] = RGB(50, 122, 60),
    [P_LEAF_HI] = RGB(98, 182, 84),   [P_LEAF] = RGB(42, 122, 66),      [P_LEAF_DK] = RGB(22, 74, 50),
    [P_MOSS] = RGB(118, 144, 62),
    [P_DIRT_HI] = RGB(220, 176, 114), [P_DIRT] = RGB(174, 124, 78),     [P_DIRT_DK] = RGB(118, 78, 50),
    [P_WOOD_HI] = RGB(196, 134, 78),  [P_WOOD] = RGB(142, 88, 48),      [P_WOOD_DK] = RGB(88, 52, 32),
    [P_SAND_HI] = RGB(252, 236, 174), [P_SAND] = RGB(234, 204, 136),    [P_SAND_DK] = RGB(194, 160, 98),
    [P_WATER_HI] = RGB(156, 222, 255),[P_WATER] = RGB(56, 142, 232),    [P_WATER_DK] = RGB(32, 88, 186),
    [P_DEEP] = RGB(20, 52, 136),
    [P_STONE_HI] = RGB(194, 190, 206),[P_STONE] = RGB(134, 132, 152),   [P_STONE_DK] = RGB(86, 84, 106),
    [P_STONE_DEEP] = RGB(48, 46, 66),
    [P_ICE_HI] = RGB(242, 252, 255),  [P_ICE] = RGB(168, 226, 252),     [P_ICE_DK] = RGB(96, 168, 224),
    [P_RED_HI] = RGB(255, 122, 110),  [P_RED] = RGB(224, 52, 54),       [P_RED_DK] = RGB(134, 22, 40),
    [P_FIRE_HI] = RGB(255, 240, 126), [P_FIRE] = RGB(255, 150, 38),     [P_FIRE_DK] = RGB(208, 74, 20),
    [P_GOLD_HI] = RGB(255, 244, 156), [P_GOLD] = RGB(252, 202, 52),     [P_GOLD_DK] = RGB(172, 118, 20),
    [P_BLUE_HI] = RGB(136, 178, 255), [P_BLUE] = RGB(64, 102, 226),     [P_BLUE_DK] = RGB(34, 48, 144),
    [P_PURP_HI] = RGB(214, 152, 255), [P_PURP] = RGB(152, 84, 214),     [P_PURP_DK] = RGB(84, 42, 142),
    [P_TEAL_HI] = RGB(122, 244, 224), [P_TEAL] = RGB(38, 184, 174),     [P_TEAL_DK] = RGB(18, 108, 118),
    [P_PINK] = RGB(255, 152, 194),    [P_PINK_DK] = RGB(202, 78, 132),
    [P_SKIN_HI] = RGB(255, 226, 194), [P_SKIN] = RGB(242, 182, 142),    [P_SKIN_DK] = RGB(192, 122, 90),
    [P_HAIR_BR] = RGB(124, 72, 40),   [P_HAIR_BK] = RGB(42, 34, 52),    [P_HAIR_RD] = RGB(214, 90, 48),
    [P_HAIR_BL] = RGB(252, 218, 114),
    [P_FOG_HI] = RGB(180, 152, 216),  [P_FOG] = RGB(112, 84, 154),      [P_FOG_DK] = RGB(62, 44, 96),
    [P_LAVA_HI] = RGB(255, 216, 84),  [P_LAVA] = RGB(244, 92, 28),
    [P_BONE] = RGB(240, 232, 208),    [P_BONE_DK] = RGB(174, 164, 138),
    [P_PANEL] = RGB(22, 36, 104),     [P_PANEL_HI] = RGB(42, 70, 166),  [P_PANEL_EDGE] = RGB(214, 222, 248),
    [P_TEXT] = RGB(255, 255, 255),    [P_TEXT_DIM] = RGB(142, 152, 192),[P_HP] = RGB(90, 236, 118),
    [P_HP_LOW] = RGB(255, 86, 68),    [P_MP] = RGB(96, 182, 255),       [P_ATB] = RGB(212, 188, 76),
    [P_ATB_FULL] = RGB(255, 242, 98), [P_SEL] = RGB(255, 218, 48),      [P_HEAL] = RGB(110, 255, 146),
    [P_DMG] = RGB(255, 255, 255),     [P_NIGHT] = RGB(12, 12, 34),      [P_NIGHT_HI] = RGB(38, 34, 82),
    [P_WIN_TOP] = RGB(58, 98, 206),   [P_WIN_BOT] = RGB(12, 20, 62),
};

uint16_t gfx_palette[256];

static uint16_t scale_rgb565(uint16_t c, float mr, float mg, float mb, int ar, int ag, int ab)
{
    int r = (((c >> 11) & 31) * 255) / 31;
    int g = (((c >> 5) & 63) * 255) / 63;
    int b = ((c & 31) * 255) / 31;
    r = (int)(r * mr) + ar;
    g = (int)(g * mg) + ag;
    b = (int)(b * mb) + ab;
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return RGB(r, g, b);
}

uint8_t gfx_xa[LH], gfx_xb[LH];
static uint8_t s_ring_xa[LH], s_ring_xb[LH];
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];   /* seg 0xFF = gap between segments */
static uint16_t s_ring_row[LH + 1];

void gfx_init(void)
{
    memset(gfx_palette, 0, sizeof(gfx_palette));
    for (int i = 0; i < P_COUNT; i++) {
        uint16_t base = BASE_PAL[i];
        gfx_palette[i] = base;
        if (i == P_BG) {
            gfx_palette[P_SHADE_OFF + i] = 0;
            gfx_palette[P_WARM_OFF + i] = 0;
        } else {
            /* Bank 1: cool indigo-tinted HD-2D ambient shadow & depth-of-field darkening */
            gfx_palette[P_SHADE_OFF + i] = scale_rgb565(base, 0.56f, 0.58f, 0.72f, 0, 0, 6);
            /* Bank 2: warm golden Lamplight bloom & volumetric sunbeam highlight */
            gfx_palette[P_WARM_OFF + i] = scale_rgb565(base, 1.15f, 1.10f, 0.94f, 36, 26, 4);
        }
    }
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

void shade_ellipse(const band_t *B, int cx, int cy, int rx, int ry)
{
    if (rx <= 0 || ry <= 0) return;
    int ya = gfx_maxi(B->y0, cy - ry), yb = gfx_mini(B->y1, cy + ry + 1);
    int rx2 = rx * rx, ry2 = ry * ry, lim = rx2 * ry2;
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int xa = s_clip ? gfx_xa[y] : 0, xb = s_clip ? gfx_xb[y] : LW;
        int x0 = gfx_maxi(xa, cx - rx), x1 = gfx_mini(xb, cx + rx + 1);
        uint8_t *row = gfx_row(B, y);
        for (int x = x0; x < x1; x++) {
            int dx = x - cx;
            if (dx * dx * ry2 + dy * dy * rx2 <= lim)
                row[x] = px_shade(row[x]);
        }
    }
}

void warm_glow(const band_t *B, int cx, int cy, int r, bool soft)
{
    if (r <= 0) return;
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    int r2 = r * r, inner2 = (r * 3 / 5) * (r * 3 / 5);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int xa = s_clip ? gfx_xa[y] : 0, xb = s_clip ? gfx_xb[y] : LW;
        int x0 = gfx_maxi(xa, cx - r), x1 = gfx_mini(xb, cx + r + 1);
        uint8_t *row = gfx_row(B, y);
        for (int x = x0; x < x1; x++) {
            int dx = x - cx, d2 = dx * dx + dy * dy;
            if (d2 > r2) continue;
            if (soft && d2 > inner2 && ((x + y) & 1)) continue;
            row[x] = px_warm(row[x]);
        }
    }
}

void draw_ff_window(const band_t *B, int x, int y, int w, int h, uint8_t accent)
{
    if (w < 4 || h < 4 || y >= B->y1 || y + h + 1 <= B->y0) return;
    /* Subtle 1px cast drop shadow beneath & right of the window */
    if (y + h >= B->y0 && y + h < B->y1) {
        uint8_t *row = gfx_row(B, y + h);
        int xa = s_clip ? gfx_xa[y + h] : 0, xb = s_clip ? gfx_xb[y + h] : LW;
        for (int px = gfx_maxi(xa, x + 2); px < gfx_mini(xb, x + w); px++) row[px] = px_shade(row[px]);
    }
    static const uint8_t GRAD[4] = {P_WIN_TOP, P_PANEL_HI, P_PANEL, P_WIN_BOT};
    uint8_t rim_hi = accent ? accent : P_PANEL_EDGE;
    uint8_t rim_sh = accent ? accent : px_shade(P_PANEL_EDGE);
    for (int r = gfx_maxi(0, B->y0 - y); r < h && y + r < B->y1; r++) {
        int py = y + r;
        if (r == 0) {
            hspan(B, py, x + 1, x + w - 1, P_INK);
            if (w > 4) hspan(B, py, x + 2, x + w - 2, rim_hi);
            continue;
        }
        if (r == h - 1) {
            hspan(B, py, x + 1, x + w - 1, P_INK);
            if (w > 4) hspan(B, py, x + 2, x + w - 2, rim_sh);
            continue;
        }
        /* Smooth Bayer-dithered Final Fantasy royal-blue vertical gradient inside the frame */
        int t = (r * 12) / (h > 1 ? h - 1 : 1);
        int band = t >> 2, frac = t & 3;
        if (band > 2) { band = 2; frac = 4; }
        uint8_t c0 = GRAD[band], c1 = GRAD[band + 1];
        uint8_t *row = gfx_row(B, py);
        int xa = s_clip ? gfx_xa[py] : 0, xb = s_clip ? gfx_xb[py] : LW;
        int ix0 = gfx_maxi(xa, x + 1), ix1 = gfx_mini(xb, x + w - 1);
        for (int px = ix0; px < ix1; px++) {
            int d = ((px & 1) << 1) | ((py ^ px) & 1);
            row[px] = d < frac ? c1 : c0;
        }
        /* Top inner gleam + bottom inner shadow line */
        if (r == 1 && w > 4) {
            hspan(B, py, x + 2, x + w - 2, accent ? accent : P_WIN_TOP);
            pset(B, x + 1, py, P_GOLD_HI);
            pset(B, x + w - 2, py, P_GOLD_HI);
        } else if (r == h - 2 && w > 4) {
            hspan(B, py, x + 2, x + w - 2, px_shade(P_WIN_BOT));
            pset(B, x + 1, py, accent ? P_GOLD_HI : rim_sh);
            pset(B, x + w - 2, py, accent ? P_GOLD_HI : rim_sh);
        }
        /* Outer vertical beveled frame */
        pset(B, x, py, rim_hi);
        pset(B, x + w - 1, py, rim_sh);
        if (x + w < xb && x + w >= xa) row[x + w] = px_shade(row[x + w]);
    }
}

void draw_ff_cursor(const band_t *B, int x, int y)
{
    /* Classic compact Final Fantasy white-gloved pointer pointing right */
    static const char *const GLOVE[6] = {
        ".kkk..",
        "kwwwkk",
        "kwwwwk",
        "kwwLkk",
        ".kLLk.",
        "..kk..",
    };
    for (int r = 0; r < 6; r++) {
        int py = y + r;
        if (py < B->y0 || py >= B->y1) continue;
        for (int c = 0; c < 6; c++) {
            char ch = GLOVE[r][c];
            if (ch == 'k') pset(B, x + c, py, P_INK);
            else if (ch == 'w') pset(B, x + c, py, P_WHITE);
            else if (ch == 'L') pset(B, x + c, py, P_LGREY);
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
