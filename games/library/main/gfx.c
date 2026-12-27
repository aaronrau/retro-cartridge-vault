// True-Color 16-Bit RGB565 HD-2D Graphics Engine implementation (232x232 -> 464x464 2x AMOLED).
#include "gfx.h"
#include "lib.h"
#include "pixfont.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

uint16_t gfx_col[P_COUNT];

/* Precomputed circular bezel chords [xa, xb) for VIEW_R = 113 around (116, 116) */
static int16_t s_xa[LH], s_xb[LH];

void gfx_init(void)
{
    gfx_col[P_BLACK]      = rgb565(0, 0, 0);
    gfx_col[P_BG]         = rgb565(18, 20, 42);
    gfx_col[P_BG2]        = rgb565(28, 32, 64);
    gfx_col[P_PANEL]      = rgb565(34, 42, 78);
    gfx_col[P_PANEL_HI]   = rgb565(56, 70, 118);
    gfx_col[P_PANEL_EDGE] = rgb565(126, 152, 214);
    gfx_col[P_INK]        = rgb565(14, 14, 26);
    gfx_col[P_WHITE]      = rgb565(252, 252, 255);
    gfx_col[P_CREAM]      = rgb565(248, 240, 218);
    gfx_col[P_GREY]       = rgb565(166, 176, 202);
    gfx_col[P_DGREY]      = rgb565(74, 82, 110);
    gfx_col[P_GOLD]       = rgb565(255, 216, 68);
    gfx_col[P_GOLD_DK]    = rgb565(186, 130, 22);
    gfx_col[P_GREEN]      = rgb565(72, 232, 124);
    gfx_col[P_GREEN_DK]   = rgb565(26, 132, 68);
    gfx_col[P_CYAN]       = rgb565(74, 230, 246);
    gfx_col[P_CYAN_DK]    = rgb565(24, 120, 148);
    gfx_col[P_RED]        = rgb565(238, 68, 76);
    gfx_col[P_RED_DK]     = rgb565(150, 28, 42);
    gfx_col[P_BLUE]       = rgb565(64, 144, 248);
    gfx_col[P_BLUE_DK]    = rgb565(28, 74, 162);
    gfx_col[P_PURPLE]     = rgb565(166, 94, 244);
    gfx_col[P_PURPLE_DK]  = rgb565(88, 42, 156);
    gfx_col[P_ORANGE]     = rgb565(248, 142, 48);
    gfx_col[P_ORANGE_DK]  = rgb565(172, 74, 18);
    gfx_col[P_TEAL]       = rgb565(46, 208, 184);
    gfx_col[P_TEAL_DK]    = rgb565(20, 114, 102);
    gfx_col[P_PIN_GOLD]   = rgb565(240, 196, 80);
    gfx_col[P_PIN_DK]     = rgb565(136, 96, 28);
    gfx_col[P_LABEL_BG]   = rgb565(242, 236, 222);
    gfx_col[P_LABEL_LN]   = rgb565(188, 182, 168);
    gfx_col[P_PINK]       = rgb565(246, 106, 178);
    gfx_col[P_PINK_DK]    = rgb565(168, 46, 114);

    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int r2 = VIEW_R * VIEW_R - dy * dy;
        if (r2 <= 0) {
            s_xa[y] = LW;
            s_xb[y] = 0;
        } else {
            int dx = (int)sqrtf((float)r2);
            int l = LC - dx;
            int r = LC + dx + 1;
            if (l < 0) l = 0;
            if (r > LW) r = LW;
            s_xa[y] = (int16_t)l;
            s_xb[y] = (int16_t)r;
        }
    }
}

void pset565(const band_t *B, int x, int y, uint16_t col)
{
    if (y < B->y0 || y >= B->y1 || x < 0 || x >= LW) return;
    B->px[(y - B->y0) * LWP + x] = col;
}

void hspan565(const band_t *B, int y, int x0, int x1, uint16_t col)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x0 < 0) x0 = 0;
    if (x1 > LW) x1 = LW;
    if (x0 >= x1) return;
    uint16_t *row = B->px + (y - B->y0) * LWP;
    for (int x = x0; x < x1; x++) row[x] = col;
}

