// Monster Vale 3-bank HD-2D JRPG lighting palette and 8-bit band drawing primitives (see gfx.h).
#include "gfx.h"
#include "mv_art_data.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB565(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

typedef struct { uint8_t r, g, b; } rgb8_t;

/* Vibrant, sunny, lively Pokemon-inspired forest wilderness adventure palette! */
static const rgb8_t BASE_RGB[P_COUNT] = {
    [P_BG]         = {  0,   0,   0},
    /* biomes & sunny forest wilderness tiles */
    [P_GRASS]      = {102, 208,  86},
    [P_GRASS_DK]   = { 62, 162,  66},
    [P_GRASS_HI]   = {164, 240, 112},
    [P_TALL]       = { 48, 164,  60},
    [P_TALL_HI]    = {138, 236,  96},
    [P_ROAD]       = {234, 200, 134},
    [P_ROAD_DK]    = {194, 152,  92},
    [P_PLAZA]      = {228, 218, 182},
    [P_PLAZA_DK]   = {178, 166, 132},
    [P_WATER]      = { 54, 166, 246},
    [P_WATER_HI]   = {168, 236, 255},
    [P_WATER_DK]   = { 34, 118, 208},
    [P_SAND]       = {248, 224, 148},
    [P_SAND_DK]    = {212, 178, 102},
    [P_ASH]        = {186, 122,  82},
    [P_ASH_DK]     = {138,  82,  54},
    [P_LAVA]       = {248, 102,  32},
    [P_LAVA_HI]    = {255, 228,  84},
    [P_STAR_G]     = {124, 104, 206},
    [P_STAR_DK]    = { 86,  68, 162},
    [P_STAR_HI]    = {188, 156, 252},
    [P_TREE]       = { 50, 166,  72},
    [P_TREE_DK]    = { 28, 108,  48},
    [P_TREE_HI]    = {134, 228,  98},
    [P_ROCK]       = {162, 146, 132},
    [P_ROCK_DK]    = {106,  92,  84},
    [P_ROCK_HI]    = {214, 202, 184},
    [P_WOOD]       = {176, 114,  58},
    [P_WOOD_DK]    = {118,  70,  34},
    [P_SHRINE]     = {252, 214,  76},
    [P_SHRINE_HI]  = {255, 252, 210},
    [P_SHADOW]     = { 44,  92,  58},
    /* 6 elements (bright & cheerful) */
    [P_FIRE]       = {248,  84,  42},
    [P_FIRE_HI]    = {255, 212,  76},
    [P_FIRE_DK]    = {166,  42,  24},
    [P_AQUA]       = { 52, 172, 252},
    [P_AQUA_HI]    = {168, 240, 255},
    [P_AQUA_DK]    = { 26, 104, 186},
    [P_LEAF]       = { 72, 212,  92},
    [P_LEAF_HI]    = {178, 252, 134},
    [P_LEAF_DK]    = { 32, 134,  54},
    [P_BOLT]       = {255, 222,  48},
    [P_BOLT_HI]    = {255, 252, 182},
    [P_BOLT_DK]    = {186, 136,  18},
    [P_STONE]      = {194, 150, 102},
    [P_STONE_HI]   = {240, 210, 162},
    [P_STONE_DK]   = {128,  90,  54},
    [P_SHAD]       = {174,  96, 244},
    [P_SHAD_HI]    = {234, 178, 255},
    [P_SHAD_DK]    = { 98,  46, 162},
    /* characters & adventure pixel sprites */
    [P_INK]        = { 22,  26,  34},
    [P_WHITE]      = {255, 255, 255},
    [P_CREAM]      = {254, 248, 224},
    [P_SKIN]       = {252, 208, 168},
    [P_SKIN_DK]    = {214, 154, 114},
    [P_HAIR]       = {132,  74,  40},
    [P_HAIR_HI]    = {196, 126,  72},
    [P_RED]        = {242,  66,  68},
    [P_RED_DK]     = {162,  32,  42},
    [P_BLUE]       = { 58, 132, 242},
    [P_BLUE_DK]    = { 32,  76, 164},
    [P_TEAL]       = { 40, 198, 194},
    [P_TEAL_HI]    = {122, 252, 246},
    /* bright daytime adventure sky & cozy forest camp architecture */
    [P_SKY_TOP]    = { 68, 172, 250},
    [P_SKY_MID]    = {136, 214, 255},
    [P_SKY_WARM]   = {254, 242, 194},
    [P_ROOF]       = {224,  76,  64},
    [P_ROOF_DK]    = {154,  44,  40},
    /* lively forest-emerald adventure UI & HUD */
    [P_GREY]       = {172, 182, 194},
    [P_DGREY]      = { 88, 102, 114},
    [P_NIGHT]      = { 24,  62,  56},
    [P_PANEL]      = { 34,  92,  80},
    [P_PANEL_HI]   = { 54, 138, 112},
    [P_PANEL_EDGE] = {246, 232, 168},
    [P_GOLD]       = {255, 218,  56},
    [P_GOLD_DK]    = {176, 120,  22},
    [P_HP]         = { 76, 240, 114},
    [P_HP_MID]     = {255, 210,  46},
    [P_HP_LOW]     = {252,  76,  68},
    [P_XP]         = { 86, 202, 255},
    [P_CRYSTAL]    = {250, 114, 216},
};

