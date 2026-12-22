// BOMB BLITZ — 232x232 256-Color 16-Bit Retro Pixel-Art Renderer (Dual-Core Band Safe!).
#include "game_int.h"
#include "pixfont.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

uint16_t bblz_palette[256];
uint8_t  bblz_xa[LH];
uint8_t  bblz_xb[LH];

enum {
    C_BLACK   = 0,
    C_INK     = 1,
    C_BG      = 2,
    C_PANEL   = 3,
    C_EDGE    = 4,
    C_STEEL   = 5,
    C_SILVER  = 6,
    C_WHITE   = 7,

    /* Theme-synced dynamic tiles */
    C_FLR_A   = 10,
    C_FLR_B   = 11,
    C_FLR_SH  = 12,
    C_FLR_HI  = 13,

    C_HRD_HI  = 16,
    C_HRD_TOP = 17,
    C_HRD_MID = 18,
    C_HRD_FRT = 19,
    C_HRD_DK  = 20,
    C_HRD_ACC = 21,

    C_SFT_HI  = 22,
    C_SFT_MAIN= 23,
    C_SFT_MID = 24,
    C_SFT_DK  = 25,
    C_SFT_MRT = 26,
    C_CRUMBLE = 27,

    /* 4 Multiplayer Bombers */
    C_P1_HI   = 30,
    C_P1_DK   = 31,
    C_P1_ACC  = 32,
    C_SKIN    = 33,
    C_P2_HI   = 34,
    C_P2_DK   = 35,
    C_P2_ACC  = 36,
    C_P3_HI   = 37,
    C_P3_DK   = 38,
    C_P4_HI   = 39,
    C_P4_DK   = 40,

    /* Fire & Bombs */
    C_FLM_W   = 41,
    C_FLM_Y   = 42,
    C_FLM_O   = 43,
    C_GOLD    = 44,
    C_FLM_R   = 45,
    C_BMB_DK  = 46,
    C_BMB_HI  = 47,

    /* UI, Power-ups, Monsters */
    C_CYAN    = 48,
    C_CYAN_M  = 49,
    C_CYAN_DK = 50,
    C_GRN     = 51,
    C_GRN_DK  = 52,
    C_RED     = 53,
    C_RED_DK  = 54,
    C_PURP    = 55,
    C_PURP_DK = 56,
    C_GOLD_DK = 57,
    C_CREAM   = 58,
    C_BALLOM  = 59,
    C_SLIME   = 60,
    C_RIM     = 61,
    C_ALERT   = 62,
    C_PORTAL  = 63,
};

static inline uint16_t rgb565(int r, int g, int b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

static struct {
    int shake_x, shake_y;
    int tick_frame;
    bool blink;
    bool fast_blink;
} D;

void draw_sync_theme_palette(void)
{
    switch (G.theme % THEME_COUNT) {
    default:
    case THEME_CLASSIC:
        bblz_palette[C_FLR_A]    = rgb565(56, 184, 92);
        bblz_palette[C_FLR_B]    = rgb565(44, 158, 76);
        bblz_palette[C_FLR_SH]   = rgb565(28, 112, 54);
        bblz_palette[C_FLR_HI]   = rgb565(88, 212, 116);
        bblz_palette[C_HRD_HI]   = rgb565(212, 224, 240);
        bblz_palette[C_HRD_TOP]  = rgb565(146, 162, 186);
        bblz_palette[C_HRD_MID]  = rgb565(104, 120, 146);
        bblz_palette[C_HRD_FRT]  = rgb565(72, 84, 108);
        bblz_palette[C_HRD_DK]   = rgb565(36, 44, 62);
        bblz_palette[C_HRD_ACC]  = rgb565(184, 198, 220);
        bblz_palette[C_SFT_HI]   = rgb565(242, 164, 96);
        bblz_palette[C_SFT_MAIN] = rgb565(214, 118, 54);
        bblz_palette[C_SFT_MID]  = rgb565(172, 86, 36);
        bblz_palette[C_SFT_DK]   = rgb565(118, 54, 22);
        bblz_palette[C_SFT_MRT]  = rgb565(76, 34, 18);
        break;
    case THEME_LAVA:
        bblz_palette[C_FLR_A]    = rgb565(76, 58, 66);
        bblz_palette[C_FLR_B]    = rgb565(58, 44, 52);
        bblz_palette[C_FLR_SH]   = rgb565(38, 28, 34);
        bblz_palette[C_FLR_HI]   = rgb565(255, 114, 36);
        bblz_palette[C_HRD_HI]   = rgb565(176, 128, 96);
        bblz_palette[C_HRD_TOP]  = rgb565(114, 78, 66);
        bblz_palette[C_HRD_MID]  = rgb565(78, 52, 48);
        bblz_palette[C_HRD_FRT]  = rgb565(52, 34, 36);
        bblz_palette[C_HRD_DK]   = rgb565(28, 18, 22);
        bblz_palette[C_HRD_ACC]  = rgb565(255, 132, 32);
        bblz_palette[C_SFT_HI]   = rgb565(244, 186, 102);
        bblz_palette[C_SFT_MAIN] = rgb565(198, 132, 62);
        bblz_palette[C_SFT_MID]  = rgb565(148, 92, 42);
        bblz_palette[C_SFT_DK]   = rgb565(96, 56, 26);
        bblz_palette[C_SFT_MRT]  = rgb565(58, 32, 18);
        break;
    case THEME_ICE:
        bblz_palette[C_FLR_A]    = rgb565(108, 186, 236);
        bblz_palette[C_FLR_B]    = rgb565(84, 158, 214);
        bblz_palette[C_FLR_SH]   = rgb565(56, 116, 174);
        bblz_palette[C_FLR_HI]   = rgb565(198, 238, 255);
        bblz_palette[C_HRD_HI]   = rgb565(232, 248, 255);
        bblz_palette[C_HRD_TOP]  = rgb565(132, 198, 240);
        bblz_palette[C_HRD_MID]  = rgb565(82, 142, 198);
        bblz_palette[C_HRD_FRT]  = rgb565(48, 96, 154);
        bblz_palette[C_HRD_DK]   = rgb565(24, 52, 98);
        bblz_palette[C_HRD_ACC]  = rgb565(255, 255, 255);
        bblz_palette[C_SFT_HI]   = rgb565(244, 252, 255);
        bblz_palette[C_SFT_MAIN] = rgb565(184, 224, 248);
        bblz_palette[C_SFT_MID]  = rgb565(132, 184, 224);
        bblz_palette[C_SFT_DK]   = rgb565(82, 132, 184);
        bblz_palette[C_SFT_MRT]  = rgb565(48, 86, 136);
        break;
    case THEME_NEON:
        bblz_palette[C_FLR_A]    = rgb565(34, 30, 74);
        bblz_palette[C_FLR_B]    = rgb565(24, 20, 56);
        bblz_palette[C_FLR_SH]   = rgb565(14, 12, 36);
        bblz_palette[C_FLR_HI]   = rgb565(64, 224, 255);
        bblz_palette[C_HRD_HI]   = rgb565(174, 114, 255);
        bblz_palette[C_HRD_TOP]  = rgb565(92, 56, 162);
        bblz_palette[C_HRD_MID]  = rgb565(64, 38, 124);
        bblz_palette[C_HRD_FRT]  = rgb565(40, 24, 86);
        bblz_palette[C_HRD_DK]   = rgb565(20, 12, 46);
        bblz_palette[C_HRD_ACC]  = rgb565(56, 238, 255);
        bblz_palette[C_SFT_HI]   = rgb565(255, 214, 86);
        bblz_palette[C_SFT_MAIN] = rgb565(234, 146, 36);
        bblz_palette[C_SFT_MID]  = rgb565(184, 96, 24);
        bblz_palette[C_SFT_DK]   = rgb565(118, 52, 18);
        bblz_palette[C_SFT_MRT]  = rgb565(66, 24, 16);
        break;
    }
    G.pal_gen++;
}

void draw_init(void)
{
    memset(bblz_palette, 0, sizeof(bblz_palette));

    bblz_palette[C_BLACK]   = rgb565(0, 0, 0);
    bblz_palette[C_INK]     = rgb565(11, 13, 24);
    bblz_palette[C_BG]      = rgb565(18, 22, 40);
    bblz_palette[C_PANEL]   = rgb565(28, 36, 62);
    bblz_palette[C_EDGE]    = rgb565(68, 86, 130);
    bblz_palette[C_STEEL]   = rgb565(112, 128, 164);
    bblz_palette[C_SILVER]  = rgb565(192, 206, 230);
    bblz_palette[C_WHITE]   = rgb565(255, 255, 255);

    bblz_palette[C_CRUMBLE] = rgb565(255, 238, 178);

    bblz_palette[C_P1_HI]   = rgb565(248, 250, 255);
    bblz_palette[C_P1_DK]   = rgb565(172, 194, 226);
    bblz_palette[C_P1_ACC]  = rgb565(42, 232, 255);
    bblz_palette[C_SKIN]    = rgb565(255, 204, 154);
    bblz_palette[C_P2_HI]   = rgb565(244, 62, 68);
    bblz_palette[C_P2_DK]   = rgb565(158, 24, 34);
    bblz_palette[C_P2_ACC]  = rgb565(255, 218, 56);
    bblz_palette[C_P3_HI]   = rgb565(56, 138, 255);
    bblz_palette[C_P3_DK]   = rgb565(24, 68, 160);
    bblz_palette[C_P4_HI]   = rgb565(52, 222, 114);
    bblz_palette[C_P4_DK]   = rgb565(22, 126, 62);

    bblz_palette[C_FLM_W]   = rgb565(255, 252, 228);
    bblz_palette[C_FLM_Y]   = rgb565(255, 236, 56);
    bblz_palette[C_FLM_O]   = rgb565(255, 132, 26);
    bblz_palette[C_GOLD]    = rgb565(255, 206, 40);
    bblz_palette[C_FLM_R]   = rgb565(228, 42, 40);
    bblz_palette[C_BMB_DK]  = rgb565(34, 40, 58);
    bblz_palette[C_BMB_HI]  = rgb565(98, 118, 156);

    bblz_palette[C_CYAN]    = rgb565(60, 238, 255);
    bblz_palette[C_CYAN_M]  = rgb565(26, 168, 204);
    bblz_palette[C_CYAN_DK] = rgb565(14, 82, 112);
    bblz_palette[C_GRN]     = rgb565(72, 240, 120);
    bblz_palette[C_GRN_DK]  = rgb565(22, 104, 56);
    bblz_palette[C_RED]     = rgb565(255, 68, 76);
    bblz_palette[C_RED_DK]  = rgb565(138, 24, 34);
    bblz_palette[C_PURP]    = rgb565(184, 88, 255);
    bblz_palette[C_PURP_DK] = rgb565(84, 28, 138);
    bblz_palette[C_GOLD_DK] = rgb565(168, 112, 16);
    bblz_palette[C_CREAM]   = rgb565(248, 239, 212);
    bblz_palette[C_BALLOM]  = rgb565(255, 116, 40);
    bblz_palette[C_SLIME]   = rgb565(40, 224, 184);
    bblz_palette[C_RIM]     = rgb565(50, 62, 92);
    bblz_palette[C_ALERT]   = rgb565(255, 36, 48);
    bblz_palette[C_PORTAL]  = rgb565(212, 120, 255);

    /* Precompute circular AMOLED mask chords */
    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int r2 = VIEW_R * VIEW_R - dy * dy;
        if (r2 <= 0) {
            bblz_xa[y] = LW;
            bblz_xb[y] = 0;
        } else {
            int dx = (int)sqrtf((float)r2);
            int l = LC - dx, r = LC + dx + 1;
            if (l < 0) l = 0;
            if (r > LW) r = LW;
            bblz_xa[y] = (uint8_t)l;
            bblz_xb[y] = (uint8_t)r;
        }
    }
    draw_sync_theme_palette();
}

