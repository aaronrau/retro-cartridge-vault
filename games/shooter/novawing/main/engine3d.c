// NOVA WING — Authentic DOOM-Inspired (id Tech 1) High-Def 232x232 3D Engine.
//
// Core Carmack / id Tech 1 algorithms adapted for ESP32-S3 dual-core 3D flight:
//   1. Master 256-color full-spectrum sci-fi PLAYPAL + 32 full-bright emissive colors (224..255)
//   2. Precomputed L1-cache COLORMAP[34][256] (8.7 KB): depth-diminishing + directional light +
//      per-sector atmospheric fog shift + impact flash [32] + barrel-roll shimmer [33]
//   3. 14 procedural 64x64 full-color sci-fi & environmental textures (in 80 MHz Octal PSRAM!)
//   4. 4 procedural 64x64 DOOM VISPLANE perspective flats (R_MapPlane / R_DrawSpan)
//   5. 256x96 DOOM cylindrical painted SKY panoramas with fBm clouds, distant peaks & planets
//   6. Perspective-correct 16-pixel sub-span UV rasterizer (u/z, v/z, 1/z) + 2x2 Bayer dithering
#include "engine3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#define E3D_FAST IRAM_ATTR
#else
#define E3D_FAST
#endif
#include "pixfont.h"

#define Z_NEAR       2.2f
#define Z_FAR        380.0f
#define INV_Z_SCALE  (Z_NEAR * 32000.0f)

#define MAX_TRIS     1280
#define MAX_NODES    5120
#define MAX_MESH_V   160
#define MAX_FX3D     128

#define CMAP_LEVELS  32
#define CMAP_FLASH   32
#define CMAP_SHIMMER 33
#define CMAP_TOTAL   34

#define SKY_W        256
#define SKY_H        96
#define SPAN_PIX     16

/* Clipped screen-space triangle ready for perspective-correct 16px sub-span COLORMAP rasterization.
 * Stores iz = 1/z (scaled 1..32000), uz = u * iz, vz = v * iz, and l = light_idx (0..31)! */
typedef struct {
    float   x0, y0, z0, l0, uz0, vz0;
    float   x1, y1, z1, l1, uz1, vz1;
    float   x2, y2;
    float   dx_long, dz_long, dl_long, duz_long, dvz_long;
    float   dx_top,  dz_top,  dl_top,  duz_top,  dvz_top;
    float   dx_bot,  dz_bot,  dl_bot,  duz_bot,  dvz_bot;
    float   dzdx, dldx, duzdx, dvzdx;
    int32_t dzdx_fp, dldx_fp;
    int16_t y_top, y_mid, y_bot;
    uint8_t long_on_left;
    uint8_t base_col;       /* fallback PLAYPAL color when tex == TEX_NONE */
    uint8_t tex;            /* TEX_* 0..14 */
    uint8_t flags;
} tri3d_t;

typedef struct {
    int16_t tri_idx;
    int16_t next;
} tri_node_t;

typedef struct {
    uint8_t  kind;
    uint8_t  mat;
    uint8_t  col_a, col_b;
    uint8_t  halo;
    int16_t  x0, y0, x1, y1, r, r1;
    uint16_t z0, z1;
    int16_t  y_min, y_max;
} fx3d_t;

uint16_t e3d_palette[256];
uint8_t  e3d_xa[LH], e3d_xb[LH];

static uint32_t s_pal_gen = 1;
static int      s_theme = -1;

/* Master RGB888 copy of PLAYPAL for perceptual nearest-color COLORMAP synthesis */
static uint8_t s_pal_rgb[256][3];

/* L1-HOT DOOM COLORMAP[34][256] (8.7 KB in fast internal DRAM!) */
static uint8_t s_colormap[CMAP_TOTAL][256] __attribute__((aligned(16)));

/* Large assets & triangle pool live in 80 MHz Octal PSRAM on ESP32-S3 (allocated once in e3d_init!) */
#ifdef ESP_PLATFORM
static tri3d_t *s_tris;
static uint8_t (*s_tex)[64 * 64];
static uint8_t (*s_flat)[64 * 64];
static uint8_t (*s_sky)[SKY_W];
#else
static tri3d_t s_tris[MAX_TRIS];
static uint8_t s_tex[TEX_COUNT][64 * 64];
static uint8_t s_flat[4][64 * 64];
static uint8_t s_sky[SKY_H][SKY_W];
#endif

/* Small hot band-binning & Z-buffer structures in internal DRAM */
static int        s_ntris;
static tri_node_t s_nodes[MAX_NODES];
static int        s_nnodes;
static int16_t    s_band_head[NBANDS];

static fx3d_t     s_fx[MAX_FX3D];
static int        s_nfx;

static uint16_t   s_zbuf_default[BAND_H][LW];

/* Per-frame camera & precomputed DOOM VISPLANE / SKY tables */
static e3d_cam_t  s_cam;
static mat3_t     s_cam_rot;
static vec3_t     s_sun_cam;
static float      s_roll_sin, s_roll_cos, s_roll_tan;
static float      s_horizon_y;

static int32_t    s_z_lut[256];
static int32_t    s_sx_step_lut[256];
static uint8_t    s_z_light_lut[256]; /* DOOM R_MapPlane distance-diminishing light index (0..31) per dy */

/* 2x2 Ordered Bayer dithering for smooth sub-level transitions between the 32 DOOM COLORMAP levels! */
static const int32_t BAYER_FP[2][2] = {
    { -24576,  16384 },
    {  24576, -16384 },
};

/* Fallback PLAYPAL mid-tone color per legacy MAT_* id (used when TEX_NONE) */
static const uint8_t s_mat_base[16] = {
    196,  /* MAT_SKY */
     20,  /* MAT_WHITE: bright ceramic titanium */
     58,  /* MAT_BLUE: vivid aerospace cobalt */
     80,  /* MAT_RED: crimson */
     97,  /* MAT_TERRAIN: lush emerald */
     12,  /* MAT_STEEL: gunmetal */
    120,  /* MAT_GOLD: burnished gold */
    236,  /* MAT_GREEN: glowing emerald */
    243,  /* MAT_FIRE: blazing solar fire */
    158,  /* MAT_CYAN: sapphire cyan */
    139,  /* MAT_PURPLE: plasma violet */
     54,  /* MAT_GROUND: ocean cobalt */
     34,  /* MAT_ROCK: sandstone rock */
    116,  /* MAT_ORANGE: warm amber */
    214,  /* MAT_HUD: gold */
    211,  /* MAT_GLOW: pure white */
};

uint32_t game_palette_gen(void) { return s_pal_gen; }

/* ------------------------------------------------------------------ Noise & Palette Utilities */

static inline uint32_t nhash(int x, int y, int seed)
{
    uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u + seed * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Smooth tileable value noise in [0..1] for painterly DOOM clouds, cliffs, lava & ocean! */
static float vnoise_tile(float x, float y, int period_x, int period_y, int seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);
    int x0 = ((ix % period_x) + period_x) % period_x;
    int y0 = ((iy % period_y) + period_y) % period_y;
    int x1 = (x0 + 1) % period_x;
    int y1 = (y0 + 1) % period_y;
    float v00 = (nhash(x0, y0, seed) & 0xFFFF) * (1.0f / 65535.0f);
    float v10 = (nhash(x1, y0, seed) & 0xFFFF) * (1.0f / 65535.0f);
    float v01 = (nhash(x0, y1, seed) & 0xFFFF) * (1.0f / 65535.0f);
    float v11 = (nhash(x1, y1, seed) & 0xFFFF) * (1.0f / 65535.0f);
    float a = v00 + (v10 - v00) * ux;
    float b = v01 + (v11 - v01) * ux;
    return a + (b - a) * uy;
}

static float fbm_tile(float x, float y, int px, int py, int seed)
{
    float v = 0.0f, amp = 0.55f;
    for (int oct = 0; oct < 3; oct++) {
        v += amp * vnoise_tile(x, y, px, py, seed + oct * 31);
        x *= 2.0f; y *= 2.0f;
        px *= 2; py *= 2;
        amp *= 0.5f;
    }
    return v;
}

static inline uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static void set_pal(int idx, int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    s_pal_rgb[idx][0] = (uint8_t)r;
    s_pal_rgb[idx][1] = (uint8_t)g;
    s_pal_rgb[idx][2] = (uint8_t)b;
    e3d_palette[idx]  = rgb565(r, g, b);
}

static void make_span(int i0, int count, int r0, int g0, int b0, int rm, int gm, int bm, int r1, int g1, int b1)
{
    for (int i = 0; i < count; i++) {
        float t = (count > 1) ? ((float)i / (float)(count - 1)) : 0.0f;
        int r, g, b;
        if (t < 0.55f) {
            float u = t / 0.55f;
            r = (int)(r0 + (rm - r0) * u);
            g = (int)(g0 + (gm - g0) * u);
            b = (int)(b0 + (bm - b0) * u);
        } else {
            float u = (t - 0.55f) / 0.45f;
            r = (int)(rm + (r1 - rm) * u);
            g = (int)(gm + (g1 - gm) * u);
            b = (int)(bm + (b1 - bm) * u);
        }
        set_pal(i0 + i, r, g, b);
    }
}

/* Perceptual CIE-weighted nearest match in PLAYPAL[lo..hi] (used to build DOOM COLORMAP!) */
static uint8_t find_nearest_pal(int r, int g, int b, int lo, int hi)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    int best = lo;
    int best_d = 0x7FFFFFFF;
    for (int i = lo; i <= hi; i++) {
        int dr = r - s_pal_rgb[i][0];
        int dg = g - s_pal_rgb[i][1];
        int db = b - s_pal_rgb[i][2];
        int d = dr * dr * 3 + dg * dg * 6 + db * db * 2;
        if (d < best_d) { best_d = d; best = i; }
    }
    return (uint8_t)best;
}

/* ------------------------------------------------------------------ DOOM Master PLAYPAL + COLORMAP[34][256] */

