// DISCO DROP — 232x232 High-Def Circular Polar Disco Renderer with 3D Spinning Mirror Ball & Beat Beams.
// Zero per-pixel trigonometry: precomputed polar & spherical LUTs enable locked 60 FPS across both cores!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pixfont.h"

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#define PI_F     3.14159265f
#define BALL_D   (BALL_R * 2 + 1) /* 45 */

/* Public palette & circular chord bounds read by screen.c */
uint16_t disco_palette[256];
uint8_t  disco_xa[LH];
uint8_t  disco_xb[LH];

/* Precomputed polar & 3D mirror-ball LUTs (read-only during band rendering -> 100% dual-core safe!) */
static uint8_t *s_lut_r;     /* [LW * LH] radius 0..113 (255 = outside bezel) */
static uint8_t *s_lut_a;     /* [LW * LH] angle 0..255 CW from 12 o'clock top */
static uint8_t  s_ball_lon[BALL_D * BALL_D];
static uint8_t  s_ball_lat[BALL_D * BALL_D];
static uint8_t  s_ball_lit[BALL_D * BALL_D]; /* 0..15 spherical lighting intensity */

/* Frame-baked immutable snapshot prepared once per frame before dual-core band rasterization */
static struct {
    /* Packed cell state: bits 0..2 = piece id (1..7), bit 4 = ghost, bit 5 = active, bit 6 = clearing */
    uint8_t cell[RINGS][COLS];
    uint8_t ball_spin;
    uint8_t beam_spin;
    uint8_t rainbow_phase;
    uint8_t beat_u8;      /* 0..15 beat kick intensity */
    uint8_t danger_u8;    /* 0..15 danger glow */
    bool    fever;
    bool    flash_on;
    uint8_t flash_col;
    int     shake_x, shake_y;
    uint8_t eq_bar[16];   /* 0..11 equalizer heights around outer rim */
} F;

/* Color indices */
enum {
    C_BLACK   = 0,
    C_BG0     = 1,   /* deep club midnight */
    C_BG1     = 2,   /* subtle radial grid line */
    C_BG_BEAM = 6,   /* disco spotlight tint */
    C_BG_FEV  = 11,  /* fever dancefloor tint */
    C_CHROME0 = 16,  /* mirror ball chrome ramp 16..31 */
    C_PIECE0  = 32,  /* 7 pieces x 8 shades = 32..87 */
    C_RAINBOW = 144, /* 32 smooth rainbow neon hues = 144..175 */
    C_WHITE   = 176,
    C_SILVER  = 177,
    C_GOLD    = 178,
    C_PINK    = 179,
    C_CYAN    = 180,
    C_LIME    = 181,
    C_ORANGE  = 182,
    C_PURPLE  = 183,
    C_CARD_BG = 184,
    C_CARD_BD = 185,
    C_BTN_BG  = 186,
    C_BTN_HI  = 187,
    C_RED     = 196,
};

static uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t hsv565(float h, float s, float v)
{
    h = fmodf(h, 360.0f);
    if (h < 0) h += 360.0f;
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60)       { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }
    return rgb565((int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255));
}