void draw_prepare(void)
{
    D.tick_frame = (int)(G.t * 12.0f);
    D.blink = ((int)(G.t * 3.0f) & 1) != 0;
    D.fast_blink = ((int)(G.t * 10.0f) & 1) != 0;
    if (G.shake_t > 0.0f) {
        int amp = (int)(G.shake_t * 12.0f);
        if (amp < 1) amp = 1;
        if (amp > 3) amp = 3;
        D.shake_x = ((D.tick_frame * 7) & 3) - 1;
        D.shake_y = ((D.tick_frame * 13) & 3) - 1;
        if (D.shake_x > amp) D.shake_x = amp;
        if (D.shake_x < -amp) D.shake_x = -amp;
        if (D.shake_y > amp) D.shake_y = amp;
        if (D.shake_y < -amp) D.shake_y = -amp;
    } else {
        D.shake_x = D.shake_y = 0;
    }
}

/* --- Band-safe Drawing Primitives --- */
static inline void pset(const band_t *B, int x, int y, uint8_t col)
{
    if (x < 0 || x >= LW || y < B->y0 || y >= B->y1) return;
    B->px[(y - B->y0) * LWP + x] = col;
}

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col)
{
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > LW ? LW : x + w;
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = y + h > B->y1 ? B->y1 : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    size_t len = (size_t)(x1 - x0);
    for (int py = y0; py < y1; py++) {
        memset(B->px + (py - B->y0) * LWP + x0, col, len);
    }
}

static void draw_rect(const band_t *B, int x, int y, int w, int h, uint8_t col)
{
    fill_rect(B, x, y, w, 1, col);
    fill_rect(B, x, y + h - 1, w, 1, col);
    fill_rect(B, x, y, 1, h, col);
    fill_rect(B, x + w - 1, y, 1, h, col);
}

static void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    if (r <= 0) return;
    int y0 = cy - r < B->y0 ? B->y0 : cy - r;
    int y1 = cy + r + 1 > B->y1 ? B->y1 : cy + r + 1;
    int r2 = r * r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int dx2 = r2 - dy * dy;
        if (dx2 < 0) continue;
        int dx = (int)sqrtf((float)dx2);
        int x0 = cx - dx < 0 ? 0 : cx - dx;
        int x1 = cx + dx + 1 > LW ? LW : cx + dx + 1;
        if (x0 < x1) memset(B->px + (y - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
    }
}

static void draw_circle_ring(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    if (r <= 0) return;
    int y0 = cy - r - 1 < B->y0 ? B->y0 : cy - r - 1;
    int y1 = cy + r + 2 > B->y1 ? B->y1 : cy + r + 2;
    int r_in = (r - 1) * (r - 1), r_out = r * r + r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int dy2 = dy * dy;
        int x0 = cx - r - 1 < 0 ? 0 : cx - r - 1;
        int x1 = cx + r + 2 > LW ? LW : cx + r + 2;
        uint8_t *row = B->px + (y - B->y0) * LWP;
        for (int x = x0; x < x1; x++) {
            int d2 = (x - cx) * (x - cx) + dy2;
            if (d2 >= r_in && d2 <= r_out) row[x] = col;
        }
    }
}