static void build_playpal_and_colormap(int theme)
{
    set_pal(0, 0, 0, 0);

    /* 1..23: DOOM Cool Aerospace Steel, Gunmetal & Bright Ceramic Titanium White */
    make_span(  1, 23,  12,  16,  24,   98, 112, 134,  250, 253, 255);
    /* 24..43: DOOM STARTAN / Weathered Bronze / Warm Industrial Alloy & Sandstone */
    make_span( 24, 20,  24,  16,  10,  136, 108,  78,  248, 232, 198);
    /* 44..67: Rich Aerospace Cobalt / Deep Ocean Sapphire / Sunlit Cerulean */
    make_span( 44, 24,   6,  18,  52,   28, 106, 224,  188, 240, 255);
    /* 68..87: Crimson Warship Armor / Volcanic Iron Rust / Bright Scarlet */
    make_span( 68, 20,  34,   6,  10,  188,  34,  40,  255, 178, 152);
    /* 88..107: Lush Coastal Emerald Pine / Mossy Cliff / Sunlit Foliage */
    make_span( 88, 20,  10,  34,  18,   46, 148,  68,  184, 238, 138);
    /* 108..127: Burnished Arcade Gold / Hazard Amber / Solar Orange */
    make_span(108, 20,  46,  20,   4,  234, 154,  24,  255, 252, 196);
    /* 128..147: Deep Cosmic Indigo / Dreadnought Plasma Violet / Nebula Lavender */
    make_span(128, 20,  14,   6,  34,  128,  48, 212,  236, 194, 255);
    /* 148..167: Reflective Sapphire Glass / Cyber Teal / Electric Turquoise */
    make_span(148, 20,   6,  30,  46,   22, 178, 214,  218, 255, 255);
    /* 168..183: DOOM Ashwall / Cratered Asteroid Regolith / Weathered Concrete */
    make_span(168, 16,  22,  20,  24,  104,  96,  90,  224, 214, 204);

    /* 184..207: Per-Sector Painterly Atmospheric Sky & Horizon Ramp */
    if (theme == 0)      make_span(184, 24,  14,  44, 128,   58, 154, 238,  234, 250, 255); /* Valkyrie sunlit sky */
    else if (theme == 1) make_span(184, 24,   4,   4,  18,   42,  22,  96,  154, 108, 232); /* Titan cosmic nebula */
    else if (theme == 2) make_span(184, 24,  34,   8,  18,  196,  62,  20,  255, 224, 122); /* Solaris DOOM inferno */
    else                 make_span(184, 24,   4,  10,  28,   22,  58, 118,  128, 222, 255); /* Hyperion orbital limb */

    /* 208..223: Crisp Dedicated STBAR / Cockpit HUD Colors */
    set_pal(C_HUD_BG,     14,  18,  30);
    set_pal(C_HUD_BG2,    34,  44,  66);
    set_pal(C_HUD_EDGE,   96, 146, 216);
    set_pal(C_HUD_WHITE, 255, 255, 255);
    set_pal(C_HUD_SILVER,198, 214, 236);
    set_pal(C_HUD_GREY,  118, 130, 152);
    set_pal(C_HUD_GOLD,  255, 214,  48);
    set_pal(C_HUD_GOLD_D,144,  90,  14);
    set_pal(C_HUD_GREEN,  56, 246, 118);
    set_pal(C_HUD_GRN_D,  18, 112,  48);
    set_pal(C_HUD_CYAN,   56, 240, 255);
    set_pal(C_HUD_CYN_D,  18,  98, 134);
    set_pal(C_HUD_RED,   255,  58,  64);
    set_pal(C_HUD_RED_D, 136,  18,  26);
    set_pal(C_HUD_ORANGE,255, 142,  24);
    set_pal(C_HUD_INK,     8,  10,  18);

    /* 224..255: 32 FULL-BRIGHT EMISSIVE COLORS (stay glowing through DOOM darkness & fog!) */
    make_span(224, 8,  20, 178, 224,   64, 242, 255,  238, 255, 255); /* 224..231 Electric Cyan */
    make_span(232, 8,  24, 186,  72,   62, 250, 128,  228, 255, 232); /* 232..239 Hyper Emerald */
    make_span(240, 8, 232,  82,  14,  255, 186,  34,  255, 255, 224); /* 240..247 Incandescent Fire/Gold */
    make_span(248, 8, 206,  24,  38,  255,  64,  78,  255, 204, 192); /* 248..255 Glowing Crimson */

    /* Stage atmospheric fog target color for authentic DOOM depth-diminishing atmosphere! */
    static const int FOG_RGB[4][3] = {
        { 58, 132, 208 }, /* Sector 0: Sunlit coastal azure haze */
        {  8,   6,  24 }, /* Sector 1: Deep cosmic void darkness */
        { 92,  28,  14 }, /* Sector 2: DOOM E3 smoky crimson inferno haze */
        { 12,  24,  48 }, /* Sector 3: DOOM E1 dark orbital steel fog */
    };
    const int fr = FOG_RGB[theme][0], fg = FOG_RGB[theme][1], fb = FOG_RGB[theme][2];

    /* Synthesize DOOM COLORMAP[0..31]:
     *   L = 0..6:   Bright sunlit + specular boost (1.30x -> 1.04x)
     *   L = 7..22:  Rich shaded midtones (1.00x -> 0.42x)
     *   L = 23..31: Deep DOOM shadow + atmospheric horizon haze blend! */
    for (int L = 0; L < CMAP_LEVELS; L++) {
        s_colormap[L][0] = 0;
        float gain, fog_w;
        if (L <= 7) {
            gain = 1.32f - (float)L * 0.045f;
            fog_w = 0.0f;
        } else {
            float u = (float)(L - 7) / 24.0f; /* 0..1 */
            gain = 1.0f - u * 0.72f;
            fog_w = u * u * (theme == 0 ? 0.62f : (theme == 2 ? 0.52f : 0.34f));
        }

        for (int c = 1; c < 256; c++) {
            if (c >= 224) {
                /* FULL-BRIGHT EMISSIVE: blazes at full intensity even in deep DOOM darkness! */
                s_colormap[L][c] = (uint8_t)c;
                continue;
            }
            float r = s_pal_rgb[c][0] * gain;
            float g = s_pal_rgb[c][1] * gain;
            float b = s_pal_rgb[c][2] * gain;
            if (L < 4) {
                /* Subtle specular lift toward white on brightest light levels (0..3) */
                float sp = (float)(4 - L) * 0.08f;
                r = r + (255.0f - r) * sp;
                g = g + (255.0f - g) * sp;
                b = b + (255.0f - b) * sp;
            }
            if (fog_w > 0.001f) {
                r = r * (1.0f - fog_w) + fr * fog_w;
                g = g * (1.0f - fog_w) + fg * fog_w;
                b = b * (1.0f - fog_w) + fb * fog_w;
            }
            s_colormap[L][c] = find_nearest_pal((int)r, (int)g, (int)b, 1, 207);
        }
    }

    /* Special DOOM COLORMAP[32]: White-hot impact damage flash! */
    s_colormap[CMAP_FLASH][0] = 0;
    for (int c = 1; c < 256; c++) {
        int r = (s_pal_rgb[c][0] + 255 * 3) >> 2;
        int g = (s_pal_rgb[c][1] + 255 * 3) >> 2;
        int b = (s_pal_rgb[c][2] + 255 * 3) >> 2;
        s_colormap[CMAP_FLASH][c] = find_nearest_pal(r, g, b, 1, 231);
    }

    /* Special DOOM COLORMAP[33]: Barrel-roll / deflector cyan energy shimmer! */
    s_colormap[CMAP_SHIMMER][0] = 0;
    for (int c = 1; c < 256; c++) {
        int lum = (s_pal_rgb[c][0] + s_pal_rgb[c][1] * 2 + s_pal_rgb[c][2]) >> 2;
        int idx = 152 + (lum * 15) / 255;
        if (idx > 167) idx = 167;
        s_colormap[CMAP_SHIMMER][c] = (uint8_t)idx;
    }

    s_pal_gen++;
}

/* ------------------------------------------------------------------ 14 Rich 64x64 DOOM-Grade Sci-Fi Textures */

