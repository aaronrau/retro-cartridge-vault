// POCKET WATCH — Native 464x464 Sub-Pixel Anti-Aliased Swiss Grand Complication Chronograph Engine.
// Inspired by Patek Philippe Ref. 5270, A. Lange & Sohne Datograph, Breguet Classique & Zenith Chronomaster Open:
//   - Bezel-free 100% full-circle dial (the physical round AMOLED hardware rim IS the watch case)
//   - Sunburst & Clous-de-Paris guilloche dial with live gyroscope anisotropic metallic sheen
//   - Exact logarithmic Tachymeter (60..500) + 300-tick 1/5-second Chronograph railroad track
//   - 12 Applied diamond-cut two-facet hour indices dynamically lit by gyroscope tilt
//   - 12:00 Starry Cobalt-Enamel Moonphase (gyro parallax!) + Twin Day/Month chamfered windows
//   - 3:00 Azurage 30-Min Chronograph Counter + 4:30 Recessed Date Window
//   - 9:00 Azurage Live Running Seconds + Ocean Tide Complication
//   - 6:00 Recessed Open-Heart Escapement & Tourbillon Window (32T/26T/15T fine anti-aliased gears,
//     4 Hz gold balance wheel, breathing blued hairspring, curved bridge, ruby chaton & blued screws!)
//   - Double-Tap Exhibition Sapphire Caseback: Perlage mainplate, Cotes de Geneve 3/4 bridges,
//     8-pillar blued Column Wheel, sliding Chronograph Clutch & gravity/gyro-driven 24K Gold Rotor!
#include "render3d.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clock_astro.h"
#include "plat.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define IRAM_ATTR
#define DRAM_ATTR
#endif

#define PI_F 3.14159265358979323846f

/* Exact Swiss Dial Layout Coordinates on 464x464 (Center 232,232, Radius 231) */
#define SKY_CX   232.0f   /* Grand Panoramic Top Celestial Sun · Moon · Stars Hemisphere Arch! */
#define SKY_CY   160.0f
#define SKY_R     90.0f   /* 180px wide grand sky dome spanning y=70..156! */
#define SKY_BOT  156.0f

#define SUBR_CX  330.0f   /* Bigger 3:00 30-Minute Chronograph Counter (100px diameter!) */
#define SUBR_CY  238.0f
#define SUBR_R    50.0f

#define SUBL_CX  134.0f   /* Bigger 9:00 Running Seconds + Ocean Tide Sub-Dial (100px diameter!) */
#define SUBL_CY  238.0f
#define SUBL_R    50.0f

#define HEART_CX 232.0f   /* 6:00 Open-Heart Mechanical Escapement, Balance & Gyrotourbillon */
#define HEART_CY 338.0f
#define HEART_R   50.0f

#define DATE_CX  312.0f   /* 4:30 Translucent Chamfered Date Aperture */
#define DATE_CY  314.0f

typedef struct {
    int   dial_r, dial_g, dial_b;       /* Main dial base RGB */
    int   sheen_r, sheen_g, sheen_b;    /* Sunburst specular boost RGB */
    int   tachy_r, tachy_g, tachy_b;    /* Outer tachymeter ring base RGB */
    int   sub_r, sub_g, sub_b;          /* Recessed azurage sub-dial base RGB */
    bool  guilloche;                    /* Clous-de-Paris fine diamond texture (Savoy Ivory) */
    bool  light_dial;                   /* True for light enamel dial (dark ink markings) */
    uint16_t ink_main, ink_dim, ink_accent;
    uint16_t metal_hi, metal_mid, metal_lo;     /* Applied indices, sub-bezels & bridges */
    uint16_t hr_hi, hr_mid, hr_lo, hr_lume;     /* Central HOUR Dauphine hand (distinct warm color!) */
    uint16_t min_hi, min_mid, min_lo, min_lume; /* Central MINUTE Dauphine hand (high-contrast color!) */
    uint16_t chrono_col, chrono_hi;             /* Central CHRONO / Seconds lancet (vibrant racing accent!) */
    uint16_t win_bg, win_fg;                    /* Recessed Day / Month / Date calendar windows */
    uint16_t rotor_hi, rotor_mid, rotor_lo;     /* Caseback automatic winding rotor metal */
    uint16_t bridge_hi, bridge_mid, bridge_lo;  /* Open-heart & caseback Geneva bridges */
} watch_pal_t;

static const watch_pal_t PALS[FINISH_COUNT] = {
    /* 0: GENEVA BLUE (Royal Sapphire Blue & 18K Warm Gold Grand Complication Chronograph!) */
    {
        .dial_r = 12, .dial_g = 28, .dial_b = 68,
        .sheen_r = 32, .sheen_g = 62, .sheen_b = 120,
        .tachy_r = 7, .tachy_g = 17, .tachy_b = 42,
        .sub_r = 9, .sub_g = 21, .sub_b = 50,
        .guilloche = false, .light_dial = false,
        .ink_main   = 0xF75B, /* Champagne-white */
        .ink_dim    = 0x9D34, /* Crisp silver-sapphire */
        .ink_accent = 0xFE6A, /* Rich 18K warm gold */
        .metal_hi   = 0xFF54, /* Bright 18K warm gold */
        .metal_mid  = 0xDD48, /* Satin 18K warm gold */
        .metal_lo   = 0x6A22, /* Deep burnished gold */
        .hr_hi      = 0xFF53, /* Rich 18K Warm Gold HOUR hand */
        .hr_mid     = 0xE527,
        .hr_lo      = 0x7A42,
        .hr_lume    = 0xFFBC, /* Warm pearl Super-LumiNova */
        .min_hi     = 0xFFFF, /* Brilliant Rhodium-Platinum Ice-White MINUTE hand */
        .min_mid    = 0xD71F,
        .min_lo     = 0x5B92,
        .min_lume   = 0xDFFf, /* Cool ice-aqua Super-LumiNova */
        .chrono_col = 0xF9C6, /* High-contrast Swiss Racing Crimson CHRONO / SECONDS needle! */
        .chrono_hi  = 0xFE37,
        .win_bg     = 0x0883,
        .win_fg     = 0xFF79,
        .rotor_hi   = 0xFF31,
        .rotor_mid  = 0xDD49,
        .rotor_lo   = 0x7A43,
        .bridge_hi  = 0xE73D, /* German silver / rhodium */
        .bridge_mid = 0xAD77,
        .bridge_lo  = 0x5AEB,
    },
    /* 1: SAVOY IVORY (Breguet Classique: Thermal-Blued Hour, 24K Gold Minute, Crimson Chrono!) */
    {
        .dial_r = 232, .dial_g = 222, .dial_b = 200,
        .sheen_r = 20, .sheen_g = 18, .sheen_b = 14,
        .tachy_r = 214, .tachy_g = 204, .tachy_b = 182,
        .sub_r = 218, .sub_g = 208, .sub_b = 186,
        .guilloche = true, .light_dial = true,
        .ink_main   = 0x18E5, /* Deep watchmaker black-navy ink */
        .ink_dim    = 0x5AE9, /* Warm slate ink */
        .ink_accent = 0xB184, /* Classic Breguet burgundy */
        .metal_hi   = 0xFED0, /* 24K Gold applied indices & frames */
        .metal_mid  = 0xCC87,
        .metal_lo   = 0x6AA2,
        .hr_hi      = 0x4C9F, /* 290C Thermal-Blued Steel HOUR hand */
        .hr_mid     = 0x1A76,
        .hr_lo      = 0x08EA,
        .hr_lume    = 0xCEFF, /* Crisp sky-silver spine */
        .min_hi     = 0xFF31, /* Gleaming 24K Gold MINUTE hand (contrasts sharply vs blued hour!) */
        .min_mid    = 0xCC64,
        .min_lo     = 0x59C1,
        .min_lume   = 0xFFFC, /* Pure ivory lume */
        .chrono_col = 0xD925, /* Deep vibrant Breguet crimson lancet */
        .chrono_hi  = 0xFBAE,
        .win_bg     = 0xF77C,
        .win_fg     = 0x10A4,
        .rotor_hi   = 0xFF31,
        .rotor_mid  = 0xD528,
        .rotor_lo   = 0x7A42,
        .bridge_hi  = 0xEF7E,
        .bridge_mid = 0xB5B8,
        .bridge_lo  = 0x632C,
    },
    /* 2: GLASHUTTE (A. Lange & Sohne Datograph: Rose-Gold Hour, Mirror Platinum Minute, Crimson Chrono!) */
    {
        .dial_r = 34, .dial_g = 40, .dial_b = 50,
        .sheen_r = 38, .sheen_g = 44, .sheen_b = 54,
        .tachy_r = 20, .tachy_g = 24, .tachy_b = 32,
        .sub_r = 21, .sub_g = 25, .sub_b = 33,
        .guilloche = false, .light_dial = false,
        .ink_main   = 0xEF7E,
        .ink_dim    = 0x8C73,
        .ink_accent = 0xE9E7, /* Datograph crimson */
        .metal_hi   = 0xF7DF, /* Mirror rhodium/platinum */
        .metal_mid  = 0xB5D9,
        .metal_lo   = 0x52CB,
        .hr_hi      = 0xFEF5, /* 18K Warm Rose-Gold HOUR hand */
        .hr_mid     = 0xDC6A,
        .hr_lo      = 0x69C3,
        .hr_lume    = 0xFFDD,
        .min_hi     = 0xFFFF, /* Mirror Platinum-White MINUTE hand */
        .min_mid    = 0xCE9C,
        .min_lo     = 0x52CB,
        .min_lume   = 0xE7FF,
        .chrono_col = 0xF9A6, /* Vibrant Datograph crimson needle */
        .chrono_hi  = 0xFC92,
        .win_bg     = 0x1083,
        .win_fg     = 0xFFFF,
        .rotor_hi   = 0xF7DF,
        .rotor_mid  = 0xB5D9,
        .rotor_lo   = 0x5AEB,
        .bridge_hi  = 0xE71B, /* Warm untreated German Silver */
        .bridge_mid = 0xAD54,
        .bridge_lo  = 0x5ACA,
    },
    /* 3: NOIR CHRONO (Omega Speedmaster / Hublot Unico: Gold Hour, Ice-White Minute, Vermilion Chrono!) */
    {
        .dial_r = 12, .dial_g = 14, .dial_b = 19,
        .sheen_r = 24, .sheen_g = 28, .sheen_b = 36,
        .tachy_r = 7, .tachy_g = 8, .tachy_b = 12,
        .sub_r = 8, .sub_g = 10, .sub_b = 14,
        .guilloche = false, .light_dial = false,
        .ink_main   = 0xEF7D,
        .ink_dim    = 0x7BF1,
        .ink_accent = 0xF1C7,
        .metal_hi   = 0xFFFF, /* Mirror white gold */
        .metal_mid  = 0xBDF9,
        .metal_lo   = 0x52AA,
        .hr_hi      = 0xFF32, /* Warm Champagne-Gold HOUR hand */
        .hr_mid     = 0xDCE6,
        .hr_lo      = 0x6A22,
        .hr_lume    = 0xFFDA,
        .min_hi     = 0xFFFF, /* Ice-White Rhodium MINUTE hand */
        .min_mid    = 0xCEFC,
        .min_lo     = 0x532F,
        .min_lume   = 0xD7FF,
        .chrono_col = 0xFA44, /* Electric Racing Vermilion Orange-Red needle */
        .chrono_hi  = 0xFE34,
        .win_bg     = 0x0841,
        .win_fg     = 0xFFFF,
        .rotor_hi   = 0xFF31,
        .rotor_mid  = 0xD528,
        .rotor_lo   = 0x7A42,
        .bridge_hi  = 0x9CF5, /* Dark ruthenium Geneva bridges */
        .bridge_mid = 0x632D,
        .bridge_lo  = 0x2966,
    },
};

/* Pre-baked 464x464 master plates + 112x112 Smoked-Sapphire Transparent Sub-Dial sprites in 8 MB Octal PSRAM! */
#define SUB_SZ 112
static uint16_t *s_dial_bg;
static uint16_t *s_back_bg;
static uint16_t *s_sub_rgb[2]; /* 0 = 3:00 30-Min Chrono crystal, 1 = 9:00 Seconds+Tide crystal */
static uint8_t  *s_sub_alp[2]; /* Per-pixel alpha: translucent smoked glass (74-96) + crisp ink/bezel (248-255)! */
static int       s_baked_fin = -1;

/* Current frame pose & precomputed gyro light parameters */
static r3d_watch_pose_t s_p;
static watch_pal_t      s_pal;
static float            s_light_ang;    /* Dynamic studio light angle reacting to QMI8658 gyro */
static float            s_lx, s_ly;     /* Unit light direction */
static float            s_sh_x, s_sh_y; /* Hand drop-shadow offset shifting with gyro tilt */

static inline int   clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float smoothstep(float e0, float e1, float x)
{
    float t = clampf((x - e0) / (e1 - e0 + 1e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline uint16_t lerp565(uint16_t c0, uint16_t c1, float t)
{
    int a = (int)clampf(t * 255.0f, 0.0f, 255.0f);
    return r3d_blend565(c0, c1, (uint8_t)a);
}

static inline uint16_t mul_rgb565(uint16_t c, float k)
{
    int r = (int)((((c >> 11) & 31) << 3) * k);
    int g = (int)((((c >> 5)  & 63) << 2) * k);
    int b = (int)(((c & 31) << 3) * k);
    return r3d_rgb565(r, g, b);
}

/* =========================================================================
 * MICRO-HOROLOGY 4x6 PAD-PRINTED DIAL FONT (Tachymeter, Sub-Dials, Calendars)
 * ========================================================================= */

typedef struct { uint8_t rows[6]; } glyph6_t; /* 4-bit wide (bits 3..0) x 6 rows */

static const glyph6_t *get_glyph6(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    static const glyph6_t G_SP  = {{0,0,0,0,0,0}};
    static const glyph6_t G_DOT = {{0,0,0,0,0x4,0x4}};
    static const glyph6_t G_MID = {{0,0,0x6,0x6,0,0}};
    static const glyph6_t G_COL = {{0,0x4,0,0,0x4,0}};
    static const glyph6_t G_PCT = {{0x9,0x1,0x2,0x4,0x8,0x9}};
    static const glyph6_t G_PLS = {{0,0x4,0xE,0x4,0,0}};
    static const glyph6_t G_NUM[10] = {
        {{0x6,0x9,0x9,0x9,0x9,0x6}}, /* 0 */
        {{0x2,0x6,0x2,0x2,0x2,0x7}}, /* 1 */
        {{0x6,0x9,0x2,0x4,0x8,0xF}}, /* 2 */
        {{0xE,0x1,0x6,0x1,0x1,0xE}}, /* 3 */
        {{0x9,0x9,0xF,0x1,0x1,0x1}}, /* 4 */
        {{0xF,0x8,0xE,0x1,0x1,0xE}}, /* 5 */
        {{0x6,0x8,0xE,0x9,0x9,0x6}}, /* 6 */
        {{0xF,0x1,0x2,0x4,0x4,0x4}}, /* 7 */
        {{0x6,0x9,0x6,0x9,0x9,0x6}}, /* 8 */
        {{0x6,0x9,0x7,0x1,0x2,0xC}}, /* 9 */
    };
    static const glyph6_t G_ALP[26] = {
        {{0x6,0x9,0x9,0xF,0x9,0x9}}, /* A */
        {{0xE,0x9,0xE,0x9,0x9,0xE}}, /* B */
        {{0x7,0x8,0x8,0x8,0x8,0x7}}, /* C */
        {{0xE,0x9,0x9,0x9,0x9,0xE}}, /* D */
        {{0xF,0x8,0xE,0x8,0x8,0xF}}, /* E */
        {{0xF,0x8,0xE,0x8,0x8,0x8}}, /* F */
        {{0x7,0x8,0xB,0x9,0x9,0x6}}, /* G */
        {{0x9,0x9,0xF,0x9,0x9,0x9}}, /* H */
        {{0x7,0x2,0x2,0x2,0x2,0x7}}, /* I */
        {{0x1,0x1,0x1,0x9,0x9,0x6}}, /* J */
        {{0x9,0xA,0xC,0xA,0x9,0x9}}, /* K */
        {{0x8,0x8,0x8,0x8,0x8,0xF}}, /* L */
        {{0x9,0xF,0xF,0x9,0x9,0x9}}, /* M */
        {{0x9,0xD,0xF,0xB,0x9,0x9}}, /* N */
        {{0x6,0x9,0x9,0x9,0x9,0x6}}, /* O */
        {{0xE,0x9,0xE,0x8,0x8,0x8}}, /* P */
        {{0x6,0x9,0x9,0x9,0xB,0x7}}, /* Q */
        {{0xE,0x9,0xE,0xA,0x9,0x9}}, /* R */
        {{0x7,0x8,0x6,0x1,0x1,0xE}}, /* S */
        {{0xF,0x4,0x4,0x4,0x4,0x4}}, /* T */
        {{0x9,0x9,0x9,0x9,0x9,0x6}}, /* U */
        {{0x9,0x9,0x9,0x9,0x6,0x6}}, /* V */
        {{0x9,0x9,0x9,0xF,0xF,0x9}}, /* W */
        {{0x9,0x9,0x6,0x6,0x9,0x9}}, /* X */
        {{0x9,0x9,0x6,0x2,0x2,0x2}}, /* Y */
        {{0xF,0x1,0x2,0x4,0x8,0xF}}, /* Z */
    };
    if (ch >= '0' && ch <= '9') return &G_NUM[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return &G_ALP[ch - 'A'];
    if (ch == '.') return &G_DOT;
    if (ch == '*') return &G_MID;
    if (ch == ':') return &G_COL;
    if (ch == '%') return &G_PCT;
    if (ch == '+') return &G_PLS;
    return &G_SP;
}

static void draw_micro_text_buf(uint16_t *fb, int y0_b, int y1_b, int cx, int cy,
                                const char *s, int sp, uint16_t col, uint8_t alpha)
{
    int len = (int)strlen(s);
    if (len <= 0) return;
    int tw = len * (4 + sp) - sp;
    int x0 = cx - tw / 2;
    int y0 = cy - 3;
    if (y0 + 6 <= y0_b || y0 >= y1_b) return;
    for (int i = 0; i < len; i++) {
        const glyph6_t *g = get_glyph6(s[i]);
        int bx = x0 + i * (4 + sp);
        for (int r = 0; r < 6; r++) {
            int y = y0 + r;
            if (y < y0_b || y >= y1_b) continue;
            uint8_t bits = g->rows[r];
            if (!bits) continue;
            uint16_t *row = fb + (y - y0_b) * LW;
            int xa = pw_xa[y], xb = pw_xb[y];
            for (int c = 0; c < 4; c++) {
                if (bits & (8u >> c)) {
                    int x = bx + c;
                    if (x >= xa && x < xb) row[x] = r3d_blend565(row[x], col, alpha);
                }
            }
        }
    }
}

/* =========================================================================
 * SUB-PIXEL ANTI-ALIASED HOROLOGY GEOMETRY PRIMITIVES (ZERO JAGGED EDGES!)
 * ========================================================================= */

static void IRAM_ATTR draw_line_buf(uint16_t *fb, int y0_b, int y1_b,
                                    float x0, float y0, float x1, float y1,
                                    float half_w, uint16_t col, uint8_t alpha)
{
    float pad = half_w + 1.2f;
    float miny = fminf(y0, y1) - pad, maxy = fmaxf(y0, y1) + pad;
    int iy0 = clampi((int)floorf(miny), y0_b, y1_b);
    int iy1 = clampi((int)ceilf(maxy),  y0_b, y1_b);
    if (iy0 >= iy1) return;

    float minx = fminf(x0, x1) - pad, maxx = fmaxf(x0, x1) + pad;
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float inv_l2 = len2 > 1e-6f ? (1.0f / len2) : 0.0f;
    float r_in  = fmaxf(0.0f, half_w - 0.55f);
    float r_out = half_w + 0.65f;
    float r_out2 = r_out * r_out;
    float r_in2  = r_in * r_in;
    float inv_span = 1.0f / (r_out - r_in);
    float abs_dy = fabsf(dy);
    float inv_dy = abs_dy > 1.0f ? (1.0f / dy) : 0.0f;
    float x_pad  = abs_dy > 1.0f ? (pad * sqrtf(len2) / abs_dy + 1.0f) : 0.0f;

    for (int y = iy0; y < iy1; y++) {
        float fy = (float)y + 0.5f;
        float rminx = minx, rmaxx = maxx;
        if (abs_dy > 1.0f) {
            float ty = clampf((fy - y0) * inv_dy, 0.0f, 1.0f);
            float xc = x0 + dx * ty;
            if (xc - x_pad > rminx) rminx = xc - x_pad;
            if (xc + x_pad < rmaxx) rmaxx = xc + x_pad;
        }
        int ix0 = clampi((int)floorf(rminx), pw_xa[y], pw_xb[y]);
        int ix1 = clampi((int)ceilf(rmaxx),  pw_xa[y], pw_xb[y]);
        if (ix0 >= ix1) continue;
        float py = fy - y0;
        uint16_t *row = fb + (y - y0_b) * LW;
        for (int x = ix0; x < ix1; x++) {
            float px = (float)x + 0.5f - x0;
            float t = clampf((px * dx + py * dy) * inv_l2, 0.0f, 1.0f);
            float ex = px - dx * t, ey = py - dy * t;
            float d2 = ex * ex + ey * ey;
            if (d2 >= r_out2) continue;
            float cov = d2 <= r_in2 ? 1.0f : (r_out - sqrtf(d2)) * inv_span;
            if (cov > 0.02f) row[x] = r3d_blend565(row[x], col, (uint8_t)(alpha * cov));
        }
    }
}

/* Sub-pixel AA convex 4-point polygon (diamond-cut hand facet or applied baton bevel!) */
static void IRAM_ATTR draw_quad_aa(const band_t *B, const float px[4], const float py[4],
                                   uint16_t col, uint8_t alpha)
{
    float miny = py[0], maxy = py[0], minx = px[0], maxx = px[0];
    for (int i = 1; i < 4; i++) {
        if (py[i] < miny) miny = py[i];
        if (py[i] > maxy) maxy = py[i];
        if (px[i] < minx) minx = px[i];
        if (px[i] > maxx) maxx = px[i];
    }
    int iy0 = clampi((int)floorf(miny - 1.0f), B->y0, B->y1);
    int iy1 = clampi((int)ceilf(maxy + 1.0f),  B->y0, B->y1);
    if (iy0 >= iy1) return;

    /* Normalize outward edge normals (auto-detect winding so both CW & CCW work cleanly!) */
    float area = (px[1] - px[0]) * (py[2] - py[0]) - (py[1] - py[0]) * (px[2] - px[0]);
    float sgn = (area >= 0.0f) ? 1.0f : -1.0f;
    float nx[4], ny[4], nd[4];
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        float ex = px[j] - px[i], ey = py[j] - py[i];
        float l = sqrtf(ex * ex + ey * ey);
        if (l < 1e-5f) { nx[i] = ny[i] = 0.0f; nd[i] = -10.0f; }
        else {
            nx[i] =  ey * sgn / l;
            ny[i] = -ex * sgn / l;
            nd[i] = -(nx[i] * px[i] + ny[i] * py[i]);
        }
    }

    float inv_nx[4];
    for (int i = 0; i < 4; i++) inv_nx[i] = (fabsf(nx[i]) > 1e-4f) ? (1.0f / nx[i]) : 0.0f;

    for (int y = iy0; y < iy1; y++) {
        float fy = (float)y + 0.5f;
        /* Exact tight horizontal X-interval from all 4 convex half-planes (22x faster on diagonal hands!) */
        float rminx = minx - 1.0f, rmaxx = maxx + 1.0f;
        bool visible = true;
        for (int i = 0; i < 4; i++) {
            float rhs = 0.65f - ny[i] * fy - nd[i];
            if (nx[i] > 1e-4f) {
                float xb = rhs * inv_nx[i];
                if (xb < rmaxx) rmaxx = xb;
            } else if (nx[i] < -1e-4f) {
                float xa = rhs * inv_nx[i];
                if (xa > rminx) rminx = xa;
            } else if (rhs <= 0.0f) {
                visible = false;
                break;
            }
        }
        if (!visible || rminx >= rmaxx) continue;
        int ix0 = clampi((int)floorf(rminx), pw_xa[y], pw_xb[y]);
        int ix1 = clampi((int)ceilf(rmaxx),  pw_xa[y], pw_xb[y]);
        if (ix0 >= ix1) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = ix0; x < ix1; x++) {
            float fx = (float)x + 0.5f;
            float d = nx[0] * fx + ny[0] * fy + nd[0];
            float d1 = nx[1] * fx + ny[1] * fy + nd[1]; if (d1 > d) d = d1;
            float d2 = nx[2] * fx + ny[2] * fy + nd[2]; if (d2 > d) d = d2;
            float d3 = nx[3] * fx + ny[3] * fy + nd[3]; if (d3 > d) d = d3;
            if (d >= 0.65f) continue;
            float cov = d <= -0.55f ? 1.0f : (0.65f - d) * (1.0f / 1.20f);
            row[x] = r3d_blend565(row[x], col, (uint8_t)(alpha * cov));
        }
    }
}

/* Photorealistic 3D Stepped Chamfer Metallic Ring with directional specular shading */
static void draw_bevel_ring_buf(uint16_t *fb, int y0_b, int y1_b, float cx, float cy,
                                float r_in, float r_out, uint16_t c_hi, uint16_t c_mid, uint16_t c_lo,
                                float lx, float ly)
{
    float ro = r_out + 1.0f, ri = fmaxf(0.0f, r_in - 1.0f);
    int y0 = clampi((int)floorf(cy - ro), y0_b, y1_b);
    int y1 = clampi((int)ceilf(cy + ro),  y0_b, y1_b);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri;
    float r_mid = 0.5f * (r_in + r_out);
    float hw = fmaxf(0.5f, 0.5f * (r_out - r_in));

    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        float span = ro2 - dy2;
        if (span <= 0.0f) continue;
        float dx_m = sqrtf(span);
        int x0 = clampi((int)floorf(cx - dx_m), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  pw_xa[y], pw_xb[y]);
        int h0 = 0, h1 = -1;
        if (ri2 - dy2 > 2.0f) {
            float dxi = sqrtf(ri2 - dy2);
            h0 = (int)ceilf(cx - dxi);
            h1 = (int)floorf(cx + dxi);
        }
        uint16_t *row = fb + (y - y0_b) * LW;
        for (int x = x0; x < x1; x++) {
            if (x >= h0 && x <= h1) { x = h1; continue; }
            float dx = (float)x + 0.5f - cx;
            float d2 = dx * dx + dy2;
            if (d2 < ri2 || d2 > ro2) continue;
            float r = sqrtf(d2);
            float cov = clampf((hw + 0.65f - fabsf(r - r_mid)) * 1.15f, 0.0f, 1.0f);
            if (cov < 0.02f) continue;

            /* Dome slope across bezel ring + directional light catchlight */
            float slope = clampf((r - r_mid) / hw, -1.0f, 1.0f);
            float invr = 1.0f / (r + 1e-4f);
            float ndl = (dx * invr * lx + dy * invr * ly) * slope * 0.78f + (1.0f - fabsf(slope)) * 0.45f;
            float sh  = clampf(0.50f + ndl, 0.0f, 1.0f);
            uint16_t c = sh >= 0.5f ? lerp565(c_mid, c_hi, (sh - 0.5f) * 2.0f)
                                    : lerp565(c_lo, c_mid, sh * 2.0f);
            row[x] = r3d_blend565(row[x], c, (uint8_t)(250.0f * cov));
        }
    }
}

/* Photorealistic Pigeon-Blood Synthetic Ruby Jewel inside a recessed 24K Gold Chaton */
static void IRAM_ATTR draw_ruby_chaton_buf(uint16_t *fb, int y0_b, int y1_b, float cx, float cy,
                                           float r_gem, float r_gold, float lx, float ly)
{
    float ro = r_gold + 1.0f;
    int y0 = clampi((int)floorf(cy - ro), y0_b, y1_b);
    int y1 = clampi((int)ceilf(cy + ro),  y0_b, y1_b);
    if (y0 >= y1) return;
    float ro2 = ro * ro;
    uint16_t g_hi = r3d_rgb565(255, 232, 148), g_mid = r3d_rgb565(204, 152, 54), g_lo = r3d_rgb565(104, 70, 20);
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        if (dy2 > ro2) continue;
        float dx_m = sqrtf(ro2 - dy2);
        int x0 = clampi((int)floorf(cx - dx_m), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  pw_xa[y], pw_xb[y]);
        uint16_t *row = fb + (y - y0_b) * LW;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float r = sqrtf(dx * dx + dy2);
            if (r > ro) continue;
            float cov = clampf(ro - r, 0.0f, 1.0f);
            uint16_t c;
            if (r <= r_gem) {
                /* Pigeon-blood ruby with caustic subsurface glow & crisp white pinpoint catchlight! */
                float u = dx / r_gem, v = dy / r_gem;
                float glow = clampf(0.45f - (u * lx + v * ly) * 0.55f, 0.0f, 1.0f);
                float spec = expf(-((u - lx * 0.42f) * (u - lx * 0.42f) + (v - ly * 0.42f) * (v - ly * 0.42f)) * 18.0f);
                float hole = smoothstep(0.28f, 0.14f, r / r_gem);
                int rr = clampi((int)(110 + 135 * glow + 185 * spec - 55 * hole), 0, 255);
                int gg = clampi((int)(10  + 28  * glow + 195 * spec), 0, 255);
                int bb = clampi((int)(34  + 48  * glow + 210 * spec), 0, 255);
                c = r3d_rgb565(rr, gg, bb);
            } else {
                float u = dx / r, v = dy / r;
                float sh = clampf(0.55f + (u * lx + v * ly) * 0.55f, 0.0f, 1.0f);
                c = sh >= 0.5f ? lerp565(g_mid, g_hi, (sh - 0.5f) * 2.0f)
                               : lerp565(g_lo, g_mid, sh * 2.0f);
            }
            row[x] = r3d_blend565(row[x], c, (uint8_t)(252.0f * cov));
        }
    }
}

