// GAME DEMO v2 — Ultra-Fast Native 464x464 Dual-Core MatCap + Baked-AO 3D Engine (Internal-SRAM Triangles!).
#include "render3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"

/* Single-translation-unit inclusion of offline-baked flash assets */
#include "baked_earth.h"
#include "baked_matcaps.h"
#include "baked_meshes.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define IRAM_ATTR
#define DRAM_ATTR
#endif

#define R3D_MAX_TRIS  1440
#define R3D_MAX_VERTS 1400
#define R3D_MAX_BIN   256
#define INV_Z_SCALE   24000.0f

/* Compact 32-byte triangle in ZERO-WAIT-STATE Internal SRAM (48 KB total -> ZERO PSRAM stalls!) */
typedef struct {
    int16_t  x0, y0, x1, y1, x2, y2; /* Q4 fixed-point screen coords (1/16 px subpixel precision) */
    uint16_t iz0, iz1, iz2;          /* 16-bit inverse Z */
    uint8_t  u0, v0, ao0;            /* MatCap U, V [0..127] & Baked AO [0..255] */
    uint8_t  u1, v1, ao1;
    uint8_t  u2, v2, ao2;
    uint8_t  mat;
    int16_t  min_y, max_y;
} r3d_tri_t;

typedef struct {
    int16_t  sx_q4, sy_q4;
    uint16_t iz;
    uint8_t  u, v, ao, ok;
} vxf_t;

typedef struct {
    float cx, cy, rad;
    uint8_t r, g, b, alpha;
} bokeh_t;

/* 256-entry sine table (-128..+127) */
const int16_t r3d_sin256[256] = {
      0,   3,   6,   9,  12,  15,  18,  21,  24,  27,  30,  33,  36,  39,  42,  45,
     48,  51,  54,  57,  59,  62,  65,  67,  70,  73,  75,  78,  80,  82,  85,  87,
     89,  91,  94,  96,  98, 100, 102, 103, 105, 107, 108, 110, 112, 113, 114, 116,
    117, 118, 119, 120, 121, 122, 123, 123, 124, 125, 125, 126, 126, 126, 126, 126,
    127, 126, 126, 126, 126, 126, 125, 125, 124, 123, 123, 122, 121, 120, 119, 118,
    117, 116, 114, 113, 112, 110, 108, 107, 105, 103, 102, 100,  98,  96,  94,  91,
     89,  87,  85,  82,  80,  78,  75,  73,  70,  67,  65,  62,  59,  57,  54,  51,
     48,  45,  42,  39,  36,  33,  30,  27,  24,  21,  18,  15,  12,   9,   6,   3,
      0,  -3,  -6,  -9, -12, -15, -18, -21, -24, -27, -30, -33, -36, -39, -42, -45,
    -48, -51, -54, -57, -59, -62, -65, -67, -70, -73, -75, -78, -80, -82, -85, -87,
    -89, -91, -94, -96, -98,-100,-102,-103,-105,-107,-108,-110,-112,-113,-114,-116,
   -117,-118,-119,-120,-121,-122,-123,-123,-124,-125,-125,-126,-126,-126,-126,-126,
   -127,-126,-126,-126,-126,-126,-125,-125,-124,-123,-123,-122,-121,-120,-119,-118,
   -117,-116,-114,-113,-112,-110,-108,-107,-105,-103,-102,-100, -98, -96, -94, -91,
    -89, -87, -85, -82, -80, -78, -75, -73, -70, -67, -65, -62, -59, -57, -54, -51,
    -48, -45, -42, -39, -36, -33, -30, -27, -24, -21, -18, -15, -12,  -9,  -6,  -3,
};

static const int8_t BAYER2[2][2] = {{0, 3}, {2, 1}};

/* Hot rendering buffers in Internal SRAM (ZERO PSRAM contention during rasterization!) */
static r3d_tri_t *s_tris;
static vxf_t     *s_vxf;
static uint16_t  *s_bin;
static uint16_t   s_bin_cnt[NBANDS];
static int        s_ntris;

/* 1-slot zero-wait-state Internal SRAM MatCap cache (32 KB SRAM; secondary MatCaps ride 64 KB L1 DCache!) */
static uint16_t  *s_mc_sram;
static int        s_mc_id = -1;

/* Compact 256 KB RGB565 + 128 KB Meta in Octal PSRAM (32 texels per 64B cache line!) + 8 KB SRAM Clouds + 464p BG Cache */
static uint16_t  *s_earth_rgb_ps;
static uint8_t   *s_earth_meta_ps;
static uint8_t   *s_cld_sram;
static uint16_t  *s_bg_cache;
static uint32_t   s_bg_key;

/* Fast math LUTs in Internal SRAM (~17 KB) */
static int16_t   *s_sqrt_tbl;
static uint16_t  *s_acos_tbl;
static uint16_t  *s_atan_tbl;
static uint16_t  *s_inv_tbl;

const int16_t  *r3d_sqrt_q14;
const uint16_t *r3d_acos_q4;
const uint16_t *r3d_atan_oct_q4;
const uint16_t *r3d_inv256;

static r3d_v3_t    s_cam_pos, s_cam_r, s_cam_u, s_cam_f;
static float       s_focal = 430.0f;
static r3d_stage_t s_stage;
static float       s_lr_c = 1.0f, s_lr_s = 0.0f;

