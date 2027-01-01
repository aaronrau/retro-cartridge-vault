// NEON STRAY — Fast RGB565 3D Isometric Pixel-Art Graphics Engine.
#include "gfx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pixfont.h"

static uint16_t s_cx0[LH], s_cx1[LH];
static bool     s_inited;

void gfx_init(void)
{
    if (s_inited) return;
    for (int y = 0; y < LH; y++) {
        float dy = (float)y + 0.5f - (float)LC;
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0.0f) {
            s_cx0[y] = LW;
            s_cx1[y] = 0;
        } else {
            float dx = sqrtf(d2);
            int a = (int)floorf((float)LC - dx);
            int b = (int)ceilf((float)LC + dx);
            if (a < 0) a = 0;
            if (b > LW) b = LW;
            s_cx0[y] = (uint16_t)a;
            s_cx1[y] = (uint16_t)b;
        }
    }
    s_inited = true;
}

void gfx_pset(const band_t *B, int x, int y, uint16_t col)
{
    if (y < B->y0 || y >= B->y1 || (unsigned)x >= (unsigned)LW) return;
    B->px[(y - B->y0) * LWP + x] = col;
}

void gfx_pset_alpha(const band_t *B, int x, int y, uint16_t col, uint8_t alpha)
{
    if (y < B->y0 || y >= B->y1 || (unsigned)x >= (unsigned)LW) return;
    uint16_t *p = &B->px[(y - B->y0) * LWP + x];
    *p = blend565(*p, col, alpha);
}

void gfx_hspan(const band_t *B, int y, int x0, int x1, uint16_t col)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x0 < 0) x0 = 0;
    if (x1 > LW) x1 = LW;
    if (x0 >= x1) return;
    uint16_t *row = B->px + (y - B->y0) * LWP;
    for (int x = x0; x < x1; x++) row[x] = col;
}

void gfx_hspan_alpha(const band_t *B, int y, int x0, int x1, uint16_t col, uint8_t alpha)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x0 < 0) x0 = 0;
    if (x1 > LW) x1 = LW;
    if (x0 >= x1) return;
    uint16_t *row = B->px + (y - B->y0) * LWP;
    for (int x = x0; x < x1; x++) row[x] = blend565(row[x], col, alpha);
}

void gfx_fill_rect(const band_t *B, int x, int y, int w, int h, uint16_t col)
{
    if (w <= 0 || h <= 0) return;
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    for (int py = y0; py < y1; py++) gfx_hspan(B, py, x, x + w, col);
}

void gfx_fill_rect_alpha(const band_t *B, int x, int y, int w, int h, uint16_t col, uint8_t alpha)
{
    if (w <= 0 || h <= 0) return;
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    for (int py = y0; py < y1; py++) gfx_hspan_alpha(B, py, x, x + w, col, alpha);
}

void gfx_fill_circle(const band_t *B, int cx, int cy, int r, uint16_t col)
{
    if (r <= 0) { gfx_pset(B, cx, cy, col); return; }
    int y0 = cy - r < B->y0 ? B->y0 : cy - r;
    int y1 = cy + r + 1 > B->y1 ? B->y1 : cy + r + 1;
    int rr = r * r + r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int rem = rr - dy * dy;
        if (rem < 0) continue;
        int dx = (int)sqrtf((float)rem);
        gfx_hspan(B, y, cx - dx, cx + dx + 1, col);
    }
}

void gfx_fill_oval(const band_t *B, int cx, int cy, int rx, int ry, uint16_t col)
{
    if (rx <= 0 || ry <= 0) return;
    int y0 = cy - ry < B->y0 ? B->y0 : cy - ry;
    int y1 = cy + ry + 1 > B->y1 ? B->y1 : cy + ry + 1;
    float iry = 1.0f / (float)ry;
    for (int y = y0; y < y1; y++) {
        float ny = ((float)(y - cy)) * iry;
        float t = 1.0f - ny * ny;
        if (t < 0.0f) continue;
        int dx = (int)(sqrtf(t) * (float)rx + 0.45f);
        gfx_hspan(B, y, cx - dx, cx + dx + 1, col);
    }
}