/* Photorealistic 290C Thermal-Blued Steel Slotted Watchmaker Screw */
static void IRAM_ATTR draw_blued_screw_buf(uint16_t *fb, int y0_b, int y1_b, float cx, float cy,
                                           float rad, float slot_ang, float lx, float ly)
{
    float ro = rad + 1.0f;
    int y0 = clampi((int)floorf(cy - ro), y0_b, y1_b);
    int y1 = clampi((int)ceilf(cy + ro),  y0_b, y1_b);
    if (y0 >= y1) return;
    float ro2 = ro * ro;
    float cs = cosf(slot_ang), sn = sinf(slot_ang);
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        if (dy2 > ro2) continue;
        float dx_m = sqrtf(ro2 - dy2);
        int x0 = clampi((int)floorf(cx - dx_m), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  pw_xa[y], pw_xb[y]);
        uint16_t *row = fb + (y - y0_b) * LW;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float r = sqrtf(dx * dx + dy2);
            if (r > ro) continue;
            float cov = clampf(ro - r, 0.0f, 1.0f);
            float slot_d = fabsf(-dx * sn + dy * cs);
            uint16_t c;
            if (slot_d < rad * 0.19f && r < rad * 0.88f) {
                c = r3d_rgb565(8, 16, 36);
            } else {
                float u = dx / rad, v = dy / rad;
                float ndl = clampf(0.45f + (u * lx + v * ly) * 0.65f, 0.0f, 1.0f);
                float s1 = clampf(0.65f + (u * lx + v * ly) * 0.55f, 0.0f, 1.0f);
                float s2 = s1 * s1, s4 = s2 * s2, sp = s4 * s4;
                c = r3d_rgb565((int)(16 + 44 * ndl + 150 * sp),
                               (int)(46 + 98 * ndl + 170 * sp),
                               (int)(122 + 120 * ndl + 95 * sp));
            }
            row[x] = r3d_blend565(row[x], c, (uint8_t)(250.0f * cov));
        }
    }
}

static inline float IRAM_ATTR fast_atan2f(float y, float x)
{
    float ay = fabsf(y) + 1e-7f;
    float r, angle;
    if (x >= 0.0f) {
        r = (x - ay) / (x + ay);
        angle = (PI_F * 0.25f) - (0.9817f - 0.1963f * r * r) * r;
    } else {
        r = (x + ay) / (ay - x);
        angle = (PI_F * 0.75f) - (0.9817f - 0.1963f * r * r) * r;
    }
    return y < 0.0f ? -angle : angle;
}

/* ANALYTICAL SUB-PIXEL ANTI-ALIASED FINE-TOOTHED SWISS MECHANICAL GEAR (24-44 TEETH, ZERO POLYGONS!) */
static void IRAM_ATTR draw_fine_gear_aa(const band_t *B, float cx, float cy,
                                        float r_hub, float r_in, float r_root, float r_tip,
                                        int n_teeth, int spokes, bool club_escape, float ang,
                                        uint16_t c_hi, uint16_t c_mid, uint16_t c_lo,
                                        float clip_cx, float clip_cy, float clip_r)
{
    float ro = r_tip + 1.2f;
    float miny = fmaxf(cy - ro, clip_cy - clip_r);
    float maxy = fminf(cy + ro, clip_cy + clip_r);
    int y0 = clampi((int)floorf(miny), B->y0, B->y1);
    int y1 = clampi((int)ceilf(maxy),  B->y0, B->y1);
    if (y0 >= y1) return;

    float clip_r2 = clip_r * clip_r;
    float ro2 = ro * ro;
    float r_in_s = fmaxf(0.0f, r_in - 0.85f);
    float r_in_s2 = r_in_s * r_in_s;
    float r_in_solid2 = (r_in + 0.65f) * (r_in + 0.65f);
    float r_root_solid2 = (r_root - 0.65f) * (r_root - 0.65f);
    float tooth_h = r_tip - r_root;
    float teeth_scale = (float)n_teeth * (1.0f / (2.0f * PI_F));
    float sp_hw = (r_in > 18.0f) ? 2.1f : 1.6f;

    /* 1. Draw slender radial spokes & solid center hub via exact X-clipped primitives (skips 100% of empty hole!) */
    if (spokes > 0) {
        for (int s = 0; s < spokes; s++) {
            float a = ang + ((float)s / (float)spokes) * 2.0f * PI_F;
            float ux = cosf(a), uy = sinf(a);
            float ndl = (ux * s_lx + uy * s_ly) * 0.32f;
            uint16_t sc = ndl >= 0.0f ? lerp565(c_mid, c_hi, ndl * 1.8f) : lerp565(c_mid, c_lo, -ndl * 1.8f);
            float x0 = cx + ux * (r_hub * 0.6f), y0 = cy + uy * (r_hub * 0.6f);
            float x1 = cx + ux * (r_in + 1.0f),  y1 = cy + uy * (r_in + 1.0f);
            /* Clip endpoints softly to aperture radius if gear overhangs cavity edge */
            if ((x1 - clip_cx) * (x1 - clip_cx) + (y1 - clip_cy) * (y1 - clip_cy) > clip_r2) {
                float lx_s = x1 - x0, ly_s = y1 - y0;
                float t_lo = 0.0f, t_hi = 1.0f;
                for (int k = 0; k < 5; k++) {
                    float tm = 0.5f * (t_lo + t_hi);
                    float mx = x0 + lx_s * tm - clip_cx, my = y0 + ly_s * tm - clip_cy;
                    if (mx * mx + my * my <= clip_r2) t_lo = tm; else t_hi = tm;
                }
                x1 = x0 + lx_s * t_lo; y1 = y0 + ly_s * t_lo;
            }
            if ((x0 - clip_cx) * (x0 - clip_cx) + (y0 - clip_cy) * (y0 - clip_cy) <= clip_r2) {
                draw_line_buf(B->px, B->y0, B->y1, x0, y0, x1, y1, sp_hw, sc, 246);
            }
        }
    }
    if ((cx - clip_cx) * (cx - clip_cx) + (cy - clip_cy) * (cy - clip_cy) < (clip_r - r_hub) * (clip_r - r_hub)) {
        r3d_fill_circle_aa(B, cx, cy, r_hub, c_hi, 250);
        r3d_stroke_circle_aa(B, cx, cy, r_hub * 0.88f, 1.0f, c_lo, 190);
    }

    /* 2. Fast Hole-Skipping Annulus Pass for Solid Rim + Analytical Sub-Pixel Involute/Club Teeth! */
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        float span = ro2 - dy2;
        if (span <= 0.0f) continue;
        float cdy = (float)y + 0.5f - clip_cy;
        float cspan = clip_r2 - cdy * cdy;
        if (cspan <= 0.0f) continue;

        float dx_g = sqrtf(span), dx_c = sqrtf(cspan);
        int x0 = clampi((int)floorf(fmaxf(cx - dx_g, clip_cx - dx_c)), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(fminf(cx + dx_g, clip_cx + dx_c)),  pw_xa[y], pw_xb[y]);
        if (x0 >= x1) continue;

        int hole0 = 0, hole1 = -1;
        float hspan = r_in_s2 - dy2;
        if (hspan > 1.0f) {
            float dx_h = sqrtf(hspan);
            hole0 = (int)ceilf(cx - dx_h);
            hole1 = (int)floorf(cx + dx_h);
        }

        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x++) {
            if (x >= hole0 && x <= hole1) { x = hole1; continue; }
            float dx = (float)x + 0.5f - cx;
            float r2 = dx * dx + dy2;
            if (r2 > ro2 || r2 < r_in_s2) continue;

            float cov;
            float r;
            if (r2 >= r_in_solid2 && r2 <= r_root_solid2) {
                /* Solid metallic gear rim — ZERO sqrtf & ZERO atan2! */
                cov = 1.0f;
                r = 0.5f * (r_in + r_root);
            } else {
                r = sqrtf(r2);
                if (r < r_root - 0.65f) {
                    cov = clampf(r - (r_in - 0.55f), 0.0f, 1.0f);
                } else {
                    float th = fast_atan2f(dy, dx) - ang;
                    float tp = th * teeth_scale;
                    tp -= floorf(tp);
                    float prof;
                    if (!club_escape) {
                        if (tp < 0.22f)      prof = tp * (1.0f / 0.22f);
                        else if (tp < 0.52f) prof = 1.0f;
                        else if (tp < 0.74f) prof = (0.74f - tp) * (1.0f / 0.22f);
                        else                 prof = 0.0f;
                    } else {
                        if (tp < 0.52f) {
                            float u = tp * (1.0f / 0.52f);
                            prof = u * sqrtf(u);
                        } else if (tp < 0.66f) prof = 1.0f;
                        else                   prof = fmaxf(0.0f, 1.0f - (tp - 0.66f) * 9.0f);
                    }
                    float r_edge = r_root + tooth_h * prof;
                    float c_out = clampf(r_edge + 0.55f - r, 0.0f, 1.0f);
                    float c_in  = clampf(r - (r_in - 0.55f), 0.0f, 1.0f);
                    cov = fminf(c_out, c_in);
                }
            }
            if (cov < 0.02f) continue;

            float invr = 1.0f / (r + 1e-3f);
            float ndl = (dx * invr * s_lx + dy * invr * s_ly) * 0.45f;
            float sh = clampf(0.54f + ndl, 0.0f, 1.0f);
            uint16_t c = sh >= 0.5f ? lerp565(c_mid, c_hi, (sh - 0.5f) * 2.0f)
                                    : lerp565(c_lo, c_mid, sh * 2.0f);
            row[x] = r3d_blend565(row[x], c, (uint8_t)(248.0f * cov));
        }
    }
}

/* =========================================================================
 * MASTER 464x464 STATIC DIAL & EXHIBITION CASEBACK PLATE BAKERS (PSRAM)
 * ========================================================================= */