static void build_palette(void)
{
    memset(disco_palette, 0, sizeof(disco_palette));
    disco_palette[C_BLACK] = rgb565(0, 0, 0);

    /* Deep midnight velvet club floor & subtle spotlight beams (1..15) */
    disco_palette[1]  = rgb565(8, 6, 22);
    disco_palette[2]  = rgb565(22, 16, 48);   /* crisp grid lines */
    disco_palette[3]  = rgb565(34, 22, 72);   /* outer ring divider */
    disco_palette[4]  = rgb565(18, 10, 38);   /* alternating wedge tint */
    disco_palette[5]  = rgb565(46, 22, 86);   /* beat floor pulse */
    disco_palette[6]  = rgb565(28, 12, 62);   /* violet spotlight beam */
    disco_palette[7]  = rgb565(44, 14, 78);   /* magenta spotlight beam */
    disco_palette[8]  = rgb565(14, 34, 68);   /* cyan spotlight beam */
    disco_palette[9]  = rgb565(64, 20, 96);   /* strong magenta beam */
    disco_palette[10] = rgb565(20, 56, 98);   /* strong cyan beam */
    disco_palette[11] = rgb565(56, 16, 78);   /* fever floor */
    disco_palette[12] = rgb565(74, 22, 110);  /* fever strong pulse */
    disco_palette[13] = rgb565(82, 12, 24);   /* danger dim */
    disco_palette[14] = rgb565(168, 22, 42);  /* danger mid */
    disco_palette[15] = rgb565(255, 48, 72);  /* danger bright */

    /* 3D Chrome Disco Ball mirror facets (16..31) */
    for (int i = 0; i < 12; i++) {
        int v = 28 + i * 20;
        disco_palette[C_CHROME0 + i] = rgb565(v - 8, v - 4, v + 12);
    }
    disco_palette[C_CHROME0 + 12] = rgb565(255, 175, 245); /* pink facet glint */
    disco_palette[C_CHROME0 + 13] = rgb565(155, 250, 255); /* cyan facet glint */
    disco_palette[C_CHROME0 + 14] = rgb565(255, 238, 150); /* gold facet glint */
    disco_palette[C_CHROME0 + 15] = rgb565(255, 255, 255); /* pure mirror sparkle */

    /* 7 Vivid Neon Disco Tetromino Banks (8 shades per piece: outline, dark, mid, main, bright, highlight, specular, ghost) */
    static const uint8_t PC_RGB[7][3] = {
        {0,   242, 255}, /* 1: PC_I Electric Cyan */
        {255, 214, 10},  /* 2: PC_O Disco Gold */
        {255, 42,  218}, /* 3: PC_T Hot Magenta */
        {52,  255, 102}, /* 4: PC_S Neon Lime */
        {255, 52,  86},  /* 5: PC_Z Disco Coral Red */
        {64,  128, 255}, /* 6: PC_J Cobalt Laser Blue */
        {255, 142, 24},  /* 7: PC_L Funky Tangerine */
    };
    for (int p = 0; p < 7; p++) {
        int base = C_PIECE0 + p * 8;
        int r = PC_RGB[p][0], g = PC_RGB[p][1], b = PC_RGB[p][2];
        disco_palette[base + 0] = rgb565(r / 5, g / 5, b / 5);                        /* crisp dark outline */
        disco_palette[base + 1] = rgb565(r * 45 / 100, g * 45 / 100, b * 45 / 100);   /* shadow bevel */
        disco_palette[base + 2] = rgb565(r * 75 / 100, g * 75 / 100, b * 75 / 100);   /* mid fill */
        disco_palette[base + 3] = rgb565(r, g, b);                                    /* vibrant core */
        disco_palette[base + 4] = rgb565(r + (255 - r) / 3, g + (255 - g) / 3, b + (255 - b) / 3); /* bright inner */
        disco_palette[base + 5] = rgb565(r + (255 - r) * 2 / 3, g + (255 - g) * 2 / 3, b + (255 - b) * 2 / 3); /* specular */
        disco_palette[base + 6] = rgb565(255, 255, 255);                              /* hot white glint */
        disco_palette[base + 7] = rgb565(r * 42 / 100 + 18, g * 42 / 100 + 14, b * 42 / 100 + 26); /* ghost glow */
    }

    /* 32 smooth rainbow neon colors (144..175) for Fever Mode, LED equalizer & ring clears */
    for (int i = 0; i < 32; i++) {
        disco_palette[C_RAINBOW + i] = hsv565((float)i * (360.0f / 32.0f), 0.92f, 1.0f);
    }

    /* Crisp UI colors */
    disco_palette[C_WHITE]   = rgb565(255, 255, 255);
    disco_palette[C_SILVER]  = rgb565(188, 198, 224);
    disco_palette[C_GOLD]    = rgb565(255, 222, 64);
    disco_palette[C_PINK]    = rgb565(255, 68, 210);
    disco_palette[C_CYAN]    = rgb565(56, 245, 255);
    disco_palette[C_LIME]    = rgb565(78, 255, 128);
    disco_palette[C_ORANGE]  = rgb565(255, 152, 48);
    disco_palette[C_PURPLE]  = rgb565(178, 86, 255);
    disco_palette[C_CARD_BG] = rgb565(16, 12, 38);
    disco_palette[C_CARD_BD] = rgb565(190, 92, 255);
    disco_palette[C_BTN_BG]  = rgb565(36, 22, 74);
    disco_palette[C_BTN_HI]  = rgb565(235, 52, 196);
    disco_palette[C_RED]     = rgb565(255, 54, 78);
}