void fill_rect565(const band_t *B, int x, int y, int w, int h, uint16_t col)
{
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LW ? LW : (x + w);
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int ry = y0; ry < y1; ry++) {
        uint16_t *row = B->px + (ry - B->y0) * LWP;
        for (int rx = x0; rx < x1; rx++) row[rx] = col;
    }
}

void fill_rect_alpha565(const band_t *B, int x, int y, int w, int h, uint16_t col, uint8_t alpha)
{
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LW ? LW : (x + w);
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int ry = y0; ry < y1; ry++) {
        uint16_t *row = B->px + (ry - B->y0) * LWP;
        for (int rx = x0; rx < x1; rx++) row[rx] = blend565(row[rx], col, alpha);
    }
}

void fill_grad_v565(const band_t *B, int x, int y, int w, int h, uint16_t c_top, uint16_t c_bot)
{
    if (h <= 0 || w <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LW ? LW : (x + w);
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    int denom = h > 1 ? (h - 1) : 1;
    for (int ry = y0; ry < y1; ry++) {
        uint8_t t = (uint8_t)(((ry - y) * 255) / denom);
        uint16_t col = lerp565(c_top, c_bot, t);
        uint16_t *row = B->px + (ry - B->y0) * LWP;
        for (int rx = x0; rx < x1; rx++) row[rx] = col;
    }
}

void shade_rect565(const band_t *B, int x, int y, int w, int h, uint8_t factor)
{
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LW ? LW : (x + w);
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int ry = y0; ry < y1; ry++) {
        uint16_t *row = B->px + (ry - B->y0) * LWP;
        for (int rx = x0; rx < x1; rx++) row[rx] = mul565(row[rx], factor);
    }
}

void shade_oval565(const band_t *B, int cx, int cy, int rx, int ry, uint8_t factor)
{
    if (rx <= 0 || ry <= 0 || cy + ry < B->y0 || cy - ry >= B->y1) return;
    int y0 = (cy - ry) < B->y0 ? B->y0 : (cy - ry);
    int y1 = (cy + ry) >= B->y1 ? (B->y1 - 1) : (cy + ry);
    int rx2 = rx * rx, ry2 = ry * ry;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int rem = ry2 - dy * dy;
        if (rem < 0) continue;
        int hw = (int)sqrtf((float)rem * (float)rx2 / (float)ry2 + 0.25f);
        int x0 = cx - hw < 0 ? 0 : cx - hw;
        int x1 = cx + hw + 1 > LW ? LW : cx + hw + 1;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = x0; x < x1; x++) row[x] = mul565(row[x], factor);
    }
}

/* Smooth quadratic-falloff additive RGB565 point-light bloom (lanterns, marquees, spotlights!) */
void add_glow565(const band_t *B, int cx, int cy, int r, uint8_t rr, uint8_t gg, uint8_t bb)
{
    if (r <= 1 || cy + r < B->y0 || cy - r >= B->y1 || cx + r < 0 || cx - r >= LW) return;
    int y0 = (cy - r) < B->y0 ? B->y0 : (cy - r);
    int y1 = (cy + r) >= B->y1 ? (B->y1 - 1) : (cy + r);
    int x0 = (cx - r) < 0 ? 0 : (cx - r);
    int x1 = (cx + r) >= LW ? (LW - 1) : (cx + r);
    int r2 = r * r;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int dy2 = dy * dy;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = x0; x <= x1; x++) {
            int dx = x - cx;
            int d2 = dx * dx + dy2;
            if (d2 >= r2) continue;
            /* Smooth quadratic falloff: ((r2 - d2) / r2)^2 in 0..256 */
            int lin = ((r2 - d2) * 256) / r2;
            int w = (lin * lin) >> 8;
            if (w <= 4) continue;
            row[x] = add565(row[x], (rr * w) >> 8, (gg * w) >> 8, (bb * w) >> 8);
        }
    }
}