static void draw_text(const band_t *B, const char *s, int x, int y, uint8_t col, int sc)
{
    if (!s || sc < 1) return;
    int ch_h = PIXFONT_H * sc;
    if (y >= B->y1 || y + ch_h <= B->y0) return;
    for (; *s; s++, x += PIXFONT_ADV * sc) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c > 126) c = '?';
        const uint8_t *g = pixfont[c - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            int py = y + r * sc;
            if (py >= B->y1 || py + sc <= B->y0) continue;
            uint8_t bits = g[r];
            for (int col_i = 0; col_i < PIXFONT_W; col_i++) {
                if (bits & (1u << (4 - col_i))) {
                    fill_rect(B, x + col_i * sc, py, sc, sc, col);
                }
            }
        }
    }
}

static void draw_text_shadow(const band_t *B, const char *s, int x, int y, uint8_t col, uint8_t sh, int sc)
{
    draw_text(B, s, x + sc, y + sc, sh, sc);
    draw_text(B, s, x, y, col, sc);
}

static void draw_centered(const band_t *B, const char *s, int cx, int y, uint8_t col, int sc)
{
    int len = (int)strlen(s);
    int w = len * PIXFONT_ADV * sc - sc;
    draw_text(B, s, cx - w / 2, y, col, sc);
}

static void draw_centered_sh(const band_t *B, const char *s, int cx, int y, uint8_t col, uint8_t sh, int sc)
{
    int len = (int)strlen(s);
    int w = len * PIXFONT_ADV * sc - sc;
    draw_text_shadow(B, s, cx - w / 2, y, col, sh, sc);
}

static void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t hi, uint8_t edge,
                     const char *lbl, uint8_t tcol, int sc)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    fill_rect(B, x + 2, y + 2, w, h, C_INK);
    fill_rect(B, x, y, w, h, fill);
    fill_rect(B, x + 1, y + 1, w - 2, 2, hi);
    draw_rect(B, x, y, w, h, edge);
    int ty = y + (h - PIXFONT_H * sc) / 2;
    draw_centered_sh(B, lbl, x + w / 2, ty, tcol, C_INK, sc);
}

/* --- 14x14 Tile Sprites --- */
static void draw_hard_tile(const band_t *B, int x, int y)
{
    if (y >= B->y1 || y + TILE <= B->y0) return;
    fill_rect(B, x, y, TILE, TILE, C_HRD_DK);
    /* Top beveled stone cap */
    fill_rect(B, x + 1, y + 1, TILE - 2, TILE - 4, C_HRD_TOP);
    fill_rect(B, x + 1, y + 1, TILE - 2, 2, C_HRD_HI);
    fill_rect(B, x + 1, y + 1, 2, TILE - 4, C_HRD_HI);
    fill_rect(B, x + 3, y + 3, TILE - 6, TILE - 7, C_HRD_MID);
    /* 3D extruded front wall lip */
    fill_rect(B, x + 1, y + TILE - 3, TILE - 2, 2, C_HRD_FRT);
    /* Corner rivets / theme accent */
    pset(B, x + 3, y + 3, C_HRD_ACC);
    pset(B, x + TILE - 4, y + 3, C_HRD_ACC);
    pset(B, x + 3, y + TILE - 5, C_HRD_ACC);
    pset(B, x + TILE - 4, y + TILE - 5, C_HRD_ACC);
}

static void draw_soft_tile(const band_t *B, int x, int y)
{
    if (y >= B->y1 || y + TILE <= B->y0) return;
    fill_rect(B, x, y, TILE, TILE, C_SFT_MRT);
    /* Staggered classic 16-bit Bomberman brick rows */
    /* Row 1: 2 bricks */
    fill_rect(B, x + 1, y + 1, 5, 3, C_SFT_MAIN);
    fill_rect(B, x + 1, y + 1, 5, 1, C_SFT_HI);
    fill_rect(B, x + 7, y + 1, 6, 3, C_SFT_MAIN);
    fill_rect(B, x + 7, y + 1, 6, 1, C_SFT_HI);
    /* Row 2: offset bricks */
    fill_rect(B, x + 1, y + 5, 3, 3, C_SFT_MID);
    fill_rect(B, x + 5, y + 5, 5, 3, C_SFT_MAIN);
    fill_rect(B, x + 5, y + 5, 5, 1, C_SFT_HI);
    fill_rect(B, x + 11, y + 5, 2, 3, C_SFT_MID);
    /* Row 3: lower shadow bricks */
    fill_rect(B, x + 1, y + 9, 6, 4, C_SFT_MID);
    fill_rect(B, x + 1, y + 12, 6, 1, C_SFT_DK);
    fill_rect(B, x + 8, y + 9, 5, 4, C_SFT_MID);
    fill_rect(B, x + 8, y + 12, 5, 1, C_SFT_DK);
}

static void draw_crumble_tile(const band_t *B, int x, int y, float t)
{
    if (y >= B->y1 || y + TILE <= B->y0) return;
    int stage = (t > 0.24f) ? 0 : (t > 0.12f ? 1 : 2);
    if (stage == 0) {
        fill_rect(B, x + 1, y + 1, TILE - 2, TILE - 2, C_CRUMBLE);
        fill_rect(B, x + 3, y + 3, 3, 3, C_SFT_MAIN);
        fill_rect(B, x + 8, y + 7, 3, 3, C_SFT_MID);
    } else if (stage == 1) {
        fill_rect(B, x + 2, y + 2, 4, 3, C_SFT_MAIN);
        fill_rect(B, x + 8, y + 2, 3, 4, C_SFT_HI);
        fill_rect(B, x + 3, y + 8, 3, 3, C_SFT_MID);
        fill_rect(B, x + 9, y + 9, 3, 3, C_SFT_DK);
    } else {
        fill_rect(B, x + 2, y + 3, 2, 2, C_SFT_DK);
        fill_rect(B, x + 10, y + 2, 2, 2, C_SFT_MID);
        fill_rect(B, x + 6, y + 10, 2, 2, C_SFT_DK);
    }
}

static void draw_portal_tile(const band_t *B, int x, int y)
{
    if (y >= B->y1 || y + TILE <= B->y0) return;
    int alive_mobs = 0;
    for (int i = 0; i < MAX_MOBS; i++) if (G.mobs[i].alive) alive_mobs++;
    bool ready = (alive_mobs == 0);
    int cx = x + TILE / 2, cy = y + TILE / 2;
    fill_rect(B, x + 1, y + 1, TILE - 2, TILE - 2, C_INK);
    fill_circle(B, cx, cy, 6, ready ? C_GRN_DK : C_PURP_DK);
    fill_circle(B, cx, cy, 4, ready ? (D.fast_blink ? C_GRN : C_CYAN) : (D.blink ? C_PORTAL : C_PURP));
    fill_circle(B, cx, cy, 2, C_WHITE);
    draw_rect(B, x + 1, y + 1, TILE - 2, TILE - 2, ready ? C_GOLD : C_CYAN);
}

