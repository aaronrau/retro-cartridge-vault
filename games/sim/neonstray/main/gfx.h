// NEON STRAY — Fast RGB565 3D Isometric Pixel-Art Graphics Primitives (232x232 -> 464x464).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

static inline uint16_t blend565(uint16_t dst, uint16_t src, uint8_t alpha)
{
    uint32_t a = alpha, ia = 255u - a;
    uint32_t sr = (src >> 11) & 31u, sg = (src >> 5) & 63u, sb = src & 31u;
    uint32_t dr = (dst >> 11) & 31u, dg = (dst >> 5) & 63u, db = dst & 31u;
    uint32_t r = (sr * a + dr * ia + 127u) / 255u;
    uint32_t g = (sg * a + dg * ia + 127u) / 255u;
    uint32_t b = (sb * a + db * ia + 127u) / 255u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t add565(uint16_t dst, int dr8, int dg8, int db8)
{
    int r = (int)((dst >> 11) & 31u) + (dr8 >> 3);
    int g = (int)((dst >> 5)  & 63u) + (dg8 >> 2);
    int b = (int)(dst         & 31u) + (db8 >> 3);
    if (r > 31) r = 31; else if (r < 0) r = 0;
    if (g > 63) g = 63; else if (g < 0) g = 0;
    if (b > 31) b = 31; else if (b < 0) b = 0;
    return (uint16_t)(((uint32_t)r << 11) | ((uint32_t)g << 5) | (uint32_t)b);
}

static inline uint16_t mul565(uint16_t c, uint16_t factor)
{
    if (factor >= 256u) return c;
    uint32_t r = (((c >> 11) & 31u) * factor) >> 8;
    uint32_t g = (((c >> 5)  & 63u) * factor) >> 8;
    uint32_t b = ((c         & 31u) * factor) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

void gfx_init(void);
void gfx_pset(const band_t *B, int x, int y, uint16_t col);
void gfx_pset_alpha(const band_t *B, int x, int y, uint16_t col, uint8_t alpha);
void gfx_hspan(const band_t *B, int y, int x0, int x1, uint16_t col);
void gfx_hspan_alpha(const band_t *B, int y, int x0, int x1, uint16_t col, uint8_t alpha);
void gfx_fill_rect(const band_t *B, int x, int y, int w, int h, uint16_t col);
void gfx_fill_rect_alpha(const band_t *B, int x, int y, int w, int h, uint16_t col, uint8_t alpha);
void gfx_fill_circle(const band_t *B, int cx, int cy, int r, uint16_t col);
void gfx_fill_oval(const band_t *B, int cx, int cy, int rx, int ry, uint16_t col);
void gfx_fill_tri(const band_t *B, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t col);
void gfx_shade_oval(const band_t *B, int cx, int cy, int rx, int ry, uint8_t darkness);
void gfx_ring(const band_t *B, int cx, int cy, int r, uint16_t col);
void gfx_line(const band_t *B, int x0, int y0, int x1, int y1, uint16_t col);
void gfx_capsule(const band_t *B, float x0, float y0, float x1, float y1, float r0, float r1, uint16_t col);
void gfx_capsule_outlined(const band_t *B, float x0, float y0, float x1, float y1,
                          float r0, float r1, uint16_t fill, uint16_t outline);
void gfx_add_glow(const band_t *B, int cx, int cy, int rad, uint8_t r8, uint8_t g8, uint8_t b8);
void gfx_iso_diamond(const band_t *B, int cx, int cy, int hw, int hh, uint16_t col, uint16_t rim);
void gfx_iso_left_face(const band_t *B, int cx, int cy, int hw, int hh, int h_px, uint16_t top_c, uint16_t bot_c);
void gfx_iso_right_face(const band_t *B, int cx, int cy, int hw, int hh, int h_px, uint16_t top_c, uint16_t bot_c);
void gfx_glass_pill(const band_t *B, int x, int y, int w, int h, uint16_t fill, uint16_t border, uint8_t alpha);
void gfx_text(const band_t *B, const char *s, int x, int y, uint16_t col, int scale);
void gfx_text_centered(const band_t *B, const char *s, int cx, int y, uint16_t col, int scale);
int  gfx_text_width(const char *s, int scale);
void gfx_apply_circle_mask(const band_t *B);
