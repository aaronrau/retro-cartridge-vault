// PAW POUNCE — High-Def 232x232 (2x -> 464x464) Top-Down Mouse, Articulated Tail & Cat-Play Renderer.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t pp_palette[256];
uint8_t  pp_xa[LH], pp_xb[LH];

static inline uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t rgb565_mix(int r0, int g0, int b0, int r1, int g1, int b1, float t)
{
    int r = (int)(r0 + (r1 - r0) * t + 0.5f);
    int g = (int)(g0 + (g1 - g0) * t + 0.5f);
    int b = (int)(b0 + (b1 - b0) * t + 0.5f);
    return rgb565(r, g, b);
}

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

/* Frame-snapshot for clean tear-free dual-core band rendering */
typedef struct {
    ui_mode_t     ui;
    mouse_state_t mstate;
    float mx, my, ang, speed, gait_phase, whisker_ph, hop_z;
    float exclamation_t, hit_ring_t, hit_ring_x, hit_ring_y;
    float plus1_t, plus1_x, plus1_y;
    float toast_t;
    char  toast[24];
    pt2_t tail[TAIL_SEGS];
    spark_t     sparks[MAX_SPARKS];
    paw_stamp_t paws[MAX_PAWS];
    dust_t      dust[MAX_DUST];
    uint32_t session_catches, total_catches, best_session;
    uint8_t speed_mode, hide_mode, fur_mode, floor_mode, sound_mode, show_score, bright_level;
} draw_snap_t;

static draw_snap_t D;