void fill_circle565(const band_t *B, int cx, int cy, int r, uint16_t col)
{
    if (r <= 0 || cy + r < B->y0 || cy - r >= B->y1) return;
    int y0 = cy - r < B->y0 ? B->y0 : cy - r;
    int y1 = cy + r >= B->y1 ? B->y1 - 1 : cy + r;
    int r2 = r * r + r;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int rem = r2 - dy * dy;
        if (rem < 0) continue;
        int hw = (int)sqrtf((float)rem);
        hspan565(B, y, cx - hw, cx + hw + 1, col);
    }
}

void fill_oval565(const band_t *B, int cx, int cy, int rx, int ry, uint16_t col)
{
    if (rx <= 0 || ry <= 0 || cy + ry < B->y0 || cy - ry >= B->y1) return;
    int y0 = cy - ry < B->y0 ? B->y0 : cy - ry;
    int y1 = cy + ry >= B->y1 ? B->y1 - 1 : cy + ry;
    float rx2 = (float)(rx * rx), ry2 = (float)(ry * ry);
    for (int y = y0; y <= y1; y++) {
        float dy = (float)(y - cy);
        float t = 1.0f - (dy * dy) / (ry2 + 0.5f);
        if (t < 0.0f) continue;
        int hw = (int)(sqrtf(t * rx2) + 0.5f);
        hspan565(B, y, cx - hw, cx + hw + 1, col);
    }
}

void draw_line565(const band_t *B, int x0, int y0, int x1, int y1, uint16_t col)
{
    int miny = y0 < y1 ? y0 : y1;
    int maxy = y0 > y1 ? y0 : y1;
    if (maxy < B->y0 || miny >= B->y1) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (y0 >= B->y0 && y0 < B->y1 && x0 >= 0 && x0 < LW)
            B->px[(y0 - B->y0) * LWP + x0] = col;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col_idx)
{
    fill_rect565(B, x, y, w, h, gfx_col[col_idx < P_COUNT ? col_idx : 0]);
}

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t bg_idx, uint8_t edge_idx)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    uint16_t bg = gfx_col[bg_idx < P_COUNT ? bg_idx : 0];
    uint16_t ed = gfx_col[edge_idx < P_COUNT ? edge_idx : 0];
    uint16_t hi = lerp565(bg, C(P_WHITE), 40);
    draw_pill565(B, x, y, w, h, bg, ed, hi, false);
}

/* Plush rounded HD-2D cel-shaded button/card with soft shadow, ink rim, inner gradient & top specular sheen */
void draw_pill565(const band_t *B, int x, int y, int w, int h,
                  uint16_t fill, uint16_t edge, uint16_t hi, bool drop_shadow)
{
    if (w < 6 || h < 6 || y >= B->y1 + 3 || y + h + 3 <= B->y0) return;
    if (drop_shadow) {
        shade_rect565(B, x + 2, y + 2, w - 2, h, 128);
    }
    uint16_t ink = C(P_INK);
    /* Rounded 2px corner ink outline */
    fill_rect565(B, x + 2, y,     w - 4, h,     ink);
    fill_rect565(B, x + 1, y + 1, w - 2, h - 2, ink);
    fill_rect565(B, x,     y + 2, w,     h - 4, ink);
    /* Crisp inner colored rim */
    fill_rect565(B, x + 2, y + 1, w - 4, h - 2, edge);
    fill_rect565(B, x + 1, y + 2, w - 2, h - 4, edge);
    /* Smooth subtle vertical gradient body */
    uint16_t bot = mul565(fill, 198);
    fill_grad_v565(B, x + 2, y + 2, w - 4, h - 4, fill, bot);
    /* Top specular gloss strip */
    if (h >= 10) hspan565(B, y + 2, x + 4, x + w - 4, hi);
}

/* Translucent HD-2D dark glass HUD bar */
void draw_glass565(const band_t *B, int x, int y, int w, int h,
                   uint16_t tint, uint16_t edge, uint8_t alpha)
{
    if (w < 6 || h < 6 || y >= B->y1 || y + h <= B->y0) return;
    fill_rect_alpha565(B, x + 1, y + 1, w - 2, h - 2, tint, alpha);
    hspan565(B, y,         x + 2, x + w - 2, edge);
    hspan565(B, y + h - 1, x + 2, x + w - 2, edge);
    fill_rect565(B, x,         y + 2, 1, h - 4, edge);
    fill_rect565(B, x + w - 1, y + 2, 1, h - 4, edge);
    pset565(B, x + 1,     y + 1,     edge);
    pset565(B, x + w - 2, y + 1,     edge);
    pset565(B, x + 1,     y + h - 2, edge);
    pset565(B, x + w - 2, y + h - 2, edge);
    /* Subtle top glass reflection */
    fill_rect_alpha565(B, x + 3, y + 1, w - 6, 1, C(P_WHITE), 72);
}

