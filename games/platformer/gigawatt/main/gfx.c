// GigaWatt cyber-industrial palette & 8-bit band drawing primitives (155x155 circular AMOLED).
#include "gfx.h"

#include <math.h>
#include <string.h>
#include "pixfont.h"

#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

const uint16_t gfx_palette[P_COUNT] = {
    [P_BG]         = RGB(0, 0, 0),
    /* Sky & Cyberpunk City / Underground AI Backgrounds */
    [P_SKY]        = RGB(18, 22, 56),
    [P_SKY_HI]     = RGB(62, 24, 92),
    [P_CLOUD]      = RGB(232, 244, 255),
    [P_CLOUD_SH]   = RGB(132, 92, 168),
    [P_TOWER_BG]   = RGB(32, 38, 76),
    [P_TOWER_DK]   = RGB(18, 20, 46),
    [P_VAULT_BG]   = RGB(16, 24, 38),
    [P_VAULT_BK]   = RGB(32, 46, 72),
    [P_VAULT_DK]   = RGB(10, 14, 24),
    [P_COPPER]     = RGB(212, 118, 52),
    [P_STAR_SKY]   = RGB(28, 32, 74),
    [P_STAR_GLOW]  = RGB(224, 108, 54),
    [P_HALL_BG]    = RGB(14, 16, 28),
    [P_RACK_DK]    = RGB(28, 34, 52),
    [P_RACK_LED]   = RGB(48, 238, 128),
    /* Girders, Ladders, Concrete, Crates, Turbines, Voltage */
    [P_GIRDER]     = RGB(228, 54, 88),
    [P_GIRDER_HI]  = RGB(255, 124, 148),
    [P_GIRDER_DK]  = RGB(132, 22, 46),
    [P_LADDER]     = RGB(88, 232, 255),
    [P_LADDER_DK]  = RGB(32, 126, 162),
    [P_STEEL]      = RGB(94, 108, 128),
    [P_STEEL_HI]   = RGB(154, 172, 196),
    [P_STEEL_DK]   = RGB(52, 60, 76),
    [P_PCB]        = RGB(32, 164, 84),
    [P_PCB_HI]     = RGB(84, 244, 136),
    [P_PCB_DK]     = RGB(16, 98, 48),
    [P_CRATE]      = RGB(204, 152, 92),
    [P_CRATE_HI]   = RGB(236, 194, 134),
    [P_CRATE_DK]   = RGB(128, 86, 44),
    [P_CHIP]       = RGB(248, 192, 28),
    [P_CHIP_HI]    = RGB(255, 244, 136),
    [P_CHIP_DK]    = RGB(156, 102, 12),
    [P_USED]       = RGB(76, 80, 92),
    [P_USED_DK]    = RGB(44, 46, 56),
    [P_TURB]       = RGB(74, 162, 152),
    [P_TURB_HI]    = RGB(136, 224, 212),
    [P_TURB_DK]    = RGB(38, 96, 92),
    [P_VOLT]       = RGB(255, 96, 24),
    [P_VOLT_HI]    = RGB(255, 246, 112),
    [P_WATT]       = RGB(255, 216, 42),
    [P_WATT_HI]    = RGB(255, 252, 186),
    [P_WATT_DK]    = RGB(178, 122, 14),
    [P_BREAK]      = RGB(46, 168, 255),
    [P_BREAK_HI]   = RGB(168, 236, 255),
    [P_CANNON]     = RGB(224, 230, 240),
    [P_CANNON_HI]  = RGB(255, 146, 36),
    /* Playable Tycoon Heroes */
    [P_JACKET]     = RGB(32, 34, 42),
    [P_JACKET_HI]  = RGB(86, 94, 112),
    [P_SILVER]     = RGB(214, 222, 236),
    [P_SUIT]       = RGB(30, 56, 128),
    [P_SUIT_DK]    = RGB(18, 32, 82),
    [P_TIE_RED]    = RGB(242, 42, 48),
    [P_HAIR_GOLD]  = RGB(255, 212, 76),
    [P_SKIN]       = RGB(252, 206, 166),
    [P_SKIN_SH]    = RGB(212, 152, 114),
    [P_HAIR_DK]    = RGB(54, 42, 36),
    [P_CRYO]       = RGB(46, 226, 255),
    [P_CRYO_HI]    = RGB(196, 250, 255),
    [P_CRYO_DK]    = RGB(18, 118, 162),
    [P_DRONE]      = RGB(82, 234, 248),
    [P_DRONE_HI]   = RGB(204, 252, 255),
    /* Hazards & Boss */
    [P_BARREL]     = RGB(238, 108, 32),
    [P_BARREL_HI]  = RGB(255, 208, 84),
    [P_BARREL_DK]  = RGB(128, 44, 16),
    [P_TAPE]       = RGB(226, 52, 62),
    [P_TAPE_DK]    = RGB(132, 22, 32),
    [P_TARIFF]     = RGB(232, 152, 34),
    [P_TARIFF_DK]  = RGB(136, 78, 16),
    [P_TITAN]      = RGB(104, 118, 142),
    [P_TITAN_HI]   = RGB(178, 194, 218),
    [P_TITAN_DK]   = RGB(48, 56, 74),
    [P_TITAN_CORE] = RGB(255, 54, 46),
    /* UI & HUD */
    [P_WHITE]      = RGB(255, 255, 255),
    [P_CREAM]      = RGB(252, 242, 218),
    [P_GREY]       = RGB(154, 164, 180),
    [P_DGREY]      = RGB(74, 82, 98),
    [P_INK]        = RGB(16, 18, 28),
    [P_PANEL]      = RGB(18, 24, 46),
    [P_PANEL_HI]   = RGB(42, 58, 112),
    [P_PANEL_EDGE] = RGB(112, 148, 224),
    [P_GOLD]       = RGB(255, 216, 46),
    [P_GOLD_DK]    = RGB(152, 100, 14),
    [P_GREEN]      = RGB(72, 244, 118),
    [P_GREEN_DK]   = RGB(26, 132, 60),
    [P_RED]        = RGB(255, 72, 68),
    [P_RED_DK]     = RGB(148, 24, 28),
    [P_CYAN]       = RGB(64, 238, 252),
    [P_CYAN_DK]    = RGB(22, 118, 144),
    [P_PURPLE]     = RGB(178, 86, 248),
    [P_PURPLE_DK]  = RGB(94, 34, 152),
    [P_ORANGE]     = RGB(255, 144, 28),
    [P_MAGENTA]    = RGB(248, 72, 198),
};

