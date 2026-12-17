// RETRO PING PONG — 232x232 Dual-Core Retro CRT / Club Table / Synthwave Arcade Renderer.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pixfont.h"

uint16_t pong_palette[256];
uint8_t  pong_xa[LH];
uint8_t  pong_xb[LH];

/* Theme-mapped logical palette indices */
enum {
    C_BLACK      = 0,
    C_BEZEL_BG   = 1,   /* outer cabinet backdrop */
    C_COURT_BG   = 2,   /* court floor main */
    C_COURT_SCAN = 3,   /* subtle CRT scanline / stripe */
    C_COURT_LINE = 4,   /* crisp court borders & center service line */
    C_COURT_DIM  = 5,   /* faint court accent / huge translucent 7-seg digits */
    C_RAIL_OUT   = 6,   /* outer table rail frame */
    C_NET        = 7,   /* dashed retro center net */
    C_NET_GLOW   = 8,   /* flashing net on crossing */
    C_P1_MAIN    = 9,   /* P1 bottom paddle main */
    C_P1_HI      = 10,  /* P1 paddle highlight & sparks */
    C_P1_DK      = 11,  /* P1 paddle shadow / trail */
    C_GOLD       = 12,  /* Smash fireball / Trophy gold */
    C_P2_MAIN    = 13,  /* P2 top paddle main */
    C_P2_HI      = 14,  /* P2 paddle highlight / spin trail */
    C_P2_DK      = 15,  /* P2 paddle shadow */
    C_BALL       = 16,  /* Crisp bright ball */
    C_TRAIL0     = 17,  /* 4-step fading ball trail (17..20) */
    C_FIRE0      = 21,  /* 4-step blazing smash fire trail (21..24) */
    C_WHITE      = 25,
    C_SILVER     = 26,
    C_CYAN       = 27,
    C_PINK       = 28,
    C_LIME       = 29,
    C_RED        = 30,
    C_ORANGE     = 31,
    C_CARD_BG    = 32,
    C_CARD_BD    = 33,
    C_BTN_BG     = 34,
    C_BTN_HI     = 35,
};

static struct {
    int shake_x, shake_y;
    bool blink;
} F;

static uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void draw_rebuild_palette(void)
{
    memset(pong_palette, 0, sizeof(pong_palette));
    pong_palette[C_BLACK]  = rgb565(0, 0, 0);
    pong_palette[C_WHITE]  = rgb565(255, 255, 255);
    pong_palette[C_SILVER] = rgb565(184, 196, 212);
    pong_palette[C_CYAN]   = rgb565(48, 242, 255);
    pong_palette[C_PINK]   = rgb565(255, 64, 206);
    pong_palette[C_LIME]   = rgb565(72, 255, 118);
    pong_palette[C_GOLD]   = rgb565(255, 216, 48);
    pong_palette[C_RED]    = rgb565(255, 58, 76);
    pong_palette[C_ORANGE] = rgb565(255, 140, 28);

    if (P.save.theme == THEME_CLUB) {
        /* Classic Championship Emerald Table Tennis Court & Mahogany Rim */
        pong_palette[C_BEZEL_BG]   = rgb565(18, 12, 10);
        pong_palette[C_COURT_BG]   = rgb565(12, 86, 56);
        pong_palette[C_COURT_SCAN] = rgb565(10, 74, 48);
        pong_palette[C_COURT_LINE] = rgb565(235, 245, 240);
        pong_palette[C_COURT_DIM]  = rgb565(24, 118, 80);
        pong_palette[C_RAIL_OUT]   = rgb565(136, 74, 34);
        pong_palette[C_NET]        = rgb565(210, 224, 218);
        pong_palette[C_NET_GLOW]   = rgb565(255, 232, 100);
        pong_palette[C_P1_MAIN]    = rgb565(235, 48, 56);   /* classic red rubber paddle */
        pong_palette[C_P1_HI]      = rgb565(255, 150, 148);
        pong_palette[C_P1_DK]      = rgb565(132, 22, 28);
        pong_palette[C_P2_MAIN]    = rgb565(48, 138, 255);  /* classic blue rubber paddle */
        pong_palette[C_P2_HI]      = rgb565(150, 214, 255);
        pong_palette[C_P2_DK]      = rgb565(22, 66, 148);
        pong_palette[C_BALL]       = rgb565(255, 252, 230);
        pong_palette[C_TRAIL0 + 0] = rgb565(180, 210, 192);
        pong_palette[C_TRAIL0 + 1] = rgb565(110, 165, 136);
        pong_palette[C_TRAIL0 + 2] = rgb565(56, 126, 94);
        pong_palette[C_TRAIL0 + 3] = rgb565(24, 100, 68);
        pong_palette[C_CARD_BG]    = rgb565(12, 34, 26);
        pong_palette[C_CARD_BD]    = rgb565(235, 245, 240);
        pong_palette[C_BTN_BG]     = rgb565(20, 62, 44);
        pong_palette[C_BTN_HI]     = rgb565(224, 58, 62);
    } else if (P.save.theme == THEME_SYNTH) {
        /* Retro 80s Synthwave Arcade Court */
        pong_palette[C_BEZEL_BG]   = rgb565(10, 4, 24);
        pong_palette[C_COURT_BG]   = rgb565(18, 8, 42);
        pong_palette[C_COURT_SCAN] = rgb565(28, 12, 62);
        pong_palette[C_COURT_LINE] = rgb565(212, 74, 255);
        pong_palette[C_COURT_DIM]  = rgb565(52, 24, 104);
        pong_palette[C_RAIL_OUT]   = rgb565(126, 34, 186);
        pong_palette[C_NET]        = rgb565(168, 72, 255);
        pong_palette[C_NET_GLOW]   = rgb565(80, 250, 255);
        pong_palette[C_P1_MAIN]    = rgb565(32, 238, 255);  /* electric cyan */
        pong_palette[C_P1_HI]      = rgb565(180, 255, 255);
        pong_palette[C_P1_DK]      = rgb565(14, 110, 148);
        pong_palette[C_P2_MAIN]    = rgb565(255, 48, 206);  /* hot magenta */
        pong_palette[C_P2_HI]      = rgb565(255, 174, 236);
        pong_palette[C_P2_DK]      = rgb565(136, 18, 108);
        pong_palette[C_BALL]       = rgb565(255, 255, 255);
        pong_palette[C_TRAIL0 + 0] = rgb565(110, 242, 255);
        pong_palette[C_TRAIL0 + 1] = rgb565(150, 118, 255);
        pong_palette[C_TRAIL0 + 2] = rgb565(120, 48, 178);
        pong_palette[C_TRAIL0 + 3] = rgb565(54, 22, 98);
        pong_palette[C_CARD_BG]    = rgb565(16, 8, 38);
        pong_palette[C_CARD_BD]    = rgb565(255, 64, 206);
        pong_palette[C_BTN_BG]     = rgb565(36, 16, 76);
        pong_palette[C_BTN_HI]     = rgb565(230, 46, 192);
    } else {
        /* THEME_CRT: Iconic 1972 Phosphor Arcade CRT Cabinet */
        pong_palette[C_BEZEL_BG]   = rgb565(4, 10, 8);
        pong_palette[C_COURT_BG]   = rgb565(6, 16, 12);
        pong_palette[C_COURT_SCAN] = rgb565(10, 26, 18);
        pong_palette[C_COURT_LINE] = rgb565(120, 255, 152);
        pong_palette[C_COURT_DIM]  = rgb565(22, 68, 40);
        pong_palette[C_RAIL_OUT]   = rgb565(40, 118, 66);
        pong_palette[C_NET]        = rgb565(84, 212, 116);
        pong_palette[C_NET_GLOW]   = rgb565(255, 255, 210);
        pong_palette[C_P1_MAIN]    = rgb565(96, 255, 148);  /* classic P31 phosphor green */
        pong_palette[C_P1_HI]      = rgb565(225, 255, 232);
        pong_palette[C_P1_DK]      = rgb565(34, 116, 62);
        pong_palette[C_P2_MAIN]    = rgb565(255, 186, 56);  /* vintage amber phosphor P2 */
        pong_palette[C_P2_HI]      = rgb565(255, 238, 175);
        pong_palette[C_P2_DK]      = rgb565(138, 86, 18);
        pong_palette[C_BALL]       = rgb565(255, 255, 240);
        pong_palette[C_TRAIL0 + 0] = rgb565(132, 255, 164);
        pong_palette[C_TRAIL0 + 1] = rgb565(72, 184, 102);
        pong_palette[C_TRAIL0 + 2] = rgb565(36, 108, 58);
        pong_palette[C_TRAIL0 + 3] = rgb565(16, 54, 30);
        pong_palette[C_CARD_BG]    = rgb565(8, 22, 14);
        pong_palette[C_CARD_BD]    = rgb565(96, 255, 148);
        pong_palette[C_BTN_BG]     = rgb565(14, 42, 24);
        pong_palette[C_BTN_HI]     = rgb565(46, 186, 92);
    }

    /* Blazing Power Smash Fireball Trail */
    pong_palette[C_FIRE0 + 0] = rgb565(255, 248, 140);
    pong_palette[C_FIRE0 + 1] = rgb565(255, 176, 36);
    pong_palette[C_FIRE0 + 2] = rgb565(245, 76, 32);
    pong_palette[C_FIRE0 + 3] = rgb565(138, 26, 18);

    P.pal_gen++;
}