void draw_init_luts(void)
{
    build_palette();

    /* Circular chord bounds for 232x232 round AMOLED */
    for (int y = 0; y < LH; y++) {
        float dy = (float)(y - LC);
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0) {
            disco_xa[y] = LW;
            disco_xb[y] = 0;
        } else {
            int dx = (int)floorf(sqrtf(d2));
            int a = LC - dx, b = LC + dx + 1;
            if (a < 0) a = 0;
            if (b > LW) b = LW;
            disco_xa[y] = (uint8_t)a;
            disco_xb[y] = (uint8_t)b;
        }
    }

    if (!s_lut_r) {
#ifdef ESP_PLATFORM
        s_lut_r = heap_caps_malloc(LW * LH, MALLOC_CAP_SPIRAM);
        s_lut_a = heap_caps_malloc(LW * LH, MALLOC_CAP_SPIRAM);
#else
        s_lut_r = malloc(LW * LH);
        s_lut_a = malloc(LW * LH);
#endif
    }

    /* Precompute exact radius & clockwise-from-top angle [0..255] for every pixel */
    for (int y = 0; y < LH; y++) {
        float dy = (float)(y - LC);
        for (int x = 0; x < LW; x++) {
            float dx = (float)(x - LC);
            float r = sqrtf(dx * dx + dy * dy);
            int idx = y * LW + x;
            if (r > (float)VIEW_R + 0.5f) {
                s_lut_r[idx] = 255;
                s_lut_a[idx] = 0;
            } else {
                s_lut_r[idx] = (uint8_t)(r + 0.5f);
                /* Angle 0 at 12 o'clock top (dx=0, dy=-1), increasing clockwise! */
                float ang = atan2f(dx, -dy);
                if (ang < 0) ang += 2.0f * PI_F;
                int a8 = (int)(ang * (256.0f / (2.0f * PI_F))) & 255;
                s_lut_a[idx] = (uint8_t)a8;
            }
        }
    }

    /* Precompute 3D spherical projection for the central Chrome Disco Ball (r <= BALL_R) */
    for (int dy = -BALL_R; dy <= BALL_R; dy++) {
        for (int dx = -BALL_R; dx <= BALL_R; dx++) {
            int bi = (dy + BALL_R) * BALL_D + (dx + BALL_R);
            float nx = (float)dx / (float)BALL_R;
            float ny = (float)dy / (float)BALL_R;
            float d2 = nx * nx + ny * ny;
            if (d2 > 1.0f) {
                s_ball_lon[bi] = 0;
                s_ball_lat[bi] = 255;
                s_ball_lit[bi] = 0;
            } else {
                float nz = sqrtf(1.0f - d2);
                /* Slight 14-degree disco tilt so mirror rows look deliciously 3D */
                float ty = ny * 0.97f - nz * 0.24f;
                float tz = ny * 0.24f + nz * 0.97f;
                float lat = asinf(ty < -1.0f ? -1.0f : (ty > 1.0f ? 1.0f : ty));
                float lon = atan2f(nx, tz);
                int lon8 = (int)((lon + PI_F) * (256.0f / (2.0f * PI_F))) & 255;
                int lat8 = (int)((lat + PI_F * 0.5f) * (128.0f / PI_F));
                if (lat8 < 0) lat8 = 0; else if (lat8 > 127) lat8 = 127;
                /* Directional key light from upper-left + ambient chrome bounce */
                float ldot = nx * -0.45f + ny * -0.52f + nz * 0.72f;
                if (ldot < 0) ldot = 0;
                float spec = powf(ldot, 6.0f) * 6.0f;
                int lit = (int)(2.0f + ldot * 9.0f + spec);
                if (lit > 11) lit = 11;
                s_ball_lon[bi] = (uint8_t)lon8;
                s_ball_lat[bi] = (uint8_t)lat8;
                s_ball_lit[bi] = (uint8_t)lit;
            }
        }
    }
}