static void draw_pup_tile(const band_t *B, int x, int y, uint8_t kind)
{
    int bob = ((D.tick_frame + x) & 4) ? -1 : 0;
    int oy = y + 1 + bob;
    int ox = x + 1;
    if (oy >= B->y1 || oy + 12 <= B->y0) return;

    uint8_t bg = C_CYAN_DK, hi = C_CYAN;
    if (kind == PUP_FIRE)       { bg = C_RED_DK;  hi = C_FLM_O; }
    else if (kind == PUP_SPEED) { bg = C_GRN_DK;  hi = C_GRN; }
    else if (kind == PUP_KICK)  { bg = C_P3_DK;   hi = C_P3_HI; }
    else if (kind == PUP_SHIELD){ bg = C_GOLD_DK; hi = C_GOLD; }
    else if (kind == PUP_SKULL) { bg = C_PURP_DK; hi = C_PURP; }

    fill_rect(B, ox, oy, 12, 12, C_INK);
    fill_rect(B, ox + 1, oy + 1, 10, 10, bg);
    draw_rect(B, ox, oy, 12, 12, D.blink ? C_WHITE : hi);

    switch (kind) {
    case PUP_BOMB:
        fill_circle(B, ox + 6, oy + 7, 3, C_INK);
        fill_circle(B, ox + 6, oy + 7, 2, C_BMB_HI);
        pset(B, ox + 5, oy + 6, C_WHITE);
        fill_rect(B, ox + 6, oy + 2, 2, 2, C_GOLD);
        pset(B, ox + 8, oy + 2, C_FLM_W);
        break;
    case PUP_FIRE:
        fill_rect(B, ox + 4, oy + 6, 4, 4, C_FLM_R);
        fill_rect(B, ox + 3, oy + 5, 6, 4, C_FLM_O);
        fill_rect(B, ox + 5, oy + 3, 2, 5, C_FLM_Y);
        fill_rect(B, ox + 5, oy + 6, 2, 3, C_FLM_W);
        break;
    case PUP_SPEED:
        /* Winged retro speed boot */
        fill_rect(B, ox + 3, oy + 7, 6, 3, C_WHITE);
        fill_rect(B, ox + 4, oy + 4, 3, 4, C_GOLD);
        fill_rect(B, ox + 2, oy + 4, 2, 2, C_CYAN);
        fill_rect(B, ox + 3, oy + 9, 6, 1, C_FLM_R);
        break;
    case PUP_KICK:
        /* Kick boot + motion lines */
        fill_rect(B, ox + 3, oy + 3, 3, 6, C_CREAM);
        fill_rect(B, ox + 3, oy + 7, 6, 3, C_GOLD);
        fill_rect(B, ox + 8, oy + 4, 2, 1, C_WHITE);
        fill_rect(B, ox + 9, oy + 6, 2, 1, C_WHITE);
        break;
    case PUP_SHIELD:
        /* Golden armor shield crest */
        fill_rect(B, ox + 3, oy + 3, 6, 5, C_GOLD);
        fill_rect(B, ox + 4, oy + 8, 4, 2, C_GOLD);
        fill_rect(B, ox + 4, oy + 4, 4, 3, C_FLM_W);
        break;
    case PUP_SKULL:
        /* Purple chaos skull */
        fill_rect(B, ox + 3, oy + 3, 6, 5, C_CREAM);
        fill_rect(B, ox + 4, oy + 8, 4, 2, C_CREAM);
        pset(B, ox + 4, oy + 5, C_INK);
        pset(B, ox + 7, oy + 5, C_INK);
        pset(B, ox + 5, oy + 9, C_INK);
        pset(B, ox + 6, oy + 9, C_INK);
        break;
    }
}

static void draw_bomb_sprite(const band_t *B, int cx, int cy, float fuse)
{
    if (cy - 9 >= B->y1 || cy + 8 <= B->y0) return;
    bool urgent = (fuse < 0.70f);
    int swell = ((int)(G.t * (urgent ? 18.0f : 7.0f)) & 1) ? 1 : 0;
    int r = 5 + swell;

    /* Ground shadow */
    fill_rect(B, cx - 4, cy + 4, 9, 2, C_FLR_SH);
    /* Outer dark ink outline & body */
    fill_circle(B, cx, cy, r, C_INK);
    fill_circle(B, cx, cy, r - 1, (urgent && D.fast_blink) ? C_FLM_R : C_BMB_DK);
    /* Curved metallic specular crescent */
    fill_rect(B, cx - 3, cy - 3, 2, 2, C_BMB_HI);
    pset(B, cx - 2, cy - 3, C_WHITE);
    /* Brass fuse collar & burning cord */
    fill_rect(B, cx - 2, cy - r - 1, 4, 2, C_GOLD_DK);
    fill_rect(B, cx - 1, cy - r - 2, 2, 2, C_GOLD);
    /* Sizzling star spark */
    int sx = cx + 2, sy = cy - r - 2;
    uint8_t sp = D.fast_blink ? C_FLM_W : C_FLM_Y;
    pset(B, sx, sy, sp);
    pset(B, sx - 1, sy, C_FLM_O);
    pset(B, sx + 1, sy, C_FLM_O);
    pset(B, sx, sy - 1, C_FLM_O);
    pset(B, sx, sy + 1, C_FLM_R);
}

static void draw_flame_cell(const band_t *B, int x, int y, const flame_cell_t *fc)
{
    if (y >= B->y1 || y + TILE <= B->y0) return;
    float frac = fc->timer / 0.48f;
    int thick = (frac > 0.28f) ? 10 : (frac > 0.14f ? 6 : 4);
    int pad = (TILE - thick) / 2;
    int mid_t = thick > 4 ? thick - 4 : 2;
    int mid_p = (TILE - mid_t) / 2;
    int core_t = thick > 6 ? thick - 6 : 2;
    int core_p = (TILE - core_t) / 2;

    uint8_t c_out = D.fast_blink ? C_FLM_O : C_FLM_R;
    uint8_t c_mid = D.fast_blink ? C_FLM_Y : C_FLM_O;
    uint8_t c_in  = C_FLM_W;

    switch (fc->shape) {
    case FL_CENTER:
        fill_rect(B, x + 1, y + 1, TILE - 2, TILE - 2, c_out);
        fill_rect(B, x + 2, y + 2, TILE - 4, TILE - 4, c_mid);
        fill_rect(B, x + 4, y + 4, TILE - 8, TILE - 8, c_in);
        break;
    case FL_H:
        fill_rect(B, x, y + pad, TILE, thick, c_out);
        fill_rect(B, x, y + mid_p, TILE, mid_t, c_mid);
        fill_rect(B, x, y + core_p, TILE, core_t, c_in);
        break;
    case FL_V:
        fill_rect(B, x + pad, y, thick, TILE, c_out);
        fill_rect(B, x + mid_p, y, mid_t, TILE, c_mid);
        fill_rect(B, x + core_p, y, core_t, TILE, c_in);
        break;
    case FL_TIP_N:
        fill_rect(B, x + pad, y + 2, thick, TILE - 2, c_out);
        fill_rect(B, x + mid_p, y + 3, mid_t, TILE - 3, c_mid);
        fill_rect(B, x + core_p, y + 5, core_t, TILE - 5, c_in);
        break;
    case FL_TIP_S:
        fill_rect(B, x + pad, y, thick, TILE - 2, c_out);
        fill_rect(B, x + mid_p, y, mid_t, TILE - 3, c_mid);
        fill_rect(B, x + core_p, y, core_t, TILE - 5, c_in);
        break;
    case FL_TIP_W:
        fill_rect(B, x + 2, y + pad, TILE - 2, thick, c_out);
        fill_rect(B, x + 3, y + mid_p, TILE - 3, mid_t, c_mid);
        fill_rect(B, x + 5, y + core_p, TILE - 5, core_t, c_in);
        break;
    case FL_TIP_E:
        fill_rect(B, x, y + pad, TILE - 2, thick, c_out);
        fill_rect(B, x, y + mid_p, TILE - 3, mid_t, c_mid);
        fill_rect(B, x, y + core_p, TILE - 5, core_t, c_in);
        break;
    default:
        break;
    }
}