void draw_init(void)
{
    for (int y = 0; y < LH; y++) {
        float dy = (float)(y - LC);
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0) {
            pong_xa[y] = LW;
            pong_xb[y] = 0;
        } else {
            int dx = (int)floorf(sqrtf(d2));
            int a = LC - dx, b = LC + dx + 1;
            if (a < 0) a = 0;
            if (b > LW) b = LW;
            pong_xa[y] = (uint8_t)a;
            pong_xb[y] = (uint8_t)b;
        }
    }
    draw_rebuild_palette();
}

void draw_prepare(void)
{
    F.blink = ((int)(P.t * 4.0f) & 1) != 0;
    if (P.shake_t > 0) {
        int amp = (int)(P.shake_t * 15.0f) + 1;
        F.shake_x = (((int)(P.t * 83.0f) & 1) ? amp : -amp);
        F.shake_y = (((int)(P.t * 61.0f) & 1) ? amp : -amp);
    } else {
        F.shake_x = F.shake_y = 0;
    }
}

/* ------------------------------------------------------------------ Band-Clipped Primitives */

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col)
{
    if (w <= 0 || h <= 0) return;
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    for (int py = y0; py < y1; py++) {
        int x0 = x < pong_xa[py] ? pong_xa[py] : x;
        int x1 = (x + w) > pong_xb[py] ? pong_xb[py] : (x + w);
        if (x1 > x0) memset(B->px + (py - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
    }
}

static void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border)
{
    fill_rect(B, x, y, w, h, fill);
    fill_rect(B, x, y, w, 1, border);
    fill_rect(B, x, y + h - 1, w, 1, border);
    fill_rect(B, x, y, 1, h, border);
    fill_rect(B, x + w - 1, y, 1, h, border);
}

static void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    int y0 = (cy - r) < B->y0 ? B->y0 : (cy - r);
    int y1 = (cy + r + 1) > B->y1 ? B->y1 : (cy + r + 1);
    for (int py = y0; py < y1; py++) {
        int dy = py - cy;
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        int x0 = (cx - dx) < pong_xa[py] ? pong_xa[py] : (cx - dx);
        int x1 = (cx + dx + 1) > pong_xb[py] ? pong_xb[py] : (cx + dx + 1);
        if (x1 > x0) memset(B->px + (py - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
    }
}

static void draw_circle_ring(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    int r_in = (r - 1) * (r - 1);
    int r_out = r * r;
    int y0 = (cy - r) < B->y0 ? B->y0 : (cy - r);
    int y1 = (cy + r + 1) > B->y1 ? B->y1 : (cy + r + 1);
    for (int py = y0; py < y1; py++) {
        int dy = py - cy;
        int dy2 = dy * dy;
        int x0 = (cx - r) < pong_xa[py] ? pong_xa[py] : (cx - r);
        int x1 = (cx + r + 1) > pong_xb[py] ? pong_xb[py] : (cx + r + 1);
        uint8_t *row = B->px + (py - B->y0) * LWP;
        for (int px = x0; px < x1; px++) {
            int d2 = (px - cx) * (px - cx) + dy2;
            if (d2 >= r_in && d2 <= r_out) row[px] = col;
        }
    }
}

static void draw_text_s(const band_t *B, const char *s, int x, int y, uint8_t col, int scale)
{
    if (!s || !*s) return;
    if (y >= B->y1 || y + 7 * scale <= B->y0) return;
    int cx = x;
    for (; *s; s++) {
        unsigned char uc = (unsigned char)*s;
        if (uc < 32 || uc > 126) uc = ' ';
        const uint8_t *g = pixfont[uc - 32];
        for (int row = 0; row < 7; row++) {
            uint8_t bits = g[row];
            if (!bits) continue;
            int py = y + row * scale;
            if (py + scale <= B->y0 || py >= B->y1) continue;
            for (int ci = 0; ci < 5; ci++) {
                if (bits & (1u << (4 - ci))) {
                    fill_rect(B, cx + ci * scale, py, scale, scale, col);
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_text_shadow(const band_t *B, const char *s, int x, int y, uint8_t col, int scale)
{
    draw_text_s(B, s, x + scale, y + scale, C_BLACK, scale);
    draw_text_s(B, s, x, y, col, scale);
}

static int text_w(const char *s, int scale)
{
    int len = (int)strlen(s);
    return len > 0 ? (len * 6 - 1) * scale : 0;
}

static void draw_centered(const band_t *B, const char *s, int y, uint8_t col, int scale)
{
    draw_text_shadow(B, s, LC - text_w(s, scale) / 2, y, col, scale);
}

/* Iconic chunky 1972 arcade 7-segment score digit (14x22 px) painted onto court */
static void draw_big_digit(const band_t *B, int digit, int x, int y, uint8_t col)
{
    static const uint8_t SEG[10] = {
        0x3F, /* 0: A B C D E F */
        0x06, /* 1: B C */
        0x5B, /* 2: A B D E G */
        0x4F, /* 3: A B C D G */
        0x66, /* 4: B C F G */
        0x6D, /* 5: A C D F G */
        0x7D, /* 6: A C D E F G */
        0x07, /* 7: A B C */
        0x7F, /* 8: A B C D E F G */
        0x6F, /* 9: A B C D F G */
    };
    uint8_t m = SEG[digit % 10];
    if (m & 0x01) fill_rect(B, x + 2,  y,      10, 3, col); /* A top */
    if (m & 0x02) fill_rect(B, x + 11, y + 2,   3, 8, col); /* B top-right */
    if (m & 0x04) fill_rect(B, x + 11, y + 12,  3, 8, col); /* C bot-right */
    if (m & 0x08) fill_rect(B, x + 2,  y + 19, 10, 3, col); /* D bottom */
    if (m & 0x10) fill_rect(B, x,      y + 12,  3, 8, col); /* E bot-left */
    if (m & 0x20) fill_rect(B, x,      y + 2,   3, 8, col); /* F top-left */
    if (m & 0x40) fill_rect(B, x + 2,  y + 10, 10, 3, col); /* G middle */
}

static void draw_big_score(const band_t *B, int score, int cy, uint8_t col)
{
    int d0 = (score / 10) % 10;
    int d1 = score % 10;
    if (d0 > 0) {
        draw_big_digit(B, d0, LC - 17, cy, col);
        draw_big_digit(B, d1, LC + 3,  cy, col);
    } else {
        draw_big_digit(B, d1, LC - 7,  cy, col);
    }
}

/* ------------------------------------------------------------------ Retro Court & Entities */

static void draw_court_and_play(const band_t *B)
{
    /* 1. Fill circular cabinet bezel backdrop */
    for (int y = B->y0; y < B->y1; y++) {
        int x0 = pong_xa[y], x1 = pong_xb[y];
        if (x1 > x0) memset(B->px + (y - B->y0) * LWP + x0, C_BEZEL_BG, (size_t)(x1 - x0));
    }

    int cx0 = COURT_X0 + F.shake_x;
    int cy0 = COURT_Y0 + F.shake_y;

    /* 2. Outer retro cabinet rail frame */
    draw_box(B, cx0 - 3, cy0 - 3, COURT_W + 6, COURT_H + 6, C_RAIL_OUT, C_COURT_LINE);

    /* 3. Court surface with classic CRT phosphor scanlines! */
    int sy0 = cy0 < B->y0 ? B->y0 : cy0;
    int sy1 = (cy0 + COURT_H) > B->y1 ? B->y1 : (cy0 + COURT_H);
    for (int y = sy0; y < sy1; y++) {
        uint8_t col = ((y & 1) == 0) ? C_COURT_BG : C_COURT_SCAN;
        int lx0 = cx0 < pong_xa[y] ? pong_xa[y] : cx0;
        int lx1 = (cx0 + COURT_W) > pong_xb[y] ? pong_xb[y] : (cx0 + COURT_W);
        if (lx1 > lx0) memset(B->px + (y - B->y0) * LWP + lx0, col, (size_t)(lx1 - lx0));
    }

    /* Crisp white/phosphor court boundary lines + vertical doubles service line */
    fill_rect(B, cx0, cy0, COURT_W, 2, C_COURT_LINE);
    fill_rect(B, cx0, cy0 + COURT_H - 2, COURT_W, 2, C_COURT_LINE);
    fill_rect(B, cx0, cy0, 2, COURT_H, C_COURT_LINE);
    fill_rect(B, cx0 + COURT_W - 2, cy0, 2, COURT_H, C_COURT_LINE);
    fill_rect(B, cx0 + COURT_W / 2, cy0 + 2, 1, COURT_H - 4, C_COURT_DIM);

    /* 4. Huge vintage 7-segment arcade scoreboard painted directly onto court halves */
    if (P.st == ST_PLAY || P.st == ST_PAUSE) {
        uint8_t sc_col = (P.score_flash_t > 0 && F.blink) ? C_COURT_LINE : C_COURT_DIM;
        draw_big_score(B, P.score_p2, cy0 + 26, sc_col);
        draw_big_score(B, P.score_p1, cy0 + COURT_H - 48, sc_col);
    }

    /* 5. Iconic dashed retro center net (flashes when ball zips across!) */
    uint8_t net_c = (P.net_flash > 0) ? C_NET_GLOW : C_NET;
    int net_y = cy0 + COURT_H / 2 - 1;
    for (int nx = cx0 + 4; nx < cx0 + COURT_W - 6; nx += 10) {
        fill_rect(B, nx, net_y, 6, 3, net_c);
    }

    /* 6. Side bezel rally heat meters (left & right rails outside court!) */
    if (P.st == ST_PLAY || P.st == ST_PAUSE) {
        int pips = P.rally > 10 ? 10 : P.rally;
        for (int i = 0; i < 10; i++) {
            int py = LC + 44 - i * 10;
            bool on = (i < pips);
            uint8_t pc = on ? (i >= 7 ? C_GOLD : (i >= 4 ? C_CYAN : C_P1_MAIN)) : C_COURT_DIM;
            fill_rect(B, 24, py, 7, 6, pc);
            fill_rect(B, LW - 31, py, 7, 6, pc);
        }
    }

    /* 7. Ball phosphor / Fireball comet trail */
    for (int i = 0; i < TRAIL_N; i++) {
        int idx = (P.trail_head - 1 - i + TRAIL_N) % TRAIL_N;
        int tx = cx0 + (int)lroundf(P.trail[idx].x);
        int ty = cy0 + (int)lroundf(P.trail[idx].y);
        int tier = (i * 4) / TRAIL_N;
        int tr = (i < 3) ? 3 : ((i < 6) ? 2 : 1);
        uint8_t tc = (uint8_t)((P.trail[idx].fire ? C_FIRE0 : C_TRAIL0) + tier);
        fill_circle(B, tx, ty, tr, tc);
    }

    /* 8. Top Paddle (P2 / CPU / BLE Rival) */
    int p2x = cx0 + (int)lroundf(P.p2_x - PAD_W * 0.5f);
    int p2y = cy0 + 11 - (int)(PAD_H * 0.5f);
    uint8_t p2c = (P.p2_hit_fx > 0) ? C_WHITE : C_P2_MAIN;
    fill_rect(B, p2x, p2y, (int)PAD_W, (int)PAD_H, C_P2_DK);
    fill_rect(B, p2x + 1, p2y + 1, (int)PAD_W - 2, (int)PAD_H - 2, p2c);
    fill_rect(B, p2x + 3, p2y + 1, (int)PAD_W - 6, 1, C_P2_HI);
    /* P2 Smash charge pips */
    for (int i = 0; i < 3; i++) {
        uint8_t cc = (i < P.p2_charge) ? (P.p2_charge >= 3 ? C_GOLD : C_P2_HI) : C_COURT_DIM;
        fill_rect(B, p2x + 8 + i * 7, p2y - 3, 5, 2, cc);
    }

    /* 9. Bottom Paddle (P1 — YOU!) */
    int p1x = cx0 + (int)lroundf(P.p1_x - PAD_W * 0.5f);
    int p1y = cy0 + COURT_H - 11 - (int)(PAD_H * 0.5f);
    bool sm_ready = (P.p1_charge >= 3);
    uint8_t p1c = (P.p1_hit_fx > 0) ? C_WHITE : ((sm_ready && F.blink) ? C_GOLD : C_P1_MAIN);
    fill_rect(B, p1x, p1y, (int)PAD_W, (int)PAD_H, C_P1_DK);
    fill_rect(B, p1x + 1, p1y + 1, (int)PAD_W - 2, (int)PAD_H - 2, p1c);
    fill_rect(B, p1x + 3, p1y + 1, (int)PAD_W - 6, 1, C_P1_HI);
    /* P1 Smash charge pips right beneath your paddle */
    for (int i = 0; i < 3; i++) {
        uint8_t cc = (i < P.p1_charge) ? (sm_ready ? C_GOLD : C_P1_HI) : C_COURT_DIM;
        fill_rect(B, p1x + 8 + i * 7, p1y + (int)PAD_H + 1, 5, 2, cc);
    }

    /* 10. Crisp Glowing Ping Pong Ball */
    int bx = cx0 + (int)lroundf(P.bx);
    int by = cy0 + (int)lroundf(P.by);
    if (P.ball_fire) {
        fill_circle(B, bx, by, 5, C_ORANGE);
        fill_circle(B, bx, by, 4, C_GOLD);
        fill_circle(B, bx, by, 2, C_WHITE);
    } else if (P.save.theme == THEME_CRT) {
        /* Authentic crisp retro arcade square-ish ball with bright core! */
        fill_rect(B, bx - 3, by - 3, 7, 7, C_BALL);
        fill_rect(B, bx - 2, by - 2, 5, 5, C_WHITE);
    } else {
        fill_circle(B, bx, by, 4, C_BALL);
        fill_circle(B, bx - 1, by - 1, 2, C_WHITE);
    }

    /* 11. Impact & score sparks */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (P.parts[i].life <= 0) continue;
        fill_rect(B, (int)P.parts[i].x, (int)P.parts[i].y, P.parts[i].sz, P.parts[i].sz, P.parts[i].col);
    }
}

/* ------------------------------------------------------------------ HUD & Menus */

static void draw_play_hud(const band_t *B)
{
    /* Top bezel arc (y = 9..28, safely inside circular glass!) */
    char top[24];
    if (P.mode == MODE_2P_BLE) {
        snprintf(top, sizeof(top), "P2 BLE %dDB", P.mp_rssi);
        draw_centered(B, top, 13, C_CYAN, 1);
    } else if (P.mode == MODE_2P_LOCAL) {
        draw_centered(B, "P2 TOP", 13, C_P2_MAIN, 1);
    } else {
        static const char *const RN[3] = {"ROOKIE", "PRO AI", "CHAMP"};
        snprintf(top, sizeof(top), "%s TO %u", RN[P.save.diff % 3], (unsigned)P.win_pts);
        draw_centered(B, top, 13, C_P2_MAIN, 1);
    }

    /* Bottom bezel arc (y = 204..220) */
    if (P.p1_charge >= 3) {
        draw_centered(B, "BOOT: SMASH!", 206, F.blink ? C_GOLD : C_WHITE, 1);
    } else if (P.rally >= 3) {
        char rb[20];
        snprintf(rb, sizeof(rb), "RALLY %u", (unsigned)P.rally);
        draw_centered(B, rb, 206, C_GOLD, 1);
    } else {
        draw_centered(B, P.save.gyro_on ? "TILT / DRAG" : "DRAG PADDLE", 206, C_SILVER, 1);
    }

    /* Live floating action banner (SCORE / MATCH POINT / FIRE SMASH!) */
    if (P.banner_t > 0 && P.banner[0]) {
        int w = text_w(P.banner, 1) + 12;
        draw_box(B, LC - w / 2, 108, w, 16, C_CARD_BG, C_GOLD);
        draw_centered(B, P.banner, 112, C_GOLD, 1);
    }
}

static void draw_title_overlay(const band_t *B)
{
    /* Classic Retro Arcade Marquee strictly inside circular bezel */
    draw_box(B, 48, 30, 136, 42, C_CARD_BG, C_CARD_BD);
    draw_centered(B, "PING PONG", 37, C_P1_MAIN, 2);
    draw_centered(B, "RETRO 1P / 2P BLE", 57, C_GOLD, 1);

    /* Career Wins / Best Rally ticker */
    char rec[36];
    snprintf(rec, sizeof(rec), "W:%u  2P:%u  RLY:%u",
             (unsigned)P.save.wins_1p, (unsigned)P.save.wins_2p, (unsigned)P.save.best_rally);
    draw_centered(B, rec, 77, C_SILVER, 1);

    /* 3 Clear Mode Buttons */
    draw_box(B, 50, 88, 132, 26, C_BTN_HI, C_WHITE);
    draw_centered(B, "1P ARCADE", 94, C_WHITE, 2);

    draw_box(B, 50, 118, 132, 26, C_BTN_BG, C_CYAN);
    draw_centered(B, "2P BLE DUEL", 125, C_CYAN, 1);
    draw_centered(B, "WATCH TO WATCH", 135, C_SILVER, 1);

    draw_box(B, 50, 148, 132, 24, C_BTN_BG, C_P2_MAIN);
    draw_centered(B, "2P TABLETOP", 156, C_P2_MAIN, 1);

    /* Difficulty & Theme Pills strictly inside circular safe radius */
    static const char *const DN[3] = {"ROOKIE", "PRO AI", "CHAMP"};
    static const char *const TN[3] = {"CRT 72", "CLUB", "SYNTH"};
    draw_box(B, 50, 177, 64, 21, C_CARD_BG, C_GOLD);
    draw_text_shadow(B, DN[P.save.diff % 3], 82 - text_w(DN[P.save.diff % 3], 1) / 2, 184, C_GOLD, 1);

    draw_box(B, 118, 177, 64, 21, C_CARD_BG, C_P1_MAIN);
    draw_text_shadow(B, TN[P.save.theme % 3], 150 - text_w(TN[P.save.theme % 3], 1) / 2, 184, C_P1_MAIN, 1);
}

static void draw_lobby_overlay(const band_t *B)
{
    draw_box(B, 42, 42, 148, 150, C_CARD_BG, C_CYAN);
    draw_centered(B, "2P BLE DUEL", 52, C_CYAN, 2);

    /* Animated wireless radar rings */
    int r1 = 8 + ((int)(P.t * 36.0f) % 28);
    int r2 = 8 + (((int)(P.t * 36.0f) + 14) % 28);
    draw_circle_ring(B, LC, 108, r1, C_CYAN);
    draw_circle_ring(B, LC, 108, r2, C_P1_MAIN);
    fill_circle(B, LC, 108, 4, C_WHITE);

    const char *st = (P.mp_state == PLAT_MP_CONNECTED) ? "LINKED! STARTING" :
                     (P.mp_state == PLAT_MP_CONNECTING) ? "PAIRING WATCH..." :
                     (P.mp_state == PLAT_MP_ADVERTISING) ? "HOST READY..." : "SEARCHING WATCH";
    draw_centered(B, st, 141, C_GOLD, 1);
    draw_centered(B, "OPEN 2P ON WATCH 2", 151, C_SILVER, 1);

    draw_box(B, 72, 164, 88, 22, C_BTN_BG, C_RED);
    draw_centered(B, "CANCEL", 171, C_RED, 1);
}

static void draw_pause_overlay(const band_t *B)
{
    draw_box(B, 48, 34, 136, 166, C_CARD_BG, C_CARD_BD);
    draw_centered(B, "PAUSED", 41, C_GOLD, 2);

    static const char *const TN[3] = {"COURT: CRT 72", "COURT: CLUB", "COURT: SYNTH"};
    static const char *const SN[3] = {"AUDIO: MUTE", "AUDIO: SFX", "AUDIO: FULL"};
    const char *rows[6] = {
        "RESUME",
        TN[P.save.theme % 3],
        P.save.gyro_on ? "CTRL: GYRO" : "CTRL: TOUCH",
        SN[P.save.sound_mode % 3],
        P.mode == MODE_2P_BLE ? "LEAVE BLE" : "RESTART",
        "LIBRARY",
    };
    uint8_t cols[6] = {C_LIME, C_P1_MAIN, C_CYAN, C_GOLD, C_ORANGE, C_SILVER};
    for (int i = 0; i < 6; i++) {
        int ry = 61 + i * 22;
        draw_box(B, 56, ry, 120, 19, C_BTN_BG, cols[i]);
        draw_centered(B, rows[i], ry + 6, cols[i], 1);
    }
}

static void draw_gameover_overlay(const band_t *B)
{
    bool won = (P.winner == 0);
    draw_box(B, 42, 40, 148, 158, C_CARD_BG, won ? C_GOLD : C_RED);

    const char *hdr = (P.mode == MODE_2P_LOCAL) ? (won ? "P1 WINS!" : "P2 WINS!")
                                                : (won ? "YOU WIN!" : "GAME OVER");
    draw_centered(B, hdr, 50, won ? C_GOLD : C_RED, 2);

    char b1[24], b2[24];
    snprintf(b1, sizeof(b1), "SCORE  %u - %u", (unsigned)P.score_p1, (unsigned)P.score_p2);
    snprintf(b2, sizeof(b2), "BEST RALLY: %u", (unsigned)P.best_match_rally);
    draw_centered(B, b1, 78, C_WHITE, 1);
    draw_centered(B, b2, 92, C_CYAN, 1);

    if (P.mode == MODE_2P_BLE && P.mp_rematch_me) {
        draw_centered(B, "WAITING FOR P2...", 108, C_GOLD, 1);
    } else if (P.mode == MODE_2P_BLE && P.mp_rematch_peer) {
        draw_centered(B, "P2 READY! TAP AGAIN", 108, C_LIME, 1);
    } else {
        snprintf(b1, sizeof(b1), "CAREER WINS: %u",
                 (unsigned)(P.mode == MODE_1P ? P.save.wins_1p : P.save.wins_2p));
        draw_centered(B, b1, 108, C_GOLD, 1);
    }

    draw_box(B, 62, 130, 108, 28, C_BTN_HI, C_WHITE);
    draw_centered(B, "AGAIN!", 137, C_WHITE, 2);

    draw_box(B, 72, 165, 88, 24, C_BTN_BG, C_CYAN);
    draw_centered(B, "TITLE", 173, C_CYAN, 1);
}

void game_draw(const band_t *B)
{
    draw_court_and_play(B);
    if (P.st == ST_PLAY) draw_play_hud(B);
    else if (P.st == ST_TITLE) draw_title_overlay(B);
    else if (P.st == ST_LOBBY) draw_lobby_overlay(B);
    else if (P.st == ST_PAUSE) { draw_play_hud(B); draw_pause_overlay(B); }
    else if (P.st == ST_GAMEOVER) draw_gameover_overlay(B);
}