static void build_doom_textures(void)
{
    memset(s_tex, 0, sizeof(uint8_t) * TEX_COUNT * 64 * 64);

    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            int idx = (y << 6) | x;
            float n1 = fbm_tile(x * 0.125f, y * 0.125f, 8, 8, 17);
            float n2 = fbm_tile(x * 0.25f,  y * 0.25f, 16, 16, 53);

            /* 1. TEX_NOVAX_HULL: Brushed Aerospace Ceramic Titanium, recessed steel seams, rivets, stencils & cyan vents */
            {
                bool seam = (x == 0 || y == 0 || x == 32 || y == 32 || y == 63);
                bool hi   = (x == 1 || y == 1 || x == 33 || y == 33);
                bool shd  = (x == 31 || y == 31 || x == 63);
                bool rivet = (((x == 4 || x == 28 || x == 36 || x == 60) && (y == 4 || y == 28 || y == 36 || y == 60)));
                bool vent = (y >= 10 && y <= 15 && x >= 8 && x <= 24 && ((x & 3) != 0));
                bool stencil = (y >= 46 && y <= 49 && x >= 8 && x <= 20);
                if (seam)          s_tex[TEX_NOVAX_HULL][idx] = 6;   /* deep dark steel seam groove */
                else if (vent)     s_tex[TEX_NOVAX_HULL][idx] = (y == 10 || y == 15) ? 8 : 227; /* full-bright cyan vent */
                else if (stencil)  s_tex[TEX_NOVAX_HULL][idx] = ((x & 2) ? 79 : 118); /* crimson/gold aerospace decal! */
                else if (rivet)    s_tex[TEX_NOVAX_HULL][idx] = 9;
                else if (hi)       s_tex[TEX_NOVAX_HULL][idx] = 22;  /* crisp bright titanium bevel */
                else if (shd)      s_tex[TEX_NOVAX_HULL][idx] = 14;
                else {
                    int gr = 18 + (int)((n2 - 0.5f) * 3.0f) + ((y & 31) < 16 ? 1 : 0);
                    s_tex[TEX_NOVAX_HULL][idx] = (uint8_t)(gr < 14 ? 14 : (gr > 22 ? 22 : gr));
                }
            }

            /* 2. TEX_NOVAX_WING: Metallic Sapphire-Cobalt Wing Armor + Gold Ace Chevron Stripe + Steel Ribs */
            {
                bool seam   = (x == 0 || y == 0 || x == 32 || y == 63);
                bool rib    = (x == 16 || x == 48);
                bool stripe = (y >= 24 && y <= 29);
                bool trim   = (y == 23 || y == 30);
                bool led    = (x >= 54 && x <= 60 && y >= 6 && y <= 10);
                if (seam)          s_tex[TEX_NOVAX_WING][idx] = 47;
                else if (led)      s_tex[TEX_NOVAX_WING][idx] = 228; /* glowing cyan wingtip sensor */
                else if (stripe)   s_tex[TEX_NOVAX_WING][idx] = (y == 24 || y == 29) ? 116 : 122; /* burnished gold ace stripe */
                else if (trim)     s_tex[TEX_NOVAX_WING][idx] = 6;
                else if (rib)      s_tex[TEX_NOVAX_WING][idx] = 51;
                else if (x == 1 || y == 1 || x == 33) s_tex[TEX_NOVAX_WING][idx] = 62;
                else {
                    int c = 56 + (int)((n2 - 0.5f) * 4.0f) + (y < 24 ? 2 : -1);
                    s_tex[TEX_NOVAX_WING][idx] = (uint8_t)(c < 50 ? 50 : (c > 63 ? 63 : c));
                }
            }

            /* 3. TEX_CANOPY: Glossy Multi-Tone Sapphire Glass + Titanium Strut Frame + Diagonal Specular Reflection */
            {
                bool frame = (x <= 2 || x >= 61 || y <= 2 || y >= 61 || (y >= 30 && y <= 32));
                int diag = x + y;
                bool sheen1 = (diag >= 36 && diag <= 44);
                bool sheen2 = (diag >= 50 && diag <= 53);
                bool hud    = (x >= 20 && x <= 44 && y >= 42 && y <= 54 && ((x + y) & 3) == 0);
                if (frame)         s_tex[TEX_CANOPY][idx] = (x == 1 || y == 1 || y == 31) ? 14 : 6;
                else if (sheen1)   s_tex[TEX_CANOPY][idx] = 230; /* full-bright sky specular streak */
                else if (sheen2)   s_tex[TEX_CANOPY][idx] = 226;
                else if (hud)      s_tex[TEX_CANOPY][idx] = 234; /* faint green cockpit HUD inside glass! */
                else {
                    int c = 154 + (y < 30 ? 5 : -2) + (int)((n1 - 0.5f) * 3.0f);
                    s_tex[TEX_CANOPY][idx] = (uint8_t)(c < 150 ? 150 : (c > 164 ? 164 : c));
                }
            }

            /* 4. TEX_FRIGATE: DOOM STARTAN/STARGR Warship Steel + Warm Alloy Ribbing + Lit Bridge Deck Ports */
            {
                bool seam = (x == 0 || y == 0 || (x & 31) == 0 || (y & 15) == 0);
                bool bevel = ((x & 31) == 1 || (y & 15) == 1);
                bool bronze = ((y & 31) >= 12 && (y & 31) <= 15);
                bool port = (((y & 15) >= 5 && (y & 15) <= 8) && ((x & 15) >= 4 && (x & 15) <= 10));
                if (seam)          s_tex[TEX_FRIGATE][idx] = 5;
                else if (port)     s_tex[TEX_FRIGATE][idx] = ((x & 1) ? 244 : 242); /* warm lit cruiser viewports */
                else if (bronze)   s_tex[TEX_FRIGATE][idx] = (uint8_t)(31 + (int)(n2 * 4.0f));
                else if (bevel)    s_tex[TEX_FRIGATE][idx] = 17;
                else               s_tex[TEX_FRIGATE][idx] = (uint8_t)(10 + (int)(n1 * 5.0f));
            }

            /* 5. TEX_BOSS_DREAD: Menacing DOOM TEKWALL/BRONZE Dreadnought Armor, Hazard Stripes & Glowing Crimson Conduits */
            {
                bool seam = (x == 0 || y == 0 || x == 32 || y == 32 || y == 63);
                bool hi   = (x == 1 || y == 1 || x == 33 || y == 33);
                bool haz  = (y >= 52 && y <= 60);
                bool pipe = (y >= 12 && y <= 18 && ((x >= 6 && x <= 26) || (x >= 38 && x <= 58)));
                bool ribs = (x >= 12 && x <= 20 && y >= 36 && y <= 48);
                if (seam)          s_tex[TEX_BOSS_DREAD][idx] = 3;
                else if (haz) {
                    bool yellow = (((x + y) >> 3) & 1) == 0;
                    s_tex[TEX_BOSS_DREAD][idx] = yellow ? 244 : 4; /* unmistakable industrial hazard chevrons! */
                } else if (pipe) {
                    if (y == 12 || y == 18 || (x & 3) == 0) s_tex[TEX_BOSS_DREAD][idx] = 6;
                    else s_tex[TEX_BOSS_DREAD][idx] = (y == 15) ? 254 : 250; /* glowing crimson reactor conduit! */
                } else if (ribs) {
                    s_tex[TEX_BOSS_DREAD][idx] = (y & 2) ? 28 : 35; /* DOOM bronze recessed ribs */
                } else if (hi) {
                    s_tex[TEX_BOSS_DREAD][idx] = 16;
                } else {
                    /* Weathered dark gunmetal & tarnished bronze warship armor */
                    int v = (x < 32) ? (8 + (int)(n2 * 6.0f)) : (29 + (int)(n2 * 6.0f));
                    s_tex[TEX_BOSS_DREAD][idx] = (uint8_t)v;
                }
            }

            /* 6. TEX_CLIFF_ALPINE: Multi-Hue Stratified Coastal Cliff Rock (sandstone + slate shadow + mossy seams + snow crest) */
            {
                float strata = sinf(y * 0.42f + n1 * 4.5f) * 0.5f + 0.5f;
                float crack  = fbm_tile(x * 0.25f + y * 0.08f, y * 0.25f, 16, 16, 91);
                if (y < 9 + (int)(n1 * 8.0f)) {
                    /* Sunlit snowy / pale limestone alpine crest */
                    s_tex[TEX_CLIFF_ALPINE][idx] = (uint8_t)(18 + (int)(n2 * 5.0f));
                } else if (crack < 0.26f) {
                    /* Deep dark slate rock fissure */
                    s_tex[TEX_CLIFF_ALPINE][idx] = (uint8_t)(169 + (int)(n2 * 4.0f));
                } else if (y > 46 && n2 > 0.58f) {
                    /* Lush emerald moss creeping up lower cliff ledges */
                    s_tex[TEX_CLIFF_ALPINE][idx] = (uint8_t)(93 + (int)(n1 * 7.0f));
                } else if (strata > 0.55f) {
                    /* Warm sunlit sandstone strata */
                    s_tex[TEX_CLIFF_ALPINE][idx] = (uint8_t)(31 + (int)(n2 * 7.0f));
                } else {
                    /* Cool weathered grey granite strata */
                    s_tex[TEX_CLIFF_ALPINE][idx] = (uint8_t)(173 + (int)(n2 * 6.0f));
                }
            }

            /* 7. TEX_FOREST_SLOPE: Lush Dappled Emerald Pine Canopy + Brown Cliff Boulders */
            {
                float d = fbm_tile(x * 0.25f, y * 0.25f, 16, 16, 123);
                if (d < 0.24f)      s_tex[TEX_FOREST_SLOPE][idx] = (uint8_t)(29 + (int)(n2 * 5.0f)); /* boulder outcrop */
                else if (d < 0.42f) s_tex[TEX_FOREST_SLOPE][idx] = (uint8_t)(90 + (int)(n2 * 4.0f)); /* deep pine shadow */
                else if (d < 0.72f) s_tex[TEX_FOREST_SLOPE][idx] = (uint8_t)(95 + (int)(n2 * 6.0f)); /* vibrant forest green */
                else                s_tex[TEX_FOREST_SLOPE][idx] = (uint8_t)(101 + (int)(n2 * 5.0f)); /* sunlit treetops */
            }

            /* 8. TEX_ASTEROID: Multi-Hue Cratered Space Regolith (5 3D-Shaded Craters + Gold/Cyan Ore!) */
            {
                int base = 172 + (int)((n1 - 0.5f) * 8.0f);
                static const int CR[5][3] = {{14,16,9}, {46,40,11}, {44,14,7}, {18,48,8}, {32,28,6}};
                int hit_cr = 0;
                for (int k = 0; k < 5; k++) {
                    int dx = x - CR[k][0], dy = y - CR[k][1];
                    int r2 = dx * dx + dy * dy;
                    int r = CR[k][2];
                    if (r2 < (r - 2) * (r - 2)) {
                        base = 169 + (int)(n2 * 2.0f); /* deep shadowed crater bowl */
                        hit_cr = 1;
                    } else if (r2 <= (r + 1) * (r + 1)) {
                        base = (dx + dy < 0) ? 181 : 170; /* crisp sunlit upper-left vs shaded lower-right rim! */
                        hit_cr = 1;
                    }
                }
                if (!hit_cr && (nhash(x, y, 808) & 127) == 0) {
                    s_tex[TEX_ASTEROID][idx] = 245; /* glinting gold ore vein */
                } else if (!hit_cr && n2 > 0.78f) {
                    s_tex[TEX_ASTEROID][idx] = (uint8_t)(30 + (int)(n1 * 5.0f)); /* warm iron-oxide mineral patch */
                } else {
                    if (base < 168) base = 168; else if (base > 183) base = 183;
                    s_tex[TEX_ASTEROID][idx] = (uint8_t)base;
                }
            }

            /* 9. TEX_ARCH_TECH: DOOM SUPPORT3 / LITEBLU4 Sci-Fi Suspension Mega-Gate! */
            {
                bool frame  = (x <= 3 || x >= 60 || y <= 2 || y >= 61);
                bool truss  = (abs(x - y) <= 2 || abs((63 - x) - y) <= 2);
                bool haz    = (y >= 4 && y <= 9);
                bool beacon = (y >= 26 && y <= 37 && x >= 24 && x <= 39);
                bool bstrip = (x >= 29 && x <= 34 && (y & 7) >= 2 && (y & 7) <= 5);
                if (beacon) {
                    if (x == 24 || x == 39 || y == 26 || y == 37) s_tex[TEX_ARCH_TECH][idx] = 5;
                    else s_tex[TEX_ARCH_TECH][idx] = (y >= 29 && y <= 34) ? 230 : 226; /* bright cyan docking beacon! */
                } else if (haz) {
                    s_tex[TEX_ARCH_TECH][idx] = (((x + y) >> 3) & 1) ? 244 : 5; /* yellow/black caution trim */
                } else if (frame) {
                    s_tex[TEX_ARCH_TECH][idx] = (x == 2 || y == 1) ? 19 : 9;
                } else if (truss) {
                    s_tex[TEX_ARCH_TECH][idx] = (abs(x - y) == 0 || abs((63 - x) - y) == 0) ? 15 : 7; /* recessed truss strut */
                } else if (bstrip) {
                    s_tex[TEX_ARCH_TECH][idx] = 225;
                } else {
                    s_tex[TEX_ARCH_TECH][idx] = (uint8_t)(16 + (int)(n2 * 4.0f));
                }
            }

            /* 10. TEX_GOLD_RING: Ornate Burnished Gold/Bronze Warp Ring + Glowing Electric Cyan Core! */
            {
                bool core = (y >= 26 && y <= 37);
                bool rib  = ((x & 15) <= 1);
                if (core && !rib)  s_tex[TEX_GOLD_RING][idx] = (y >= 29 && y <= 34) ? 230 : 226;
                else if (rib)      s_tex[TEX_GOLD_RING][idx] = 27;
                else if (y == 25 || y == 38) s_tex[TEX_GOLD_RING][idx] = 110;
                else               s_tex[TEX_GOLD_RING][idx] = (uint8_t)(116 + (y < 25 ? 6 : 1) + (int)(n2 * 3.0f));
            }

            /* 11. TEX_TRENCH_WALL: Classic DOOM TEKWALL4 / COMPBLUE Orbital Trench Monolith! */
            {
                bool seam = ((x & 31) == 0 || (y & 15) == 0);
                bool pipe = (x >= 26 && x <= 30);
                bool led_panel = (((y & 15) >= 4 && (y & 15) <= 11) && ((x & 15) >= 3 && (x & 15) <= 11));
                if (seam)          s_tex[TEX_TRENCH_WALL][idx] = 4;
                else if (pipe)     s_tex[TEX_TRENCH_WALL][idx] = (x == 28) ? 37 : 29; /* bronze vertical conduit pipe */
                else if (led_panel) {
                    uint32_t rh = nhash(x >> 2, y >> 2, 111);
                    if ((y & 3) == 0 || (x & 3) == 0) s_tex[TEX_TRENCH_WALL][idx] = 5;
                    else if ((rh & 7) == 0) s_tex[TEX_TRENCH_WALL][idx] = 244; /* amber alert LED */
                    else if ((rh & 3) != 0) s_tex[TEX_TRENCH_WALL][idx] = 226; /* glowing cyan server bank! */
                    else                    s_tex[TEX_TRENCH_WALL][idx] = 48;
                } else {
                    s_tex[TEX_TRENCH_WALL][idx] = (uint8_t)(8 + (int)(n2 * 5.0f));
                }
            }

            /* 12. TEX_VIPER: Carbon-Crimson Enemy Starfighter Armor + Amber Intake Slits */
            {
                bool seam = (x == 0 || y == 0 || x == 32 || y == 32);
                bool slit = (y >= 20 && y <= 26 && x >= 10 && x <= 24);
                bool dark = (x >= 40 && x <= 48);
                if (seam)          s_tex[TEX_VIPER][idx] = 69;
                else if (slit)     s_tex[TEX_VIPER][idx] = ((y & 1) ? 243 : 246);
                else if (dark)     s_tex[TEX_VIPER][idx] = (uint8_t)(7 + (int)(n2 * 4.0f));
                else               s_tex[TEX_VIPER][idx] = (uint8_t)(75 + (int)(n1 * 6.0f));
            }

            /* 13. TEX_VOLCANIC: Classic DOOM ROCKRED1 / ASHWALL Charred Basalt + Glowing Molten Lava Veins! */
            {
                float vein = fabsf(fbm_tile(x * 0.125f, y * 0.125f, 8, 8, 222) - 0.50f);
                if (vein < 0.045f)      s_tex[TEX_VOLCANIC][idx] = 246; /* incandescent white-gold lava heart! */
                else if (vein < 0.085f) s_tex[TEX_VOLCANIC][idx] = 242; /* blazing orange magma crack! */
                else if (vein < 0.125f) s_tex[TEX_VOLCANIC][idx] = 74;  /* hot scorched crimson rim */
                else                    s_tex[TEX_VOLCANIC][idx] = (uint8_t)(169 + (int)(n2 * 6.0f)); /* dark basalt */
            }

            /* 14. TEX_BOSS_CORE: Fractured Incandescent Reactor Crystal + Dark Steel Containment Grid */
            {
                bool bar = ((x & 15) <= 1 || (y & 15) <= 1);
                if (bar)                s_tex[TEX_BOSS_CORE][idx] = 7;
                else if (n2 > 0.65f)    s_tex[TEX_BOSS_CORE][idx] = 246; /* blazing gold plasma heart */
                else if (n2 > 0.35f)    s_tex[TEX_BOSS_CORE][idx] = 252; /* incandescent crimson core */
                else                    s_tex[TEX_BOSS_CORE][idx] = 242;
            }
        }
    }
}

/* ------------------------------------------------------------------ 4 Procedural 64x64 DOOM VISPLANE Flats */

static void build_doom_flats(void)
{
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            int idx = (y << 6) | x;
            float n1 = fbm_tile(x * 0.125f, y * 0.125f, 8, 8, 301);
            float n2 = fbm_tile(x * 0.25f,  y * 0.125f, 16, 8, 317);

            /* Flat 0: Valkyrie Ocean — silky azure-turquoise swells & crisp sparse sunlit whitecap foam */
            {
                float wave = sinf((x * 0.196f) + (y * 0.294f) + n1 * 3.6f) * 0.5f + 0.5f;
                float crest = wave * 0.68f + n2 * 0.32f;
                if (crest > 0.90f)      s_flat[0][idx] = 65; /* crisp sunlit seafoam whitecap */
                else if (crest > 0.72f) s_flat[0][idx] = (uint8_t)(157 + (int)(n2 * 3.0f)); /* vivid turquoise swell */
                else if (crest > 0.34f) s_flat[0][idx] = (uint8_t)(53 + (int)(crest * 6.0f)); /* rich ocean cerulean */
                else                    s_flat[0][idx] = (uint8_t)(48 + (int)(n1 * 4.0f)); /* deep sapphire trough */
            }

            /* Flat 1: Titan Belt deep space fallback */
            s_flat[1][idx] = (uint8_t)(128 + (int)(n1 * 4.0f));

            /* Flat 2: Classic DOOM LAVA1 — charred obsidian crust islands split by full-bright glowing magma! */
            {
                float v = fbm_tile(x * 0.125f, y * 0.125f, 8, 8, 404);
                float r = fabsf(v - 0.50f);
                if (r < 0.06f)          s_flat[2][idx] = 246; /* incandescent white-gold magma core */
                else if (r < 0.13f)     s_flat[2][idx] = 243; /* blazing orange lava river */
                else if (r < 0.19f)     s_flat[2][idx] = 240; /* glowing deep lava edge */
                else if (r < 0.24f)     s_flat[2][idx] = 73;  /* scorching dark red rim */
                else                    s_flat[2][idx] = (uint8_t)(169 + (int)(n2 * 4.0f)); /* cooled black basalt */
            }

            /* Flat 3: Classic DOOM FLAT14 / TLITE6_4 — armored steel orbital deck plates + glowing cyan floor panels! */
            {
                bool seam = (x == 0 || y == 0 || x == 32 || y == 32);
                bool hi   = (x == 1 || y == 1 || x == 33 || y == 33);
                bool light = (x >= 10 && x <= 22 && y >= 10 && y <= 22);
                bool grate = (x >= 38 && x <= 58 && y >= 38 && y <= 58 && ((x & 3) == 0 || (y & 3) == 0));
                bool haz   = (y >= 29 && y <= 31 && x >= 34 && x <= 62);
                if (seam)          s_flat[3][idx] = 4;
                else if (light) {
                    if (x == 10 || x == 22 || y == 10 || y == 22) s_flat[3][idx] = 6;
                    else s_flat[3][idx] = (x >= 13 && x <= 19 && y >= 13 && y <= 19) ? 230 : 226; /* full-bright floor LED! */
                } else if (haz)    s_flat[3][idx] = (((x >> 2) & 1) ? 244 : 4);
                else if (grate)    s_flat[3][idx] = 5;
                else if (hi)       s_flat[3][idx] = 15;
                else               s_flat[3][idx] = (uint8_t)(8 + (int)(n2 * 4.0f));
            }
        }
    }
}