/* Handcrafted 14x16 Chibi Retro Bomber Sprite (authentic 16-bit Bomberman silhouette!) */
static void draw_bomber_sprite(const band_t *B, int cx, int cy, uint8_t id, uint8_t dir,
                               float anim, bool shield, bool cursed, bool is_local)
{
    int ox = cx - 7;
    int oy = cy - 10; /* 2.5D head overlap upward! */
    if (oy - 4 >= B->y1 || oy + 18 <= B->y0) return;

    uint8_t hi = C_P1_HI, dk = C_P1_DK, acc = C_P1_ACC;
    if (id == 1)      { hi = C_P2_HI; dk = C_P2_DK; acc = C_P2_ACC; }
    else if (id == 2) { hi = C_P3_HI; dk = C_P3_DK; acc = C_CYAN; }
    else if (id == 3) { hi = C_P4_HI; dk = C_P4_DK; acc = C_GOLD; }

    if (cursed && D.fast_blink) { hi = C_PURP; dk = C_PURP_DK; }

    int step = ((int)anim) & 3;
    int bob = (step == 1 || step == 3) ? -1 : 0;
    int fy = oy + bob;

    /* Ground shadow */
    fill_rect(B, cx - 5, cy + 4, 10, 3, C_FLR_SH);

    /* Blast Shield halo */
    if (shield) {
        draw_circle_ring(B, cx, cy - 1, 8, D.fast_blink ? C_GOLD : C_CYAN);
    }

    /* Antenna pom-pom on helmet */
    fill_rect(B, cx - 1, fy - 2, 3, 2, C_INK);
    pset(B, cx, fy - 2, acc);
    pset(B, cx, fy - 1, C_WHITE);

    /* Chunky rounded retro helmet (12x8) */
    fill_rect(B, ox + 2, fy, 10, 8, C_INK);
    fill_rect(B, ox + 1, fy + 1, 12, 6, C_INK);
    fill_rect(B, ox + 2, fy + 1, 10, 6, hi);
    fill_rect(B, ox + 3, fy + 1, 8, 2, (id == 0) ? C_WHITE : hi);
    fill_rect(B, ox + 2, fy + 6, 10, 1, dk);
    pset(B, ox + 3, fy + 2, C_WHITE);

    /* Visor & expressive eyes (direction-aware!) */
    if (dir != DIR_UP) {
        int vx = ox + 3;
        if (dir == DIR_LEFT) vx = ox + 2;
        else if (dir == DIR_RIGHT) vx = ox + 4;
        fill_rect(B, vx, fy + 3, 8, 4, C_INK);
        fill_rect(B, vx + 1, fy + 3, 6, 3, C_SKIN);
        /* Crisp 2px tall retro eyes */
        int e1 = vx + 2, e2 = vx + 5;
        if (dir == DIR_LEFT) { e1 = vx + 1; e2 = vx + 4; }
        else if (dir == DIR_RIGHT) { e1 = vx + 3; e2 = vx + 6; }
        fill_rect(B, e1, fy + 4, 1, 2, C_INK);
        fill_rect(B, e2, fy + 4, 1, 2, C_INK);
    } else {
        /* Back of helmet stripe */
        fill_rect(B, ox + 4, fy + 4, 6, 2, dk);
    }

    /* Torso tunic + gold belt buckle */
    fill_rect(B, ox + 3, fy + 8, 8, 5, C_INK);
    fill_rect(B, ox + 4, fy + 8, 6, 4, dk);
    fill_rect(B, ox + 5, fy + 8, 4, 3, hi);
    fill_rect(B, ox + 4, fy + 11, 6, 1, C_INK);
    fill_rect(B, ox + 6, fy + 11, 2, 1, C_GOLD);

    /* Little hands swinging */
    int lhy = (step == 1) ? fy + 9 : fy + 10;
    int rhy = (step == 3) ? fy + 9 : fy + 10;
    fill_rect(B, ox + 1, lhy, 2, 2, acc);
    fill_rect(B, ox + 11, rhy, 2, 2, acc);

    /* Animated feet/boots */
    int lfx = ox + 3, rfx = ox + 8;
    int lfy = fy + 13, rfy = fy + 13;
    if (step == 1) lfy -= 1;
    else if (step == 3) rfy -= 1;
    fill_rect(B, lfx, lfy, 3, 2, C_INK);
    fill_rect(B, lfx, lfy, 2, 1, acc);
    fill_rect(B, rfx, rfy, 3, 2, C_INK);
    fill_rect(B, rfx + 1, rfy, 2, 1, acc);

    /* Subtle local-player pointer chevron in multiplayer */
    if (is_local && (G.mode == MODE_BLE_VS || G.mode == MODE_BLE_COOP)) {
        pset(B, cx, fy - 4, C_GOLD);
        fill_rect(B, cx - 1, fy - 5, 3, 1, C_GOLD);
    }
}

/* Classic Retro Adventure Monsters */
static void draw_mob_sprite(const band_t *B, const mob_t *m, int sx, int sy)
{
    int cx = sx, cy = sy;
    if (cy - 8 >= B->y1 || cy + 8 <= B->y0) return;
    int bob = (int)(sinf(m->anim) * 1.6f);
    int y = cy + bob;

    fill_rect(B, cx - 4, cy + 4, 8, 2, C_FLR_SH);

    if (m->kind == MOB_BALLOM) {
        /* Grinning bouncy orange Ballom balloon! */
        fill_circle(B, cx, y - 1, 6, C_INK);
        fill_circle(B, cx, y - 1, 5, C_BALLOM);
        fill_rect(B, cx - 3, y - 4, 2, 2, C_FLM_Y);
        /* Expressive face */
        fill_rect(B, cx - 3, y - 2, 2, 2, C_WHITE);
        fill_rect(B, cx + 1, y - 2, 2, 2, C_WHITE);
        pset(B, cx - 2, y - 1, C_INK);
        pset(B, cx + 2, y - 1, C_INK);
        fill_rect(B, cx - 2, y + 1, 5, 1, C_INK);
        pset(B, cx, y + 5, C_CREAM);
    } else if (m->kind == MOB_SLIME) {
        /* Squishy teal Slimebot chaser */
        fill_rect(B, cx - 6, y - 3, 12, 7, C_INK);
        fill_rect(B, cx - 5, y - 4, 10, 7, C_SLIME);
        fill_rect(B, cx - 4, y - 2, 8, 2, C_INK);
        fill_rect(B, cx - 3, y - 2, 2, 2, C_GOLD);
        fill_rect(B, cx + 1, y - 2, 2, 2, C_GOLD);
        fill_rect(B, cx - 1, y - 6, 2, 2, C_CYAN);
    } else {
        /* Phasing purple Specter Ghost */
        fill_circle(B, cx, y - 2, 5, C_INK);
        fill_circle(B, cx, y - 2, 4, C_PURP);
        fill_rect(B, cx - 5, y - 1, 10, 5, C_PURP_DK);
        fill_rect(B, cx - 4, y - 2, 8, 4, C_PURP);
        fill_rect(B, cx - 3, y - 2, 2, 2, C_FLM_Y);
        fill_rect(B, cx + 1, y - 2, 2, 2, C_FLM_Y);
        /* Wavy ghost skirt */
        pset(B, cx - 4, y + 4, C_PURP);
        pset(B, cx, y + 4, C_PURP);
        pset(B, cx + 4, y + 4, C_PURP);
    }
}