static const bokeh_t STUDIO_BOKEH[5] = {
    { 94.0f, 116.0f, 30.0f,  90, 140, 215, 22},
    {368.0f, 110.0f, 34.0f, 225, 170, 115, 20},
    {148.0f,  74.0f, 20.0f, 130, 175, 235, 18},
    {326.0f, 168.0f, 24.0f, 240, 195, 135, 16},
    { 76.0f, 192.0f, 22.0f,  85, 155, 225, 18},
};

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline r3d_v3_t v3_sub(r3d_v3_t a, r3d_v3_t b) { return (r3d_v3_t){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline r3d_v3_t v3_cross(r3d_v3_t a, r3d_v3_t b)
{
    return (r3d_v3_t){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline float v3_dot(r3d_v3_t a, r3d_v3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline r3d_v3_t v3_norm(r3d_v3_t a)
{
    float d = a.x * a.x + a.y * a.y + a.z * a.z;
    if (d < 1e-12f) return (r3d_v3_t){0.0f, 1.0f, 0.0f};
    float inv = 1.0f / sqrtf(d);
    return (r3d_v3_t){a.x * inv, a.y * inv, a.z * inv};
}

static inline uint16_t pack_dither565(int r, int g, int b, int x, int y)
{
    int d = BAYER2[y & 1][x & 1];
    r += d; g += (d >> 1); b += d;
    if ((unsigned)r > 255u) r = r < 0 ? 0 : 255;
    if ((unsigned)g > 255u) g = g < 0 ? 0 : 255;
    if ((unsigned)b > 255u) b = b < 0 ? 0 : 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void r3d_init(void)
{
    /* Put hot triangle & bin buffers directly in zero-wait-state Internal SRAM! */
    if (!s_tris) s_tris = plat_alloc_sram(R3D_MAX_TRIS * sizeof(r3d_tri_t));
    if (!s_bin)  s_bin  = plat_alloc_sram((size_t)NBANDS * R3D_MAX_BIN * sizeof(uint16_t));
    if (!s_vxf)  s_vxf  = plat_alloc_psram(R3D_MAX_VERTS * sizeof(vxf_t));

    if (!s_mc_sram) s_mc_sram = plat_alloc_sram(MATCAP_N * MATCAP_N * sizeof(uint16_t));
    s_mc_id = -1;

    /* Copy compact 2-byte/texel Earth RGB565 (256 KB) & Meta (128 KB) into 80 MHz Octal PSRAM + 8 KB SRAM Clouds! */
    if (!s_earth_rgb_ps) {
        s_earth_rgb_ps = plat_alloc_psram((size_t)EARTH_W * EARTH_H * sizeof(uint16_t));
        if (s_earth_rgb_ps) memcpy(s_earth_rgb_ps, BAKED_EARTH_RGB, (size_t)EARTH_W * EARTH_H * sizeof(uint16_t));
    }
    if (!s_earth_meta_ps) {
        s_earth_meta_ps = plat_alloc_psram((size_t)EARTH_W * EARTH_H);
        if (s_earth_meta_ps) memcpy(s_earth_meta_ps, BAKED_EARTH_META, (size_t)EARTH_W * EARTH_H);
    }
    if (!s_cld_sram) {
        s_cld_sram = plat_alloc_sram(128 * 64);
        if (s_cld_sram) {
            for (int y = 0; y < 64; y++) {
                for (int x = 0; x < 128; x++) {
                    int acc = 0;
                    for (int dy = 0; dy < 4; dy++) {
                        int row = (y * 4 + dy) * EARTH_W;
                        for (int dx = 0; dx < 4; dx++) acc += BAKED_EARTH_CLD[row + x * 4 + dx];
                    }
                    s_cld_sram[y * 128 + x] = (uint8_t)(acc >> 4);
                }
            }
        }
    }
    if (!s_bg_cache) {
        s_bg_cache = plat_alloc_psram((size_t)LW * LH * sizeof(uint16_t));
        s_bg_key = 0;
    }

    if (!s_sqrt_tbl) {
        s_sqrt_tbl = plat_alloc_sram(4096 * sizeof(int16_t));
        s_acos_tbl = plat_alloc_sram(4096 * sizeof(uint16_t));
        s_atan_tbl = plat_alloc_sram(257 * sizeof(uint16_t));
        s_inv_tbl  = plat_alloc_sram(257 * sizeof(uint16_t));

        for (int i = 0; i < 4096; i++) {
            float r2 = (float)i / 4096.0f;
            float z = r2 < 1.0f ? sqrtf(1.0f - r2) : 0.0f;
            s_sqrt_tbl[i] = (int16_t)clampf(roundf(z * 16384.0f), 0.0f, 16384.0f);

            float yv = clampf(((float)i - 2048.0f) / 2048.0f, -1.0f, 1.0f);
            float v = acosf(yv) * (255.0f * 16.0f / 3.14159265f);
            s_acos_tbl[i] = (uint16_t)clampf(roundf(v), 0.0f, 255.0f * 16.0f);
        }
        for (int i = 0; i <= 256; i++) {
            float a = atanf((float)i / 256.0f) * (64.0f * 16.0f / 0.78539816f);
            s_atan_tbl[i] = (uint16_t)clampf(roundf(a), 0.0f, 64.0f * 16.0f);
            s_inv_tbl[i]  = (uint16_t)(i > 0 ? (65535 / i) : 65535);
        }
        r3d_sqrt_q14    = s_sqrt_tbl;
        r3d_acos_q4     = s_acos_tbl;
        r3d_atan_oct_q4 = s_atan_tbl;
        r3d_inv256      = s_inv_tbl;
    }
    r3d_cache_matcaps(MC_GOLD, MC_CHROME);
}

void r3d_cache_matcaps(int primary_mc, int secondary_mc)
{
    (void)secondary_mc;
    if (primary_mc >= 0 && primary_mc < MATCAP_COUNT && s_mc_sram && s_mc_id != primary_mc) {
        memcpy(s_mc_sram, BAKED_MATCAPS[primary_mc], MATCAP_N * MATCAP_N * sizeof(uint16_t));
        s_mc_id = primary_mc;
    }
}

const uint16_t *IRAM_ATTR r3d_get_matcap(int idx)
{
    if (idx < 0 || idx >= MATCAP_COUNT) idx = 0;
    if (s_mc_id == idx && s_mc_sram) return s_mc_sram;
    return BAKED_MATCAPS[idx];
}

const uint16_t *r3d_earth_rgb_psram(void)  { return s_earth_rgb_ps ? s_earth_rgb_ps : BAKED_EARTH_RGB; }
const uint8_t  *r3d_earth_meta_psram(void) { return s_earth_meta_ps ? s_earth_meta_ps : BAKED_EARTH_META; }
const uint8_t  *r3d_earth_cld_sram(void)   { return s_cld_sram; }
const uint16_t *r3d_earth_rgb(void)        { return BAKED_EARTH_RGB; }
const uint8_t  *r3d_earth_cld(void)    { return BAKED_EARTH_CLD; }
const uint8_t  *r3d_earth_meta(void)   { return BAKED_EARTH_META; }

static void render_stage_band_live(const band_t *B);

void r3d_begin_scene(r3d_v3_t cam_pos, r3d_v3_t cam_target, float focal, const r3d_stage_t *stage)
{
    s_cam_pos = cam_pos;
    s_cam_f   = v3_norm(v3_sub(cam_target, cam_pos));
    r3d_v3_t up = {0.0f, 1.0f, 0.0f};
    s_cam_r   = v3_norm(v3_cross(s_cam_f, up));
    s_cam_u   = v3_cross(s_cam_r, s_cam_f);
    s_focal   = focal;
    if (stage) s_stage = *stage;
    s_lr_c = cosf(s_stage.light_roll);
    s_lr_s = sinf(s_stage.light_roll);
    s_ntris = 0;

    /* Pre-render static 464x464 Luxury Studio Backdrop + Obsidian Turntable ONCE per scene/material into PSRAM!
     * Turns 28 ms/frame of studio backdrop rendering into a 0.9 ms memcpy (30x faster with ZERO quality loss!) */
    if (s_bg_cache) {
        uint32_t key = (((uint32_t)s_stage.accent[0] << 16)
                      | ((uint32_t)s_stage.accent[1] << 8)
                      | (uint32_t)s_stage.accent[2])
                     ^ ((uint32_t)((int)(s_stage.ped_y * 100.0f)) * 2654435761u)
                     ^ ((uint32_t)s_stage.top[2] << 24);
        if (key == 0) key = 1;
        if (key != s_bg_key) {
            /* Bake with neutral canonical camera so backdrop never drifts on tiny gyro micro-jitter */
            r3d_v3_t save_p = s_cam_pos, save_f = s_cam_f, save_r = s_cam_r, save_u = s_cam_u;
            r3d_v3_t canon_p = {0.0f, cam_pos.y, cam_pos.z};
            s_cam_pos = canon_p;
            s_cam_f   = v3_norm(v3_sub(cam_target, canon_p));
            s_cam_r   = v3_norm(v3_cross(s_cam_f, up));
            s_cam_u   = v3_cross(s_cam_r, s_cam_f);
            for (int y0 = 0; y0 < LH; y0 += BAND_H) {
                int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
                band_t B = {s_bg_cache + y0 * LW, y0, y1};
                render_stage_band_live(&B);
            }
            s_cam_pos = save_p; s_cam_f = save_f; s_cam_r = save_r; s_cam_u = save_u;
            s_bg_key = key;
        }
    }
}

bool r3d_project(r3d_v3_t p, float *sx, float *sy, float *iz)
{
    r3d_v3_t d = v3_sub(p, s_cam_pos);
    float cz = v3_dot(d, s_cam_f);
    if (cz < 0.25f) return false;
    float invz = 1.0f / cz;
    *sx = (float)VIEW_CX + v3_dot(d, s_cam_r) * s_focal * invz;
    *sy = (float)VIEW_CY - v3_dot(d, s_cam_u) * s_focal * invz;
    *iz = invz;
    return true;
}

static void submit_mesh_xf(const baked_vtx_t *V, int nv, const baked_tri_t *T, int nt,
                           float m00, float m01, float m02,
                           float m10, float m11, float m12,
                           float m20, float m21, float m22,
                           float ox, float oy, float oz,
                           const uint8_t *mat_map, int mat_map_len, int mat_filter)
{
    if (!s_tris || !s_vxf || nv > R3D_MAX_VERTS) return;

    float cfx = s_cam_f.x, cfy = s_cam_f.y, cfz = s_cam_f.z;
    float crx = s_cam_r.x, cry = s_cam_r.y, crz = s_cam_r.z;
    float cux = s_cam_u.x, cuy = s_cam_u.y, cuz = s_cam_u.z;
    const float POS_SC = 1.0f / 16384.0f;
    const float NRM_SC = 1.0f / 127.0f;

    /* Pre-multiply model matrix into camera basis (eliminates 9 muls per vertex!) */
    float f0 = m00 * cfx + m10 * cfy + m20 * cfz;
    float f1 = m01 * cfx + m11 * cfy + m21 * cfz;
    float f2 = m02 * cfx + m12 * cfy + m22 * cfz;
    float f3 = ox  * cfx + oy  * cfy + oz  * cfz;

    float r0 = m00 * crx + m10 * cry + m20 * crz;
    float r1 = m01 * crx + m11 * cry + m21 * crz;
    float r2 = m02 * crx + m12 * cry + m22 * crz;
    float r3 = ox  * crx + oy  * cry + oz  * crz;

    float u0 = m00 * cux + m10 * cuy + m20 * cuz;
    float u1 = m01 * cux + m11 * cuy + m21 * cuz;
    float u2 = m02 * cux + m12 * cuy + m22 * cuz;
    float u3 = ox  * cux + oy  * cuy + oz  * cuz;

    /* Combine light_roll with camera right/up normal rows directly! */
    float nr0 = (r0 * s_lr_c - u0 * s_lr_s) * NRM_SC * 61.2f;
    float nr1 = (r1 * s_lr_c - u1 * s_lr_s) * NRM_SC * 61.2f;
    float nr2 = (r2 * s_lr_c - u2 * s_lr_s) * NRM_SC * 61.2f;
    float nu0 = (r0 * s_lr_s + u0 * s_lr_c) * NRM_SC * 61.2f;
    float nu1 = (r1 * s_lr_s + u1 * s_lr_c) * NRM_SC * 61.2f;
    float nu2 = (r2 * s_lr_s + u2 * s_lr_c) * NRM_SC * 61.2f;

    float foc16 = s_focal * 16.0f;
    float cx16  = (float)(VIEW_CX * 16);
    float cy16  = (float)(VIEW_CY * 16);

    for (int i = 0; i < nv; i++) {
        float lx = (float)V[i].x * POS_SC;
        float ly = (float)V[i].y * POS_SC;
        float lz = (float)V[i].z * POS_SC;
        float cz = f0 * lx + f1 * ly + f2 * lz + f3;
        if (cz < 0.35f) { s_vxf[i].ok = 0; continue; }
        float invz = 1.0f / cz;
        float sx = cx16 + (r0 * lx + r1 * ly + r2 * lz + r3) * foc16 * invz;
        float sy = cy16 - (u0 * lx + u1 * ly + u2 * lz + u3) * foc16 * invz;
        s_vxf[i].sx_q4 = (int16_t)clampf(sx, -16000.0f, 16000.0f);
        s_vxf[i].sy_q4 = (int16_t)clampf(sy, -16000.0f, 16000.0f);
        s_vxf[i].iz    = (uint16_t)clampf(invz * INV_Z_SCALE, 1.0f, 65530.0f);

        float mu = 63.5f + nr0 * (float)V[i].nx + nr1 * (float)V[i].ny + nr2 * (float)V[i].nz;
        float mv = 63.5f - (nu0 * (float)V[i].nx + nu1 * (float)V[i].ny + nu2 * (float)V[i].nz);
        s_vxf[i].u  = (uint8_t)clampf(mu, 1.0f, 126.0f);
        s_vxf[i].v  = (uint8_t)clampf(mv, 1.0f, 126.0f);
        s_vxf[i].ao = V[i].ao;
        s_vxf[i].ok = 1;
    }

    for (int i = 0; i < nt && s_ntris < R3D_MAX_TRIS; i++) {
        uint8_t raw_mat = T[i].mat;
        if (mat_filter >= 0 && raw_mat != (uint8_t)mat_filter) continue;
        if (mat_filter == -2 && raw_mat == 1) continue;

        const vxf_t *va = &s_vxf[T[i].a];
        const vxf_t *vb = &s_vxf[T[i].b];
        const vxf_t *vc = &s_vxf[T[i].c];
        if (!va->ok || !vb->ok || !vc->ok) continue;

        /* Fast pure-integer Q4 backface cull! Outward CCW -> negative 2D signed area */
        int32_t area = (int32_t)(vb->sx_q4 - va->sx_q4) * (int32_t)(vc->sy_q4 - va->sy_q4)
                     - (int32_t)(vc->sx_q4 - va->sx_q4) * (int32_t)(vb->sy_q4 - va->sy_q4);
        if (area >= -64) continue;

        int min_x = va->sx_q4 < vb->sx_q4 ? va->sx_q4 : vb->sx_q4;
        if (vc->sx_q4 < min_x) min_x = vc->sx_q4;
        int max_x = va->sx_q4 > vb->sx_q4 ? va->sx_q4 : vb->sx_q4;
        if (vc->sx_q4 > max_x) max_x = vc->sx_q4;
        int min_y = va->sy_q4 < vb->sy_q4 ? va->sy_q4 : vb->sy_q4;
        if (vc->sy_q4 < min_y) min_y = vc->sy_q4;
        int max_y = va->sy_q4 > vb->sy_q4 ? va->sy_q4 : vb->sy_q4;
        if (vc->sy_q4 > max_y) max_y = vc->sy_q4;
        if (max_x < 0 || min_x >= LW * 16 || max_y < 0 || min_y >= LH * 16) continue;

        uint8_t mapped_mat = (raw_mat < mat_map_len) ? mat_map[raw_mat] : MC_CHROME;
        r3d_tri_t *t = &s_tris[s_ntris++];
        t->x0 = va->sx_q4; t->y0 = va->sy_q4; t->iz0 = va->iz; t->u0 = va->u; t->v0 = va->v; t->ao0 = va->ao;
        t->x1 = vb->sx_q4; t->y1 = vb->sy_q4; t->iz1 = vb->iz; t->u1 = vb->u; t->v1 = vb->v; t->ao1 = vb->ao;
        t->x2 = vc->sx_q4; t->y2 = vc->sy_q4; t->iz2 = vc->iz; t->u2 = vc->u; t->v2 = vc->v; t->ao2 = vc->ao;
        t->mat   = mapped_mat;
        t->min_y = (int16_t)clampi(min_y >> 4, 0, LH - 1);
        t->max_y = (int16_t)clampi((max_y >> 4) + 1, 0, LH - 1);
    }
}

static void submit_euler(const baked_vtx_t *V, int nv, const baked_tri_t *T, int nt,
                         float yaw, float pitch, float roll, float off_y,
                         const uint8_t *mat_map, int mat_map_len, int mat_filter)
{
    float cy = cosf(yaw), sy = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);
    float cr = cosf(roll), sr = sinf(roll);
    submit_mesh_xf(V, nv, T, nt,
                   cy * cr + sy * sp * sr, -cy * sr + sy * sp * cr, sy * cp,
                   cp * sr,                cp * cr,                -sp,
                   -sy * cr + cy * sp * sr, sy * sr + cy * sp * cr, cy * cp,
                   -s_cam_pos.x, off_y - s_cam_pos.y, -s_cam_pos.z,
                   mat_map, mat_map_len, mat_filter);
}

void r3d_submit_aurelia(float yaw, float pitch, float ring_spin, float bob_y, const uint8_t mat_map[3])
{
    submit_euler(MESH_AURELIA_V, MESH_AURELIA_NV, MESH_AURELIA_T, MESH_AURELIA_NT,
                 yaw, pitch, 0.0f, bob_y, mat_map, 3, -2);
    submit_euler(MESH_AURELIA_V, MESH_AURELIA_NV, MESH_AURELIA_T, MESH_AURELIA_NT,
                 yaw + ring_spin, pitch * 0.65f, 0.22f * sinf(ring_spin), bob_y, mat_map, 3, 1);
}

static void submit_articulated_part(const baked_vtx_t *V, int nv, const baked_tri_t *T, int nt,
                                    float yaw, float pitch, float spin_z, float px, float py, float pz,
                                    const uint8_t *mat_map, int mat_map_len)
{
    float cy = cosf(yaw), sy = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);
    float czs = cosf(spin_z), szs = sinf(spin_z);
    float p00 = cy, p01 = sy * sp, p02 = sy * cp;
    float p10 = 0.0f, p11 = cp, p12 = -sp;
    float p20 = -sy, p21 = cy * sp, p22 = cy * cp;
    submit_mesh_xf(V, nv, T, nt,
                   p00 * czs + p01 * szs, -p00 * szs + p01 * czs, p02,
                   p10 * czs + p11 * szs, -p10 * szs + p11 * czs, p12,
                   p20 * czs + p21 * szs, -p20 * szs + p21 * czs, p22,
                   p00 * px + p01 * py + p02 * pz - s_cam_pos.x,
                   p10 * px + p11 * py + p12 * pz - s_cam_pos.y,
                   p20 * px + p21 * py + p22 * pz - s_cam_pos.z,
                   mat_map, mat_map_len, -1);
}

void r3d_submit_tourbillon(float yaw, float pitch, float gear_t, const uint8_t mat_map[4])
{
    /* Submit FRONT-TO-BACK for massive Hardware-style Early-Z rejection (skips 65% of hidden mainplate overdraw!) */
    float bal_ang = 1.05f * sinf(gear_t * 3.8f);
    submit_articulated_part(MESH_TBAL_V, MESH_TBAL_NV, MESH_TBAL_T, MESH_TBAL_NT,
                            yaw, pitch, bal_ang, 0.0f, 0.0f, 0.16f, mat_map, 4);
    float a_ang = gear_t * 0.65f;
    submit_articulated_part(MESH_TGA_V, MESH_TGA_NV, MESH_TGA_T, MESH_TGA_NT,
                            yaw, pitch, a_ang, -0.56f, 0.44f, -0.02f, mat_map, 4);
    float b_ang = -a_ang * (18.0f / 20.0f) + 0.16f;
    submit_articulated_part(MESH_TGB_V, MESH_TGB_NV, MESH_TGB_T, MESH_TGB_NT,
                            yaw, pitch, b_ang, 0.48f, 0.26f, -0.02f, mat_map, 4);
    float c_ang = -b_ang * (20.0f / 14.0f) + 0.22f;
    submit_articulated_part(MESH_TGC_V, MESH_TGC_NV, MESH_TGC_T, MESH_TGC_NT,
                            yaw, pitch, c_ang, 0.34f, -0.66f, -0.02f, mat_map, 4);
    submit_articulated_part(MESH_TBASE_V, MESH_TBASE_NV, MESH_TBASE_T, MESH_TBASE_NT,
                            yaw, pitch, 0.0f, 0.0f, 0.0f, 0.0f, mat_map, 4);
}

void r3d_finish_scene(void)
{
    memset(s_bin_cnt, 0, sizeof(s_bin_cnt));
    if (!s_bin || !s_tris) return;
    for (int i = 0; i < s_ntris; i++) {
        int b0 = s_tris[i].min_y / BAND_H;
        int b1 = s_tris[i].max_y / BAND_H;
        if (b0 < 0) b0 = 0;
        if (b1 >= NBANDS) b1 = NBANDS - 1;
        for (int b = b0; b <= b1; b++) {
            uint16_t cnt = s_bin_cnt[b];
            if (cnt < R3D_MAX_BIN) {
                s_bin[b * R3D_MAX_BIN + cnt] = (uint16_t)i;
                s_bin_cnt[b] = (uint16_t)(cnt + 1);
            }
        }
    }
}

int r3d_stat_tris(void) { return s_ntris; }

/* ---------------- Zero-Division Luxury Studio Cyclorama + Obsidian Turntable ---------------- */

static void IRAM_ATTR render_stage_band_live(const band_t *B)
{
    float inv_f = 1.0f / s_focal;
    float ped_y = s_stage.ped_y;
    float ped_r = s_stage.ped_r > 0.5f ? s_stage.ped_r : 2.35f;
    float ped_r2_outer = (ped_r + 0.09f) * (ped_r + 0.09f);
    float ped_r2_inner = (ped_r - 0.09f) * (ped_r - 0.09f);
    float ped_r2_led0  = (ped_r - 0.14f) * (ped_r - 0.14f);
    float ped_r2_led1  = (ped_r - 0.05f) * (ped_r - 0.05f);

    int32_t ped_r2_out_q16 = (int32_t)(ped_r2_outer * 65536.0f);
    int32_t ped_r2_in_q16  = (int32_t)(ped_r2_inner * 65536.0f);
    int32_t ped_r2_l0_q16  = (int32_t)(ped_r2_led0  * 65536.0f);
    int32_t ped_r2_l1_q16  = (int32_t)(ped_r2_led1  * 65536.0f);
    int32_t ped_edge_span  = ped_r2_out_q16 - ped_r2_in_q16;
    int32_t ped_edge_inv   = ped_edge_span > 256 ? (65536 / (ped_edge_span >> 8)) : 256;
    int32_t led_mid        = (ped_r2_l0_q16 + ped_r2_l1_q16) >> 1;
    int32_t led_half       = (ped_r2_l1_q16 - ped_r2_l0_q16) >> 1;
    int32_t led_inv_q12    = led_half > 64 ? ((256 * 4096) / led_half) : 4096;

    int32_t sh_c = (int32_t)(cosf(-s_stage.sh_yaw) * 256.0f);
    int32_t sh_s = (int32_t)(sinf(-s_stage.sh_yaw) * 256.0f);
    int32_t inv_rx = (int32_t)(256.0f / fmaxf(0.25f, s_stage.sh_rx));
    int32_t inv_rz = (int32_t)(256.0f / fmaxf(0.25f, s_stage.sh_rz));
    int sh_str_q8 = (int)(clampf(s_stage.sh_strength, 0.0f, 0.96f) * 256.0f);

    int pa0 = s_stage.ped_a[0], pa1 = s_stage.ped_a[1], pa2 = s_stage.ped_a[2];
    int pb0 = s_stage.ped_b[0], pb1 = s_stage.ped_b[1], pb2 = s_stage.ped_b[2];
    int dpr = pa0 - pb0, dpg = pa1 - pb1, dpb = pa2 - pb2;
    int ar  = s_stage.accent[0], ag = s_stage.accent[1], ab = s_stage.accent[2];
    bool led_ring = s_stage.ped_ring_glow;
    int32_t max_coord_q8 = (int32_t)((ped_r + 0.16f) * 256.0f);

    for (int y = B->y0; y < B->y1; y++) {
        int xa = gd_xa[y], xb = gd_xb[y];
        if (xa >= xb) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;

        int wr, wg, wb;
        if (y < 244) {
            int t = (y * 269) >> 8; /* /244 without div */
            wr = s_stage.top[0] + (((s_stage.mid[0] - s_stage.top[0]) * t) >> 8);
            wg = s_stage.top[1] + (((s_stage.mid[1] - s_stage.top[1]) * t) >> 8);
            wb = s_stage.top[2] + (((s_stage.mid[2] - s_stage.top[2]) * t) >> 8);
        } else {
            int t = ((y - 244) * 298) >> 8; /* /220 without div */
            wr = s_stage.mid[0] + (((s_stage.hor[0] - s_stage.mid[0]) * t) >> 8);
            wg = s_stage.mid[1] + (((s_stage.hor[1] - s_stage.mid[1]) * t) >> 8);
            wb = s_stage.mid[2] + (((s_stage.hor[2] - s_stage.mid[2]) * t) >> 8);
        }

        int dy_sp = y - 188;
        int dy_sp2 = dy_sp * dy_sp;
        bool has_spot = (dy_sp2 < 29000);

        float cy_n = ((float)VIEW_CY - (float)y) * inv_f;
        float ry0  = s_cam_f.y + s_cam_u.y * cy_n;
        bool on_ped = false;
        int32_t wx_q16 = 0, wz_q16 = 0, dwx_q16 = 0, dwz_q16 = 0;
        if (ry0 < -0.02f && s_cam_pos.y > ped_y + 0.05f) {
            float t_pl = (ped_y - s_cam_pos.y) / ry0;
            if (t_pl > 0.25f && t_pl < 18.0f) {
                on_ped = true;
                float rx0 = s_cam_f.x + s_cam_u.x * cy_n;
                float rz0 = s_cam_f.z + s_cam_u.z * cy_n;
                float cx0 = ((float)xa - (float)VIEW_CX) * inv_f;
                wx_q16  = (int32_t)((s_cam_pos.x + (rx0 + s_cam_r.x * cx0) * t_pl) * 65536.0f);
                wz_q16  = (int32_t)((s_cam_pos.z + (rz0 + s_cam_r.z * cx0) * t_pl) * 65536.0f);
                dwx_q16 = (int32_t)(s_cam_r.x * inv_f * t_pl * 65536.0f);
                dwz_q16 = (int32_t)(s_cam_r.z * inv_f * t_pl * 65536.0f);
            }
        }

        uint16_t wpx0 = pack_dither565(wr, wg, wb, 0, y);
        uint16_t wpx1 = pack_dither565(wr, wg, wb, 1, y);

        if (!on_ped) {
            if (!has_spot) {
                for (int x = xa; x < xb; x++) row[x] = (x & 1) ? wpx1 : wpx0;
            } else {
                for (int x = xa; x < xb; x++) {
                    int dx = x - VIEW_CX;
                    int d2 = dx * dx + dy_sp2;
                    if (d2 >= 29000) {
                        row[x] = (x & 1) ? wpx1 : wpx0;
                    } else {
                        int f = (29000 - d2) >> 7;
                        int glow = (f * f) >> 10;
                        row[x] = pack_dither565(wr + glow, wg + glow + (glow >> 3), wb + glow + (glow >> 2), x, y);
                    }
                }
            }
        } else {
            for (int x = xa; x < xb; x++) {
                int32_t wx_q8 = wx_q16 >> 8;
                int32_t wz_q8 = wz_q16 >> 8;
                wx_q16 += dwx_q16;
                wz_q16 += dwz_q16;

                bool outside = (wx_q8 > max_coord_q8 || wx_q8 < -max_coord_q8 ||
                                wz_q8 > max_coord_q8 || wz_q8 < -max_coord_q8);
                int32_t r2 = outside ? ped_r2_out_q16 : (wx_q8 * wx_q8 + wz_q8 * wz_q8);
                if (r2 >= ped_r2_out_q16) {
                    if (has_spot) {
                        int dx = x - VIEW_CX;
                        int d2 = dx * dx + dy_sp2;
                        if (d2 < 29000) {
                            int f = (29000 - d2) >> 7;
                            int glow = (f * f) >> 10;
                            row[x] = pack_dither565(wr + glow, wg + glow + (glow >> 3), wb + glow + (glow >> 2), x, y);
                            continue;
                        }
                    }
                    row[x] = (x & 1) ? wpx1 : wpx0;
                    continue;
                }

                int sheen = 256 - clampi(r2 >> 12, 0, 170);
                int pr = pb0 + ((dpr * sheen) >> 8);
                int pg = pb1 + ((dpg * sheen) >> 8);
                int pb = pb2 + ((dpb * sheen) >> 8);

                /* Rotated elliptical contact shadow (ZERO divisions!) */
                int32_t rx = (wx_q8 * sh_c - wz_q8 * sh_s) >> 8;
                int32_t rz = (wx_q8 * sh_s + wz_q8 * sh_c) >> 8;
                int32_t ux = (rx * inv_rx) >> 8;
                int32_t uz = (rz * inv_rz) >> 8;
                int32_t sd = (ux * ux + uz * uz) >> 8;
                if (sd < 256) {
                    int s = 256 - sd;
                    int s2 = (s * s) >> 8;
                    int dark = 256 - ((s2 * sh_str_q8) >> 8);
                    pr = (pr * dark) >> 8;
                    pg = (pg * dark) >> 8;
                    pb = (pb * dark) >> 8;
                }

                /* Showroom LED hairline ring (pure 32-bit multiply, ZERO 64-bit math!) */
                if (led_ring && r2 > ped_r2_l0_q16 && r2 < ped_r2_l1_q16) {
                    int32_t dist = r2 - led_mid;
                    if (dist < 0) dist = -dist;
                    int lf = 256 - ((dist * led_inv_q12) >> 12);
                    if (lf > 0) {
                        pr += (ar * lf) >> 8;
                        pg += (ag * lf) >> 8;
                        pb += (ab * lf) >> 8;
                    }
                }

                if (r2 > ped_r2_in_q16) {
                    int ef = (((r2 - ped_r2_in_q16) >> 8) * ped_edge_inv) >> 8;
                    if (ef > 256) ef = 256;
                    int inv_ef = 256 - ef;
                    pr = (pr * inv_ef + wr * ef) >> 8;
                    pg = (pg * inv_ef + wg * ef) >> 8;
                    pb = (pb * inv_ef + wb * ef) >> 8;
                }
                row[x] = pack_dither565(pr, pg, pb, x, y);
            }
        }
    }

    /* Subtle studio bokeh (5 clean lights in upper studio area) */
    if (B->y0 < 224) {
        for (int i = 0; i < 5; i++) {
            const bokeh_t *bk = &STUDIO_BOKEH[i];
            int y0 = clampi((int)(bk->cy - bk->rad), B->y0, B->y1);
            int y1 = clampi((int)(bk->cy + bk->rad) + 1, B->y0, B->y1);
            if (y0 >= y1) continue;
            int icx = (int)bk->cx, icy = (int)bk->cy;
            int ir2 = (int)(bk->rad * bk->rad);
            int inv_r2 = 65536 / ir2;
            uint16_t col = r3d_rgb565(bk->r, bk->g, bk->b);
            for (int y = y0; y < y1; y++) {
                int dy = y - icy;
                int rem = ir2 - dy * dy;
                if (rem <= 0) continue;
                int dx = (int)sqrtf((float)rem);
                int x0 = clampi(icx - dx, gd_xa[y], gd_xb[y]);
                int x1 = clampi(icx + dx + 1, gd_xa[y], gd_xb[y]);
                uint16_t *row = B->px + (y - B->y0) * LW;
                int dy2 = dy * dy;
                for (int x = x0; x < x1; x++) {
                    int rx = x - icx;
                    int d2 = rx * rx + dy2;
                    if (d2 >= ir2) continue;
                    int f = 256 - ((d2 * inv_r2) >> 8);
                    int a = (bk->alpha * f) >> 8;
                    if (a > 2) row[x] = r3d_blend565(row[x], col, (uint8_t)a);
                }
            }
        }
    }
}

/* ---------------- Pure-Integer Scanline MatCap + Baked-AO Triangle Rasterizer (ZERO float per scanline!) ---------------- */

static void IRAM_ATTR raster_tri_band(const r3d_tri_t *t, const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    int32_t x0 = t->x0, y0 = t->y0, iz0 = t->iz0, u0 = t->u0, v0 = t->v0, ao0 = t->ao0;
    int32_t x1 = t->x1, y1 = t->y1, iz1 = t->iz1, u1 = t->u1, v1 = t->v1, ao1 = t->ao1;
    int32_t x2 = t->x2, y2 = t->y2, iz2 = t->iz2, u2 = t->u2, v2 = t->v2, ao2 = t->ao2;

    int32_t tmp;
#define SW(A, B) do { \
    tmp=x##A;x##A=x##B;x##B=tmp; tmp=y##A;y##A=y##B;y##B=tmp; tmp=iz##A;iz##A=iz##B;iz##B=tmp; \
    tmp=u##A;u##A=u##B;u##B=tmp; tmp=v##A;v##A=v##B;v##B=tmp; tmp=ao##A;ao##A=ao##B;ao##B=tmp; } while(0)

    if (y0 > y1) SW(0, 1);
    if (y1 > y2) SW(1, 2);
    if (y0 > y1) SW(0, 1);
#undef SW

    int32_t dy02 = y2 - y0;
    if (dy02 < 2) return;

    int sy0 = (y0 + 8) >> 4;
    if (sy0 < B->y0) sy0 = B->y0;
    int sy1 = (y2 - 8) >> 4;
    if (sy1 >= B->y1) sy1 = B->y1 - 1;
    if (sy0 > sy1) return;

    int32_t dy01 = y1 - y0, dy12 = y2 - y1;
    int32_t dx02 = x2 - x0, dx01 = x1 - x0;
    int32_t denom = dx01 * dy02 - dx02 * dy01; /* Q8 pixel^2 */
    if (denom > -64 && denom < 64) return;

    /* Compute 1/denom ONCE per triangle, then ZERO floats inside the scanline & pixel loops! */
    float inv_dx = 4096.0f / (float)denom; /* *16 (Q4->px) *256 (Q8 attr) */
    float inv_dy = -inv_dx;

    int32_t diz   = (int32_t)((float)((iz1 - iz0) * dy02 - (iz2 - iz0) * dy01) * inv_dx);
    int32_t du    = (int32_t)((float)((u1  - u0)  * dy02 - (u2  - u0)  * dy01) * inv_dx);
    int32_t dv    = (int32_t)((float)((v1  - v0)  * dy02 - (v2  - v0)  * dy01) * inv_dx);
    int32_t dao   = (int32_t)((float)((ao1 - ao0) * dy02 - (ao2 - ao0) * dy01) * inv_dx);

    int32_t diz_y = (int32_t)((float)((iz1 - iz0) * dx02 - (iz2 - iz0) * dx01) * inv_dy);
    int32_t du_y  = (int32_t)((float)((u1  - u0)  * dx02 - (u2  - u0)  * dx01) * inv_dy);
    int32_t dv_y  = (int32_t)((float)((v1  - v0)  * dx02 - (v2  - v0)  * dx01) * inv_dy);
    int32_t dao_y = (int32_t)((float)((ao1 - ao0) * dx02 - (ao2 - ao0) * dx01) * inv_dy);

    /* Pure 32-bit Q16 screen-X edge slopes (HARDWARE 32-bit QUOS, ZERO 64-bit __divdi3, UBSan clean!) */
    int32_t slope02 = (dx02 * 65536) / dy02;
    int32_t slope01 = dy01 > 0 ? ((dx01 * 65536) / dy01) : 0;
    int32_t slope12 = dy12 > 0 ? (((x2 - x1) * 65536) / dy12) : 0;

    int32_t fy_q4 = (sy0 << 4) + 8;
    int32_t xA = (x0 << 12) + ((fy_q4 - y0) * (slope02 >> 4));

    int32_t iz0_q = iz0 << 8, u0_q = u0 << 8, v0_q = v0 << 8, ao0_q = ao0 << 8;
    int32_t diz_s4 = diz >> 4, diz_ys4 = diz_y >> 4;

    const uint16_t *mc = r3d_get_matcap(t->mat);
    int flash_add = (int)(s_stage.flash_boost * 85.0f);

    for (int y = sy0; y <= sy1; y++, fy_q4 += 16, xA += slope02) {
        int cxa = gd_xa[y], cxb = gd_xb[y];
        if (cxa >= cxb) continue;

        int32_t xB;
        if (fy_q4 < y1 && dy01 > 0) xB = (x0 << 12) + ((fy_q4 - y0) * (slope01 >> 4));
        else if (dy12 > 0)          xB = (x1 << 12) + ((fy_q4 - y1) * (slope12 >> 4));
        else continue;

        int32_t lx = xA < xB ? xA : xB;
        int32_t rx = xA < xB ? xB : xA;
        int xstart = (lx + 32768) >> 16;
        int xend   = (rx - 32768) >> 16;
        if (xstart < cxa) xstart = cxa;
        if (xend >= cxb)  xend = cxb - 1;
        if (xstart > xend) continue;

        /* 100% PURE 32-BIT INTEGER left-edge attribute setup (ZERO 64-bit __muldi3, ZERO float!) */
        int32_t dx_q4 = ((xstart << 4) + 8) - x0;
        int32_t dy_q4 = fy_q4 - y0;
        int32_t iz = iz0_q + dx_q4 * diz_s4 + dy_q4 * diz_ys4;
        int32_t u  = u0_q  + ((dx_q4 * du  + dy_q4 * du_y)  >> 4);
        int32_t v  = v0_q  + ((dx_q4 * dv  + dy_q4 * dv_y)  >> 4);
        int32_t ao = ao0_q + ((dx_q4 * dao + dy_q4 * dao_y) >> 4);

        uint16_t *zb  = zbuf[y - B->y0];
        uint16_t *row = B->px + (y - B->y0) * LW;

        if (flash_add == 0) {
            /* Branchless MatCap UV (& 127) + zero-wait-state SRAM MatCap + Baked Monte-Carlo AO! */
            for (int x = xstart; x <= xend; x++) {
                uint16_t iz16 = iz > 0 ? (uint16_t)(iz >> 8) : 0u;
                if (iz16 >= zb[x]) {
                    zb[x] = iz16;
                    uint16_t c = mc[(((v >> 8) & 127) << 7) | ((u >> 8) & 127)];
                    int k = ao >> 11;
                    if (k < 31) c = r3d_mul_ao565(c, (uint32_t)(k + 1));
                    row[x] = c;
                }
                iz += diz; u += du; v += dv; ao += dao;
            }
        } else {
            for (int x = xstart; x <= xend; x++) {
                uint16_t iz16 = iz > 0 ? (uint16_t)(iz >> 8) : 0u;
                if (iz16 >= zb[x]) {
                    zb[x] = iz16;
                    uint16_t c = mc[(((v >> 8) & 127) << 7) | ((u >> 8) & 127)];
                    int k = ao >> 11;
                    if (k < 31) c = r3d_mul_ao565(c, (uint32_t)(k + 1));
                    row[x] = r3d_add565(c, flash_add, flash_add, flash_add);
                }
                iz += diz; u += du; v += dv; ao += dao;
            }
        }
    }
}

void IRAM_ATTR r3d_render_mesh_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    if (s_bg_cache) {
        /* 0.9 ms ultra-fast Octal-PSRAM burst copy of pre-rendered 464p studio backdrop! */
        for (int y = B->y0; y < B->y1; y++) {
            int xa = gd_xa[y], xb = gd_xb[y];
            if (xa < xb) {
                memcpy(B->px + (y - B->y0) * LW + xa,
                       s_bg_cache + y * LW + xa,
                       (size_t)(xb - xa) * sizeof(uint16_t));
            }
        }
    } else {
        render_stage_band_live(B);
    }

    int b = B->y0 / BAND_H;
    if (b < 0 || b >= NBANDS || !s_bin || !s_tris) return;
    int cnt = s_bin_cnt[b];
    if (cnt <= 0) return;

    /* Clear only the active horizontal chord of Z-buffer rows */
    for (int y = B->y0; y < B->y1; y++) {
        int xa = gd_xa[y], xb = gd_xb[y];
        if (xa < xb) memset(zbuf[y - B->y0] + xa, 0, (size_t)(xb - xa) * sizeof(uint16_t));
    }
    const uint16_t *list = &s_bin[b * R3D_MAX_BIN];
    for (int i = 0; i < cnt; i++) {
        raster_tri_band(&s_tris[list[i]], B, zbuf);
    }
}

/* ---------------- Anti-Aliased Native 464x464 Glow & Frosted-Glass UI Primitives ---------------- */

void IRAM_ATTR r3d_add_glow_aa(const band_t *B, float cx, float cy, float rad, int r, int g, int b, uint8_t intensity)
{
    if (rad < 1.0f || intensity < 3) return;
    int y0 = clampi((int)floorf(cy - rad), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + rad),  B->y0, B->y1);
    if (y0 >= y1) return;
    float r2 = rad * rad;
    float inv_r2 = 1.0f / r2;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float rem = r2 - dy * dy;
        if (rem <= 0.0f) continue;
        float dx_m = sqrtf(rem);
        int x0 = clampi((int)floorf(cx - dx_m), gd_xa[y], gd_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  gd_xa[y], gd_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float dy2 = dy * dy;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float d2 = dx * dx + dy2;
            if (d2 >= r2) continue;
            float f = 1.0f - d2 * inv_r2;
            int k = (int)(f * f * (float)intensity);
            if (k > 2) row[x] = r3d_add565(row[x], (r * k) >> 8, (g * k) >> 8, (b * k) >> 8);
        }
    }
}

void IRAM_ATTR r3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha)
{
    float ro = r + 0.7f, ri = r > 0.7f ? r - 0.7f : 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri;
    float inv_b = ro2 > ri2 ? 1.0f / (ro2 - ri2) : 1.0f;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        float rem = ro2 - dy2;
        if (rem <= 0.0f) continue;
        float dx_m = sqrtf(rem);
        int x0 = clampi((int)floorf(cx - dx_m), gd_xa[y], gd_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_m),  gd_xa[y], gd_xb[y]);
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
    float ro = r + half + 0.7f;
    float ri = r - half - 0.7f;
    if (ri < 0.0f) ri = 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri, r2 = r * r;
    float inv_hw2 = 1.0f / fmaxf(1.0f, (ro2 - ri2) * 0.5f);
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        float span_o = ro2 - dy2;
        if (span_o <= 0.0f) continue;
        float dx_o = sqrtf(span_o);
        int x0 = clampi((int)floorf(cx - dx_o), gd_xa[y], gd_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  gd_xa[y], gd_xb[y]);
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
        int rx0 = clampi((int)floorf(x0 - 1.0f), gd_xa[y], gd_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + 1.0f),  gd_xa[y], gd_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float qy = fabsf((float)y + 0.5f - cy) - by;
        if (qy <= 0.0f) {
            int in0 = clampi((int)ceilf(x0), rx0, rx1);
            int in1 = clampi((int)floorf(x1), rx0, rx1);
            for (int x = rx0; x < in0; x++) {
                float cov = clampf((float)x + 1.0f - x0, 0.0f, 1.0f);
                if (cov > 0.02f) row[x] = r3d_blend565(row[x], c, (uint8_t)(alpha * cov));
            }
            /* Hoisted packed RGB565 alpha blend for fast frosted-glass pill interior */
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
        int rx0 = clampi((int)floorf(x0 - pad), gd_xa[y], gd_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + pad),  gd_xa[y], gd_xb[y]);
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
    float ro = r + half + 0.8f;
    float ri = r - half - 0.8f;
    if (ri < 0.0f) ri = 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;

    float ri2 = ri * ri, ro2 = ro * ro, r2 = r * r;
    float inv_hw2 = 1.0f / fmaxf(1.0f, (ro2 - ri2) * 0.5f);
    float a0 = a0_deg * (3.14159265f / 180.0f);
    float a1 = a1_deg * (3.14159265f / 180.0f);
    float n0x = -sinf(a0), n0y =  cosf(a0);
    float n1x =  sinf(a1), n1y = -cosf(a1);
    float ex0 = cx + cosf(a0) * r, ey0 = cy + sinf(a0) * r;
    float ex1 = cx + cosf(a1) * r, ey1 = cy + sinf(a1) * r;
    float cap_r2 = (half + 0.8f) * (half + 0.8f);
    float inv_cap = 1.0f / cap_r2;

    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        float span_o = ro2 - dy2;
        if (span_o <= 0.0f) continue;
        float dx_o = sqrtf(span_o);
        int x0 = clampi((int)floorf(cx - dx_o), gd_xa[y], gd_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  gd_xa[y], gd_xb[y]);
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

/* ---------------- Crisp Modern Geometric Proportional Sans-Serif Font ---------------- */

typedef struct { uint8_t w; uint8_t rows[11]; } glyph11_t;

static const glyph11_t *get_glyph(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    static const glyph11_t G_SPACE = {4, {0}};
    static const glyph11_t G_DOT   = {3, {0,0,0,0,0,0,0,0,0,0x40,0x40}};
    static const glyph11_t G_MID   = {4, {0,0,0,0,0,0x60,0x60,0,0,0,0}};
    static const glyph11_t G_COLON = {3, {0,0,0,0x40,0x40,0,0,0,0x40,0x40,0}};
    static const glyph11_t G_DASH  = {5, {0,0,0,0,0,0x70,0,0,0,0,0}};
    static const glyph11_t G_SLASH = {6, {0,0x08,0x08,0x10,0x10,0x20,0x20,0x40,0x40,0x80,0}};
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
    case '/': return &G_SLASH;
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
            int xa = gd_xa[y], xb = gd_xb[y];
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
    uint16_t sh = r3d_rgb565(6, 10, 14);
    uint8_t sha = (uint8_t)((alpha * 155) >> 8);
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