static void bake_dial_plate(uint8_t finish)
{
    if (!s_dial_bg) return;
    const watch_pal_t *P = &PALS[finish % FINISH_COUNT];
    const float lx = -0.60f, ly = -0.80f;

    /* 1. Full-Circle Sunburst / Clous-de-Paris Base + Tachymeter + Recessed Azurage Sub-Dial Bowls */
    for (int y = 0; y < LH; y++) {
        uint16_t *row = s_dial_bg + y * LW;
        int xa = pw_xa[y], xb = pw_xb[y];
        float dy = (float)y + 0.5f - (float)VIEW_CY;
        float dy2 = dy * dy;
        for (int x = 0; x < xa; x++) row[x] = 0;
        for (int x = xb; x < LW; x++) row[x] = 0;

        for (int x = xa; x < xb; x++) {
            float dx = (float)x + 0.5f - (float)VIEW_CX;
            float r2 = dx * dx + dy2;
            float r  = sqrtf(r2);

            int cr, cg, cb;
            if (r > 203.0f) {
                /* Outer sloped Tachymeter Ring (r=203..231) + subtle physical bezel seam vignette! */
                float vig = smoothstep(231.5f, 224.0f, r);
                float ang = atan2f(dy, dx);
                float sat = 0.5f + 0.5f * cosf(2.0f * (ang + 0.7f));
                cr = (int)((P->tachy_r + sat * (P->light_dial ? 10 : 12)) * (0.62f + 0.38f * vig));
                cg = (int)((P->tachy_g + sat * (P->light_dial ? 10 : 14)) * (0.62f + 0.38f * vig));
                cb = (int)((P->tachy_b + sat * (P->light_dial ? 8  : 18)) * (0.62f + 0.38f * vig));
            } else if (r < 165.0f) {
                /* Continuous Recessed Openworked Skeleton Movement Chamber (r < 165) BEHIND transparent crystal dials!
                 * Deep engine-turned Perlage mainplate + subtle sculpted anthracite/rhodium caliber bridge ribs! */
                float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
                float px = fmodf(fx + 256.0f, 16.0f) - 8.0f;
                float py = fmodf(fy + 256.0f, 16.0f) - 8.0f;
                float perl = 0.5f + 0.5f * sinf(hypotf(px, py) * 1.95f);
                /* Subtle curved structural caliber bridges linking 10:30, 1:30 & Center inside the dark floor */
                float b_top = fabsf(fy - (176.0f - 0.0022f * dx * dx)) - 5.5f;
                float b_bar = fabsf((dx * 0.72f + (fy - 232.0f) * 0.69f) + 64.0f) - 4.5f;
                float b_col = fabsf((-dx * 0.72f + (fy - 232.0f) * 0.69f) + 64.0f) - 4.5f;
                float d_rib = fminf(b_top, fminf(b_bar, b_col));
                float rim_v = smoothstep(165.0f, 152.0f, r);
                if (d_rib < 0.0f && r > 44.0f) {
                    float wave = 0.5f + 0.5f * sinf((fx * 0.42f + fy * 0.20f));
                    float bevl = (d_rib > -1.4f) ? 18.0f : 0.0f;
                    cr = (int)((32 + wave * 14 + bevl) * (0.68f + 0.32f * rim_v));
                    cg = (int)((36 + wave * 15 + bevl) * (0.68f + 0.32f * rim_v));
                    cb = (int)((44 + wave * 18 + bevl) * (0.68f + 0.32f * rim_v));
                } else {
                    float k = 0.54f + 0.46f * rim_v;
                    cr = (int)((11 + perl * 12) * k);
                    cg = (int)((13 + perl * 12) * k);
                    cb = (int)((18 + perl * 15) * k);
                }
            } else {
                /* Outer Luxury Chapter Ring (r=165..203): Silky Radial Sunburst OR Grand Feu Clous-de-Paris! */
                float rad_grad = clampf(1.0f - (r - 165.0f) * (0.18f / 38.0f), 0.78f, 1.0f);
                if (P->guilloche) {
                    float gx = fabsf(fmodf((float)x * 0.25f + 100.0f, 1.0f) - 0.5f);
                    float gy = fabsf(fmodf((float)y * 0.25f + 100.0f, 1.0f) - 0.5f);
                    float hob = (gx + gy) * 18.0f - 7.0f;
                    cr = (int)(P->dial_r * rad_grad + hob);
                    cg = (int)(P->dial_g * rad_grad + hob * 0.95f);
                    cb = (int)(P->dial_b * rad_grad + hob * 0.85f);
                } else {
                    float ang = atan2f(dy, dx);
                    float grain = (sinf(ang * 347.0f) * 0.55f + sinf(ang * 571.0f + 1.7f) * 0.45f)
                                * (P->light_dial ? 1.8f : 2.5f);
                    cr = (int)(P->dial_r * rad_grad + grain);
                    cg = (int)(P->dial_g * rad_grad + grain);
                    cb = (int)(P->dial_b * rad_grad + grain * 1.1f);
                }
            }

            row[x] = r3d_rgb565(cr, cg, cb);
        }
    }

    /* 2. Exact Logarithmic Tachymeter Scale (60..500) + TACHYMETER Signature on r=204..226! */
    static const int TACHY_VALS[] = {
        60, 65, 70, 75, 80, 85, 90, 100, 110, 120, 130, 150, 180, 200, 240, 300, 400, 500
    };
    const int n_tachy = (int)(sizeof(TACHY_VALS) / sizeof(TACHY_VALS[0]));
    for (int i = 0; i < n_tachy; i++) {
        int v = TACHY_VALS[i];
        float deg = (v == 60) ? 0.0f : (21600.0f / (float)v);
        float a = deg * (PI_F / 180.0f);
        float sn = sinf(a), cs = -cosf(a);
        draw_line_buf(s_dial_bg, 0, LH,
                      VIEW_CX + sn * 204.0f, VIEW_CY + cs * 204.0f,
                      VIEW_CX + sn * 208.5f, VIEW_CY + cs * 208.5f,
                      0.75f, P->ink_main, 220);
        char buf[6];
        snprintf(buf, sizeof(buf), "%d", v);
        draw_micro_text_buf(s_dial_bg, 0, LH,
                            (int)roundf(VIEW_CX + sn * 214.5f),
                            (int)roundf(VIEW_CY + cs * 214.5f),
                            buf, 1, (v == 60 || v == 120 || v == 240) ? P->ink_accent : P->ink_dim, 230);
    }
    /* Classic Tachymeter signature tucked cleanly in the 12:30 gap between 60 and 500! */
    {
        float ta = 21.5f * (PI_F / 180.0f);
        draw_micro_text_buf(s_dial_bg, 0, LH,
                            (int)roundf(VIEW_CX + sinf(ta) * 214.5f),
                            (int)roundf(VIEW_CY - cosf(ta) * 214.5f),
                            "TACHY", 1, P->ink_dim, 195);
    }

    /* 3. Precision 300-Tick 1/5-Second Chronograph Railroad Track (r=188..203)! */
    band_t fullB = {s_dial_bg, 0, LH};
    r3d_stroke_circle_aa(&fullB, VIEW_CX, VIEW_CY, 202.5f, 1.0f, P->ink_dim, 165);
    r3d_stroke_circle_aa(&fullB, VIEW_CX, VIEW_CY, 189.0f, 0.9f, P->ink_dim, 140);
    for (int k = 0; k < 300; k++) {
        float a = ((float)k / 300.0f) * 2.0f * PI_F;
        float sn = sinf(a), cs = -cosf(a);
        bool major5 = (k % 25) == 0;
        bool sec1   = (k % 5)  == 0;
        float r0 = major5 ? 189.0f : (sec1 ? 190.5f : 196.0f);
        float r1 = 202.0f;
        float hw = major5 ? 1.05f : (sec1 ? 0.65f : 0.42f);
        uint16_t col = major5 ? P->ink_accent : (sec1 ? P->ink_main : P->ink_dim);
        uint8_t  alp = major5 ? 245 : (sec1 ? 215 : 150);
        draw_line_buf(s_dial_bg, 0, LH,
                      VIEW_CX + sn * r0, VIEW_CY + cs * r0,
                      VIEW_CX + sn * r1, VIEW_CY + cs * r1,
                      hw, col, alp);
    }

    /* 3b. Single Unified Sculpted Diamond-Beveled Inner Chapter Ring Rim framing the Openworked Caliber! */
    draw_bevel_ring_buf(s_dial_bg, 0, LH, VIEW_CX, VIEW_CY, 164.5f, 168.0f, P->metal_hi, P->metal_mid, P->metal_lo, lx, ly);

    /* Subtle structural thermal-blued mounting screws anchored onto the recessed caliber bridge ribs */
    draw_blued_screw_buf(s_dial_bg, 0, LH, 180.0f, 172.0f, 3.8f, 0.4f, lx, ly);
    draw_blued_screw_buf(s_dial_bg, 0, LH, 284.0f, 172.0f, 3.8f, 1.9f, lx, ly);
    draw_blued_screw_buf(s_dial_bg, 0, LH, 110.0f, 282.0f, 3.8f, 1.1f, lx, ly);
    draw_blued_screw_buf(s_dial_bg, 0, LH, 354.0f, 282.0f, 3.8f, 2.5f, lx, ly);

    /* 4. Pre-Bake BOTH Translucent Smoked-Sapphire Sub-Dial Crystal Sprites (100x100 RGB565 + Alpha)!
     * Temporarily renders onto s_back_bg (not yet baked!) as a clean scratch buffer, extracts RGB + per-pixel alpha
     * so the glass bowl is ~66% transparent smoked crystal while ticks, numerals, tide arc & bevel ring are 100% sharp! */
    if (s_back_bg && s_sub_rgb[0] && s_sub_alp[0] && s_sub_rgb[1] && s_sub_alp[1]) {
        const float scx[2] = {SUBR_CX, SUBL_CX};
        const float scy[2] = {SUBR_CY, SUBL_CY};
        uint16_t base_glass = r3d_rgb565(P->sub_r, P->sub_g, P->sub_b);
        for (int si = 0; si < 2; si++) {
            int x0 = (int)scx[si] - SUB_SZ / 2;
            int y0 = (int)scy[si] - SUB_SZ / 2;
            /* Paint flat smoked-crystal reference tint in scratch buffer */
            for (int sy = 0; sy < SUB_SZ; sy++) {
                uint16_t *r = s_back_bg + (y0 + sy) * LW + x0;
                for (int sx = 0; sx < SUB_SZ; sx++) r[sx] = base_glass;
            }
            /* Paint crisp markings, High-Tide arc (si==1) & gleaming stepped bezel ring into scratch buffer! */
            if (si == 0) {
                for (int m = 0; m < 30; m++) {
                    float a = ((float)m / 30.0f) * 2.0f * PI_F;
                    float sn = sinf(a), cs = -cosf(a);
                    bool m5 = (m % 5) == 0;
                    bool tel = (m == 3 || m == 6 || m == 9);
                    float r0 = m5 ? (SUBR_R - 10.5f) : (tel ? (SUBR_R - 9.0f) : (SUBR_R - 5.8f));
                    float r1 = SUBR_R - 1.5f;
                    draw_line_buf(s_back_bg, 0, LH,
                                  SUBR_CX + sn * r0, SUBR_CY + cs * r0,
                                  SUBR_CX + sn * r1, SUBR_CY + cs * r1,
                                  m5 ? 0.95f : (tel ? 0.72f : 0.48f),
                                  (m == 0 || tel) ? P->ink_accent : (m5 ? P->ink_main : P->ink_dim),
                                  (m5 || tel) ? 250 : 210);
                }
                draw_micro_text_buf(s_back_bg, 0, LH, (int)SUBR_CX,      (int)(SUBR_CY - 31), "30", 1, P->ink_accent, 252);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)(SUBR_CX+27), (int)(SUBR_CY + 16), "10", 1, P->ink_main,   248);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)(SUBR_CX-27), (int)(SUBR_CY + 16), "20", 1, P->ink_main,   248);
            } else {
                /* 9:00 Inner Ocean Tide Dual Arcs: Luminous Sapphire High-Tide (top) + Subtle Gold Low-Tide (bottom)! */
                for (int sy = 0; sy < SUB_SZ; sy++) {
                    float dy = (float)(y0 + sy) + 0.5f - SUBL_CY;
                    uint16_t *r = s_back_bg + (y0 + sy) * LW + x0;
                    for (int sx = 0; sx < SUB_SZ; sx++) {
                        float dx = (float)(x0 + sx) + 0.5f - SUBL_CX;
                        float d = sqrtf(dx * dx + dy * dy);
                        if (dy < -2.0f && d >= 22.0f && d <= 33.0f) {
                            float ae = smoothstep(22.0f, 23.8f, d) * smoothstep(33.0f, 31.2f, d)
                                     * smoothstep(-2.0f, -5.5f, dy);
                            r[sx] = r3d_blend565(r[sx], r3d_rgb565(36, 168, 255), (uint8_t)(232.0f * ae));
                        } else if (dy > 3.5f && d >= 24.5f && d <= 31.0f) {
                            float ae = smoothstep(24.5f, 26.0f, d) * smoothstep(31.0f, 29.5f, d)
                                     * smoothstep(3.5f, 7.0f, dy);
                            r[sx] = r3d_blend565(r[sx], P->ink_accent, (uint8_t)(136.0f * ae));
                        }
                    }
                }
                for (int s = 0; s < 60; s++) {
                    float a = ((float)s / 60.0f) * 2.0f * PI_F;
                    float sn = sinf(a), cs = -cosf(a);
                    bool q = (s % 15) == 0, s5 = (s % 5) == 0;
                    float r0 = q ? (SUBL_R - 10.0f) : (s5 ? (SUBL_R - 7.5f) : (SUBL_R - 4.6f));
                    float r1 = SUBL_R - 1.5f;
                    draw_line_buf(s_back_bg, 0, LH,
                                  SUBL_CX + sn * r0, SUBL_CY + cs * r0,
                                  SUBL_CX + sn * r1, SUBL_CY + cs * r1,
                                  q ? 0.95f : 0.48f, q ? P->ink_main : P->ink_dim, q ? 250 : 195);
                }
                draw_micro_text_buf(s_back_bg, 0, LH, (int)SUBL_CX,      (int)(SUBL_CY - 36), "60", 1, P->ink_main, 250);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)SUBL_CX,      (int)(SUBL_CY + 36), "30", 1, P->ink_dim,  240);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)SUBL_CX,      (int)(SUBL_CY - 15), "HI", 1,
                                    P->light_dial ? r3d_rgb565(12, 46, 124) : r3d_rgb565(184, 240, 255), 252);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)SUBL_CX,      (int)(SUBL_CY + 16), "LO", 1, P->ink_accent, 250);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)(SUBL_CX+27), (int)SUBL_CY,        "EB", 1, P->ink_dim, 236);
                draw_micro_text_buf(s_back_bg, 0, LH, (int)(SUBL_CX-27), (int)SUBL_CY,        "FL", 1, P->ink_dim, 236);
            }
            draw_bevel_ring_buf(s_back_bg, 0, LH, scx[si], scy[si], SUBR_R - 0.5f, SUBR_R + 3.2f,
                                P->metal_hi, P->metal_mid, P->metal_lo, lx, ly);

            /* Extract RGBA-like RGB565 + per-pixel alpha mask:
             *   - Bezel rim (r >= SUBR_R - 1.0): opaque polished gold/platinum ring (alpha 255)
             *   - Crisp printed ticks / numerals / tide arc: high alpha (215..252)
             *   - Bare smoked sapphire glass interior: translucent ~68% clear (alpha 72..96) + faint etched rings! */
            int br0 = ((base_glass >> 11) & 31) << 3;
            int bg0 = ((base_glass >> 5)  & 63) << 2;
            int bb0 = (base_glass & 31) << 3;
            int glass_a = P->light_dial ? 96 : 74;
            for (int sy = 0; sy < SUB_SZ; sy++) {
                float dy = (float)(y0 + sy) + 0.5f - scy[si];
                const uint16_t *src = s_back_bg + (y0 + sy) * LW + x0;
                uint16_t *dcol = s_sub_rgb[si] + sy * SUB_SZ;
                uint8_t  *dalp = s_sub_alp[si] + sy * SUB_SZ;
                for (int sx = 0; sx < SUB_SZ; sx++) {
                    float dx = (float)(x0 + sx) + 0.5f - scx[si];
                    float d = sqrtf(dx * dx + dy * dy);
                    if (d > SUBR_R + 3.8f) {
                        dcol[sx] = 0;
                        dalp[sx] = 0;
                    } else if (d >= SUBR_R - 0.8f) {
                        float cov = clampf(SUBR_R + 3.6f - d, 0.0f, 1.0f);
                        dcol[sx] = src[sx];
                        dalp[sx] = (uint8_t)(255.0f * cov);
                    } else {
                        uint16_t px_c = src[sx];
                        int pr = ((px_c >> 11) & 31) << 3;
                        int pg = ((px_c >> 5)  & 63) << 2;
                        int pb = (px_c & 31) << 3;
                        int diff = abs(pr - br0) + abs(pg - bg0) + abs(pb - bb0);
                        if (diff > 20) {
                            /* Crisp tick, numeral or sapphire High-Tide arc! */
                            dcol[sx] = px_c;
                            dalp[sx] = (uint8_t)clampi(glass_a + diff * 2, glass_a, 250);
                        } else {
                            /* Translucent smoked sapphire crystal with delicate glass sheen & concentric etching! */
                            float etch = sinf(d * 2.4f) * 6.0f;
                            float sheen = clampf((-dx * 0.6f - dy * 0.8f) * (18.0f / SUBR_R), 0.0f, 18.0f);
                            dcol[sx] = r3d_rgb565(P->sub_r + (int)(etch + sheen),
                                                  P->sub_g + (int)(etch + sheen),
                                                  P->sub_b + (int)(etch + sheen * 1.2f));
                            dalp[sx] = (uint8_t)(glass_a + (int)(sheen * 0.8f));
                        }
                    }
                }
            }
        }
    }

    /* Grand Panoramic Celestial Arch Bezel is rendered live cleanly over the flanking gears in render_moon_and_calendar_band! */
}

/* Pre-bake Exhibition Sapphire Caseback: Bezel-Free Perlage Mainplate + 3 Sculpted Cotes de Geneve Bridges!
 * Inspired by Patek Philippe Calibre CH 29-535 PS Q & A. Lange & Sohne Datograph Calibre L951.6:
 *   - Edge-to-edge engine-turned dark Perlage mainplate (zero fake outer watch case bezel!)
 *   - 3 distinct organically sculpted Cotes de Geneve bridges with gleaming hand-beveled Anglage borders:
 *       1) Upper Crescent Barrel & Winding Bridge (with recessed gilt engraving)
 *       2) Left S-Curved Train-Wheel Bridge
 *       3) Right Sculpted Chronograph Bridge framing the Column Wheel & Horizontal Clutch */
static void bake_caseback_plate(uint8_t finish)
{
    if (!s_back_bg) return;
    const watch_pal_t *P = &PALS[finish % FINISH_COUNT];
    const float lx = -0.60f, ly = -0.80f;

    for (int y = 0; y < LH; y++) {
        uint16_t *row = s_back_bg + y * LW;
        int xa = pw_xa[y], xb = pw_xb[y];
        for (int x = 0; x < xa; x++) row[x] = 0;
        for (int x = xb; x < LW; x++) row[x] = 0;
        for (int x = xa; x < xb; x++) {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            float dx = fx - VIEW_CX, dy = fy - VIEW_CY;
            float r = sqrtf(dx * dx + dy * dy);

            /* 1. Edge-to-Edge Engine-Turned Perlage Mainplate + Subtle Inner Rim Vignette */
            float px = fmodf(fx + 320.0f, 18.0f) - 9.0f;
            float py = fmodf(fy + 320.0f, 18.0f) - 9.0f;
            float pr = sqrtf(px * px + py * py);
            float perl = 0.5f + 0.5f * sinf(pr * 2.05f);
            float rim_v = smoothstep(232.0f, 222.0f, r);
            float kbase = 0.58f + 0.42f * rim_v;
            uint16_t c_base = r3d_rgb565((int)((18 + perl * 15) * kbase),
                                         (int)((20 + perl * 15) * kbase),
                                         (int)((26 + perl * 18) * kbase));

            /* 2. Sculpted Multi-Bridge Movement Architecture (organic Swiss cutouts + bevel seams!)
             * Outer movement perimeter r <= 222 (no thick fake outer case bezel!) */
            float d_rim = 222.0f - r;

            /* Bridge 1: Upper Barrel & Ratchet Arch (10:00 .. 2:30, sweeping over the top!) */
            float b1_cut_bar  = hypotf(fx - 150.0f, fy - 158.0f) - 54.0f;
            float b1_cut_ctr  = hypotf(fx - 232.0f, fy - 232.0f) - 52.0f;
            float b1_cut_col  = hypotf(fx - 318.0f, fy - 182.0f) - 36.0f;
            float b1_bot_seam = (176.0f + 18.0f * sinf((fx - 232.0f) * 0.014f)) - fy;
            float d_b1 = fminf(fminf(d_rim, b1_bot_seam), fminf(b1_cut_bar, fminf(b1_cut_ctr, b1_cut_col)));

            /* Bridge 2: Left Sculpted Train-Wheel Bridge (7:00 .. 10:00, cradling 8:00 gear & 6:00 balance!) */
            float b2_top_seam = fy - (181.0f + 18.0f * sinf((fx - 232.0f) * 0.014f));
            float b2_right    = (186.0f - 0.18f * (fy - 260.0f)) - fx;
            float b2_cut_bar  = hypotf(fx - 150.0f, fy - 158.0f) - 54.0f;
            float b2_cut_esc  = hypotf(fx - 134.0f, fy - 278.0f) - 38.0f;
            float b2_cut_bal  = hypotf(fx - 232.0f, fy - 338.0f) - 70.0f;
            float b2_cut_ctr  = hypotf(fx - 232.0f, fy - 232.0f) - 52.0f;
            float d_b2 = fminf(fminf(d_rim, fminf(b2_top_seam, b2_right)),
                               fminf(fminf(b2_cut_bar, b2_cut_esc), fminf(b2_cut_bal, b2_cut_ctr)));

            /* Bridge 3: Right Sculpted Chronograph Bridge (2:30 .. 5:00, framing Column Wheel & Clutch!) */
            float b3_top_seam = fy - (181.0f + 18.0f * sinf((fx - 232.0f) * 0.014f));
            float b3_left     = fx - (284.0f + 0.16f * (fy - 250.0f));
            float b3_cut_col  = hypotf(fx - 318.0f, fy - 182.0f) - 36.0f;
            float b3_cut_clt  = hypotf(fx - 322.0f, fy - 270.0f) - 35.0f;
            float b3_cut_bal  = hypotf(fx - 232.0f, fy - 338.0f) - 70.0f;
            float d_b3 = fminf(fminf(d_rim, fminf(b3_top_seam, b3_left)),
                               fminf(b3_cut_col, fminf(b3_cut_clt, b3_cut_bal)));

            float d_bridge = fmaxf(d_b1, fmaxf(d_b2, d_b3));

            if (d_bridge > -3.0f) {
                if (d_bridge < 0.0f) {
                    /* Crisp recessed shadow cast by sculpted bridge onto Perlage mainplate */
                    float sk = clampf(0.50f + (-d_bridge) * 0.16f, 0.50f, 1.0f);
                    row[x] = mul_rgb565(c_base, sk);
                } else if (d_bridge < 2.6f) {
                    /* Gleaming 45-degree hand-polished Anglage bevel catching top-left light! */
                    float ang_l = clampf(0.62f + (-dx * lx - dy * ly) * 0.0018f, 0.45f, 1.0f);
                    row[x] = lerp565(P->bridge_mid, P->bridge_hi, ang_l);
                } else {
                    /* Authentic Parallel Cotes de Geneve (Geneva wave stripes + subtle satin sheen!) */
                    float wave = fmodf(fx * 0.90f + fy * 0.43f + 400.0f, 22.0f) / 22.0f;
                    float rib  = 0.34f + 0.58f * (0.5f + 0.5f * cosf((wave - 0.30f) * 2.0f * PI_F));
                    float fine = 0.04f * sinf((fy * 0.90f - fx * 0.43f) * 1.1f);
                    float grad = clampf(1.04f - r * 0.0009f, 0.82f, 1.04f);
                    float sh = clampf((rib + fine) * grad, 0.16f, 1.0f);
                    row[x] = sh >= 0.52f ? lerp565(P->bridge_mid, P->bridge_hi, (sh - 0.52f) / 0.48f)
                                         : lerp565(P->bridge_lo,  P->bridge_mid, sh / 0.52f);
                }
            } else {
                row[x] = c_base;
            }
        }
    }

    /* Whisper-thin 2px movement-retaining inner ring right at the hardware crystal perimeter (bezel-free!) */
    band_t fullB = {s_back_bg, 0, LH};
    r3d_stroke_circle_aa(&fullB, VIEW_CX, VIEW_CY, 224.0f, 2.2f, P->metal_mid, 210);
    r3d_stroke_circle_aa(&fullB, VIEW_CX, VIEW_CY, 226.5f, 1.0f, P->metal_lo,  180);

    /* Slotted Thermal-Blued Steel Bridge Mounting Screws & Recessed Gold Ruby Chatons! */
    static const float SCREWS[11][3] = {
        { 92, 134, 0.4f}, {198,  48, 1.2f}, {268,  48, 2.1f}, {336,  92, 0.7f},
        {396, 166, 1.5f}, {396, 294, 0.9f}, {346, 368, 2.3f},
        {118, 368, 0.5f}, { 64, 246, 1.8f}, {232, 146, 0.3f}, {276, 128, 1.4f},
    };
    for (int i = 0; i < 11; i++) {
        draw_blued_screw_buf(s_back_bg, 0, LH, SCREWS[i][0], SCREWS[i][1], 6.4f, SCREWS[i][2], lx, ly);
    }
    /* Gold-rimmed Ruby Chaton Jewels embedded in the sculpted Geneva bridges */
    static const float RUBIES[6][2] = {
        {232, 118}, {108, 214}, {366, 224}, {172, 226}, {356, 326}, {104, 326}
    };
    for (int i = 0; i < 6; i++) {
        draw_ruby_chaton_buf(s_back_bg, 0, LH, RUBIES[i][0], RUBIES[i][1], 5.0f, 8.2f, lx, ly);
    }

    /* High-Contrast Recessed 24K Gilt Gold Caliber Engraving on the Upper Geneva Bridge! */
    uint16_t gilt_sh = r3d_rgb565(34, 26, 14);
    uint16_t gilt_fg = r3d_rgb565(214, 168, 56);
    draw_micro_text_buf(s_back_bg, 0, LH, 233, 75, "CAL. 28800 * 36 JEWELS", 2, gilt_sh, 210);
    draw_micro_text_buf(s_back_bg, 0, LH, 232, 74, "CAL. 28800 * 36 JEWELS", 2, gilt_fg, 248);
    draw_micro_text_buf(s_back_bg, 0, LH, 233, 93, "GENEVE * CHRONOGRAPHE",  1, gilt_sh, 195);
    draw_micro_text_buf(s_back_bg, 0, LH, 232, 92, "GENEVE * CHRONOGRAPHE",  1, gilt_fg, 235);
}