/* ------------------------------------------------------------------ 256x96 DOOM Cylindrical Painted SKY Panorama */

static void build_doom_sky(int theme)
{
    for (int y = 0; y < SKY_H; y++) {
        float ty = (float)y / (float)(SKY_H - 1); /* 0 = zenith, 1 = horizon */
        for (int x = 0; x < SKY_W; x++) {
            /* Base atmospheric sky gradient from PLAYPAL[184..207] */
            int si = 184 + (int)(ty * 23.0f);
            if (si > 207) si = 207;
            uint8_t col = (uint8_t)si;

            /* Multi-octave painterly fBm clouds / cosmic nebula! */
            float cn = fbm_tile(x * 0.047f, y * 0.095f, 12, 9, 500 + theme * 19);
            float cn2 = fbm_tile(x * 0.094f + 3.1f, y * 0.19f, 24, 18, 600 + theme * 19);
            float cloud = cn * 0.68f + cn2 * 0.32f;

            if (theme == 0) {
                /* Valkyrie Ocean: sunlit painterly cumulus clouds (warm white tops, azure undersides!) */
                float band = sinf(ty * 3.14159f);
                if (cloud * band > 0.42f && y < SKY_H - 10) {
                    float cval = (cloud * band - 0.42f) * 3.8f;
                    /* Bright sunlit upper edge, soft cool silver-blue belly */
                    float up_lit = fbm_tile(x * 0.047f, (y - 3) * 0.095f, 12, 9, 500);
                    bool top = (up_lit < cn + 0.03f);
                    if (cval > 0.65f && top)      col = 23; /* pure sunlit cloud white */
                    else if (cval > 0.35f && top) col = 21;
                    else if (cval > 0.25f)        col = 18;
                    else                          col = 64; /* cool soft blue cloud underside */
                }
            } else if (theme == 1) {
                /* Titan Belt: smooth Bayer-dithered multi-hue cosmic galaxy nebula + crisp starfield! */
                float diag = sinf((x * 0.0245f) + ty * 2.4f) * 0.5f + 0.5f;
                float neb = cloud * (0.45f + 0.65f * diag) + (((x ^ y) & 1) ? 0.025f : -0.025f);
                if (neb > 0.66f)      col = (cn2 > 0.52f) ? 139 : 154; /* luminous violet/cyan core wisp */
                else if (neb > 0.56f) col = 135;
                else if (neb > 0.47f) col = 132;
                else if (neb > 0.39f) col = 129;
                if ((nhash(x, y, 777) & 95) == 0) col = ((x & 3) == 0) ? 228 : ((x & 5) == 0 ? 245 : 211);
            } else if (theme == 2) {
                /* Solaris Caldera: DOOM E3 glowing crimson-amber volcanic storm clouds! */
                if (cloud > 0.48f && y < SKY_H - 8) {
                    float cval = (cloud - 0.48f) * 3.0f;
                    col = (y > SKY_H / 2 && cval > 0.45f) ? 120 : (cval > 0.55f ? 81 : 71);
                }
            } else {
                /* Hyperion Trench: deep starry space + crisp atmospheric orbital aurora bands */
                if (ty < 0.72f && (nhash(x, y, 999) & 95) == 0) {
                    col = ((x & 3) == 0) ? 228 : 211;
                }
                if (cloud > 0.62f && ty > 0.35f && ty < 0.85f) {
                    col = (uint8_t)(152 + (int)((cloud - 0.62f) * 22.0f));
                }
            }

            /* Distant DOOM SKY1/SKY2-style layered craggy mountain / citadel silhouette along bottom of SKY! */
            float ax = x * (6.2831853f / (float)SKY_W);
            int mh = 0;
            if (theme == 0) {
                /* Far sunlit misty mountain range + closer coastal peaks */
                float r1 = 8.0f + sinf(ax * 3.0f) * 5.0f + sinf(ax * 7.0f + 1.2f) * 3.0f + cn2 * 5.0f;
                mh = (int)r1;
                if (y >= SKY_H - mh) {
                    int d = y - (SKY_H - mh);
                    col = (d < 2) ? 65 : (d < 6 ? 60 : 54); /* sunlit misty distant alpine range! */
                }
            } else if (theme == 2) {
                /* Jagged volcanic caldera spires backlit by glowing magma haze! */
                float r1 = 10.0f + fabsf(sinf(ax * 4.0f)) * 9.0f + fabsf(cosf(ax * 9.0f)) * 4.0f;
                mh = (int)r1;
                if (y >= SKY_H - mh) {
                    int d = y - (SKY_H - mh);
                    col = (d < 2) ? 243 : (d < 5 ? 72 : 169); /* molten rim-lit black volcano ridges! */
                }
            } else if (theme == 3) {
                /* Towering futuristic orbital defense citadel silhouette with lit cyan windows! */
                int bx = x >> 3;
                mh = 6 + (int)(nhash(bx, 42, 3) % 14);
                if (y >= SKY_H - mh) {
                    bool win = (((x & 7) >= 2 && (x & 7) <= 5) && ((y & 3) == 1) && ((nhash(bx, y >> 2, 7) & 3) != 0));
                    col = win ? 226 : (uint8_t)(5 + ((x & 7) == 1 ? 3 : 0));
                }
            }

            s_sky[y][x] = col;
        }
    }

    /* Paint Aspect-Corrected Perfectly Round Sun + Corona Halo OR Shaded Ringed Planet into SKY panorama! */
    int sx = 166, sy = (theme == 1) ? 24 : 36;
    float ay = (theme == 1) ? 2.35f : 1.33f; /* exact vertical screen-stretch compensation! */
    int sr = (theme == 1) ? 20 : (theme == 3 ? 16 : 12);
    int hr = sr + (theme == 1 ? 2 : 10);
    int ry_max = (int)(hr / ay) + 2;
    for (int py = sy - ry_max; py <= sy + ry_max; py++) {
        if (py < 0 || py >= SKY_H) continue;
        for (int dx = -hr; dx <= hr; dx++) {
            int px = (sx + dx + SKY_W) & (SKY_W - 1);
            float dy_s = (float)(py - sy) * ay;
            float d2 = (float)(dx * dx) + dy_s * dy_s;
            if (d2 <= (float)(sr * sr)) {
                if (theme == 1) {
                    /* Giant Saturn-like gas giant with swirling bands + dramatic shadow crescent! */
                    float b = sinf(dy_s * 0.42f + vnoise_tile(px * 0.2f, py * 0.4f, 16, 16, 44) * 1.3f);
                    int sh = 137 + (int)(b * 4.0f) - (dx + 6) / 2;
                    if (sh < 128) sh = 128; else if (sh > 146) sh = 146;
                    s_sky[py][px] = (uint8_t)sh;
                } else if (theme == 3) {
                    /* Glowing blue-cyan orbital planet crescent with swirling white cloud bands */
                    float cl = fbm_tile(px * 0.15f, py * 0.20f, 16, 16, 88);
                    int lit = 158 - (dx + 5) / 2 + (cl > 0.58f ? 6 : 0);
                    if (dx > 8) lit = 46;
                    if (lit < 45) lit = 45; else if (lit > 167) lit = 167;
                    s_sky[py][px] = (uint8_t)lit;
                } else {
                    s_sky[py][px] = (d2 < (float)(sr * sr) * 0.52f) ? 247 : 244;
                }
            } else if (theme != 1 && d2 <= (float)(hr * hr)) {
                if (((px + py) & 1) == 0 && d2 < (float)((sr + 6) * (sr + 6))) {
                    s_sky[py][px] = (theme == 3) ? 226 : 244;
                }
            }
        }
    }
    if (theme == 1) {
        /* Aspect-corrected Saturn golden rings angled cleanly across the gas giant! */
        for (int dr = -1; dr <= 1; dr++) {
            for (int dx = -sr - 18; dx <= sr + 18; dx++) {
                int px = (sx + dx + SKY_W) & (SKY_W - 1);
                int py = sy + (int)roundf(((float)dx * 0.28f) / ay) + dr;
                if (py >= 0 && py < SKY_H) {
                    s_sky[py][px] = (dr == 0) ? 245 : 119;
                }
            }
        }
    }
}

void e3d_set_theme(int stage_theme)
{
    stage_theme = ((stage_theme % 4) + 4) % 4;
    if (stage_theme == s_theme) return;
    s_theme = stage_theme;
    build_playpal_and_colormap(stage_theme);
    build_doom_sky(stage_theme);
}

void e3d_init(void)
{
#ifdef ESP_PLATFORM
    if (!s_tris) s_tris = heap_caps_calloc(MAX_TRIS, sizeof(tri3d_t), MALLOC_CAP_SPIRAM);
    /* Put hot 64x64 textures, VISPLANE flats & SKY panorama in zero-wait-state internal SRAM! */
    if (!s_tex)  s_tex  = heap_caps_calloc(TEX_COUNT, 64 * 64, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_flat) s_flat = heap_caps_calloc(4, 64 * 64, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_sky)  s_sky  = heap_caps_calloc(SKY_H, SKY_W, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_tex)  s_tex  = heap_caps_calloc(TEX_COUNT, 64 * 64, MALLOC_CAP_SPIRAM);
    if (!s_flat) s_flat = heap_caps_calloc(4, 64 * 64, MALLOC_CAP_SPIRAM);
    if (!s_sky)  s_sky  = heap_caps_calloc(SKY_H, SKY_W, MALLOC_CAP_SPIRAM);
#endif
    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int q = VIEW_R * VIEW_R + VIEW_R - dy * dy;
        int hw = q > 0 ? (int)sqrtf((float)q) : -1;
        e3d_xa[y] = hw < 0 ? 0 : (uint8_t)(LC - hw);
        e3d_xb[y] = hw < 0 ? 0 : (uint8_t)(LC + hw + 1);
    }
    build_doom_textures();
    build_doom_flats();
    s_theme = -1;
    e3d_set_theme(0);
}

/* ------------------------------------------------------------------ 3D Transforms & Frame Setup */

mat3_t e3d_rot_euler(float pitch, float yaw, float roll)
{
    float cp = cosf(pitch), sp = sinf(pitch);
    float cy = cosf(yaw),   sy = sinf(yaw);
    float cr = cosf(roll),  sr = sinf(roll);
    mat3_t R;
    R.m[0] = cy * cr + sy * sp * sr;
    R.m[1] = -cy * sr + sy * sp * cr;
    R.m[2] = sy * cp;
    R.m[3] = cp * sr;
    R.m[4] = cp * cr;
    R.m[5] = -sp;
    R.m[6] = -sy * cr + cy * sp * sr;
    R.m[7] = sy * sr + cy * sp * cr;
    R.m[8] = cy * cp;
    return R;
}

mat3_t e3d_mat_mul(const mat3_t *a, const mat3_t *b)
{
    mat3_t o;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            o.m[r * 3 + c] = a->m[r * 3 + 0] * b->m[0 * 3 + c] +
                             a->m[r * 3 + 1] * b->m[1 * 3 + c] +
                             a->m[r * 3 + 2] * b->m[2 * 3 + c];
        }
    }
    return o;
}

static inline vec3_t mat_vec(const mat3_t *m, vec3_t v)
{
    vec3_t o = {
        m->m[0] * v.x + m->m[1] * v.y + m->m[2] * v.z,
        m->m[3] * v.x + m->m[4] * v.y + m->m[5] * v.z,
        m->m[6] * v.x + m->m[7] * v.y + m->m[8] * v.z,
    };
    return o;
}