uint8_t gfx_xa[LH], gfx_xb[LH];
static uint8_t s_ring_xa[LH], s_ring_xb[LH];
static bool s_clip = true;

#define RING_MAX 1700
static uint8_t s_ring_x[RING_MAX], s_ring_seg[RING_MAX];
static uint16_t s_ring_row[LH + 1];

void gfx_init(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC, q = VIEW_R * VIEW_R + VIEW_R - dy * dy;
        int hw = q > 0 ? (int)sqrtf((float)q) : -1;
        gfx_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        gfx_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
        q = 76 * 76 - dy * dy;
        hw = q > 0 ? (int)sqrtf((float)q) : -1;
        s_ring_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        s_ring_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
    }
    int n = 0;
    for (int y = 0; y < LH; y++) {
        s_ring_row[y] = (uint16_t)n;
        for (int x = 0; x < LW && n < RING_MAX; x++) {
            int dx = x - LC, dy = y - LC, d2 = dx * dx + dy * dy;
            if (d2 < 73 * 73 || d2 >= 76 * 76) continue;
            float a = atan2f((float)dx, (float)-dy);
            if (a < 0) a += 2.0f * 3.14159265f;
            float f = a * (NSEG / (2.0f * 3.14159265f));
            int s = (int)f;
            s_ring_x[n] = (uint8_t)x;
            s_ring_seg[n] = (f - s > 0.8f || s >= NSEG) ? 0xFF : (uint8_t)s;
            n++;
        }
    }
    s_ring_row[LH] = (uint16_t)n;
}

void gfx_clip(bool on) { s_clip = on; }

void pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || x < 0 || x >= LW) return;
    if (s_clip && (x < gfx_xa[y] || x >= gfx_xb[y])) return;
    gfx_row(B, y)[x] = c;
}

void hspan(const band_t *B, int y, int xa, int xb, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (s_clip) {
        xa = gfx_maxi(xa, gfx_xa[y]);
        xb = gfx_mini(xb, gfx_xb[y]);
    } else {
        xa = gfx_maxi(xa, s_ring_xa[y]);
        xb = gfx_mini(xb, s_ring_xb[y]);
    }
    if (xb > xa) memset(gfx_row(B, y) + xa, c, (size_t)(xb - xa));
}