static void ensure_plates_baked(uint8_t fin)
{
    int f = fin % FINISH_COUNT;
    if (s_baked_fin == f) return;
    bake_dial_plate((uint8_t)f);
    bake_caseback_plate((uint8_t)f);
    s_baked_fin = f;
}

void r3d_init(void)
{
    if (!s_dial_bg)    s_dial_bg    = plat_alloc_psram((size_t)LW * LH * sizeof(uint16_t));
    if (!s_back_bg)    s_back_bg    = plat_alloc_psram((size_t)LW * LH * sizeof(uint16_t));
    for (int i = 0; i < 2; i++) {
        if (!s_sub_rgb[i]) s_sub_rgb[i] = plat_alloc_psram((size_t)SUB_SZ * SUB_SZ * sizeof(uint16_t));
        if (!s_sub_alp[i]) s_sub_alp[i] = plat_alloc_psram((size_t)SUB_SZ * SUB_SZ * sizeof(uint8_t));
    }
    s_baked_fin = -1;
    ensure_plates_baked(FINISH_GOLD);
}

void r3d_prepare_watch(const r3d_watch_pose_t *pose)
{
    s_p   = *pose;
    s_pal = PALS[pose->finish % FINISH_COUNT];
    ensure_plates_baked(pose->finish);

    /* Live QMI8658 gyroscope studio light angle & deep floating cast drop-shadow vector */
    s_light_ang = -2.25f + s_p.tilt_x * 1.15f - s_p.tilt_y * 0.75f;
    s_lx = cosf(s_light_ang);
    s_ly = sinf(s_light_ang);
    s_sh_x = 4.8f - s_p.tilt_x * 7.8f;
    s_sh_y = 5.6f - s_p.tilt_y * 7.8f;
}

int r3d_stat_tris(void) { return 0; }

/* =========================================================================
 * LIVE REAL-TIME PER-BAND RENDERING COMPONENTS (DUAL-CORE PARALLEL!)
 * ========================================================================= */

/* 1. Copy Pre-Baked 464x464 Dial Plate + Apply Live Gyro Anisotropic Sunburst Sheen! */
static void IRAM_ATTR render_dial_sheen_band(const band_t *B)
{
    const uint16_t *src_bg = s_p.caseback ? s_back_bg : s_dial_bg;
    if (!src_bg) return;

    int sh_r = s_pal.sheen_r + (int)(s_p.flash_boost * 42.0f);
    int sh_g = s_pal.sheen_g + (int)(s_p.flash_boost * 42.0f);
    int sh_b = s_pal.sheen_b + (int)(s_p.flash_boost * 42.0f);
    /* Anisotropic sunburst cone axis rotates smoothly with QMI8658 gyroscope tilt! */
    float ax = cosf(s_light_ang * 0.85f + 0.55f);
    float ay = sinf(s_light_ang * 0.85f + 0.55f);

    for (int y = B->y0; y < B->y1; y++) {
        int xa = pw_xa[y], xb = pw_xb[y];
        if (xa >= xb) continue;
        uint16_t *dst = B->px + (y - B->y0) * LW;
        const uint16_t *src = src_bg + y * LW;
        memcpy(dst + xa, src + xa, (size_t)(xb - xa) * sizeof(uint16_t));

        if (!s_p.caseback) {
            float dy = (float)y + 0.5f - (float)VIEW_CY;
            float dy2 = dy * dy;
            float span = 202.0f * 202.0f - dy2;
            if (span <= 0.0f) continue;
            float dx_m = sqrtf(span);
            int sx0 = clampi((int)ceilf((float)VIEW_CX - dx_m), xa, xb);
            int sx1 = clampi((int)floorf((float)VIEW_CX + dx_m), xa, xb);
            /* Skip the openworked interior chamber (r < 165) in O(1) — sheen runs ONLY on outer chapter ring! */
            int hole0 = 0, hole1 = -1;
            float hspan = 165.0f * 165.0f - dy2;
            if (hspan > 1.0f) {
                float dx_h = sqrtf(hspan);
                hole0 = (int)ceilf((float)VIEW_CX - dx_h);
                hole1 = (int)floorf((float)VIEW_CX + dx_h);
            }
            float dy_ay = dy * ay;
            for (int x = sx0; x < sx1; x += 2) {
                if (x >= hole0 && x <= hole1) { x = (hole1 & ~1); continue; }
                float dx = (float)x + 1.0f - (float)VIEW_CX;
                float r2 = dx * dx + dy2;
                float dot = dx * ax + dy_ay;
                float d2  = dot * dot;
                if (d2 <= 0.3464f * r2 || r2 < 165.0f * 165.0f) continue;
                float c2   = d2 / r2;
                float cone = c2 * c2;
                int k = (int)((cone - 0.12f) * 1.14f * 256.0f);
                int dr = (sh_r * k) >> 8, dg = (sh_g * k) >> 8, db = (sh_b * k) >> 8;
                dst[x] = r3d_add565(dst[x], dr, dg, db);
                if (x + 1 < sx1) dst[x + 1] = r3d_add565(dst[x + 1], dr, dg, db);
            }
        }
    }
}

/* 1b. CONTINUOUS OPENWORKED SKELETON CHRONOGRAPH CALIBER + FRONT PERIPHERAL GYROSCOPE PENDULUM ROTOR!
 * Inspired by Hublot Big Bang Unico Sapphire / Zenith Defy El Primero 21 / Carl F. Bucherer Peripheral Rotor:
 *   - 11 interlocking gears shifting in deep 3-layer QMI8658 gyroscope parallax (up to +-12.5 px!)
 *   - 2 dedicated sub-dial drive gears spinning visibly RIGHT THROUGH the transparent smoked-sapphire 3:00 & 9:00 dials!
 *   - Live 22K Gold Peripheral Gyroscope Oscillating Weight (r=139..164) swinging toward physical gravity! */
static void IRAM_ATTR render_skeleton_gears_band(const band_t *B)
{
    uint16_t br_hi = r3d_rgb565(236, 200, 112), br_mid = r3d_rgb565(172, 126, 48), br_lo = r3d_rgb565(80, 52, 16);
    uint16_t rg_hi = r3d_rgb565(238, 188, 148), rg_mid = r3d_rgb565(178, 112, 70), rg_lo = r3d_rgb565(84, 46, 24);
    uint16_t st_hi = r3d_rgb565(218, 226, 238), st_mid = r3d_rgb565(142, 152, 170), st_lo = r3d_rgb565(62, 70, 84);
    uint16_t bl_hi = r3d_rgb565(98, 176, 250),  bl_mid = r3d_rgb565(32, 86, 198),  bl_lo = r3d_rgb565(12, 36, 92);

    /* Dramatic 3-layer QMI8658 gyroscope 3D depth parallax! */
    float px_d = -s_p.tilt_x * 12.0f, py_d = -s_p.tilt_y * 12.0f; /* Deep mainplate layer */
    float px_m = -s_p.tilt_x * 7.2f,  py_m = -s_p.tilt_y * 7.2f;  /* Mid gear train layer */
    const float CR = 164.2f; /* Wide transparent openworked movement chamber! */

    /* Upper-Left 10:00 Flanking: 36T 24K Gold Mainspring Barrel framing the left wing of the Grand Celestial Arch! */
    if (B->y1 > 88 && B->y0 < 204) {
        draw_fine_gear_aa(B, 130.0f + px_d, 148.0f + py_d, 9.5f, 28.0f, 36.0f, 42.0f, 36, 5, false, s_p.ang_gear_barrel,
                          br_hi, br_mid, br_lo, VIEW_CX, VIEW_CY, CR);
        draw_fine_gear_aa(B, 168.0f + px_d, 174.0f + py_d, 4.8f, 11.0f, 15.0f, 19.5f, 18, 4, false, -s_p.ang_gear_barrel * 2.0f,
                          st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, 130.0f + px_d, 148.0f + py_d, 4.2f, 7.0f, s_lx, s_ly);
    }

    /* Upper-Right 2:00 Flanking: 8-Pillar Thermal-Blued Column Wheel + 26T Coupling Gear framing the right wing! */
    if (B->y1 > 88 && B->y0 < 204) {
        draw_fine_gear_aa(B, 298.0f + px_d, 170.0f + py_d, 6.0f, 16.5f, 22.0f, 27.5f, 26, 5, false,
                          s_p.chrono_running ? s_p.ang_sec_center * 2.0f : s_p.ang_gear_center * 1.5f,
                          br_hi, br_mid, br_lo, VIEW_CX, VIEW_CY, CR);
        draw_fine_gear_aa(B, 334.0f + px_d, 146.0f + py_d, 7.8f, 14.5f, 20.0f, 26.0f, 8, 4, false, s_p.ang_column,
                          bl_hi, bl_mid, bl_lo, VIEW_CX, VIEW_CY, CR);
        draw_blued_screw_buf(B->px, B->y0, B->y1, 334.0f + px_d, 146.0f + py_d, 4.6f, s_p.ang_column, s_lx, s_ly);
    }

    /* Center + Bigger 3:00 & 9:00 Under-Crystal Gears (clearly visible THROUGH the translucent smoked-sapphire sub-dials!) */
    if (B->y1 > 176 && B->y0 < 304) {
        /* 9:00 30T Brushed Steel Running-Seconds Wheel visible right through the bigger 9:00 sapphire crystal! */
        draw_fine_gear_aa(B, SUBL_CX + px_m, SUBL_CY + py_m, 8.0f, 24.0f, 33.0f, 40.0f, 30, 5, false, s_p.ang_sec_live,
                          st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);
        /* 3:00 30T Warm Gold 30-Min Chrono Wheel visible right through the bigger 3:00 sapphire crystal! */
        draw_fine_gear_aa(B, SUBR_CX + px_m, SUBR_CY + py_m, 8.0f, 24.0f, 33.0f, 40.0f, 30, 5, false,
                          s_p.chrono_running ? -s_p.ang_sec_center * 0.5f : s_p.ang_chrono_min,
                          br_hi, br_mid, br_lo, VIEW_CX, VIEW_CY, CR);
        /* Center 44T Champagne-Gold Great Wheel + 26T Steel Center Chronograph Wheel */
        draw_fine_gear_aa(B, 232.0f + px_d * 0.75f, 232.0f + py_d * 0.75f, 10.0f, 34.0f, 43.0f, 49.5f, 44, 5, false,
                          s_p.ang_gear_center, br_hi, br_mid, br_lo, VIEW_CX, VIEW_CY, CR);
        draw_fine_gear_aa(B, 232.0f + px_m * 0.65f, 232.0f + py_m * 0.65f, 7.5f, 18.0f, 24.0f, 29.5f, 26, 4, false,
                          -s_p.ang_sec_center, st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);
        /* Slender openworked rhodium center bridge arm spanning cleanly behind the hands */
        float by = 232.0f + py_m * 0.4f;
        draw_line_buf(B->px, B->y0, B->y1, 184.0f, by + 2.5f, 280.0f, by + 2.5f, 3.2f, r3d_rgb565(3, 5, 8), 95);
        draw_line_buf(B->px, B->y0, B->y1, 184.0f, by,        280.0f, by,        2.8f, s_pal.bridge_mid, 245);
        draw_line_buf(B->px, B->y0, B->y1, 186.0f, by - 2.0f, 278.0f, by - 2.0f, 0.7f, s_pal.bridge_hi, 230);
        draw_blued_screw_buf(B->px, B->y0, B->y1, 192.0f, by, 3.4f, 0.7f, s_lx, s_ly);
        draw_blued_screw_buf(B->px, B->y0, B->y1, 272.0f, by, 3.4f, 2.1f, s_lx, s_ly);
    }

    /* Lower-Left 8:00 & Lower-Right 4:30: Interlocking 30T Steel & 30T Rose-Gold Calendar Gears! */
    if (B->y1 > 266 && B->y0 < 372) {
        draw_fine_gear_aa(B, 148.0f + px_d, 314.0f + py_d, 7.5f, 22.0f, 29.5f, 36.0f, 30, 5, false, s_p.ang_sec_live,
                          st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, 148.0f + px_d, 314.0f + py_d, 4.0f, 6.8f, s_lx, s_ly);

        draw_fine_gear_aa(B, 316.0f + px_d, 314.0f + py_d, 7.5f, 22.0f, 29.5f, 36.0f, 30, 5, false,
                          -s_p.ang_gear_third * 0.75f, rg_hi, rg_mid, rg_lo, VIEW_CX, VIEW_CY, CR);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, 316.0f + px_d, 314.0f + py_d, 4.0f, 6.8f, s_lx, s_ly);
    }

    /* LIVE FRONT 22K GOLD PERIPHERAL GYROSCOPE OSCILLATING WEIGHT (r=141..164, 96-deg gravity pendulum!)
     * Physically swings around the transparent dial perimeter toward DOWN as you tilt/turn the watch,
     * visible gliding smoothly RIGHT BEHIND the translucent smoked-sapphire 3:00 & 9:00 chronograph sub-dials! */
    {
        float rot_c = PI_F * 0.5f - s_p.ang_rotor; /* +PI/2 = 6:00 bottom when upright! */
        float half_sp = 0.84f; /* ~96 deg sleek weighted peripheral gyroscope rotor arc */
        float r_in = 141.0f, r_out = 164.0f, r_mid = 0.5f * (r_in + r_out);
        float rc = cosf(rot_c), rs = sinf(rot_c), cos_hs = cosf(half_sp);
        float r_in_s = r_in - 6.0f, r_in_s2 = r_in_s * r_in_s;
        float r_out_s = r_out + 4.0f, r_out_s2 = r_out_s * r_out_s;
        float dot_min = r_in * (cos_hs - 0.14f);

        for (int y = B->y0; y < B->y1; y++) {
            int xa = pw_xa[y], xb = pw_xb[y];
            if (xa >= xb) continue;
            float dy = (float)y + 0.5f - (float)VIEW_CY, dy2 = dy * dy;
            float ospan = r_out_s2 - dy2;
            if (ospan <= 0.0f) continue;
            float dx_o = sqrtf(ospan);
            int x0 = clampi((int)floorf((float)VIEW_CX - dx_o), xa, xb);
            int x1 = clampi((int)ceilf((float)VIEW_CX + dx_o),  xa, xb);
            int hole0 = 0, hole1 = -1;
            float hspan = r_in_s2 - dy2;
            if (hspan > 1.0f) {
                float dx_h = sqrtf(hspan);
                hole0 = (int)ceilf((float)VIEW_CX - dx_h);
                hole1 = (int)floorf((float)VIEW_CX + dx_h);
            }
            float dy_rs = dy * rs;
            uint16_t *row = B->px + (y - B->y0) * LW;
            for (int x = x0; x < x1; x++) {
                if (x >= hole0 && x <= hole1) { x = hole1; continue; }
                float dx = (float)x + 0.5f - (float)VIEW_CX;
                float dot = dx * rc + dy_rs;
                if (dot < dot_min) continue;
                float r2 = dx * dx + dy2;
                if (r2 < r_in_s2 || r2 > r_out_s2) continue;
                float r = sqrtf(r2);
                float invr = 1.0f / (r + 1e-4f);
                float ca = dot * invr;
                if (r < r_in - 1.0f || r > r_out + 1.0f || ca < cos_hs - 0.025f) continue;

                /* Geared inner peripheral teeth along r=141..145 so it visibly engages the winding train! */
                float ang_rel = fast_atan2f(-dx * rs + dy * rc, dot);
                float tooth_in = r_in + ((r < r_in + 4.5f) ? (1.8f * (0.5f + 0.5f * cosf(ang_rel * 44.0f))) : 0.0f);
                float cov_r = clampf(fminf(r - tooth_in + 0.6f, r_out - r + 0.6f), 0.0f, 1.0f);
                float cov_a = clampf((ca - cos_hs) * 52.0f + 0.5f, 0.0f, 1.0f);
                float cov = fminf(cov_r, cov_a);
                if (cov < 0.02f) continue;

                float ray_p = ang_rel * 5.0f;
                float ray_f = ray_p - floorf(ray_p);
                float rays = 1.0f - 2.0f * fabsf(ray_f - 0.5f);
                float edge = (r < r_in + 3.2f || r > r_out - 3.2f) ? 0.26f : 0.0f;
                float ndl = (dx * invr * s_lx + dy * invr * s_ly) * 0.45f;
                float sh = clampf(0.45f + ndl + rays * 0.16f + edge, 0.0f, 1.0f);
                uint16_t c = sh >= 0.5f ? lerp565(s_pal.rotor_mid, s_pal.rotor_hi, (sh - 0.5f) * 2.0f)
                                        : lerp565(s_pal.rotor_lo,  s_pal.rotor_mid, sh * 2.0f);
                row[x] = r3d_blend565(row[x], c, (uint8_t)(235.0f * cov));
            }
        }
        /* 3 Gleaming Platinum Inertia Weights & Central Gravity Ruby Marker on the Front Gyro Rotor! */
        for (int k = -1; k <= 1; k++) {
            float a = rot_c + (float)k * 0.62f;
            float wx = VIEW_CX + cosf(a) * r_mid, wy = VIEW_CY + sinf(a) * r_mid;
            if (k == 0) {
                draw_ruby_chaton_buf(B->px, B->y0, B->y1, wx, wy, 3.2f, 5.2f, s_lx, s_ly);
            } else {
                r3d_fill_circle_aa(B, wx, wy, 3.3f, r3d_rgb565(242, 248, 255), 245);
                r3d_stroke_circle_aa(B, wx, wy, 3.3f, 0.9f, s_pal.rotor_lo, 220);
            }
        }
    }
}

/* 1c. Ultra-Fast Translucent Smoked-Sapphire Sub-Dial Compositor (3:00 & 9:00) + Floating 12:00 Moon Bezel!
 * Blends pre-baked 100x100 crystal lenses directly over the spinning gears & swinging gyro pendulum (< 0.6 ms!) */
static void IRAM_ATTR composite_sapphire_subdial(const band_t *B, int si, float cx, float cy)
{
    const uint16_t *scol = s_sub_rgb[si];
    const uint8_t  *salp = s_sub_alp[si];
    if (!scol || !salp) return;

    int ox = (int)cx - SUB_SZ / 2;
    int oy = (int)cy - SUB_SZ / 2;
    int y0 = clampi(oy, B->y0, B->y1);
    int y1 = clampi(oy + SUB_SZ, B->y0, B->y1);
    if (y0 >= y1) return;

    for (int y = y0; y < y1; y++) {
        int sy = y - oy;
        int x0 = clampi(ox, pw_xa[y], pw_xb[y]);
        int x1 = clampi(ox + SUB_SZ, pw_xa[y], pw_xb[y]);
        if (x0 >= x1) continue;
        uint16_t *dst = B->px + (y - B->y0) * LW;
        const uint16_t *rc = scol + sy * SUB_SZ - ox;
        const uint8_t  *ra = salp + sy * SUB_SZ - ox;
        for (int x = x0; x < x1; x++) {
            uint8_t a = ra[x];
            if (a >= 250)      dst[x] = rc[x];
            else if (a > 2)    dst[x] = r3d_blend565(dst[x], rc[x], a);
        }
    }
}

static void IRAM_ATTR render_floating_registers_band(const band_t *B)
{
    /* Translucent Smoked-Sapphire Bigger 3:00 & 9:00 Chronograph Sub-Dials (gears & gyro rotor shine clearly through!) */
    composite_sapphire_subdial(B, 0, SUBR_CX, SUBR_CY);
    composite_sapphire_subdial(B, 1, SUBL_CX, SUBL_CY);
}

