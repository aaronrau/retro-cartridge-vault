// True-Color 16-Bit RGB565 HD-2D Graphics Engine (232x232 -> 464x464 2x AMOLED).
// Features real-time alpha cast shadows, radial additive point-light bloom, smooth gradients,
// tilt-shift depth-of-field softening, cel-shaded beveled UI pills, and outlined pixel text.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "cart_avatar.h"
#include "lib.h"

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

/* Fast integer RGB565 color math (zero float, ideal for ESP32-S3 240 MHz!) */
static inline uint16_t blend565(uint16_t dst, uint16_t src, uint8_t alpha)
{
    uint32_t a = alpha;
    uint32_t ia = 255u - a;
    uint32_t sr = (src >> 11) & 31u, sg = (src >> 5) & 63u, sb = src & 31u;
    uint32_t dr = (dst >> 11) & 31u, dg = (dst >> 5) & 63u, db = dst & 31u;
    uint32_t r = (sr * a + dr * ia + 127u) / 255u;
    uint32_t g = (sg * a + dg * ia + 127u) / 255u;
    uint32_t b = (sb * a + db * ia + 127u) / 255u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t mul565(uint16_t c, uint16_t factor)
{
    if (factor >= 256u) return c;
    uint32_t r = (((c >> 11) & 31u) * factor) >> 8;
    uint32_t g = (((c >> 5)  & 63u) * factor) >> 8;
    uint32_t b = ((c         & 31u) * factor) >> 8;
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

static inline uint16_t lerp565(uint16_t a, uint16_t b, uint8_t t)
{
    return blend565(a, b, t);
}

/* Rich semantic RGB565 color table (compatible with legacy P_* names while adding true HD-2D colors) */
enum {
    P_BLACK = 0,
    P_BG,
    P_BG2,
    P_PANEL,
    P_PANEL_HI,
    P_PANEL_EDGE,
    P_INK,
    P_WHITE,
    P_CREAM,
    P_GREY,
    P_DGREY,
    P_GOLD,
    P_GOLD_DK,
    P_GREEN,
    P_GREEN_DK,
    P_CYAN,
    P_CYAN_DK,
    P_RED,
    P_RED_DK,
    P_BLUE,
    P_BLUE_DK,
    P_PURPLE,
    P_PURPLE_DK,
    P_ORANGE,
    P_ORANGE_DK,
    P_TEAL,
    P_TEAL_DK,
    P_PIN_GOLD,
    P_PIN_DK,
    P_LABEL_BG,
    P_LABEL_LN,
    P_PINK,
    P_PINK_DK,
    P_COUNT
};

extern uint16_t gfx_col[P_COUNT];

#define C(idx) (gfx_col[(idx)])

void gfx_init(void);

/* Core RGB565 raster primitives */
void pset565(const band_t *B, int x, int y, uint16_t col);
void hspan565(const band_t *B, int y, int x0, int x1, uint16_t col);
void fill_rect565(const band_t *B, int x, int y, int w, int h, uint16_t col);
void fill_rect_alpha565(const band_t *B, int x, int y, int w, int h, uint16_t col, uint8_t alpha);
void fill_grad_v565(const band_t *B, int x, int y, int w, int h, uint16_t c_top, uint16_t c_bot);
void shade_rect565(const band_t *B, int x, int y, int w, int h, uint8_t factor);
void shade_oval565(const band_t *B, int cx, int cy, int rx, int ry, uint8_t factor);
void add_glow565(const band_t *B, int cx, int cy, int r, uint8_t rr, uint8_t gg, uint8_t bb);
void fill_circle565(const band_t *B, int cx, int cy, int r, uint16_t col);
void fill_oval565(const band_t *B, int cx, int cy, int rx, int ry, uint16_t col);
void draw_line565(const band_t *B, int x0, int y0, int x1, int y1, uint16_t col);

/* Legacy palette-index wrappers (mapped straight to true RGB565!) */
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col_idx);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t bg_idx, uint8_t edge_idx);

/* HD-2D Cel-Shaded Rounded Pills, Glass Cards & Typography */
void draw_pill565(const band_t *B, int x, int y, int w, int h,
                  uint16_t fill, uint16_t edge, uint16_t hi, bool drop_shadow);
void draw_glass565(const band_t *B, int x, int y, int w, int h,
                   uint16_t tint, uint16_t edge, uint8_t alpha);
int  text_width(const char *s, int scale);
void draw_text565(const band_t *B, const char *s, int x, int y, uint16_t col, int scale);
void draw_text_outline565(const band_t *B, const char *s, int x, int y, uint16_t col, uint16_t rim, int scale);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t col_idx, int scale);
void draw_label(const band_t *B, const char *s, int y, uint8_t col_idx, int scale);
void draw_label_outline565(const band_t *B, const char *s, int y, uint16_t col, uint16_t rim, int scale);
int  tiny_text_width(const char *s);
void draw_tiny_text565(const band_t *B, const char *s, int x, int y, uint16_t col);
void draw_tiny_text(const band_t *B, const char *s, int x, int y, uint8_t col_idx);
void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t bg_idx, uint8_t edge_idx,
              const char *txt, uint8_t tc_idx);
void draw_btn565(const band_t *B, int x, int y, int w, int h, uint16_t fill, uint16_t edge,
                 const char *txt, uint16_t tc);

/* HD-2D Post-Processing: Tilt-shift top/bottom DOF blur + atmospheric circular vignette & bezel clip */
void hd2d_tilt_shift_band(const band_t *B, int top_blur_y, int bot_blur_y);
void hd2d_vignette_and_bezel(const band_t *B, bool vignette);

/* HD-2D Twilight Sky Gradient Backdrop (for sleek menus, Avatar Studio & Party Hub) */
void draw_hd2d_backdrop(const band_t *B);

/* Draw our 24x30 true-color 3-tone HD-2D JRPG Avatar at 1x (24x30) or 2x (48x60) */
void draw_avatar_sprite(const band_t *B, const cart_avatar_t *av, int x, int y,
                        uint8_t dir, uint8_t walk_phase, int scale);
/* Draw a crisp 24x20 zoomed headshot portrait for compact HUD avatar buttons */
void draw_avatar_portrait(const band_t *B, const cart_avatar_t *av, int x, int y);