uint16_t gfx_palette[256];

uint8_t gfx_xa[LH], gfx_xb[LH];
static uint8_t s_ring_xa[LH], s_ring_xb[LH];
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];
static uint16_t s_ring_row[LH + 1];

static uint8_t clamp_u8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }

static void build_hd2d_palettes(void)
{
    /* Load full unified 256-color pixel-art anime RGB565 palette (0..81 base UI + 82..255 anime art) */
    memcpy(gfx_palette, mv_art_palette, sizeof(gfx_palette));
    (void)BASE_RGB;
    (void)clamp_u8;
}

void gfx_init(void)
{
    build_hd2d_palettes();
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

void fill_oval(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c)
{
    if (rx <= 0 || ry <= 0) return;
    int ya = gfx_maxi(B->y0, cy - ry), yb = gfx_mini(B->y1, cy + ry + 1);
    float rx2 = (float)(rx * rx), ry2 = (float)(ry * ry);
    for (int y = ya; y < yb; y++) {
        float dy = (float)(y - cy);
        float t = 1.0f - (dy * dy) / (ry2 + 0.5f);
        if (t < 0.0f) continue;
        int hw = (int)(sqrtf(t * rx2) + 0.5f);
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

/* Rounded cel-shaded anime JRPG button pill with ink outline, drop shadow & top sheen */
void draw_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge, uint8_t hi)
{
    if (w < 4 || h < 4 || y >= B->y1 + 2 || y + h + 2 <= B->y0) return;
    fill_rect(B, x + 2, y + 2, w - 2, h - 1, P_INK);
    fill_rect(B, x + 1, y,     w - 2, h,     P_INK);
    fill_rect(B, x,     y + 1, w,     h - 2, P_INK);
    fill_rect(B, x + 1, y + 1, w - 2, h - 2, edge);
    fill_rect(B, x + 2, y + 2, w - 4, h - 4, fill);
    if (h >= 8) fill_rect(B, x + 3, y + 2, w - 6, 1, hi);
}

/* Crisp warm cream-paper anime RPG battle/status card with dark ink rim & elemental accent */
void draw_manga_card(const band_t *B, int x, int y, int w, int h, uint8_t accent)
{
    if (w < 6 || h < 6 || y >= B->y1 + 2 || y + h + 2 <= B->y0) return;
    fill_rect(B, x + 2, y + 2, w - 2, h - 1, P_INK);
    fill_rect(B, x + 1, y,     w - 2, h,     P_INK);
    fill_rect(B, x,     y + 1, w,     h - 2, P_INK);
    fill_rect(B, x + 1, y + 1, w - 2, h - 2, accent);
    fill_rect(B, x + 2, y + 2, w - 4, h - 4, P_CREAM);
    fill_rect(B, x + 3, y + 2, w - 6, 1,     P_WHITE);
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

void blit_img_half(const band_t *B, const uint8_t *img, int w, int h, int x, int y, bool flip, uint8_t tint)
{
    int dw = w / 2, dh = h / 2;
    if (y >= B->y1 || y + dh <= B->y0) return;
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + dh);
    for (int sy = ya; sy < yb; sy++) {
        int ry = (sy - y) * 2;
        const uint8_t *r0 = img + ry * w;
        const uint8_t *r1 = img + (ry + 1) * w;
        for (int ix = 0; ix < dw; ix++) {
            int sx0 = (flip ? (dw - 1 - ix) : ix) * 2;
            uint8_t c = r0[sx0];
            if (!c) c = r0[sx0 + 1];
            if (!c) c = r1[sx0];
            if (!c) c = r1[sx0 + 1];
            if (!c) continue;
            if (tint) c = tint;
            pset(B, x + ix, sy, c);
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

void draw_text_outline(const band_t *B, const char *t, int x, int y, uint8_t c, uint8_t out_c, int scale)
{
    if (y - 1 >= B->y1 || y + PIXFONT_H * scale + 1 <= B->y0) return;
    draw_text(B, t, x - 1, y,     out_c, scale);
    draw_text(B, t, x + 1, y,     out_c, scale);
    draw_text(B, t, x,     y - 1, out_c, scale);
    draw_text(B, t, x,     y + 1, out_c, scale);
    draw_text(B, t, x,     y,     c,     scale);
}

void draw_label_outline(const band_t *B, const char *t, int y, uint8_t c, uint8_t out_c, int scale)
{
    int x = LC - text_width(t, scale) / 2;
    draw_text_outline(B, t, x, y, c, out_c, scale);
}

void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale)
{
    if (y >= B->y1 + 1 || y + PIXFONT_H * scale + 1 <= B->y0) return;
    int x = LC - text_width(t, scale) / 2;
    draw_text_outline(B, t, x, y, c, P_INK, scale);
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