/* --- Live Arena Renderer (used in ST_READY, ST_PLAY, ST_ROUND_END, ST_PAUSE) --- */
static void draw_arena(const band_t *B)
{
    int ox = GRID_X0 + D.shake_x;
    int oy = GRID_Y0 + D.shake_y;

    /* 1. Outer deep arcade backdrop */
    fill_rect(B, 0, 0, LW, LH, C_BG);

    /* 2. 11x11 Tile Floor, Shadows, Pillars, Soft Bricks, Crumble, Portal & Power-Ups */
    for (int gy = 0; gy < GH; gy++) {
        int ty = oy + gy * TILE;
        if (ty >= B->y1 || ty + TILE <= B->y0) continue;
        for (int gx = 0; gx < GW; gx++) {
            int tx = ox + gx * TILE;
            uint8_t t = G.tile[gy][gx];
            if (t == T_HARD) {
                draw_hard_tile(B, tx, ty);
            } else {
                /* Checkered floor base */
                uint8_t fc = ((gx + gy) & 1) ? C_FLR_A : C_FLR_B;
                fill_rect(B, tx, ty, TILE, TILE, fc);
                /* Cast shadow from wall/brick immediately north */
                if (gy > 0 && (G.tile[gy - 1][gx] == T_HARD || G.tile[gy - 1][gx] == T_SOFT)) {
                    fill_rect(B, tx, ty, TILE, 2, C_FLR_SH);
                }
                /* Subtle theme floor texture detail */
                if (G.theme == THEME_NEON) {
                    fill_rect(B, tx, ty + TILE - 1, TILE, 1, C_FLR_SH);
                    fill_rect(B, tx + TILE - 1, ty, 1, TILE, C_FLR_SH);
                } else if (((gx * 3 + gy * 7) & 7) == 0) {
                    pset(B, tx + 4, ty + 6, C_FLR_HI);
                    pset(B, tx + 9, ty + 10, C_FLR_HI);
                }

                if (t == T_SOFT) {
                    draw_soft_tile(B, tx, ty);
                } else if (G.crumble[gy][gx] > 0.0f) {
                    draw_crumble_tile(B, tx, ty, G.crumble[gy][gx]);
                } else if (t == T_PORTAL) {
                    draw_portal_tile(B, tx, ty);
                } else if (G.pup[gy][gx] != PUP_NONE) {
                    draw_pup_tile(B, tx, ty, G.pup[gy][gx]);
                }
            }
        }
    }

    /* 3. Sudden Death Falling Steel Block Telegraph Shadow */
    if (G.sd_dropping) {
        int tx = ox + G.sd_drop_gx * TILE;
        int ty = oy + G.sd_drop_gy * TILE;
        int drop_off = (int)(G.sd_drop_t * 72.0f);
        draw_rect(B, tx + 1, ty + 1, TILE - 2, TILE - 2, C_ALERT);
        draw_hard_tile(B, tx, ty - drop_off);
    }

    /* 4. Live Bombs */
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (!G.bombs[i].active) continue;
        int bx = ox + (int)(G.bombs[i].x * TILE);
        int by = oy + (int)(G.bombs[i].y * TILE);
        draw_bomb_sprite(B, bx, by, G.bombs[i].fuse);
    }

    /* 5. Blazing Cross-Flames */
    for (int gy = 0; gy < GH; gy++) {
        int ty = oy + gy * TILE;
        if (ty >= B->y1 || ty + TILE <= B->y0) continue;
        for (int gx = 0; gx < GW; gx++) {
            if (G.flame[gy][gx].timer > 0.0f) {
                draw_flame_cell(B, ox + gx * TILE, ty, &G.flame[gy][gx]);
            }
        }
    }

    /* 6. Adventure Monsters */
    for (int i = 0; i < MAX_MOBS; i++) {
        if (!G.mobs[i].alive) continue;
        int mx = ox + (int)(G.mobs[i].x * TILE);
        int my = oy + (int)(G.mobs[i].y * TILE);
        draw_mob_sprite(B, &G.mobs[i], mx, my);
    }

    /* 7. Y-Sorted Bombers (for crisp 2.5D overlap!) */
    int order[MAX_BOMBERS] = {0, 1, 2, 3};
    for (int i = 0; i < MAX_BOMBERS - 1; i++) {
        for (int j = i + 1; j < MAX_BOMBERS; j++) {
            if (G.b[order[j]].y < G.b[order[i]].y) {
                int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
            }
        }
    }
    for (int k = 0; k < MAX_BOMBERS; k++) {
        int idx = order[k];
        const bomber_t *p = &G.b[idx];
        if (!p->active) continue;
        int px = ox + (int)(p->x * TILE);
        int py = oy + (int)(p->y * TILE);
        if (p->alive) {
            if (p->inv_t > 0.0f && D.fast_blink) continue;
            draw_bomber_sprite(B, px, py, p->id, p->dir, p->anim,
                               p->shield, p->curse_t > 0.0f, idx == G.local_idx);
        } else if (p->ko_t > 0.0f) {
            /* Classic spinning star KO burst */
            int r = (int)((0.70f - p->ko_t) * 14.0f) + 3;
            draw_circle_ring(B, px, py - 2, r, D.fast_blink ? C_FLM_Y : C_FLM_R);
            draw_centered(B, "X", px, py - 5, C_WHITE, 1);
        }
    }

    /* 8. Particles (sparks, brick rubble, confetti) */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (G.parts[i].life <= 0.0f) continue;
        fill_rect(B, (int)G.parts[i].x, (int)G.parts[i].y, G.parts[i].sz + 1, G.parts[i].sz + 1, G.parts[i].col);
    }

    /* 9. Virtual Drag Joystick Ring (subtle tactical feedback while touch-dragging) */
    if (G.st == ST_PLAY && G.t_down && G.t_dragging && !G.t_bomb_btn) {
        int x0 = (int)G.t_x0, y0 = (int)G.t_y0;
        draw_circle_ring(B, x0, y0, 14, C_CYAN);
        float dx = G.t_x - G.t_x0, dy = G.t_y - G.t_y0;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 12.0f) { dx = dx * 12.0f / len; dy = dy * 12.0f / len; }
        fill_circle(B, x0 + (int)dx, y0 + (int)dy, 4, C_GOLD);
    }
}

/* --- Compact Top & Bottom Circular HUD --- */
static void draw_hud(const band_t *B)
{
    bool is_story = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP);

    /* Top Row 1 (y=12..20): Mode/Round + Countdown Clock */
    if (B->y0 < 38) {
        int sec = (int)ceilf(G.round_time);
        if (sec < 0) sec = 0;
        char hdr[28];
        if (is_story) {
            int mobs_left = 0;
            for (int i = 0; i < MAX_MOBS; i++) if (G.mobs[i].alive) mobs_left++;
            snprintf(hdr, sizeof(hdr), "S%d %d:%02d M:%d", G.round_num, sec / 60, sec % 60, mobs_left);
        } else {
            snprintf(hdr, sizeof(hdr), "R%d %d:%02d%s", G.round_num, sec / 60, sec % 60,
                     G.mode == MODE_BLE_VS ? " 2P" : "");
        }
        uint8_t hcol = G.hurry ? (D.fast_blink ? C_ALERT : C_GOLD) : C_WHITE;
        draw_centered_sh(B, hdr, LC, 13, hcol, C_INK, 1);

        /* Top Row 2 (y=24..34): 4 Bomber Crown Pills (VS) or Lives & Score (Story) */
        if (!is_story) {
            static const uint8_t BCOL[4] = {C_P1_HI, C_P2_HI, C_P3_HI, C_P4_HI};
            int nact = 0;
            for (int i = 0; i < MAX_BOMBERS; i++) if (G.b[i].active) nact++;
            int pw = 28, gap = 4;
            int tot = nact * pw + (nact - 1) * gap;
            int x = LC - tot / 2;
            for (int i = 0; i < MAX_BOMBERS; i++) {
                if (!G.b[i].active) continue;
                bool al = G.b[i].alive;
                fill_rect(B, x, 24, pw, 11, al ? C_PANEL : C_INK);
                draw_rect(B, x, 24, pw, 11, (i == G.local_idx) ? C_GOLD : (al ? C_EDGE : C_RED_DK));
                fill_rect(B, x + 2, 26, 5, 7, al ? BCOL[i] : C_STEEL);
                char wtxt[8];
                snprintf(wtxt, sizeof(wtxt), "%d", G.b[i].wins);
                draw_text(B, wtxt, x + 11, 26, C_GOLD, 1);
                /* Tiny crown pips */
                for (int w = 0; w < G.b[i].wins && w < 3; w++) {
                    fill_rect(B, x + 19 + w * 3, 28, 2, 3, C_GOLD);
                }
                x += pw + gap;
            }
        } else {
            char stxt[28];
            const bomber_t *lp = &G.b[G.local_idx];
            snprintf(stxt, sizeof(stxt), "L%d  SC:%05lu", lp->lives, (unsigned long)lp->score);
            draw_centered_sh(B, stxt, LC, 25, C_GOLD, C_INK, 1);
        }
    }

    /* Bottom Row (y=196..214): Power-up stats left + Blazing BOMB Action Pill right */
    if (B->y1 > 194) {
        const bomber_t *lp = &G.b[G.local_idx];
        char ptxt[20];
        snprintf(ptxt, sizeof(ptxt), "B%d F%d S%d", lp->max_bombs, lp->fire, lp->speed + 1);
        fill_rect(B, 60, 197, 56, 15, C_PANEL);
        draw_rect(B, 60, 197, 56, 15, lp->shield ? C_GOLD : C_EDGE);
        draw_text(B, ptxt, 63, 201, C_CYAN, 1);
        /* Tiny K/S badges if Kick or Shield active */
        if (lp->kick)   fill_rect(B, 62, 210, 6, 2, C_P3_HI);
        if (lp->shield) fill_rect(B, 70, 210, 6, 2, C_GOLD);

        /* Tactile BOMB trigger button cleanly inside r<=109 */
        bool pressed = G.t_bomb_btn || G.boot_down;
        draw_btn(B, 120, 196, 48, 16,
                 pressed ? C_FLM_O : C_RED,
                 pressed ? C_FLM_Y : C_FLM_O,
                 C_GOLD, "BOMB", C_WHITE, 1);
    }
}

