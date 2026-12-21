// Offline Swiss Horology PBR & CAD Asset Baker for POCKET WATCH (Native 464x464 ESP32-S3 Engine).
// Pure C11 + libm + host/png.c: compiles & runs in < 0.8 seconds!
// Generates:
//   - main/baked_matcaps.h  (7 path-traced 128x128 Horology Studio PBR MatCaps)
//   - main/baked_moondisc.h (128x128 Starry Cobalt-Enamel & Twin Chased 24K Gold Moons Disc)
//   - main/baked_meshes.h   (12 Articulated 3D Mechanical Pocket Watch Parts + Monte-Carlo Baked AO)
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../host/png.h"

#define PI_F 3.14159265358979323846f

typedef struct { float x, y, z; } v3_t;
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float smoothstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0 + 1e-8f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
static inline v3_t add3(v3_t a, v3_t b) { return (v3_t){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline v3_t sub3(v3_t a, v3_t b) { return (v3_t){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline v3_t mul3(v3_t a, float s) { return (v3_t){a.x * s, a.y * s, a.z * s}; }
static inline float dot3(v3_t a, v3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3_t cross3(v3_t a, v3_t b) {
    return (v3_t){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline float len3(v3_t v) { return sqrtf(dot3(v, v)); }
static inline v3_t norm3(v3_t v) {
    float l = len3(v);
    return l > 1e-8f ? mul3(v, 1.0f / l) : (v3_t){0, 0, 1};
}

static inline float aces_ch(float x) {
    if (x < 0.0f) x = 0.0f;
    float m = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    m = clampf(m, 0.0f, 1.0f);
    return powf(m, 1.0f / 2.2f);
}

static const float BAYER4[4][4] = {
    {-3.5f,  0.5f, -2.5f,  1.5f},
    { 2.5f, -1.5f,  3.5f, -0.5f},
    {-2.5f,  1.5f, -3.5f,  0.5f},
    { 3.5f, -0.5f,  2.5f, -1.5f},
};

static inline uint16_t pack_srgb_dither(float sr, float sg, float sb, int x, int y) {
    float d = BAYER4[y & 3][x & 3];
    int r = (int)clampf(sr * 255.0f + d * 0.85f, 0.0f, 255.0f);
    int g = (int)clampf(sg * 255.0f + d * 0.45f, 0.0f, 255.0f);
    int b = (int)clampf(sb * 255.0f + d * 0.85f, 0.0f, 255.0f);
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline void unpack565(uint16_t c, uint8_t *o) {
    o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    o[1] = (uint8_t)(((c >> 5)  & 63) * 255 / 63);
    o[2] = (uint8_t)((c & 31) * 255 / 31);
}

/* =========================================================================
 * 1. HOROLOGY MACRO STUDIO HDRI + 7 PATH-TRACED 128x128 PBR MATCAPS
 * ========================================================================= */

static v3_t eval_horology_hdri(float rx, float ry, float rz, int platinum_env) {
    if (platinum_env) {
        float r = 0.015f, g = 0.017f, b = 0.024f;
        float top_box = smoothstep(0.44f, 0.58f, ry) * smoothstep(0.74f, 0.44f, fabsf(rx)) * smoothstep(-0.45f, 0.22f, rz);
        float win_r   = smoothstep(0.40f, 0.54f, rx) * smoothstep(0.52f, 0.22f, fabsf(ry - 0.16f));
        float win_l   = smoothstep(0.44f, 0.58f, -rx) * smoothstep(0.54f, 0.24f, fabsf(ry + 0.02f));
        float front_k = powf(clampf(rx * (-0.38f) + ry * 0.50f + rz * 0.78f, 0.0f, 1.0f), 28.0f) * 2.80f;
        float front_w = powf(clampf(rx * 0.52f + ry * 0.24f + rz * 0.82f, 0.0f, 1.0f), 42.0f) * 1.90f;
        float neg     = smoothstep(0.18f, 0.02f, fabsf(ry + 0.08f));
        float bounce  = smoothstep(-0.26f, -0.76f, ry) * 0.24f;
        r += top_box * 4.2f + win_r * 3.1f + win_l * 1.55f + front_k * 1.02f + front_w * 1.10f + bounce * 0.95f;
        g += top_box * 4.3f + win_r * 2.8f + win_l * 1.95f + front_k * 1.03f + front_w * 0.98f + bounce * 0.90f;
        b += top_box * 4.6f + win_r * 2.4f + win_l * 2.65f + front_k * 1.08f + front_w * 0.85f + bounce * 0.85f;
        r *= (1.0f - 0.78f * neg); g *= (1.0f - 0.78f * neg); b *= (1.0f - 0.78f * neg);
        return (v3_t){r, g, b};
    }

    float r = 0.014f, g = 0.014f, b = 0.018f;
    float box_top = smoothstep(0.42f, 0.56f, ry) * smoothstep(0.72f, 0.44f, fabsf(rx)) * smoothstep(-0.48f, 0.18f, rz);
    r += box_top * 4.0f; g += box_top * 3.9f; b += box_top * 3.7f;
    float strip_r = smoothstep(0.40f, 0.54f, rx) * smoothstep(0.50f, 0.22f, fabsf(ry - 0.14f));
    r += strip_r * 3.6f; g += strip_r * 2.5f; b += strip_r * 1.1f;
    float strip_l = smoothstep(0.46f, 0.60f, -rx) * smoothstep(0.52f, 0.24f, fabsf(ry + 0.04f));
    r += strip_l * 0.95f; g += strip_l * 1.45f; b += strip_l * 2.15f;
    float dc1 = clampf(rx * (-0.42f) + ry * 0.48f + rz * 0.77f, 0.0f, 1.0f);
    float dc2 = clampf(rx * 0.54f + ry * 0.26f + rz * 0.80f, 0.0f, 1.0f);
    float catch1 = powf(dc1, 28.0f) * 2.6f + powf(dc1, 72.0f) * 3.2f;
    float catch2 = powf(dc2, 36.0f) * 1.8f;
    r += catch1 * 1.05f + catch2 * 1.10f;
    g += catch1 * 0.98f + catch2 * 0.92f;
    b += catch1 * 0.88f + catch2 * 0.72f;
    float neg = smoothstep(0.16f, 0.02f, fabsf(ry + 0.10f));
    r *= (1.0f - 0.72f * neg); g *= (1.0f - 0.72f * neg); b *= (1.0f - 0.72f * neg);
    float bounce = smoothstep(-0.24f, -0.74f, ry) * 0.32f;
    r += bounce * 1.05f; g += bounce * 0.82f; b += bounce * 0.58f;
    return (v3_t){r, g, b};
}

static v3_t sample_ibl(v3_t n, v3_t t, v3_t b, float rough, int plat_env, int samples) {
    if (rough <= 0.025f || samples <= 1) {
        return eval_horology_hdri(2.0f * n.z * n.x, 2.0f * n.z * n.y, 2.0f * n.z * n.z - 1.0f, plat_env);
    }
    v3_t acc = {0, 0, 0};
    for (int k = 0; k < samples; k++) {
        float frac = ((float)k + 0.5f) / (float)samples;
        float ang = (float)k * 2.39996323f;
        float rj = rough * sqrtf(frac) * 0.88f;
        float jx = cosf(ang) * rj, jy = sinf(ang) * rj;
        v3_t pn = norm3((v3_t){
            n.x + t.x * jx + b.x * jy,
            n.y + t.y * jx + b.y * jy,
            n.z + t.z * jx + b.z * jy
        });
        v3_t c = eval_horology_hdri(2.0f * pn.z * pn.x, 2.0f * pn.z * pn.y, 2.0f * pn.z * pn.z - 1.0f, plat_env);
        acc = add3(acc, c);
    }
    return mul3(acc, 1.0f / (float)samples);
}

#define MATCAP_N     64
#define MATCAP_COUNT 7

static void bake_matcap(uint16_t *out, int N, int kind) {
    for (int y = 0; y < N; y++) {
        float ny_u = 1.0f - ((float)y + 0.5f) * (2.0f / (float)N);
        for (int x = 0; x < N; x++) {
            float nx_u = ((float)x + 0.5f) * (2.0f / (float)N) - 1.0f;
            float r2 = nx_u * nx_u + ny_u * ny_u;
            float rad = sqrtf(r2 > 1e-8f ? r2 : 1e-8f);
            float sc = rad > 0.992f ? (0.992f / rad) : 1.0f;
            float nx = nx_u * sc, ny = ny_u * sc;
            float nz = sqrtf(fmaxf(1.0f - nx * nx - ny * ny, 0.0004f));
            v3_t n = {nx, ny, nz};
            v3_t up = fabsf(ny) < 0.95f ? (v3_t){0, 1, 0} : (v3_t){1, 0, 0};
            v3_t t = norm3(cross3(up, n));
            v3_t b = cross3(n, t);
            float ndv = nz;
            float fres = powf(1.0f - ndv, 5.0f);
            float diff = clampf(nx * (-0.30f) + ny * 0.55f + nz * 0.78f, 0.0f, 1.0f);

            v3_t hdr = {0, 0, 0};
            if (kind == 0) {
                v3_t e0 = sample_ibl(n, t, b, 0.06f, 0, 28);
                v3_t e1 = sample_ibl(n, t, b, 0.26f, 0, 36);
                v3_t env = add3(mul3(e0, 0.72f), mul3(e1, 0.26f));
                hdr = (v3_t){env.x * 1.08f + diff * 0.28f + 0.04f,
                             env.y * (0.66f + 0.34f * fres) * 1.08f + diff * 0.16f + 0.02f,
                             env.z * (0.14f + 0.86f * fres) * 1.08f + diff * 0.025f};
            } else if (kind == 1) {
                v3_t e0 = sample_ibl(n, t, b, 0.03f, 1, 16);
                v3_t e1 = sample_ibl(n, t, b, 0.20f, 1, 32);
                v3_t env = add3(mul3(e0, 0.74f), mul3(e1, 0.24f));
                hdr = (v3_t){env.x * 0.88f + diff * 0.12f + 0.02f,
                             env.y * 0.90f + diff * 0.13f + 0.02f,
                             env.z * 0.96f + diff * 0.15f + 0.025f};
            } else if (kind == 2) {
                v3_t e0 = sample_ibl(n, t, b, 0.04f, 1, 16);
                v3_t e1 = sample_ibl(n, t, b, 0.22f, 1, 28);
                v3_t env = add3(mul3(e0, 0.68f), mul3(e1, 0.22f));
                hdr = (v3_t){env.x * (0.03f + 0.55f * fres) * 0.95f + diff * 0.02f,
                             env.y * (0.14f + 0.58f * fres) * 0.95f + diff * 0.08f,
                             env.z * (0.82f + 0.18f * fres) * 1.08f + diff * 0.42f + 0.04f};
            } else if (kind == 3) {
                v3_t coat = sample_ibl(n, t, b, 0.02f, 1, 1);
                float cf = 0.06f + 0.90f * fres;
                float core = 0.30f + 0.70f * ndv;
                float glow = powf(clampf(ndv * 0.80f + diff * 0.45f, 0.0f, 1.0f), 1.9f);
                hdr = (v3_t){0.78f * core * (0.28f + 1.15f * glow) + coat.x * cf * 0.95f,
                             0.010f * core * glow + coat.y * cf * 0.85f,
                             0.075f * core * (0.22f + 0.80f * glow) + coat.z * cf * 0.95f};
            } else if (kind == 4) {
                v3_t e0 = sample_ibl(n, t, b, 0.18f, 1, 24);
                v3_t e1 = sample_ibl(n, t, b, 0.38f, 1, 32);
                v3_t env = add3(mul3(e0, 0.52f), mul3(e1, 0.22f));
                hdr = (v3_t){env.x * (0.07f + 0.36f * fres) + diff * 0.028f + 0.008f,
                             env.y * (0.072f + 0.37f * fres) + diff * 0.030f + 0.009f,
                             env.z * (0.082f + 0.40f * fres) + diff * 0.036f + 0.012f};
            } else if (kind == 5) {
                v3_t e0 = sample_ibl(n, t, b, 0.07f, 0, 28);
                v3_t e1 = sample_ibl(n, t, b, 0.28f, 0, 36);
                v3_t env = add3(mul3(e0, 0.68f), mul3(e1, 0.26f));
                hdr = (v3_t){env.x * 0.92f + diff * 0.24f + 0.03f,
                             env.y * (0.40f + 0.48f * fres) + diff * 0.09f + 0.01f,
                             env.z * (0.20f + 0.68f * fres) + diff * 0.04f};
            } else {
                v3_t coat = sample_ibl(n, t, b, 0.04f, 0, 12);
                float cf = 0.05f + 0.75f * fres;
                float shade = 0.45f + 0.65f * diff;
                hdr = (v3_t){0.86f * shade + coat.x * cf * 0.75f,
                             0.80f * shade + coat.y * cf * 0.75f,
                             0.68f * shade + coat.z * cf * 0.75f};
            }
            out[y * N + x] = pack_srgb_dither(aces_ch(hdr.x), aces_ch(hdr.y), aces_ch(hdr.z), x, y);
        }
    }
}

/* =========================================================================
 * 2. 128x128 STARRY COBALT ENAMEL & TWIN CHASED 24K GOLD MOONS DISC
 * ========================================================================= */

#define MOON_N 128
static uint16_t s_moondisc[MOON_N * MOON_N];

static float hash2f(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

static void bake_moondisc(void) {
    typedef struct { float x, y, r; int four_pt; } mstar_t;
    static const mstar_t STARS[22] = {
        { 0.00f,  0.54f, 0.055f, 1}, { 0.00f, -0.54f, 0.055f, 1},
        { 0.24f,  0.66f, 0.040f, 1}, {-0.24f,  0.66f, 0.040f, 1},
        { 0.24f, -0.66f, 0.040f, 1}, {-0.24f, -0.66f, 0.040f, 1},
        { 0.14f,  0.34f, 0.026f, 0}, {-0.14f,  0.34f, 0.026f, 0},
        { 0.14f, -0.34f, 0.026f, 0}, {-0.14f, -0.34f, 0.026f, 0},
        { 0.56f,  0.48f, 0.036f, 1}, {-0.56f,  0.48f, 0.036f, 1},
        { 0.56f, -0.48f, 0.036f, 1}, {-0.56f, -0.48f, 0.036f, 1},
        { 0.36f,  0.44f, 0.022f, 0}, {-0.36f,  0.44f, 0.022f, 0},
        { 0.36f, -0.44f, 0.022f, 0}, {-0.36f, -0.44f, 0.022f, 0},
        { 0.00f,  0.76f, 0.028f, 0}, { 0.00f, -0.76f, 0.028f, 0},
        { 0.78f,  0.34f, 0.022f, 0}, {-0.78f, -0.34f, 0.022f, 0},
    };

    for (int y = 0; y < MOON_N; y++) {
        float ny = 1.0f - ((float)y + 0.5f) * (2.0f / (float)MOON_N);
        for (int x = 0; x < MOON_N; x++) {
            float nx = ((float)x + 0.5f) * (2.0f / (float)MOON_N) - 1.0f;
            float r = sqrtf(nx * nx + ny * ny);
            float guil = 0.5f + 0.5f * sinf(r * 62.0f) * cosf(atan2f(ny, nx) * 24.0f);
            float vig  = clampf(1.0f - r * 0.32f, 0.55f, 1.0f);
            float cr = (0.020f + 0.012f * guil) * vig;
            float cg = (0.062f + 0.024f * guil) * vig;
            float cb = (0.235f + 0.090f * guil) * vig;

            float h = hash2f(x, y);
            if (h > 0.992f && r < 0.92f) {
                float s = (h - 0.992f) * 110.0f;
                cr += s * 0.85f; cg += s * 0.72f; cb += s * 0.35f;
            }
            for (int i = 0; i < 22; i++) {
                float dx = nx - STARS[i].x, dy = ny - STARS[i].y;
                float d = sqrtf(dx * dx + dy * dy), sr = STARS[i].r;
                if (d < sr * 1.4f) {
                    float f = STARS[i].four_pt
                        ? smoothstep(0.85f, 0.22f, sqrtf((dx * dx + dy * dy) / (sr * sr)) *
                            (0.45f + 1.25f * fminf(fabsf(dx), fabsf(dy)) / (fmaxf(fabsf(dx), fabsf(dy)) + 0.08f * sr)))
                        : smoothstep(sr, sr * 0.25f, d);
                    cr = cr * (1.0f - f) + 1.05f * f;
                    cg = cg * (1.0f - f) + 0.84f * f;
                    cb = cb * (1.0f - f) + 0.26f * f;
                }
            }
            const float mcx[2] = { 0.48f, -0.48f }, mrad = 0.355f;
            for (int m = 0; m < 2; m++) {
                float dx = nx - mcx[m], dy = ny, d = sqrtf(dx * dx + dy * dy);
                if (d < mrad + 0.03f) {
                    float u = dx / mrad, v = dy / mrad;
                    float m_alpha = smoothstep(mrad + 0.025f, mrad - 0.012f, d);
                    float mz = sqrtf(fmaxf(0.0f, 1.0f - u * u - v * v));
                    float ndl = clampf(-u * 0.35f + v * 0.42f + mz * 0.84f, 0.0f, 1.0f);
                    float spec = powf(clampf(-u * 0.24f + v * 0.36f + mz * 0.90f, 0.0f, 1.0f), 14.0f);
                    float maria = 0.5f + 0.5f * sinf(u * 6.5f + 0.8f) * cosf(v * 5.8f - 0.5f);
                    float c1 = smoothstep(0.28f, 0.12f, hypotf(u - 0.22f, v - 0.18f));
                    float c2 = smoothstep(0.24f, 0.10f, hypotf(u + 0.24f, v + 0.10f));
                    float relief = 1.0f - 0.16f * maria - 0.14f * c1 - 0.12f * c2;
                    float rim = smoothstep(0.78f, 0.94f, d / mrad) * 0.38f;
                    float mr = (0.36f + 0.92f * ndl) * relief + spec * 0.95f + rim;
                    float mg = (0.24f + 0.72f * ndl) * relief + spec * 0.84f + rim * 0.80f;
                    float mb = (0.05f + 0.20f * ndl) * relief + spec * 0.42f + rim * 0.28f;
                    cr = cr * (1.0f - m_alpha) + mr * m_alpha;
                    cg = cg * (1.0f - m_alpha) + mg * m_alpha;
                    cb = cb * (1.0f - m_alpha) + mb * m_alpha;
                }
            }
            s_moondisc[y * MOON_N + x] = pack_srgb_dither(aces_ch(cr), aces_ch(cg), aces_ch(cb), x, y);
        }
    }
}

/* =========================================================================
 * 3. OPTIMIZED SWISS HOROLOGY 3D MESH BUILDER (Zero Tri-Cap Overflow!)
 * ========================================================================= */

#define MAX_V 2400
#define MAX_T 3200

typedef struct {
    v3_t     v[MAX_V];
    v3_t     n[MAX_V];
    float    ao[MAX_V];
    int      nv;
    uint16_t t[MAX_T][3];
    uint8_t  mat[MAX_T];
    int      nt;
} mesh_t;

static int add_v(mesh_t *M, v3_t p, v3_t n) {
    if (M->nv >= MAX_V) { fprintf(stderr, "MAX_V overflow!\n"); exit(1); }
    int id = M->nv++;
    M->v[id] = p; M->n[id] = norm3(n); M->ao[id] = 1.0f;
    return id;
}

static void add_tri(mesh_t *M, int a, int b, int c, uint8_t mat) {
    if (M->nt >= MAX_T) { fprintf(stderr, "MAX_T overflow!\n"); exit(1); }
    v3_t fn = cross3(sub3(M->v[b], M->v[a]), sub3(M->v[c], M->v[a]));
    v3_t vn = add3(add3(M->n[a], M->n[b]), M->n[c]);
    if (dot3(fn, vn) < 0.0f) { int tmp = b; b = c; c = tmp; }
    int id = M->nt++;
    M->t[id][0] = (uint16_t)a; M->t[id][1] = (uint16_t)b; M->t[id][2] = (uint16_t)c;
    M->mat[id] = mat;
}

static void add_quad(mesh_t *M, int a, int b, int c, int d, uint8_t mat) {
    add_tri(M, a, b, c, mat);
    add_tri(M, a, c, d, mat);
}

/* Compact brilliant-cut hexagonal/octagonal jewel or blued screw boss */
static void add_jewel_boss(mesh_t *M, float cx, float cy, float cz, float rad, float h,
                           int segs, float zdir, uint8_t mat_gem, uint8_t mat_ring) {
    int c = add_v(M, (v3_t){cx, cy, cz + zdir * h}, (v3_t){0, 0, zdir});
    int b0 = M->nv;
    for (int i = 0; i < segs; i++) {
        float a = ((float)i / segs) * 2.0f * PI_F;
        float ca = cosf(a), sa = sinf(a);
        add_v(M, (v3_t){cx + ca * rad * 0.64f, cy + sa * rad * 0.64f, cz + zdir * h * 0.72f},
                 (v3_t){ca * 0.42f, sa * 0.42f, zdir * 0.91f});
        add_v(M, (v3_t){cx + ca * rad, cy + sa * rad, cz},
                 (v3_t){ca * 0.68f, sa * 0.68f, zdir * 0.73f});
    }
    for (int i = 0; i < segs; i++) {
        int in = (i + 1) % segs;
        int p0 = b0 + i * 2, q0 = b0 + in * 2;
        add_tri(M, c, p0, q0, mat_gem);
        add_quad(M, p0, p0 + 1, q0 + 1, q0, mat_ring);
    }
}

/* Crisp 3-facet chamfered circular bezel ring */
static void add_bezel_ring(mesh_t *M, float cx, float cy, float r_in, float r_out,
                           float z_bot, float z_top, int segs, uint8_t mat) {
    float r_mid = 0.5f * (r_in + r_out);
    float P[3][4] = {
        {r_in,  z_bot, -0.78f, 0.62f},
        {r_mid, z_top,  0.00f, 1.00f},
        {r_out, z_bot,  0.78f, 0.62f},
    };
    int bv = M->nv;
    for (int i = 0; i < segs; i++) {
        float a = ((float)i / segs) * 2.0f * PI_F;
        float ca = cosf(a), sa = sinf(a);
        for (int j = 0; j < 3; j++) {
            add_v(M, (v3_t){cx + ca * P[j][0], cy + sa * P[j][0], P[j][1]},
                     (v3_t){ca * P[j][2], sa * P[j][2], P[j][3]});
        }
    }
    for (int i = 0; i < segs; i++) {
        int in = (i + 1) % segs;
        for (int j = 0; j < 2; j++) {
            int p0 = bv + i * 3 + j, q0 = bv + in * 3 + j;
            add_quad(M, p0, p0 + 1, q0 + 1, q0, mat);
        }
    }
}

/* Sculpted ridged bar (2 faceted bevel slopes = only 4 tris, razor-sharp metallic gleam!) */
static void add_ridge_bar(mesh_t *M, float x0, float y0, float x1, float y1,
                          float w0, float w1, float z_bot, float z_top, float zdir, uint8_t mat) {
    float dx = x1 - x0, dy = y1 - y0;
    float l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-5f) return;
    float px = -dy / l, py = dx / l;
    int bv = M->nv;
    add_v(M, (v3_t){x0 - px * w0, y0 - py * w0, z_bot}, (v3_t){-px * 0.68f, -py * 0.68f, zdir * 0.73f});
    add_v(M, (v3_t){x0,           y0,           z_top}, (v3_t){ 0.0f,        0.0f,       zdir});
    add_v(M, (v3_t){x0 + px * w0, y0 + py * w0, z_bot}, (v3_t){ px * 0.68f,  py * 0.68f, zdir * 0.73f});
    add_v(M, (v3_t){x1 - px * w1, y1 - py * w1, z_bot}, (v3_t){-px * 0.68f, -py * 0.68f, zdir * 0.73f});
    add_v(M, (v3_t){x1,           y1,           z_top}, (v3_t){ 0.0f,        0.0f,       zdir});
    add_v(M, (v3_t){x1 + px * w1, y1 + py * w1, z_bot}, (v3_t){ px * 0.68f,  py * 0.68f, zdir * 0.73f});
    add_quad(M, bv + 0, bv + 3, bv + 4, bv + 1, mat);
    add_quad(M, bv + 1, bv + 4, bv + 5, bv + 2, mat);
}

/* Smooth curved horology bridge spline (3-point chamfered crown = 4 tris/seg, super crisp!) */
static void add_curved_bridge(mesh_t *M, const float pts[][4], int n, float thick, float zdir, uint8_t mat) {
    int bv = M->nv;
    for (int i = 0; i < n; i++) {
        int ip = i > 0 ? i - 1 : i;
        int in = i + 1 < n ? i + 1 : i;
        float tx = pts[in][0] - pts[ip][0], ty = pts[in][1] - pts[ip][1];
        float l = sqrtf(tx * tx + ty * ty) + 1e-6f;
        float px = -ty / l, py = tx / l;
        float x = pts[i][0], y = pts[i][1], hw = pts[i][2], zt = pts[i][3], zb = zt - zdir * thick;
        add_v(M, (v3_t){x - px * hw, y - py * hw, zb}, (v3_t){-px * 0.72f, -py * 0.72f, zdir * 0.69f});
        add_v(M, (v3_t){x,           y,           zt}, (v3_t){ 0.0f,        0.0f,       zdir});
        add_v(M, (v3_t){x + px * hw, y + py * hw, zb}, (v3_t){ px * 0.72f,  py * 0.72f, zdir * 0.69f});
    }
    for (int i = 0; i < n - 1; i++) {
        for (int j = 0; j < 2; j++) {
            int p0 = bv + i * 3 + j, q0 = bv + (i + 1) * 3 + j;
            add_quad(M, p0, q0, q0 + 1, p0 + 1, mat);
        }
    }
}

static void bake_mesh_ao(mesh_t *M, int n_rays, float max_dist, float floor_ao) {
    static v3_t tc[MAX_T], e1[MAX_T], e2[MAX_T];
    static float tr[MAX_T];
    for (int i = 0; i < M->nt; i++) {
        v3_t a = M->v[M->t[i][0]], b = M->v[M->t[i][1]], c = M->v[M->t[i][2]];
        e1[i] = sub3(b, a); e2[i] = sub3(c, a);
        tc[i] = mul3(add3(add3(a, b), c), 1.0f / 3.0f);
        float d0 = len3(sub3(a, tc[i])), d1 = len3(sub3(b, tc[i])), d2 = len3(sub3(c, tc[i]));
        tr[i] = fmaxf(d0, fmaxf(d1, d2));
    }
    v3_t ldirs[64];
    for (int k = 0; k < n_rays; k++) {
        float zl = sqrtf(((float)k + 0.5f) / (float)n_rays);
        float rl = sqrtf(fmaxf(0.0f, 1.0f - zl * zl));
        float phi = (float)k * 2.39996323f;
        ldirs[k] = (v3_t){rl * cosf(phi), rl * sinf(phi), zl};
    }
    int near_idx[MAX_T];
    for (int vi = 0; vi < M->nv; vi++) {
        v3_t p = M->v[vi], n = M->n[vi];
        int nn = 0;
        for (int ti = 0; ti < M->nt; ti++) {
            if (len3(sub3(tc[ti], p)) < max_dist + tr[ti]) near_idx[nn++] = ti;
        }
        v3_t up = fabsf(n.y) < 0.9f ? (v3_t){0, 1, 0} : (v3_t){1, 0, 0};
        v3_t tv = norm3(cross3(up, n));
        v3_t bv = cross3(n, tv);
        v3_t ro = add3(p, mul3(n, 0.006f));
        float occ = 0.0f;
        for (int r = 0; r < n_rays; r++) {
            v3_t d = add3(add3(mul3(tv, ldirs[r].x), mul3(bv, ldirs[r].y)), mul3(n, ldirs[r].z));
            float best = max_dist;
            for (int k = 0; k < nn; k++) {
                int ti = near_idx[k];
                v3_t h = cross3(d, e2[ti]);
                float a = dot3(e1[ti], h);
                if (fabsf(a) < 1e-6f) continue;
                float f = 1.0f / a;
                v3_t s = sub3(ro, M->v[M->t[ti][0]]);
                float u = f * dot3(s, h);
                if (u < 0.0f || u > 1.0f) continue;
                v3_t q = cross3(s, e1[ti]);
                float v = f * dot3(d, q);
                if (v < 0.0f || u + v > 1.0f) continue;
                float th = f * dot3(e2[ti], q);
                if (th > 0.005f && th < best) best = th;
            }
            if (best < max_dist) occ += powf(1.0f - best / max_dist, 0.72f);
        }
        float raw = clampf(1.0f - (occ / (float)n_rays) * 1.15f, 0.25f, 1.0f);
        M->ao[vi] = clampf(floor_ao + (1.0f - floor_ao) * raw, floor_ao, 1.0f);
    }
}

/* =========================================================================
 * 3A. BEZEL-FREE FULL-INTERIOR MULTI-TIER CNC MAINPLATE + 12 APPLIED RIM INDICES
 * Zero fake outer watch bezel — the physical round AMOLED hardware IS the watch case!
 * ========================================================================= */

static void build_case(mesh_t *M) {
    memset(M, 0, sizeof(*M));

    /* 1. Deep Recessed Brushed Anthracite Mainplate (extends to r=1.54 -> ZERO black crescent at 48 deg tilt!)
     * Compact 16-segment fan (only 16 tris!) with rich dark gunmetal AO so gold/platinum gears POP at every angle! */
    const int ms = 16;
    int mc = add_v(M, (v3_t){0, 0, -0.214f}, (v3_t){0, 0, 1});
    int mi0 = M->nv;
    for (int i = 0; i < ms; i++) {
        float a = ((float)i / ms) * 2.0f * PI_F;
        float ca = cosf(a), sa = sinf(a);
        add_v(M, (v3_t){ca * 1.54f, sa * 1.54f, -0.210f}, (v3_t){-ca * 0.14f, -sa * 0.14f, 0.99f});
    }
    for (int i = 0; i < ms; i++) add_tri(M, mc, mi0 + i, mi0 + (i + 1) % ms, 4);
    int mainplate_end_v = M->nv;

    /* 2. Deep Recessed Metallic Architectural Mainplate Ring & Cross-Ribs (CNC luxury interior detail!) */
    add_bezel_ring(M, 0.0f, 0.0f, 0.61f, 0.65f, -0.212f, -0.194f, 16, 0);
    for (int k = 0; k < 4; k++) {
        float a = (float)k * (PI_F * 0.5f) + PI_F * 0.25f;
        float ca = cosf(a), sa = sinf(a);
        add_ridge_bar(M, ca * 0.64f, sa * 0.64f, ca * 1.24f, sa * 1.24f,
                      0.024f, 0.032f, -0.210f, -0.186f, 1.0f, 1);
    }

    /* 3. Deep Rear-Facing Cavity Floor (normal = -Z, ONLY visible on Exhibition Caseback!) */
    int bc_start_v = M->nv;
    int bc = add_v(M, (v3_t){0, 0, 0.155f}, (v3_t){0, 0, -1});
    int bd0 = M->nv;
    for (int i = 0; i < 16; i++) {
        float a = ((float)i / 16) * 2.0f * PI_F;
        add_v(M, (v3_t){cosf(a) * 1.54f, sinf(a) * 1.54f, 0.155f}, (v3_t){0, 0, -1});
    }
    for (int i = 0; i < 16; i++) add_tri(M, bc, bd0 + (i + 1) % 16, bd0 + i, 4);
    int bc_end_v = M->nv;

    /* 4. 12 Applied Faceted 3D Baton Hour Indices hugging the extreme physical AMOLED glass edge (r=0.88..0.99)! */
    for (int h = 0; h < 12; h++) {
        float a = PI_F * 0.5f - ((float)h / 12.0f) * 2.0f * PI_F;
        float ca = cosf(a), sa = sinf(a);
        if (h == 0) {
            float px = -sa * 0.024f, py = ca * 0.024f;
            add_ridge_bar(M, ca * 0.880f - px, sa * 0.880f - py, ca * 0.992f - px, sa * 0.992f - py, 0.015f, 0.018f, 0.165f, 0.204f, 1.0f, 0);
            add_ridge_bar(M, ca * 0.880f + px, sa * 0.880f + py, ca * 0.992f + px, sa * 0.992f + py, 0.015f, 0.018f, 0.165f, 0.204f, 1.0f, 0);
        } else {
            bool q = (h % 3 == 0);
            add_ridge_bar(M, ca * (q ? 0.882f : 0.908f), sa * (q ? 0.882f : 0.908f),
                             ca * 0.992f, sa * 0.992f,
                             q ? 0.016f : 0.011f, q ? 0.025f : 0.016f, 0.165f, 0.204f, 1.0f, q ? 0 : 1);
        }
    }

    bake_mesh_ao(M, 28, 0.75f, 0.36f);
    /* Keep recessed anthracite cavity plates rich dark brushed gunmetal at EVERY gyro tilt angle! */
    for (int i = 0; i < mainplate_end_v; i++) M->ao[i] *= 0.42f;
    for (int i = bc_start_v; i < bc_end_v; i++) M->ao[i] *= 0.46f;
    printf("  [mesh] CASE:       %4d verts, %4d tris\n", M->nv, M->nt);
}

/* =========================================================================
 * 3B. INTRICATE SWISS OPENWORKED S-CURVED BRIDGES + LUNETTE + TOURBILLON COCK
 * Expanded +14% to fill 100% of the physical circular AMOLED glass edge-to-edge!
 * ========================================================================= */

static void build_bridges(mesh_t *M) {
    memset(M, 0, sizeof(*M));

    /* 1. 12:00 MOONPHASE DOUBLE-LOBED LUNETTE BRIDGE (high clearance z=+0.068 over disc z=-0.026!) */
    const float mcx = 0.00f, mcy = 0.49f;
    add_bezel_ring(M, mcx, mcy, 0.240f, 0.278f, 0.048f, 0.092f, 16, 0);

    const int ln = 10;
    float lx[11], ly[11];
    for (int i = 0; i <= ln; i++) {
        float u = -1.0f + 2.0f * ((float)i / ln);
        lx[i] = mcx + u * 0.246f;
        float dL = fabsf(u + 0.50f) / 0.52f;
        float dR = fabsf(u - 0.50f) / 0.52f;
        float hL = dL < 1.0f ? sqrtf(fmaxf(0.0f, 1.0f - dL * dL)) * 0.114f : 0.0f;
        float hR = dR < 1.0f ? sqrtf(fmaxf(0.0f, 1.0f - dR * dR)) * 0.114f : 0.0f;
        ly[i] = mcy - 0.030f + fmaxf(hL, hR);
    }
    int lv = M->nv;
    for (int i = 0; i <= ln; i++) {
        float ang = PI_F + ((float)i / ln) * PI_F;
        float bx = mcx + cosf(ang) * 0.250f, by = mcy + sinf(ang) * 0.250f;
        add_v(M, (v3_t){lx[i], ly[i], 0.072f}, (v3_t){0.0f, 0.30f, 0.95f});
        add_v(M, (v3_t){bx,    by,    0.056f}, (v3_t){cosf(ang) * 0.24f, sinf(ang) * 0.24f, 0.96f});
    }
    for (int i = 0; i < ln; i++) {
        int p0 = lv + i * 2, q0 = lv + (i + 1) * 2;
        add_quad(M, p0, p0 + 1, q0 + 1, q0, 0);
    }

    /* 2. 6:00 SCULPTED TWIN-ARCH TOURBILLON BALANCE COCK (bolts all the way past physical rim!) */
    static const float BC[7][4] = {
        {-0.82f, -0.82f, 0.044f, 0.068f},
        {-0.42f, -0.58f, 0.032f, 0.090f},
        {-0.16f, -0.54f, 0.034f, 0.112f},
        { 0.00f, -0.54f, 0.066f, 0.120f},
        { 0.16f, -0.54f, 0.034f, 0.112f},
        { 0.42f, -0.58f, 0.032f, 0.090f},
        { 0.82f, -0.82f, 0.044f, 0.068f},
    };
    add_curved_bridge(M, BC, 7, 0.034f, 1.0f, 1);
    add_jewel_boss(M,  0.00f, -0.54f, 0.120f, 0.056f, 0.030f, 6, 1.0f, 3, 0);
    add_jewel_boss(M, -0.52f, -0.64f, 0.082f, 0.036f, 0.018f, 6, 1.0f, 2, 0);
    add_jewel_boss(M,  0.52f, -0.64f, 0.082f, 0.036f, 0.018f, 6, 1.0f, 2, 0);

    /* 3. 3:00 POINTER DATE & 9:00 OCEAN TIDE ULTRA-SLIM OPENWORKED SUB-DIAL BEZELS */
    add_bezel_ring(M,  0.56f, 0.00f, 0.222f, 0.258f, 0.050f, 0.090f, 14, 0);
    add_bezel_ring(M, -0.56f, 0.00f, 0.222f, 0.258f, 0.050f, 0.090f, 14, 0);

    /* 4. GRACEFUL S-CURVED SWISS SWAN-NECK SKELETON BRIDGES (anchored cleanly beyond physical r=1.00!) */
    static const float BR_UL[5][4] = {
        {-1.06f,  0.50f, 0.046f, 0.062f},
        {-0.76f,  0.52f, 0.030f, 0.052f},
        {-0.46f,  0.44f, 0.052f, 0.048f},
        {-0.28f,  0.30f, 0.028f, 0.046f},
        {-0.18f,  0.18f, 0.026f, 0.044f},
    };
    static const float BR_UR[5][4] = {
        { 1.06f,  0.50f, 0.046f, 0.062f},
        { 0.74f,  0.46f, 0.030f, 0.052f},
        { 0.45f,  0.38f, 0.050f, 0.048f},
        { 0.28f,  0.26f, 0.028f, 0.046f},
        { 0.18f,  0.16f, 0.026f, 0.044f},
    };
    static const float BR_LR[4][4] = {
        { 1.05f, -0.50f, 0.046f, 0.062f},
        { 0.74f, -0.45f, 0.030f, 0.056f},
        { 0.47f, -0.39f, 0.050f, 0.054f},
        { 0.26f, -0.26f, 0.026f, 0.050f},
    };
    static const float BR_LL[4][4] = {
        {-1.05f, -0.50f, 0.046f, 0.062f},
        {-0.74f, -0.46f, 0.030f, 0.056f},
        {-0.45f, -0.40f, 0.048f, 0.054f},
        {-0.26f, -0.28f, 0.026f, 0.050f},
    };
    add_curved_bridge(M, BR_UL, 5, 0.032f, 1.0f, 1);
    add_curved_bridge(M, BR_UR, 5, 0.032f, 1.0f, 1);
    add_curved_bridge(M, BR_LR, 4, 0.032f, 1.0f, 1);
    add_curved_bridge(M, BR_LL, 4, 0.032f, 1.0f, 1);

    /* Thermal-Blued Bridge Screws + Pigeon-Blood Ruby Chatons over ALL 8 exposed gear arbors! */
    add_jewel_boss(M, -0.84f,  0.51f, 0.056f, 0.036f, 0.020f, 5, 1.0f, 2, 0);
    add_jewel_boss(M,  0.84f,  0.48f, 0.056f, 0.036f, 0.020f, 5, 1.0f, 2, 0);
    add_jewel_boss(M,  0.83f, -0.47f, 0.058f, 0.036f, 0.020f, 5, 1.0f, 2, 0);
    add_jewel_boss(M, -0.83f, -0.48f, 0.058f, 0.036f, 0.020f, 5, 1.0f, 2, 0);

    add_jewel_boss(M, -0.46f,  0.44f, 0.048f, 0.050f, 0.024f, 6, 1.0f, 3, 0);
    add_jewel_boss(M,  0.45f,  0.38f, 0.048f, 0.048f, 0.024f, 6, 1.0f, 3, 0);
    add_jewel_boss(M,  0.47f, -0.39f, 0.054f, 0.048f, 0.024f, 6, 1.0f, 3, 0);
    add_jewel_boss(M, -0.45f, -0.40f, 0.054f, 0.046f, 0.024f, 6, 1.0f, 3, 0);

    /* Satellite pinion pivot rubies: 11:00 Gyro Reverser, 1:00 Lunar Drive, 5:30 Seconds Aux, 7:00 Escape Aux */
    add_jewel_boss(M, -0.37f,  0.72f, -0.068f, 0.036f, 0.020f, 5, 1.0f, 3, 0);
    add_jewel_boss(M,  0.37f,  0.72f, -0.068f, 0.036f, 0.020f, 5, 1.0f, 3, 0);
    add_jewel_boss(M,  0.38f, -0.71f, -0.112f, 0.036f, 0.020f, 5, 1.0f, 3, 0);
    add_jewel_boss(M, -0.38f, -0.71f, -0.112f, 0.036f, 0.020f, 5, 1.0f, 3, 0);

    bake_mesh_ao(M, 32, 0.58f, 0.42f);
    printf("  [mesh] BRIDGES:    %4d verts, %4d tris\n", M->nv, M->nt);
}

/* =========================================================================
 * 3C. EXHIBITION CASEBACK GENEVA BRIDGES (Normal = -Z, ONLY on Caseback view!)
 * ========================================================================= */

static void build_back_bridges(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    static const float B1[3][4] = {{-1.06f, 0.50f, 0.054f, -0.205f}, {-0.46f, 0.25f, 0.048f, -0.212f}, {0.0f, 0.0f, 0.078f, -0.218f}};
    static const float B2[3][4] = {{ 1.06f, 0.50f, 0.054f, -0.205f}, { 0.45f, 0.25f, 0.048f, -0.212f}, {0.0f, 0.0f, 0.078f, -0.218f}};
    static const float B3[5][4] = {
        {-1.04f, -0.48f, 0.048f, -0.205f},
        {-0.42f, -0.50f, 0.040f, -0.212f},
        { 0.00f, -0.54f, 0.068f, -0.216f},
        { 0.42f, -0.50f, 0.040f, -0.212f},
        { 1.04f, -0.48f, 0.048f, -0.205f},
    };
    static const float B4[2][4] = {{ 0.00f, 1.08f, 0.048f, -0.205f}, { 0.00f, 0.00f, 0.074f, -0.218f}};
    add_curved_bridge(M, B1, 3, 0.036f, -1.0f, 1);
    add_curved_bridge(M, B2, 3, 0.036f, -1.0f, 1);
    add_curved_bridge(M, B3, 5, 0.036f, -1.0f, 1);
    add_curved_bridge(M, B4, 2, 0.036f, -1.0f, 1);

    add_jewel_boss(M,  0.00f,  0.00f, -0.218f, 0.086f, 0.030f, 8, -1.0f, 3, 0);
    add_jewel_boss(M, -0.46f,  0.44f, -0.212f, 0.060f, 0.026f, 6, -1.0f, 3, 0);
    add_jewel_boss(M,  0.45f,  0.38f, -0.212f, 0.058f, 0.026f, 6, -1.0f, 3, 0);
    add_jewel_boss(M,  0.00f, -0.54f, -0.216f, 0.064f, 0.026f, 6, -1.0f, 3, 0);
    add_jewel_boss(M, -0.84f,  0.44f, -0.208f, 0.046f, 0.022f, 6, -1.0f, 2, 0);
    add_jewel_boss(M,  0.84f,  0.44f, -0.208f, 0.046f, 0.022f, 6, -1.0f, 2, 0);
    add_jewel_boss(M, -0.82f, -0.48f, -0.208f, 0.046f, 0.022f, 6, -1.0f, 2, 0);
    add_jewel_boss(M,  0.82f, -0.48f, -0.208f, 0.046f, 0.022f, 6, -1.0f, 2, 0);

    bake_mesh_ao(M, 32, 0.60f, 0.45f);
    printf("  [mesh] BACKBRIDGE: %4d verts, %4d tris\n", M->nv, M->nt);
}

/* =========================================================================
 * 3C2. OPENWORKED 3D AUTOMATIC GRAVITY WINDING ROTOR (Physically swings via Gyro!)
 * Heavy chamfered 126-deg peripheral gold arc centered at 6:00 (-Y), 3 slim skeleton spokes!
 * ========================================================================= */

static void build_rotor(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    const int segs = 12;
    const float a0 = -PI_F * 0.5f - 1.12f; /* ~128 deg heavy oscillating peripheral mass */
    const float a1 = -PI_F * 0.5f + 1.12f;
    const float r_in = 0.775f, r_mid = 0.875f, r_out = 0.955f;
    const float hz = 0.028f;

    /* Chamfered double-sided heavy peripheral oscillating weight arc (mat 0 = 24K Gold / Case metal) */
    for (int side = 0; side < 2; side++) {
        float zd = (side == 0) ? 1.0f : -1.0f;
        float z_edge = zd * (hz * 0.35f), z_top = zd * hz;
        int bv = M->nv;
        for (int i = 0; i <= segs; i++) {
            float a = a0 + ((float)i / segs) * (a1 - a0);
            float ca = cosf(a), sa = sinf(a);
            add_v(M, (v3_t){ca * r_in,  sa * r_in,  z_edge}, (v3_t){-ca * 0.65f, -sa * 0.65f, zd * 0.76f});
            add_v(M, (v3_t){ca * r_mid, sa * r_mid, z_top},  (v3_t){ 0.00f,       0.00f,      zd});
            add_v(M, (v3_t){ca * r_out, sa * r_out, z_edge}, (v3_t){ ca * 0.65f,  sa * 0.65f, zd * 0.76f});
        }
        for (int i = 0; i < segs; i++) {
            int p0 = bv + i * 3, q0 = bv + (i + 1) * 3;
            add_quad(M, p0, p0 + 1, q0 + 1, q0, 0);
            add_quad(M, p0 + 1, p0 + 2, q0 + 2, q0 + 1, 0);
        }
    }

    /* 5 Contrasting Platinum/Blued Inertial Mass Micro-Screws riveted along the weighted rim! */
    for (int k = 0; k < 5; k++) {
        float a = a0 + 0.14f + ((float)k / 4.0f) * (a1 - a0 - 0.28f);
        float ca = cosf(a), sa = sinf(a);
        add_jewel_boss(M, ca * r_mid, sa * r_mid,  hz * 0.92f, 0.032f, 0.016f, 5,  1.0f, 1, 0);
        add_jewel_boss(M, ca * r_mid, sa * r_mid, -hz * 0.92f, 0.032f, 0.016f, 5, -1.0f, 1, 0);
    }

    /* 3 Ultra-Slender Openworked Fan Skeleton Spokes (lets 92% of gears shine right through!) */
    const float sp_ang[3] = {-PI_F * 0.5f - 0.92f, -PI_F * 0.5f, -PI_F * 0.5f + 0.92f};
    for (int s = 0; s < 3; s++) {
        float ca = cosf(sp_ang[s]), sa = sinf(sp_ang[s]);
        add_ridge_bar(M, ca * 0.11f, sa * 0.11f, ca * (r_in + 0.04f), sa * (r_in + 0.04f),
                      0.022f, 0.016f, hz * 0.15f, hz * 0.85f,  1.0f, 1);
        add_ridge_bar(M, ca * 0.11f, sa * 0.11f, ca * (r_in + 0.04f), sa * (r_in + 0.04f),
                      0.022f, 0.016f, -hz * 0.15f, -hz * 0.85f, -1.0f, 1);
    }

    /* Geared Central Ball-Bearing Hub Ring */
    add_bezel_ring(M, 0.0f, 0.0f, 0.085f, 0.138f, 0.00f, hz * 0.95f, 8, 1);

    bake_mesh_ao(M, 24, 0.45f, 0.52f);
    printf("  [mesh] ROTOR:      %4d verts, %4d tris\n", M->nv, M->nt);
}

/* =========================================================================
 * 3D. DOUBLE-SIDED INVOLUTE MECHANICAL GEARS (Crisp bold watchmaker teeth!)
 * ========================================================================= */

static void build_involute_gear(mesh_t *M, int teeth, float r_in, float r_root, float r_tip,
                                float thick, int spokes, int club_escape) {
    memset(M, 0, sizeof(*M));
    float hz = thick * 0.5f;
    int segs = teeth * 3;
    float tooth_d = (2.0f * PI_F) / (float)teeth;

    float *ang = malloc((size_t)segs * sizeof(float));
    float *rad = malloc((size_t)segs * sizeof(float));
    for (int t = 0; t < teeth; t++) {
        float base_a = (float)t * tooth_d;
        if (!club_escape) {
            ang[t * 3 + 0] = base_a + tooth_d * 0.00f; rad[t * 3 + 0] = r_root;
            ang[t * 3 + 1] = base_a + tooth_d * 0.28f; rad[t * 3 + 1] = r_tip;
            ang[t * 3 + 2] = base_a + tooth_d * 0.68f; rad[t * 3 + 2] = r_tip;
        } else {
            ang[t * 3 + 0] = base_a + tooth_d * 0.00f; rad[t * 3 + 0] = r_root;
            ang[t * 3 + 1] = base_a + tooth_d * 0.56f; rad[t * 3 + 1] = r_tip;
            ang[t * 3 + 2] = base_a + tooth_d * 0.72f; rad[t * 3 + 2] = r_tip * 0.94f;
        }
    }

    for (int side = 0; side < 2; side++) {
        float z = side == 0 ? hz : -hz, zd = side == 0 ? 1.0f : -1.0f;
        int fv = M->nv;
        for (int i = 0; i < segs; i++) {
            float ca = cosf(ang[i]), sa = sinf(ang[i]);
            add_v(M, (v3_t){ca * rad[i], sa * rad[i], z}, (v3_t){ca * 0.30f, sa * 0.30f, zd * 0.95f});
            add_v(M, (v3_t){ca * r_in,   sa * r_in,   z}, (v3_t){-ca * 0.26f, -sa * 0.26f, zd * 0.96f});
        }
        for (int i = 0; i < segs; i++) {
            int in = (i + 1) % segs;
            add_quad(M, fv + i * 2 + 1, fv + i * 2, fv + in * 2, fv + in * 2 + 1, 0);
        }
    }

    for (int i = 0; i < segs; i++) {
        int in = (i + 1) % segs;
        v3_t p0 = {cosf(ang[i])  * rad[i],  sinf(ang[i])  * rad[i],   hz};
        v3_t p1 = {cosf(ang[in]) * rad[in], sinf(ang[in]) * rad[in],  hz};
        v3_t p2 = {cosf(ang[in]) * rad[in], sinf(ang[in]) * rad[in], -hz};
        v3_t p3 = {cosf(ang[i])  * rad[i],  sinf(ang[i])  * rad[i],  -hz};
        v3_t fn = norm3(cross3(sub3(p1, p0), sub3(p3, p0)));
        v3_t mid = {(p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f, 0.0f};
        if (dot3(fn, mid) < 0.0f) fn = mul3(fn, -1.0f);
        int bv = M->nv;
        add_v(M, p0, fn); add_v(M, p3, fn); add_v(M, p2, fn); add_v(M, p1, fn);
        add_quad(M, bv, bv + 1, bv + 2, bv + 3, 0);
    }

    float hub_r = fmaxf(0.065f, r_in * 0.36f);
    float sp_w0 = r_in * 0.14f, sp_w1 = r_in * 0.095f;
    for (int s = 0; s < spokes; s++) {
        float a = ((float)s / spokes) * 2.0f * PI_F;
        float ca = cosf(a), sa = sinf(a);
        add_ridge_bar(M, ca * hub_r * 0.72f, sa * hub_r * 0.72f, ca * r_in * 1.05f, sa * r_in * 1.05f,
                      sp_w0, sp_w1, hz * 0.35f, hz * 0.88f, 1.0f, 0);
        float px = -sa * sp_w0, py = ca * sp_w0;
        int bv = M->nv;
        add_v(M, (v3_t){ca * hub_r * 0.72f - px, sa * hub_r * 0.72f - py, -hz * 0.82f}, (v3_t){0, 0, -1});
        add_v(M, (v3_t){ca * r_in  * 1.04f - px, sa * r_in  * 1.04f - py, -hz * 0.82f}, (v3_t){0, 0, -1});
        add_v(M, (v3_t){ca * r_in  * 1.04f + px, sa * r_in  * 1.04f + py, -hz * 0.82f}, (v3_t){0, 0, -1});
        add_v(M, (v3_t){ca * hub_r * 0.72f + px, sa * hub_r * 0.72f + py, -hz * 0.82f}, (v3_t){0, 0, -1});
        add_quad(M, bv, bv + 3, bv + 2, bv + 1, 0);
    }

    /* Front collet disc (bridges/hands sit on top of front arbors!) + Rear Ruby Bearing for Exhibition Caseback */
    int fc = add_v(M, (v3_t){0, 0, hz * 0.92f}, (v3_t){0, 0, 1});
    int fr = M->nv;
    for (int i = 0; i < 6; i++) {
        float a = ((float)i / 6.0f) * 2.0f * PI_F;
        add_v(M, (v3_t){cosf(a) * hub_r, sinf(a) * hub_r, hz * 0.86f}, (v3_t){cosf(a) * 0.35f, sinf(a) * 0.35f, 0.93f});
    }
    for (int i = 0; i < 6; i++) add_tri(M, fc, fr + i, fr + (i + 1) % 6, 1);
    add_jewel_boss(M, 0, 0, -hz * 0.85f, hub_r, hz * 0.65f, 6, -1.0f, 2, 1);

    free(ang); free(rad);
    bake_mesh_ao(M, 28, 0.36f, 0.45f);
    printf("  [mesh] GEAR_%dT%s: %4d verts, %4d tris\n", teeth, club_escape ? "_ESC" : "    ", M->nv, M->nt);
}

static void build_balance_wheel(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    const int segs = 24;
    float r_in = 0.214f, r_out = 0.268f, hz = 0.032f;

    for (int side = 0; side < 2; side++) {
        float z = side == 0 ? hz : -hz, zd = side == 0 ? 1.0f : -1.0f;
        int fv = M->nv;
        for (int i = 0; i < segs; i++) {
            float a = ((float)i / segs) * 2.0f * PI_F;
            float ca = cosf(a), sa = sinf(a);
            add_v(M, (v3_t){ca * r_out, sa * r_out, z}, (v3_t){ca * 0.34f, sa * 0.34f, zd * 0.94f});
            add_v(M, (v3_t){ca * r_in,  sa * r_in,  z}, (v3_t){-ca * 0.30f, -sa * 0.30f, zd * 0.95f});
        }
        for (int i = 0; i < segs; i++) {
            int in = (i + 1) % segs;
            add_quad(M, fv + i * 2 + 1, fv + i * 2, fv + in * 2, fv + in * 2 + 1, 0);
        }
    }
    for (int i = 0; i < segs; i++) {
        int in = (i + 1) % segs;
        float a0 = ((float)i / segs) * 2.0f * PI_F, a1 = ((float)in / segs) * 2.0f * PI_F;
        v3_t p0 = {cosf(a0) * r_out, sinf(a0) * r_out,  hz};
        v3_t p1 = {cosf(a1) * r_out, sinf(a1) * r_out,  hz};
        v3_t p2 = {cosf(a1) * r_out, sinf(a1) * r_out, -hz};
        v3_t p3 = {cosf(a0) * r_out, sinf(a0) * r_out, -hz};
        v3_t fn = {cosf((a0 + a1) * 0.5f), sinf((a0 + a1) * 0.5f), 0.0f};
        int bv = M->nv;
        add_v(M, p0, fn); add_v(M, p3, fn); add_v(M, p2, fn); add_v(M, p1, fn);
        add_quad(M, bv, bv + 1, bv + 2, bv + 3, 0);
    }
    for (int k = 0; k < 8; k++) {
        float a = ((float)k / 8.0f) * 2.0f * PI_F + 0.20f;
        float ca = cosf(a), sa = sinf(a);
        add_ridge_bar(M, ca * (r_out - 0.005f), sa * (r_out - 0.005f),
                         ca * (r_out + 0.036f), sa * (r_out + 0.036f),
                         0.015f, 0.020f, -hz * 0.2f, hz * 0.9f, 1.0f, 1);
    }
    for (int s = 0; s < 3; s++) {
        float a = ((float)s / 3.0f) * 2.0f * PI_F;
        add_ridge_bar(M, cosf(a) * 0.045f, sinf(a) * 0.045f, cosf(a) * (r_in + 0.01f), sinf(a) * (r_in + 0.01f),
                      0.022f, 0.016f, -hz * 0.1f, hz * 0.85f, 1.0f, 0);
    }
    add_jewel_boss(M, 0, 0,  hz * 0.8f, 0.068f, 0.028f, 6,  1.0f, 2, 1);
    add_jewel_boss(M, 0, 0, -hz * 0.8f, 0.068f, 0.028f, 6, -1.0f, 2, 1);

    bake_mesh_ao(M, 28, 0.35f, 0.50f);
    printf("  [mesh] BALANCE:    %4d verts, %4d tris\n", M->nv, M->nt);
}

static void build_pallet_fork(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    add_ridge_bar(M, -0.02f, 0.00f,  0.16f, -0.02f, 0.018f, 0.014f, -0.010f, 0.020f, 1.0f, 1);
    add_ridge_bar(M,  0.00f, 0.00f, -0.08f,  0.11f, 0.018f, 0.016f, -0.010f, 0.020f, 1.0f, 1);
    add_ridge_bar(M,  0.00f, 0.00f, -0.10f, -0.09f, 0.018f, 0.016f, -0.010f, 0.020f, 1.0f, 1);
    add_jewel_boss(M, -0.085f,  0.115f, 0.020f, 0.025f, 0.015f, 5, 1.0f, 2, 0);
    add_jewel_boss(M, -0.105f, -0.095f, 0.020f, 0.025f, 0.015f, 5, 1.0f, 2, 0);
    add_jewel_boss(M,  0.00f,   0.00f,  0.020f, 0.030f, 0.015f, 5, 1.0f, 2, 0);
    bake_mesh_ao(M, 20, 0.25f, 0.62f);
    printf("  [mesh] PALLET:     %4d verts, %4d tris\n", M->nv, M->nt);
}

static void add_faceted_blade(mesh_t *M, float y0, float y1, float w0, float w1,
                              float z_edge, float z_ridge, uint8_t mat) {
    int bv = M->nv;
    add_v(M, (v3_t){-w0, y0, z_edge},  (v3_t){-0.62f, 0.0f, 0.78f});
    add_v(M, (v3_t){  0, y0, z_ridge}, (v3_t){-0.30f, 0.0f, 0.95f});
    add_v(M, (v3_t){-w1, y1, z_edge},  (v3_t){-0.62f, 0.0f, 0.78f});
    add_v(M, (v3_t){  0, y1, z_ridge}, (v3_t){-0.30f, 0.0f, 0.95f});
    add_quad(M, bv, bv + 1, bv + 3, bv + 2, mat);

    int rv = M->nv;
    add_v(M, (v3_t){  0, y0, z_ridge}, (v3_t){ 0.30f, 0.0f, 0.95f});
    add_v(M, (v3_t){ w0, y0, z_edge},  (v3_t){ 0.62f, 0.0f, 0.78f});
    add_v(M, (v3_t){  0, y1, z_ridge}, (v3_t){ 0.30f, 0.0f, 0.95f});
    add_v(M, (v3_t){ w1, y1, z_edge},  (v3_t){ 0.62f, 0.0f, 0.78f});
    add_quad(M, rv, rv + 1, rv + 3, rv + 2, mat);
}

static void build_hand_hour(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    add_faceted_blade(M, -0.15f,  0.00f, 0.018f, 0.038f, 0.00f, 0.022f, 0);
    add_faceted_blade(M,  0.00f,  0.37f, 0.036f, 0.024f, 0.00f, 0.022f, 0);
    add_bezel_ring(M, 0.0f, 0.43f, 0.038f, 0.068f, 0.00f, 0.022f, 8, 0);
    add_faceted_blade(M,  0.49f,  0.64f, 0.022f, 0.004f, 0.00f, 0.022f, 0);
    add_jewel_boss(M, 0, 0, 0.016f, 0.064f, 0.018f, 6, 1.0f, 1, 0);
    bake_mesh_ao(M, 16, 0.25f, 0.70f);
    printf("  [mesh] HAND_HR:    %4d verts, %4d tris\n", M->nv, M->nt);
}

static void build_hand_minute(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    add_faceted_blade(M, -0.18f,  0.00f, 0.014f, 0.030f, 0.00f, 0.020f, 0);
    add_faceted_blade(M,  0.00f,  0.62f, 0.028f, 0.019f, 0.00f, 0.020f, 0);
    add_bezel_ring(M, 0.0f, 0.675f, 0.030f, 0.054f, 0.00f, 0.020f, 8, 0);
    add_faceted_blade(M,  0.72f,  0.93f, 0.019f, 0.004f, 0.00f, 0.020f, 0);
    add_jewel_boss(M, 0, 0, 0.014f, 0.052f, 0.016f, 6, 1.0f, 1, 0);
    bake_mesh_ao(M, 16, 0.25f, 0.72f);
    printf("  [mesh] HAND_MIN:   %4d verts, %4d tris\n", M->nv, M->nt);
}

static void build_hand_second(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    add_faceted_blade(M, -0.26f,  0.00f, 0.014f, 0.018f, 0.00f, 0.016f, 0);
    add_bezel_ring(M, 0.0f, -0.20f, 0.024f, 0.046f, 0.00f, 0.016f, 8, 0);
    add_faceted_blade(M,  0.00f,  0.95f, 0.018f, 0.005f, 0.00f, 0.016f, 0);
    add_jewel_boss(M, 0, 0, 0.012f, 0.048f, 0.028f, 8, 1.0f, 2, 1);
    bake_mesh_ao(M, 16, 0.20f, 0.76f);
    printf("  [mesh] HAND_SEC:   %4d verts, %4d tris\n", M->nv, M->nt);
}

static void build_hand_sub(mesh_t *M) {
    memset(M, 0, sizeof(*M));
    add_faceted_blade(M, -0.055f, 0.00f, 0.010f, 0.020f, 0.00f, 0.015f, 0);
    add_faceted_blade(M,  0.00f,  0.205f, 0.020f, 0.003f, 0.00f, 0.015f, 0);
    add_jewel_boss(M, 0, 0, 0.012f, 0.032f, 0.018f, 6, 1.0f, 1, 0);
    bake_mesh_ao(M, 16, 0.15f, 0.74f);
    printf("  [mesh] HAND_SUB:   %4d verts, %4d tris\n", M->nv, M->nt);
}

static void emit_mesh(FILE *f, const char *name, const mesh_t *M) {
    fprintf(f, "#define MESH_%s_NV %d\n#define MESH_%s_NT %d\n", name, M->nv, name, M->nt);
    fprintf(f, "static const baked_vtx_t MESH_%s_V[%d] = {\n", name, M->nv);
    for (int i = 0; i < M->nv; i++) {
        int x  = (int)clampf(roundf(M->v[i].x * 16384.0f), -32767.0f, 32767.0f);
        int y  = (int)clampf(roundf(M->v[i].y * 16384.0f), -32767.0f, 32767.0f);
        int z  = (int)clampf(roundf(M->v[i].z * 16384.0f), -32767.0f, 32767.0f);
        int nx = (int)clampf(roundf(M->n[i].x * 127.0f), -127.0f, 127.0f);
        int ny = (int)clampf(roundf(M->n[i].y * 127.0f), -127.0f, 127.0f);
        int nz = (int)clampf(roundf(M->n[i].z * 127.0f), -127.0f, 127.0f);
        int ao = (int)clampf(roundf(M->ao[i]  * 255.0f), 0.0f, 255.0f);
        fprintf(f, "{%d,%d,%d,%d,%d,%d,%d},", x, y, z, nx, ny, nz, ao);
        if ((i & 3) == 3) fprintf(f, "\n");
    }
    fprintf(f, "\n};\n");
    fprintf(f, "static const baked_tri_t MESH_%s_T[%d] = {\n", name, M->nt);
    for (int i = 0; i < M->nt; i++) {
        fprintf(f, "{%u,%u,%u,%u},", M->t[i][0], M->t[i][1], M->t[i][2], M->mat[i]);
        if ((i & 7) == 7) fprintf(f, "\n");
    }
    fprintf(f, "\n};\n\n");
}

int main(void) {
    printf("=== POCKET WATCH Horology PBR & CAD Asset Baker (v2 Optimized) ===\n");

    static uint16_t matcaps[MATCAP_COUNT][MATCAP_N * MATCAP_N];
    for (int k = 0; k < MATCAP_COUNT; k++) bake_matcap(matcaps[k], MATCAP_N, k);

    FILE *fm = fopen("games/sim/pocketwatch/main/baked_matcaps.h", "wb");
    if (!fm) { perror("open baked_matcaps.h"); return 1; }
    fprintf(fm, "// Auto-generated by tools/bake_watch.c — 7 Path-Traced 128x128 Horology PBR MatCaps\n"
                "#pragma once\n#include <stdint.h>\n"
                "#define MATCAP_N     %d\n#define MATCAP_COUNT %d\n"
                "static const uint16_t BAKED_MATCAPS[MATCAP_COUNT][MATCAP_N * MATCAP_N] = {\n",
                MATCAP_N, MATCAP_COUNT);
    for (int k = 0; k < MATCAP_COUNT; k++) {
        fprintf(fm, " {\n");
        for (int i = 0; i < MATCAP_N * MATCAP_N; i++) {
            fprintf(fm, "0x%04x,", matcaps[k][i]);
            if ((i & 15) == 15) fprintf(fm, "\n");
        }
        fprintf(fm, " },\n");
    }
    fprintf(fm, "};\n");
    fclose(fm);

    bake_moondisc();
    FILE *fd = fopen("games/sim/pocketwatch/main/baked_moondisc.h", "wb");
    if (!fd) { perror("open baked_moondisc.h"); return 1; }
    fprintf(fd, "// Auto-generated by tools/bake_watch.c — 128x128 Starry Cobalt Enamel Moonphase Disc\n"
                "#pragma once\n#include <stdint.h>\n#define MOON_N %d\n"
                "static const uint16_t BAKED_MOONDISC[MOON_N * MOON_N] = {\n", MOON_N);
    for (int i = 0; i < MOON_N * MOON_N; i++) {
        fprintf(fd, "0x%04x,", s_moondisc[i]);
        if ((i & 15) == 15) fprintf(fd, "\n");
    }
    fprintf(fd, "};\n");
    fclose(fd);

    static mesh_t m_case, m_bridges, m_back, m_rotor, m_g22, m_g18, m_g15, m_g10, m_bal, m_pal, m_hr, m_min, m_sec, m_sub;
    build_case(&m_case);
    build_bridges(&m_bridges);
    build_back_bridges(&m_back);
    build_rotor(&m_rotor);
    /* Crisp bold horological gears with deep 3D tooth sidewalls for bezel-free gyro interior! */
    build_involute_gear(&m_g22, 16, 0.212f, 0.262f, 0.308f, 0.062f, 5, 0);
    build_involute_gear(&m_g18, 12, 0.164f, 0.208f, 0.252f, 0.056f, 4, 0);
    build_involute_gear(&m_g15, 12, 0.125f, 0.165f, 0.218f, 0.048f, 4, 1);
    build_involute_gear(&m_g10, 10, 0.092f, 0.132f, 0.172f, 0.050f, 3, 0);
    build_balance_wheel(&m_bal);
    build_pallet_fork(&m_pal);
    build_hand_hour(&m_hr);
    build_hand_minute(&m_min);
    build_hand_second(&m_sec);
    build_hand_sub(&m_sub);

    FILE *fmesh = fopen("games/sim/pocketwatch/main/baked_meshes.h", "wb");
    if (!fmesh) { perror("open baked_meshes.h"); return 1; }
    fprintf(fmesh, "// Auto-generated by tools/bake_watch.c — 14 Articulated 3D Bezel-Free Gyro-Rotor Watch Meshes + Baked AO\n"
                   "#pragma once\n#include <stdint.h>\n"
                   "typedef struct { int16_t x, y, z; int8_t nx, ny, nz; uint8_t ao; } baked_vtx_t;\n"
                   "typedef struct { uint16_t a, b, c; uint8_t mat; } baked_tri_t;\n\n");
    emit_mesh(fmesh, "CASE",    &m_case);
    emit_mesh(fmesh, "BRIDGES", &m_bridges);
    emit_mesh(fmesh, "BACK",    &m_back);
    emit_mesh(fmesh, "ROTOR",   &m_rotor);
    emit_mesh(fmesh, "GEAR22",  &m_g22);
    emit_mesh(fmesh, "GEAR18",  &m_g18);
    emit_mesh(fmesh, "GEAR15",  &m_g15);
    emit_mesh(fmesh, "GEAR10",  &m_g10);
    emit_mesh(fmesh, "BALANCE", &m_bal);
    emit_mesh(fmesh, "PALLET",  &m_pal);
    emit_mesh(fmesh, "HANDHR",  &m_hr);
    emit_mesh(fmesh, "HANDMIN", &m_min);
    emit_mesh(fmesh, "HANDSEC", &m_sec);
    emit_mesh(fmesh, "HANDSUB", &m_sub);
    fclose(fmesh);

    int tot_v = m_case.nv + m_bridges.nv + m_back.nv + m_rotor.nv + m_g22.nv + m_g18.nv + m_g15.nv + m_g10.nv +
                m_bal.nv + m_pal.nv + m_hr.nv + m_min.nv + m_sec.nv + m_sub.nv;
    int tot_t = m_case.nt + m_bridges.nt + m_back.nt + m_rotor.nt + m_g22.nt + m_g18.nt + m_g15.nt + m_g10.nt +
                m_bal.nt + m_pal.nt + m_hr.nt + m_min.nt + m_sec.nt + m_sub.nt;
    printf("=== Done! Total baked CAD library: %d verts, %d tris (~%.1f KB flash) ===\n",
           tot_v, tot_t, (tot_v * 10.0f + tot_t * 7.0f) / 1024.0f);
    return 0;
}