void pp_rebuild_palette(void)
{
    memset(pp_palette, 0, sizeof(pp_palette));
    pp_palette[P_BLACK] = rgb565(0, 0, 0);

    /* Base floor RGB for computing realistic semi-transparent shadows & paw prints */
    int fr = 222, fg = 186, fb = 140;
    if (G.floor_mode == FLOOR_WOOD) {
        fr = 222; fg = 186; fb = 140;
        pp_palette[P_FLR_HI]     = rgb565(234, 202, 158);
        pp_palette[P_FLR_MID]    = rgb565(222, 186, 140);
        pp_palette[P_FLR_LO]     = rgb565(208, 170, 122);
        pp_palette[P_FLR_SEAM]   = rgb565(174, 134, 88);
        pp_palette[P_FLR_RIM]    = rgb565(126, 90, 54);
        pp_palette[P_FLR_HOLE]   = rgb565(32, 22, 14);
        pp_palette[P_FLR_ACCENT] = rgb565(242, 214, 174);
    } else if (G.floor_mode == FLOOR_MIDNIGHT) {
        fr = 24; fg = 32; fb = 54;
        pp_palette[P_FLR_HI]     = rgb565(34, 46, 74);
        pp_palette[P_FLR_MID]    = rgb565(24, 32, 54);
        pp_palette[P_FLR_LO]     = rgb565(18, 24, 42);
        pp_palette[P_FLR_SEAM]   = rgb565(38, 52, 82);
        pp_palette[P_FLR_RIM]    = rgb565(12, 16, 30);
        pp_palette[P_FLR_HOLE]   = rgb565(4, 6, 12);
        pp_palette[P_FLR_ACCENT] = rgb565(48, 66, 104);
    } else { /* FLOOR_MEADOW */
        fr = 142; fg = 194; fb = 114;
        pp_palette[P_FLR_HI]     = rgb565(156, 208, 126);
        pp_palette[P_FLR_MID]    = rgb565(142, 194, 114);
        pp_palette[P_FLR_LO]     = rgb565(126, 178, 98);
        pp_palette[P_FLR_SEAM]   = rgb565(108, 158, 82);
        pp_palette[P_FLR_RIM]    = rgb565(74, 118, 56);
        pp_palette[P_FLR_HOLE]   = rgb565(24, 42, 18);
        pp_palette[P_FLR_ACCENT] = rgb565(184, 226, 150);
    }

    pp_palette[P_SHADOW]      = rgb565_mix(fr, fg, fb, 14, 10, 8, 0.42f);
    pp_palette[P_SHADOW_SOFT] = rgb565_mix(fr, fg, fb, 14, 10, 8, 0.24f);
    pp_palette[P_PAW_HIT]     = rgb565_mix(fr, fg, fb, 255, 198, 68, 0.72f);
    pp_palette[P_PAW_MISS]    = rgb565_mix(fr, fg, fb, 255, 134, 166, 0.42f);
    pp_palette[P_PAW_FADE]    = rgb565_mix(fr, fg, fb, 255, 180, 170, 0.20f);
    pp_palette[P_DUST]        = rgb565_mix(fr, fg, fb, 255, 252, 244, 0.65f);

    /* Mouse fur theme (with automatic dark/light tuning for crisp pop!) */
    int fur = G.fur_mode;
    if (fur == FUR_CYCLE) fur = G.cycle_fur_idx & 3;
    if (fur == FUR_GREY) {
        /* Classic slate-charcoal field mouse (pops on wood & meadow, brighter mid-silver on midnight!) */
        bool dark_flr = (G.floor_mode == FLOOR_MIDNIGHT);
        pp_palette[P_INK]       = dark_flr ? rgb565(10, 12, 18)   : rgb565(26, 28, 36);
        pp_palette[P_FUR_DK]    = dark_flr ? rgb565(118, 128, 146): rgb565(82, 88, 102);
        pp_palette[P_FUR_MID]   = dark_flr ? rgb565(162, 174, 194): rgb565(118, 126, 142);
        pp_palette[P_FUR_HI]    = dark_flr ? rgb565(212, 222, 238): rgb565(166, 174, 190);
        pp_palette[P_PINK_DK]   = rgb565(222, 108, 142);
        pp_palette[P_PINK_HI]   = rgb565(255, 158, 188);
        pp_palette[P_TAIL_DK]   = rgb565(214, 102, 136);
        pp_palette[P_TAIL_HI]   = rgb565(255, 168, 194);
        pp_palette[P_WHISKER]   = dark_flr ? rgb565(240, 246, 255): rgb565(56, 52, 54);
        pp_palette[P_EYE_GLINT] = rgb565(255, 255, 255);
        pp_palette[P_PAW_FOOT]  = rgb565(248, 146, 174);
    } else if (fur == FUR_CREAM) {
        /* Snowy white mouse with rosy ears & pink tail */
        pp_palette[P_INK]       = rgb565(42, 34, 48);
        pp_palette[P_FUR_DK]    = rgb565(196, 188, 178);
        pp_palette[P_FUR_MID]   = rgb565(242, 236, 226);
        pp_palette[P_FUR_HI]    = rgb565(255, 255, 255);
        pp_palette[P_PINK_DK]   = rgb565(232, 116, 150);
        pp_palette[P_PINK_HI]   = rgb565(255, 166, 196);
        pp_palette[P_TAIL_DK]   = rgb565(224, 112, 144);
        pp_palette[P_TAIL_HI]   = rgb565(255, 172, 198);
        pp_palette[P_WHISKER]   = (G.floor_mode == FLOOR_MIDNIGHT) ? rgb565(230, 240, 255) : rgb565(72, 60, 68);
        pp_palette[P_EYE_GLINT] = rgb565(255, 255, 255);
        pp_palette[P_PAW_FOOT]  = rgb565(255, 154, 184);
    } else if (fur == FUR_CATVIS) {
        /* Peak Feline Dichromatic Cone Palette: electric lemon-yellow body + vivid cyan-blue tail/ears! */
        pp_palette[P_INK]       = rgb565(14, 24, 46);
        pp_palette[P_FUR_DK]    = rgb565(214, 174, 20);
        pp_palette[P_FUR_MID]   = rgb565(255, 226, 48);
        pp_palette[P_FUR_HI]    = rgb565(255, 250, 156);
        pp_palette[P_PINK_DK]   = rgb565(26, 156, 224);
        pp_palette[P_PINK_HI]   = rgb565(84, 232, 255);
        pp_palette[P_TAIL_DK]   = rgb565(28, 164, 236);
        pp_palette[P_TAIL_HI]   = rgb565(114, 242, 255);
        pp_palette[P_WHISKER]   = rgb565(255, 255, 255);
        pp_palette[P_EYE_GLINT] = rgb565(255, 255, 255);
        pp_palette[P_PAW_FOOT]  = rgb565(90, 224, 255);
    } else {
        /* Bonus Cycle #4: Warm Cinnamon Ginger Mouse */
        pp_palette[P_INK]       = rgb565(42, 22, 14);
        pp_palette[P_FUR_DK]    = rgb565(168, 86, 36);
        pp_palette[P_FUR_MID]   = rgb565(224, 128, 56);
        pp_palette[P_FUR_HI]    = rgb565(252, 178, 102);
        pp_palette[P_PINK_DK]   = rgb565(228, 118, 138);
        pp_palette[P_PINK_HI]   = rgb565(255, 168, 186);
        pp_palette[P_TAIL_DK]   = rgb565(214, 108, 128);
        pp_palette[P_TAIL_HI]   = rgb565(255, 166, 184);
        pp_palette[P_WHISKER]   = (G.floor_mode == FLOOR_MIDNIGHT) ? rgb565(255, 242, 226) : rgb565(68, 42, 28);
        pp_palette[P_EYE_GLINT] = rgb565(255, 255, 255);
        pp_palette[P_PAW_FOOT]  = rgb565(248, 148, 168);
    }

    /* Effects & Human Settings UI */
    pp_palette[P_WHITE]       = rgb565(255, 255, 255);
    pp_palette[P_GOLD]        = rgb565(255, 214, 62);
    pp_palette[P_GOLD_DK]     = rgb565(188, 136, 20);
    pp_palette[P_CYAN]        = rgb565(72, 232, 255);
    pp_palette[P_CORAL]       = rgb565(255, 108, 128);
    pp_palette[P_MINT]        = rgb565(92, 232, 168);
    pp_palette[P_PANEL_BG]    = rgb565(20, 26, 40);
    pp_palette[P_PANEL_EDGE]  = rgb565(84, 108, 146);
    pp_palette[P_PANEL_BTN]   = rgb565(34, 44, 66);
    pp_palette[P_PANEL_HI]    = rgb565(50, 66, 98);
    pp_palette[P_CREAM]       = rgb565(246, 242, 232);
    pp_palette[P_MUTED]       = rgb565(152, 168, 194);
    pp_palette[P_BTN_PLAY]    = rgb565(46, 184, 114);
    pp_palette[P_BTN_PLAY_DK] = rgb565(26, 118, 72);
    pp_palette[P_BTN_LIB]     = rgb565(222, 148, 42);
    pp_palette[P_BTN_LIB_DK]  = rgb565(146, 88, 18);

    G.pal_dirty = false;
    G.pal_gen++;
}

void draw_init(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int r2 = VIEW_R * VIEW_R - dy * dy;
        if (r2 <= 0) {
            pp_xa[y] = LW;
            pp_xb[y] = 0;
        } else {
            int dx = (int)sqrtf((float)r2);
            pp_xa[y] = (uint8_t)maxi(0, LC - dx);
            pp_xb[y] = (uint8_t)mini(LW, LC + dx + 1);
        }
    }
}