int text_width(const char *s, int scale)
{
    if (!s || !*s) return 0;
    int n = (int)strlen(s);
    return (n * PIXFONT_ADV - 1) * scale;
}

void draw_text565(const band_t *B, const char *s, int x, int y, uint16_t col, int scale)
{
    if (!s || y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *s; s++, x += PIXFONT_ADV * scale) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            for (int c = 0; c < PIXFONT_W; c++) {
                if (bits & (1u << (4 - c)))
                    fill_rect565(B, x + c * scale, y + r * scale, scale, scale, col);
            }
        }
    }
}

void draw_text_outline565(const band_t *B, const char *s, int x, int y, uint16_t col, uint16_t rim, int scale)
{
    if (!s || y - 1 >= B->y1 || y + PIXFONT_H * scale + 1 <= B->y0) return;
    draw_text565(B, s, x - 1, y,     rim, scale);
    draw_text565(B, s, x + 1, y,     rim, scale);
    draw_text565(B, s, x,     y - 1, rim, scale);
    draw_text565(B, s, x,     y + 1, rim, scale);
    draw_text565(B, s, x,     y,     col, scale);
}

void draw_text(const band_t *B, const char *s, int x, int y, uint8_t col_idx, int scale)
{
    draw_text_outline565(B, s, x, y, gfx_col[col_idx < P_COUNT ? col_idx : P_WHITE], C(P_INK), scale);
}

void draw_label(const band_t *B, const char *s, int y, uint8_t col_idx, int scale)
{
    int w = text_width(s, scale);
    draw_text(B, s, LC - w / 2, y, col_idx, scale);
}

void draw_label_outline565(const band_t *B, const char *s, int y, uint16_t col, uint16_t rim, int scale)
{
    int w = text_width(s, scale);
    draw_text_outline565(B, s, LC - w / 2, y, col, rim, scale);
}