void draw_prepare(void)
{
    memset(F.cell, 0, sizeof(F.cell));

    /* Bake landed board cells */
    for (int r = 0; r < RINGS; r++) {
        uint8_t clr = (D.clear_t > 0 && (D.clear_mask & (1u << r))) ? 0x40 : 0;
        for (int c = 0; c < COLS; c++) {
            uint8_t v = D.grid[r][c];
            if (v) F.cell[r][c] = (uint8_t)((v & 7) | clr);
        }
    }

    /* Bake ghost shadow + active falling piece */
    if (D.st == ST_PLAY && D.cur_type >= 1 && D.cur_type <= 7 && D.clear_t <= 0) {
        cell_off_t cells[4];
        piece_cells(D.cur_type, D.cur_rot, cells);
        for (int i = 0; i < 4; i++) {
            int gr = D.ghost_ring + cells[i].dr;
            int gc = wrap_col(D.cur_col + cells[i].dc);
            if (gr >= 0 && gr < RINGS && F.cell[gr][gc] == 0) {
                F.cell[gr][gc] = (uint8_t)((D.cur_type & 7) | 0x10); /* ghost bit */
            }
        }
        for (int i = 0; i < 4; i++) {
            int ar = D.cur_ring + cells[i].dr;
            int ac = wrap_col(D.cur_col + cells[i].dc);
            if (ar >= 0 && ar < RINGS) {
                F.cell[ar][ac] = (uint8_t)((D.cur_type & 7) | 0x20); /* active bit */
            }
        }
    }

    F.ball_spin = (uint8_t)((int)D.ball_angle & 255);
    F.beam_spin = (uint8_t)((int)D.beam_angle & 255);
    F.rainbow_phase = (uint8_t)((int)(D.t * 36.0f) & 31);
    F.beat_u8 = (uint8_t)(D.beat_pulse * 15.0f);
    F.danger_u8 = (uint8_t)(D.danger_pulse * 15.0f);
    F.fever = (D.fever_t > 0);
    F.flash_on = (D.flash_t > 0.04f);
    F.flash_col = D.flash_col;

    if (D.shake_t > 0) {
        int amp = (int)(D.shake_t * 14.0f) + 1;
        F.shake_x = (((int)(D.t * 71.0f) & 1) ? amp : -amp);
        F.shake_y = (((int)(D.t * 53.0f) & 1) ? amp : -amp);
    } else {
        F.shake_x = F.shake_y = 0;
    }

    /* Beat-synced outer rim equalizer bars */
    for (int i = 0; i < 16; i++) {
        float w = 0.5f + 0.5f * sinf(D.t * 9.0f + (float)i * 0.9f);
        float h = (2.0f + w * 4.5f) + D.beat_pulse * (3.5f + 3.0f * (float)((i + 1) & 1));
        if (F.fever) h += 2.0f;
        int hi = (int)h;
        if (hi > 11) hi = 11;
        F.eq_bar[i] = (uint8_t)hi;
    }
}

/* ------------------------------------------------------------------ Band-Clipped Primitives */