void game_frame_begin(void)
{
    D.ui              = G.ui;
    D.mstate          = G.mstate;
    D.mx              = G.mx;
    D.my              = G.my;
    D.ang             = G.ang;
    D.speed           = G.speed;
    D.gait_phase      = G.gait_phase;
    D.whisker_ph      = G.whisker_ph;
    D.hop_z           = G.hop_z;
    D.exclamation_t   = G.exclamation_t;
    D.hit_ring_t      = G.hit_ring_t;
    D.hit_ring_x      = G.hit_ring_x;
    D.hit_ring_y      = G.hit_ring_y;
    D.plus1_t         = G.plus1_t;
    D.plus1_x         = G.plus1_x;
    D.plus1_y         = G.plus1_y;
    D.toast_t         = G.toast_t;
    memcpy(D.toast, G.toast, sizeof(D.toast));
    memcpy(D.tail, G.tail, sizeof(D.tail));
    memcpy(D.sparks, G.sparks, sizeof(D.sparks));
    memcpy(D.paws, G.paws, sizeof(D.paws));
    memcpy(D.dust, G.dust, sizeof(D.dust));
    D.session_catches = G.session_catches;
    D.total_catches   = G.total_catches;
    D.best_session    = G.best_session;
    D.speed_mode      = G.speed_mode;
    D.hide_mode       = G.hide_mode;
    D.fur_mode        = G.fur_mode;
    D.floor_mode      = G.floor_mode;
    D.sound_mode      = G.sound_mode;
    D.show_score      = G.show_score;
    D.bright_level    = G.bright_level;
}

/* --- Low-level clipped band drawing primitives --- */
static inline void pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x < pp_xa[y] || x >= pp_xb[y]) return;
    B->px[(y - B->y0) * LWP + x] = c;
}

static inline void hspan(const band_t *B, int y, int x0, int x1, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x0 < pp_xa[y]) x0 = pp_xa[y];
    if (x1 > pp_xb[y]) x1 = pp_xb[y];
    if (x0 >= x1) return;
    memset(B->px + (y - B->y0) * LWP + x0, c, (size_t)(x1 - x0));
}

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int y0 = maxi(y, B->y0);
    int y1 = mini(y + h, B->y1);
    for (int yy = y0; yy < y1; yy++) hspan(B, yy, x, x + w, c);
}

static void fill_circle(const band_t *B, float cx, float cy, float r, uint8_t c)
{
    if (r <= 0.4f) return;
    int iy0 = maxi((int)floorf(cy - r), B->y0);
    int iy1 = mini((int)ceilf(cy + r), B->y1 - 1);
    float r2 = r * r;
    for (int y = iy0; y <= iy1; y++) {
        float dy = (float)y + 0.5f - cy;
        float rem = r2 - dy * dy;
        if (rem <= 0.0f) continue;
        float dx = sqrtf(rem);
        int x0 = (int)floorf(cx - dx + 0.5f);
        int x1 = (int)ceilf(cx + dx - 0.5f) + 1;
        hspan(B, y, x0, x1, c);
    }
}

static void draw_ring(const band_t *B, float cx, float cy, float r, float thick, uint8_t c)
{
    if (r <= 1.0f) return;
    float ro = r + thick * 0.5f;
    float ri = fmaxf(0.0f, r - thick * 0.5f);
    float ro2 = ro * ro, ri2 = ri * ri;
    int iy0 = maxi((int)floorf(cy - ro), B->y0);
    int iy1 = mini((int)ceilf(cy + ro), B->y1 - 1);
    for (int y = iy0; y <= iy1; y++) {
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        if (dy2 >= ro2) continue;
        int ox = (int)sqrtf(ro2 - dy2);
        if (dy2 >= ri2) {
            hspan(B, y, (int)cx - ox, (int)cx + ox + 1, c);
        } else {
            int ix = (int)sqrtf(ri2 - dy2);
            hspan(B, y, (int)cx - ox, (int)cx - ix + 1, c);
            hspan(B, y, (int)cx + ix, (int)cx + ox + 1, c);
        }
    }
}

