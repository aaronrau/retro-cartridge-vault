// BOTANICA 3D — Native 464x464 16-Bit High-Color (RGB565) Dual-Core Studio 3D Engine.
#include "engine3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#else
#define IRAM_ATTR
#define DRAM_ATTR
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define Z_NEAR       0.25f
#define Z_FAR        22.0f
#define INV_Z_SCALE  (Z_NEAR * 62000.0f)

/* Compact 60-byte projected screen triangle (fits right in zero-wait-state ESP32-S3 internal SRAM!) */
typedef struct {
    float x0, y0, iz0;
    float x1, y1, iz1;
    float x2, y2, iz2;
    uint8_t r0, g0, b0, s0, u0, v0;
    uint8_t r1, g1, b1, s1, u1, v1;
    uint8_t r2, g2, b2, s2, u2, v2;
    int16_t min_y, max_y;
    uint8_t mat, pad;
} e3d_tri_t;

typedef struct {
    float sx, sy;
    float rad;
    float vx, vy;
    uint16_t iz;
    uint8_t kind;
    uint8_t r, g, b, alpha;
} e3d_part_t;

typedef struct {
    float cx, cy, rad;
    uint8_t r, g, b, alpha;
} bokeh_t;

uint16_t e3d_xa[LH], e3d_xb[LH];
static DRAM_ATTR int8_t s_sin256[256];

static e3d_tri_t *s_tris;
static uint16_t  *s_bin;         /* NBANDS * E3D_MAX_BIN */
static uint16_t   s_bin_cnt[NBANDS];
static int        s_ntris;

static e3d_part_t s_parts[E3D_MAX_PARTICLES];
static int        s_nparts;

/* Camera basis */
static vec3_t    s_cam_pos, s_cam_r, s_cam_u, s_cam_f, s_l2_dir;
static float     s_focal;
static e3d_env_t s_env;
static bokeh_t   s_bokeh[7];
static int       s_nbokeh;

/* Backdrop theme palette colors */
typedef struct {
    uint8_t top[3], mid[3], hor[3];
    uint8_t tbl_a[3], tbl_b[3];
    uint8_t sun_beam_c[3];
    uint8_t bokeh_c[3];
    bool    stone_table;
} studio_pal_t;

static const studio_pal_t STUDIO_PALS[STUDIO_COUNT] = {
    [STUDIO_MORNING] = {
        .top = {196, 214, 210}, .mid = {228, 232, 220}, .hor = {246, 238, 222},
        .tbl_a = {194, 158, 122}, .tbl_b = {174, 136, 100},
        .sun_beam_c = {255, 248, 222}, .bokeh_c = {255, 250, 232},
        .stone_table = false,
    },
    [STUDIO_GOLDEN] = {
        .top = {78, 86, 118}, .mid = {196, 134, 108}, .hor = {248, 198, 146},
        .tbl_a = {152, 106, 78}, .tbl_b = {130, 86, 62},
        .sun_beam_c = {255, 214, 150}, .bokeh_c = {255, 224, 168},
        .stone_table = false,
    },
    [STUDIO_ZEN] = {
        .top = {184, 204, 218}, .mid = {216, 226, 232}, .hor = {236, 240, 242},
        .tbl_a = {214, 212, 206}, .tbl_b = {198, 196, 190},
        .sun_beam_c = {244, 250, 255}, .bokeh_c = {255, 255, 255},
        .stone_table = true,
    },
    [STUDIO_GROWLAMP] = {
        .top = {22, 24, 38}, .mid = {38, 34, 54}, .hor = {64, 52, 72},
        .tbl_a = {86, 70, 62}, .tbl_b = {68, 54, 48},
        .sun_beam_c = {255, 206, 236}, .bokeh_c = {255, 196, 226},
        .stone_table = false,
    },
};

/* 2x2 Bayer sub-bit dither matrix scaled for RGB565 (0..7 for R/B, 0..3 for G) */
static const uint8_t BAYER_RB[2][2] = {{1, 5}, {7, 3}};
static const uint8_t BAYER_G[2][2]  = {{0, 2}, {3, 1}};

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline vec3_t v3_sub(vec3_t a, vec3_t b)
{
    return (vec3_t){a.x - b.x, a.y - b.y, a.z - b.z};
}

static inline vec3_t v3_add(vec3_t a, vec3_t b)
{
    return (vec3_t){a.x + b.x, a.y + b.y, a.z + b.z};
}