static inline void px_set(const band_t *B, int x, int y, uint8_t col)
{
    if (y < B->y0 || y >= B->y1 || x < 0 || x >= LW) return;
    if (x < disco_xa[y] || x >= disco_xb[y]) return;
    B->px[(y - B->y0) * LWP + x] = col;
}

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t col)
{
    int y0 = y < B->y0 ? B->y0 : y;
    int y1 = (y + h) > B->y1 ? B->y1 : (y + h);
    for (int py = y0; py < y1; py++) {
        int x0 = x < disco_xa[py] ? disco_xa[py] : x;
        int x1 = (x + w) > disco_xb[py] ? disco_xb[py] : (x + w);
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

static void draw_text_s(const band_t *B, const char *s, int x, int y, uint8_t col, int scale)
{
    if (!s || !*s) return;
    int ch_h = 7 * scale;
    if (y >= B->y1 || y + ch_h <= B->y0) return;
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
            for (int col_i = 0; col_i < 5; col_i++) {
                if (bits & (1u << (4 - col_i))) {
                    fill_rect(B, cx + col_i * scale, py, scale, scale, col);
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
    int w = text_w(s, scale);
    draw_text_shadow(B, s, LC - w / 2, y, col, scale);
}

/* Draw crisp mini-tetromino preview (for NEXT piece in top HUD!) */
static void draw_mini_piece(const band_t *B, uint8_t type, int cx, int cy)
{
    if (type < 1 || type > 7) return;
    cell_off_t cells[4];
    piece_cells(type, 0, cells);
    uint8_t base = (uint8_t)(C_PIECE0 + (type - 1) * 8);
    int sz = 4;
    for (int i = 0; i < 4; i++) {
        int px = cx + cells[i].dc * sz - 2;
        int py = cy - cells[i].dr * sz;
        fill_rect(B, px, py, sz, sz, base + 0);
        fill_rect(B, px + 1, py + 1, sz - 2, sz - 2, base + 4);
        px_set(B, px + 1, py + 1, base + 6);
    }
}

/* ------------------------------------------------------------------ Polar Well + 3D Disco Ball Rasterizer */

static void draw_polar_scene(const band_t *B)
{
    const uint8_t bspin = F.ball_spin;
    const uint8_t lspin = F.beam_spin;
    const uint8_t rph = F.rainbow_phase;
    const uint8_t beat = F.beat_u8;
    const bool fever = F.fever;

    for (int y = B->y0; y < B->y1; y++) {
        int x0 = disco_xa[y];
        int x1 = disco_xb[y];
        if (x0 >= x1) continue;
        uint8_t *row = B->px + (y - B->y0) * LWP;
        int sy = y + F.shake_y;
        if (sy < 0) sy = 0; else if (sy >= LH) sy = LH - 1;
        const uint8_t *lr_row = s_lut_r + sy * LW;
        const uint8_t *la_row = s_lut_a + sy * LW;

        for (int x = x0; x < x1; x++) {
            int sx = x + F.shake_x;
            if (sx < 0) sx = 0; else if (sx >= LW) sx = LW - 1;
            uint8_t r = lr_row[sx];
            if (r > VIEW_R) { row[x] = C_BLACK; continue; }
            uint8_t a = la_row[sx];

            /* 1. Central 3D Spinning Faceted Chrome Disco Ball (r <= BALL_R = 22) */
            if (r <= BALL_R) {
                int bx = sx - LC + BALL_R;
                int by = sy - LC + BALL_R;
                int bi = by * BALL_D + bx;
                uint8_t lat = s_ball_lat[bi];
                if (lat == 255) {
                    row[x] = C_CHROME0 + 4;
                } else {
                    uint8_t lon = (uint8_t)(s_ball_lon[bi] + bspin);
                    /* Facet grid: 16 tiles around longitude, 10 rows of latitude */
                    uint8_t u = lon & 15;
                    uint8_t v = lat & 15;
                    if (u == 0 || v == 0) {
                        row[x] = C_CHROME0; /* crisp dark mirror mortar groove */
                    } else {
                        uint8_t fid = (uint8_t)(((lon >> 4) * 7 + (lat >> 4) * 13) & 31);
                        int lit = (int)s_ball_lit[bi] + ((fid & 3) - 1);
                        if (beat > 8 && ((fid + (bspin >> 3)) & 7) == 0) {
                            /* Sparkling neon mirror glint on the beat! */
                            row[x] = (uint8_t)(C_CHROME0 + 12 + ((fid + rph) & 3));
                        } else if (fever && ((fid + rph) & 5) == 0) {
                            row[x] = (uint8_t)(C_RAINBOW + ((fid + rph) & 31));
                        } else if (lit >= 10 && u >= 4 && u <= 11 && v >= 4 && v <= 11) {
                            row[x] = C_CHROME0 + 15; /* bright white mirror reflection */
                        } else {
                            if (lit < 1) lit = 1; else if (lit > 11) lit = 11;
                            row[x] = (uint8_t)(C_CHROME0 + lit);
                        }
                    }
                }
                continue;
            }

            /* 2. Metallic Chrome Collar Ring hugging the Disco Ball (r = 23) */
            if (r == BALL_R + 1) {
                row[x] = (beat > 7 || fever) ? C_WHITE : (C_CHROME0 + 9);
                continue;
            }

            /* 3. Circular Tetris Well (8 concentric rings, r = 24..95) */
            if (r >= WELL_R0 && r < WELL_R1) {
                int rel_r = r - WELL_R0;
                int ring = rel_r / RING_THICK;       /* 0..7 */
                int vr   = rel_r - ring * RING_THICK; /* 0..8 radial pixel inside ring */
                int col  = a >> 4;                   /* 0..15 angular sector */
                int va   = a & 15;                   /* 0..15 angular pixel inside wedge */

                uint8_t st = F.cell[ring][col];
                if (st != 0) {
                    if (st & 0x40) {
                        /* Blinding Rainbow-Gold Strobe Ring Clear! */
                        uint8_t idx = (uint8_t)((col * 2 + rph * 2 + vr) & 31);
                        row[x] = ((vr == 4 || (beat & 2)) ? C_WHITE : (uint8_t)(C_RAINBOW + idx));
                    } else if (st & 0x10) {
                        /* Crisp Ghost Landing Shadow Outline */
                        uint8_t base = (uint8_t)(C_PIECE0 + ((st & 7) - 1) * 8);
                        if (vr == 0 || vr == RING_THICK - 1 || va <= 1 || va >= 14) {
                            row[x] = base + 3; /* vivid neon dotted edge */
                        } else if (((va + vr) & 3) == 0) {
                            row[x] = base + 7; /* translucent diagonal shimmer */
                        } else {
                            row[x] = C_BG0;
                        }
                    } else {
                        /* 3D Glossy Beveled Disco Neon Arc Tile! */
                        uint8_t base = (uint8_t)(C_PIECE0 + ((st & 7) - 1) * 8);
                        bool act = (st & 0x20) != 0;
                        if (vr == 0 || va == 0) {
                            row[x] = base + 0; /* deep black-tinted tile border */
                        } else if (vr == RING_THICK - 1 || va == 15) {
                            row[x] = base + (act ? 5 : 4); /* bright outer neon bevel */
                        } else if (vr == 1 || va == 1) {
                            row[x] = base + 1; /* inner shadow bevel */
                        } else if (vr == RING_THICK - 2 && va >= 3 && va <= 12) {
                            row[x] = act ? base + 6 : base + 5; /* glossy top specular streak */
                        } else if (act && beat > 8 && vr == 4) {
                            row[x] = base + 5; /* active piece pulses softly with disco beat */
                        } else {
                            row[x] = base + (act ? 4 : 3); /* vibrant saturated neon body */
                        }
                    }
                } else {
                    /* Empty Well Cell: Velvet Club Dancefloor + Sweeping Disco Spotlight Beams! */
                    if (vr == 0) {
                        row[x] = (ring == RINGS - 1 && F.danger_u8 > 6) ? 14 : C_BG1;
                    } else if (va == 0 && (vr & 1)) {
                        row[x] = C_BG1; /* subtle dotted radial sector divider */
                    } else {
                        /* 4 rotating disco spotlight cones radiating out from the Mirror Ball! */
                        uint8_t ba = (uint8_t)(a + lspin);
                        uint8_t cone = ba & 63; /* 4 beams per 360 deg */
                        if (cone < 14) {
                            if (fever) {
                                row[x] = (uint8_t)(C_BG_FEV + (beat > 7 ? 1 : 0));
                            } else {
                                bool cyan_beam = (ba & 64) != 0;
                                row[x] = (uint8_t)((cyan_beam ? 8 : 7) + (beat > 7 ? 2 : 0));
                            }
                        } else {
                            row[x] = ((col ^ ring) & 1) ? C_BG0 : (beat > 10 ? 5 : 4);
                        }
                    }
                }
                continue;
            }

            /* 4. Glowing Outer Neon Dancefloor Rim (r = 96..98) */
            if (r >= WELL_R1 && r <= WELL_R1 + 2) {
                if (F.flash_on) {
                    row[x] = F.flash_col;
                } else if (F.danger_u8 > 5) {
                    row[x] = (uint8_t)(13 + (F.danger_u8 > 10 ? 2 : 1));
                } else if (fever) {
                    row[x] = (uint8_t)(C_RAINBOW + (((a >> 3) + rph) & 31));
                } else if (r == WELL_R1 + 1) {
                    row[x] = (beat > 7) ? C_PINK : C_PURPLE;
                } else {
                    row[x] = C_BG1;
                }
                continue;
            }

            /* 5. Outer Club Rim + Side Beat-Reactive LED Equalizer Bars (r = 99..VIEW_R) */
            row[x] = C_BLACK;
            /* Draw colorful LED equalizer arcs on the left & right flanks (away from top/bottom HUD text!) */
            bool in_side = (a >= 36 && a <= 92) || (a >= 164 && a <= 220);
            if (in_side && r >= WELL_R1 + 4) {
                int bar_idx = (a >> 4) & 15;
                int bh = F.eq_bar[bar_idx];
                int dr = r - (WELL_R1 + 4);
                if (dr < bh && ((a & 7) >= 2 && (a & 7) <= 5)) {
                    row[x] = (uint8_t)(C_RAINBOW + ((bar_idx * 2 + rph) & 31));
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ HUD, Particles & Screens */

static void draw_hud(const band_t *B)
{
    /* Top Rim HUD (y = 5..18, strictly inside r <= 112, outside well r=96!) */
    char sc[16];
    snprintf(sc, sizeof(sc), "%06lu", (unsigned long)D.score);
    draw_text_shadow(B, sc, LC - 32, 9, F.fever ? C_GOLD : C_WHITE, 1);

    /* NEXT mini-tetromino preview nestled neatly right of SCORE in top arc */
    draw_mini_piece(B, D.next_type, LC + 24, 12);

    /* Bottom Rim HUD (y = 213..224, outside well r=96!) */
    char bot[20];
    if (F.fever) {
        snprintf(bot, sizeof(bot), "FEVER X2! %ds", (int)ceilf(D.fever_t));
        draw_centered(B, bot, 214, C_GOLD, 1);
    } else {
        snprintf(bot, sizeof(bot), "LV%u  R:%u", (unsigned)D.level, (unsigned)D.rings_cleared);
        draw_centered(B, bot, 213, C_CYAN, 1);
        /* Slim Disco Fever charge bar right underneath LV/RINGS */
        int bw = 48;
        int bx = LC - bw / 2;
        fill_rect(B, bx, 222, bw, 3, C_BG1);
        int fill = (int)(D.fever_meter * (float)bw / 100.0f);
        if (fill > 0) {
            fill_rect(B, bx, 222, fill, 3, (D.fever_meter > 75.0f) ? C_GOLD : C_PINK);
        }
    }

    /* Tiny crisp combo or level badge right inside Disco Ball center when combo/fever active */
    if (F.fever) {
        draw_centered(B, "2X", LC - 3, C_GOLD, 1);
    } else if (D.combo >= 2) {
        char cm[8];
        snprintf(cm, sizeof(cm), "X%u", (unsigned)D.combo);
        draw_centered(B, cm, LC - 3, C_GOLD, 1);
    }
}

static void draw_particles_and_popups(const band_t *B)
{
    for (int i = 0; i < MAX_PARTS; i++) {
        if (D.parts[i].life <= 0) continue;
        int px = (int)D.parts[i].x;
        int py = (int)D.parts[i].y;
        int sz = D.parts[i].sz;
        fill_rect(B, px, py, sz, sz, D.parts[i].col);
    }
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (D.pops[i].life <= 0) continue;
        int w = text_w(D.pops[i].text, 1);
        draw_text_shadow(B, D.pops[i].text, (int)D.pops[i].x - w / 2, (int)D.pops[i].y, D.pops[i].col, 1);
    }
}

static void draw_title_overlay(const band_t *B)
{
    /* Glowing Disco Marquee Banner cleanly above center Disco Ball */
    draw_box(B, 44, 30, 144, 44, C_CARD_BG, (F.beat_u8 > 7) ? C_PINK : C_CYAN);
    draw_centered(B, "DISCO", 37, C_PINK, 2);
    draw_centered(B, "DROP!", 55, C_CYAN, 2);

    /* High-contrast BEST pill cleanly separated above Disco Ball */
    uint32_t best = (D.mode == MODE_FEVER) ? D.save.best_fever : D.save.best_classic;
    char bs[24];
    snprintf(bs, sizeof(bs), "BEST %06lu", (unsigned long)best);
    draw_box(B, 75, 78, 82, 13, C_CARD_BG, C_GOLD);
    draw_centered(B, bs, 81, C_GOLD, 1);

    /* Big tactile PLAY button below the spinning Disco Ball */
    uint8_t pfill = (F.beat_u8 > 7) ? C_BTN_HI : C_PURPLE;
    draw_box(B, 62, 138, 108, 28, pfill, C_WHITE);
    draw_centered(B, "PLAY!", 145, C_WHITE, 2);

    /* Mode & Disco Track selector pills */
    draw_box(B, 40, 172, 74, 24, C_CARD_BG, (D.mode == MODE_FEVER) ? C_GOLD : C_CYAN);
    draw_text_shadow(B, D.mode == MODE_FEVER ? "FEVER" : "CLASSIC",
                     77 - text_w(D.mode == MODE_FEVER ? "FEVER" : "CLASSIC", 1) / 2, 180,
                     (D.mode == MODE_FEVER) ? C_GOLD : C_WHITE, 1);

    static const char *const TRK[3] = {"TRK 1", "TRK 2", "TRK 3"};
    draw_box(B, 118, 172, 74, 24, C_CARD_BG, C_PINK);
    draw_text_shadow(B, TRK[D.save.track % 3], 155 - text_w(TRK[D.save.track % 3], 1) / 2, 180, C_PINK, 1);

    /* Tiny crisp control hint inside bottom safe arc */
    draw_centered(B, D.save.gyro_on ? "TILT SPIN / TAP ROT" : "SPIN RING / TAP ROT", 204, C_SILVER, 1);
}

static void draw_pause_overlay(const band_t *B)
{
    draw_box(B, 48, 36, 136, 166, C_CARD_BG, C_CARD_BD);
    draw_centered(B, "PAUSED", 43, C_GOLD, 2);

    static const char *const TRK[3] = {"TRACK: MIRROR", "TRACK: BOOGIE", "TRACK: NEON"};
    static const char *const VOL[3] = {"MUSIC: MUTE", "MUSIC: MED", "MUSIC: LOUD"};
    const char *rows[6] = {
        "RESUME",
        TRK[D.save.track % 3],
        VOL[D.save.vol_mode % 3],
        D.save.gyro_on ? "CTRL: GYRO" : "CTRL: TOUCH",
        "RESTART",
        "LIBRARY",
    };
    uint8_t cols[6] = {C_LIME, C_PINK, C_CYAN, C_GOLD, C_ORANGE, C_SILVER};
    for (int i = 0; i < 6; i++) {
        int ry = 63 + i * 22;
        draw_box(B, 56, ry, 120, 19, C_BTN_BG, cols[i]);
        draw_centered(B, rows[i], ry + 6, cols[i], 1);
    }
}

static void draw_gameover_overlay(const band_t *B)
{
    draw_box(B, 44, 42, 144, 154, C_CARD_BG, C_RED);
    draw_centered(B, "GROOVE OVER", 51, C_PINK, 2);

    char b1[24], b2[24];
    snprintf(b1, sizeof(b1), "SCORE %06lu", (unsigned long)D.score);
    snprintf(b2, sizeof(b2), "RINGS %u  LV %u", (unsigned)D.rings_cleared, (unsigned)D.level);
    draw_centered(B, b1, 77, C_WHITE, 1);
    draw_centered(B, b2, 91, C_CYAN, 1);
    if (D.new_best) {
        draw_centered(B, "* NEW HIGH SCORE! *", 107, C_GOLD, 1);
    } else {
        uint32_t best = (D.mode == MODE_FEVER) ? D.save.best_fever : D.save.best_classic;
        snprintf(b1, sizeof(b1), "BEST %06lu", (unsigned long)best);
        draw_centered(B, b1, 107, C_GOLD, 1);
    }

    draw_box(B, 62, 132, 108, 28, C_BTN_HI, C_WHITE);
    draw_centered(B, "AGAIN!", 139, C_WHITE, 2);

    draw_box(B, 72, 166, 88, 24, C_BTN_BG, C_CYAN);
    draw_centered(B, "TITLE", 174, C_CYAN, 1);
}

void game_draw(const band_t *B)
{
    draw_polar_scene(B);
    draw_particles_and_popups(B);

    if (D.st == ST_PLAY) {
        draw_hud(B);
    } else if (D.st == ST_TITLE) {
        draw_title_overlay(B);
    } else if (D.st == ST_PAUSE) {
        draw_hud(B);
        draw_pause_overlay(B);
    } else if (D.st == ST_GAMEOVER) {
        draw_gameover_overlay(B);
    }
}