static void draw_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c)
{
    int miny = mini(y0, y1), maxy = maxi(y0, y1);
    if (maxy < B->y0 || miny >= B->y1) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        pset(B, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_capsule(const band_t *B, float ax, float ay, float bx, float by,
                         float ra, float rb, uint8_t c)
{
    float miny = fminf(ay - ra, by - rb);
    float maxy = fmaxf(ay + ra, by + rb);
    if (maxy < (float)B->y0 || miny >= (float)B->y1) return;
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    int steps = (int)ceilf(len * 1.15f);
    if (steps < 2) steps = 2;
    if (steps > 14) steps = 14;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / (float)steps;
        fill_circle(B, ax + dx * t, ay + dy * t, ra + (rb - ra) * t, c);
    }
}

static void draw_round_box(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t edge)
{
    if (y + h <= B->y0 || y >= B->y1) return;
    fill_rect(B, x + 2, y, w - 4, 1, edge);
    fill_rect(B, x + 1, y + 1, w - 2, 1, edge);
    fill_rect(B, x, y + 2, w, h - 4, edge);
    fill_rect(B, x + 1, y + h - 2, w - 2, 1, edge);
    fill_rect(B, x + 2, y + h - 1, w - 4, 1, edge);
    if (w > 4 && h > 4) {
        fill_rect(B, x + 2, y + 1, w - 4, h - 2, bg);
        fill_rect(B, x + 1, y + 2, w - 2, h - 4, bg);
    }
}

/* Crisp compact 5x7 pixel font for minimal human UI & score badge */
static const uint8_t FONT5X7[][5] = {
    [' ' - 32] = {0x00,0x00,0x00,0x00,0x00},
    ['!' - 32] = {0x00,0x00,0x5F,0x00,0x00},
    ['+' - 32] = {0x08,0x08,0x3E,0x08,0x08},
    ['-' - 32] = {0x08,0x08,0x08,0x08,0x08},
    ['.' - 32] = {0x00,0x60,0x60,0x00,0x00},
    ['/' - 32] = {0x20,0x10,0x08,0x04,0x02},
    ['0' - 32] = {0x3E,0x51,0x49,0x45,0x3E},
    ['1' - 32] = {0x00,0x42,0x7F,0x40,0x00},
    ['2' - 32] = {0x42,0x61,0x51,0x49,0x46},
    ['3' - 32] = {0x21,0x41,0x45,0x4B,0x31},
    ['4' - 32] = {0x18,0x14,0x12,0x7F,0x10},
    ['5' - 32] = {0x27,0x45,0x45,0x45,0x39},
    ['6' - 32] = {0x3C,0x4A,0x49,0x49,0x30},
    ['7' - 32] = {0x01,0x71,0x09,0x05,0x03},
    ['8' - 32] = {0x36,0x49,0x49,0x49,0x36},
    ['9' - 32] = {0x06,0x49,0x49,0x29,0x1E},
    [':' - 32] = {0x00,0x36,0x36,0x00,0x00},
    ['A' - 32] = {0x7E,0x11,0x11,0x11,0x7E},
    ['B' - 32] = {0x7F,0x49,0x49,0x49,0x36},
    ['C' - 32] = {0x3E,0x41,0x41,0x41,0x22},
    ['D' - 32] = {0x7F,0x41,0x41,0x22,0x1C},
    ['E' - 32] = {0x7F,0x49,0x49,0x49,0x41},
    ['F' - 32] = {0x7F,0x09,0x09,0x09,0x01},
    ['G' - 32] = {0x3E,0x41,0x49,0x49,0x7A},
    ['H' - 32] = {0x7F,0x08,0x08,0x08,0x7F},
    ['I' - 32] = {0x00,0x41,0x7F,0x41,0x00},
    ['J' - 32] = {0x20,0x40,0x41,0x3F,0x01},
    ['K' - 32] = {0x7F,0x08,0x14,0x22,0x41},
    ['L' - 32] = {0x7F,0x40,0x40,0x40,0x40},
    ['M' - 32] = {0x7F,0x02,0x0C,0x02,0x7F},
    ['N' - 32] = {0x7F,0x04,0x08,0x10,0x7F},
    ['O' - 32] = {0x3E,0x41,0x41,0x41,0x3E},
    ['P' - 32] = {0x7F,0x09,0x09,0x09,0x06},
    ['Q' - 32] = {0x3E,0x41,0x51,0x21,0x5E},
    ['R' - 32] = {0x7F,0x09,0x19,0x29,0x46},
    ['S' - 32] = {0x46,0x49,0x49,0x49,0x31},
    ['T' - 32] = {0x01,0x01,0x7F,0x01,0x01},
    ['U' - 32] = {0x3F,0x40,0x40,0x40,0x3F},
    ['V' - 32] = {0x1F,0x20,0x40,0x20,0x1F},
    ['W' - 32] = {0x3F,0x40,0x38,0x40,0x3F},
    ['X' - 32] = {0x63,0x14,0x08,0x14,0x63},
    ['Y' - 32] = {0x07,0x08,0x70,0x08,0x07},
    ['Z' - 32] = {0x61,0x51,0x49,0x45,0x43},
};

static int text_width(const char *s, int sc)
{
    int n = (int)strlen(s);
    return n > 0 ? n * 6 * sc - sc : 0;
}

static void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int sc)
{
    if (y + 7 * sc <= B->y0 || y >= B->y1) return;
    while (*s) {
        unsigned char ch = (unsigned char)*s++;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        if (ch >= 32 && ch <= 'Z') {
            const uint8_t *col = FONT5X7[ch - 32];
            for (int i = 0; i < 5; i++) {
                uint8_t bits = col[i];
                for (int j = 0; j < 7; j++) {
                    if (bits & (1u << j)) fill_rect(B, x + i * sc, y + j * sc, sc, sc, c);
                }
            }
        }
        x += 6 * sc;
    }
}