void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int ya = gfx_maxi(B->y0, y), yb = gfx_mini(B->y1, y + h);
    for (int yy = ya; yy < yb; yy++) hspan(B, yy, x, x + w, c);
}

void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r < 0) return;
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy, hw = (int)sqrtf((float)(r * r + r - dy * dy));
        hspan(B, y, cx - hw, cx + hw + 1, c);
    }
}

void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int o = (int)sqrtf((float)gfx_maxi(0, r * r + r - dy * dy));
        int i2 = (r - 1) * (r - 1) + (r - 1) - dy * dy;
        int in = i2 >= 0 ? (int)sqrtf((float)i2) : -1;
        if (in < 0) {
            hspan(B, y, cx - o, cx + o + 1, c);
        } else {
            hspan(B, y, cx - o, cx - in, c);
            hspan(B, y, cx + in + 1, cx + o + 1, c);
        }
    }
}

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    fill_rect(B, x, y, w, h, fill);
    hspan(B, y, x, x + w, edge);
    hspan(B, y + h - 1, x, x + w, edge);
    for (int yy = gfx_maxi(B->y0, y); yy < gfx_mini(B->y1, y + h); yy++) {
        pset(B, x, yy, edge);
        pset(B, x + w - 1, yy, edge);
    }
}

void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge, const char *txt, uint8_t col)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    draw_box(B, x, y, w, h, fill, edge);
    if (txt && txt[0]) {
        int tx = x + (w - text_width(txt, 1)) / 2;
        int ty = y + (h - PIXFONT_H) / 2;
        draw_text(B, txt, tx + 1, ty + 1, P_INK, 1);
        draw_text(B, txt, tx, ty, col, 1);
    }
}

static void blit8(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, uint8_t c)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    int ra = gfx_maxi(0, B->y0 - y), rb = gfx_mini(h, B->y1 - y);
    for (int r = ra; r < rb; r++) {
        uint8_t bits = rows[r];
        for (int i = 0; i < w; i++)
            if ((bits >> (w - 1 - i)) & 1) pset(B, x + i, y + r, c);
    }
}

void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale)
{
    if (!t || y >= B->y1 || y + PIXFONT_H * scale <= B->y0) return;
    for (; *t; t++, x += PIXFONT_ADV * scale) {
        unsigned ch = (unsigned char)*t;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch <= 32 || ch >= 127) continue;
        const uint8_t *g = pixfont[ch - 32];
        if (scale == 1) {
            blit8(B, x, y, g, PIXFONT_W, PIXFONT_H, c);
            continue;
        }
        for (int r = 0; r < PIXFONT_H; r++)
            for (int i = 0; i < PIXFONT_W; i++)
                if ((g[r] >> (PIXFONT_W - 1 - i)) & 1) fill_rect(B, x + i * scale, y + r * scale, scale, scale, c);
    }
}

int text_width(const char *t, int scale)
{
    int n = t ? (int)strlen(t) : 0;
    return n ? (n * PIXFONT_ADV - 1) * scale : 0;
}

void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale)
{
    draw_label_shadow(B, t, y, c, P_INK, scale);
}

void draw_label_shadow(const band_t *B, const char *t, int y, uint8_t c, uint8_t sh, int scale)
{
    if (!t || y >= B->y1 + 1 || y + PIXFONT_H * scale + 1 <= B->y0) return;
    int x = LC - text_width(t, scale) / 2;
    draw_text(B, t, x + 1, y + 1, sh, scale);
    draw_text(B, t, x, y, c, scale);
}

void ring_draw(const band_t *B, const uint8_t *seg_col)
{
    for (int y = B->y0; y < B->y1 && y < LH; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int k = s_ring_row[y]; k < s_ring_row[y + 1]; k++) {
            uint8_t s = s_ring_seg[k];
            if (s != 0xFF && seg_col[s]) row[s_ring_x[k]] = seg_col[s];
        }
    }
}

int ring_seg(float ang)
{
    float a = ang + 3.14159265f / 2.0f;
    while (a < 0) a += 2.0f * 3.14159265f;
    while (a >= 2.0f * 3.14159265f) a -= 2.0f * 3.14159265f;
    int s = (int)(a * NSEG / (2.0f * 3.14159265f));
    return s >= NSEG ? 0 : s;
}