void gfx_fill_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t col)
{
    /* Sort vertices ascending by y */
    if (y0 > y1) { int tx = x0, ty = y0; x0 = x1; y0 = y1; x1 = tx; y1 = ty; }
    if (y1 > y2) { int tx = x1, ty = y1; x1 = x2; y1 = y2; x2 = tx; y2 = ty; }
    if (y0 > y1) { int tx = x0, ty = y0; x0 = x1; y0 = y1; x1 = tx; y1 = ty; }
    if (y2 < B->y0 || y0 >= B->y1) return;
    if (y0 == y2) {
        int xa = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
        int xb = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
        gfx_hspan(B, y0, xa, xb + 1, col);
        return;
    }
    int min_y = y0 < B->y0 ? B->y0 : y0;
    int max_y = y2 >= B->y1 ? B->y1 - 1 : y2;
    for (int y = min_y; y <= max_y; y++) {
        int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb;
        if (y < y1) {
            xb = (y1 != y0) ? (x0 + (x1 - x0) * (y - y0) / (y1 - y0)) : x1;
        } else {
            xb = (y2 != y1) ? (x1 + (x2 - x1) * (y - y1) / (y2 - y1)) : x1;
        }
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        gfx_hspan(B, y, xa, xb + 1, col);
    }
}

void gfx_shade_oval(const band_t *B, int cx, int cy, int rx, int ry, uint8_t darkness)
{
    if (rx <= 0 || ry <= 0) return;
    int y0 = cy - ry < B->y0 ? B->y0 : cy - ry;
    int y1 = cy + ry + 1 > B->y1 ? B->y1 : cy + ry + 1;
    float iry = 1.0f / (float)ry;
    uint16_t fac = (uint16_t)(256u - darkness);
    for (int y = y0; y < y1; y++) {
        float ny = ((float)(y - cy)) * iry;
        float t = 1.0f - ny * ny;
        if (t < 0.0f) continue;
        int dx = (int)(sqrtf(t) * (float)rx + 0.45f);
        int x0 = cx - dx < 0 ? 0 : cx - dx;
        int x1 = cx + dx + 1 > LW ? LW : cx + dx + 1;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = x0; x < x1; x++) row[x] = mul565(row[x], fac);
    }
}

void gfx_ring(const band_t *B, int cx, int cy, int r, uint16_t col)
{
    if (r < 1) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_pset(B, cx + x, cy + y, col); gfx_pset(B, cx + y, cy + x, col);
        gfx_pset(B, cx - y, cy + x, col); gfx_pset(B, cx - x, cy + y, col);
        gfx_pset(B, cx - x, cy - y, col); gfx_pset(B, cx - y, cy - x, col);
        gfx_pset(B, cx + y, cy - x, col); gfx_pset(B, cx + x, cy - y, col);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x + 1); }
    }
}