/* --- 1. Top-Down Playfloor + 6 Rim Mouse Burrows --- */
static void draw_floor(const band_t *B)
{
    for (int y = B->y0; y < B->y1; y++) {
        int x0 = pp_xa[y], x1 = pp_xb[y];
        if (x0 >= x1) continue;
        uint8_t *row = B->px + (y - B->y0) * LWP;
        int dy = y - LC;
        int dy2 = dy * dy;

        if (D.floor_mode == FLOOR_WOOD) {
            int plank = y / 18;
            int py = y % 18;
            bool seam_y = (py == 0);
            int joint_off = (plank & 1) ? 34 : 0;
            uint8_t base = (plank % 3 == 0) ? P_FLR_HI : ((plank % 3 == 1) ? P_FLR_MID : P_FLR_LO);
            bool grain_y = (py == 4 || py == 13);

            for (int x = x0; x < x1; x++) {
                int dx = x - LC;
                int r2 = dx * dx + dy2;
                if (r2 >= (VIEW_R - 4) * (VIEW_R - 4)) {
                    row[x] = P_FLR_RIM;
                } else if (seam_y || ((x + joint_off) % 68 == 0)) {
                    row[x] = P_FLR_SEAM;
                } else if (grain_y && (((x + plank * 29) & 63) < 22)) {
                    row[x] = (base == P_FLR_HI) ? P_FLR_ACCENT : P_FLR_HI;
                } else {
                    row[x] = base;
                }
            }
        } else if (D.floor_mode == FLOOR_MIDNIGHT) {
            for (int x = x0; x < x1; x++) {
                int dx = x - LC;
                int r2 = dx * dx + dy2;
                if (r2 >= (VIEW_R - 4) * (VIEW_R - 4)) {
                    row[x] = P_FLR_RIM;
                } else if (r2 < 56 * 56) {
                    row[x] = (((x ^ y) & 15) == 0) ? P_FLR_ACCENT : P_FLR_HI;
                } else if (r2 < 92 * 92) {
                    row[x] = (((x + y * 3) & 31) == 0) ? P_FLR_SEAM : P_FLR_MID;
                } else {
                    row[x] = P_FLR_LO;
                }
            }
        } else { /* FLOOR_MEADOW */
            for (int x = x0; x < x1; x++) {
                int dx = x - LC;
                int r2 = dx * dx + dy2;
                if (r2 >= (VIEW_R - 4) * (VIEW_R - 4)) {
                    row[x] = P_FLR_RIM;
                } else {
                    uint8_t c = (r2 < 62 * 62) ? P_FLR_HI : ((r2 < 96 * 96) ? P_FLR_MID : P_FLR_LO);
                    uint32_t h = (uint32_t)(x * 73856093u ^ y * 19349663u);
                    if ((h & 255u) < 3u) c = P_FLR_ACCENT;
                    else if ((h & 255u) == 255u) c = P_FLR_SEAM;
                    row[x] = c;
                }
            }
        }
    }

    /* 6 cozy rim hidey-holes tucked around the circular baseboard */
    for (int i = 0; i < NUM_HOLES; i++) {
        float hx = (float)LC + cosf(PP_HOLE_ANG[i]) * ((float)VIEW_R + 2.0f);
        float hy = (float)LC + sinf(PP_HOLE_ANG[i]) * ((float)VIEW_R + 2.0f);
        fill_circle(B, hx, hy, 13.5f, P_FLR_RIM);
        fill_circle(B, hx, hy, 10.5f, P_FLR_HOLE);
    }
}

/* --- 2. Fading Top-Down Cat Paw Stamps --- */
static void draw_paw_stamp(const band_t *B, const paw_stamp_t *p)
{
    float t = p->life / p->max_life;
    uint8_t col;
    if (p->is_hit) col = (t < 0.45f) ? P_PAW_HIT : ((t < 0.78f) ? P_PAW_MISS : P_PAW_FADE);
    else           col = (t < 0.50f) ? P_PAW_MISS : P_PAW_FADE;

    float fx = cosf(p->ang), fy = sinf(p->ang);
    float rx = -fy, ry = fx;

    /* Plump feline central palm pad */
    fill_circle(B, p->x - fx * 1.5f, p->y - fy * 1.5f, 5.6f, col);
    fill_circle(B, p->x - fx * 4.2f - rx * 3.0f, p->y - fy * 4.2f - ry * 3.0f, 3.6f, col);
    fill_circle(B, p->x - fx * 4.2f + rx * 3.0f, p->y - fy * 4.2f + ry * 3.0f, 3.6f, col);

    /* 4 fanned toe beans */
    static const float TX[4] = { 4.2f, 7.2f, 7.2f, 4.2f };
    static const float TY[4] = { -7.6f, -3.0f, 3.0f, 7.6f };
    for (int i = 0; i < 4; i++) {
        float bx = p->x + fx * TX[i] + rx * TY[i];
        float by = p->y + fy * TX[i] + ry * TY[i];
        fill_circle(B, bx, by, 2.7f, col);
    }
}