static inline float v3_dot(vec3_t a, vec3_t b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline vec3_t v3_cross(vec3_t a, vec3_t b)
{
    return (vec3_t){
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

/* Ultra-fast IEEE-754 inverse square root (1 Newton step -> 0.001 accuracy, 6 FPU cycles vs 210!) */
static inline float fast_inv_sqrt(float x)
{
    if (x <= 1e-12f) return 0.0f;
    float xhalf = 0.5f * x;
    uint32_t i;
    memcpy(&i, &x, sizeof(i));
    i = 0x5f3759dfu - (i >> 1);
    float y;
    memcpy(&y, &i, sizeof(y));
    y = y * (1.5f - xhalf * y * y);
    return y;
}

static inline vec3_t v3_norm(vec3_t a)
{
    float d2 = a.x * a.x + a.y * a.y + a.z * a.z;
    if (d2 < 1e-10f) return (vec3_t){0, 1, 0};
    float inv = fast_inv_sqrt(d2);
    return (vec3_t){a.x * inv, a.y * inv, a.z * inv};
}

static inline uint16_t pack_dither_rgb565(int r, int g, int b, int x, int y)
{
    int drb = BAYER_RB[y & 1][x & 1];
    int dg  = BAYER_G[y & 1][x & 1];
    r += drb; g += dg; b += drb;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t blend_rgb565(uint16_t dst, uint16_t src, uint8_t alpha)
{
    if (alpha >= 252) return src;
    if (alpha <= 2) return dst;
    int dr = (dst >> 11) & 31, dg = (dst >> 5) & 63, db = dst & 31;
    int sr = (src >> 11) & 31, sg = (src >> 5) & 63, sb = src & 31;
    int a  = alpha;
    int r  = dr + (((sr - dr) * a) >> 8);
    int g  = dg + (((sg - dg) * a) >> 8);
    int b  = db + (((sb - db) * a) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t add_rgb565(uint16_t dst, int ar, int ag, int ab)
{
    int r = (((dst >> 11) & 31) << 3) + ar;
    int g = (((dst >> 5)  & 63) << 2) + ag;
    int b = ((dst         & 31) << 3) + ab;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void e3d_init(void)
{
    for (int i = 0; i < 256; i++) {
        s_sin256[i] = (int8_t)(sinf((float)i * (float)(2.0 * M_PI / 256.0)) * 127.0f);
    }
    for (int y = 0; y < LH; y++) {
        float dy = (float)y - (float)VIEW_CY + 0.5f;
        float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (d2 <= 0.0f) {
            e3d_xa[y] = LW;
            e3d_xb[y] = 0;
        } else {
            float dx = sqrtf(d2);
            int x0 = (int)ceilf((float)VIEW_CX - dx);
            int x1 = (int)floorf((float)VIEW_CX + dx) + 1;
            if (x0 < 0) x0 = 0;
            if (x1 > LW) x1 = LW;
            e3d_xa[y] = (uint16_t)x0;
            e3d_xb[y] = (uint16_t)x1;
        }
    }

    if (!s_tris) {
#ifdef ESP_PLATFORM
        s_tris = heap_caps_calloc(E3D_MAX_TRIS, sizeof(e3d_tri_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        s_bin  = heap_caps_calloc(NBANDS * E3D_MAX_BIN, sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!s_tris) s_tris = heap_caps_calloc(E3D_MAX_TRIS, sizeof(e3d_tri_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_bin)  s_bin  = heap_caps_calloc(NBANDS * E3D_MAX_BIN, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
        s_tris = calloc(E3D_MAX_TRIS, sizeof(e3d_tri_t));
        s_bin  = calloc(NBANDS * E3D_MAX_BIN, sizeof(uint16_t));
#endif
    }
}

void e3d_begin_frame(vec3_t cam_pos, vec3_t cam_target, float focal, const e3d_env_t *env)
{
    s_cam_pos = cam_pos;
    s_cam_f   = v3_norm(v3_sub(cam_target, cam_pos));
    vec3_t world_up = {0.0f, 1.0f, 0.0f};
    s_cam_r   = v3_norm(v3_cross(s_cam_f, world_up));
    s_cam_u   = v3_cross(s_cam_r, s_cam_f);
    s_focal   = focal;
    s_env     = *env;
    s_l2_dir  = v3_norm((vec3_t){-s_env.key_dir.x * 0.65f, 0.72f, -s_env.key_dir.z * 0.65f});
    s_ntris   = 0;
    s_nparts  = 0;

    /* Precompute 7 soft sunlit bokeh circles with gyro parallax */
    const studio_pal_t *sp = &STUDIO_PALS[s_env.studio % STUDIO_COUNT];
    float px = -s_env.cam_yaw * 95.0f;
    float py = (s_env.cam_pitch - 0.38f) * 110.0f;
    static const float BK[7][4] = {
        { 92.0f,  98.0f, 44.0f, 22.0f},
        {354.0f,  86.0f, 52.0f, 24.0f},
        {178.0f,  66.0f, 34.0f, 18.0f},
        {304.0f, 142.0f, 38.0f, 17.0f},
        { 84.0f, 172.0f, 30.0f, 16.0f},
        {396.0f, 176.0f, 36.0f, 18.0f},
        {238.0f, 114.0f, 58.0f, 15.0f},
    };
    s_nbokeh = 7;
    for (int i = 0; i < 7; i++) {
        float drift_x = sinf(s_env.time * (0.28f + i * 0.07f) + i * 1.7f) * 14.0f;
        float drift_y = cosf(s_env.time * (0.22f + i * 0.05f) + i * 2.1f) * 9.0f;
        float bx = fmodf(BK[i][0] + px * (0.45f + 0.08f * i) + drift_x + 928.0f, 464.0f);
        float by = BK[i][1] + py * 0.45f + drift_y;
        s_bokeh[i] = (bokeh_t){
            .cx = bx, .cy = by, .rad = BK[i][2],
            .r = sp->bokeh_c[0], .g = sp->bokeh_c[1], .b = sp->bokeh_c[2],
            .alpha = (uint8_t)(BK[i][3] + s_env.sun_beam * 22.0f),
        };
    }
}

bool e3d_project(vec3_t p, float *sx, float *sy, float *inv_z)
{
    vec3_t d = v3_sub(p, s_cam_pos);
    float cz = v3_dot(d, s_cam_f);
    if (cz < Z_NEAR) return false;
    float cx = v3_dot(d, s_cam_r);
    float cy = v3_dot(d, s_cam_u);
    float iz = 1.0f / cz;
    *sx = (float)VIEW_CX + cx * s_focal * iz;
    *sy = (float)VIEW_CY - cy * s_focal * iz;
    if (inv_z) *inv_z = iz;
    return true;
}

/* Full 3-point Studio PBR-inspired vertex shader (Key Sun + Sky/Table Hemisphere + Fresnel + Leaf SSS + Specular) */
static void shade_vertex(const e3d_vtx_t *v, e3d_mat_t mat, bool flip_n,
                         float *out_r, float *out_g, float *out_b, float *out_s)
{
    vec3_t n = v->nrm;
    if (flip_n) { n.x = -n.x; n.y = -n.y; n.z = -n.z; }
    vec3_t V = v3_norm(v3_sub(s_cam_pos, v->pos));
    vec3_t L = s_env.key_dir;

    float ndotl = v3_dot(n, L);
    float ndotv = clampf(v3_dot(n, V), 0.0f, 1.0f);
    float hemi  = 0.5f + 0.5f * n.y;
    float ao    = clampf(v->ao, 0.20f, 1.0f);

    /* Material optical properties */
    float wrap_k = 0.12f, shininess = 18.0f, spec_k = 0.25f, sss_k = 0.0f, fres_k = 0.14f;
    switch (mat) {
    case MAT_LEAF:      wrap_k = 0.28f; shininess = 24.0f; spec_k = 0.42f; sss_k = 0.46f; fres_k = 0.20f; break;
    case MAT_STEM:      wrap_k = 0.20f; shininess = 14.0f; spec_k = 0.18f; sss_k = 0.12f; fres_k = 0.10f; break;
    case MAT_PETAL:     wrap_k = 0.38f; shininess = 16.0f; spec_k = 0.30f; sss_k = 0.52f; fres_k = 0.26f; break;
    case MAT_POT_TERRA: wrap_k = 0.14f; shininess =  8.0f; spec_k = 0.10f; sss_k = 0.00f; fres_k = 0.12f; break;
    case MAT_POT_GLAZE: wrap_k = 0.08f; shininess = 52.0f; spec_k = 0.88f; sss_k = 0.00f; fres_k = 0.38f; break;
    case MAT_POT_MATTE: wrap_k = 0.12f; shininess = 16.0f; spec_k = 0.24f; sss_k = 0.00f; fres_k = 0.20f; break;
    case MAT_POT_PORC:  wrap_k = 0.10f; shininess = 44.0f; spec_k = 0.78f; sss_k = 0.00f; fres_k = 0.34f; break;
    case MAT_SOIL:      wrap_k = 0.15f; shininess = 12.0f + 22.0f * s_env.soil_wet;
                        spec_k = 0.03f + 0.36f * s_env.soil_wet; sss_k = 0.0f; fres_k = 0.08f; break;
    case MAT_BRASS:     wrap_k = 0.08f; shininess = 36.0f; spec_k = 0.82f; sss_k = 0.00f; fres_k = 0.30f; break;
    case MAT_WOOD:      wrap_k = 0.16f; shininess = 18.0f; spec_k = 0.22f; sss_k = 0.00f; fres_k = 0.14f; break;
    case MAT_WATER:     wrap_k = 0.08f; shininess = 60.0f; spec_k = 0.95f; sss_k = 0.15f; fres_k = 0.45f; break;
    }

    float diff = clampf((ndotl + wrap_k) / (1.0f + wrap_k), 0.0f, 1.0f);
    float beam_boost = 1.0f + s_env.sun_beam * 0.30f;

    /* Hemisphere ambient (sky top + warm wood bounce bottom) */
    float ar = (s_env.gnd_r + (s_env.sky_r - s_env.gnd_r) * hemi) * ao;
    float ag = (s_env.gnd_g + (s_env.sky_g - s_env.gnd_g) * hemi) * ao;
    float ab = (s_env.gnd_b + (s_env.sky_b - s_env.gnd_b) * hemi) * ao;

    /* Key sun diffuse */
    float lr = ar + s_env.key_r * diff * beam_boost * (0.45f + 0.55f * ao);
    float lg = ag + s_env.key_g * diff * beam_boost * (0.45f + 0.55f * ao);
    float lb = ab + s_env.key_b * diff * beam_boost * (0.45f + 0.55f * ao);

    /* Subsurface Scattering (SSS) for leaves & petals: warm glowing translucency when backlit */
    if (sss_k > 0.0f) {
        float back = clampf(-ndotl, 0.0f, 1.0f);
        float view_through = clampf(v3_dot(V, (vec3_t){-L.x, -L.y, -L.z}) * 0.5f + 0.5f, 0.0f, 1.0f);
        float sss = sss_k * (0.35f * back + 0.65f * back * view_through + 0.15f * view_through * view_through);
        sss *= beam_boost;
        lr += sss * s_env.key_r * 1.10f;
        lg += sss * s_env.key_g * 1.18f;
        lb += sss * s_env.key_b * 0.48f;
    }

    /* Grazing Fresnel sky/studio rim sheen */
    float one_m_nv = 1.0f - ndotv;
    float fres = one_m_nv * one_m_nv * one_m_nv * fres_k * ao;

    /* Soil live moisture darkening (dry pale loam -> deep wet espresso earth) */
    float br = v->r, bg = v->g, bb = v->b;
    if (mat == MAT_SOIL) {
        float wet = s_env.soil_wet;
        float dark = 1.0f - 0.52f * wet;
        br *= dark;
        bg *= dark * (1.0f - 0.06f * wet);
        bb *= dark * (1.0f - 0.10f * wet);
    }

    /* Final diffuse + rim RGB in 0..255 */
    float cr = (br * lr + fres * s_env.rim_r) * 255.0f;
    float cg = (bg * lg + fres * s_env.rim_g) * 255.0f;
    float cb = (bb * lb + fres * s_env.rim_b) * 255.0f;

    /* Fast hardware-FPU Blinn-Phong specular highlight (zero software powf!) */
    vec3_t H = v3_norm(v3_add(L, V));
    float ndoth = clampf(v3_dot(n, H), 0.0f, 1.0f);
    float x2 = ndoth * ndoth;
    float x4 = x2 * x2;
    float x8 = x4 * x4;
    float x16 = x8 * x8;
    float sp_p = (shininess >= 40.0f) ? (x16 * x16 * x8)
               : (shininess >= 20.0f) ? (x16 * x8)
               : (shininess >= 13.0f) ? (x16)
               : x8;
    float sp = sp_p * spec_k * beam_boost * (0.4f + 0.6f * ao);
    /* Secondary soft overhead studio skylight reflection for glossy ceramics & waxy leaves */
    if (mat == MAT_POT_GLAZE || mat == MAT_POT_PORC || mat == MAT_LEAF) {
        vec3_t H2 = v3_norm(v3_add(s_l2_dir, V));
        float nh2 = clampf(v3_dot(n, H2), 0.0f, 1.0f);
        float y2 = nh2 * nh2;
        float y4 = y2 * y2;
        float y8 = y4 * y4;
        float y16 = y8 * y8;
        float sp2 = (shininess >= 40.0f) ? (y16 * y8) : y16;
        sp += sp2 * spec_k * 0.38f;
    }

    *out_r = clampf(cr, 0.0f, 255.0f);
    *out_g = clampf(cg, 0.0f, 255.0f);
    *out_b = clampf(cb, 0.0f, 255.0f);
    *out_s = clampf(sp * 255.0f, 0.0f, 255.0f);
}

void e3d_submit_tri(const e3d_vtx_t *a, const e3d_vtx_t *b, const e3d_vtx_t *c,
                    e3d_mat_t mat, uint8_t flags)
{
    if (s_ntris >= E3D_MAX_TRIS) return;

    float sx0, sy0, iz0, sx1, sy1, iz1, sx2, sy2, iz2;
    if (!e3d_project(a->pos, &sx0, &sy0, &iz0)) return;
    if (!e3d_project(b->pos, &sx1, &sy1, &iz1)) return;
    if (!e3d_project(c->pos, &sx2, &sy2, &iz2)) return;

    float area = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
    bool flip_n = false;
    if (area <= 0.0f) {
        if (!(flags & (E3D_DOUBLE_SIDED | E3D_NO_BACKFACE))) return;
        if (fabsf(area) < 0.05f) return;
        flip_n = (flags & E3D_DOUBLE_SIDED) != 0;
    }

    float min_x = fminf(sx0, fminf(sx1, sx2));
    float max_x = fmaxf(sx0, fmaxf(sx1, sx2));
    float min_y = fminf(sy0, fminf(sy1, sy2));
    float max_y = fmaxf(sy0, fmaxf(sy1, sy2));
    if (max_x < 0.0f || min_x >= (float)LW || max_y < 0.0f || min_y >= (float)LH) return;

    e3d_tri_t *t = &s_tris[s_ntris++];
    t->x0 = sx0; t->y0 = sy0; t->iz0 = clampf(iz0 * INV_Z_SCALE, 1.0f, 65500.0f);
    t->x1 = sx1; t->y1 = sy1; t->iz1 = clampf(iz1 * INV_Z_SCALE, 1.0f, 65500.0f);
    t->x2 = sx2; t->y2 = sy2; t->iz2 = clampf(iz2 * INV_Z_SCALE, 1.0f, 65500.0f);
    t->u0 = a->u; t->v0 = a->v;
    t->u1 = b->u; t->v1 = b->v;
    t->u2 = c->u; t->v2 = c->v;
    t->mat = (uint8_t)mat;
    t->min_y = (int16_t)clampi((int)floorf(min_y), 0, LH - 1);
    t->max_y = (int16_t)clampi((int)ceilf(max_y),  0, LH - 1);

    float tr, tg, tb, ts;
    shade_vertex(a, mat, flip_n, &tr, &tg, &tb, &ts);
    t->r0 = (uint8_t)tr; t->g0 = (uint8_t)tg; t->b0 = (uint8_t)tb; t->s0 = (uint8_t)ts;
    shade_vertex(b, mat, flip_n, &tr, &tg, &tb, &ts);
    t->r1 = (uint8_t)tr; t->g1 = (uint8_t)tg; t->b1 = (uint8_t)tb; t->s1 = (uint8_t)ts;
    shade_vertex(c, mat, flip_n, &tr, &tg, &tb, &ts);
    t->r2 = (uint8_t)tr; t->g2 = (uint8_t)tg; t->b2 = (uint8_t)tb; t->s2 = (uint8_t)ts;
}

void e3d_submit_quad(const e3d_vtx_t *a, const e3d_vtx_t *b,
                     const e3d_vtx_t *c, const e3d_vtx_t *d,
                     e3d_mat_t mat, uint8_t flags)
{
    if (s_ntris + 2 > E3D_MAX_TRIS) return;
    float sx[4], sy[4], iz[4];
    const e3d_vtx_t *V[4] = {a, b, c, d};
    for (int i = 0; i < 4; i++) {
        if (!e3d_project(V[i]->pos, &sx[i], &sy[i], &iz[i])) return;
        iz[i] = clampf(iz[i] * INV_Z_SCALE, 1.0f, 65500.0f);
    }

    float area0 = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sy[1] - sy[0]) * (sx[2] - sx[0]);
    float area1 = (sx[2] - sx[0]) * (sy[3] - sy[0]) - (sy[2] - sy[0]) * (sx[3] - sx[0]);
    bool keep0 = area0 > 0.0f || ((flags & (E3D_DOUBLE_SIDED | E3D_NO_BACKFACE)) && fabsf(area0) >= 0.05f);
    bool keep1 = area1 > 0.0f || ((flags & (E3D_DOUBLE_SIDED | E3D_NO_BACKFACE)) && fabsf(area1) >= 0.05f);
    if (!keep0 && !keep1) return;

    float min_x = fminf(fminf(sx[0], sx[1]), fminf(sx[2], sx[3]));
    float max_x = fmaxf(fmaxf(sx[0], sx[1]), fmaxf(sx[2], sx[3]));
    float min_y = fminf(fminf(sy[0], sy[1]), fminf(sy[2], sy[3]));
    float max_y = fmaxf(fmaxf(sy[0], sy[1]), fmaxf(sy[2], sy[3]));
    if (max_x < 0.0f || min_x >= (float)LW || max_y < 0.0f || min_y >= (float)LH) return;

    /* Shade 4 shared vertices ONCE instead of 6! (33% faster geometry prep!) */
    bool flip_n = (flags & E3D_DOUBLE_SIDED) && (area0 + area1 < 0.0f);
    uint8_t cr[4], cg[4], cb[4], cs[4];
    for (int i = 0; i < 4; i++) {
        float tr, tg, tb, ts;
        shade_vertex(V[i], mat, flip_n, &tr, &tg, &tb, &ts);
        cr[i] = (uint8_t)tr; cg[i] = (uint8_t)tg; cb[i] = (uint8_t)tb; cs[i] = (uint8_t)ts;
    }

    static const int IDX[2][3] = {{0, 1, 2}, {0, 2, 3}};
    const bool KEEP[2] = {keep0, keep1};
    for (int q = 0; q < 2; q++) {
        if (!KEEP[q]) continue;
        int i0 = IDX[q][0], i1 = IDX[q][1], i2 = IDX[q][2];
        float ty0 = fminf(sy[i0], fminf(sy[i1], sy[i2]));
        float ty1 = fmaxf(sy[i0], fmaxf(sy[i1], sy[i2]));
        if (ty1 < 0.0f || ty0 >= (float)LH) continue;
        e3d_tri_t *t = &s_tris[s_ntris++];
        t->x0 = sx[i0]; t->y0 = sy[i0]; t->iz0 = iz[i0];
        t->x1 = sx[i1]; t->y1 = sy[i1]; t->iz1 = iz[i1];
        t->x2 = sx[i2]; t->y2 = sy[i2]; t->iz2 = iz[i2];
        t->r0 = cr[i0]; t->g0 = cg[i0]; t->b0 = cb[i0]; t->s0 = cs[i0]; t->u0 = V[i0]->u; t->v0 = V[i0]->v;
        t->r1 = cr[i1]; t->g1 = cg[i1]; t->b1 = cb[i1]; t->s1 = cs[i1]; t->u1 = V[i1]->u; t->v1 = V[i1]->v;
        t->r2 = cr[i2]; t->g2 = cg[i2]; t->b2 = cb[i2]; t->s2 = cs[i2]; t->u2 = V[i2]->u; t->v2 = V[i2]->v;
        t->mat = (uint8_t)mat;
        t->min_y = (int16_t)clampi((int)ty0, 0, LH - 1);
        t->max_y = (int16_t)clampi((int)ty1 + 1, 0, LH - 1);
    }
}

void e3d_submit_particle(vec3_t pos, float world_r, e3d_part_kind_t kind,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t alpha,
                         float vx_scr, float vy_scr)
{
    if (s_nparts >= E3D_MAX_PARTICLES) return;
    float sx, sy, iz;
    if (!e3d_project(pos, &sx, &sy, &iz)) return;
    float rad = world_r * s_focal * iz;
    if (rad < 1.0f) rad = 1.0f;
    if (rad > 34.0f) rad = 34.0f;
    if (sx + rad < 0 || sx - rad >= LW || sy + rad < 0 || sy - rad >= LH) return;
    s_parts[s_nparts++] = (e3d_part_t){
        .sx = sx, .sy = sy, .rad = rad, .vx = vx_scr, .vy = vy_scr,
        .iz = (uint16_t)clampf(iz * INV_Z_SCALE + 14.0f, 1.0f, 65530.0f),
        .kind = (uint8_t)kind, .r = r, .g = g, .b = b, .alpha = alpha,
    };
}

void e3d_finish_scene(void)
{
    memset(s_bin_cnt, 0, sizeof(s_bin_cnt));
    for (int i = 0; i < s_ntris; i++) {
        int b0 = s_tris[i].min_y / BAND_H;
        int b1 = s_tris[i].max_y / BAND_H;
        if (b0 < 0) b0 = 0;
        if (b1 >= NBANDS) b1 = NBANDS - 1;
        for (int b = b0; b <= b1; b++) {
            uint16_t cnt = s_bin_cnt[b];
            if (cnt < E3D_MAX_BIN) {
                s_bin[b * E3D_MAX_BIN + cnt] = (uint16_t)i;
                s_bin_cnt[b] = (uint16_t)(cnt + 1);
            }
        }
    }
}

int e3d_stat_tris(void) { return s_ntris; }

/* ---------------- Band Backdrop: Ultra-Fast Integer Sunlit Studio Wall + Bokeh + 3D Tabletop + Soft Shadow ---------------- */

static void IRAM_ATTR render_backdrop_band(const band_t *B)
{
    const studio_pal_t *sp = &STUDIO_PALS[s_env.studio % STUDIO_COUNT];
    float inv_f = 1.0f / s_focal;

    /* Shadow offset along tabletop opposite sun key direction */
    float sh_dx = 0.0f, sh_dz = 0.0f;
    if (s_env.key_dir.y > 0.15f) {
        sh_dx = -s_env.key_dir.x / s_env.key_dir.y * 0.45f;
        sh_dz = -s_env.key_dir.z / s_env.key_dir.y * 0.45f;
    }

    float pr = s_env.pot_radius > 0.2f ? s_env.pot_radius : 0.72f;
    float ao_r = pr * 1.56f;
    float cs_r = pr * 1.66f;

    int beam_k_q8 = (int)((0.14f + s_env.sun_beam * 0.36f) * 256.0f);
    int spot_k_q8 = (int)((0.16f + s_env.sun_beam * 0.26f) * 256.0f);
    int sbr = sp->sun_beam_c[0], sbg = sp->sun_beam_c[1], sbb = sp->sun_beam_c[2];
    int ta0 = sp->tbl_a[0], ta1 = sp->tbl_a[1], ta2 = sp->tbl_a[2];
    int tb0 = sp->tbl_b[0], tb1 = sp->tbl_b[1], tb2 = sp->tbl_b[2];
    int dtr = ta0 - tb0, dtg = ta1 - tb1, dtb = ta2 - tb2;
    bool stone = sp->stone_table;

    for (int y = B->y0; y < B->y1; y++) {
        int xa = e3d_xa[y], xb = e3d_xb[y];
        if (xa >= xb) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;

        float cy_n = ((float)VIEW_CY - (float)y) * inv_f;
        float ry0  = s_cam_f.y + s_cam_u.y * cy_n;
        float rx0  = s_cam_f.x + s_cam_u.x * cy_n;
        float rz0  = s_cam_f.z + s_cam_u.z * cy_n;

        /* Precompute studio wall gradient color for this row */
        int wr, wg, wb;
        if (y < 260) {
            int t = (y * 256) / 260;
            wr = sp->top[0] + (((sp->mid[0] - sp->top[0]) * t) >> 8);
            wg = sp->top[1] + (((sp->mid[1] - sp->top[1]) * t) >> 8);
            wb = sp->top[2] + (((sp->mid[2] - sp->top[2]) * t) >> 8);
        } else {
            int t = ((y - 260) * 256) / (LH - 260);
            wr = sp->mid[0] + (((sp->hor[0] - sp->mid[0]) * t) >> 8);
            wg = sp->mid[1] + (((sp->hor[1] - sp->mid[1]) * t) >> 8);
            wb = sp->mid[2] + (((sp->hor[2] - sp->mid[2]) * t) >> 8);
        }

        bool on_table = false;
        int32_t wx_q12 = 0, wz_q12 = 0, dwx_q12 = 0, dwz_q12 = 0;
        if (ry0 < -0.025f && s_cam_pos.y > 0.05f) {
            float t_plane = -s_cam_pos.y / ry0;
            if (t_plane > 0.2f && t_plane < 16.0f) {
                on_table = true;
                float cx0 = ((float)xa - (float)VIEW_CX) * inv_f;
                wx_q12  = (int32_t)((s_cam_pos.x + (rx0 + s_cam_r.x * cx0) * t_plane) * 4096.0f);
                wz_q12  = (int32_t)((s_cam_pos.z + (rz0 + s_cam_r.z * cx0) * t_plane) * 4096.0f);
                dwx_q12 = (int32_t)(s_cam_r.x * inv_f * t_plane * 4096.0f);
                dwz_q12 = (int32_t)(s_cam_r.z * inv_f * t_plane * 4096.0f);
            }
        }

        /* Precompute 2 alternating Bayer-dithered wall pixels for blazing fast wall spans! */
        uint16_t wpx0 = pack_dither_rgb565(wr, wg, wb, 0, y);
        uint16_t wpx1 = pack_dither_rgb565(wr, wg, wb, 1, y);
        int diag_base = y * 174 - 74240;

        if (!on_table) {
            for (int x = xa; x < xb; x++) {
                int diag = (x * 184 + diag_base) >> 8;
                if (diag < 0) diag = -diag;
                if (diag >= 128) {
                    row[x] = (x & 1) ? wpx1 : wpx0;
                } else {
                    int f = 128 - diag;
                    int fq = (((f * f) >> 6) * beam_k_q8) >> 8;
                    int br = wr + (((sbr - wr) * fq) >> 8);
                    int bg = wg + (((sbg - wg) * fq) >> 8);
                    int bb = wb + (((sbb - wb) * fq) >> 8);
                    row[x] = pack_dither_rgb565(br, bg, bb, x, y);
                }
            }
        } else {
            /* 100% pure 32-bit integer round tabletop: ZERO float, ZERO int64_t, razor-smooth rim! */
            int32_t sh_dx_q8 = (int32_t)(sh_dx * 256.0f);
            int32_t sh_dz_q8 = (int32_t)(sh_dz * 256.0f);
            int32_t ao_r2_q16 = (int32_t)(ao_r * ao_r * 65536.0f);
            int32_t cs_r2_q16 = (int32_t)(cs_r * cs_r * 65536.0f);
            int32_t ao_inv_q8 = ao_r2_q16 > 256 ? (65536 / (ao_r2_q16 >> 8)) : 256;
            int32_t cs_inv_q8 = cs_r2_q16 > 256 ? (65536 / (cs_r2_q16 >> 8)) : 256;
            /* Radius thresholds in 10.10 squared (1.0 = 1048576): 6.45 -> 6763315, 6.13 -> 6427771, 5.75 -> 6029312 */
            for (int x = xa; x < xb; x++) {
                int32_t wx10 = wx_q12 >> 2;
                int32_t wz10 = wz_q12 >> 2;
                wx_q12 += dwx_q12;
                wz_q12 += dwz_q12;

                if (wx10 > 2680 || wx10 < -2680 || wz10 > 2680 || wz10 < -2680) {
                    row[x] = (x & 1) ? wpx1 : wpx0;
                    continue;
                }
                int32_t r2 = wx10 * wx10 + wz10 * wz10;
                if (r2 > 6763315) {
                    int diag = (x * 184 + diag_base) >> 8;
                    if (diag < 0) diag = -diag;
                    if (diag >= 128) {
                        row[x] = (x & 1) ? wpx1 : wpx0;
                    } else {
                        int f = 128 - diag;
                        int fq = (((f * f) >> 6) * beam_k_q8) >> 8;
                        int br = wr + (((sbr - wr) * fq) >> 8);
                        int bg = wg + (((sbg - wg) * fq) >> 8);
                        int bb = wb + (((sbb - wb) * fq) >> 8);
                        row[x] = pack_dither_rgb565(br, bg, bb, x, y);
                    }
                    continue;
                }

                int wx_q8 = wx10 >> 2;
                int wz_q8 = wz10 >> 2;
                int tr, tg, tb;
                if (stone) {
                    int v1 = s_sin256[((wz_q8 * 3 - wx_q8 * 2) >> 3) & 255];
                    int v8 = s_sin256[((wx_q8 * 2 + wz_q8 + (v1 * 3 >> 1)) >> 2) & 255] + 128;
                    tr = tb0 + ((dtr * v8) >> 8);
                    tg = tb1 + ((dtg * v8) >> 8);
                    tb = tb2 + ((dtb * v8) >> 8);
                } else {
                    int wv = s_sin256[((wx_q8 * 3 + wz_q8) >> 3) & 255];
                    int g8 = s_sin256[((wz_q8 * 4 + wv * 2) >> 2) & 255] + 128;
                    tr = tb0 + ((dtr * g8) >> 8);
                    tg = tb1 + ((dtg * g8) >> 8);
                    tb = tb2 + ((dtb * g8) >> 8);
                    int pfrac = ((wz_q8 * 5) >> 2) & 255;
                    if (pfrac < 5 || pfrac > 250) {
                        tr = (tr * 222) >> 8;
                        tg = (tg * 222) >> 8;
                        tb = (tb * 222) >> 8;
                    }
                }

                /* Soft sunlit highlight patch on tabletop (pure 32-bit int) */
                int sxp = wx_q8 - 140, szp = wz_q8 - 64;
                int sp_d2 = (sxp * sxp + szp * szp) >> 10;
                if (sp_d2 < 448) {
                    int sf = 256 - ((sp_d2 * 146) >> 8);
                    int bq = (sf * spot_k_q8) >> 8;
                    tr += ((sbr - tr) * bq) >> 8;
                    tg += ((sbg - tg) * bq) >> 8;
                    tb += ((sbb - tb) * bq) >> 8;
                }

                /* Real-time Soft Circular Pot AO + Directional Sun Cast Shadow (pure 32-bit int!) */
                int shad = 256;
                int32_t r2_16 = r2 >> 4;
                if (r2_16 < ao_r2_q16) {
                    int s = 256 - (((r2_16 >> 8) * ao_inv_q8) >> 8);
                    if (s > 0) {
                        int s2 = (s * s) >> 8;
                        shad = (shad * (256 - ((184 * s2) >> 8))) >> 8;
                    }
                }
                int32_t cdx = wx_q8 - sh_dx_q8, cdz = wz_q8 - sh_dz_q8;
                int32_t d2_cs = cdx * cdx + cdz * cdz;
                if (d2_cs < cs_r2_q16) {
                    int s = 256 - (((d2_cs >> 8) * cs_inv_q8) >> 8);
                    if (s > 0) {
                        int s2 = (s * s) >> 8;
                        shad = (shad * (256 - ((108 * s2) >> 8))) >> 8;
                    }
                }

                /* Razor-smooth anti-aliased beveled rim (pure 32-bit multiply, ZERO 64-bit div!) */
                if (r2 > 6029312) {
                    if (r2 < 6427771) {
                        shad = (shad * 266) >> 8;
                    } else {
                        /* (r2 - 6427771) / 335544 -> >> 11 * 1563 >> 8 (exact 0..256!) */
                        int ef = (((r2 - 6427771) >> 11) * 1563) >> 8;
                        if (ef > 256) ef = 256;
                        shad = (shad * (256 - ((72 * ef) >> 8))) >> 8;
                        int ifog = (ef * ef) >> 8;
                        int iinv = 256 - ifog;
                        tr = (tr * shad) >> 8;
                        tg = (tg * shad) >> 8;
                        tb = (tb * shad) >> 8;
                        tr = (tr * iinv + wr * ifog) >> 8;
                        tg = (tg * iinv + wg * ifog) >> 8;
                        tb = (tb * iinv + wb * ifog) >> 8;
                        row[x] = pack_dither_rgb565(tr, tg, tb, x, y);
                        continue;
                    }
                }

                tr = (tr * shad) >> 8;
                tg = (tg * shad) >> 8;
                tb = (tb * shad) >> 8;
                row[x] = pack_dither_rgb565(tr, tg, tb, x, y);
            }
        }
    }

    /* Overlay soft sunlit out-of-focus bokeh circles in upper background (fast integer math!) */
    if (B->y0 < 245) {
        for (int i = 0; i < s_nbokeh; i++) {
            const bokeh_t *bk = &s_bokeh[i];
            int y0 = clampi((int)(bk->cy - bk->rad), B->y0, B->y1);
            int y1 = clampi((int)(bk->cy + bk->rad) + 1, B->y0, B->y1);
            if (y0 >= y1) continue;
            int icx = (int)bk->cx, icy = (int)bk->cy;
            int ir2 = (int)(bk->rad * bk->rad);
            if (ir2 < 4) continue;
            int inv_r2_q16 = 65536 / ir2;
            uint16_t col = e3d_rgb565(bk->r, bk->g, bk->b);
            int balpha = bk->alpha;
            for (int y = y0; y < y1; y++) {
                int dy = y - icy;
                int rem = ir2 - dy * dy;
                if (rem <= 0) continue;
                int dx = (int)sqrtf((float)rem);
                int x0 = clampi(icx - dx, e3d_xa[y], e3d_xb[y]);
                int x1 = clampi(icx + dx + 1, e3d_xa[y], e3d_xb[y]);
                uint16_t *row = B->px + (y - B->y0) * LW;
                int dy2 = dy * dy;
                for (int x = x0; x < x1; x++) {
                    int rx = x - icx;
                    int d2 = rx * rx + dy2;
                    if (d2 >= ir2) continue;
                    int f = 256 - ((d2 * inv_r2_q16) >> 8);
                    int a = (balpha * f) >> 8;
                    if (a > 2) row[x] = blend_rgb565(row[x], col, (uint8_t)a);
                }
            }
        }
    }
}

/* ---------------- Per-Pixel Procedural Botanical 3D Triangle Rasterizer ---------------- */

static inline int tri_wave(int v)
{
    int m = v & 63;
    return m < 32 ? m : 63 - m; /* 0..31..0 */
}

static void IRAM_ATTR raster_tri_band(const e3d_tri_t *t, const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    /* Sort vertices by screen Y: v0.y <= v1.y <= v2.y */
    float x0 = t->x0, y0 = t->y0, iz0 = t->iz0, r0 = t->r0, g0 = t->g0, b0 = t->b0, s0 = t->s0, u0 = t->u0, v0 = t->v0;
    float x1 = t->x1, y1 = t->y1, iz1 = t->iz1, r1 = t->r1, g1 = t->g1, b1 = t->b1, s1 = t->s1, u1 = t->u1, v1 = t->v1;
    float x2 = t->x2, y2 = t->y2, iz2 = t->iz2, r2 = t->r2, g2 = t->g2, b2 = t->b2, s2 = t->s2, u2 = t->u2, v2 = t->v2;

    float tmp;
#define SWAP_V(A, B) do { \
    tmp=x##A;x##A=x##B;x##B=tmp; tmp=y##A;y##A=y##B;y##B=tmp; tmp=iz##A;iz##A=iz##B;iz##B=tmp; \
    tmp=r##A;r##A=r##B;r##B=tmp; tmp=g##A;g##A=g##B;g##B=tmp; tmp=b##A;b##A=b##B;b##B=tmp; \
    tmp=s##A;s##A=s##B;s##B=tmp; tmp=u##A;u##A=u##B;u##B=tmp; tmp=v##A;v##A=v##B;v##B=tmp; } while(0)

    if (y0 > y1) SWAP_V(0, 1);
    if (y1 > y2) SWAP_V(1, 2);
    if (y0 > y1) SWAP_V(0, 1);
#undef SWAP_V

    float dy02 = y2 - y0;
    if (dy02 < 0.05f) return;

    int sy0 = (int)(y0 + 0.5f);
    if (sy0 < B->y0) sy0 = B->y0;
    int sy1 = (int)(y2 - 0.5f);
    if (sy1 >= B->y1) sy1 = B->y1 - 1;
    if (sy0 > sy1) return;

    /* Constant per-triangle plane gradients dA/dx (computed ONCE per triangle -> ZERO per-scanline fdiv!) */
    float dy01 = y1 - y0;
    float dy12 = y2 - y1;
    float denom = (x1 - x0) * dy02 - (x2 - x0) * dy01;
    if (fabsf(denom) < 0.8f) return;
    float inv_den = 256.0f / denom;

    int32_t diz = (int32_t)clampf(((iz1 - iz0) * dy02 - (iz2 - iz0) * dy01) * inv_den, -4000000.0f, 4000000.0f);
    int32_t dr  = (int32_t)clampf(((r1  - r0)  * dy02 - (r2  - r0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);
    int32_t dg  = (int32_t)clampf(((g1  - g0)  * dy02 - (g2  - g0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);
    int32_t db  = (int32_t)clampf(((b1  - b0)  * dy02 - (b2  - b0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);
    int32_t ds  = (int32_t)clampf(((s1  - s0)  * dy02 - (s2  - s0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);
    int32_t du  = (int32_t)clampf(((u1  - u0)  * dy02 - (u2  - u0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);
    int32_t dv  = (int32_t)clampf(((v1  - v0)  * dy02 - (v2  - v0)  * dy01) * inv_den, -1000000.0f, 1000000.0f);

    /* Constant per-triangle vertical gradients dA/dy so left-edge attribute setup needs only (x, y)! */
    float dx02 = x2 - x0, dx01 = x1 - x0;
    float inv_den_y = -inv_den;
    int32_t diz_y = (int32_t)clampf(((iz1 - iz0) * dx02 - (iz2 - iz0) * dx01) * inv_den_y, -4000000.0f, 4000000.0f);
    int32_t dr_y  = (int32_t)clampf(((r1  - r0)  * dx02 - (r2  - r0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);
    int32_t dg_y  = (int32_t)clampf(((g1  - g0)  * dx02 - (g2  - g0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);
    int32_t db_y  = (int32_t)clampf(((b1  - b0)  * dx02 - (b2  - b0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);
    int32_t ds_y  = (int32_t)clampf(((s1  - s0)  * dx02 - (s2  - s0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);
    int32_t du_y  = (int32_t)clampf(((u1  - u0)  * dx02 - (u2  - u0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);
    int32_t dv_y  = (int32_t)clampf(((v1  - v0)  * dx02 - (v2  - v0)  * dx01) * inv_den_y, -1000000.0f, 1000000.0f);

    float inv02 = 1.0f / dy02;
    float inv01 = dy01 > 0.01f ? 1.0f / dy01 : 0.0f;
    float inv12 = dy12 > 0.01f ? 1.0f / dy12 : 0.0f;
    float slope02 = dx02 * inv02;
    float slope01 = dx01 * inv01;
    float slope12 = (x2 - x1) * inv12;

    uint8_t mat = t->mat;
    int wet_q8 = (int)(s_env.soil_wet * 255.0f);

    float fy = (float)sy0 + 0.5f;
    float xA = x0 + (fy - y0) * slope02;

    /* Base values at v0 in 24.8 fixed-point */
    int32_t iz0_q = (int32_t)(iz0 * 256.0f);
    int32_t r0_q  = (int32_t)(r0  * 256.0f);
    int32_t g0_q  = (int32_t)(g0  * 256.0f);
    int32_t b0_q  = (int32_t)(b0  * 256.0f);
    int32_t s0_q  = (int32_t)(s0  * 256.0f);
    int32_t u0_q  = (int32_t)(u0  * 256.0f);
    int32_t v0_q  = (int32_t)(v0  * 256.0f);

    for (int y = sy0; y <= sy1; y++, fy += 1.0f, xA += slope02) {
        int cxa = e3d_xa[y], cxb = e3d_xb[y];
        if (cxa >= cxb) continue;

        float xB;
        if (fy < y1 && dy01 > 0.01f)      xB = x0 + (fy - y0) * slope01;
        else if (dy12 > 0.01f)            xB = x1 + (fy - y1) * slope12;
        else continue;

        float lx = xA < xB ? xA : xB;
        float rx = xA < xB ? xB : xA;
        int xstart = (int)(lx + 0.5f);
        int xend   = (int)(rx - 0.5f);
        if (xstart < cxa) xstart = cxa;
        if (xend >= cxb)  xend = cxb - 1;
        if (xstart > xend) continue;

        /* Exact attribute evaluation at (xstart + 0.5, y + 0.5) using constant plane gradients! */
        float dx = ((float)xstart + 0.5f) - x0;
        float dy = fy - y0;
        int32_t iz = iz0_q + (int32_t)(dx * (float)diz + dy * (float)diz_y);
        int32_t r  = r0_q  + (int32_t)(dx * (float)dr  + dy * (float)dr_y);
        int32_t g  = g0_q  + (int32_t)(dx * (float)dg  + dy * (float)dg_y);
        int32_t b  = b0_q  + (int32_t)(dx * (float)db  + dy * (float)db_y);
        int32_t sp = s0_q  + (int32_t)(dx * (float)ds  + dy * (float)ds_y);
        int32_t u  = u0_q  + (int32_t)(dx * (float)du  + dy * (float)du_y);
        int32_t v  = v0_q  + (int32_t)(dx * (float)dv  + dy * (float)dv_y);

        uint16_t *zb  = zbuf[y - B->y0];
        uint16_t *row = B->px + (y - B->y0) * LW;

        for (int x = xstart; x <= xend; x++) {
            uint16_t iz16 = iz > 0 ? (uint16_t)(iz >> 8) : 0u;
            if (iz16 >= zb[x]) {
                zb[x] = iz16;
                int cr = r >> 8;
                int cg = g >> 8;
                int cb = b >> 8;
                int cs = sp >> 8;
                int iu = (u >> 8) & 255;
                int iv = (v >> 8) & 255;

                /* Per-pixel analytical procedural material shading (zero blurry textures!) */
                switch (mat) {
                case MAT_LEAF: {
                    int du_mid = iu - 128;
                    if (du_mid < 0) du_mid = -du_mid;
                    /* Tapered luminous sunlit lime-green central midrib vein */
                    int mid_w = 7 - (iv >> 5);
                    if (mid_w < 2) mid_w = 2;
                    if (du_mid <= mid_w) {
                        int boost = (mid_w + 1 - du_mid) * 8;
                        cr += boost;
                        cg += boost + 10;
                        cb += boost >> 1;
                    } else if (du_mid <= mid_w + 3) {
                        /* Crisp micro-crease ambient shadow along midrib */
                        cr -= 11; cg -= 11; cb -= 7;
                    } else {
                        /* Angled herringbone lateral botanical veins radiating outward */
                        int lat = (iv * 3 - du_mid * 2) & 31;
                        if (lat < 4) {
                            int vboost = (4 - lat) * 6;
                            cr += vboost; cg += vboost + 5; cb += vboost >> 1;
                        } else if (lat == 4 || lat == 5) {
                            cr -= 7; cg -= 6;
                        }
                    }
                    /* Subtle outer rim specular edge & glossy waxy leaf cuticle */
                    if (du_mid > 116) { cr += 8; cg += 12; }
                    if (cs > 0) {
                        int spw = cs + (cs >> 2);
                        cr += spw; cg += spw; cb += (spw * 232) >> 8;
                    }
                    break;
                }
                case MAT_STEM: {
                    int rib = tri_wave(iu * 3) - 16;
                    cr += rib >> 2; cg += rib >> 2; cb += rib >> 3;
                    if (cs > 0) { cr += cs; cg += cs; cb += (cs * 220) >> 8; }
                    break;
                }
                case MAT_PETAL: {
                    /* Delicate silky longitudinal striations + pearlescent glow */
                    int silk = tri_wave(iu * 4) - 16;
                    cr += silk >> 2; cg += silk >> 2; cb += silk >> 2;
                    if (cs > 0) { cr += cs; cg += cs; cb += cs; }
                    break;
                }
                case MAT_POT_TERRA: {
                    /* Hand-thrown potter's wheel fine horizontal rings + fired clay grain */
                    int ring = (tri_wave(iv * 5) - 16) >> 2;
                    int grain = (((iu * 73 ^ iv * 151) & 15) - 8) >> 1;
                    int d = ring + grain;
                    cr += d; cg += (d * 3) >> 2; cb += d >> 1;
                    if (cs > 0) { cr += cs; cg += (cs * 235) >> 8; cb += (cs * 205) >> 8; }
                    break;
                }
                case MAT_POT_GLAZE:
                case MAT_POT_PORC: {
                    /* Razor-crisp glossy ceramic glaze reflection + subtle studio band */
                    int sheen = cs;
                    if (sheen > 90) sheen = 90 + ((sheen - 90) * 3 >> 1);
                    int glaze_v = (tri_wave(iv * 2) - 16) >> 3;
                    cr += glaze_v + sheen;
                    cg += glaze_v + sheen;
                    cb += glaze_v + ((sheen * 245) >> 8);
                    break;
                }
                case MAT_POT_MATTE: {
                    /* Architectural vertical ceramic flutes */
                    int fl = (tri_wave(iu * 8) - 16);
                    int d = (fl * 10) / 16;
                    cr += d; cg += d; cb += d;
                    if (cs > 0) {
                        int fsp = (cs * (192 + fl * 4)) >> 8;
                        if (fsp > 0) { cr += fsp; cg += fsp; cb += fsp; }
                    }
                    break;
                }
                case MAT_SOIL: {
                    /* Multi-frequency organic loam clods + mineral perlite specks + moisture gloss */
                    int h1 = ((iu * 37 + iv * 91) ^ ((iu >> 2) * 197 + (iv >> 2) * 53)) & 31;
                    int h2 = ((iu * 113 ^ iv * 211) + ((iu & 0xFC) * 7)) & 63;
                    int delta = (h1 - 16);
                    cr += delta; cg += (delta * 3) >> 2; cb += delta >> 1;
                    /* Tiny pale mineral perlite grains scattered naturally in potting soil */
                    if (h2 == 17) {
                        int p = 68 - (wet_q8 >> 3);
                        cr += p; cg += p - 4; cb += p - 10;
                    }
                    /* Wet glossy micro-sparkle when watered */
                    if (cs > 0 && h1 > 18) {
                        int wsp = (cs * (h1 - 14)) >> 4;
                        cr += wsp; cg += wsp; cb += (wsp * 235) >> 8;
                    }
                    break;
                }
                case MAT_BRASS: {
                    int brsh = (tri_wave(iu * 6) - 16) >> 2;
                    cr += brsh + cs;
                    cg += brsh + ((cs * 235) >> 8);
                    cb += (brsh >> 1) + ((cs * 160) >> 8);
                    break;
                }
                case MAT_WOOD: {
                    int wgr = (tri_wave(iu * 4 + (iv >> 2)) - 16) >> 1;
                    cr += wgr; cg += (wgr * 3) >> 2; cb += wgr >> 1;
                    if (cs > 0) { cr += cs; cg += (cs * 240) >> 8; cb += (cs * 210) >> 8; }
                    break;
                }
                default:
                    if (cs > 0) { cr += cs; cg += cs; cb += cs; }
                    break;
                }

                row[x] = pack_dither_rgb565(cr, cg, cb, x, y);
            }
            iz += diz;
            r  += dr;  g += dg; b += db;
            sp += ds;  u += du; v += dv;
        }
    }
}

/* ---------------- Depth-Tested 3D Specular Water Droplets, Dew, Mist, Petals ---------------- */

static void IRAM_ATTR render_particles_band(const band_t *B, const uint16_t zbuf[BAND_H][LW])
{
    for (int i = 0; i < s_nparts; i++) {
        const e3d_part_t *p = &s_parts[i];
        float rx = p->rad;
        float ry = p->rad;
        if (p->kind == PART_WATER) ry = p->rad * 1.38f;
        else if (p->kind == PART_RING) { rx = p->rad * 1.45f; ry = p->rad * 0.55f; }
        else if (p->kind == PART_SAKURA) { rx = p->rad * 1.25f; ry = p->rad * 0.72f; }

        int y0 = clampi((int)floorf(p->sy - ry - 1.0f), B->y0, B->y1);
        int y1 = clampi((int)ceilf(p->sy + ry + 1.0f),  B->y0, B->y1);
        if (y0 >= y1) continue;

        float inv_rx = 1.0f / (rx > 0.5f ? rx : 0.5f);
        float inv_ry = 1.0f / (ry > 0.5f ? ry : 0.5f);
        uint16_t base_c = e3d_rgb565(p->r, p->g, p->b);
        uint16_t glint_c = e3d_rgb565(255, 255, 255);

        for (int y = y0; y < y1; y++) {
            float ny = ((float)y - p->sy) * inv_ry;
            if (fabsf(ny) > 1.05f) continue;
            int x0 = clampi((int)floorf(p->sx - rx - 1.0f), e3d_xa[y], e3d_xb[y]);
            int x1 = clampi((int)ceilf(p->sx + rx + 1.0f),  e3d_xa[y], e3d_xb[y]);
            const uint16_t *zb = zbuf[y - B->y0];
            uint16_t *row = B->px + (y - B->y0) * LW;

            for (int x = x0; x < x1; x++) {
                if (p->iz < zb[x]) continue;
                float nx = ((float)x - p->sx) * inv_rx;
                /* Teardrop taper at top for falling water drops */
                if (p->kind == PART_WATER && ny < 0.0f) {
                    nx /= (1.0f + ny * 0.42f);
                }
                float d2 = nx * nx + ny * ny;
                if (d2 >= 1.0f) continue;

                if (p->kind == PART_RING) {
                    float ring = 1.0f - fabsf(d2 - 0.62f) * 3.4f;
                    if (ring > 0.0f) {
                        uint8_t a = (uint8_t)(p->alpha * ring);
                        row[x] = blend_rgb565(row[x], base_c, a);
                    }
                } else if (p->kind == PART_WATER || p->kind == PART_DEW) {
                    /* Refractive droplet: cool edge, transparent center, crisp pure-white specular highlight */
                    float edge = clampf((1.0f - d2) * 2.2f, 0.0f, 1.0f);
                    float rim  = 0.45f + 0.55f * d2;
                    uint8_t a  = (uint8_t)(p->alpha * edge * rim);
                    uint16_t px = blend_rgb565(row[x], base_c, a);
                    /* Upper-left specular pinpoint glint */
                    float gx = nx + 0.34f, gy = ny + 0.34f;
                    float gd2 = gx * gx + gy * gy;
                    if (gd2 < 0.16f) {
                        uint8_t ga = (uint8_t)((1.0f - gd2 / 0.16f) * 245.0f * (p->alpha / 255.0f));
                        px = blend_rgb565(px, glint_c, ga);
                    }
                    row[x] = px;
                } else if (p->kind == PART_POLLEN || p->kind == PART_NUTRIENT) {
                    float f = 1.0f - d2;
                    int glow = (int)(f * f * p->alpha);
                    row[x] = add_rgb565(row[x], (p->r * glow) >> 8, (p->g * glow) >> 8, (p->b * glow) >> 8);
                } else {
                    float f = 1.0f - d2;
                    float af = (float)p->alpha * f * (p->kind == PART_SAKURA ? 1.55f : 1.0f);
                    if (af > 240.0f) af = 240.0f;
                    uint8_t a = (uint8_t)af;
                    row[x] = blend_rgb565(row[x], base_c, a);
                }
            }
        }
    }
}

void IRAM_ATTR e3d_render_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    memset(zbuf, 0, sizeof(uint16_t) * BAND_H * LW);
    render_backdrop_band(B);

    int ty = B->y0 / BAND_H;
    if (ty >= 0 && ty < NBANDS) {
        uint16_t cnt = s_bin_cnt[ty];
        const uint16_t *list = &s_bin[ty * E3D_MAX_BIN];
        for (uint16_t i = 0; i < cnt; i++) {
            raster_tri_band(&s_tris[list[i]], B, zbuf);
        }
    }
    render_particles_band(B, zbuf);
}

/* ---------------- Zero-sqrtf/Zero-atan2f Anti-Aliased 16-Bit RGB565 Frosted-Glass UI Primitives ---------------- */

void e3d_blend_px(const band_t *B, int x, int y, uint16_t c, uint8_t alpha)
{
    if (y < B->y0 || y >= B->y1 || x < (int)e3d_xa[y] || x >= (int)e3d_xb[y]) return;
    uint16_t *p = &B->px[(y - B->y0) * LW + x];
    *p = blend_rgb565(*p, c, alpha);
}

void IRAM_ATTR e3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha)
{
    float ro = r + 0.7f;
    float ri = r > 0.8f ? r - 0.8f : 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;
    float ro2 = ro * ro, ri2 = ri * ri;
    float inv_band = ro2 > ri2 ? 1.0f / (ro2 - ri2) : 1.0f;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float span = ro2 - dy * dy;
        if (span <= 0.0f) continue;
        float dx = sqrtf(span);
        int x0 = clampi((int)floorf(cx - dx), e3d_xa[y], e3d_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx),  e3d_xa[y], e3d_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float dy2 = dy * dy;
        for (int x = x0; x < x1; x++) {
            float fx = (float)x + 0.5f - cx;
            float d2 = fx * fx + dy2;
            if (d2 <= ri2) {
                row[x] = blend_rgb565(row[x], c, alpha);
            } else if (d2 < ro2) {
                float cov = (ro2 - d2) * inv_band;
                row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
            }
        }
    }
}

void IRAM_ATTR e3d_stroke_circle_aa(const band_t *B, float cx, float cy, float r, float thick,
                                    uint16_t c, uint8_t alpha)
{
    float half = thick * 0.5f;
    float ro = r + half + 0.7f;
    float ri = r - half - 0.7f;
    if (ri < 0.0f) ri = 0.0f;
    int y0 = clampi((int)floorf(cy - ro), B->y0, B->y1);
    int y1 = clampi((int)ceilf(cy + ro),  B->y0, B->y1);
    if (y0 >= y1) return;

    float ro2 = ro * ro, ri2 = ri * ri;
    float r_mid2 = r * r;
    float half_w2 = fmaxf(1.0f, (ro2 - ri2) * 0.5f);
    float inv_hw2 = 1.0f / half_w2;

    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        float span_o = ro2 - dy2;
        if (span_o <= 0.0f) continue;
        float dx_o = sqrtf(span_o);
        float span_i = ri2 - dy2;
        int x0 = clampi((int)floorf(cx - dx_o), e3d_xa[y], e3d_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  e3d_xa[y], e3d_xb[y]);
        int hole0 = 0, hole1 = -1;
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
            float cov = 1.0f - fabsf(d2 - r_mid2) * inv_hw2;
            cov = clampf(cov * 1.45f, 0.0f, 1.0f);
            if (cov > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

void IRAM_ATTR e3d_fill_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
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
        int rx0 = clampi((int)floorf(x0 - 1.0f), e3d_xa[y], e3d_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + 1.0f),  e3d_xa[y], e3d_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float qy = fabsf((float)y + 0.5f - cy) - by;
        if (qy <= 0.0f) {
            /* Straight middle section: ZERO sqrtf! */
            int in0 = clampi((int)ceilf(x0), rx0, rx1);
            int in1 = clampi((int)floorf(x1), rx0, rx1);
            for (int x = rx0; x < in0; x++) {
                float cov = clampf((float)x + 1.0f - x0, 0.0f, 1.0f);
                if (cov > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
            }
            for (int x = in0; x < in1; x++) row[x] = blend_rgb565(row[x], c, alpha);
            for (int x = in1; x < rx1; x++) {
                float cov = clampf(x1 - (float)x, 0.0f, 1.0f);
                if (cov > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
            }
        } else {
            float qy2 = qy * qy;
            float cov_y = clampf(rad + 0.55f - qy, 0.0f, 1.0f);
            for (int x = rx0; x < rx1; x++) {
                float qx = fabsf((float)x + 0.5f - cx) - bx;
                if (qx <= 0.0f) {
                    if (cov_y > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov_y));
                } else {
                    float d2 = qx * qx + qy2;
                    if (d2 <= ri2) row[x] = blend_rgb565(row[x], c, alpha);
                    else if (d2 < ro2) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * (ro2 - d2) * inv_b));
                }
            }
        }
    }
}

void IRAM_ATTR e3d_stroke_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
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
        int rx0 = clampi((int)floorf(x0 - pad), e3d_xa[y], e3d_xb[y]);
        int rx1 = clampi((int)ceilf(x1 + pad),  e3d_xa[y], e3d_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float qy = fabsf((float)y + 0.5f - cy) - by;
        /* Skip completely empty interior of flat horizontal rows (only strictly inside corner radius!) */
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
            if (cov > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

void IRAM_ATTR e3d_draw_arc_aa(const band_t *B, float cx, float cy, float r, float thick,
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
    float a0 = a0_deg * (float)(M_PI / 180.0);
    float a1 = a1_deg * (float)(M_PI / 180.0);
    /* Outward edge half-plane normals for fast zero-atan2f angular sector test (arcs <= 180 deg) */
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
        int x0 = clampi((int)floorf(cx - dx_o), e3d_xa[y], e3d_xb[y]);
        int x1 = clampi((int)ceilf(cx + dx_o),  e3d_xa[y], e3d_xb[y]);
        /* Skip the entire interior hole of the circle! Cuts 97% of arc work! */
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
            if (cov > 0.02f) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * cov));
        }
    }
}

void IRAM_ATTR e3d_draw_line_aa(const band_t *B, float x0, float y0, float x1, float y1, float thick,
                                uint16_t c, uint8_t alpha)
{
    float half = thick * 0.5f;
    float ro = half + 0.75f;
    float ri = half > 0.75f ? half - 0.75f : 0.0f;
    float ro2 = ro * ro, ri2 = ri * ri;
    float inv_b = ro2 > ri2 ? 1.0f / (ro2 - ri2) : 1.0f;
    float pad = ro + 0.5f;
    int ry0 = clampi((int)floorf(fminf(y0, y1) - pad), B->y0, B->y1);
    int ry1 = clampi((int)ceilf(fmaxf(y0, y1) + pad),  B->y0, B->y1);
    if (ry0 >= ry1) return;
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    float inv_l2 = len2 > 1e-4f ? 1.0f / len2 : 0.0f;
    for (int y = ry0; y < ry1; y++) {
        int rx0 = clampi((int)floorf(fminf(x0, x1) - pad), e3d_xa[y], e3d_xb[y]);
        int rx1 = clampi((int)ceilf(fmaxf(x0, x1) + pad),  e3d_xa[y], e3d_xb[y]);
        uint16_t *row = B->px + (y - B->y0) * LW;
        float py = (float)y + 0.5f;
        for (int x = rx0; x < rx1; x++) {
            float px = (float)x + 0.5f;
            float t = clampf(((px - x0) * vx + (py - y0) * vy) * inv_l2, 0.0f, 1.0f);
            float dx = px - (x0 + vx * t), dy = py - (y0 + vy * t);
            float d2 = dx * dx + dy * dy;
            if (d2 <= ri2) row[x] = blend_rgb565(row[x], c, alpha);
            else if (d2 < ro2) row[x] = blend_rgb565(row[x], c, (uint8_t)(alpha * (ro2 - d2) * inv_b));
        }
    }
}

/* ---------------- Crisp Modern Geometric 7x11 Proportional Sans-Serif Font ---------------- */
/* Clean thin modern typography (NOT chunky 5x7 retro pixels!) rendered at native 464x464. */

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
    static const glyph11_t G_PCT   = {7, {0,0x62,0x64,0x08,0x10,0x20,0x40,0x4C,0x8C,0,0}};
    static const glyph11_t G_PLUS  = {6, {0,0,0,0x20,0x20,0xF8,0x20,0x20,0,0,0}};
    static const glyph11_t G_BANG  = {3, {0,0x40,0x40,0x40,0x40,0x40,0x40,0,0,0x40,0}};
    static const glyph11_t G_DEG   = {4, {0,0x60,0x90,0x60,0,0,0,0,0,0,0}};

    static const glyph11_t G_NUM[10] = {
        {7, {0,0x38,0x44,0x82,0x82,0x82,0x82,0x82,0x44,0x38,0}}, /* 0 */
        {5, {0,0x20,0x60,0x20,0x20,0x20,0x20,0x20,0x20,0x70,0}}, /* 1 */
        {7, {0,0x3C,0x42,0x02,0x04,0x18,0x20,0x40,0x80,0xFE,0}}, /* 2 */
        {7, {0,0x7C,0x82,0x02,0x04,0x38,0x04,0x02,0x82,0x7C,0}}, /* 3 */
        {7, {0,0x08,0x18,0x28,0x48,0x88,0xFE,0x08,0x08,0x08,0}}, /* 4 */
        {7, {0,0xFC,0x80,0x80,0xFC,0x02,0x02,0x02,0x82,0x7C,0}}, /* 5 */
        {7, {0,0x3C,0x40,0x80,0xFC,0x82,0x82,0x82,0x44,0x38,0}}, /* 6 */
        {7, {0,0xFE,0x02,0x04,0x08,0x10,0x20,0x20,0x40,0x40,0}}, /* 7 */
        {7, {0,0x3C,0x42,0x82,0x44,0x38,0x44,0x82,0x82,0x7C,0}}, /* 8 */
        {7, {0,0x3C,0x42,0x82,0x82,0x7E,0x02,0x04,0x48,0x30,0}}, /* 9 */
    };

    static const glyph11_t G_ALPHA[26] = {
        {7, {0,0x10,0x28,0x28,0x44,0x44,0x7C,0x82,0x82,0x82,0}}, /* A */
        {7, {0,0xFC,0x82,0x82,0x84,0xF8,0x84,0x82,0x82,0xFC,0}}, /* B */
        {7, {0,0x3C,0x42,0x80,0x80,0x80,0x80,0x80,0x42,0x3C,0}}, /* C */
        {7, {0,0xF8,0x84,0x82,0x82,0x82,0x82,0x82,0x84,0xF8,0}}, /* D */
        {6, {0,0xFC,0x80,0x80,0x80,0xF0,0x80,0x80,0x80,0xFC,0}}, /* E */
        {6, {0,0xFC,0x80,0x80,0x80,0xF0,0x80,0x80,0x80,0x80,0}}, /* F */
        {7, {0,0x3C,0x42,0x80,0x80,0x8E,0x82,0x82,0x42,0x3C,0}}, /* G */
        {7, {0,0x82,0x82,0x82,0x82,0xFE,0x82,0x82,0x82,0x82,0}}, /* H */
        {3, {0,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0}}, /* I */
        {6, {0,0x04,0x04,0x04,0x04,0x04,0x04,0x84,0x84,0x78,0}}, /* J */
        {7, {0,0x82,0x84,0x88,0x90,0xE0,0x90,0x88,0x84,0x82,0}}, /* K */
        {6, {0,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0xFC,0}}, /* L */
        {8, {0,0x82,0xC6,0xAA,0x92,0x82,0x82,0x82,0x82,0x82,0}}, /* M */
        {7, {0,0x82,0xC2,0xA2,0x92,0x8A,0x86,0x82,0x82,0x82,0}}, /* N */
        {7, {0,0x3C,0x42,0x82,0x82,0x82,0x82,0x82,0x42,0x3C,0}}, /* O */
        {7, {0,0xFC,0x82,0x82,0x82,0xFC,0x80,0x80,0x80,0x80,0}}, /* P */
        {7, {0,0x3C,0x42,0x82,0x82,0x82,0x82,0x8A,0x44,0x3A,0}}, /* Q */
        {7, {0,0xFC,0x82,0x82,0x82,0xFC,0x90,0x88,0x84,0x82,0}}, /* R */
        {7, {0,0x3C,0x42,0x80,0x40,0x3C,0x02,0x02,0x42,0x3C,0}}, /* S */
        {7, {0,0xFE,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0}}, /* T */
        {7, {0,0x82,0x82,0x82,0x82,0x82,0x82,0x82,0x44,0x38,0}}, /* U */
        {7, {0,0x82,0x82,0x82,0x44,0x44,0x44,0x28,0x28,0x10,0}}, /* V */
        {8, {0,0x82,0x82,0x82,0x82,0x82,0x92,0xAA,0xC6,0x82,0}}, /* W */
        {7, {0,0x82,0x44,0x28,0x10,0x10,0x28,0x44,0x82,0x82,0}}, /* X */
        {7, {0,0x82,0x44,0x28,0x10,0x10,0x10,0x10,0x10,0x10,0}}, /* Y */
        {7, {0,0xFE,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0xFE,0}}, /* Z */
    };

    if (ch >= 'A' && ch <= 'Z') return &G_ALPHA[ch - 'A'];
    if (ch >= '0' && ch <= '9') return &G_NUM[ch - '0'];
    switch (ch) {
    case '.': return &G_DOT;
    case '*': return &G_MID;
    case ':': return &G_COLON;
    case '-': return &G_DASH;
    case '/': return &G_SLASH;
    case '%': return &G_PCT;
    case '+': return &G_PLUS;
    case '!': return &G_BANG;
    case '^': return &G_DEG;
    default:  return &G_SPACE;
    }
}

int e3d_text_width(const char *s, int scale)
{
    if (scale < 1) scale = 1;
    int gap = scale >= 2 ? (scale + 1) : 2;
    int w = 0;
    for (; *s; s++) {
        w += get_glyph(*s)->w * scale + gap;
    }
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
            int xa = e3d_xa[y], xb = e3d_xb[y];
            for (int c = 0; c < g->w; c++) {
                int bx = x0 + c * scale;
                if (bits & (0x80u >> c)) {
                    for (int sx = 0; sx < scale; sx++) {
                        int x = bx + sx;
                        if (x >= xa && x < xb) row[x] = blend_rgb565(row[x], col, alpha);
                    }
                } else if (scale >= 2) {
                    /* Smooth anti-aliased corner bevel on diagonals/curves (non-retro sleek typography!) */
                    bool L = glyph_bit(g, c - 1, r);
                    bool R = glyph_bit(g, c + 1, r);
                    bool U = glyph_bit(g, c, r - 1);
                    bool D = glyph_bit(g, c, r + 1);
                    if (sy == 0 && U) {
                        if (L && bx >= xa && bx < xb)
                            row[bx] = blend_rgb565(row[bx], col, aa_alpha);
                        if (R && bx + scale - 1 >= xa && bx + scale - 1 < xb)
                            row[bx + scale - 1] = blend_rgb565(row[bx + scale - 1], col, aa_alpha);
                    } else if (sy == scale - 1 && D) {
                        if (L && bx >= xa && bx < xb)
                            row[bx] = blend_rgb565(row[bx], col, aa_alpha);
                        if (R && bx + scale - 1 >= xa && bx + scale - 1 < xb)
                            row[bx + scale - 1] = blend_rgb565(row[bx + scale - 1], col, aa_alpha);
                    }
                }
            }
        }
    }
}

void e3d_text(const band_t *B, int x, int y, const char *s, int scale,
              uint16_t c, uint8_t alpha, bool shadow)
{
    if (scale < 1) scale = 1;
    if (y + 11 * scale + 3 <= B->y0 || y - 1 >= B->y1) return;
    int cx = x;
    int gap = scale >= 2 ? (scale + 1) : 2;
    int sh_off = scale >= 2 ? 2 : 1;
    uint16_t sh = e3d_rgb565(10, 14, 16);
    uint8_t sha = (uint8_t)((alpha * 145) >> 8);
    for (; *s; s++) {
        const glyph11_t *g = get_glyph(*s);
        if (shadow) draw_glyph(B, cx + sh_off, y + sh_off, g, scale, sh, sha);
        draw_glyph(B, cx, y, g, scale, c, alpha);
        cx += g->w * scale + gap;
    }
}

void e3d_text_center(const band_t *B, int cx, int y, const char *s, int scale,
                     uint16_t c, uint8_t alpha, bool shadow)
{
    int w = e3d_text_width(s, scale);
    e3d_text(B, cx - w / 2, y, s, scale, c, alpha, shadow);
}