void gfx_line(const band_t *B, int x0, int y0, int x1, int y1, uint16_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pset(B, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Fast pixel-art tapered capsule between (x0,y0) radius r0 and (x1,y1) radius r1 */
void gfx_capsule(const band_t *B, float x0, float y0, float x1, float y1, float r0, float r1, uint16_t col)
{
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    if (len2 < 0.25f) {
        gfx_fill_circle(B, (int)(x0 + 0.5f), (int)(y0 + 0.5f), (int)(r0 > r1 ? r0 + 0.3f : r1 + 0.3f), col);
        return;
    }
    float rmax = r0 > r1 ? r0 : r1;
    int min_y = (int)floorf((y0 < y1 ? y0 : y1) - rmax - 0.5f);
    int max_y = (int)ceilf((y0 > y1 ? y0 : y1) + rmax + 0.5f);
    if (max_y < B->y0 || min_y >= B->y1) return;
    if (min_y < B->y0) min_y = B->y0;
    if (max_y >= B->y1) max_y = B->y1 - 1;

    int min_x = (int)floorf((x0 < x1 ? x0 : x1) - rmax - 0.5f);
    int max_x = (int)ceilf((x0 > x1 ? x0 : x1) + rmax + 0.5f);
    if (min_x < 0) min_x = 0;
    if (max_x >= LW) max_x = LW - 1;
    if (min_x > max_x) return;

    float ilen2 = 1.0f / len2;
    float dvx = vx * ilen2, dvy = vy * ilen2;
    float dr = r1 - r0;

    for (int y = min_y; y <= max_y; y++) {
        float py = (float)y + 0.5f - y0;
        float hy = py * dvy;
        float px = (float)min_x + 0.5f - x0;
        float h_raw = px * dvx + hy;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = min_x; x <= max_x; x++, px += 1.0f, h_raw += dvx) {
            float h = h_raw < 0.0f ? 0.0f : (h_raw > 1.0f ? 1.0f : h_raw);
            float dx = px - vx * h;
            float dy = py - vy * h;
            float r = r0 + dr * h;
            if (dx * dx + dy * dy <= r * r) {
                row[x] = col;
            }
        }
    }
}

void gfx_capsule_outlined(const band_t *B, float x0, float y0, float x1, float y1,
                          float r0, float r1, uint16_t fill, uint16_t outline)
{
    gfx_capsule(B, x0, y0, x1, y1, r0 + 0.95f, r1 + 0.95f, outline);
    gfx_capsule(B, x0, y0, x1, y1, r0, r1, fill);
}

void gfx_add_glow(const band_t *B, int cx, int cy, int rad, uint8_t r8, uint8_t g8, uint8_t b8)
{
    if (rad <= 0) return;
    int y0 = cy - rad < B->y0 ? B->y0 : cy - rad;
    int y1 = cy + rad + 1 > B->y1 ? B->y1 : cy + rad + 1;
    if (y0 >= y1) return;
    int x0 = cx - rad < 0 ? 0 : cx - rad;
    int x1 = cx + rad + 1 > LW ? LW : cx + rad + 1;
    if (x0 >= x1) return;
    int rr = rad * rad;
    uint32_t inv_rr = (255u << 16) / (uint32_t)rr; /* Zero division in inner pixel loop! */
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int rem_y = rr - dy * dy;
        if (rem_y <= 0) continue;
        uint16_t *row = B->px + (y - B->y0) * LWP;
        for (int x = x0; x < x1; x++) {
            int dx = x - cx;
            int rem = rem_y - dx * dx;
            if (rem <= 0) continue;
            uint32_t w = ((uint32_t)rem * inv_rr) >> 16;
            w = (w * w) >> 8;
            if (!w) continue;
            row[x] = add565(row[x], (int)((r8 * w) >> 8), (int)((g8 * w) >> 8), (int)((b8 * w) >> 8));
        }
    }
}

/* Crisp 2:1 isometric diamond top face centered at (cx, cy) with half-width hw, half-height hh */
void gfx_iso_diamond(const band_t *B, int cx, int cy, int hw, int hh, uint16_t col, uint16_t rim)
{
    int y0 = cy - hh < B->y0 ? B->y0 : cy - hh;
    int y1 = cy + hh + 1 > B->y1 ? B->y1 : cy + hh + 1;
    for (int y = y0; y < y1; y++) {
        int dy = abs(y - cy);
        int span = (hh > 0) ? (hw * (hh - dy) / hh) : hw;
        int xa = cx - span;
        int xb = cx + span + 1;
        gfx_hspan(B, y, xa, xb, col);
        if (rim != col) {
            if (y <= cy) {
                gfx_pset(B, xa, y, rim);
                gfx_pset(B, xb - 1, y, rim);
            }
        }
    }
}

/* Left-facing vertical extruded wall of an isometric block: x in [cx-hw .. cx], top edge slopes down from (cx-hw, cy) to (cx, cy+hh) */
void gfx_iso_left_face(const band_t *B, int cx, int cy, int hw, int hh, int h_px, uint16_t top_c, uint16_t bot_c)
{
    if (h_px <= 0 || hw <= 0) return;
    int top_min = cy;
    int bot_max = cy + hh + h_px;
    if (bot_max < B->y0 || top_min >= B->y1) return;
    int y0 = top_min < B->y0 ? B->y0 : top_min;
    int y1 = bot_max > B->y1 ? B->y1 : bot_max;
    for (int y = y0; y < y1; y++) {
        /* For a given pixel row y, determine x range inside parallelogram:
         * top edge:  y_top(x) = cy + (x - (cx - hw)) * hh / hw
         * bot edge:  y_bot(x) = y_top(x) + h_px
         * Solve for x:
         *   y >= y_top(x)  => x <= cx - hw + (y - cy) * hw / hh
         *   y <  y_bot(x)  => x >= cx - hw + (y - cy - h_px) * hw / hh */
        int xa = (y - cy - h_px <= 0) ? (cx - hw) : (cx - hw + ((y - cy - h_px) * hw + hh - 1) / hh);
        int xb = (y - cy >= hh)       ? cx        : (cx - hw + (y - cy) * hw / hh + 1);
        if (xa < cx - hw) xa = cx - hw;
        if (xb > cx + 1) xb = cx + 1;
        if (xa >= xb) continue;
        int t = (y - cy) * 255 / (hh + h_px + 1);
        if (t < 0) t = 0; else if (t > 255) t = 255;
        uint16_t c = blend565(top_c, bot_c, (uint8_t)t);
        gfx_hspan(B, y, xa, xb, c);
    }
}