/* --- 3. Top-Down Mouse with 10-Segment Articulated Whipping Tail --- */
static void draw_mouse(const band_t *B)
{
    if (D.mstate == MS_HIDDEN) return;

    float fx = cosf(D.ang), fy = sinf(D.ang);
    float rx = -fy, ry = fx;
    float lift = D.hop_z * 0.45f;
    float mx = D.mx, my = D.my - lift;

    /* Quick band reject (body + max tail span ~64 px) */
    float miny = my - 26.0f, maxy = my + 26.0f;
    for (int i = 0; i < TAIL_SEGS; i++) {
        if (D.tail[i].y - 6.0f < miny) miny = D.tail[i].y - 6.0f;
        if (D.tail[i].y + 6.0f > maxy) maxy = D.tail[i].y + 6.0f;
    }
    if (maxy + 10.0f < (float)B->y0 || miny - 10.0f >= (float)B->y1) return;

    /* Pass 1: Soft top-down ground drop shadow */
    float shx = 2.6f + lift * 0.35f, shy = 3.4f + lift * 0.45f;
    for (int i = 0; i < TAIL_SEGS - 1; i++) {
        float r0 = 2.4f - (float)i * 0.16f;
        float r1 = 2.4f - (float)(i + 1) * 0.16f;
        draw_capsule(B, D.tail[i].x + shx, D.tail[i].y + shy,
                     D.tail[i + 1].x + shx, D.tail[i + 1].y + shy,
                     r0, r1, P_SHADOW_SOFT);
    }
    fill_circle(B, D.mx - fx * 7.2f + shx, D.my - fy * 7.2f + shy, 10.6f, P_SHADOW);
    fill_circle(B, D.mx - fx * 1.0f + shx, D.my - fy * 1.0f + shy,  9.6f, P_SHADOW);
    fill_circle(B, D.mx + fx * 5.4f + shx, D.my + fy * 5.4f + shy,  7.4f, P_SHADOW);
    fill_circle(B, D.mx + fx * 11.2f + shx, D.my + fy * 11.2f + shy, 4.4f, P_SHADOW);

    /* Pass 2: 10-segment tapered articulated whipping tail (outline -> shade -> specular ridge) */
    for (int i = 0; i < TAIL_SEGS - 1; i++) {
        float r0 = 3.5f - (float)i * 0.19f;
        float r1 = 3.5f - (float)(i + 1) * 0.19f;
        draw_capsule(B, D.tail[i].x, D.tail[i].y - lift * 0.5f,
                     D.tail[i + 1].x, D.tail[i + 1].y - lift * 0.5f,
                     r0, r1, P_INK);
    }
    for (int i = 0; i < TAIL_SEGS - 1; i++) {
        float r0 = 2.5f - (float)i * 0.16f;
        float r1 = 2.5f - (float)(i + 1) * 0.16f;
        draw_capsule(B, D.tail[i].x, D.tail[i].y - lift * 0.5f,
                     D.tail[i + 1].x, D.tail[i + 1].y - lift * 0.5f,
                     r0, r1, P_TAIL_DK);
    }
    for (int i = 0; i < TAIL_SEGS - 2; i++) {
        float r0 = 1.45f - (float)i * 0.10f;
        float r1 = 1.45f - (float)(i + 1) * 0.10f;
        draw_capsule(B, D.tail[i].x - 0.5f, D.tail[i].y - 0.5f - lift * 0.5f,
                     D.tail[i + 1].x - 0.5f, D.tail[i + 1].y - 0.5f - lift * 0.5f,
                     r0, r1, P_TAIL_HI);
    }

    /* Pass 3: 4 scurrying little pink paws (alternating diagonal gait when moving) */
    float move_amp = (D.mstate == MS_SNIFF) ? 0.0f : (D.mstate == MS_PEEK ? 0.45f : 1.0f);
    float sL = sinf(D.gait_phase) * 3.8f * move_amp;
    float sR = -sL;
    float paw_out = (D.mstate == MS_SNIFF) ? 0.72f : 1.0f;
    float paws[4][2] = {
        {  5.5f + sL, -8.8f * paw_out }, /* front-left */
        {  5.5f + sR,  8.8f * paw_out }, /* front-right */
        { -8.2f + sR, -9.8f * paw_out }, /* back-left */
        { -8.2f + sL,  9.8f * paw_out }, /* back-right */
    };
    for (int i = 0; i < 4; i++) {
        float px = mx + fx * paws[i][0] + rx * paws[i][1];
        float py = my + fy * paws[i][0] + ry * paws[i][1];
        fill_circle(B, px, py, 2.7f, P_INK);
        fill_circle(B, px, py, 1.8f, P_PAW_FOOT);
    }

    /* Pass 4: Teardrop plump top-down body (dark outline -> rim fur -> main fur -> dorsal sheen) */
    static const float BODY_X[5] = { -7.6f, -1.2f, 5.2f, 10.8f, 14.6f };
    static const float BODY_R[5] = { 10.2f,  9.3f, 7.3f,  4.5f,  2.5f };

    for (int i = 0; i < 5; i++) {
        fill_circle(B, mx + fx * BODY_X[i], my + fy * BODY_X[i], BODY_R[i] + 1.35f, P_INK);
    }
    for (int i = 0; i < 5; i++) {
        fill_circle(B, mx + fx * BODY_X[i], my + fy * BODY_X[i], BODY_R[i], P_FUR_DK);
    }
    for (int i = 0; i < 5; i++) {
        fill_circle(B, mx + fx * BODY_X[i] - 0.6f, my + fy * BODY_X[i] - 0.7f,
                    BODY_R[i] - 1.15f, P_FUR_MID);
    }
    /* Soft dorsal crown highlight along upper back */
    fill_circle(B, mx - fx * 6.5f - 1.2f, my - fy * 6.5f - 1.5f, 5.2f, P_FUR_HI);
    fill_circle(B, mx - fx * 0.8f - 1.0f, my - fy * 0.8f - 1.4f, 4.4f, P_FUR_HI);
    fill_circle(B, mx + fx * 4.4f - 0.8f, my + fy * 4.4f - 1.1f, 3.0f, P_FUR_HI);

    /* Pass 5: Two iconic round top-down mouse ears with rosy pink inner cups */
    float ear_wig = sinf(D.whisker_ph * 0.45f) * (D.mstate == MS_SNIFF ? 0.85f : 0.35f);
    for (int side = -1; side <= 1; side += 2) {
        float ex = mx + fx * 3.0f + rx * ((float)side * (8.2f + ear_wig));
        float ey = my + fy * 3.0f + ry * ((float)side * (8.2f + ear_wig));
        fill_circle(B, ex, ey, 5.8f, P_INK);
        fill_circle(B, ex, ey, 4.7f, P_FUR_MID);
        float ix = ex + fx * 1.1f + rx * ((float)side * 0.4f);
        float iy = ey + fy * 1.1f + ry * ((float)side * 0.4f);
        fill_circle(B, ix, iy, 3.3f, P_PINK_DK);
        fill_circle(B, ix - 0.4f, iy - 0.5f, 2.0f, P_PINK_HI);
    }

    /* Pass 6: Glossy dark bead eyes + white glints */
    for (int side = -1; side <= 1; side += 2) {
        float ex = mx + fx * 9.8f + rx * ((float)side * 3.5f);
        float ey = my + fy * 9.8f + ry * ((float)side * 3.5f);
        fill_circle(B, ex, ey, 2.2f, P_INK);
        pset(B, (int)roundf(ex + fx * 0.6f - 0.4f), (int)roundf(ey + fy * 0.6f - 0.5f), P_EYE_GLINT);
    }

    /* Pass 7: 6 fine quivering whiskers fanning out from the snout */
    float wamp = (D.mstate == MS_SNIFF || D.mstate == MS_PEEK) ? 0.14f : 0.05f;
    static const float WANG[3] = { 0.92f, 1.32f, 1.72f };
    static const float WLEN[3] = { 11.5f, 13.0f, 10.5f };
    for (int side = -1; side <= 1; side += 2) {
        float ax = mx + fx * 13.2f + rx * ((float)side * 2.2f);
        float ay = my + fy * 13.2f + ry * ((float)side * 2.2f);
        for (int k = 0; k < 3; k++) {
            float vib = sinf(D.whisker_ph + (float)(k * 2 + side)) * wamp;
            float a = D.ang + (float)side * (WANG[k] + vib);
            float bx = ax + cosf(a) * WLEN[k];
            float by = ay + sinf(a) * WLEN[k];
            draw_line(B, (int)roundf(ax), (int)roundf(ay), (int)roundf(bx), (int)roundf(by), P_WHISKER);
        }
    }

    /* Pass 8: Cute twitching pink button nose */
    float ntw = sinf(D.whisker_ph * 0.9f) * ((D.mstate == MS_SNIFF || D.mstate == MS_PEEK) ? 0.85f : 0.25f);
    float nx = mx + fx * 16.4f + rx * ntw;
    float ny = my + fy * 16.4f + ry * ntw;
    fill_circle(B, nx, ny, 2.6f, P_INK);
    fill_circle(B, nx, ny, 1.85f, P_PINK_HI);
    pset(B, (int)roundf(nx - 0.5f), (int)roundf(ny - 0.5f), P_WHITE);

    /* Cute startled "!" on near-miss spook or BOOT call */
    if (D.exclamation_t > 0.0f) {
        int ix = (int)roundf(mx) - 4;
        int iy = (int)roundf(my) - 31;
        if (iy < 18) iy = (int)roundf(my) + 20;
        draw_text(B, "!", ix + 1, iy + 1, P_INK, 2);
        draw_text(B, "!", ix, iy, P_GOLD, 2);
    }
}