/* 2. 12 Applied Diamond-Cut 3D Metallic Hour Indices (Live Gyro Two-Facet Specular Lighting!) */
static void IRAM_ATTR render_applied_indices_band(const band_t *B)
{
    for (int h = 0; h < 12; h++) {
        float a = ((float)h / 12.0f) * 2.0f * PI_F;
        float dx = sinf(a), dy = -cosf(a);
        float px = cosf(a), py = sinf(a);

        bool cardinal = (h == 3 || h == 6 || h == 9);
        float r0 = (h == 0) ? 163.0f : (cardinal ? 175.0f : 165.0f);
        float r1 = 186.5f;

        /* Quick Y band reject */
        float cy_m = VIEW_CY + dy * (0.5f * (r0 + r1));
        if (cy_m + 18.0f < B->y0 || cy_m - 18.0f > B->y1) continue;

        /* Left & right angled 3D bevel facets shaded live against QMI8658 gyro light direction! */
        float nl = clampf(0.54f + (-px * s_lx - py * s_ly) * 0.52f, 0.0f, 1.0f);
        float nr = clampf(0.54f + ( px * s_lx + py * s_ly) * 0.52f, 0.0f, 1.0f);
        uint16_t cL = nl >= 0.5f ? lerp565(s_pal.metal_mid, s_pal.metal_hi, (nl - 0.5f) * 2.0f)
                                 : lerp565(s_pal.metal_lo,  s_pal.metal_mid, nl * 2.0f);
        uint16_t cR = nr >= 0.5f ? lerp565(s_pal.metal_mid, s_pal.metal_hi, (nr - 0.5f) * 2.0f)
                                 : lerp565(s_pal.metal_lo,  s_pal.metal_mid, nr * 2.0f);

        int count = (h == 0) ? 2 : 1;
        for (int b = 0; b < count; b++) {
            float off = (count == 2) ? ((b == 0) ? -4.8f : 4.8f) : 0.0f;
            float bx = VIEW_CX + px * off, by = VIEW_CY + py * off;
            float w0 = (h == 0) ? 2.4f : (cardinal ? 2.8f : 2.3f);
            float w1 = (h == 0) ? 3.0f : (cardinal ? 3.4f : 3.2f);

            /* Subtle cast drop shadow */
            float sx0 = bx + dx * r0 + 1.8f, sy0 = by + dy * r0 + 2.0f;
            float sx1 = bx + dx * r1 + 1.8f, sy1 = by + dy * r1 + 2.0f;
            draw_line_buf(B->px, B->y0, B->y1, sx0, sy0, sx1, sy1, w1 * 0.85f, r3d_rgb565(4, 6, 10), 85);

            /* Left diamond-cut bevel facet */
            float qxL[4] = {bx + dx * r0, bx + dx * r1, bx + dx * r1 - px * w1, bx + dx * r0 - px * w0};
            float qyL[4] = {by + dy * r0, by + dy * r1, by + dy * r1 - py * w1, by + dy * r0 - py * w0};
            draw_quad_aa(B, qxL, qyL, cL, 252);

            /* Right diamond-cut bevel facet */
            float qxR[4] = {bx + dx * r0, bx + dx * r1, bx + dx * r1 + px * w1, bx + dx * r0 + px * w0};
            float qyR[4] = {by + dy * r0, by + dy * r1, by + dy * r1 + py * w1, by + dy * r0 + py * w0};
            draw_quad_aa(B, qxR, qyR, cR, 252);
        }
    }
}

/* 3. GRAND PANORAMIC TOP CELESTIAL SUN · MOON · STARS HEMISPHERE ARCH (180px WIDE!) + Calendar & Battery!
 * Inspired by Patek Philippe Sky Moon Tourbillon & Breguet Celestial:
 *   - Live 24-hour Solar Day / Golden Twilight / Cobalt Night sky gradient
 *   - 36 sparkling multi-size golden & diamond stars with QMI8658 gyroscope 3D parallax
 *   - Big 24K Golden Radiant Sun (14.5px orb + 12 engraved sunrays + warm corona) tracking live local solar time
 *   - Huge 3D Cratered Golden Moon (43px diameter!) with exact Jean Meeus crescent/quarter/gibbous/full phase
 *   - Sculpted 3-lobed 18K Gold Horizon Clouds + engraved MOON % / active CHRONO timer! */
static void IRAM_ATTR render_moon_and_calendar_band(const band_t *B)
{
    /* A. Grand Panoramic Celestial Hemisphere Arch (cx=232, cy=160, R=90, y=70..157) */
    int sy0 = clampi((int)floorf(SKY_CY - SKY_R - 4.0f), B->y0, B->y1);
    int sy1 = clampi((int)ceilf(SKY_BOT + 6.0f),         B->y0, B->y1);
    if (sy0 < sy1) {
        const float r_in = SKY_R, r_out = SKY_R + 3.8f;
        const float r_out2 = r_out * r_out;

        /* Live 24-hour astronomical Solar & Lunar dome positions + gyro 3D depth parallax */
        float sun_ha   = (s_p.local_hour_f - 12.0f) * (PI_F / 12.0f); /* 0 = 12:00 Noon top, -PI/2 = 6am, +PI/2 = 6pm */
        float sun_elev = cosf(sun_ha);
        float day_k    = smoothstep(-0.18f, 0.45f, sun_elev);
        float twi_k    = clampf(1.0f - fabsf(sun_elev + 0.04f) * 3.1f, 0.0f, 1.0f);

        float px_sky = -s_p.tilt_x * 9.5f, py_sky = -s_p.tilt_y * 9.5f;
        float sun_x  = SKY_CX + sinf(sun_ha) * 56.0f + px_sky * 0.78f;
        float sun_y  = SKY_CY - sun_elev * 54.0f - 8.0f + py_sky * 0.78f;
        bool  show_sun = (sun_elev > -0.22f);

        /* Huge 3D Cratered Moon (r=21.5px = 43px diameter!):
         * Center-stage at night, gracefully sharing the panoramic dome opposite the Sun during daytime! */
        float moon_rel = sinf(sun_ha - s_p.moon_phase * 2.0f * PI_F);
        float night_mx = SKY_CX + clampf(moon_rel * 44.0f, -46.0f, 46.0f);
        float day_mx   = SKY_CX + ((sun_x < SKY_CX) ? 44.0f : -44.0f);
        float moon_x   = night_mx * (1.0f - day_k) + day_mx * day_k + px_sky * 0.85f;
        float moon_y   = (105.0f + fabsf(moon_x - SKY_CX) * 0.20f) + py_sky * 0.85f;
        const float moon_r = 21.0f;
        const float inv_mr = 1.0f / moon_r;

        /* Exact Jean Meeus 3D spherical Moon phase lighting vector! */
        float pa   = (s_p.moon_phase - 0.5f) * 2.0f * PI_F;
        float mlx  = -sinf(pa);
        float mlz  =  cosf(pa);

        /* Sky zenith & horizon atmosphere RGB */
        float zr = 7.0f  + 10.0f * day_k + 20.0f * twi_k;
        float zg = 15.0f + 38.0f * day_k + 22.0f * twi_k;
        float zb = 48.0f + 86.0f * day_k + 46.0f * twi_k;
        float hr = 16.0f + 26.0f * day_k + 152.0f * twi_k;
        float hg = 36.0f + 82.0f * day_k +  72.0f * twi_k;
        float hb = 92.0f + 120.0f * day_k + 22.0f * twi_k;

        /* 3-Lobed Sculpted 18K Gold Horizon Clouds framing y=135..156 */
        const float cl_x[3] = {SKY_CX - 54.0f, SKY_CX, SKY_CX + 54.0f};
        const float cl_y[3] = {SKY_BOT + 4.0f, SKY_BOT + 3.0f, SKY_BOT + 4.0f};
        const float cl_r[3] = {29.0f, 27.0f, 29.0f};

        for (int y = sy0; y < sy1; y++) {
            float fy = (float)y + 0.5f;
            float dy = fy - SKY_CY, dy2 = dy * dy;
            if (fy > SKY_BOT + 4.5f) continue;
            float ospan = (r_out + 1.0f) * (r_out + 1.0f) - dy2;
            if (ospan <= 0.0f) continue;
            float dx_o = sqrtf(ospan);
            int x0 = clampi((int)floorf(SKY_CX - dx_o), pw_xa[y], pw_xb[y]);
            int x1 = clampi((int)ceilf(SKY_CX + dx_o),  pw_xa[y], pw_xb[y]);
            uint16_t *row = B->px + (y - B->y0) * LW;

            /* Vertical sky gradient factor (0 = top zenith, 1 = cloud horizon) */
            float gy_t = clampf((fy - (SKY_CY - SKY_R)) * (1.0f / (SKY_R - 4.0f)), 0.0f, 1.0f);
            float gy2  = gy_t * gy_t;
            int sky_r0 = (int)(zr + (hr - zr) * gy2);
            int sky_g0 = (int)(zg + (hg - zg) * gy2);
            int sky_b0 = (int)(zb + (hb - zb) * gy2);

            float sdy = fy - sun_y,  sdy2 = sdy * sdy;
            float mdy = fy - moon_y, mdy2 = mdy * mdy;

            for (int x = x0; x < x1; x++) {
                float fx = (float)x + 0.5f;
                float dx = fx - SKY_CX;
                float r2 = dx * dx + dy2;
                if (r2 > (r_out + 0.8f) * (r_out + 0.8f)) continue;

                /* Bottom horizontal 18K gold sill bar (y = SKY_BOT .. SKY_BOT + 3.5) */
                if (fy >= SKY_BOT) {
                    if (r2 <= r_out2) {
                        float bs = clampf(0.76f - (fy - SKY_BOT) * 0.16f + (dx * s_lx) * 0.002f, 0.0f, 1.0f);
                        uint16_t bc = bs >= 0.5f ? lerp565(s_pal.metal_mid, s_pal.metal_hi, (bs - 0.5f) * 2.0f)
                                                 : lerp565(s_pal.metal_lo,  s_pal.metal_mid, bs * 2.0f);
                        float cov = clampf(SKY_BOT + 3.6f - fy, 0.0f, 1.0f);
                        row[x] = r3d_blend565(row[x], bc, (uint8_t)(252.0f * cov));
                    }
                    continue;
                }

                /* Curved 18K Gold Arch Bezel Rim (r_in .. r_out) */
                if (r2 >= (r_in - 0.6f) * (r_in - 0.6f)) {
                    float r = sqrtf(r2);
                    if (r > r_out + 0.7f) continue;
                    float cov = fminf(clampf(r - (r_in - 0.6f), 0.0f, 1.0f),
                                      clampf(r_out + 0.6f - r, 0.0f, 1.0f));
                    float invr = 1.0f / (r + 1e-4f);
                    float rim_t = (r - r_in) / (r_out - r_in);
                    float ndl = clampf(0.52f + (dx * invr * s_lx + dy * invr * s_ly) * 0.45f
                                       + (1.0f - fabsf(rim_t - 0.42f) * 2.0f) * 0.22f, 0.0f, 1.0f);
                    uint16_t bc = ndl >= 0.5f ? lerp565(s_pal.metal_mid, s_pal.metal_hi, (ndl - 0.5f) * 2.0f)
                                              : lerp565(s_pal.metal_lo,  s_pal.metal_mid, ndl * 2.0f);
                    row[x] = r3d_blend565(row[x], bc, (uint8_t)(252.0f * cov));
                    if (r >= r_in + 0.3f) continue;
                }

                /* 1. Atmospheric Sky Pixel + Soft Solar Corona Halo */
                int cr = sky_r0, cg = sky_g0, cb = sky_b0;
                if (show_sun) {
                    float sdx = fx - sun_x;
                    float sd2 = sdx * sdx + sdy2;
                    if (sd2 < 34.0f * 34.0f) {
                        float sd = sqrtf(sd2);
                        float halo = clampf(1.0f - sd * (1.0f / 34.0f), 0.0f, 1.0f);
                        float h2 = halo * halo;
                        cr += (int)(125.0f * h2);
                        cg += (int)(92.0f  * h2);
                        cb += (int)(26.0f  * h2);
                        /* 12 Sculpted 24K Gold Solar Rays (r=13.5..24.5) */
                        if (sd >= 13.0f && sd <= 24.5f) {
                            float sa = fast_atan2f(sdy, sdx);
                            float rp = sa * (12.0f / (2.0f * PI_F));
                            float rf = fabsf((rp - floorf(rp)) - 0.5f);
                            float ray_len = (((int)floorf(rp + 24.0f)) & 1) ? 24.0f : 19.5f;
                            if (sd < ray_len && rf < 0.22f) {
                                float rk = (1.0f - rf * (1.0f / 0.22f)) * smoothstep(ray_len, 14.0f, sd);
                                cr += (int)(175.0f * rk);
                                cg += (int)(145.0f * rk);
                                cb += (int)(45.0f  * rk);
                            }
                        }
                        /* Gleaming 24K Sculpted Sun Core (r <= 14.0px) */
                        if (sd <= 14.6f) {
                            float scov = clampf(14.5f - sd, 0.0f, 1.0f);
                            float u = clampf(1.0f - sd * (1.0f / 14.5f), 0.0f, 1.0f);
                            int sr = 248 + (int)(7 * u);
                            int sg = 186 + (int)(66 * u);
                            int sb = 46  + (int)(152 * u * u);
                            cr = (int)(cr * (1.0f - scov) + sr * scov);
                            cg = (int)(cg * (1.0f - scov) + sg * scov);
                            cb = (int)(cb * (1.0f - scov) + sb * scov);
                        }
                    }
                }

                /* 2. Huge 3D Cratered Golden Moon (43px diameter!) with Exact Jean Meeus Phase Shadow! */
                {
                    float mdx = fx - moon_x;
                    float md2 = mdx * mdx + mdy2;
                    if (md2 <= (moon_r + 1.0f) * (moon_r + 1.0f)) {
                        float md = sqrtf(md2);
                        float mcov = clampf(moon_r + 0.6f - md, 0.0f, 1.0f);
                        float nx = mdx * inv_mr;
                        float ny = mdy * inv_mr;
                        float nz2 = 1.0f - nx * nx - ny * ny;
                        float nz = nz2 > 0.0f ? sqrtf(nz2) : 0.0f;

                        /* Realistic 3D lunar maria craters (Imbrium, Serenitatis, Tranquillitatis, Procellarum, Tycho) */
                        float mar = 1.0f;
                        float c1 = (nx + 0.24f) * (nx + 0.24f) + (ny + 0.22f) * (ny + 0.22f);
                        float c2 = (nx - 0.28f) * (nx - 0.28f) + (ny + 0.14f) * (ny + 0.14f);
                        float c3 = (nx - 0.16f) * (nx - 0.16f) + (ny - 0.24f) * (ny - 0.24f);
                        float c4 = (nx + 0.42f) * (nx + 0.42f) + (ny - 0.06f) * (ny - 0.06f);
                        float c5 = (nx + 0.04f) * (nx + 0.04f) + (ny - 0.56f) * (ny - 0.56f);
                        if (c1 < 0.09f) mar -= 0.17f * (1.0f - c1 * (1.0f / 0.09f));
                        if (c2 < 0.06f) mar -= 0.15f * (1.0f - c2 * (1.0f / 0.06f));
                        if (c3 < 0.05f) mar -= 0.13f * (1.0f - c3 * (1.0f / 0.05f));
                        if (c4 < 0.08f) mar -= 0.14f * (1.0f - c4 * (1.0f / 0.08f));
                        if (c5 < 0.025f) mar += 0.10f * (1.0f - c5 * (1.0f / 0.025f));

                        /* Exact phase illumination + smooth penumbra across lunar terminator + cobalt earthshine */
                        float ndl_m = nx * mlx + nz * mlz;
                        float lit = smoothstep(-0.08f, 0.26f, ndl_m);
                        float limb = 0.68f + 0.32f * nz;
                        float br = (0.14f + 0.86f * lit) * mar * limb;
                        int mr = (int)(26.0f + 230.0f * br);
                        int mg = (int)(40.0f + 206.0f * br);
                        int mb = (int)(86.0f + 106.0f * br);
                        cr = (int)(cr * (1.0f - mcov) + mr * mcov);
                        cg = (int)(cg * (1.0f - mcov) + mg * mcov);
                        cb = (int)(cb * (1.0f - mcov) + mb * mcov);
                    }
                }

                uint16_t sky_px = r3d_rgb565(cr, cg, cb);

                /* Subtle recessed top-arch inner shadow vignette */
                if (r2 > (r_in - 7.5f) * (r_in - 7.5f)) {
                    float r = sqrtf(r2);
                    float vk = clampf(1.0f - (r - (r_in - 7.5f)) * 0.065f, 0.52f, 1.0f);
                    sky_px = mul_rgb565(sky_px, vk);
                }

                /* 3. Sculpted 3-Lobed 18K Gold Horizon Clouds + Soft Cast Shadow onto Sky/Sun/Moon! */
                float d_cloud = 100.0f;
                for (int ci = 0; ci < 3; ci++) {
                    float cx_d = fx - cl_x[ci], cy_d = fy - cl_y[ci];
                    float dc = sqrtf(cx_d * cx_d + cy_d * cy_d) - cl_r[ci];
                    if (dc < d_cloud) d_cloud = dc;
                }
                if (fy > SKY_BOT - 10.0f) {
                    float d_bar = (SKY_BOT - 10.0f) - fy;
                    if (d_bar < d_cloud) d_cloud = d_bar;
                }

                if (d_cloud < 2.4f) {
                    if (d_cloud > 0.6f) {
                        sky_px = mul_rgb565(sky_px, 0.56f + (d_cloud - 0.6f) * 0.24f);
                        row[x] = sky_px;
                    } else {
                        float cov = clampf((0.6f - d_cloud) * 0.85f, 0.0f, 1.0f);
                        float edge_hi = smoothstep(2.4f, 0.2f, fabsf(d_cloud));
                        float sh = clampf(0.48f + (dx * s_lx + dy * s_ly) * 0.006f + edge_hi * 0.40f, 0.0f, 1.0f);
                        uint16_t mc = sh >= 0.5f ? lerp565(s_pal.metal_mid, s_pal.metal_hi, (sh - 0.5f) * 2.0f)
                                                 : lerp565(s_pal.metal_lo,  s_pal.metal_mid, sh * 2.0f);
                        row[x] = r3d_blend565(sky_px, mc, (uint8_t)(252.0f * cov));
                    }
                } else {
                    row[x] = sky_px;
                }
            }
        }

        /* B. 34 Sparkling Multi-Size Golden & Diamond Horological Stars inside the Panoramic Sky Dome! */
        static const int8_t STARS[34][3] = {
            {-72,-34,2}, {-58,-52,3}, {-40,-66,2}, {-18,-74,3}, {  2,-78,2}, { 22,-74,3},
            { 44,-66,2}, { 62,-50,3}, { 74,-32,2}, {-64,-22,1}, {-46,-40,2}, {-26,-56,1},
            { -6,-62,2}, { 14,-58,1}, { 34,-48,2}, { 54,-36,1}, { 68,-18,2}, {-52,-14,1},
            {-34,-28,2}, {-14,-44,1}, {  8,-42,2}, { 28,-32,1}, { 46,-22,2}, {-76,-14,1},
            {-66,-42,1}, {-32,-70,1}, { 32,-70,1}, { 66,-40,1}, {-16,-24,1}, { 18,-22,1},
            {-42,-16,1}, { 40,-16,1}, {  0,-68,2}, { 58,-24,1}
        };
        float star_vis = 0.45f + 0.55f * (1.0f - day_k); /* Full brilliant night stars + subtle zenith stars by day! */
        uint16_t st_gold = r3d_rgb565(255, 236, 154);
        uint16_t st_wht  = r3d_rgb565(244, 250, 255);
        for (int si = 0; si < 34; si++) {
            float sx = SKY_CX + (float)STARS[si][0] + px_sky;
            float sy = SKY_CY + (float)STARS[si][1] + py_sky;
            if (sy < B->y0 - 4 || sy > B->y1 + 4 || sy > SKY_BOT - 18.0f) continue;
            float ddx = sx - SKY_CX, ddy = sy - SKY_CY;
            if (ddx * ddx + ddy * ddy > (SKY_R - 4.0f) * (SKY_R - 4.0f)) continue;
            /* Skip stars hidden behind Moon or Sun orbs */
            if ((sx - moon_x) * (sx - moon_x) + (sy - moon_y) * (sy - moon_y) < (moon_r + 3.0f) * (moon_r + 3.0f)) continue;
            if (show_sun && (sx - sun_x) * (sx - sun_x) + (sy - sun_y) * (sy - sun_y) < 19.0f * 19.0f) continue;

            int sz = STARS[si][2];
            uint16_t scol = (si & 1) ? st_gold : st_wht;
            uint8_t  salp = (uint8_t)((sz >= 3 ? 250.0f : (sz == 2 ? 220.0f : 175.0f)) * star_vis);
            if (sz >= 3) {
                /* Crisp 4-point sparkling horological diamond star! */
                draw_line_buf(B->px, B->y0, B->y1, sx - 3.6f, sy, sx + 3.6f, sy, 0.55f, scol, salp);
                draw_line_buf(B->px, B->y0, B->y1, sx, sy - 3.6f, sx, sy + 3.6f, 0.55f, scol, salp);
                r3d_fill_circle_aa(B, sx, sy, 1.35f, st_wht, salp);
            } else if (sz == 2) {
                draw_line_buf(B->px, B->y0, B->y1, sx - 2.3f, sy, sx + 2.3f, sy, 0.45f, scol, salp);
                draw_line_buf(B->px, B->y0, B->y1, sx, sy - 2.3f, sx, sy + 2.3f, 0.45f, scol, salp);
            } else {
                r3d_fill_circle_aa(B, sx, sy, 1.0f, scol, salp);
            }
        }

        /* C. Crisp Engraved MOON % (or Active CHRONO 00:14) right on the Sculpted 18K Gold Horizon Cloud! */
        if (B->y1 > 142 && B->y0 < 156) {
            char hbuf[18];
            if (s_p.chrono_active) {
                int cs = (int)floorf(s_p.chrono_sec);
                snprintf(hbuf, sizeof(hbuf), "CHRONO %02d:%02d", (cs / 60) % 60, cs % 60);
                draw_micro_text_buf(B->px, B->y0, B->y1, (int)SKY_CX, 149, hbuf, 1, r3d_rgb565(175, 18, 22), 252);
            } else {
                snprintf(hbuf, sizeof(hbuf), "MOON %d%%", clampi(s_p.moon_illum_pct, 0, 100));
                draw_micro_text_buf(B->px, B->y0, B->y1, (int)SKY_CX, 149, hbuf, 1, r3d_rgb565(12, 22, 48), 245);
            }
        }
    }

    /* Twin Semi-Transparent Smoked-Crystal Day & Month Windows tucked cleanly under the Grand Celestial Arch! */
    int px_cal = (int)roundf(-s_p.tilt_x * 2.8f);
    int py_cal = (int)roundf(-s_p.tilt_y * 2.8f);
    if (B->y1 > 160 && B->y0 < 185) {
        r3d_fill_rrect_aa(B, 187, 164, 229, 183, 3.2f, r3d_rgb565(3, 5, 9), 95);
        r3d_fill_rrect_aa(B, 240, 164, 282, 183, 3.2f, r3d_rgb565(3, 5, 9), 95);
        r3d_fill_rrect_aa(B, 185, 162, 226, 180, 3.0f, s_pal.win_bg, 172);
        r3d_stroke_rrect_aa(B, 185, 162, 226, 180, 3.0f, 1.4f, s_pal.metal_hi, 242);
        r3d_fill_rrect_aa(B, 238, 162, 279, 180, 3.0f, s_pal.win_bg, 172);
        r3d_stroke_rrect_aa(B, 238, 162, 279, 180, 3.0f, 1.4f, s_pal.metal_hi, 242);
        draw_micro_text_buf(B->px, B->y0, B->y1, 206 + px_cal, 171 + py_cal,
                            astro_wday_name(s_p.wday_num), 2, s_pal.win_fg, 252);
        draw_micro_text_buf(B->px, B->y0, B->y1, 259 + px_cal, 171 + py_cal,
                            astro_month_name(s_p.month_num), 2, s_pal.win_fg, 252);
    }

    /* 4:30 Translucent Smoked-Crystal Date Window floating OVER the spinning 30T Rose-Gold Calendar Gear! */
    if (B->y1 > (int)(DATE_CY - 14) && B->y0 < (int)(DATE_CY + 16)) {
        r3d_fill_rrect_aa(B, DATE_CX - 15, DATE_CY - 8, DATE_CX + 20, DATE_CY + 14, 3.8f, r3d_rgb565(3, 5, 9), 110);
        r3d_fill_rrect_aa(B, DATE_CX - 17, DATE_CY - 11, DATE_CX + 17, DATE_CY + 11, 3.5f, s_pal.win_bg, 170);
        r3d_stroke_rrect_aa(B, DATE_CX - 17, DATE_CY - 11, DATE_CX + 17, DATE_CY + 11, 3.5f, 1.6f, s_pal.metal_hi, 245);
        char dbuf[6];
        snprintf(dbuf, sizeof(dbuf), "%02d", s_p.day_num);
        draw_micro_text_buf(B->px, B->y0, B->y1, (int)DATE_CX + px_cal, (int)DATE_CY + py_cal,
                            dbuf, 2, s_pal.win_fg, 254);
    }

    /* 7:30 ALWAYS-VISIBLE LUXURY BATTERY POWER-RESERVE COMPLICATION (mirrors 4:30 Date Window cleanly below 9:00 sub-dial!) */
    if (B->y1 > 298 && B->y0 < 334) {
        bool has_bat = (s_p.bat_valid && s_p.bat_present && s_p.bat_pct >= 0);
        int  pct     = has_bat ? clampi(s_p.bat_pct, 0, 100) : 100;
        bool low_bat = has_bat && (pct <= 20) && !s_p.bat_charging;
        uint16_t b_col = s_p.bat_charging ? r3d_rgb565(76, 238, 142)
                       : (low_bat         ? r3d_rgb565(255, 76, 68)
                       : (!has_bat && s_p.bat_usb ? r3d_rgb565(96, 218, 255) : s_pal.metal_hi));

        r3d_fill_rrect_aa(B, 126, 303, 184, 331, 4.2f, r3d_rgb565(3, 5, 9), 115);
        r3d_fill_rrect_aa(B, 124, 300, 181, 328, 4.0f, s_pal.win_bg, 180);
        r3d_stroke_rrect_aa(B, 124, 300, 181, 328, 4.0f, 1.5f,
                            (low_bat || s_p.bat_charging) ? b_col : s_pal.metal_hi, 245);

        char bbuf[12];
        if (has_bat) {
            snprintf(bbuf, sizeof(bbuf), "%s%d%%", s_p.bat_charging ? "CHG " : "BAT ", pct);
        } else if (s_p.bat_usb) {
            snprintf(bbuf, sizeof(bbuf), "USB PWR");
        } else {
            snprintf(bbuf, sizeof(bbuf), "BAT --");
        }
        draw_micro_text_buf(B->px, B->y0, B->y1, 152, 308, bbuf, 1,
                            (low_bat || s_p.bat_charging) ? b_col : s_pal.win_fg, 252);

        /* Luxury 5-Segment Power-Reserve Battery Bar + Right Positive Terminal Nub (y=316..324) */
        r3d_stroke_rrect_aa(B, 130, 316, 172, 324, 1.8f, 1.0f, s_pal.metal_mid, 220);
        r3d_fill_rrect_aa(B, 172, 318, 175, 322, 0.8f, s_pal.metal_hi, 235);
        int lit = has_bat ? ((pct + 10) / 20) : 5;
        if (has_bat && pct > 0 && lit < 1) lit = 1;
        if (lit > 5) lit = 5;
        for (int k = 0; k < 5; k++) {
            float sx0 = 132.5f + (float)k * 7.6f;
            bool on = (k < lit);
            r3d_fill_rrect_aa(B, sx0, 317.8f, sx0 + 6.0f, 322.2f, 1.0f,
                              on ? b_col : r3d_rgb565(36, 44, 62), on ? 245 : 140);
        }
    }
}