/* Right-facing vertical extruded wall of an isometric block: x in [cx .. cx+hw], top edge slopes up from (cx, cy+hh) to (cx+hw, cy) */
void gfx_iso_right_face(const band_t *B, int cx, int cy, int hw, int hh, int h_px, uint16_t top_c, uint16_t bot_c)
{
    if (h_px <= 0 || hw <= 0) return;
    int top_min = cy;
    int bot_max = cy + hh + h_px;
    if (bot_max < B->y0 || top_min >= B->y1) return;
    int y0 = top_min < B->y0 ? B->y0 : top_min;
    int y1 = bot_max > B->y1 ? B->y1 : bot_max;
    for (int y = y0; y < y1; y++) {
        /* top edge: y_top(x) = cy + (cx + hw - x) * hh / hw
         * bot edge: y_bot(x) = y_top(x) + h_px
         *   y >= y_top(x) => x >= cx + hw - (y - cy) * hw / hh
         *   y <  y_bot(x) => x <= cx + hw - (y - cy - h_px) * hw / hh */
        int xa = (y - cy >= hh)       ? cx        : (cx + hw - (y - cy) * hw / hh);
        int xb = (y - cy - h_px <= 0) ? (cx + hw) : (cx + hw - (y - cy - h_px) * hw / hh);
        if (xa < cx) xa = cx;
        if (xb > cx + hw) xb = cx + hw;
        if (xa > xb) continue;
        int t = (y - cy) * 255 / (hh + h_px + 1);
        if (t < 0) t = 0; else if (t > 255) t = 255;
        uint16_t c = blend565(top_c, bot_c, (uint8_t)t);
        gfx_hspan(B, y, xa, xb + 1, c);
    }
}

void gfx_glass_pill(const band_t *B, int x, int y, int w, int h, uint16_t fill, uint16_t border, uint8_t alpha)
{
    if (w < 4 || h < 4) return;
    gfx_fill_rect_alpha(B, x + 1, y + 1, w - 2, h - 2, fill, alpha);
    gfx_hspan(B, y,         x + 2, x + w - 2, border);
    gfx_hspan(B, y + h - 1, x + 2, x + w - 2, border);
    for (int py = y + 1; py < y + h - 1; py++) {
        gfx_pset(B, x,         py, border);
        gfx_pset(B, x + w - 1, py, border);
    }
}

int gfx_text_width(const char *s, int scale)
{
    if (!s || !s[0]) return 0;
    if (scale < 1) scale = 1;
    int n = (int)strlen(s);
    return n * 6 * scale - scale;
}

void gfx_text(const band_t *B, const char *s, int x, int y, uint16_t col, int scale)
{
    if (!s) return;
    if (scale < 1) scale = 1;
    int cx = x;
    for (; *s; s++, cx += 6 * scale) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < 7; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            int py0 = y + r * scale;
            if (py0 + scale <= B->y0 || py0 >= B->y1) continue;
            for (int c = 0; c < 5; c++) {
                if (bits & (1u << (4 - c))) {
                    gfx_fill_rect(B, cx + c * scale, py0, scale, scale, col);
                }
            }
        }
    }
}

void gfx_text_centered(const band_t *B, const char *s, int cx, int y, uint16_t col, int scale)
{
    int w = gfx_text_width(s, scale);
    gfx_text(B, s, cx - w / 2, y, col, scale);
}

void gfx_apply_circle_mask(const band_t *B)
{
    if (!s_inited) gfx_init();
    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int xa = s_cx0[y], xb = s_cx1[y];
        for (int x = 0; x < xa; x++) row[x] = 0;
        for (int x = xb; x < LW; x++) row[x] = 0;
    }
}