/* --- 4. Dust (under mouse) & Sparks + Minimal Top Counter (over mouse) --- */
static void draw_dust(const band_t *B)
{
    for (int i = 0; i < MAX_DUST; i++) {
        if (!D.dust[i].active) continue;
        float t = D.dust[i].life / D.dust[i].max_life;
        float r = D.dust[i].rad * (1.0f - t * 0.65f);
        if (r > 0.7f) fill_circle(B, D.dust[i].x, D.dust[i].y, r, P_DUST);
    }
}

static void draw_effects_and_hud(const band_t *B)
{
    /* Expanding golden hit ring */
    if (D.hit_ring_t > 0.0f) {
        float t = 1.0f - (D.hit_ring_t / 0.55f);
        float r = 10.0f + t * 44.0f;
        draw_ring(B, D.hit_ring_x, D.hit_ring_y, r, (1.0f - t) * 4.0f + 1.2f,
                  (t < 0.45f) ? P_GOLD : P_CYAN);
    }

    /* Celebration sparkles / starburst stars */
    for (int i = 0; i < MAX_SPARKS; i++) {
        if (!D.sparks[i].active) continue;
        float t = D.sparks[i].life / D.sparks[i].max_life;
        int sx = (int)roundf(D.sparks[i].x);
        int sy = (int)roundf(D.sparks[i].y);
        int sz = (int)D.sparks[i].size;
        if (t > 0.65f && sz > 1) sz = 1;
        /* Crisp little 4-point star sparkle */
        fill_rect(B, sx - sz, sy, sz * 2 + 1, 1, D.sparks[i].col);
        fill_rect(B, sx, sy - sz, 1, sz * 2 + 1, D.sparks[i].col);
        if (sz >= 2) pset(B, sx, sy, P_WHITE);
    }

    /* Floating "+1" pop on hit (only when score is enabled) */
    if (D.show_score && D.plus1_t > 0.0f) {
        float t = 1.0f - (D.plus1_t / 0.85f);
        int px = (int)roundf(D.plus1_x) - 10;
        int py = (int)roundf(D.plus1_y - t * 18.0f);
        draw_text(B, "+1", px + 1, py + 1, P_INK, 2);
        draw_text(B, "+1", px, py, P_GOLD, 2);
    }

    /* Minimal unobtrusive top-rim catch badge (no buttons anywhere on screen so cats can't mis-tap!) */
    if (D.show_score && D.ui == UI_PLAY) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u", (unsigned)D.session_catches);
        int tw = text_width(buf, 1);
        int pw = tw + 12;
        if (pw < 26) pw = 26;
        int px = LC - pw / 2;
        draw_round_box(B, px, 10, pw, 13, P_PANEL_BG, P_PANEL_EDGE);
        draw_text(B, buf, LC - tw / 2, 13, P_GOLD, 1);
    }

    /* Brief fading startup toast */
    if (D.toast_t > 0.0f && D.ui == UI_PLAY) {
        int tw = text_width(D.toast, 2);
        int pw = tw + 14;
        int px = LC - pw / 2;
        draw_round_box(B, px, 34, pw, 22, P_PANEL_BG, P_GOLD);
        draw_text(B, D.toast, LC - tw / 2, 38, P_CREAM, 2);
    }
}

/* --- 5. Cat-Proof Human Settings Menu (Toggled ONLY via 2nd Hardware Button PWR) --- */
static void draw_setting_row(const band_t *B, int x, int y, int w, int h,
                             const char *label, const char *val, uint8_t val_col)
{
    draw_round_box(B, x, y, w, h, P_PANEL_BTN, P_PANEL_EDGE);
    draw_text(B, label, x + 7, y + 7, P_MUTED, 1);
    int vw = text_width(val, 1);
    draw_text(B, val, x + w - vw - 7, y + 7, val_col, 1);
}

