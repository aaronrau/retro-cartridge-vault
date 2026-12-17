// HAMSTER SKIES — 232x232 Crisp Retro Pixel-Art Hamster Ball, Sky-Ace Bird & Splitting Flock Renderer!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pixfont.h"

uint16_t hsky_palette[256];
uint8_t  hsky_xa[LH];
uint8_t  hsky_xb[LH];

enum {
    C_BLACK      = 0,
    C_SKY0       = 1,   /* deep starry twilight navy */
    C_SKY1       = 2,   /* subtle inner sky glow */
    C_RIM        = 3,   /* outer circular warp-sky ring */
    C_STAR_DIM   = 4,   /* twilight stars 4..6 */
    C_STAR_MID   = 5,
    C_STAR_HI    = 6,
    C_WHITE      = 7,
    C_CREAM      = 8,
    C_HAM_GOLD   = 9,   /* Hamster warm fur */
    C_HAM_DK     = 10,  /* Hamster shadow fur */
    C_PINK       = 11,  /* Cute ears, cheeks & Owl egg shots */
    C_RED        = 12,  /* Goggles, hearts & warning */
    C_ORANGE     = 13,  /* Beaks, rocket flame */
    C_GOLD       = 14,  /* Seeds, Golden Owl, Chicks, Score */
    C_GOLD_DK    = 15,
    C_BIRD_BLUE  = 16,  /* Pip the Bluejay main */
    C_BIRD_DK    = 17,  /* Bluejay wing shade */
    C_CYAN       = 18,  /* Hamster-ball glass & shield */
    C_CYAN_DK    = 19,
    C_LIME       = 20,  /* Parrots, Spread pickup, Revive */
    C_LIME_DK    = 21,
    C_BROWN      = 22,  /* Acorn body */
    C_BROWN_DK   = 23,  /* Acorn cap */
    C_TAN        = 24,  /* Acorn highlight */
    C_CARD_BG    = 25,
    C_CARD_BD    = 26,
    C_BTN_BG     = 27,
    /* Flock bird tint ramps (4 x 3 shades = 28..39): main, wing_dk, belly/hi */
    C_FLOCK0     = 28,
    C_SILVER     = 40,
    C_PURPLE     = 41,
    C_BTN_HI     = 42,
};

static struct {
    int shake_x, shake_y;
    bool blink;
    int flap; /* 0..1 animated wingbeat */
} F;

static uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void draw_init(void)
{
    for (int y = 0; y < LH; y++) {
        float dy = (float)(y - LC);
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0) {
            hsky_xa[y] = LW;
            hsky_xb[y] = 0;
        } else {
            int dx = (int)floorf(sqrtf(d2));
            int a = LC - dx, b = LC + dx + 1;
            if (a < 0) a = 0;
            if (b > LW) b = LW;
            hsky_xa[y] = (uint8_t)a;
            hsky_xb[y] = (uint8_t)b;
        }
    }

    memset(hsky_palette, 0, sizeof(hsky_palette));
    hsky_palette[C_BLACK]     = rgb565(0, 0, 0);
    hsky_palette[C_SKY0]      = rgb565(9, 14, 36);
    hsky_palette[C_SKY1]      = rgb565(15, 24, 56);
    hsky_palette[C_RIM]       = rgb565(56, 132, 224);
    hsky_palette[C_STAR_DIM]  = rgb565(74, 96, 152);
    hsky_palette[C_STAR_MID]  = rgb565(150, 194, 248);
    hsky_palette[C_STAR_HI]   = rgb565(255, 246, 198);
    hsky_palette[C_WHITE]     = rgb565(255, 255, 255);
    hsky_palette[C_CREAM]     = rgb565(255, 238, 206);
    hsky_palette[C_HAM_GOLD]  = rgb565(242, 166, 68);
    hsky_palette[C_HAM_DK]    = rgb565(172, 98, 32);
    hsky_palette[C_PINK]      = rgb565(255, 118, 186);
    hsky_palette[C_RED]       = rgb565(245, 58, 72);
    hsky_palette[C_ORANGE]    = rgb565(255, 142, 28);
    hsky_palette[C_GOLD]      = rgb565(255, 222, 54);
    hsky_palette[C_GOLD_DK]   = rgb565(184, 132, 18);
    hsky_palette[C_BIRD_BLUE] = rgb565(52, 178, 255);
    hsky_palette[C_BIRD_DK]   = rgb565(24, 96, 186);
    hsky_palette[C_CYAN]      = rgb565(82, 246, 255);
    hsky_palette[C_CYAN_DK]   = rgb565(26, 124, 156);
    hsky_palette[C_LIME]      = rgb565(74, 246, 118);
    hsky_palette[C_LIME_DK]   = rgb565(28, 138, 64);
    hsky_palette[C_BROWN]     = rgb565(158, 94, 44);
    hsky_palette[C_BROWN_DK]  = rgb565(88, 48, 20);
    hsky_palette[C_TAN]       = rgb565(214, 154, 92);
    hsky_palette[C_CARD_BG]   = rgb565(14, 22, 54);
    hsky_palette[C_CARD_BD]   = rgb565(255, 212, 68);
    hsky_palette[C_BTN_BG]    = rgb565(24, 42, 88);
    hsky_palette[C_BTN_HI]    = rgb565(234, 128, 36);
    hsky_palette[C_SILVER]    = rgb565(188, 202, 228);
    hsky_palette[C_PURPLE]    = rgb565(184, 102, 255);

    /* 4 Flock Bird Tints (Lavender Pigeon, Coral Puffin, Emerald Parrot, Sky Crow) */
    hsky_palette[C_FLOCK0 + 0]  = rgb565(158, 168, 204);
    hsky_palette[C_FLOCK0 + 1]  = rgb565(96, 106, 146);
    hsky_palette[C_FLOCK0 + 2]  = rgb565(232, 238, 252);

    hsky_palette[C_FLOCK0 + 3]  = rgb565(242, 108, 122);
    hsky_palette[C_FLOCK0 + 4]  = rgb565(156, 48, 66);
    hsky_palette[C_FLOCK0 + 5]  = rgb565(255, 224, 212);

    hsky_palette[C_FLOCK0 + 6]  = rgb565(78, 224, 128);
    hsky_palette[C_FLOCK0 + 7]  = rgb565(34, 136, 76);
    hsky_palette[C_FLOCK0 + 8]  = rgb565(218, 255, 198);

    hsky_palette[C_FLOCK0 + 9]  = rgb565(184, 126, 246);
    hsky_palette[C_FLOCK0 + 10] = rgb565(104, 58, 168);
    hsky_palette[C_FLOCK0 + 11] = rgb565(238, 218, 255);

    H.pal_gen = 1;
}