/* --- Vibrant Retro Arcade Title Screen --- */
static void draw_title(const band_t *B)
{
    static const char *const THM_NAMES[THEME_COUNT] = {
        "ARENA: CLASSIC", "ARENA: LAVA", "ARENA: ICE", "ARENA: NEON"
    };
    fill_rect(B, 0, 0, LW, LH, C_BG);

    /* Retro checkered floor horizon spotlight behind hero */
    if (B->y0 < 116 && B->y1 > 68) {
        for (int gy = 0; gy < 3; gy++) {
            for (int gx = 0; gx < 11; gx++) {
                int tx = 39 + gx * 14;
                int ty = 72 + gy * 13;
                fill_rect(B, tx, ty, 14, 13, ((gx + gy) & 1) ? C_FLR_A : C_FLR_B);
            }
        }
        fill_rect(B, 39, 71, 154, 2, C_HRD_HI);
        draw_hard_tile(B, 39, 74);
        draw_hard_tile(B, 179, 74);
        draw_soft_tile(B, 39, 92);
        draw_soft_tile(B, 179, 92);
    }

    /* Bold double-outlined 16-bit Arcade Logo */
    draw_centered_sh(B, "BOMB", LC, 24, C_GOLD, C_RED_DK, 2);
    draw_centered_sh(B, "BLITZ", LC, 42, C_CYAN, C_P3_DK, 2);
    draw_centered(B, "1-2P BLE RETRO ARENA", LC, 60, C_CREAM, 1);

    /* Animated Title Diorama: Snow P1 & Blaze P2 facing off across a sizzling bomb! */
    int b1_y = 92 + (int)(sinf(G.t * 4.5f) * 2.0f);
    int b2_y = 92 + (int)(cosf(G.t * 4.5f) * 2.0f);
    draw_bomber_sprite(B, 82, b1_y, 0, DIR_RIGHT, G.t * 5.0f, false, false, false);
    draw_bomb_sprite(B, LC, 95, 1.0f);
    draw_bomber_sprite(B, 150, b2_y, 1, DIR_LEFT, G.t * 5.0f + 1.5f, false, false, false);

    /* Primary & Secondary Mode Buttons (all verified inside r <= 102!) */
    draw_btn(B, 44, 112, 144, 24, C_RED,    C_FLM_O, C_GOLD, "VS BATTLE", C_WHITE, 2);
    draw_btn(B, 36, 142,  77, 24, C_P3_HI,  C_CYAN,  C_WHITE,"2P BLE",    C_WHITE, 1);
    draw_btn(B, 119, 142, 77, 24, C_GRN_DK, C_GRN,   C_GOLD, "STORY",     C_WHITE, 1);
    draw_btn(B, 56, 173, 120, 20, C_PANEL,  C_EDGE,  C_CYAN, THM_NAMES[G.theme % THEME_COUNT], C_CREAM, 1);

    /* Career Wins / Best Score footer */
    char foot[40];
    snprintf(foot, sizeof(foot), "W:%u BLE:%u HI:%lu",
             (unsigned)G.save.vs_wins, (unsigned)G.save.ble_wins, (unsigned long)G.save.best_score);
    draw_centered(B, foot, LC, 200, C_SILVER, 1);
}

/* --- 2P Wireless BLE Watch-to-Watch Lobby --- */
static void draw_lobby(const band_t *B)
{
    static const char *const THM_NAMES[THEME_COUNT] = {
        "ARENA: CLASSIC", "ARENA: LAVA", "ARENA: ICE", "ARENA: NEON"
    };
    fill_rect(B, 0, 0, LW, LH, C_BG);

    draw_centered_sh(B, "2P BLE", LC, 18, C_CYAN, C_INK, 2);
    draw_centered(B, "WATCH MULTIPLAYER", LC, 36, C_CREAM, 1);

    /* Expanding wireless BLE radar rings */
    int r1 = 10 + ((int)(G.t * 28.0f) % 24);
    int r2 = 10 + ((int)(G.t * 28.0f + 12.0f) % 24);
    draw_circle_ring(B, LC, 68, r1, C_CYAN_DK);
    draw_circle_ring(B, LC, 68, r2, C_CYAN_M);
    draw_bomber_sprite(B, LC - 26, 70, 0, DIR_RIGHT, G.t * 4.0f, false, false, false);
    draw_bomber_sprite(B, LC + 26, 70, 1, DIR_LEFT,  G.t * 4.0f, false, false, false);
    draw_bomb_sprite(B, LC, 72, 1.4f);

    const char *st_txt = "SCANNING WATCH...";
    uint8_t st_col = C_GOLD;
    if (G.mp_state == PLAT_MP_ADVERTISING) { st_txt = "HOSTING ARENA..."; st_col = C_CYAN; }
    else if (G.mp_state == PLAT_MP_CONNECTING) { st_txt = "PAIRING WATCH..."; st_col = C_GRN; }
    else if (G.mp_state == PLAT_MP_CONNECTED)  { st_txt = "LINKED! READY!";   st_col = C_GRN; }
    draw_centered(B, st_txt, LC, 94, st_col, 1);

    const char *mlbl = G.save.ble_coop ? "MODE: 2P CO-OP"
                     : (G.save.duel_1v1 ? "MODE: 1V1 DUEL" : "MODE: VS 4P ROYALE");
    draw_btn(B, 42, 108, 148, 22, C_P3_DK, C_P3_HI, C_CYAN, mlbl, C_WHITE, 1);
    draw_btn(B, 48, 135, 136, 21, C_PANEL, C_EDGE,  C_GOLD, THM_NAMES[G.theme % THEME_COUNT], C_CREAM, 1);

    draw_btn(B, 36,  162, 50, 20, C_GRN_DK, C_GRN,   C_WHITE, "AUTO", C_WHITE, 1);
    draw_btn(B, 91,  162, 50, 20, C_RED_DK, C_RED,   C_GOLD,  "HOST", C_WHITE, 1);
    draw_btn(B, 146, 162, 50, 20, C_CYAN_DK,C_CYAN,  C_WHITE, "JOIN", C_WHITE, 1);

    draw_btn(B, 78,  189, 76, 19, C_PANEL,  C_EDGE,  C_SILVER,"BACK", C_WHITE, 1);
}