/* 4. 6:00 Integrated Openworked Escapement, 4 Hz Balance Wheel & Tourbillon Bridge (True Gyro Parallax!) */
static void IRAM_ATTR render_open_heart_band(const band_t *B)
{
    int hy0 = clampi((int)floorf(HEART_CY - HEART_R - 2.0f), B->y0, B->y1);
    int hy1 = clampi((int)ceilf(HEART_CY + HEART_R + 2.0f),  B->y0, B->y1);
    if (hy0 >= hy1) return;

    /* Layer gyro parallax offsets (deepest gear layer shifts most -> real 3D mechanical depth!) */
    float p_deep_x = -s_p.tilt_x * 12.0f, p_deep_y = -s_p.tilt_y * 12.0f;
    float p_mid_x  = -s_p.tilt_x * 7.5f,  p_mid_y  = -s_p.tilt_y * 7.5f;
    float p_bal_x  = -s_p.tilt_x * 4.5f,  p_bal_y  = -s_p.tilt_y * 4.5f;
    float p_brg_x  = -s_p.tilt_x * 2.0f,  p_brg_y  = -s_p.tilt_y * 2.0f;
    const float CR = 164.2f;

    /* B. Deep Meshing Fine-Toothed Gears (32T Brushed Brass Fourth Wheel & 26T Steel Intermediate!) */
    uint16_t br_hi = r3d_rgb565(242, 206, 118), br_mid = r3d_rgb565(180, 134, 52), br_lo = r3d_rgb565(84, 54, 16);
    uint16_t st_hi = r3d_rgb565(224, 232, 244), st_mid = r3d_rgb565(148, 158, 174), st_lo = r3d_rgb565(66, 74, 88);
    draw_fine_gear_aa(B, HEART_CX + 26.0f + p_deep_x, HEART_CY + 14.0f + p_deep_y,
                      6.5f, 22.0f, 28.0f, 33.5f, 32, 5, false, s_p.ang_gear_fourth,
                      br_hi, br_mid, br_lo, VIEW_CX, VIEW_CY, CR);
    draw_fine_gear_aa(B, HEART_CX - 28.0f + p_deep_x, HEART_CY + 14.0f + p_deep_y,
                      5.5f, 18.0f, 23.0f, 28.0f, 26, 5, false, s_p.ang_gear_third,
                      st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);

    /* C. Middle 15-Tooth Club-Tooth Swiss Escape Wheel + Rocking Pallet Fork w/ Twin Ruby Stones */
    draw_fine_gear_aa(B, HEART_CX - 22.0f + p_mid_x, HEART_CY - 16.0f + p_mid_y,
                      4.2f, 12.0f, 15.0f, 20.5f, 15, 4, true, s_p.ang_escape,
                      st_hi, st_mid, st_lo, VIEW_CX, VIEW_CY, CR);
    {
        float pfx = HEART_CX - 6.0f + p_mid_x, pfy = HEART_CY - 18.0f + p_mid_y;
        float ca = cosf(s_p.ang_pallet), sa = sinf(s_p.ang_pallet);
        draw_line_buf(B->px, B->y0, B->y1, pfx, pfy, pfx - 13.0f * ca, pfy - 13.0f * sa, 1.3f, st_hi, 235);
        draw_line_buf(B->px, B->y0, B->y1, pfx, pfy, pfx + 10.0f * ca, pfy + 8.0f * sa,  1.2f, st_mid, 235);
        r3d_fill_circle_aa(B, pfx - 13.0f * ca, pfy - 13.0f * sa, 2.2f, r3d_rgb565(245, 42, 82), 245);
    }

    /* D. 4 Hz Oscillating Free-Sprung 24K Gold Balance Wheel + LIVE GYROSCOPE GIMBAL RING (Zenith Zero-G style!) */
    float bcx = HEART_CX + p_bal_x, bcy = HEART_CY + p_bal_y;
    /* Outer Gyroscope-Leveled Gyrotourbillon Gimbal Ring (rotates live with physical gravity / gyro position!) */
    {
        float g_ang = PI_F * 0.5f - s_p.ang_rotor;
        float gx = cosf(g_ang), gy = sinf(g_ang);
        draw_bevel_ring_buf(B->px, B->y0, B->y1, bcx, bcy, 39.0f, 43.2f,
                            s_pal.bridge_hi, s_pal.bridge_mid, s_pal.bridge_lo, s_lx, s_ly);
        /* Twin opposing Gimbal Pivot Trunnions + Gravity-Seeking Ruby Index Pointer! */
        draw_line_buf(B->px, B->y0, B->y1, bcx + gx * 34.0f, bcy + gy * 34.0f,
                      bcx + gx * 45.0f, bcy + gy * 45.0f, 2.2f, s_pal.metal_hi, 248);
        draw_line_buf(B->px, B->y0, B->y1, bcx - gx * 34.0f, bcy - gy * 34.0f,
                      bcx - gx * 45.0f, bcy - gy * 45.0f, 2.2f, s_pal.metal_hi, 248);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, bcx + gx * 41.2f, bcy + gy * 41.2f, 2.6f, 4.4f, s_lx, s_ly);
        draw_blued_screw_buf(B->px, B->y0, B->y1, bcx - gx * 41.2f, bcy - gy * 41.2f, 3.2f, g_ang, s_lx, s_ly);
    }
    draw_bevel_ring_buf(B->px, B->y0, B->y1, bcx, bcy, 29.5f, 35.0f,
                        r3d_rgb565(255, 236, 150), r3d_rgb565(218, 168, 62), r3d_rgb565(116, 78, 22), s_lx, s_ly);
    for (int s = 0; s < 3; s++) {
        float a = s_p.ang_balance + ((float)s / 3.0f) * 2.0f * PI_F;
        draw_line_buf(B->px, B->y0, B->y1,
                      bcx + cosf(a) * 6.0f,  bcy + sinf(a) * 6.0f,
                      bcx + cosf(a) * 30.5f, bcy + sinf(a) * 30.5f,
                      1.45f, r3d_rgb565(228, 182, 78), 245);
    }
    for (int w = 0; w < 8; w++) {
        float a = s_p.ang_balance + ((float)w / 8.0f) * 2.0f * PI_F + 0.25f;
        float wx = bcx + cosf(a) * 36.2f, wy = bcy + sinf(a) * 36.2f;
        if (hypotf(wx - HEART_CX, wy - HEART_CY) < HEART_R - 1.5f) {
            r3d_fill_circle_aa(B, wx, wy, 2.0f, r3d_rgb565(255, 232, 142), 248);
        }
    }
    /* Delicate Concentric Breathing Thermal-Blued Steel Breguet Overcoil Hairspring (112 silky segments!) */
    {
        float breathe = 1.0f + 0.085f * sinf(s_p.ang_balance);
        uint16_t c_hair = r3d_rgb565(76, 158, 255);
        const int nseg = 112;
        float px0 = bcx, py0 = bcy;
        for (int i = 0; i <= nseg; i++) {
            float u = (float)i / (float)nseg;
            float a = u * 3.85f * 2.0f * PI_F + s_p.ang_balance * 0.22f;
            float r = (6.5f + u * 18.2f) * breathe;
            float px1 = bcx + cosf(a) * r, py1 = bcy + sinf(a) * r;
            if (i > 0) draw_line_buf(B->px, B->y0, B->y1, px0, py0, px1, py1, 0.52f, c_hair, 218);
            px0 = px1; py0 = py1;
        }
    }

    /* E. Single Ultra-Refined Sculpted Hand-Beveled Tourbillon Balance Bridge + Ruby Chaton + 2 Blued Screws! */
    float br_cx = HEART_CX + p_brg_x, br_cy = HEART_CY + p_brg_y;
    if (B->y1 > (int)(br_cy - 16) && B->y0 < (int)(br_cy + 16)) {
        /* Cast drop shadow onto balance wheel below */
        draw_line_buf(B->px, B->y0, B->y1, br_cx - 46, br_cy + 3.0f, br_cx + 46, br_cy + 3.0f, 5.2f, r3d_rgb565(4, 6, 10), 110);
        /* Tapered twin-arm bridge spanning cleanly to the beveled aperture rim */
        float qL_x[4] = {br_cx - 48, br_cx - 10, br_cx - 10, br_cx - 48};
        float qL_y[4] = {br_cy - 5.5f, br_cy - 3.6f, br_cy + 3.6f, br_cy + 5.5f};
        float qR_x[4] = {br_cx + 10, br_cx + 48, br_cx + 48, br_cx + 10};
        float qR_y[4] = {br_cy - 3.6f, br_cy - 5.5f, br_cy + 5.5f, br_cy + 3.6f};
        draw_quad_aa(B, qL_x, qL_y, s_pal.bridge_mid, 250);
        draw_quad_aa(B, qR_x, qR_y, s_pal.bridge_mid, 250);
        /* Gleaming hand-beveled Anglage top highlight edges */
        draw_line_buf(B->px, B->y0, B->y1, br_cx - 47, br_cy - 5.0f, br_cx - 10, br_cy - 3.4f, 0.8f, s_pal.bridge_hi, 245);
        draw_line_buf(B->px, B->y0, B->y1, br_cx + 10, br_cy - 3.4f, br_cx + 47, br_cy - 5.0f, 0.8f, s_pal.bridge_hi, 245);
        draw_line_buf(B->px, B->y0, B->y1, br_cx - 47, br_cy + 5.0f, br_cx - 10, br_cy + 3.4f, 0.8f, s_pal.bridge_lo, 220);
        draw_line_buf(B->px, B->y0, B->y1, br_cx + 10, br_cy + 3.4f, br_cx + 47, br_cy + 5.0f, 0.8f, s_pal.bridge_lo, 220);
        /* Center circular bearing boss + glowing Pigeon-Blood Ruby Incabloc Jewel in 24K Gold Chaton! */
        r3d_fill_circle_aa(B, br_cx, br_cy, 11.5f, s_pal.bridge_mid, 252);
        r3d_stroke_circle_aa(B, br_cx, br_cy, 11.2f, 1.3f, s_pal.bridge_hi, 240);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, br_cx, br_cy, 5.2f, 8.4f, s_lx, s_ly);
        /* Two slotted thermal-blued bridge mounting screws */
        draw_blued_screw_buf(B->px, B->y0, B->y1, br_cx - 38.0f, br_cy, 4.4f, 0.5f, s_lx, s_ly);
        draw_blued_screw_buf(B->px, B->y0, B->y1, br_cx + 38.0f, br_cy, 4.4f, 1.8f, s_lx, s_ly);
    }
}

/* 5. Sculpted Diamond-Cut 3D Dauphine Hand (Distinct High-Contrast Facets, Super-LumiNova & 2-Pass Gyro Shadow!) */
static void IRAM_ATTR draw_dauphine_hand(const band_t *B, float cx, float cy, float ang,
                                         float tail, float tip, float hw_base,
                                         uint16_t c_hi, uint16_t c_mid, uint16_t c_lo,
                                         uint16_t c_lume, float sh_scale)
{
    float dx = sinf(ang), dy = -cosf(ang);
    float px = cosf(ang), py = sinf(ang);

    /* Quick band reject (with generous margin for elevated 2-layer gyro drop shadow!) */
    float y_a = cy + dy * tip, y_b = cy - dy * tail;
    float miny = fminf(y_a, y_b) - hw_base - 18.0f;
    float maxy = fmaxf(y_a, y_b) + hw_base + 18.0f;
    if (maxy < B->y0 || miny > B->y1) return;

    /* 1. Lush 2-Pass Floating Gyro-Shifted Drop Shadow (soft ambient penumbra + crisp dark umbra!) */
    float scx_p = cx + s_sh_x * sh_scale * 1.28f, scy_p = cy + s_sh_y * sh_scale * 1.28f;
    float scx_u = cx + s_sh_x * sh_scale * 0.90f, scy_u = cy + s_sh_y * sh_scale * 0.90f;
    draw_line_buf(B->px, B->y0, B->y1,
                  scx_p - dx * (tail * 0.85f), scy_p - dy * (tail * 0.85f),
                  scx_p + dx * (tip * 0.97f),  scy_p + dy * (tip * 0.97f),
                  hw_base * 0.92f, r3d_rgb565(2, 4, 8), 76);
    draw_line_buf(B->px, B->y0, B->y1,
                  scx_u - dx * (tail * 0.86f), scy_u - dy * (tail * 0.86f),
                  scx_u + dx * (tip * 0.96f),  scy_u + dy * (tip * 0.96f),
                  hw_base * 0.62f, r3d_rgb565(2, 3, 6), 162);

    /* 2. Crisp dark hairline under-bevel so bright hands pop sharply over spinning gold/steel gears! */
    float tx = cx + dx * tip, ty = cy + dy * tip;
    float bx = cx - dx * tail, by = cy - dy * tail;
    float mx = cx + dx * (tip * 0.08f), my = cy + dy * (tip * 0.08f);
    if (hw_base >= 4.0f) {
        float rim = hw_base + 1.15f;
        float qxB[4] = {bx - px * (rim * 0.44f), mx - px * rim, tx + dx * 1.0f, mx + px * rim};
        float qyB[4] = {by - py * (rim * 0.44f), my - py * rim, ty + dy * 1.0f, my + py * rim};
        draw_quad_aa(B, qxB, qyB, r3d_rgb565(8, 10, 14), 170);
    }

    /* 3. Dynamic gyro specular brightness on Left vs Right 3D angled bevel planes! */
    float nl = clampf(0.54f + (-px * s_lx - py * s_ly) * 0.56f, 0.0f, 1.0f);
    float nr = clampf(0.54f + ( px * s_lx + py * s_ly) * 0.56f, 0.0f, 1.0f);
    uint16_t cL = nl >= 0.5f ? lerp565(c_mid, c_hi, (nl - 0.5f) * 2.0f)
                             : lerp565(c_lo,  c_mid, nl * 2.0f);
    uint16_t cR = nr >= 0.5f ? lerp565(c_mid, c_hi, (nr - 0.5f) * 2.0f)
                             : lerp565(c_lo,  c_mid, nr * 2.0f);

    /* Left beveled facet quad */
    float qxL[4] = {bx, tx, mx - px * hw_base, bx - px * (hw_base * 0.42f)};
    float qyL[4] = {by, ty, my - py * hw_base, by - py * (hw_base * 0.42f)};
    draw_quad_aa(B, qxL, qyL, cL, 254);

    /* Right beveled facet quad */
    float qxR[4] = {bx, tx, mx + px * hw_base, bx + px * (hw_base * 0.42f)};
    float qyR[4] = {by, ty, my + py * hw_base, by + py * (hw_base * 0.42f)};
    draw_quad_aa(B, qxR, qyR, cR, 254);

    /* 4. Crisp Luminous Super-LumiNova Center Inlay Stripe for Instant Glance Legibility! */
    if (c_lume != 0) {
        draw_line_buf(B->px, B->y0, B->y1,
                      cx + dx * (tip * 0.22f), cy + dy * (tip * 0.22f),
                      cx + dx * (tip * 0.76f), cy + dy * (tip * 0.76f),
                      hw_base * 0.28f, c_lume, 242);
    }
}