static int tiny_glyph(char ch, uint8_t rows[5])
{
    static const uint8_t DIG[10][5] = {
        {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
        {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},
    };
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch >= '0' && ch <= '9') { memcpy(rows, DIG[ch - '0'], 5); return 3; }
    switch (ch) {
    case 'A': { static const uint8_t g[5] = {2, 5, 7, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'B': { static const uint8_t g[5] = {6, 5, 6, 5, 6}; memcpy(rows, g, 5); return 3; }
    case 'C': { static const uint8_t g[5] = {7, 4, 4, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'D': { static const uint8_t g[5] = {6, 5, 5, 5, 6}; memcpy(rows, g, 5); return 3; }
    case 'E': { static const uint8_t g[5] = {7, 4, 6, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'F': { static const uint8_t g[5] = {7, 4, 6, 4, 4}; memcpy(rows, g, 5); return 3; }
    case 'G': { static const uint8_t g[5] = {7, 4, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'H': { static const uint8_t g[5] = {5, 5, 7, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'I': { static const uint8_t g[5] = {7, 2, 2, 2, 7}; memcpy(rows, g, 5); return 3; }
    case 'J': { static const uint8_t g[5] = {1, 1, 1, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'K': { static const uint8_t g[5] = {5, 5, 6, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'L': { static const uint8_t g[5] = {4, 4, 4, 4, 7}; memcpy(rows, g, 5); return 3; }
    case 'M': { static const uint8_t g[5] = {0x11, 0x1B, 0x15, 0x11, 0x11}; memcpy(rows, g, 5); return 5; }
    case 'N': { static const uint8_t g[5] = {0x09, 0x0D, 0x0B, 0x09, 0x09}; memcpy(rows, g, 5); return 4; }
    case 'O': { static const uint8_t g[5] = {7, 5, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'P': { static const uint8_t g[5] = {6, 5, 6, 4, 4}; memcpy(rows, g, 5); return 3; }
    case 'Q': { static const uint8_t g[5] = {7, 5, 5, 7, 1}; memcpy(rows, g, 5); return 3; }
    case 'R': { static const uint8_t g[5] = {6, 5, 6, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'S': { static const uint8_t g[5] = {7, 4, 7, 1, 7}; memcpy(rows, g, 5); return 3; }
    case 'T': { static const uint8_t g[5] = {7, 2, 2, 2, 2}; memcpy(rows, g, 5); return 3; }
    case 'U': { static const uint8_t g[5] = {5, 5, 5, 5, 7}; memcpy(rows, g, 5); return 3; }
    case 'V': { static const uint8_t g[5] = {5, 5, 5, 5, 2}; memcpy(rows, g, 5); return 3; }
    case 'W': { static const uint8_t g[5] = {0x11, 0x11, 0x15, 0x1B, 0x11}; memcpy(rows, g, 5); return 5; }
    case 'X': { static const uint8_t g[5] = {5, 5, 2, 5, 5}; memcpy(rows, g, 5); return 3; }
    case 'Y': { static const uint8_t g[5] = {5, 5, 2, 2, 2}; memcpy(rows, g, 5); return 3; }
    case 'Z': { static const uint8_t g[5] = {7, 1, 2, 4, 7}; memcpy(rows, g, 5); return 3; }
    case '/': { static const uint8_t g[5] = {1, 1, 2, 4, 4}; memcpy(rows, g, 5); return 3; }
    case '(': { static const uint8_t g[5] = {1, 2, 2, 2, 1}; memcpy(rows, g, 5); return 2; }
    case ')': { static const uint8_t g[5] = {2, 1, 1, 1, 2}; memcpy(rows, g, 5); return 2; }
    case '+': { static const uint8_t g[5] = {0, 2, 7, 2, 0}; memcpy(rows, g, 5); return 3; }
    case '!': { static const uint8_t g[5] = {1, 1, 1, 0, 1}; memcpy(rows, g, 5); return 1; }
    case '*': { static const uint8_t g[5] = {0, 5, 2, 5, 0}; memcpy(rows, g, 5); return 3; }
    case ':': { static const uint8_t g[5] = {0, 1, 0, 1, 0}; memcpy(rows, g, 5); return 1; }
    case '.': { static const uint8_t g[5] = {0, 0, 0, 0, 1}; memcpy(rows, g, 5); return 1; }
    case '-': { static const uint8_t g[5] = {0, 0, 7, 0, 0}; memcpy(rows, g, 5); return 3; }
    case '_': { static const uint8_t g[5] = {0, 0, 0, 0, 7}; memcpy(rows, g, 5); return 3; }
    case '%': { static const uint8_t g[5] = {0x11, 0x02, 0x04, 0x08, 0x11}; memcpy(rows, g, 5); return 5; }
    case ' ': { memset(rows, 0, 5); return 2; }
    default:  { static const uint8_t g[5] = {7, 1, 2, 0, 2}; memcpy(rows, g, 5); return 3; }
    }
}

int tiny_text_width(const char *s)
{
    if (!s || !*s) return 0;
    uint8_t rows[5];
    int w = 0;
    for (; *s; s++) {
        w += tiny_glyph(*s, rows);
        if (s[1]) w += 1;
    }
    return w;
}

void draw_tiny_text565(const band_t *B, const char *s, int x, int y, uint16_t col)
{
    if (!s || y >= B->y1 || y + 5 <= B->y0) return;
    uint8_t rows[5];
    for (; *s; s++) {
        int gw = tiny_glyph(*s, rows);
        for (int r = 0; r < 5; r++) {
            uint8_t bits = rows[r];
            if (!bits) continue;
            for (int c = 0; c < gw; c++) {
                if (bits & (1u << (gw - 1 - c))) pset565(B, x + c, y + r, col);
            }
        }
        x += gw + 1;
    }
}

void draw_tiny_text(const band_t *B, const char *s, int x, int y, uint8_t col_idx)
{
    draw_tiny_text565(B, s, x, y, gfx_col[col_idx < P_COUNT ? col_idx : P_WHITE]);
}

void draw_btn565(const band_t *B, int x, int y, int w, int h, uint16_t fill, uint16_t edge,
                 const char *txt, uint16_t tc)
{
    if (y >= B->y1 + 2 || y + h + 2 <= B->y0) return;
    uint16_t hi = lerp565(fill, C(P_WHITE), 92);
    draw_pill565(B, x, y, w, h, fill, edge, hi, true);
    if (txt && txt[0]) {
        int tw = text_width(txt, 1);
        draw_text_outline565(B, txt, x + (w - tw) / 2, y + (h - 7) / 2, tc, C(P_INK), 1);
    }
}

void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t bg_idx, uint8_t edge_idx,
              const char *txt, uint8_t tc_idx)
{
    draw_btn565(B, x, y, w, h,
                gfx_col[bg_idx < P_COUNT ? bg_idx : P_PANEL],
                gfx_col[edge_idx < P_COUNT ? edge_idx : P_PANEL_EDGE],
                txt,
                gfx_col[tc_idx < P_COUNT ? tc_idx : P_WHITE]);
}

/* Signature Octopath-style HD-2D Tilt-Shift horizontal soft focus at top/bottom diorama fringes! */
void hd2d_tilt_shift_band(const band_t *B, int top_blur_y, int bot_blur_y)
{
    uint16_t tmp[LW];
    for (int y = B->y0; y < B->y1; y++) {
        int passes = 0;
        if (y < top_blur_y) passes = (y < top_blur_y - 14) ? 2 : 1;
        else if (y > bot_blur_y) passes = (y > bot_blur_y + 14) ? 2 : 1;
        if (passes == 0) continue;

        uint16_t *row = B->px + (y - B->y0) * LWP;
        int xa = s_xa[y], xb = s_xb[y];
        if (xa + 2 >= xb) continue;
        for (int p = 0; p < passes; p++) {
            memcpy(tmp + xa, row + xa, (size_t)(xb - xa) * sizeof(uint16_t));
            for (int x = xa + 1; x < xb - 1; x++) {
                uint16_t a = tmp[x - 1], m = tmp[x], b = tmp[x + 1];
                uint32_t r = (((a >> 11) & 31u) + (((m >> 11) & 31u) << 1) + ((b >> 11) & 31u)) >> 2;
                uint32_t g = (((a >> 5)  & 63u) + (((m >> 5)  & 63u) << 1) + ((b >> 5)  & 63u)) >> 2;
                uint32_t bl = ((a & 31u) + ((m & 31u) << 1) + (b & 31u)) >> 2;
                row[x] = (uint16_t)((r << 11) | (g << 5) | bl);
            }
        }
    }
}

/* Soft atmospheric edge vignette + razor-sharp circular AMOLED bezel mask */
void hd2d_vignette_and_bezel(const band_t *B, bool vignette)
{
    const int vig_r0 = 88;
    const int vig_r0_2 = vig_r0 * vig_r0;
    const int vig_span = VIEW_R * VIEW_R - vig_r0_2;

    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int l = s_xa[y], r = s_xb[y];
        if (l >= r) {
            memset(row, 0, LW * sizeof(uint16_t));
            continue;
        }
        if (l > 0) memset(row, 0, (size_t)l * sizeof(uint16_t));
        if (r < LW) memset(row + r, 0, (size_t)(LW - r) * sizeof(uint16_t));

        if (vignette) {
            int dy = y - LC;
            int dy2 = dy * dy;
            for (int x = l; x < r; x++) {
                int dx = x - LC;
                int d2 = dx * dx + dy2;
                if (d2 > vig_r0_2) {
                    int f = 256 - ((d2 - vig_r0_2) * 68) / vig_span;
                    if (f < 186) f = 186;
                    if (f < 256) row[x] = mul565(row[x], (uint16_t)f);
                }
            }
        }
    }
}

/* Lush twilight-to-indigo HD-2D sky gradient + subtle bokeh lights for menus */
void draw_hd2d_backdrop(const band_t *B)
{
    fill_grad_v565(B, 0, 0, LW, 130, rgb565(18, 22, 54), rgb565(46, 30, 74));
    fill_grad_v565(B, 0, 130, LW, LH - 130, rgb565(46, 30, 74), rgb565(22, 18, 42));
    add_glow565(B, 56, 56, 36, 56, 36, 92);
    add_glow565(B, 178, 72, 34, 88, 44, 62);
    add_glow565(B, LC, 185, 48, 36, 58, 92);
}

static uint8_t  s_av_grid[CART_AVATAR_H][CART_AVATAR_W];
static uint32_t s_av_cache_dna = 0xFFFFFFFFu;
static uint8_t  s_av_cache_dir = 0xFFu;
static uint8_t  s_av_cache_wph = 0xFFu;

static void ensure_avatar_raster(const cart_avatar_t *av, uint8_t dir, uint8_t walk_phase)
{
    uint32_t dna = cart_avatar_pack(av);
    if (dna != s_av_cache_dna || dir != s_av_cache_dir || walk_phase != s_av_cache_wph) {
        cart_avatar_raster(av, dir, walk_phase, s_av_grid);
        s_av_cache_dna = dna;
        s_av_cache_dir = dir;
        s_av_cache_wph = walk_phase;
    }
}

void draw_avatar_sprite(const band_t *B, const cart_avatar_t *av, int x, int y,
                        uint8_t dir, uint8_t walk_phase, int scale)
{
    if (!av || scale < 1) return;
    int sh = CART_AVATAR_H * scale;
    if (y >= B->y1 || y + sh <= B->y0) return;

    ensure_avatar_raster(av, dir, walk_phase);

    uint16_t lut[AV_PX_COUNT];
    for (int t = 1; t < AV_PX_COUNT; t++) lut[t] = cart_av_token_rgb565(av, (uint8_t)t);

    if (scale == 1) {
        int gy0 = (B->y0 > y) ? (B->y0 - y) : 0;
        int gy1 = (B->y1 - y < CART_AVATAR_H) ? (B->y1 - y) : CART_AVATAR_H;
        for (int gy = gy0; gy < gy1; gy++) {
            uint16_t *row = B->px + (y + gy - B->y0) * LWP;
            const uint8_t *src = s_av_grid[gy];
            for (int gx = 0; gx < CART_AVATAR_W; gx++) {
                uint8_t tok = src[gx];
                if (tok == AV_PX_NONE) continue;
                int px = x + gx;
                if (px >= 0 && px < LW) row[px] = lut[tok];
            }
        }
        return;
    }

    for (int gy = 0; gy < CART_AVATAR_H; gy++) {
        int py = y + gy * scale;
        if (py >= B->y1 || py + scale <= B->y0) continue;
        for (int gx = 0; gx < CART_AVATAR_W; gx++) {
            uint8_t tok = s_av_grid[gy][gx];
            if (tok == AV_PX_NONE) continue;
            fill_rect565(B, x + gx * scale, py, scale, scale, lut[tok]);
        }
    }
}

void draw_avatar_portrait(const band_t *B, const cart_avatar_t *av, int x, int y)
{
    if (!av || y >= B->y1 || y + 20 <= B->y0) return;
    ensure_avatar_raster(av, AV_DIR_DOWN, 0);

    uint16_t lut[AV_PX_COUNT];
    for (int t = 1; t < AV_PX_COUNT; t++) lut[t] = cart_av_token_rgb565(av, (uint8_t)t);

    int y_off = (av->age == AV_AGE_KID) ? 6 : (av->age == AV_AGE_TEEN ? 2 : 0);
    for (int gy = 0; gy < 20; gy++) {
        int sy = gy * 2 + y_off;
        if (sy >= CART_AVATAR_H) break;
        int py = y + gy;
        if (py < B->y0 || py >= B->y1) continue;
        for (int gx = 0; gx < 24; gx++) {
            int sx = gx * 2;
            uint8_t tok = s_av_grid[sy][sx];
            if (tok == AV_PX_NONE && sx + 1 < CART_AVATAR_W) tok = s_av_grid[sy][sx + 1];
            if (tok == AV_PX_NONE && sy + 1 < CART_AVATAR_H) tok = s_av_grid[sy + 1][sx];
            if (tok == AV_PX_NONE) continue;
            pset565(B, x + gx, py, lut[tok]);
        }
    }
}