/* --- Pause & Watch Settings Overlay --- */
static void draw_pause(const band_t *B)
{
    static const char *const THM_NAMES[THEME_COUNT] = {
        "THEME: CLASSIC", "THEME: LAVA", "THEME: ICE", "THEME: NEON"
    };
    static const char *const SND_NAMES[3] = {"SOUND: MUTE", "SOUND: SFX", "SOUND: FULL"};

    draw_arena(B);
    /* Circular modal backdrop cleanly hugging the round AMOLED bezel! */
    fill_circle(B, LC, LC, 108, C_BG);
    draw_circle_ring(B, LC, LC, 108, C_GOLD);
    draw_centered_sh(B, "PAUSED", LC, 30, C_GOLD, C_INK, 2);

    draw_btn(B, 52,  54, 128, 21, C_GRN_DK, C_GRN,   C_WHITE, "RESUME", C_WHITE, 1);
    draw_btn(B, 46,  80, 140, 20, C_PANEL,  C_EDGE,  C_CYAN,  THM_NAMES[G.theme % THEME_COUNT], C_CREAM, 1);
    draw_btn(B, 46, 105, 140, 20, C_PANEL,  C_EDGE,  C_GOLD,  SND_NAMES[G.save.sound_mode % 3], C_CREAM, 1);
    draw_btn(B, 46, 130,  67, 20, G.save.gyro_on ? C_P3_DK : C_PANEL, C_P3_HI, C_CYAN,
             G.save.gyro_on ? "GYRO:ON" : "GYRO:OFF", C_WHITE, 1);
    draw_btn(B, 119, 130, 67, 20, C_PANEL,  C_EDGE,  C_SILVER,"ZERO",   C_WHITE, 1);
    draw_btn(B, 48, 156,  66, 20, C_RED_DK, C_RED,   C_GOLD,  "RETRY",  C_WHITE, 1);
    draw_btn(B, 118, 156, 66, 20, C_PANEL,  C_EDGE,  C_SILVER,"TITLE",  C_WHITE, 1);
    draw_btn(B, 62, 183, 108, 20, C_PURP_DK,C_PURP,  C_GOLD,  "LIBRARY",C_WHITE, 1);
}

/* --- Trophy Ceremony / Game Over Screen --- */
static void draw_gameover(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, C_BG);
    bool is_story = (G.mode == MODE_STORY_1P || G.mode == MODE_BLE_COOP);

    if (!is_story && G.match_winner >= 0 && G.match_winner < MAX_BOMBERS) {
        static const char *const BNAME[4] = {"P1 SNOW", "P2 BLAZE", "P3 VOLT", "P4 MINT"};
        draw_centered_sh(B, "CHAMPION!", LC, 28, C_GOLD, C_RED_DK, 2);
        draw_centered_sh(B, BNAME[G.match_winner], LC, 48, C_CYAN, C_INK, 1);

        /* Golden pixel Trophy + Winning Bomber bouncing beside it */
        fill_rect(B, LC - 10, 68, 20, 14, C_GOLD);
        fill_rect(B, LC - 8, 70, 16, 10, C_FLM_Y);
        fill_rect(B, LC - 14, 70, 4, 8, C_GOLD_DK);
        fill_rect(B, LC + 10, 70, 4, 8, C_GOLD_DK);
        fill_rect(B, LC - 4, 82, 8, 6, C_GOLD_DK);
        fill_rect(B, LC - 9, 88, 18, 4, C_GOLD);

        int by = 82 + (int)(sinf(G.t * 6.0f) * 3.0f);
        draw_bomber_sprite(B, LC - 32, by, (uint8_t)G.match_winner, DIR_DOWN, G.t * 6.0f, true, false, false);
        draw_bomber_sprite(B, LC + 32, by, (uint8_t)G.match_winner, DIR_DOWN, G.t * 6.0f + 1.0f, true, false, false);
    } else {
        draw_centered_sh(B, "GAME OVER", LC, 34, C_RED, C_INK, 2);
        draw_bomber_sprite(B, LC, 76, G.local_idx, DIR_DOWN, 0.0f, false, false, false);
    }

    char s1[28], s2[28];
    snprintf(s1, sizeof(s1), "SCORE: %lu", (unsigned long)G.b[G.local_idx].score);
    snprintf(s2, sizeof(s2), G.new_best ? "NEW BEST: %lu!" : "BEST: %lu  STG:%u",
             (unsigned long)G.save.best_score, (unsigned)G.save.best_stage);
    draw_centered_sh(B, s1, LC, 106, C_WHITE, C_INK, 1);
    draw_centered_sh(B, s2, LC, 122, G.new_best ? C_GOLD : C_CYAN, C_INK, 1);

    char s3[28];
    snprintf(s3, sizeof(s3), "VS WINS:%u  BLE:%u", (unsigned)G.save.vs_wins, (unsigned)G.save.ble_wins);
    draw_centered(B, s3, LC, 136, C_SILVER, 1);

    draw_btn(B, 46,  156, 67, 24, C_GRN_DK, C_GRN,  C_GOLD,  "AGAIN", C_WHITE, 1);
    draw_btn(B, 119, 156, 67, 24, C_PANEL,  C_EDGE, C_SILVER,"TITLE", C_WHITE, 1);
}

/* --- Center Floating Arcade Banner --- */
static void draw_banner(const band_t *B)
{
    if (G.banner_t <= 0.0f || !G.banner[0]) return;
    int bh = G.sub_banner[0] ? 32 : 20;
    int by = LC - bh / 2;
    if (by >= B->y1 || by + bh <= B->y0) return;

    uint8_t edge = G.hurry ? C_ALERT : C_GOLD;
    fill_rect(B, 42, by, 148, bh, C_INK);
    fill_rect(B, 44, by + 2, 144, bh - 4, C_PANEL);
    draw_rect(B, 42, by, 148, bh, edge);
    draw_centered_sh(B, G.banner, LC, by + 6, edge, C_INK, 1);
    if (G.sub_banner[0]) {
        draw_centered(B, G.sub_banner, LC, by + 18, C_WHITE, 1);
    }
}

void game_draw(const band_t *B)
{
    switch (G.st) {
    case ST_TITLE:
        draw_title(B);
        break;
    case ST_LOBBY:
        draw_lobby(B);
        break;
    case ST_PAUSE:
        draw_pause(B);
        break;
    case ST_GAMEOVER:
        draw_gameover(B);
        break;
    case ST_READY:
    case ST_PLAY:
    case ST_ROUND_END:
    default:
        draw_arena(B);
        draw_hud(B);
        draw_banner(B);
        break;
    }

    /* Crisp Circular AMOLED Rim & Black Mask */
    uint8_t rim_col = (G.st == ST_PLAY && G.hurry) ? (D.fast_blink ? C_ALERT : C_GOLD) : C_RIM;
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = B->px + (y - B->y0) * LWP;
        int l = bblz_xa[y], r = bblz_xb[y];
        if (l >= r) {
            memset(row, C_BLACK, LW);
        } else {
            if (l > 0) memset(row, C_BLACK, (size_t)l);
            if (r < LW) memset(row + r, C_BLACK, (size_t)(LW - r));
            /* 1-2px sleek circular rim border */
            row[l] = rim_col;
            if (l + 1 < r) row[l + 1] = C_INK;
            row[r - 1] = rim_col;
            if (r - 2 > l) row[r - 2] = C_INK;
        }
    }
}
