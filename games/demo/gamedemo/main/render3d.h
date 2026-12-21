// GAME DEMO v2 — Native 464x464 Dual-Core MatCap + Baked-AO 3D Rasterizer & AA Frosted-Glass UI Engine.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

#define R3D_MATCAP_N     128
#define R3D_MATCAP_COUNT 6

enum {
    MC_CHROME  = 0,
    MC_GOLD    = 1,
    MC_ROSSO   = 2,
    MC_CRYSTAL = 3,
    MC_CARBON  = 4,
    MC_JADE    = 5,
    MC_EMISSIVE_WHITE = 6,
    MC_EMISSIVE_RUBY  = 7,
};

typedef struct {
    float x, y, z;
} r3d_v3_t;

typedef struct {
    uint8_t top[3], mid[3], hor[3];     /* Studio backdrop vertical cyclorama gradient */
    uint8_t ped_a[3], ped_b[3];         /* Obsidian turntable / pedestal base colors */
    uint8_t accent[3];                  /* Subtle studio accent / turntable LED ring color */
    float   ped_y;                      /* World Y plane of studio pedestal */
    float   ped_r;                      /* Pedestal disk radius */
    float   sh_rx, sh_rz;               /* Contact shadow ellipse half-axes (world units) */
    float   sh_yaw;                     /* Shadow rotation angle (radians, e.g. car yaw) */
    float   sh_strength;                /* Shadow darkness (0..1) */
    bool    ped_ring_glow;              /* Glowing showroom LED turntable edge */
    float   light_roll;                 /* Subtle extra MatCap softbox rotation (radians) */
    float   flash_boost;                /* Sweeping highlight shimmer boost (0..1) */
} r3d_stage_t;

/* Fast RGB565 utilities */
static inline uint16_t r3d_rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t r3d_blend565(uint16_t dst, uint16_t src, uint8_t alpha)
{
    if (alpha >= 250) return src;
    if (alpha <= 2)   return dst;
    uint32_t a = ((uint32_t)alpha + 4u) >> 3; /* 0..32 */
    uint32_t ia = 32u - a;
    uint32_t d = (dst | ((uint32_t)dst << 16)) & 0x07E0F81Fu;
    uint32_t s = (src | ((uint32_t)src << 16)) & 0x07E0F81Fu;
    uint32_t o = ((d * ia + s * a) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(o | (o >> 16));
}

static inline uint16_t r3d_add565(uint16_t dst, int ar, int ag, int ab)
{
    int r = (((dst >> 11) & 31) << 3) + ar;
    int g = (((dst >> 5)  & 63) << 2) + ag;
    int b = ((dst & 31) << 3) + ab;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Modulate RGB565 pixel by AO factor k in [0..32] (branchless 5-instruction packed math!) */
static inline uint16_t r3d_mul_ao565(uint16_t c, uint32_t k32)
{
    if (k32 >= 32u) return c;
    uint32_t v = (c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
    uint32_t o = ((v * k32) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(o | (o >> 16));
}

/* Engine lifecycle & scene submission */
void r3d_init(void);
void r3d_begin_scene(r3d_v3_t cam_pos, r3d_v3_t cam_target, float focal, const r3d_stage_t *stage);
void r3d_cache_matcaps(int primary_mc, int secondary_mc);
bool r3d_project(r3d_v3_t p, float *sx, float *sy, float *iz);

/* Submit baked high-poly meshes (AURELIA sculpture & articulated 5-part 3D TOURBILLON) */
void r3d_submit_aurelia(float yaw, float pitch, float ring_spin, float bob_y, const uint8_t mat_map[3]);
void r3d_submit_tourbillon(float yaw, float pitch, float gear_t, const uint8_t mat_map[4]);
void r3d_finish_scene(void);
int  r3d_stat_tris(void);

/* Band rendering: studio backdrop + pedestal + bokeh + Z-buffered MatCap+AO mesh triangles */
void r3d_render_mesh_band(const band_t *B, uint16_t zbuf[BAND_H][LW]);

/* Accessors for baked PBR MatCaps & 512x256 Real-Geography Earth tables (single flash copy!) */
const uint16_t *r3d_get_matcap(int idx);
const uint16_t *r3d_earth_rgb_psram(void); /* 256 KB compact 2B/texel Octal-PSRAM Earth (32 texels/cache line!) */
const uint8_t  *r3d_earth_meta_psram(void);
const uint8_t  *r3d_earth_cld_sram(void);  /* Fast 128x64 bilinear volumetric cloud map in Internal SRAM (8 KB!) */
const uint16_t *r3d_earth_rgb(void);
const uint8_t  *r3d_earth_cld(void);
const uint8_t  *r3d_earth_meta(void);
extern const int16_t   r3d_sin256[256]; /* -128..+127 */
extern const int16_t  *r3d_sqrt_q14;    /* [4096]: sqrt(1 - i/4096) * 16384 */
extern const uint16_t *r3d_acos_q4;     /* [4096]: acos((i-2048)/2048)/pi * 255 * 16 */
extern const uint16_t *r3d_atan_oct_q4; /* [257]: atan(i/256)/(pi/4) * 64 * 16 */
extern const uint16_t *r3d_inv256;      /* [257]: 65535 / max(1, i) */

/* Anti-Aliased Native 464x464 UI & Glow Primitives */
void r3d_add_glow_aa(const band_t *B, float cx, float cy, float rad, int r, int g, int b, uint8_t intensity);
void r3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha);
void r3d_stroke_circle_aa(const band_t *B, float cx, float cy, float r, float thick, uint16_t c, uint8_t alpha);
void r3d_fill_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad, uint16_t c, uint8_t alpha);
void r3d_stroke_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad, float thick, uint16_t c, uint8_t alpha);
void r3d_draw_arc_aa(const band_t *B, float cx, float cy, float r, float thick, float a0_deg, float a1_deg, uint16_t c, uint8_t alpha);
int  r3d_text_width(const char *s, int scale);
void r3d_text(const band_t *B, int x, int y, const char *s, int scale, uint16_t c, uint8_t alpha, bool shadow);
void r3d_text_center(const band_t *B, int cx, int y, const char *s, int scale, uint16_t c, uint8_t alpha, bool shadow);