/* 6. Needle-Sharp High-Contrast Racing Crimson Chronograph / Live Seconds Lancet + Arrow Tip & Deep Shadow! */
static void IRAM_ATTR draw_chrono_needle(const band_t *B, float ang)
{
    float dx = sinf(ang), dy = -cosf(ang);
    float px = cosf(ang), py = sinf(ang);
    float tip = 193.0f, tail = 44.0f;

    /* Elevated 2-pass floating drop shadow (highest floating hand above Minute & Hour!) */
    float scx_p = VIEW_CX + s_sh_x * 1.48f, scy_p = VIEW_CY + s_sh_y * 1.48f;
    float scx_u = VIEW_CX + s_sh_x * 1.18f, scy_u = VIEW_CY + s_sh_y * 1.18f;
    draw_line_buf(B->px, B->y0, B->y1,
                  scx_p - dx * tail, scy_p - dy * tail,
                  scx_p + dx * tip,  scy_p + dy * tip,
                  2.5f, r3d_rgb565(2, 4, 8), 68);
    draw_line_buf(B->px, B->y0, B->y1,
                  scx_u - dx * tail, scy_u - dy * tail,
                  scx_u + dx * tip,  scy_u + dy * tip,
                  1.5f, r3d_rgb565(2, 3, 6), 152);

    /* Slender vibrant racing-accent needle shaft */
    draw_line_buf(B->px, B->y0, B->y1,
                  VIEW_CX - dx * tail, VIEW_CY - dy * tail,
                  VIEW_CX + dx * tip,  VIEW_CY + dy * tip,
                  1.42f, s_pal.chrono_col, 254);
    /* Crisp specular highlight ridge */
    draw_line_buf(B->px, B->y0, B->y1,
                  VIEW_CX, VIEW_CY,
                  VIEW_CX + dx * (tip * 0.78f), VIEW_CY + dy * (tip * 0.78f),
                  0.52f, s_pal.chrono_hi, 190);

    /* Signature Chrono Spearhead / Arrow Pointer Tip near the 1/5-second railroad track (r=168..193)! */
    {
        float ax = VIEW_CX + dx * 193.0f, ay = VIEW_CY + dy * 193.0f;
        float bx = VIEW_CX + dx * 172.0f, by = VIEW_CY + dy * 172.0f;
        float qx[4] = {ax, bx - px * 3.8f, VIEW_CX + dx * 176.0f, bx + px * 3.8f};
        float qy[4] = {ay, by - py * 3.8f, VIEW_CY + dy * 176.0f, by + py * 3.8f};
        draw_quad_aa(B, qx, qy, s_pal.chrono_col, 254);
        draw_line_buf(B->px, B->y0, B->y1,
                      VIEW_CX + dx * 176.0f, VIEW_CY + dy * 176.0f,
                      VIEW_CX + dx * 187.0f, VIEW_CY + dy * 187.0f,
                      1.05f, r3d_rgb565(255, 252, 245), 245);
    }

    /* Classic hollow counterweight ring at -32 px */
    float rcx = VIEW_CX - dx * 32.0f, rcy = VIEW_CY - dy * 32.0f;
    r3d_stroke_circle_aa(B, rcx + s_sh_x * 1.15f, rcy + s_sh_y * 1.15f, 5.4f, 2.2f, r3d_rgb565(2, 4, 8), 110);
    r3d_stroke_circle_aa(B, rcx, rcy, 5.4f, 2.2f, s_pal.chrono_col, 252);

    /* Center polished stepped pinion boss + crimson jewel cap */
    r3d_fill_circle_aa(B, VIEW_CX + s_sh_x * 0.6f, VIEW_CY + s_sh_y * 0.6f, 8.6f, r3d_rgb565(2, 4, 8), 120);
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 8.2f, s_pal.metal_lo, 252);
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 6.6f, s_pal.metal_hi, 254);
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 3.4f, s_pal.chrono_col, 254);
}

/* 7. Exhibition Sapphire Caseback Live Mechanical Chronograph Caliber + Swinging Gyro Gold Rotor! */
static void IRAM_ATTR render_caseback_live_band(const band_t *B)
{
    uint16_t br_hi = r3d_rgb565(255, 226, 134), br_mid = r3d_rgb565(198, 148, 56), br_lo = r3d_rgb565(96, 64, 18);
    uint16_t st_hi = r3d_rgb565(240, 246, 255), st_mid = r3d_rgb565(166, 176, 194), st_lo = r3d_rgb565(78, 86, 102);

    /* Subtle gyro-parallax inside the deep mechanical cavities! */
    float px_g = -s_p.tilt_x * 4.0f, py_g = -s_p.tilt_y * 4.0f;

    /* 1. Exposed Fine-Toothed Chronograph Caliber Wheels inside the Sculpted Bridge Cutouts! */
    /* 10:30 36T Mainspring Barrel (visibly winds when gyro rotor swings!) */
    draw_fine_gear_aa(B, 150.0f + px_g, 158.0f + py_g, 11.5f, 35.0f, 44.0f, 50.5f, 36, 5, false, s_p.ang_gear_barrel,
                      br_hi, br_mid, br_lo, 150.0f, 158.0f, 52.5f);
    draw_ruby_chaton_buf(B->px, B->y0, B->y1, 150.0f + px_g, 158.0f + py_g, 4.5f, 7.6f, s_lx, s_ly);

    /* Center 40T Great Wheel + Chronograph Heart Cam Wheel */
    draw_fine_gear_aa(B, 232.0f + px_g * 0.5f, 232.0f + py_g * 0.5f, 11.5f, 34.0f, 43.0f, 49.5f, 40, 5, false, s_p.ang_gear_center,
                      br_hi, br_mid, br_lo, 232.0f, 232.0f, 51.0f);

    /* 8:00 28T Brushed Steel Train Wheel */
    draw_fine_gear_aa(B, 134.0f + px_g, 278.0f + py_g, 7.2f, 21.0f, 28.0f, 34.5f, 28, 5, false, s_p.ang_gear_third,
                      st_hi, st_mid, st_lo, 134.0f, 278.0f, 36.5f);
    draw_ruby_chaton_buf(B->px, B->y0, B->y1, 134.0f + px_g, 278.0f + py_g, 3.8f, 6.4f, s_lx, s_ly);

    /* 2:30 8-Pillar Thermal-Blued Steel Chronograph Column Wheel (indexes 1/8 turn on Start/Stop/Reset!) */
    {
        float ccx = 318.0f + px_g * 0.7f, ccy = 182.0f + py_g * 0.7f;
        draw_fine_gear_aa(B, ccx, ccy, 9.5f, 17.0f, 23.0f, 29.5f, 8, 4, false, s_p.ang_column,
                          r3d_rgb565(104, 182, 255), r3d_rgb565(34, 90, 204), r3d_rgb565(14, 38, 98),
                          318.0f, 182.0f, 34.5f);
        draw_blued_screw_buf(B->px, B->y0, B->y1, ccx, ccy, 5.4f, s_p.ang_column, s_lx, s_ly);
    }

    /* 3:45 Horizontal Chronograph Clutch Wheel + Animated Brushed Steel Coupling Yoke Lever! */
    {
        float shift = s_p.chrono_running ? -5.0f : 3.0f;
        float hcx = 322.0f + shift + px_g * 0.7f, hcy = 270.0f + shift * 0.55f + py_g * 0.7f;
        draw_fine_gear_aa(B, hcx, hcy, 6.8f, 17.0f, 23.0f, 29.0f, 26, 4, false,
                          s_p.chrono_running ? s_p.ang_sec_center * 2.0f : 0.4f,
                          br_hi, br_mid, br_lo, 322.0f, 270.0f, 33.5f);
        /* Sculpted steel chronograph coupling yoke linking Column Wheel -> Clutch -> Center Chronograph Wheel! */
        draw_line_buf(B->px, B->y0, B->y1, 296.0f, 206.0f, hcx, hcy, 3.6f, r3d_rgb565(4, 6, 10), 88);
        draw_line_buf(B->px, B->y0, B->y1, 295.0f, 204.0f, hcx, hcy, 3.0f, st_mid, 245);
        draw_line_buf(B->px, B->y0, B->y1, 295.0f, 203.0f, hcx, hcy - 1.2f, 0.9f, st_hi, 235);
        /* Horizontal Return Hammer Arm sweeping from 12:30 toward Center Wheel */
        draw_line_buf(B->px, B->y0, B->y1, 266.0f, 172.0f, 292.0f, 202.0f, 2.5f, st_mid, 240);
        draw_line_buf(B->px, B->y0, B->y1, 266.0f, 171.0f, 292.0f, 201.0f, 0.8f, st_hi, 230);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, hcx, hcy, 4.0f, 6.6f, s_lx, s_ly);
    }

    /* 6:00 Grand Oscillating Free-Sprung 24K Gold Balance Wheel + Silky Blued Hairspring + Sculpted Balance Cock! */
    {
        float bcx = 232.0f + px_g * 0.6f, bcy = 338.0f + py_g * 0.6f;
        draw_bevel_ring_buf(B->px, B->y0, B->y1, bcx, bcy, 46.0f, 53.5f,
                            br_hi, br_mid, br_lo, s_lx, s_ly);
        for (int s = 0; s < 3; s++) {
            float a = s_p.ang_balance + ((float)s / 3.0f) * 2.0f * PI_F;
            draw_line_buf(B->px, B->y0, B->y1, bcx + cosf(a) * 8, bcy + sinf(a) * 8,
                          bcx + cosf(a) * 47, bcy + sinf(a) * 47, 1.8f, br_mid, 248);
        }
        for (int w = 0; w < 8; w++) {
            float a = s_p.ang_balance + ((float)w / 8.0f) * 2.0f * PI_F + 0.2f;
            r3d_fill_circle_aa(B, bcx + cosf(a) * 55.2f, bcy + sinf(a) * 55.2f, 2.5f, br_hi, 248);
        }
        /* Ultra-Smooth 120-Segment Breguet Overcoil Thermal-Blued Hairspring */
        float breathe = 1.0f + 0.085f * sinf(s_p.ang_balance);
        float px0 = bcx, py0 = bcy;
        const int nseg = 120;
        for (int i = 0; i <= nseg; i++) {
            float u = (float)i / (float)nseg;
            float a = u * 4.25f * 2.0f * PI_F + s_p.ang_balance * 0.22f;
            float r = (8.5f + u * 25.5f) * breathe;
            float px1 = bcx + cosf(a) * r, py1 = bcy + sinf(a) * r;
            if (i > 0) draw_line_buf(B->px, B->y0, B->y1, px0, py0, px1, py1, 0.62f, r3d_rgb565(76, 158, 255), 228);
            px0 = px1; py0 = py1;
        }
        /* Sculpted Tapered Lange-Style Balance Cock + Blued Swan-Neck Micrometric Regulator! */
        draw_line_buf(B->px, B->y0, B->y1, 166.0f, 342.0f, bcx + 12.0f, bcy + 3.0f, 6.2f, r3d_rgb565(4, 6, 10), 105);
        float qx[4] = {162.0f, bcx, bcx, 162.0f};
        float qy[4] = {330.0f, bcy - 5.2f, bcy + 5.2f, 349.0f};
        draw_quad_aa(B, qx, qy, s_pal.bridge_mid, 252);
        draw_line_buf(B->px, B->y0, B->y1, 163.0f, 330.5f, bcx, bcy - 5.0f, 0.9f, s_pal.bridge_hi, 248);
        draw_line_buf(B->px, B->y0, B->y1, 163.0f, 348.5f, bcx, bcy + 5.0f, 0.9f, s_pal.bridge_lo, 225);
        /* Swan-neck blued steel regulator spring curving gracefully above balance jewel */
        r3d_draw_arc_aa(B, bcx - 16.0f, bcy - 6.0f, 15.0f, 1.5f, -155.0f, -18.0f, r3d_rgb565(88, 168, 255), 235);
        r3d_fill_circle_aa(B, bcx, bcy, 13.0f, s_pal.bridge_mid, 252);
        r3d_stroke_circle_aa(B, bcx, bcy, 12.6f, 1.4f, s_pal.bridge_hi, 245);
        draw_ruby_chaton_buf(B->px, B->y0, B->y1, bcx, bcy, 6.2f, 9.8f, s_lx, s_ly);
        draw_blued_screw_buf(B->px, B->y0, B->y1, 174.0f, 339.5f, 4.8f, 0.8f, s_lx, s_ly);
    }

    /* 2. LIVE QMI8658 GRAVITY & GYROSCOPE-DRIVEN 22K GOLD SKELETONIZED AUTOMATIC WINDING ROTOR!
     * Heavy chamfered 138-deg peripheral oscillating mass reaching right to the bezel-free crystal edge (r=170..222),
     * with radial guilloche sheen, 3 diamond-faceted tapered skeleton spokes & 7-ball ceramic bearing hub! */
    float rot_center = PI_F * 0.5f - s_p.ang_rotor; /* Screen coords: +Y is down = +PI/2 = 6:00! */
    float half_span  = 1.20f; /* ~138 deg graceful oscillating weight arc */
    float r_in = 170.0f, r_out = 222.0f, r_mid = 0.5f * (r_in + r_out);
    float rc = cosf(rot_center), rs = sinf(rot_center);
    float cos_hs = cosf(half_span);

    /* Rotor peripheral arc band scanline pass (hole-skipping + fast dot-product cone reject -> 5x faster!) */
    float r_in_s  = r_in - 9.0f,  r_in_s2  = r_in_s * r_in_s;
    float r_out_s = r_out + 9.0f, r_out_s2 = r_out_s * r_out_s;
    float r_in2   = r_in * r_in,  r_out2   = r_out * r_out;
    float dot_min = r_in * (cos_hs - 0.14f);
    for (int y = B->y0; y < B->y1; y++) {
        int xa = pw_xa[y], xb = pw_xb[y];
        if (xa >= xb) continue;
        float dy = (float)y + 0.5f - (float)VIEW_CY;
        float dy2 = dy * dy;
        float ospan = r_out_s2 - dy2;
        if (ospan <= 0.0f) continue;
        float dx_o = sqrtf(ospan);
        int x0 = clampi((int)floorf((float)VIEW_CX - dx_o), xa, xb);
        int x1 = clampi((int)ceilf((float)VIEW_CX + dx_o),  xa, xb);
        int hole0 = 0, hole1 = -1;
        float hspan = r_in_s2 - dy2;
        if (hspan > 1.0f) {
            float dx_h = sqrtf(hspan);
            hole0 = (int)ceilf((float)VIEW_CX - dx_h);
            hole1 = (int)floorf((float)VIEW_CX + dx_h);
        }
        float dy_rs = dy * rs;
        float sdy = dy - s_sh_y * 0.9f, sdy2 = sdy * sdy;
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x++) {
            if (x >= hole0 && x <= hole1) { x = hole1; continue; }
            float dx = (float)x + 0.5f - (float)VIEW_CX;
            /* Reject the non-rotor 220-deg side of the ring in 1 multiply + 1 add (ZERO sqrtf!) */
            float dot = dx * rc + dy_rs;
            if (dot < dot_min) continue;
            float r2 = dx * dx + dy2;
            if (r2 < r_in_s2 || r2 > r_out_s2) continue;
            float r = sqrtf(r2);
            float invr = 1.0f / (r + 1e-4f);
            float ca = dot * invr;

            /* Soft moving drop shadow cast underneath the heavy 22K gold rotor */
            if (r < r_in || r > r_out || ca < cos_hs) {
                float sdx = dx - s_sh_x * 0.9f;
                float sr2 = sdx * sdx + sdy2;
                if (sr2 >= r_in2 && sr2 <= r_out2) {
                    float sr = sqrtf(sr2);
                    if ((sdx * rc + sdy * rs) > cos_hs * sr) {
                        row[x] = mul_rgb565(row[x], 0.58f);
                    }
                }
            }

            if (r < r_in - 1.0f || r > r_out + 1.0f || ca < cos_hs - 0.025f) continue;
            float cov_r = clampf(fminf(r - r_in + 0.6f, r_out - r + 0.6f), 0.0f, 1.0f);
            float cov_a = clampf((ca - cos_hs) * 48.0f + 0.5f, 0.0f, 1.0f);
            float cov = fminf(cov_r, cov_a);
            if (cov < 0.02f) continue;

            /* Authentic Radial Cotes-de-Geneve + Fine Concentric Guilloche + Gleaming Chamfered Edges! */
            float ang_rel = fast_atan2f(-dx * rs + dy * rc, dot);
            float ray_p = ang_rel * 3.5f;
            float ray_f = ray_p - floorf(ray_p);
            float rays = 1.0f - 2.0f * fabsf(ray_f - 0.5f);
            float step_groove = (r > r_in + 13.0f && r < r_in + 15.5f) ? -0.22f : 0.0f;
            float edge = (r < r_in + 4.0f || r > r_out - 4.0f) ? 0.28f : 0.0f;
            float ndl = (dx * invr * s_lx + dy * invr * s_ly) * 0.44f;
            float sh = clampf(0.42f + ndl + rays * 0.18f + edge + step_groove, 0.0f, 1.0f);
            uint16_t c = sh >= 0.5f ? lerp565(s_pal.rotor_mid, s_pal.rotor_hi, (sh - 0.5f) * 2.0f)
                                    : lerp565(s_pal.rotor_lo,  s_pal.rotor_mid, sh * 2.0f);
            row[x] = r3d_blend565(row[x], c, (uint8_t)(252.0f * cov));
        }
    }

    /* 3 Tapered Diamond-Cut Two-Facet Skeleton Rotor Spokes + 5 Platinum Inertia Weights! */
    const float sp_off[3] = {-1.00f, 0.0f, 1.00f};
    for (int s = 0; s < 3; s++) {
        float a = rot_center + sp_off[s];
        float ux = cosf(a), uy = sinf(a);
        float vx = -uy, vy = ux;
        /* Drop shadow */
        draw_line_buf(B->px, B->y0, B->y1,
                      VIEW_CX + ux * 22 + s_sh_x * 0.75f, VIEW_CY + uy * 22 + s_sh_y * 0.75f,
                      VIEW_CX + ux * (r_in + 2) + s_sh_x * 0.75f, VIEW_CY + uy * (r_in + 2) + s_sh_y * 0.75f,
                      3.8f, r3d_rgb565(4, 6, 10), 94);
        /* Two-facet tapered gold spoke (wider at hub, crisp taper toward mass rim!) */
        float x0 = VIEW_CX + ux * 20.0f, y0 = VIEW_CY + uy * 20.0f;
        float x1 = VIEW_CX + ux * (r_in + 4.0f), y1 = VIEW_CY + uy * (r_in + 4.0f);
        float w0 = 5.4f, w1 = 2.6f;
        float qxL[4] = {x0, x1, x1 - vx * w1, x0 - vx * w0};
        float qyL[4] = {y0, y1, y1 - vy * w1, y0 - vy * w0};
        float qxR[4] = {x0, x1, x1 + vx * w1, x0 + vx * w0};
        float qyR[4] = {y0, y1, y1 + vy * w1, y0 + vy * w0};
        draw_quad_aa(B, qxL, qyL, s_pal.rotor_hi,  252);
        draw_quad_aa(B, qxR, qyR, s_pal.rotor_mid, 252);
    }
    for (int k = 0; k < 5; k++) {
        float a = rot_center - 0.98f + ((float)k / 4.0f) * 1.96f;
        r3d_fill_circle_aa(B, VIEW_CX + cosf(a) * (r_mid + 5.0f), VIEW_CY + sinf(a) * (r_mid + 5.0f),
                           3.8f, r3d_rgb565(242, 246, 255), 248);
        r3d_stroke_circle_aa(B, VIEW_CX + cosf(a) * (r_mid + 5.0f), VIEW_CY + sinf(a) * (r_mid + 5.0f),
                             3.8f, 1.0f, s_pal.rotor_lo, 225);
    }
    /* Central Ceramic 7-Ball Bearing Hub */
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 23.0f, s_pal.bridge_mid, 252);
    r3d_stroke_circle_aa(B, VIEW_CX, VIEW_CY, 22.4f, 1.8f, s_pal.bridge_hi, 248);
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 14.0f, r3d_rgb565(26, 30, 40), 250);
    for (int k = 0; k < 7; k++) {
        float a = -s_p.ang_rotor * 0.5f + ((float)k / 7.0f) * 2.0f * PI_F;
        r3d_fill_circle_aa(B, VIEW_CX + cosf(a) * 10.6f, VIEW_CY + sinf(a) * 10.6f, 2.4f, r3d_rgb565(242, 248, 255), 248);
    }
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 6.4f, s_pal.rotor_hi, 252);
}

/* Subtle Gyro-Gliding Sapphire Crystal Anti-Reflective Sheen */
static void IRAM_ATTR render_sapphire_glint_band(const band_t *B)
{
    float gcx = (float)VIEW_CX - s_p.tilt_x * 72.0f - 28.0f;
    float gcy = (float)VIEW_CY - s_p.tilt_y * 72.0f - 32.0f;
    float r_out = 205.0f, r_in = 148.0f;
    int y0 = clampi((int)(gcy - r_out), B->y0, B->y1);
    int y1 = clampi((int)(gcy + r_out * 0.15f), B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = r_out * r_out, ri2 = r_in * r_in;
    float inv_span = 1.0f / (ro2 - ri2);
    float inv_ro = 1.0f / r_out;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y - gcy;
        if (dy > 0.0f) continue;
        float dy2 = dy * dy;
        int x0 = clampi((int)(gcx - r_out), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)(gcx + r_out * 0.40f), pw_xa[y], pw_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x += 2) {
            float dx = (float)x + 1.0f - gcx;
            float d2 = dx * dx + dy2;
            if (d2 < ri2 || d2 > ro2) continue;
            float t = (d2 - ri2) * inv_span;
            float arc = 4.0f * t * (1.0f - t);
            float dir = clampf((-dx * 0.55f - dy * 0.83f) * inv_ro, 0.0f, 1.0f);
            int g = (int)(arc * arc * dir * dir * 18.0f);
            if (g > 2) {
                row[x] = r3d_add565(row[x], g, g + 1, g + 3);
                if (x + 1 < x1) row[x + 1] = r3d_add565(row[x + 1], g, g + 1, g + 3);
            }
        }
    }
}