static inline vec3_t world_to_cam(vec3_t p)
{
    vec3_t d = {p.x - s_cam.x, p.y - s_cam.y, p.z - s_cam.z};
    return mat_vec(&s_cam_rot, d);
}

void e3d_begin_frame(const e3d_cam_t *cam)
{
    s_cam = *cam;
    e3d_set_theme(cam->stage_theme);

    mat3_t cw = e3d_rot_euler(cam->pitch, cam->yaw, cam->roll);
    s_cam_rot.m[0] = cw.m[0]; s_cam_rot.m[1] = cw.m[3]; s_cam_rot.m[2] = cw.m[6];
    s_cam_rot.m[3] = cw.m[1]; s_cam_rot.m[4] = cw.m[4]; s_cam_rot.m[5] = cw.m[7];
    s_cam_rot.m[6] = cw.m[2]; s_cam_rot.m[7] = cw.m[5]; s_cam_rot.m[8] = cw.m[8];

    vec3_t sun = {cam->sun_x, cam->sun_y, cam->sun_z};
    float sl = sqrtf(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z) + 1e-6f;
    sun.x /= sl; sun.y /= sl; sun.z /= sl;
    s_sun_cam = mat_vec(&s_cam_rot, sun);

    s_roll_sin = sinf(cam->roll);
    s_roll_cos = cosf(cam->roll);
    s_roll_tan = (fabsf(s_roll_cos) > 0.2f) ? (s_roll_sin / s_roll_cos) : 0.0f;
    s_horizon_y = (float)LC - tanf(cam->pitch) * cam->fov_scale;

    /* Precompute DOOM R_MapPlane perspective depth, X-step, and distance-diminishing COLORMAP LUT! */
    bool has_ground = (s_cam.ground_y > -500.0f);
    if (has_ground) {
        float cam_h = s_cam.y - s_cam.ground_y;
        if (cam_h < 2.0f) cam_h = 2.0f;
        /* Scale floor texels to 64x64 world tiling (1 tile = 16 world units -> 4 texels/unit!) */
        float k = cam_h * s_cam.fov_scale * (4.0f * 65536.0f);
        for (int dy = 0; dy < 256; dy++) {
            float z_units = (cam_h * s_cam.fov_scale) / (float)(dy + 2);
            int32_t zw_fp = (int32_t)(k / (float)(dy + 2));
            s_z_lut[dy] = zw_fp;
            s_sx_step_lut[dy] = (int32_t)((z_units * 4.0f * 65536.0f) / s_cam.fov_scale);
            /* DOOM depth-diminishing COLORMAP curve: bright near (L=5), fading smoothly into horizon fog (L=30)! */
            float f = (z_units - 22.0f) / 185.0f;
            if (f < 0.0f) f = 0.0f; else if (f > 1.0f) f = 1.0f;
            int li = 5 + (int)(f * 25.0f);
            if (li > 30) li = 30;
            s_z_light_lut[dy] = (uint8_t)li;
        }
    }

    s_ntris = 0;
    s_nnodes = 0;
    s_nfx = 0;
    for (int b = 0; b < NBANDS; b++) s_band_head[b] = -1;
}

int e3d_stat_tris(void) { return s_ntris; }

bool e3d_project_point(vec3_t world_pos, float *sx, float *sy, float *inv_z_out)
{
    vec3_t c = world_to_cam(world_pos);
    if (c.z < Z_NEAR) return false;
    float iz = 1.0f / c.z;
    if (sx) *sx = (float)LC + c.x * s_cam.fov_scale * iz;
    if (sy) *sy = (float)LC - c.y * s_cam.fov_scale * iz;
    if (inv_z_out) *inv_z_out = iz;
    return true;
}

/* ------------------------------------------------------------------ Geometry Clipping & Band Binning */

static void emit_projected_tri(float x0, float y0, float z0, float l0, float uz0, float vz0,
                               float x1, float y1, float z1, float l1, float uz1, float vz1,
                               float x2, float y2, float z2, float l2, float uz2, float vz2,
                               uint8_t mat, uint8_t tex, uint8_t flags)
{
    if (s_ntris >= MAX_TRIS) return;

    float area2 = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (!(flags & E3D_TWOSIDED)) {
        if (area2 <= 0.25f) return;
    } else {
        if (fabsf(area2) <= 0.25f) return;
        if (area2 < 0.0f) {
            float tx = x1, ty = y1, tz = z1, tl = l1, tu = uz1, tv = vz1;
            x1 = x2; y1 = y2; z1 = z2; l1 = l2; uz1 = uz2; vz1 = vz2;
            x2 = tx; y2 = ty; z2 = tz; l2 = tl; uz2 = tu; vz2 = tv;
            area2 = -area2;
        }
    }

    float minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    float maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    if (maxx < 0.0f || minx >= (float)LW) return;

    /* Sort vertices by Y ascending (y0 <= y1 <= y2) */
    if (y1 < y0) {
        float tx = x0, ty = y0, tz = z0, tl = l0, tu = uz0, tv = vz0;
        x0 = x1; y0 = y1; z0 = z1; l0 = l1; uz0 = uz1; vz0 = vz1;
        x1 = tx; y1 = ty; z1 = tz; l1 = tl; uz1 = tu; vz1 = tv;
        area2 = -area2;
    }
    if (y2 < y1) {
        float tx = x1, ty = y1, tz = z1, tl = l1, tu = uz1, tv = vz1;
        x1 = x2; y1 = y2; z1 = z2; l1 = l2; uz1 = uz2; vz1 = vz2;
        x2 = tx; y2 = ty; z2 = tz; l2 = tl; uz2 = tu; vz2 = tv;
        area2 = -area2;
        if (y1 < y0) {
            tx = x0; ty = y0; tz = z0; tl = l0; tu = uz0; tv = vz0;
            x0 = x1; y0 = y1; z0 = z1; l0 = l1; uz0 = uz1; vz0 = vz1;
            x1 = tx; y1 = ty; z1 = tz; l1 = tl; uz1 = tu; vz1 = tv;
            area2 = -area2;
        }
    }

    int y_top = (int)ceilf(y0);
    int y_mid = (int)ceilf(y1);
    int y_bot = (int)ceilf(y2);
    int iy0 = y_top < 0 ? 0 : y_top;
    int iy2 = y_bot > LH ? LH : y_bot;
    if (iy2 <= 0 || iy0 >= LH || iy0 >= iy2) return;

    float dy_long = y2 - y0;
    if (dy_long < 1e-4f) return;
    float inv_long = 1.0f / dy_long;
    float dx_long  = (x2 - x0) * inv_long;

    float dy_top  = y1 - y0;
    float inv_top = (dy_top >= 1e-4f) ? (1.0f / dy_top) : 0.0f;
    float dy_bot  = y2 - y1;
    float inv_bot = (dy_bot >= 1e-4f) ? (1.0f / dy_bot) : 0.0f;

    float inv_a = 1.0f / area2;
    float dzdx  = ((z1  - z0)  * dy_long - (z2  - z0)  * dy_top) * inv_a;
    float dldx  = ((l1  - l0)  * dy_long - (l2  - l0)  * dy_top) * inv_a;
    float duzdx = ((uz1 - uz0) * dy_long - (uz2 - uz0) * dy_top) * inv_a;
    float dvzdx = ((vz1 - vz0) * dy_long - (vz2 - vz0) * dy_top) * inv_a;
    if (dzdx > 12000.0f) dzdx = 12000.0f; else if (dzdx < -12000.0f) dzdx = -12000.0f;
    if (dldx > 64.0f)    dldx = 64.0f;    else if (dldx < -64.0f)    dldx = -64.0f;

    int idx = s_ntris++;
    tri3d_t *t = &s_tris[idx];
    t->x0 = x0; t->y0 = y0; t->z0 = z0; t->l0 = l0; t->uz0 = uz0; t->vz0 = vz0;
    t->x1 = x1; t->y1 = y1; t->z1 = z1; t->l1 = l1; t->uz1 = uz1; t->vz1 = vz1;
    t->x2 = x2; t->y2 = y2;
    t->dx_long  = dx_long;
    t->dz_long  = (z2  - z0)  * inv_long;
    t->dl_long  = (l2  - l0)  * inv_long;
    t->duz_long = (uz2 - uz0) * inv_long;
    t->dvz_long = (vz2 - vz0) * inv_long;
    t->dx_top   = (x1  - x0)  * inv_top; t->dz_top  = (z1  - z0)  * inv_top; t->dl_top  = (l1  - l0)  * inv_top;
    t->duz_top  = (uz1 - uz0) * inv_top; t->dvz_top = (vz1 - vz0) * inv_top;
    t->dx_bot   = (x2  - x1)  * inv_bot; t->dz_bot  = (z2  - z1)  * inv_bot; t->dl_bot  = (l2  - l1)  * inv_bot;
    t->duz_bot  = (uz2 - uz1) * inv_bot; t->dvz_bot = (vz2 - vz1) * inv_bot;
    t->dzdx = dzdx; t->dldx = dldx; t->duzdx = duzdx; t->dvzdx = dvzdx;
    t->dzdx_fp = (int32_t)(dzdx * 65536.0f);
    t->dldx_fp = (int32_t)(dldx * 65536.0f);
    t->y_top = (int16_t)y_top;
    t->y_mid = (int16_t)y_mid;
    t->y_bot = (int16_t)y_bot;
    t->long_on_left = ((x0 + dx_long * dy_top) <= x1) ? 1 : 0;
    t->base_col = s_mat_base[mat & 15u];
    t->tex      = (tex < TEX_COUNT) ? tex : TEX_NONE;
    t->flags    = flags;

    int b0 = iy0 / BAND_H;
    int b1 = (iy2 - 1) / BAND_H;
    if (b0 < 0) b0 = 0;
    if (b1 >= NBANDS) b1 = NBANDS - 1;
    for (int b = b0; b <= b1; b++) {
        if (s_nnodes >= MAX_NODES) break;
        int ni = s_nnodes++;
        s_nodes[ni].tri_idx = (int16_t)idx;
        s_nodes[ni].next = s_band_head[b];
        s_band_head[b] = (int16_t)ni;
    }
}

typedef struct { float x, y, z, l, u, v; } cvert_t;

static inline cvert_t clip_lerp(cvert_t a, cvert_t b)
{
    float t = (Z_NEAR - a.z) / (b.z - a.z);
    cvert_t o = {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        Z_NEAR,
        a.l + (b.l - a.l) * t,
        a.u + (b.u - a.u) * t,
        a.v + (b.v - a.v) * t,
    };
    return o;
}

static void project_and_emit(cvert_t a, cvert_t b, cvert_t c, uint8_t mat, uint8_t tex, uint8_t flags)
{
    float fov = s_cam.fov_scale;
    float ia = 1.0f / a.z, ib = 1.0f / b.z, ic = 1.0f / c.z;
    float za = ia * INV_Z_SCALE; if (za > 32000.0f) za = 32000.0f; else if (za < 1.0f) za = 1.0f;
    float zb = ib * INV_Z_SCALE; if (zb > 32000.0f) zb = 32000.0f; else if (zb < 1.0f) zb = 1.0f;
    float zc = ic * INV_Z_SCALE; if (zc > 32000.0f) zc = 32000.0f; else if (zc < 1.0f) zc = 1.0f;
    /* Perspective-correct attributes: u*z_inv and v*z_inv (linear in screen space!) */
    emit_projected_tri((float)LC + a.x * fov * ia, (float)LC - a.y * fov * ia, za, a.l, a.u * za, a.v * za,
                       (float)LC + b.x * fov * ib, (float)LC - b.y * fov * ib, zb, b.l, b.u * zb, b.v * zb,
                       (float)LC + c.x * fov * ic, (float)LC - c.y * fov * ic, zc, c.l, c.u * zc, c.v * zc,
                       mat, tex, flags);
}

static void clip_and_emit(cvert_t v0, cvert_t v1, cvert_t v2, uint8_t mat, uint8_t tex, uint8_t flags)
{
    if (v0.z > Z_FAR && v1.z > Z_FAR && v2.z > Z_FAR) return;
    bool i0 = v0.z >= Z_NEAR, i1 = v1.z >= Z_NEAR, i2 = v2.z >= Z_NEAR;
    int nin = (int)i0 + (int)i1 + (int)i2;
    if (nin == 0) return;
    if (nin == 3) {
        project_and_emit(v0, v1, v2, mat, tex, flags);
        return;
    }
    cvert_t in[3] = {v0, v1, v2};
    cvert_t out[4];
    int no = 0;
    for (int i = 0; i < 3; i++) {
        cvert_t cur = in[i], nxt = in[(i + 1) % 3];
        bool ci = cur.z >= Z_NEAR, ni = nxt.z >= Z_NEAR;
        if (ci) {
            out[no++] = cur;
            if (!ni) out[no++] = clip_lerp(cur, nxt);
        } else if (ni) {
            out[no++] = clip_lerp(cur, nxt);
        }
    }
    if (no >= 3) project_and_emit(out[0], out[1], out[2], mat, tex, flags);
    if (no == 4) project_and_emit(out[0], out[2], out[3], mat, tex, flags);
}