void draw_prepare(void)
{
    F.blink = ((int)(H.t * 8.0f) & 1) != 0;
    F.flap  = ((int)(H.t * 10.0f) & 1);
    if (H.shake_t > 0) {
        int amp = (int)(H.shake_t * 15.0f) + 1;
        F.shake_x = (((int)(H.t * 79.0f) & 1) ? amp : -amp);
        F.shake_y = (((int)(H.t * 59.0f) & 1) ? amp : -amp);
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
        int x0 = x < hsky_xa[py] ? hsky_xa[py] : x;
        int x1 = (x + w) > hsky_xb[py] ? hsky_xb[py] : (x + w);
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
    if (r <= 0) { fill_rect(B, cx, cy, 1, 1, col); return; }
    int y0 = (cy - r) < B->y0 ? B->y0 : (cy - r);
    int y1 = (cy + r + 1) > B->y1 ? B->y1 : (cy + r + 1);
    for (int py = y0; py < y1; py++) {
        int dy = py - cy;
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        int x0 = (cx - dx) < hsky_xa[py] ? hsky_xa[py] : (cx - dx);
        int x1 = (cx + dx + 1) > hsky_xb[py] ? hsky_xb[py] : (cx + dx + 1);
        if (x1 > x0) memset(B->px + (py - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
    }
}

static void fill_ellipse(const band_t *B, int cx, int cy, int rx, int ry, uint8_t col)
{
    if (rx <= 0 || ry <= 0) return;
    int y0 = (cy - ry) < B->y0 ? B->y0 : (cy - ry);
    int y1 = (cy + ry + 1) > B->y1 ? B->y1 : (cy + ry + 1);
    float inv_ry2 = 1.0f / (float)(ry * ry);
    for (int py = y0; py < y1; py++) {
        float dy = (float)(py - cy);
        float f = 1.0f - dy * dy * inv_ry2;
        if (f < 0) continue;
        int dx = (int)((float)rx * sqrtf(f));
        int x0 = (cx - dx) < hsky_xa[py] ? hsky_xa[py] : (cx - dx);
        int x1 = (cx + dx + 1) > hsky_xb[py] ? hsky_xb[py] : (cx + dx + 1);
        if (x1 > x0) memset(B->px + (py - B->y0) * LWP + x0, col, (size_t)(x1 - x0));
    }
}

static void draw_ring(const band_t *B, int cx, int cy, int r, uint8_t col)
{
    int r_in = (r - 1) * (r - 1);
    int r_out = r * r;
    int y0 = (cy - r) < B->y0 ? B->y0 : (cy - r);
    int y1 = (cy + r + 1) > B->y1 ? B->y1 : (cy + r + 1);
    for (int py = y0; py < y1; py++) {
        int dy2 = (py - cy) * (py - cy);
        int x0 = (cx - r) < hsky_xa[py] ? hsky_xa[py] : (cx - r);
        int x1 = (cx + r + 1) > hsky_xb[py] ? hsky_xb[py] : (cx + r + 1);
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

/* ------------------------------------------------------------------ Adorable Hamster & Bird Sprites */

static void draw_hamster_pilot(const band_t *B, int cx, int cy, float ang, float thrust, bool shield, bool dash)
{
    if (cy + 18 < B->y0 || cy - 18 >= B->y1) return;
    float fx = cosf(ang), fy = sinf(ang);
    float rx = -fy, ry = fx; /* right perpendicular */

    /* Rocket jet flame shooting opposite flight direction! */
    if (thrust > 0.1f || dash) {
        int fl = (int)(6.0f + thrust * 7.0f + (F.blink ? 3.0f : 0.0f));
        fill_circle(B, cx - (int)(fx * (10 + fl / 2)), cy - (int)(fy * (10 + fl / 2)), dash ? 5 : 4, C_ORANGE);
        fill_circle(B, cx - (int)(fx * 10), cy - (int)(fy * 10), 3, C_GOLD);
    }

    /* Translucent cyan Hamster-Ball glass shell */
    draw_ring(B, cx, cy, 10, C_CYAN);
    draw_ring(B, cx, cy, 9, C_CYAN_DK);
    fill_circle(B, cx, cy, 8, C_SKY1);

    /* Cute Hamster Ears peeking up-back */
    fill_circle(B, cx - (int)(fx * 2) + (int)(rx * 5), cy - (int)(fy * 2) + (int)(ry * 5), 3, C_HAM_GOLD);
    fill_circle(B, cx - (int)(fx * 2) - (int)(rx * 5), cy - (int)(fy * 2) - (int)(ry * 5), 3, C_HAM_GOLD);
    fill_circle(B, cx - (int)(fx * 2) + (int)(rx * 5), cy - (int)(fy * 2) + (int)(ry * 5), 1, C_PINK);
    fill_circle(B, cx - (int)(fx * 2) - (int)(rx * 5), cy - (int)(fy * 2) - (int)(ry * 5), 1, C_PINK);

    /* Chubby golden Hamster body & puffy cream cheeks */
    fill_circle(B, cx, cy, 6, C_HAM_GOLD);
    fill_circle(B, cx + (int)(fx * 2) + (int)(rx * 3), cy + (int)(fy * 2) + (int)(ry * 3), 2, C_CREAM);
    fill_circle(B, cx + (int)(fx * 2) - (int)(rx * 3), cy + (int)(fy * 2) - (int)(ry * 3), 2, C_CREAM);

    /* Bright aviator goggles & cute pink nose facing forward! */
    fill_circle(B, cx + (int)(fx * 3) + (int)(rx * 2), cy + (int)(fy * 3) + (int)(ry * 2), 2, C_RED);
    fill_circle(B, cx + (int)(fx * 3) - (int)(rx * 2), cy + (int)(fy * 3) - (int)(ry * 2), 2, C_RED);
    fill_rect(B, cx + (int)(fx * 3) + (int)(rx * 2), cy + (int)(fy * 3) + (int)(ry * 2), 1, 1, C_WHITE);
    fill_rect(B, cx + (int)(fx * 3) - (int)(rx * 2), cy + (int)(fy * 3) - (int)(ry * 2), 1, 1, C_WHITE);
    fill_circle(B, cx + (int)(fx * 6), cy + (int)(fy * 6), 1, C_PINK);

    /* Golden nose-cone seed blaster nub on ball front */
    fill_circle(B, cx + (int)(fx * 10), cy + (int)(fy * 10), 2, C_GOLD);

    /* Glass highlight glint + optional bubble shield */
    fill_rect(B, cx - 5, cy - 6, 3, 2, C_WHITE);
    if (shield) draw_ring(B, cx, cy, 13, F.blink ? C_WHITE : C_CYAN);
}

static void draw_bird_pilot(const band_t *B, int cx, int cy, float ang, float thrust, bool shield, bool dash)
{
    if (cy + 18 < B->y0 || cy - 18 >= B->y1) return;
    float fx = cosf(ang), fy = sinf(ang);
    float rx = -fy, ry = fx;

    /* Animated flapping Bluejay wings! */
    float wing_span = (F.flap || thrust > 0.3f) ? 9.0f : 6.0f;
    float wing_back = (F.flap) ? 1.0f : 4.0f;
    fill_circle(B, cx - (int)(fx * wing_back) + (int)(rx * wing_span),
                   cy - (int)(fy * wing_back) + (int)(ry * wing_span), 4, C_BIRD_DK);
    fill_circle(B, cx - (int)(fx * wing_back) - (int)(rx * wing_span),
                   cy - (int)(fy * wing_back) - (int)(ry * wing_span), 4, C_BIRD_DK);
    fill_circle(B, cx - (int)(fx * 2) + (int)(rx * 6), cy - (int)(fy * 2) + (int)(ry * 6), 3, C_BIRD_BLUE);
    fill_circle(B, cx - (int)(fx * 2) - (int)(rx * 6), cy - (int)(fy * 2) - (int)(ry * 6), 3, C_BIRD_BLUE);

    /* Tail feathers + speed sparkle */
    fill_circle(B, cx - (int)(fx * 8), cy - (int)(fy * 8), 3, C_BIRD_DK);
    if (thrust > 0.1f || dash) {
        fill_circle(B, cx - (int)(fx * 12), cy - (int)(fy * 12), dash ? 4 : 2, dash ? C_GOLD : C_CYAN);
    }

    /* Sleek Sky-Ace Bird body & cream chest */
    fill_circle(B, cx, cy, 6, C_BIRD_BLUE);
    fill_circle(B, cx + (int)(fx * 2), cy + (int)(fy * 2), 4, C_CREAM);

    /* Sharp golden beak pointing in flight direction! */
    fill_circle(B, cx + (int)(fx * 8), cy + (int)(fy * 8), 3, C_GOLD);
    fill_circle(B, cx + (int)(fx * 10), cy + (int)(fy * 10), 2, C_ORANGE);

    /* Bright cute pilot eyes */
    fill_circle(B, cx + (int)(fx * 3) + (int)(rx * 3), cy + (int)(fy * 3) + (int)(ry * 3), 2, C_BLACK);
    fill_circle(B, cx + (int)(fx * 3) - (int)(rx * 3), cy + (int)(fy * 3) - (int)(ry * 3), 2, C_BLACK);
    fill_rect(B, cx + (int)(fx * 4) + (int)(rx * 3), cy + (int)(fy * 4) + (int)(ry * 3), 1, 1, C_WHITE);
    fill_rect(B, cx + (int)(fx * 4) - (int)(rx * 3), cy + (int)(fy * 4) - (int)(ry * 3), 1, 1, C_WHITE);

    if (shield) draw_ring(B, cx, cy, 13, F.blink ? C_WHITE : C_LIME);
}

static void draw_enemy(const band_t *B, const enemy_t *e)
{
    int cx = LC + F.shake_x + (int)lroundf(e->x);
    int cy = LC + F.shake_y + (int)lroundf(e->y);
    int r = (int)e->r;
    if (cy + r + 8 < B->y0 || cy - r - 8 >= B->y1) return;

    if (e->kind == EN_ACORN) {
        /* Chunky Spinning Acorn-Asteroid! */
        fill_circle(B, cx, cy, r, C_BROWN);
        fill_circle(B, cx - r / 3, cy - r / 4, r / 2, C_TAN);
        /* Cap oriented with spin angle */
        float sx = cosf(e->ang), sy = sinf(e->ang);
        fill_circle(B, cx + (int)(sx * (r * 0.45f)), cy + (int)(sy * (r * 0.45f)), (r * 3) / 4, C_BROWN_DK);
        fill_circle(B, cx + (int)(sx * (r * 0.95f)), cy + (int)(sy * (r * 0.95f)), r > 8 ? 3 : 2, C_BROWN_DK);
        return;
    }

    /* Splitting Flock Bird: Jumbo Pigeon (sz=2), Cheeky Parrot (sz=1), Tiny Golden Chick (sz=0)! */
    bool face_r = (e->vx >= 0);
    int dir = face_r ? 1 : -1;
    int fl = (((int)(H.t * (e->size == 0 ? 15.0f : 9.0f) + e->ang)) & 1) ? -1 : 1;

    if (e->size == 0) {
        /* Adorable Zippy Tiny Chick! */
        fill_circle(B, cx - dir * 2, cy + fl * 3, 3, C_GOLD_DK);
        fill_circle(B, cx, cy, 6, C_GOLD);
        fill_circle(B, cx + dir * 2, cy + 1, 3, C_CREAM);
        fill_circle(B, cx + dir * 6, cy, 2, C_ORANGE); /* beak */
        fill_rect(B, cx + dir * 2, cy - 2, 2, 2, C_BLACK);
        fill_rect(B, cx + dir * 3, cy - 2, 1, 1, C_WHITE);
        return;
    }

    uint8_t base = (uint8_t)(C_FLOCK0 + e->tint * 3);
    uint8_t c_main = base + 0, c_dk = base + 1, c_hi = base + 2;

    /* Tail feathers */
    fill_circle(B, cx - dir * (r - 1), cy + 1, r / 3 + 1, c_dk);
    /* Plump bird body + soft belly */
    fill_ellipse(B, cx, cy, r, r - 2, c_main);
    fill_ellipse(B, cx + dir * (r / 4), cy + r / 4, (r * 2) / 3, r / 2, c_hi);
    /* Flapping wing! */
    fill_ellipse(B, cx - dir * 2, cy + fl * (r / 2 + 1), r / 2 + 1, r / 3 + 1, c_dk);
    /* Bright orange beak */
    fill_circle(B, cx + dir * (r + 1), cy, r >= 14 ? 4 : 3, C_ORANGE);
    fill_circle(B, cx + dir * (r + 3), cy, 2, C_GOLD);
    /* Expressive eye + grumpy brow on Jumbo Pigeons! */
    int ex = cx + dir * (r / 2);
    int ey = cy - r / 3;
    fill_circle(B, ex, ey, r >= 14 ? 3 : 2, C_WHITE);
    fill_circle(B, ex + dir, ey, 1, C_BLACK);
    if (e->size == 2) {
        fill_rect(B, ex - 3, ey - 4, 6, 2, C_BLACK);
    }
}

static void draw_owl_ufo(const band_t *B)
{
    if (!H.owl.active) return;
    int cx = LC + F.shake_x + (int)lroundf(H.owl.x);
    int cy = LC + F.shake_y + (int)lroundf(H.owl.y);
    if (cy + 20 < B->y0 || cy - 20 >= B->y1) return;

    uint8_t body = (H.owl.hit_t > 0) ? C_WHITE : C_GOLD;
    uint8_t wing = (H.owl.hit_t > 0) ? C_WHITE : C_GOLD_DK;
    int wy = F.flap ? -3 : 3;

    /* Wide Golden Mecha-Owl wings */
    fill_ellipse(B, cx - 12, cy + wy, 7, 5, wing);
    fill_ellipse(B, cx + 12, cy + wy, 7, 5, wing);
    /* Owl head + ear tufts */
    fill_circle(B, cx - 6, cy - 8, 3, wing);
    fill_circle(B, cx + 6, cy - 8, 3, wing);
    fill_ellipse(B, cx, cy, 11, 9, body);
    fill_ellipse(B, cx, cy + 3, 7, 5, C_CREAM);
    /* Big glowing Owl eyes & beak */
    fill_circle(B, cx - 4, cy - 2, 3, C_WHITE);
    fill_circle(B, cx + 4, cy - 2, 3, C_WHITE);
    fill_circle(B, cx - 4, cy - 2, 1, C_RED);
    fill_circle(B, cx + 4, cy - 2, 1, C_RED);
    fill_circle(B, cx, cy + 2, 2, C_ORANGE);

    /* Boss HP pips */
    for (int i = 0; i < H.owl.hp; i++) {
        fill_rect(B, cx - 9 + i * 5, cy - 15, 4, 2, C_RED);
    }
}

/* ------------------------------------------------------------------ Sky Arena, HUD & Screens */

static void draw_sky_arena(const band_t *B)
{
    /* Deep midnight-twilight sky inside circular watch glass */
    for (int y = B->y0; y < B->y1; y++) {
        int x0 = hsky_xa[y], x1 = hsky_xb[y];
        if (x1 > x0) memset(B->px + (y - B->y0) * LWP + x0, C_SKY0, (size_t)(x1 - x0));
    }

    /* Subtle star-portal wrap boundary ring (r = ARENA_R = 102) */
    draw_ring(B, LC, LC, ARENA_R, C_RIM);

    /* Twinkling stars */
    for (int i = 0; i < MAX_STARS; i++) {
        int sx = LC + H.stars[i].x;
        int sy = LC + H.stars[i].y;
        uint8_t sc = H.stars[i].col;
        if (((int)(H.t * 3.0f) + i) % 7 == 0) sc = C_WHITE;
        fill_rect(B, sx, sy, 1, 1, sc);
    }

    /* Collectible Power-Ups */
    for (int i = 0; i < MAX_PUPS; i++) {
        if (!H.pup[i].alive) continue;
        int px = LC + F.shake_x + (int)lroundf(H.pup[i].x);
        int py = LC + F.shake_y + (int)lroundf(H.pup[i].y);
        uint8_t col = (H.pup[i].kind == PUP_SPREAD) ? C_LIME : (H.pup[i].kind == PUP_SHIELD ? C_CYAN : C_GOLD);
        const char *ch = (H.pup[i].kind == PUP_SPREAD) ? "3" : (H.pup[i].kind == PUP_SHIELD ? "S" : "T");
        fill_circle(B, px, py, 7, C_CARD_BG);
        draw_ring(B, px, py, 7, F.blink ? C_WHITE : col);
        draw_text_s(B, ch, px - 2, py - 3, col, 1);
    }

    /* Splitting Flock Birds & Acorn-Asteroids */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (H.en[i].alive) draw_enemy(B, &H.en[i]);
    }
    draw_owl_ufo(B);

    /* Sunflower Seed Blasts & Owl Egg-Bullets */
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!H.bul[i].alive) continue;
        int bx = LC + F.shake_x + (int)lroundf(H.bul[i].x);
        int by = LC + F.shake_y + (int)lroundf(H.bul[i].y);
        if (H.bul[i].from_owl) {
            fill_circle(B, bx, by, 3, C_PINK);
            fill_rect(B, bx - 1, by - 1, 2, 2, C_WHITE);
        } else {
            uint8_t bc = (H.p[H.bul[i].owner & 1].hero == HERO_HAMSTER) ? C_GOLD : C_CYAN;
            fill_circle(B, bx, by, 2, bc);
            fill_rect(B, bx, by, 1, 1, C_WHITE);
        }
    }

    /* Pilots (Hamster Ball & Sky-Ace Bird) */
    if (H.st == ST_PLAY || H.st == ST_PAUSE) {
        for (int i = 1; i >= 0; i--) {
            const pilot_t *p = &H.p[i];
            if (!p->active) continue;
            int px = LC + F.shake_x + (int)lroundf(p->x);
            int py = LC + F.shake_y + (int)lroundf(p->y);
            if (!p->alive) {
                /* Downed teammate beacon with revive ring! */
                draw_ring(B, px, py, 10, F.blink ? C_LIME : C_RED);
                draw_text_shadow(B, "SOS", px - 8, py - 3, C_GOLD, 1);
                if (p->revive_p > 0) {
                    int w = (int)(p->revive_p * 14.0f);
                    fill_rect(B, px - 10, py + 12, w > 20 ? 20 : w, 3, C_LIME);
                }
                continue;
            }
            if (p->hero == HERO_HAMSTER) draw_hamster_pilot(B, px, py, p->ang, p->thrust, p->shield, p->dash_t > 0);
            else draw_bird_pilot(B, px, py, p->ang, p->thrust, p->shield, p->dash_t > 0);
            if (p->inv_t > 0 && F.blink) draw_ring(B, px, py, 12, C_WHITE);
        }
    }

    /* Feathers, sparks & acorn crumbs */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (H.parts[i].life <= 0) continue;
        int px = LC + F.shake_x + (int)lroundf(H.parts[i].x);
        int py = LC + F.shake_y + (int)lroundf(H.parts[i].y);
        fill_rect(B, px, py, H.parts[i].sz, H.parts[i].sz, H.parts[i].col);
    }
}

static void draw_play_hud(const band_t *B)
{
    /* Top HUD inside upper arc (y = 8..18) */
    uint32_t total = H.p[0].score + (H.mode == MODE_SOLO ? 0 : H.p[1].score);
    char top[24];
    snprintf(top, sizeof(top), "%06lu W%u", (unsigned long)total, (unsigned)H.wave);
    draw_centered(B, top, 9, C_GOLD, 1);

    /* Bottom HUD inside lower arc (y = 213..223) */
    char bot[26];
    if (H.p[0].spread_t > 0) {
        snprintf(bot, sizeof(bot), "3X SPREAD %ds", (int)ceilf(H.p[0].spread_t));
        draw_centered(B, bot, 214, C_LIME, 1);
    } else if (H.p[0].turbo_t > 0) {
        snprintf(bot, sizeof(bot), "TURBO %ds", (int)ceilf(H.p[0].turbo_t));
        draw_centered(B, bot, 214, C_GOLD, 1);
    } else if (H.mode == MODE_BLE_COOP) {
        snprintf(bot, sizeof(bot), "HP:%u  2P %dDB", (unsigned)H.p[0].lives, H.mp_rssi);
        draw_centered(B, bot, 214, C_CYAN, 1);
    } else {
        snprintf(bot, sizeof(bot), "HP:%u  %s", (unsigned)H.p[0].lives,
                 H.p[0].dash_cd <= 0 ? "DASH RDY" : "TILT+FIRE");
        draw_centered(B, bot, 214, C_CREAM, 1);
    }

    if (H.banner_t > 0 && H.banner[0]) {
        int w = text_w(H.banner, 1) + 12;
        draw_box(B, LC - w / 2, 34, w, 15, C_CARD_BG, C_GOLD);
        draw_centered(B, H.banner, 38, C_GOLD, 1);
    }
}

static void draw_title_overlay(const band_t *B)
{
    /* Cute Hamster & Bird Hero Mascots flanking the marquee! */
    draw_hamster_pilot(B, 37, 62, -0.35f, 0.7f, false, false);
    draw_bird_pilot(B, 195, 62, 3.49f, 0.7f, false, false);

    draw_box(B, 52, 28, 128, 44, C_CARD_BG, C_CARD_BD);
    draw_centered(B, "HAMSTER", 34, C_GOLD, 2);
    draw_centered(B, "SKIES!", 52, C_CYAN, 2);

    char rec[32];
    snprintf(rec, sizeof(rec), "BEST %06lu  W%u", (unsigned long)H.save.best_score, (unsigned)H.save.best_wave);
    draw_centered(B, rec, 76, C_CREAM, 1);

    /* 3 Clear Play Modes */
    draw_box(B, 48, 88, 136, 26, C_BTN_HI, C_WHITE);
    draw_centered(B, "HAMSTER+BIRD", 94, C_WHITE, 1);
    draw_centered(B, "1P + AI WINGMAN", 104, C_CREAM, 1);

    draw_box(B, 48, 118, 136, 26, C_BTN_BG, C_CYAN);
    draw_centered(B, "2P BLE CO-OP", 124, C_CYAN, 1);
    draw_centered(B, "WATCH TO WATCH", 134, C_SILVER, 1);

    draw_box(B, 48, 148, 136, 23, C_BTN_BG, C_LIME);
    draw_centered(B, "1P SOLO", 156, C_LIME, 1);

    /* Hero Picker & Sound Pills strictly inside safe radius */
    draw_box(B, 50, 176, 64, 21, C_CARD_BG, H.save.hero == HERO_HAMSTER ? C_GOLD : C_BIRD_BLUE);
    const char *hn = (H.save.hero == HERO_HAMSTER) ? "HAMSTER" : "BIRD";
    draw_text_shadow(B, hn, 82 - text_w(hn, 1) / 2, 183, H.save.hero == HERO_HAMSTER ? C_GOLD : C_CYAN, 1);

    static const char *const SN[3] = {"MUTE", "SFX", "MUSIC"};
    draw_box(B, 118, 176, 64, 21, C_CARD_BG, C_PINK);
    draw_text_shadow(B, SN[H.save.sound_mode % 3], 150 - text_w(SN[H.save.sound_mode % 3], 1) / 2, 183, C_PINK, 1);
}

static void draw_lobby_overlay(const band_t *B)
{
    draw_box(B, 42, 42, 148, 150, C_CARD_BG, C_CYAN);
    draw_centered(B, "2P BLE CO-OP", 52, C_CYAN, 2);

    int r1 = 8 + ((int)(H.t * 36.0f) % 26);
    int r2 = 8 + (((int)(H.t * 36.0f) + 13) % 26);
    draw_ring(B, LC, 106, r1, C_CYAN);
    draw_ring(B, LC, 106, r2, C_GOLD);
    draw_hamster_pilot(B, LC - 18, 106, 0.0f, 0.5f, false, false);
    draw_bird_pilot(B, LC + 18, 106, 3.14f, 0.5f, false, false);

    const char *st = (H.mp_state == PLAT_MP_CONNECTED) ? "LINKED! LAUNCHING" :
                     (H.mp_state == PLAT_MP_CONNECTING) ? "PAIRING WATCH..." :
                     (H.mp_state == PLAT_MP_ADVERTISING) ? "HOST READY..." : "SEARCHING WATCH";
    draw_centered(B, st, 139, C_GOLD, 1);
    draw_centered(B, "OPEN 2P ON WATCH 2", 149, C_SILVER, 1);

    draw_box(B, 72, 163, 88, 22, C_BTN_BG, C_RED);
    draw_centered(B, "CANCEL", 170, C_RED, 1);
}

static void draw_pause_overlay(const band_t *B)
{
    draw_box(B, 48, 34, 136, 166, C_CARD_BG, C_CARD_BD);
    draw_centered(B, "PAUSED", 41, C_GOLD, 2);

    static const char *const SN[3] = {"AUDIO: MUTE", "AUDIO: SFX", "AUDIO: FULL"};
    const char *rows[6] = {
        "RESUME",
        H.save.hero == HERO_HAMSTER ? "HERO: HAMSTER" : "HERO: BIRD",
        H.save.gyro_on ? "CTRL: GYRO" : "CTRL: TOUCH",
        SN[H.save.sound_mode % 3],
        "RESTART",
        "LIBRARY",
    };
    uint8_t cols[6] = {C_LIME, C_GOLD, C_CYAN, C_PINK, C_ORANGE, C_SILVER};
    for (int i = 0; i < 6; i++) {
        int ry = 61 + i * 22;
        draw_box(B, 56, ry, 120, 19, C_BTN_BG, cols[i]);
        draw_centered(B, rows[i], ry + 6, cols[i], 1);
    }
}

static void draw_gameover_overlay(const band_t *B)
{
    draw_box(B, 42, 40, 148, 158, C_CARD_BG, C_RED);
    draw_centered(B, "FLOCK WINS!", 50, C_ORANGE, 2);

    uint32_t total = H.p[0].score + (H.mode == MODE_SOLO ? 0 : H.p[1].score);
    char b1[28], b2[28];
    snprintf(b1, sizeof(b1), "SCORE %06lu", (unsigned long)total);
    snprintf(b2, sizeof(b2), "REACHED WAVE %u", (unsigned)H.wave);
    draw_centered(B, b1, 78, C_WHITE, 1);
    draw_centered(B, b2, 92, C_CYAN, 1);

    if (H.new_best) {
        draw_centered(B, "* NEW HIGH SCORE! *", 108, C_GOLD, 1);
    } else {
        snprintf(b1, sizeof(b1), "BEST %06lu", (unsigned long)H.save.best_score);
        draw_centered(B, b1, 108, C_GOLD, 1);
    }

    draw_box(B, 62, 130, 108, 28, C_BTN_HI, C_WHITE);
    draw_centered(B, "AGAIN!", 137, C_WHITE, 2);

    draw_box(B, 72, 165, 88, 24, C_BTN_BG, C_CYAN);
    draw_centered(B, "TITLE", 173, C_CYAN, 1);
}

void game_draw(const band_t *B)
{
    draw_sky_arena(B);
    if (H.st == ST_PLAY) draw_play_hud(B);
    else if (H.st == ST_TITLE) draw_title_overlay(B);
    else if (H.st == ST_LOBBY) draw_lobby_overlay(B);
    else if (H.st == ST_PAUSE) { draw_play_hud(B); draw_pause_overlay(B); }
    else if (H.st == ST_GAMEOVER) draw_gameover_overlay(B);
}