void IRAM_ATTR r3d_render_watch_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    (void)zbuf; /* Analytical sub-pixel layered painter — ZERO Z-buffer clear overhead! */

    render_dial_sheen_band(B);

    if (!s_p.caseback) {
        /* 1. Continuous Openworked Skeleton Caliber Gears + 6:00 Escapement/Balance spinning BEHIND the dial items! */
        render_skeleton_gears_band(B);
        render_open_heart_band(B);

        /* 2. Floating 3:00, 9:00 & 12:00 Chronograph Registers casting 3D shadows onto the gears underneath! */
        render_floating_registers_band(B);

        /* 3. Floating Dial Items: Applied Indices, Starry Moonphase, Twin Day/Month & 4:30 Date Window! */
        render_applied_indices_band(B);
        render_moon_and_calendar_band(B);

        /* 3. Bigger 3:00 30-Minute Mechanical Chronograph Counter Hand (Racing Crimson!) */
        draw_dauphine_hand(B, SUBR_CX, SUBR_CY, s_p.ang_chrono_min, 11.0f, 41.0f, 3.4f,
                           s_pal.chrono_hi, s_pal.chrono_col, r3d_rgb565(92, 16, 16), 0, 0.55f);
        r3d_fill_circle_aa(B, SUBR_CX, SUBR_CY, 4.6f, s_pal.metal_hi, 252);

        /* 4. Bigger 9:00 Dual Distinct Hands: Bold Electric-Cyan Ocean Tide Pointer (inner) + Gold Running Seconds (outer) */
        draw_dauphine_hand(B, SUBL_CX, SUBL_CY, s_p.ang_tide, 7.0f, 29.0f, 3.4f,
                           r3d_rgb565(172, 242, 255), r3d_rgb565(46, 184, 255), r3d_rgb565(14, 72, 148), 0, 0.45f);
        draw_dauphine_hand(B, SUBL_CX, SUBL_CY, s_p.ang_sec_live, 11.0f, 42.5f, 2.5f,
                           s_pal.hr_hi, s_pal.hr_mid, s_pal.hr_lo, 0, 0.65f);
        r3d_fill_circle_aa(B, SUBL_CX, SUBL_CY, 4.6f, s_pal.metal_hi, 252);

        /* 5. Central Multi-Color Floating 3D Dauphine Hands + High-Contrast Racing Crimson Chrono Lancet! */
        draw_dauphine_hand(B, VIEW_CX, VIEW_CY, s_p.ang_hr,  22.0f, 114.0f, 8.2f,
                           s_pal.hr_hi, s_pal.hr_mid, s_pal.hr_lo, s_pal.hr_lume, 0.90f);
        draw_dauphine_hand(B, VIEW_CX, VIEW_CY, s_p.ang_min, 26.0f, 176.0f, 6.4f,
                           s_pal.min_hi, s_pal.min_mid, s_pal.min_lo, s_pal.min_lume, 1.22f);
        draw_chrono_needle(B, s_p.ang_sec_center);
    } else {
        render_caseback_live_band(B);
    }

    render_sapphire_glint_band(B);
}

/* =========================================================================
 * ANTI-ALIASED NATIVE 464x464 FROSTED-GLASS UI PRIMITIVES & 11px FONT
 * ========================================================================= */

void IRAM_ATTR r3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha)
{
    float ro = r + 0.7f, ri = r > 0.7f ? r - 0.7f : 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri;
    float inv_b = ro2 > ri2 ? 1.0f / (ro2 - ri2) : 1.0f;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        float rem = ro2 - dy2;
        if (rem <= 0.0f) continue;
        float dx_m = sqrtf(rem);
        int x0 = clampi((int)floorf(cx - dx_m), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  pw_xa[y], pw_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x++) {
            float fx = (float)x + 0.5f - cx;
            float d2 = fx * fx + dy2;
            if (d2 <= ri2) row[x] = r3d_blend565(row[x], c, alpha);
            else if (d2 < ro2) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * (ro2 - d2) * inv_b));
        }
    }
}

void IRAM_ATTR r3d_stroke_circle_aa(const band_t *B, float cx, float cy, float r, float thick, uint16_t c, uint8_t alpha)
{
    float half = thick * 0.5f;
    float ro = r + half + 0.7f, ri = r - half - 0.7f;
    if (ri < 0.0f) ri = 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri, r2 = r * r;
    float inv_hw2 = 1.0f / fmaxf(1.0f, (ro2 - ri2) * 0.5f);
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        float span_o = ro2 - dy2;
        if (span_o <= 0.0f) continue;
        float dx_o = sqrtf(span_o);
        int x0 = clampi((int)floorf(cx - dx_o), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  pw_xa[y], pw_xb[y]);
        int hole0 = 0, hole1 = -1;
        float span_i = ri2 - dy2;
        if (span_i > 1.0f) {
            float dx_i = sqrtf(span_i);
            hole0 = (int)ceilf(cx - dx_i);
            hole1 = (int)floorf(cx + dx_i);
        }
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = x0; x < x1; x++) {
            if (x >= hole0 && x <= hole1) { x = hole1; continue; }
            float fx = (float)x + 0.5f - cx;
            float d2 = fx * fx + dy2;
            if (d2 < ri2 || d2 > ro2) continue;
            float cov = clampf((1.0f - fabsf(d2 - r2) * inv_hw2) * 1.45f, 0.0f, 1.0f);
            if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

void IRAM_ATTR r3d_fill_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
                                 uint16_t c, uint8_t alpha)
{
    int ry0 = clampi((int)floorf(y0 - 1.0f), B->y0, B->y1);
    int ry1 = clampi((int)ceilf(y1 + 1.0f),  B->y0, B->y1);
    if (ry0 >= ry1) return;
    float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1);
    float hx = 0.5f * (x1 - x0), hy = 0.5f * (y1 - y0);
    if (rad > hx) rad = hx;
    if (rad > hy) rad = hy;
    float bx = hx - rad, by = hy - rad;
    float ro2 = (rad + 0.65f) * (rad + 0.65f);
    float ri2 = (rad > 0.75f ? rad - 0.75f : 0.0f); ri2 *= ri2;
    float inv_b = ro2 > ri2 ? 1.0f / (ro2 - ri2) : 1.0f;

    for (int y = ry0; y < ry1; y++) {
        int rx0 = clampi((int)floorf(x0 - 1.0f), pw_xa[y], pw_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + 1.0f),  pw_xa[y], pw_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float qy = fabsf((float)y + 0.5f - cy) - by;
        if (qy <= 0.0f) {
            int in0 = clampi((int)ceilf(x0), rx0, rx1);
            int in1 = clampi((int)floorf(x1), rx0, rx1);
            for (int x = rx0; x < in0; x++) {
                float cov = clampf((float)x + 1.0f - x0, 0.0f, 1.0f);
                if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
            }
            uint32_t a5 = ((uint32_t)alpha + 4u) >> 3;
            uint32_t ia5 = 32u - a5;
            uint32_t sa = (((c | ((uint32_t)c << 16)) & 0x07E0F81Fu) * a5);
            for (int x = in0; x < in1; x++) {
                uint32_t d = (row[x] | ((uint32_t)row[x] << 16)) & 0x07E0F81Fu;
                uint32_t o = ((d * ia5 + sa) >> 5) & 0x07E0F81Fu;
                row[x] = (uint16_t)(o | (o >> 16));
            }
            for (int x = in1; x < rx1; x++) {
                float cov = clampf(x1 - (float)x, 0.0f, 1.0f);
                if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
            }
        } else {
            float qy2 = qy * qy;
            float cov_y = clampf(rad + 0.55f - qy, 0.0f, 1.0f);
            for (int x = rx0; x < rx1; x++) {
                float qx = fabsf((float)x + 0.5f - cx) - bx;
                if (qx <= 0.0f) {
                    if (cov_y > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov_y));
                } else {
                    float d2 = qx * qx + qy2;
                    if (d2 <= ri2) row[x] = r3d_blend565(row[x], c, alpha);
                    else if (d2 < ro2) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * (ro2 - d2) * inv_b));
                }
            }
        }
    }
}

void IRAM_ATTR r3d_stroke_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
                                   float thick, uint16_t c, uint8_t alpha)
{
    float pad = thick * 0.5f + 1.0f;
    int ry0 = clampi((int)floorf(y0 - pad), B->y0, B->y1);
    int ry1 = clampi((int)ceilf(y1 + pad),  B->y0, B->y1);
    if (ry0 >= ry1) return;
    float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1);
    float hx = 0.5f * (x1 - x0), hy = 0.5f * (y1 - y0);
    if (rad > hx) rad = hx;
    if (rad > hy) rad = hy;
    float bx = hx - rad, by = hy - rad;
    float half = thick * 0.5f + 0.55f;
    float ro = rad + half, ri = rad > half ? rad - half : 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri, r2 = rad * rad;
    float inv_hw2 = 1.0f / fmaxf(1.0f, (ro2 - ri2) * 0.5f);

    for (int y = ry0; y < ry1; y++) {
        int rx0 = clampi((int)floorf(x0 - pad), pw_xa[y], pw_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + pad),  pw_xa[y], pw_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float qy = fabsf((float)y + 0.5f - cy) - by;
        int skip0 = 0, skip1 = -1;
        if (qy < 0.0f && fabsf((float)y + 0.5f - cy) < hy - half - 2.0f) {
            skip0 = (int)ceilf(x0 + pad + 1.0f);
            skip1 = (int)floorf(x1 - pad - 1.0f);
        }
        for (int x = rx0; x < rx1; x++) {
            if (x >= skip0 && x <= skip1) { x = skip1; continue; }
            float qx = fabsf((float)x + 0.5f - cx) - bx;
            float cov;
            if (qx > 0.0f && qy > 0.0f) {
                float d2 = qx * qx + qy * qy;
                if (d2 < ri2 || d2 > ro2) continue;
                cov = clampf((1.0f - fabsf(d2 - r2) * inv_hw2) * 1.45f, 0.0f, 1.0f);
            } else {
                float d = (qx > qy ? qx : qy) - rad;
                cov = clampf(half - fabsf(d), 0.0f, 1.0f);
            }
            if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

void IRAM_ATTR r3d_draw_arc_aa(const band_t *B, float cx, float cy, float r, float thick,
                               float a0_deg, float a1_deg, uint16_t c, uint8_t alpha)
{
    if (a1_deg <= a0_deg) return;
    float half = thick * 0.5f;
    float ro = r + half + 0.8f, ri = r - half - 0.8f;
    if (ri < 0.0f) ri = 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;

    float ri2 = ri * ri, ro2 = ro * ro, r2 = r * r;
    float inv_hw2 = 1.0f / fmaxf(1.0f, (ro2 - ri2) * 0.5f);
    float a0 = a0_deg * (PI_F / 180.0f), a1 = a1_deg * (PI_F / 180.0f);
    float n0x = -sinf(a0), n0y =  cosf(a0);
    float n1x =  sinf(a1), n1y = -cosf(a1);
    float ex0 = cx + cosf(a0) * r, ey0 = cy + sinf(a0) * r;
    float ex1 = cx + cosf(a1) * r, ey1 = cy + sinf(a1) * r;
    float cap_r2 = (half + 0.8f) * (half + 0.8f);
    float inv_cap = 1.0f / cap_r2;

    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy;
        float span_o = ro2 - dy2;
        if (span_o <= 0.0f) continue;
        float dx_o = sqrtf(span_o);
        int x0 = clampi((int)floorf(cx - dx_o), pw_xa[y], pw_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  pw_xa[y], pw_xb[y]);
        int hole0 = 0, hole1 = -1;
        float span_i = ri2 - dy2;
        if (span_i > 1.0f) {
            float dx_i = sqrtf(span_i);
            hole0 = (int)ceilf(cx - dx_i);
            hole1 = (int)floorf(cx + dx_i);
        }
        uint16_t *row = B->px + (y - B->y0) * LW;
        float py = (float)y + 0.5f;
        for (int x = x0; x < x1; x++) {
            if (x >= hole0 && x <= hole1) { x = hole1; continue; }
            float fx = (float)x + 0.5f - cx;
            float d2 = fx * fx + dy2;
            if (d2 < ri2 || d2 > ro2) continue;
            float cov = 0.0f;
            if ((fx * n0x + dy * n0y) >= 0.0f && (fx * n1x + dy * n1y) >= 0.0f) {
                cov = clampf((1.0f - fabsf(d2 - r2) * inv_hw2) * 1.45f, 0.0f, 1.0f);
            } else {
                float px = (float)x + 0.5f;
                float c0 = (px - ex0) * (px - ex0) + (py - ey0) * (py - ey0);
                float c1 = (px - ex1) * (px - ex1) + (py - ey1) * (py - ey1);
                float cm = c0 < c1 ? c0 : c1;
                if (cm < cap_r2) cov = clampf((cap_r2 - cm) * inv_cap * 1.6f, 0.0f, 1.0f);
            }
            if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

typedef struct { uint8_t w; uint8_t rows[11]; } glyph11_t;

static const glyph11_t *get_glyph(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    static const glyph11_t G_SPACE = {4, {0}};
    static const glyph11_t G_DOT   = {3, {0,0,0,0,0,0,0,0,0x60,0x60,0}};
    static const glyph11_t G_MID   = {4, {0,0,0,0,0,0x60,0x60,0,0,0,0}};
    static const glyph11_t G_COLON = {3, {0,0,0,0x40,0x40,0,0,0,0x40,0x40,0}};
    static const glyph11_t G_DASH  = {5, {0,0,0,0,0,0x70,0,0,0,0,0}};
    static const glyph11_t G_PLUS  = {6, {0,0,0,0x20,0x20,0xF8,0x20,0x20,0,0,0}};
    static const glyph11_t G_SLASH = {6, {0,0x08,0x08,0x10,0x10,0x20,0x20,0x40,0x40,0x80,0}};
    static const glyph11_t G_PCT   = {7, {0,0xC2,0xC4,0x08,0x10,0x20,0x40,0x86,0x06,0,0}};
    static const glyph11_t G_AMP   = {7, {0,0x38,0x44,0x44,0x38,0x52,0x8C,0x84,0x8A,0x76,0}};
    static const glyph11_t G_NUM[10] = {
        {7, {0,0x38,0x44,0x82,0x82,0x82,0x82,0x82,0x44,0x38,0}},
        {5, {0,0x20,0x60,0x20,0x20,0x20,0x20,0x20,0x20,0x70,0}},
        {7, {0,0x3C,0x42,0x02,0x04,0x18,0x20,0x40,0x80,0xFE,0}},
        {7, {0,0x7C,0x82,0x02,0x04,0x38,0x04,0x02,0x82,0x7C,0}},
        {7, {0,0x08,0x18,0x28,0x48,0x88,0xFE,0x08,0x08,0x08,0}},
        {7, {0,0xFC,0x80,0x80,0xFC,0x02,0x02,0x02,0x82,0x7C,0}},
        {7, {0,0x3C,0x40,0x80,0xFC,0x82,0x82,0x82,0x44,0x38,0}},
        {7, {0,0xFE,0x02,0x04,0x08,0x10,0x20,0x20,0x40,0x40,0}},
        {7, {0,0x3C,0x42,0x82,0x44,0x38,0x44,0x82,0x82,0x7C,0}},
        {7, {0,0x3C,0x42,0x82,0x82,0x7E,0x02,0x04,0x48,0x30,0}},
    };
    static const glyph11_t G_ALPHA[26] = {
        {7, {0,0x10,0x28,0x28,0x44,0x44,0x7C,0x82,0x82,0x82,0}},
        {7, {0,0xFC,0x82,0x82,0x84,0xF8,0x84,0x82,0x82,0xFC,0}},
        {7, {0,0x3C,0x42,0x80,0x80,0x80,0x80,0x80,0x42,0x3C,0}},
        {7, {0,0xF8,0x84,0x82,0x82,0x82,0x82,0x82,0x84,0xF8,0}},
        {6, {0,0xFC,0x80,0x80,0x80,0xF0,0x80,0x80,0x80,0xFC,0}},
        {6, {0,0xFC,0x80,0x80,0x80,0xF0,0x80,0x80,0x80,0x80,0}},
        {7, {0,0x3C,0x42,0x80,0x80,0x8E,0x82,0x82,0x42,0x3C,0}},
        {7, {0,0x82,0x82,0x82,0x82,0xFE,0x82,0x82,0x82,0x82,0}},
        {3, {0,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0}},
        {6, {0,0x04,0x04,0x04,0x04,0x04,0x04,0x84,0x84,0x78,0}},
        {7, {0,0x82,0x84,0x88,0x90,0xE0,0x90,0x88,0x84,0x82,0}},
        {6, {0,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0xFC,0}},
        {8, {0,0x82,0xC6,0xAA,0x92,0x82,0x82,0x82,0x82,0x82,0}},
        {7, {0,0x82,0xC2,0xA2,0x92,0x8A,0x86,0x82,0x82,0x82,0}},
        {7, {0,0x3C,0x42,0x82,0x82,0x82,0x82,0x82,0x42,0x3C,0}},
        {7, {0,0xFC,0x82,0x82,0x82,0xFC,0x80,0x80,0x80,0x80,0}},
        {7, {0,0x3C,0x42,0x82,0x82,0x82,0x82,0x8A,0x44,0x3A,0}},
        {7, {0,0xFC,0x82,0x82,0x82,0xFC,0x90,0x88,0x84,0x82,0}},
        {7, {0,0x3C,0x42,0x80,0x40,0x3C,0x02,0x02,0x42,0x3C,0}},
        {7, {0,0xFE,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0}},
        {7, {0,0x82,0x82,0x82,0x82,0x82,0x82,0x82,0x44,0x38,0}},
        {7, {0,0x82,0x82,0x82,0x44,0x44,0x44,0x28,0x28,0x10,0}},
        {8, {0,0x82,0x82,0x82,0x82,0x82,0x92,0xAA,0xC6,0x82,0}},
        {7, {0,0x82,0x44,0x28,0x10,0x10,0x28,0x44,0x82,0x82,0}},
        {7, {0,0x82,0x44,0x28,0x10,0x10,0x10,0x10,0x10,0x10,0}},
        {7, {0,0xFE,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0xFE,0}},
    };
    if (ch >= 'A' && ch <= 'Z') return &G_ALPHA[ch - 'A'];
    if (ch >= '0' && ch <= '9') return &G_NUM[ch - '0'];
    switch (ch) {
    case '.': return &G_DOT;
    case '*': return &G_MID;
    case ':': return &G_COLON;
    case '-': return &G_DASH;
    case '+': return &G_PLUS;
    case '/': return &G_SLASH;
    case '%': return &G_PCT;
    case '&': return &G_AMP;
    default:  return &G_SPACE;
    }
}

int r3d_text_width(const char *s, int scale)
{
    if (scale < 1) scale = 1;
    int gap = scale >= 2 ? (scale + 1) : 2;
    int w = 0;
    for (; *s; s++) w += get_glyph(*s)->w * scale + gap;
    return w > 0 ? w - gap : 0;
}

static inline bool glyph_bit(const glyph11_t *g, int c, int r)
{
    if (r < 0 || r >= 11 || c < 0 || c >= g->w) return false;
    return (g->rows[r] & (0x80u >> c)) != 0;
}

static void draw_glyph(const band_t *B, int x0, int y0, const glyph11_t *g, int scale,
                       uint16_t col, uint8_t alpha)
{
    int h = 11 * scale;
    if (y0 + h <= B->y0 || y0 >= B->y1) return;
    uint8_t aa_alpha = (uint8_t)((alpha * 145) >> 8);
    for (int r = 0; r < 11; r++) {
        uint8_t bits = g->rows[r];
        uint8_t up   = r > 0  ? g->rows[r - 1] : 0;
        uint8_t dn   = r < 10 ? g->rows[r + 1] : 0;
        if (!bits && !up && !dn) continue;
        for (int sy = 0; sy < scale; sy++) {
            int y = y0 + r * scale + sy;
            if (y < B->y0 || y >= B->y1) continue;
            uint16_t *row = B->px + (y - B->y0) * LW;
            int xa = pw_xa[y], xb = pw_xb[y];
            for (int c = 0; c < g->w; c++) {
                int bx = x0 + c * scale;
                if (bits & (0x80u >> c)) {
                    for (int sx = 0; sx < scale; sx++) {
                        int x = bx + sx;
                        if (x >= xa && x < xb) row[x] = r3d_blend565(row[x], col, alpha);
                    }
                } else if (scale >= 2) {
                    bool L = glyph_bit(g, c - 1, r);
                    bool R = glyph_bit(g, c + 1, r);
                    bool U = glyph_bit(g, c, r - 1);
                    bool D = glyph_bit(g, c, r + 1);
                    if (sy == 0 && U) {
                        if (L && bx >= xa && bx < xb)
                            row[bx] = r3d_blend565(row[bx], col, aa_alpha);
                        if (R && bx + scale - 1 >= xa && bx + scale - 1 < xb)
                            row[bx + scale - 1] = r3d_blend565(row[bx + scale - 1], col, aa_alpha);
                    } else if (sy == scale - 1 && D) {
                        if (L && bx >= xa && bx < xb)
                            row[bx] = r3d_blend565(row[bx], col, aa_alpha);
                        if (R && bx + scale - 1 >= xa && bx + scale - 1 < xb)
                            row[bx + scale - 1] = r3d_blend565(row[bx + scale - 1], col, aa_alpha);
                    }
                }
            }
        }
    }
}

void r3d_text(const band_t *B, int x, int y, const char *s, int scale,
              uint16_t c, uint8_t alpha, bool shadow)
{
    if (scale < 1) scale = 1;
    if (y + 11 * scale + 3 <= B->y0 || y - 1 >= B->y1) return;
    int cx = x;
    int gap = scale >= 2 ? (scale + 1) : 2;
    int sh_off = scale >= 2 ? 2 : 1;
    uint16_t sh = r3d_rgb565(4, 6, 10);
    uint8_t sha = (uint8_t)((alpha * 165) >> 8);
    for (; *s; s++) {
        const glyph11_t *g = get_glyph(*s);
        if (shadow) draw_glyph(B, cx + sh_off, y + sh_off, g, scale, sh, sha);
        draw_glyph(B, cx, y, g, scale, c, alpha);
        cx += g->w * scale + gap;
    }
}

void r3d_text_center(const band_t *B, int cx, int y, const char *s, int scale,
                     uint16_t c, uint8_t alpha, bool shadow)
{
    int w = r3d_text_width(s, scale);
    r3d_text(B, cx - w / 2, y, s, scale, c, alpha, shadow);
}