/* Compute DOOM COLORMAP light index (0 = blazing bright/specular .. 31 = deep shadow & distance haze!) */
static inline float shade_vertex_cmap(vec3_t cam_p, vec3_t cam_n, uint8_t flags)
{
    if (flags & E3D_UNLIT) return 2.0f;

    float ndl = cam_n.x * s_sun_cam.x + cam_n.y * s_sun_cam.y + cam_n.z * s_sun_cam.z;
    if (ndl < 0.0f) ndl = 0.0f;

    /* Hemisphere sky bounce + crisp Blinn-Phong specular glint */
    float sky_fill = cam_n.y > 0.0f ? cam_n.y * 0.14f : 0.0f;
    float hx = s_sun_cam.x, hy = s_sun_cam.y, hz = s_sun_cam.z - 1.0f;
    float hlen = sqrtf(hx * hx + hy * hy + hz * hz) + 1e-5f;
    float ndh = (cam_n.x * hx + cam_n.y * hy + cam_n.z * hz) / hlen;
    float spec = 0.0f;
    if (ndh > 0.62f) {
        float s2 = (ndh - 0.62f) * 2.63f;
        spec = s2 * s2 * 0.42f;
    }

    float bright = 0.36f + sky_fill + ndl * 0.58f + spec; /* crisp visibility even on shadowed space craters! */
    float li = (1.28f - bright) * 21.0f;

    /* Authentic DOOM distance-diminishing depth haze! */
    if (cam_p.z > 48.0f) {
        float df = (cam_p.z - 48.0f) / (s_cam.fog_end - 48.0f);
        if (df > 1.0f) df = 1.0f;
        li += df * 15.0f;
    }
    if (li < 0.0f) li = 0.0f;
    if (li > 30.8f) li = 30.8f;
    return li;
}

