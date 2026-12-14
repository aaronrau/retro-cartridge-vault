// Hero Story: 256-color pixel-art anime primitives, manga speech bubbles & bold outlined typography.
#include "gfx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pixfont.h"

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

/* Rounded-corner cel-shaded anime button/banner pill with ink drop shadow & top sheen */
void draw_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border, uint8_t hi)
{
    if (w < 4 || h < 4) return;
    /* Drop shadow */
    fill_rect(B, x + 2, y + 2, w - 2, h - 1, P_INK);
    /* Outer ink outline (clipped corners) */
    fill_rect(B, x + 1, y, w - 2, h, P_INK);
    fill_rect(B, x, y + 1, w, h - 2, P_INK);
    /* Border rim */
    fill_rect(B, x + 1, y + 1, w - 2, h - 2, border);
    /* Main fill */
    fill_rect(B, x + 2, y + 2, w - 4, h - 4, fill);
    /* Subtle 1px top highlight sheen */
    if (h >= 8) fill_rect(B, x + 3, y + 2, w - 6, 1, hi);
}

/* Crisp Japanese manga cream speech-bubble pill with bold dark ink frame & colored accent trim */
void draw_manga_bubble(const band_t *B, int x, int y, int w, int h, uint8_t accent)
{
    if (w < 6 || h < 6) return;
    fill_rect(B, x + 2, y + 2, w - 2, h - 1, P_INK);
    fill_rect(B, x + 1, y, w - 2, h, P_INK);
    fill_rect(B, x, y + 1, w, h - 2, P_INK);
    fill_rect(B, x + 1, y + 1, w - 2, h - 2, accent);
    fill_rect(B, x + 2, y + 2, w - 4, h - 4, P_CREAM);
    fill_rect(B, x + 3, y + 2, w - 6, 1, P_WHITE);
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

void draw_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c)
{
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { int t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y2 == y0 || y2 < B->y0 || y0 >= B->y1) return;
    int ya = y0 < B->y0 ? B->y0 : y0;
    int yb = y2 + 1 > B->y1 ? B->y1 : y2 + 1;
    for (int y = ya; y < yb; y++) {
        int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb;
        if (y < y1 && y1 != y0) xb = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
        else if (y2 != y1)      xb = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        else                    xb = x1;
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        int c0 = xa < 0 ? 0 : xa;
        int c1 = xb + 1 > LW ? LW : xb + 1;
        if (c0 < c1) memset(B->px + (y - B->y0) * LWP + c0, c, (size_t)(c1 - c0));
    }
}

/* Circular flashing QTE countdown timer rim around r = 72..74 */
void draw_arc_rim(const band_t *B, float frac, uint8_t col)
{
    if (frac <= 0.0f) return;
    if (frac > 1.0f) frac = 1.0f;
    int steps = (int)(frac * 180.0f);
    for (int i = 0; i < steps; i++) {
        float a = -1.5707963f + ((float)i / 180.0f) * 6.2831853f;
        float ca = cosf(a), sa = sinf(a);
        for (int r = 72; r <= 74; r++) {
            int x = LC + (int)lroundf(ca * (float)r);
            int y = LC + (int)lroundf(sa * (float)r);
            put_px(B, x, y, col);
        }
    }
}

/* Classic Japanese manga radial action speedlines framing the outer circular edge */
void draw_speedlines(const band_t *B, float phase, uint8_t col, int density)
{
    if (density < 8) density = 8;
    for (int i = 0; i < density; i++) {
        float a = ((float)i / (float)density) * 6.2831853f + phase * 0.22f;
        float ca = cosf(a), sa = sinf(a);
        int r0 = 54 + ((i * 19 + (int)(phase * 28.0f)) % 14);
        int x0 = LC + (int)(ca * (float)r0), y0 = LC + (int)(sa * (float)r0);
        int x1 = LC + (int)(ca * 76.0f),     y1 = LC + (int)(sa * 76.0f);
        draw_line(B, x0, y0, x1, y1, col);
    }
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

void draw_text_outline(const band_t *B, const char *s, int x, int y, uint8_t c, uint8_t out_c, int scale)
{
    draw_text(B, s, x - 1, y, out_c, scale);
    draw_text(B, s, x + 1, y, out_c, scale);
    draw_text(B, s, x, y - 1, out_c, scale);
    draw_text(B, s, x, y + 1, out_c, scale);
    draw_text(B, s, x, y, c, scale);
}

/* Bold anime arcade logo lettering with thick 2px ink outline, drop shadow & top-row sheen */
void draw_text_bold_outline(const band_t *B, const char *s, int x, int y, uint8_t c, uint8_t hi_c, uint8_t out_c, int scale)
{
    if (y - 2 >= B->y1 || y + PIXFONT_H * scale + 3 <= B->y0) return;
    /* Thick dark shadow & 8-way outline */
    static const int8_t OX[10] = {-2, -1, 0, 1, 2, -2, 2, -1, 0, 1};
    static const int8_t OY[10] = { 0, -2, -2, -2, 0, 2, 2, 3, 3, 3};
    for (int k = 0; k < 10; k++) draw_text(B, s, x + OX[k], y + OY[k], out_c, scale);
    draw_text(B, s, x - 1, y - 1, out_c, scale);
    draw_text(B, s, x + 1, y - 1, out_c, scale);
    draw_text(B, s, x - 1, y + 1, out_c, scale);
    draw_text(B, s, x + 1, y + 1, out_c, scale);
    /* Fill main body */
    draw_text(B, s, x, y, c, scale);
    /* Top-2-row specular anime logo highlight */
    int tx = x;
    for (; *s; s++, tx += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch >= 127) continue;
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < 2; r++) {
            int ry = y + r * scale;
            if (ry + scale <= B->y0 || ry >= B->y1) continue;
            uint8_t bits = g[r];
            for (int i = 0; i < PIXFONT_W; i++) {
                if ((bits >> (PIXFONT_W - 1 - i)) & 1)
                    fill_rect(B, tx + i * scale, ry, scale, scale, hi_c);
            }
        }
    }
}

void draw_text_center(const band_t *B, const char *s, int y, uint8_t c, int scale)
{
    int w = text_width(s, scale);
    draw_text_outline(B, s, LC - w / 2, y, c, P_INK, scale);
}