static void draw_settings(const band_t *B)
{
    static const char *const SPD_LBL[SPD_COUNT]   = { "SLOW", "NORM", "ZIP" };
    static const char *const HIDE_LBL[HIDE_COUNT] = { "2S", "3-5S", "5-7S" };
    static const char *const FUR_LBL[FUR_COUNT]   = { "GREY", "WHITE", "CAT-VIS", "CYCLE" };
    static const char *const FLR_LBL[FLOOR_COUNT] = { "WOOD", "NIGHT", "MEADOW" };
    static const char *const BRI_LBL[5]           = { "NIGHT", "DIM", "MED", "HIGH", "MAX" };
    static const char *const SND_LBL[3]           = { "MUTE", "QUIET", "ON" };

    /* Subtle dark translucent-style circular dim backdrop inside screen */
    fill_circle(B, (float)LC, (float)LC, (float)VIEW_R - 3.0f, P_PANEL_BG);
    draw_ring(B, (float)LC, (float)LC, (float)VIEW_R - 4.0f, 2.5f, P_PANEL_EDGE);

    /* Title & lifetime catches (generous breathing room inside circular rim) */
    const char *hdr = "PAW POUNCE";
    draw_text(B, hdr, LC - text_width(hdr, 2) / 2, 26, P_GOLD, 2);

    char sub[32];
    snprintf(sub, sizeof(sub), "CATCHES %u  TOTAL %u",
             (unsigned)D.session_catches, (unsigned)D.total_catches);
    draw_text(B, sub, LC - text_width(sub, 1) / 2, 43, P_CREAM, 1);

    /* Row 1: SPEED | HIDE */
    draw_setting_row(B, 34,  54, 80, 21, "SPD",   SPD_LBL[D.speed_mode % SPD_COUNT],   P_CYAN);
    draw_setting_row(B, 118, 54, 80, 21, "HIDE",  HIDE_LBL[D.hide_mode % HIDE_COUNT],  P_GOLD);

    /* Row 2 & 3: MOUSE & FLOOR */
    draw_setting_row(B, 34, 78,  164, 21, "MOUSE", FUR_LBL[D.fur_mode % FUR_COUNT],    P_MINT);
    draw_setting_row(B, 34, 102, 164, 21, "FLOOR", FLR_LBL[D.floor_mode % FLOOR_COUNT],P_CREAM);

    /* Row 4: Screen Dimmer / Brightness slider: [-] [sun + 5 bars + level] [+] */
    int bl = (int)D.bright_level;
    if (bl < 1) bl = 1; else if (bl > 5) bl = 5;
    draw_round_box(B, 34,  126, 27, 21, P_PANEL_BTN, (bl > 1) ? P_PANEL_EDGE : P_PANEL_BTN);
    fill_rect(B, 43, 135, 9, 3, (bl > 1) ? P_CREAM : P_MUTED); /* crisp '-' */

    draw_round_box(B, 64,  126, 104, 21, P_PANEL_BTN, P_PANEL_EDGE);
    /* Tiny sun glyph at (72, 136) */
    fill_rect(B, 71, 135, 3, 3, P_GOLD);
    pset(B, 72, 133, P_GOLD); pset(B, 72, 139, P_GOLD);
    pset(B, 69, 136, P_GOLD); pset(B, 75, 136, P_GOLD);
    /* 5 stepped brightness meter bars */
    for (int i = 0; i < 5; i++) {
        int bx = 81 + i * 8;
        int bh = 5 + i; /* rising staircase height 5..9 px */
        int by = 141 - bh;
        fill_rect(B, bx, by, 6, bh, (i < bl) ? P_GOLD : P_PANEL_HI);
    }
    const char *blbl = BRI_LBL[bl - 1];
    draw_text(B, blbl, 163 - text_width(blbl, 1), 133, (bl <= 2) ? P_CYAN : P_GOLD, 1);

    draw_round_box(B, 171, 126, 27, 21, P_PANEL_BTN, (bl < 5) ? P_PANEL_EDGE : P_PANEL_BTN);
    fill_rect(B, 180, 135, 9, 3, (bl < 5) ? P_CREAM : P_MUTED); /* crisp '+' horiz */
    fill_rect(B, 183, 132, 3, 9, (bl < 5) ? P_CREAM : P_MUTED); /* crisp '+' vert */

    /* Row 5: SFX | HUD */
    draw_setting_row(B, 34,  150, 80, 21, "SFX",   SND_LBL[D.sound_mode % 3],
                     D.sound_mode ? P_MINT : P_CORAL);
    draw_setting_row(B, 118, 150, 80, 21, "HUD",   D.show_score ? "ON" : "OFF",
                     D.show_score ? P_GOLD : P_MUTED);

    /* Bottom PLAY & LIBRARY action pills */
    draw_round_box(B, 44,  176, 69, 23, P_BTN_PLAY, P_BTN_PLAY_DK);
    draw_text(B, "PLAY", 44 + (69 - text_width("PLAY", 2)) / 2, 181, P_WHITE, 2);

    draw_round_box(B, 119, 176, 69, 23, P_BTN_LIB, P_BTN_LIB_DK);
    draw_text(B, "LIBRARY", 119 + (69 - text_width("LIBRARY", 1)) / 2, 184, P_WHITE, 1);

    /* Helpful hardware button reminder strictly inside bottom safe chord */
    const char *hint = "BOOT:DIM  PWR:OK";
    draw_text(B, hint, LC - text_width(hint, 1) / 2, 204, P_MUTED, 1);
}

void game_draw(const band_t *B)
{
    if (D.ui == UI_SETTINGS) {
        draw_settings(B);
        return;
    }

    draw_floor(B);
    for (int i = 0; i < MAX_PAWS; i++) {
        if (D.paws[i].active) draw_paw_stamp(B, &D.paws[i]);
    }
    draw_dust(B);
    draw_mouse(B);
    draw_effects_and_hud(B);
}