void e3d_submit_mesh_nonuniform(const mesh3d_t *mesh, vec3_t pos, const mat3_t *rot,
                                vec3_t scale, uint8_t override_tex, uint8_t extra_flags)
{
    if (!mesh || mesh->nverts > MAX_MESH_V) return;

    vec3_t ctr = world_to_cam(pos);
    float max_s = scale.x > scale.y ? (scale.x > scale.z ? scale.x : scale.z)
                                    : (scale.y > scale.z ? scale.y : scale.z);
    float rad = max_s * 2.45f;
    if (ctr.z + rad < Z_NEAR || ctr.z - rad > Z_FAR) return;
    if (ctr.z > rad) {
        float xlim = ctr.z * ((float)LC / s_cam.fov_scale) + rad;
        if (fabsf(ctr.x) > xlim || fabsf(ctr.y) > xlim) return;
    }

    mat3_t M = rot ? e3d_mat_mul(&s_cam_rot, rot) : s_cam_rot;

    vec3_t tv[MAX_MESH_V];
    float  vl[MAX_MESH_V];
    const float Q6_INV = 1.0f / 64.0f;
    const float N_INV  = 1.0f / 127.0f;
    const float UV_SCL = 63.0f / 255.0f; /* 0..255 -> 0..63 texels in 64x64 DOOM texture! */

    for (int i = 0; i < mesh->nverts; i++) {
        const mesh_vert_t *v = &mesh->verts[i];
        vec3_t lp = {v->x * Q6_INV * scale.x, v->y * Q6_INV * scale.y, v->z * Q6_INV * scale.z};
        vec3_t cp = mat_vec(&M, lp);
        cp.x += ctr.x; cp.y += ctr.y; cp.z += ctr.z;
        tv[i] = cp;

        vec3_t ln = {v->nx * N_INV, v->ny * N_INV, v->nz * N_INV};
        vec3_t cn = mat_vec(&M, ln);
        vl[i] = shade_vertex_cmap(cp, cn, extra_flags);
    }

    for (int i = 0; i < mesh->ntris; i++) {
        const mesh_tri_t *mt = &mesh->tris[i];
        uint8_t flags = (uint8_t)(mt->flags | extra_flags);
        uint8_t tex   = (override_tex < TEX_COUNT) ? override_tex : mt->tex;

        vec3_t p0 = tv[mt->v0], p1 = tv[mt->v1], p2 = tv[mt->v2];
        if (p0.z < Z_NEAR && p1.z < Z_NEAR && p2.z < Z_NEAR) continue;

        float l0, l1, l2;
        if (flags & E3D_GOURAUD) {
            l0 = (flags & E3D_UNLIT) ? 2.0f : vl[mt->v0];
            l1 = (flags & E3D_UNLIT) ? 2.0f : vl[mt->v1];
            l2 = (flags & E3D_UNLIT) ? 2.0f : vl[mt->v2];
        } else {
            vec3_t e1 = {p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
            vec3_t e2 = {p2.x - p0.x, p2.y - p0.y, p2.z - p0.z};
            vec3_t fn = {
                e1.y * e2.z - e1.z * e2.y,
                e1.z * e2.x - e1.x * e2.z,
                e1.x * e2.y - e1.y * e2.x,
            };
            float nl = sqrtf(fn.x * fn.x + fn.y * fn.y + fn.z * fn.z) + 1e-6f;
            fn.x /= nl; fn.y /= nl; fn.z /= nl;
            if ((flags & E3D_TWOSIDED) && (fn.x * p0.x + fn.y * p0.y + fn.z * p0.z) > 0.0f) {
                fn.x = -fn.x; fn.y = -fn.y; fn.z = -fn.z;
            }
            l0 = shade_vertex_cmap(p0, fn, flags);
            l1 = shade_vertex_cmap(p1, fn, flags);
            l2 = shade_vertex_cmap(p2, fn, flags);
        }

        const mesh_vert_t *mv0 = &mesh->verts[mt->v0];
        const mesh_vert_t *mv1 = &mesh->verts[mt->v1];
        const mesh_vert_t *mv2 = &mesh->verts[mt->v2];
        cvert_t cv0 = {p0.x, p0.y, p0.z, l0, mv0->u * UV_SCL, mv0->v * UV_SCL};
        cvert_t cv1 = {p1.x, p1.y, p1.z, l1, mv1->u * UV_SCL, mv1->v * UV_SCL};
        cvert_t cv2 = {p2.x, p2.y, p2.z, l2, mv2->u * UV_SCL, mv2->v * UV_SCL};
        clip_and_emit(cv0, cv1, cv2, mt->mat, tex, flags);
    }
}

void e3d_submit_mesh(const mesh3d_t *mesh, vec3_t pos, const mat3_t *rot, float scale,
                     uint8_t override_tex, uint8_t extra_flags)
{
    vec3_t sv = {scale, scale, scale};
    e3d_submit_mesh_nonuniform(mesh, pos, rot, sv, override_tex, extra_flags);
}

/* ------------------------------------------------------------------ 3D Depth-Tested Full-Bright FX */

static inline uint8_t fx_color_for_mat(uint8_t mat, uint8_t shade)
{
    if (mat == MAT_CYAN)  return (uint8_t)(224 + (shade >> 1));
    if (mat == MAT_GREEN) return (uint8_t)(232 + (shade >> 1));
    if (mat == MAT_FIRE || mat == MAT_GOLD || mat == MAT_ORANGE) return (uint8_t)(240 + (shade >> 1));
    if (mat == MAT_RED)   return (uint8_t)(248 + (shade >> 1));
    return s_mat_base[mat & 15u];
}

void e3d_submit_disc(vec3_t world_pos, float radius_world, uint8_t mat, uint8_t shade, bool halo)
{
    if (s_nfx >= MAX_FX3D) return;
    vec3_t c = world_to_cam(world_pos);
    if (c.z < Z_NEAR || c.z > Z_FAR) return;
    float iz = 1.0f / c.z;
    int sx = (int)((float)LC + c.x * s_cam.fov_scale * iz);
    int sy = (int)((float)LC - c.y * s_cam.fov_scale * iz);
    int sr = (int)(radius_world * s_cam.fov_scale * iz);
    if (sr < 1) sr = 1;
    if (sr > 42) sr = 42;
    if (sx + sr < 0 || sx - sr >= LW || sy + sr < 0 || sy - sr >= LH) return;
    float zf = iz * INV_Z_SCALE;
    if (zf > 32000.0f) zf = 32000.0f; else if (zf < 1.0f) zf = 1.0f;

    fx3d_t *f = &s_fx[s_nfx++];
    f->kind = FX3D_DISC;
    f->mat = mat;
    f->col_a = fx_color_for_mat(mat, shade);
    f->col_b = fx_color_for_mat(mat, shade > 6 ? shade - 6 : 2);
    f->halo = halo ? 1 : 0;
    f->x0 = (int16_t)sx; f->y0 = (int16_t)sy; f->r = (int16_t)sr; f->r1 = 0;
    f->z0 = (uint16_t)zf;
    f->y_min = (int16_t)(sy - sr);
    f->y_max = (int16_t)(sy + sr);
}

void e3d_submit_ring(vec3_t world_pos, float radius_world, uint8_t col)
{
    if (s_nfx >= MAX_FX3D) return;
    vec3_t c = world_to_cam(world_pos);
    if (c.z < Z_NEAR || c.z > Z_FAR) return;
    float iz = 1.0f / c.z;
    int sx = (int)((float)LC + c.x * s_cam.fov_scale * iz);
    int sy = (int)((float)LC - c.y * s_cam.fov_scale * iz);
    int sr = (int)(radius_world * s_cam.fov_scale * iz);
    if (sr < 2 || sr > 88) return;
    if (sx + sr < 0 || sx - sr >= LW || sy + sr < 0 || sy - sr >= LH) return;
    float zf = iz * INV_Z_SCALE;
    if (zf > 32000.0f) zf = 32000.0f; else if (zf < 1.0f) zf = 1.0f;

    fx3d_t *f = &s_fx[s_nfx++];
    f->kind = FX3D_RING;
    f->col_a = col;
    f->x0 = (int16_t)sx; f->y0 = (int16_t)sy; f->r = (int16_t)sr; f->r1 = 0;
    f->z0 = (uint16_t)zf;
    f->y_min = (int16_t)(sy - sr - 1);
    f->y_max = (int16_t)(sy + sr + 1);
}

void e3d_submit_beam(vec3_t p0, vec3_t p1, float half_w_world, uint8_t mat, uint8_t core_col)
{
    if (s_nfx >= MAX_FX3D) return;
    vec3_t c0 = world_to_cam(p0), c1 = world_to_cam(p1);
    if (c0.z < Z_NEAR && c1.z < Z_NEAR) return;
    if (c0.z < Z_NEAR) {
        float t = (Z_NEAR - c0.z) / (c1.z - c0.z);
        c0.x += (c1.x - c0.x) * t; c0.y += (c1.y - c0.y) * t; c0.z = Z_NEAR;
    } else if (c1.z < Z_NEAR) {
        float t = (Z_NEAR - c1.z) / (c0.z - c1.z);
        c1.x += (c0.x - c1.x) * t; c1.y += (c0.y - c1.y) * t; c1.z = Z_NEAR;
    }
    float iz0 = 1.0f / c0.z, iz1 = 1.0f / c1.z;
    int sx0 = (int)((float)LC + c0.x * s_cam.fov_scale * iz0);
    int sy0 = (int)((float)LC - c0.y * s_cam.fov_scale * iz0);
    int sx1 = (int)((float)LC + c1.x * s_cam.fov_scale * iz1);
    int sy1 = (int)((float)LC - c1.y * s_cam.fov_scale * iz1);
    int r0 = (int)(half_w_world * s_cam.fov_scale * iz0);
    int r1 = (int)(half_w_world * s_cam.fov_scale * iz1);
    if (r0 < 1) r0 = 1; else if (r0 > 3) r0 = 3;
    if (r1 < 1) r1 = 1; else if (r1 > 3) r1 = 3;
    int rmax = r0 > r1 ? r0 : r1;

    float z0f = iz0 * INV_Z_SCALE; if (z0f > 32000.0f) z0f = 32000.0f; else if (z0f < 1.0f) z0f = 1.0f;
    float z1f = iz1 * INV_Z_SCALE; if (z1f > 32000.0f) z1f = 32000.0f; else if (z1f < 1.0f) z1f = 1.0f;

    fx3d_t *f = &s_fx[s_nfx++];
    f->kind = FX3D_BEAM;
    f->mat = mat;
    f->col_a = fx_color_for_mat(mat, 12);
    f->col_b = core_col;
    f->x0 = (int16_t)sx0; f->y0 = (int16_t)sy0;
    f->x1 = (int16_t)sx1; f->y1 = (int16_t)sy1;
    f->r  = (int16_t)r0;  f->r1 = (int16_t)r1;
    f->z0 = (uint16_t)z0f; f->z1 = (uint16_t)z1f;
    int ym0 = sy0 < sy1 ? sy0 : sy1, ym1 = sy0 > sy1 ? sy0 : sy1;
    f->y_min = (int16_t)(ym0 - rmax - 1);
    f->y_max = (int16_t)(ym1 + rmax + 1);
}

void e3d_submit_spark(vec3_t p0, vec3_t p1, uint8_t col)
{
    if (s_nfx >= MAX_FX3D) return;
    vec3_t c0 = world_to_cam(p0), c1 = world_to_cam(p1);
    if (c0.z < Z_NEAR || c1.z < Z_NEAR) return;
    float iz0 = 1.0f / c0.z, iz1 = 1.0f / c1.z;
    int sx0 = (int)((float)LC + c0.x * s_cam.fov_scale * iz0);
    int sy0 = (int)((float)LC - c0.y * s_cam.fov_scale * iz0);
    int sx1 = (int)((float)LC + c1.x * s_cam.fov_scale * iz1);
    int sy1 = (int)((float)LC - c1.y * s_cam.fov_scale * iz1);
    float z0f = iz0 * INV_Z_SCALE; if (z0f > 32000.0f) z0f = 32000.0f; else if (z0f < 1.0f) z0f = 1.0f;
    float z1f = iz1 * INV_Z_SCALE; if (z1f > 32000.0f) z1f = 32000.0f; else if (z1f < 1.0f) z1f = 1.0f;

    fx3d_t *f = &s_fx[s_nfx++];
    f->kind = FX3D_SPARK;
    f->col_a = col;
    f->x0 = (int16_t)sx0; f->y0 = (int16_t)sy0;
    f->x1 = (int16_t)sx1; f->y1 = (int16_t)sy1;
    f->z0 = (uint16_t)z0f; f->z1 = (uint16_t)z1f;
    f->y_min = (int16_t)(sy0 < sy1 ? sy0 : sy1);
    f->y_max = (int16_t)(sy0 > sy1 ? sy0 : sy1);
}

/* ------------------------------------------------------------------ DOOM Cylindrical SKY + VISPLANE R_DrawSpan */

static void E3D_FAST draw_doom_backdrop_band(const band_t *B)
{
    bool has_ground = (s_cam.ground_y > -500.0f);
    int theme = s_cam.stage_theme;
    const uint8_t *flat = s_flat[theme & 3];

    int32_t roll_tan_fp  = (int32_t)(s_roll_tan * 65536.0f);
    int32_t hy_center_fp = (int32_t)(s_horizon_y * 65536.0f);
    uint32_t cam_x_u     = (uint32_t)(int32_t)(s_cam.x * (4.0f * 65536.0f));
    uint32_t scroll_u    = (uint32_t)(int32_t)(s_cam.scroll_z * (4.0f * 65536.0f));
    uint32_t wave_drift  = (theme == 0) ? (uint32_t)(int32_t)(s_cam.time * 2.2f * 65536.0f) : 0u;
    int sky_pan          = (int)(s_cam.yaw * 110.0f + s_cam.x * 1.1f);

    for (int y = B->y0; y < B->y1; y++) {
        int xa = e3d_xa[y], xb = e3d_xb[y];
        if (xa >= xb) continue;
        uint8_t *row = B->px + (y - B->y0) * LWP;

        int32_t hy_fp = hy_center_fp + (xa - LC) * roll_tan_fp;
        int32_t y_fp  = y << 16;

        for (int x = xa; x < xb; x++, hy_fp += roll_tan_fp) {
            int32_t dy_fp = y_fp - hy_fp;
            if (!has_ground || dy_fp <= 0) {
                /* DOOM Cylindrical Painted SKY Panorama (1 single lookup per pixel!) */
                int sy;
                if (has_ground) {
                    int dy = (-dy_fp) >> 16;
                    sy = (SKY_H - 1) - ((dy * SKY_H) >> 7);
                } else {
                    sy = (y * SKY_H) / LH;
                }
                if (sy < 0) sy = 0; else if (sy >= SKY_H) sy = SKY_H - 1;
                row[x] = s_sky[sy][(x + sky_pan) & (SKY_W - 1)];
            } else {
                /* DOOM R_MapPlane / R_DrawSpan 64x64 Perspective Floor + Depth-Diminishing COLORMAP! */
                int dy = (dy_fp >> 16) + 1;
                if (dy > 255) dy = 255;
                uint32_t wz = scroll_u + (uint32_t)s_z_lut[dy];
                uint32_t wx = cam_x_u + (uint32_t)((x - LC) * s_sx_step_lut[dy]) + wave_drift;
                uint8_t tx = flat[((wz >> 10) & 0xFC0u) | ((wx >> 16) & 63u)];
                /* Dynamic sunlit shimmer along ocean sun path on Sector 0! */
                if (theme == 0 && tx >= 64 && abs(x - (LC + 46)) < (10 + (dy >> 2))) {
                    row[x] = 247; /* glistening golden-white ocean sun sparkle! */
                } else {
                    row[x] = s_colormap[s_z_light_lut[dy]][tx];
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ Perspective-Correct 16px Sub-Span DOOM COLORMAP Rasterizer */

static void E3D_FAST raster_tri_band(const band_t *B, const tri3d_t *t, uint16_t zbuf[BAND_H][LW])
{
    int ya = t->y_top > B->y0 ? t->y_top : B->y0;
    int yb = t->y_bot < B->y1 ? t->y_bot : B->y1;
    if (ya >= yb) return;

    uint32_t dz_u = (uint32_t)t->dzdx_fp;
    int32_t  dldx_fp = t->dldx_fp;
    bool long_on_left = (t->long_on_left != 0);
    const uint8_t *tex = (t->tex > 0) ? s_tex[t->tex] : NULL;
    uint8_t base_col = t->base_col;
    uint8_t flags = t->flags;
    bool force_cmap = ((flags & (E3D_FLASH | E3D_SHIMMER)) != 0);
    const uint8_t *fixed_cmap = (flags & E3D_FLASH) ? s_colormap[CMAP_FLASH] : s_colormap[CMAP_SHIMMER];

    for (int half = 0; half < 2; half++) {
        int hy0 = half == 0 ? t->y_top : t->y_mid;
        int hy1 = half == 0 ? t->y_mid : t->y_bot;
        int ry0 = hy0 > ya ? hy0 : ya;
        int ry1 = hy1 < yb ? hy1 : yb;
        if (ry0 >= ry1) continue;

        float sy_a  = half == 0 ? t->y0  : t->y1;
        float sx_a  = half == 0 ? t->x0  : t->x1;
        float sz_a  = half == 0 ? t->z0  : t->z1;
        float sl_a  = half == 0 ? t->l0  : t->l1;
        float suz_a = half == 0 ? t->uz0 : t->uz1;
        float svz_a = half == 0 ? t->vz0 : t->vz1;

        float dx_s  = half == 0 ? t->dx_top  : t->dx_bot;
        float dz_s  = half == 0 ? t->dz_top  : t->dz_bot;
        float dl_s  = half == 0 ? t->dl_top  : t->dl_bot;
        float duz_s = half == 0 ? t->duz_top : t->duz_bot;
        float dvz_s = half == 0 ? t->dvz_top : t->dvz_bot;

        float dy_lg = (float)ry0 - t->y0;
        float dy_sh = (float)ry0 - sy_a;
        float x_lg  = t->x0 + t->dx_long * dy_lg;
        float x_sh  = sx_a  + dx_s * dy_sh;
        float z_ed  = long_on_left ? (t->z0  + t->dz_long  * dy_lg) : (sz_a  + dz_s  * dy_sh);
        float l_ed  = long_on_left ? (t->l0  + t->dl_long  * dy_lg) : (sl_a  + dl_s  * dy_sh);
        float uz_ed = long_on_left ? (t->uz0 + t->duz_long * dy_lg) : (suz_a + duz_s * dy_sh);
        float vz_ed = long_on_left ? (t->vz0 + t->dvz_long * dy_lg) : (svz_a + dvz_s * dy_sh);

        float dz_ed  = long_on_left ? t->dz_long  : dz_s;
        float dl_ed  = long_on_left ? t->dl_long  : dl_s;
        float duz_ed = long_on_left ? t->duz_long : duz_s;
        float dvz_ed = long_on_left ? t->dvz_long : dvz_s;

        for (int py = ry0; py < ry1;
             py++, x_lg += t->dx_long, x_sh += dx_s, z_ed += dz_ed, l_ed += dl_ed, uz_ed += duz_ed, vz_ed += dvz_ed) {
            float xl = long_on_left ? x_lg : x_sh;
            float xr = long_on_left ? x_sh : x_lg;

            int ix0 = (int)xl;
            if ((float)ix0 < xl) ix0++;
            int ix1 = (int)xr;
            if ((float)ix1 < xr) ix1++;
            int cxa = e3d_xa[py], cxb = e3d_xb[py];
            if (ix0 < cxa) ix0 = cxa;
            if (ix1 > cxb) ix1 = cxb;
            if (ix0 >= ix1) continue;

            float pre = (float)ix0 - xl;
            float z0s = z_ed + t->dzdx * pre;
            if (z0s > 32500.0f) z0s = 32500.0f; else if (z0s < 0.5f) z0s = 0.5f;
            uint32_t zf = (uint32_t)(int32_t)(z0s * 65536.0f);
            int32_t  lf = (int32_t)((l_ed + t->dldx * pre) * 65536.0f);

            uint8_t  *crow = B->px + (py - B->y0) * LWP;
            uint16_t *zrow = zbuf[py - B->y0];
            const int32_t *drow = BAYER_FP[py & 1];

            if (tex) {
                /* Carmack 16-pixel perspective-correct sub-span texture mapping (ZERO warping!) */
                float iz_cur = z0s;
                float uz_cur = uz_ed + t->duzdx * pre;
                float vz_cur = vz_ed + t->dvzdx * pre;
                float inv_iz = 1.0f / iz_cur;
                float u_a = uz_cur * inv_iz;
                float v_a = vz_cur * inv_iz;

                int px = ix0;
                while (px < ix1) {
                    int seg = ix1 - px;
                    if (seg > SPAN_PIX) seg = SPAN_PIX;
                    float fseg = (float)seg;
                    iz_cur += t->dzdx * fseg;
                    uz_cur += t->duzdx * fseg;
                    vz_cur += t->dvzdx * fseg;
                    float iz_safe = iz_cur > 0.5f ? iz_cur : 0.5f;
                    float inv_nxt = 1.0f / iz_safe;
                    float u_b = uz_cur * inv_nxt;
                    float v_b = vz_cur * inv_nxt;

                    float du = (u_b - u_a) / fseg;
                    float dv = (v_b - v_a) / fseg;
                    if (du > 64.0f) du = 64.0f; else if (du < -64.0f) du = -64.0f;
                    if (dv > 64.0f) dv = 64.0f; else if (dv < -64.0f) dv = -64.0f;

                    uint32_t uf = (uint32_t)(int32_t)(fmodf(u_a, 64.0f) * 65536.0f);
                    uint32_t vf = (uint32_t)(int32_t)(fmodf(v_a, 64.0f) * 65536.0f);
                    uint32_t du_fp = (uint32_t)(int32_t)(du * 65536.0f);
                    uint32_t dv_fp = (uint32_t)(int32_t)(dv * 65536.0f);

                    int seg_end = px + seg;
                    if (force_cmap) {
                        for (; px < seg_end; px++, zf += dz_u, lf += dldx_fp, uf += du_fp, vf += dv_fp) {
                            if ((int32_t)zf <= 0) continue;
                            uint16_t zp = (uint16_t)(zf >> 16);
                            if (zp > zrow[px]) {
                                zrow[px] = zp;
                                uint8_t tx = tex[((vf >> 10) & 0xFC0u) | ((uf >> 16) & 63u)];
                                crow[px] = fixed_cmap[tx];
                            }
                        }
                    } else {
                        for (; px < seg_end; px++, zf += dz_u, lf += dldx_fp, uf += du_fp, vf += dv_fp) {
                            if ((int32_t)zf <= 0) continue;
                            uint16_t zp = (uint16_t)(zf >> 16);
                            if (zp > zrow[px]) {
                                zrow[px] = zp;
                                uint8_t tx = tex[((vf >> 10) & 0xFC0u) | ((uf >> 16) & 63u)];
                                int li = (lf + drow[px & 1]) >> 16;
                                if (li < 0) li = 0; else if (li > 31) li = 31;
                                crow[px] = s_colormap[li][tx];
                            }
                        }
                    }
                    u_a = u_b;
                    v_a = v_b;
                }
            } else {
                for (int px = ix0; px < ix1; px++, zf += dz_u, lf += dldx_fp) {
                    if ((int32_t)zf <= 0) continue;
                    uint16_t zp = (uint16_t)(zf >> 16);
                    if (zp > zrow[px]) {
                        zrow[px] = zp;
                        if (force_cmap) {
                            crow[px] = fixed_cmap[base_col];
                        } else {
                            int li = (lf + drow[px & 1]) >> 16;
                            if (li < 0) li = 0; else if (li > 31) li = 31;
                            crow[px] = s_colormap[li][base_col];
                        }
                    }
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ 3D Depth-Tested Full-Bright FX */

static void E3D_FAST raster_fx_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    for (int i = 0; i < s_nfx; i++) {
        const fx3d_t *f = &s_fx[i];
        if (f->y_max < B->y0 || f->y_min >= B->y1) continue;

        if (f->kind == FX3D_DISC) {
            int r = f->r, cx = f->x0, cy = f->y0;
            uint16_t zp = f->z0;
            int ya = B->y0 > cy - r ? B->y0 : cy - r;
            int yb = B->y1 < cy + r + 1 ? B->y1 : cy + r + 1;
            int r2 = r * r + 1;
            for (int py = ya; py < yb; py++) {
                int dy = py - cy;
                int hw = (int)sqrtf((float)(r * r - dy * dy));
                int lx = cx - hw, rx = cx + hw;
                if (lx < e3d_xa[py]) lx = e3d_xa[py];
                if (rx >= e3d_xb[py]) rx = e3d_xb[py] - 1;
                uint8_t *crow = B->px + (py - B->y0) * LWP;
                uint16_t *zrow = zbuf[py - B->y0];
                for (int px = lx; px <= rx; px++) {
                    if (zp >= zrow[px]) {
                        int dx = px - cx;
                        int d2 = dx * dx + dy * dy;
                        if (f->halo && d2 > (r2 * 45) / 100) {
                            if (d2 > (r2 * 72) / 100 && (((px ^ py) & 1) || ((px & 1) == 0))) continue;
                            if ((px + py) & 1) continue;
                        }
                        zrow[px] = zp;
                        crow[px] = (d2 * 6 < r2) ? C_HUD_WHITE : ((d2 * 2 < r2) ? f->col_a : f->col_b);
                    }
                }
            }
        } else if (f->kind == FX3D_RING) {
            int r = f->r, cx = f->x0, cy = f->y0;
            uint16_t zp = f->z0;
            int ya = B->y0 > cy - r - 1 ? B->y0 : cy - r - 1;
            int yb = B->y1 < cy + r + 2 ? B->y1 : cy + r + 2;
            for (int py = ya; py < yb; py++) {
                int dy = py - cy;
                int o2 = r * r + r - dy * dy;
                if (o2 < 0) continue;
                int o = (int)sqrtf((float)o2);
                int in2 = (r - 1) * (r - 1) - dy * dy;
                int in = in2 >= 0 ? (int)sqrtf((float)in2) : -1;
                uint8_t *crow = B->px + (py - B->y0) * LWP;
                uint16_t *zrow = zbuf[py - B->y0];
                int xa = e3d_xa[py], xb = e3d_xb[py];
                for (int px = cx - o; px <= cx + o; px++) {
                    if (in >= 0 && px > cx - in && px < cx + in) { px = cx + in - 1; continue; }
                    if (px >= xa && px < xb && zp >= zrow[px]) {
                        zrow[px] = zp;
                        crow[px] = f->col_a;
                    }
                }
            }
        } else if (f->kind == FX3D_BEAM) {
            int dx = f->x1 - f->x0, dy = f->y1 - f->y0;
            int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
            if (steps < 1) steps = 1;
            if (steps > 160) steps = 160;
            int r0 = f->r, r1 = f->r1;
            for (int s = 0; s <= steps; s++) {
                int px = f->x0 + (dx * s) / steps;
                int py = f->y0 + (dy * s) / steps;
                int r  = r0 + ((r1 - r0) * s) / steps;
                if (r < 1) r = 1;
                if (py + r < B->y0 || py - r >= B->y1) continue;
                uint16_t zp = (uint16_t)((int)f->z0 + (((int)f->z1 - (int)f->z0) * s) / steps);
                int yy0 = B->y0 > py - r ? B->y0 : py - r;
                int yy1 = B->y1 < py + r + 1 ? B->y1 : py + r + 1;
                for (int yy = yy0; yy < yy1; yy++) {
                    uint8_t *crow = B->px + (yy - B->y0) * LWP;
                    uint16_t *zrow = zbuf[yy - B->y0];
                    int xa = e3d_xa[yy], xb = e3d_xb[yy];
                    for (int xx = px - r; xx <= px + r; xx++) {
                        if (xx < xa || xx >= xb) continue;
                        int d2 = (xx - px) * (xx - px) + (yy - py) * (yy - py);
                        if (d2 > r * r) continue;
                        if (zp >= zrow[xx]) {
                            zrow[xx] = zp;
                            crow[xx] = (d2 == 0 || (r >= 2 && d2 <= 1)) ? f->col_b : f->col_a;
                        }
                    }
                }
            }
        } else if (f->kind == FX3D_SPARK) {
            int dx = f->x1 - f->x0, dy = f->y1 - f->y0;
            int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
            if (steps < 1) steps = 1;
            if (steps > 80) steps = 80;
            for (int s = 0; s <= steps; s++) {
                int px = f->x0 + (dx * s) / steps;
                int py = f->y0 + (dy * s) / steps;
                if (py < B->y0 || py >= B->y1 || px < e3d_xa[py] || px >= e3d_xb[py]) continue;
                uint16_t zp = (uint16_t)((int)f->z0 + (((int)f->z1 - (int)f->z0) * s) / steps);
                if (zp >= zbuf[py - B->y0][px]) {
                    zbuf[py - B->y0][px] = zp;
                    B->px[(py - B->y0) * LWP + px] = (s < steps / 2) ? C_HUD_WHITE : f->col_a;
                }
            }
        }
    }
}

void E3D_FAST e3d_render_band_z(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    int bh = B->y1 - B->y0;
    if (bh <= 0) return;

    memset(zbuf, 0, (size_t)bh * LW * sizeof(uint16_t));
    draw_doom_backdrop_band(B);

    int b = B->y0 / BAND_H;
    if (b >= 0 && b < NBANDS) {
        for (int16_t ni = s_band_head[b]; ni >= 0; ni = s_nodes[ni].next) {
            raster_tri_band(B, &s_tris[s_nodes[ni].tri_idx], zbuf);
        }
    }
    raster_fx_band(B, zbuf);
}

void E3D_FAST e3d_render_band(const band_t *B)
{
    e3d_render_band_z(B, s_zbuf_default);
}

/* ------------------------------------------------------------------ Crisp Riveted DOOM STBAR / Cockpit HUD Helpers */

void h2d_pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || x < e3d_xa[y] || x >= e3d_xb[y]) return;
    B->px[(y - B->y0) * LWP + x] = c;
}

void h2d_hspan(const band_t *B, int y, int xa, int xb, uint8_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    int ca = e3d_xa[y], cb = e3d_xb[y];
    if (xa < ca) xa = ca;
    if (xb > cb) xb = cb;
    if (xa >= xb) return;
    memset(B->px + (y - B->y0) * LWP + xa, c, (size_t)(xb - xa));
}

void h2d_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int ya = y > B->y0 ? y : B->y0;
    int yb = (y + h) < B->y1 ? (y + h) : B->y1;
    for (int py = ya; py < yb; py++) h2d_hspan(B, py, x, x + w, c);
}

void h2d_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    h2d_rect(B, x, y, w, h, fill);
    h2d_hspan(B, y, x, x + w, edge);
    h2d_hspan(B, y + h - 1, x, x + w, edge);
    for (int py = y; py < y + h; py++) {
        h2d_pset(B, x, py, edge);
        h2d_pset(B, x + w - 1, py, edge);
    }
}

void h2d_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t hi, uint8_t edge)
{
    if (y + h <= B->y0 || y >= B->y1) return;
    h2d_rect(B, x + 1, y + 1, w - 2, h - 2, fill);
    h2d_rect(B, x + 2, y + 1, w - 4, h / 3, hi);
    h2d_hspan(B, y, x + 1, x + w - 1, edge);
    h2d_hspan(B, y + h - 1, x + 1, x + w - 1, edge);
    for (int py = y + 1; py < y + h - 1; py++) {
        h2d_pset(B, x, py, edge);
        h2d_pset(B, x + w - 1, py, edge);
    }
}

/* Riveted dark-steel DOOM STBAR metallic panel (crisp bevels + corner rivets, zero moire!) */
void h2d_stbar_panel(const band_t *B, int x, int y, int w, int h, uint8_t edge)
{
    if (y + h <= B->y0 || y >= B->y1) return;
    h2d_rect(B, x + 1, y + 1, w - 2, h - 2, C_HUD_BG);
    h2d_hspan(B, y + 1, x + 2, x + w - 2, C_HUD_BG2);
    h2d_hspan(B, y + 2, x + 2, x + w - 2, C_HUD_BG2);
    h2d_hspan(B, y + h - 2, x + 2, x + w - 2, C_HUD_INK);
    h2d_hspan(B, y, x + 1, x + w - 1, edge);
    h2d_hspan(B, y + h - 1, x + 1, x + w - 1, edge);
    for (int py = y + 1; py < y + h - 1; py++) {
        h2d_pset(B, x, py, edge);
        h2d_pset(B, x + w - 1, py, edge);
    }
    /* Crisp machined corner steel rivets */
    h2d_pset(B, x + 2, y + 2, C_HUD_SILVER);
    h2d_pset(B, x + w - 3, y + 2, C_HUD_SILVER);
    h2d_pset(B, x + 2, y + h - 3, C_HUD_GREY);
    h2d_pset(B, x + w - 3, y + h - 3, C_HUD_GREY);
}

void h2d_circle_ring(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (cy + r < B->y0 || cy - r >= B->y1) return;
    int ya = B->y0 > cy - r ? B->y0 : cy - r;
    int yb = B->y1 < cy + r + 1 ? B->y1 : cy + r + 1;
    for (int py = ya; py < yb; py++) {
        int dy = py - cy;
        int o2 = r * r + r - dy * dy;
        if (o2 < 0) continue;
        int o = (int)sqrtf((float)o2);
        int i2 = (r - 1) * (r - 1) - dy * dy;
        int in = i2 >= 0 ? (int)sqrtf((float)i2) : -1;
        for (int px = cx - o; px <= cx + o; px++) {
            if (in >= 0 && px > cx - in && px < cx + in) { px = cx + in - 1; continue; }
            h2d_pset(B, px, py, c);
        }
    }
}

void h2d_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int lim = 0; lim < 512; lim++) {
        h2d_pset(B, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int h2d_text_w(const char *t, int scale)
{
    if (!t || !*t) return 0;
    return (int)strlen(t) * 6 * scale - scale;
}

void h2d_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale)
{
    if (!t || y + 7 * scale <= B->y0 || y >= B->y1) return;
    for (; *t; t++, x += 6 * scale) {
        unsigned char ch = (unsigned char)*t;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < 7; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            for (int col = 0; col < 5; col++) {
                if (bits & (0x10u >> col)) h2d_rect(B, x + col * scale, y + r * scale, scale, scale, c);
            }
        }
    }
}

void h2d_text_out(const band_t *B, const char *t, int x, int y, uint8_t c, uint8_t out, int scale)
{
    if (!t || y + 7 * scale + 1 <= B->y0 || y - 1 >= B->y1) return;
    h2d_text(B, t, x - 1, y, out, scale);
    h2d_text(B, t, x + 1, y, out, scale);
    h2d_text(B, t, x, y - 1, out, scale);
    h2d_text(B, t, x, y + 1, out, scale);
    h2d_text(B, t, x, y, c, scale);
}

void h2d_label(const band_t *B, const char *t, int y, uint8_t c, int scale)
{
    h2d_text(B, t, LC - h2d_text_w(t, scale) / 2, y, c, scale);
}

void h2d_label_out(const band_t *B, const char *t, int y, uint8_t c, uint8_t out, int scale)
{
    h2d_text_out(B, t, LC - h2d_text_w(t, scale) / 2, y, c, out, scale);
}
