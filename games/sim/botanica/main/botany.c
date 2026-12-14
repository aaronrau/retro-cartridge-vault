// BOTANICA 3D — Procedural High-Detail 3D Botanical Plant & Designer Planter Generator.
#include "botany.h"

#include <math.h>
#include <stddef.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float smoothstep(float e0, float e1, float x)
{
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline vec3_t v3(float x, float y, float z) { return (vec3_t){x, y, z}; }
static inline vec3_t v3_add(vec3_t a, vec3_t b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline vec3_t v3_sub(vec3_t a, vec3_t b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline vec3_t v3_mul(vec3_t a, float s)  { return v3(a.x * s, a.y * s, a.z * s); }

static inline vec3_t v3_cross(vec3_t a, vec3_t b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static inline vec3_t v3_norm(vec3_t a)
{
    float d2 = a.x * a.x + a.y * a.y + a.z * a.z;
    if (d2 < 1e-10f) return v3(0, 1, 0);
    float xhalf = 0.5f * d2;
    uint32_t i;
    __builtin_memcpy(&i, &d2, sizeof(i));
    i = 0x5f3759dfu - (i >> 1);
    float y;
    __builtin_memcpy(&y, &i, sizeof(y));
    y = y * (1.5f - xhalf * y * y);
    return v3_mul(a, y);
}

static inline vec3_t apply_sway(vec3_t p, const botany_state_t *st, float phase)
{
    float h = p.y - 0.92f;
    if (h <= 0.0f) return p;
    float bend = h * h * 0.24f;
    float wind_x = sinf(st->time * 1.45f + phase) * 0.045f * bend;
    float wind_z = cosf(st->time * 1.15f + phase * 1.3f) * 0.038f * bend;
    p.x += st->sway_x * bend + wind_x;
    p.z += st->sway_z * bend + wind_z;
    p.y += st->bounce * h * 0.055f;
    return p;
}

const char *botany_species_name(plant_species_t s)
{
    static const char *const N[SPECIES_COUNT] = {"MONSTERA", "SAKURA", "SUNFLOWER", "ORCHID"};
    return N[s % SPECIES_COUNT];
}

const char *botany_pot_name(plant_pot_t p)
{
    static const char *const N[POT_COUNT] = {"TERRACOTTA", "CELADON", "OBSIDIAN", "PORCELAIN"};
    return N[p % POT_COUNT];
}

int botany_stage_index(float growth)
{
    if (growth < 0.06f) return 0;
    if (growth < 0.22f) return 1;
    if (growth < 0.44f) return 2;
    if (growth < 0.68f) return 3;
    if (growth < 0.88f) return 4;
    return 5;
}

const char *botany_stage_name(float growth)
{
    static const char *const S[6] = {"SEED", "SPROUT", "SEEDLING", "YOUNG", "BUDDING", "BLOOM"};
    return S[botany_stage_index(growth)];
}

/* ---------------- Designer 3D Lathe Planter + Saucer + Inner Lip ---------------- */

typedef struct {
    float r, y, ao;
    e3d_mat_t mat;
    float cr, cg, cb;
} lathe_pt_t;

static void emit_lathe(const lathe_pt_t *pts, int npts, int segs)
{
    float ctab[28], stab[28];
    if (segs > 26) segs = 26;
    for (int s = 0; s <= segs; s++) {
        float a = (float)s * (float)(2.0 * M_PI) / (float)segs;
        ctab[s] = cosf(a);
        stab[s] = sinf(a);
    }

    for (int i = 0; i < npts - 1; i++) {
        const lathe_pt_t *p0 = &pts[i];
        const lathe_pt_t *p1 = &pts[i + 1];
        /* Outward radial normal from profile tangent (dr, dy) -> (dy, -dr) */
        float dr = p1->r - p0->r;
        float dy = p1->y - p0->y;
        float nl = sqrtf(dr * dr + dy * dy);
        if (nl < 1e-5f) continue;
        float nr =  dy / nl;
        float ny = -dr / nl;

        /* Smooth vertex normals by blending with neighboring segment when smooth */
        float nr0 = nr, ny0 = ny, nr1 = nr, ny1 = ny;
        if (i > 0 && pts[i].mat == pts[i - 1].mat) {
            float drp = p0->r - pts[i - 1].r, dyp = p0->y - pts[i - 1].y;
            float lp = sqrtf(drp * drp + dyp * dyp);
            if (lp > 1e-5f && (drp * dr + dyp * dy) > 0.35f * lp * nl) {
                float tr = nr + dyp / lp, ty = ny - drp / lp;
                float tl = sqrtf(tr * tr + ty * ty) + 1e-6f;
                nr0 = tr / tl; ny0 = ty / tl;
            }
        }
        if (i + 2 < npts && pts[i + 1].mat == pts[i + 2].mat) {
            float drn = pts[i + 2].r - p1->r, dyn = pts[i + 2].y - p1->y;
            float ln = sqrtf(drn * drn + dyn * dyn);
            if (ln > 1e-5f && (drn * dr + dyn * dy) > 0.35f * ln * nl) {
                float tr = nr + dyn / ln, ty = ny - drn / ln;
                float tl = sqrtf(tr * tr + ty * ty) + 1e-6f;
                nr1 = tr / tl; ny1 = ty / tl;
            }
        }

        uint8_t v0 = (uint8_t)clampf(p0->y * 230.0f, 0.0f, 255.0f);
        uint8_t v1 = (uint8_t)clampf(p1->y * 230.0f, 0.0f, 255.0f);

        for (int s = 0; s < segs; s++) {
            float ca = ctab[s],     sa = stab[s];
            float cb = ctab[s + 1], sb = stab[s + 1];
            uint8_t u0 = (uint8_t)((s * 255) / segs);
            uint8_t u1 = (uint8_t)(((s + 1) * 255) / segs);

            e3d_vtx_t va = {
                .pos = v3(p0->r * ca, p0->y, p0->r * sa),
                .nrm = v3(nr0 * ca, ny0, nr0 * sa),
                .r = p0->cr, .g = p0->cg, .b = p0->cb, .ao = p0->ao, .u = u0, .v = v0
            };
            e3d_vtx_t vb = {
                .pos = v3(p0->r * cb, p0->y, p0->r * sb),
                .nrm = v3(nr0 * cb, ny0, nr0 * sb),
                .r = p0->cr, .g = p0->cg, .b = p0->cb, .ao = p0->ao, .u = u1, .v = v0
            };
            e3d_vtx_t vc = {
                .pos = v3(p1->r * cb, p1->y, p1->r * sb),
                .nrm = v3(nr1 * cb, ny1, nr1 * sb),
                .r = p1->cr, .g = p1->cg, .b = p1->cb, .ao = p1->ao, .u = u1, .v = v1
            };
            e3d_vtx_t vd = {
                .pos = v3(p1->r * ca, p1->y, p1->r * sa),
                .nrm = v3(nr1 * ca, ny1, nr1 * sa),
                .r = p1->cr, .g = p1->cg, .b = p1->cb, .ao = p1->ao, .u = u0, .v = v1
            };
            /* Winding: outward counter-clockwise when viewed from outside (+screen area) */
            e3d_submit_quad(&va, &vb, &vc, &vd, p0->mat, 0);
        }
    }
}

static void emit_pot(plant_pot_t pot, float *out_radius)
{
    const int SEGS = 18;
    if (pot == POT_TERRA) {
        /* Classic Florentine hand-thrown terracotta pot + matching clay saucer */
        const float r = 0.78f, g = 0.41f, b = 0.27f;
        const float rd = 0.68f, gd = 0.34f, bd = 0.22f;
        const lathe_pt_t P[] = {
            /* Saucer */
            {0.50f, 0.00f, 0.36f, MAT_POT_TERRA, rd, gd, bd},
            {0.62f, 0.04f, 0.72f, MAT_POT_TERRA, r,  g,  b },
            {0.65f, 0.13f, 0.94f, MAT_POT_TERRA, r,  g,  b },
            {0.58f, 0.14f, 0.62f, MAT_POT_TERRA, rd, gd, bd},
            {0.48f, 0.09f, 0.42f, MAT_POT_TERRA, rd, gd, bd},
            /* Pot tapered body */
            {0.47f, 0.11f, 0.56f, MAT_POT_TERRA, rd, gd, bd},
            {0.55f, 0.44f, 0.88f, MAT_POT_TERRA, r,  g,  b },
            {0.65f, 0.80f, 0.94f, MAT_POT_TERRA, r,  g,  b },
            /* Florentine stepped collar rim */
            {0.72f, 0.83f, 0.86f, MAT_POT_TERRA, r,  g,  b },
            {0.75f, 1.03f, 1.00f, MAT_POT_TERRA, r * 1.04f, g * 1.04f, b * 1.04f},
            {0.72f, 1.07f, 1.00f, MAT_POT_TERRA, r * 1.05f, g * 1.05f, b * 1.05f},
            {0.64f, 1.06f, 0.86f, MAT_POT_TERRA, rd, gd, bd},
            /* Inner wall descending into soil */
            {0.61f, 0.88f, 0.42f, MAT_POT_TERRA, rd * 0.75f, gd * 0.75f, bd * 0.75f},
        };
        emit_lathe(P, (int)(sizeof(P) / sizeof(P[0])), SEGS);
        *out_radius = 0.65f;
    } else if (pot == POT_CELADON) {
        /* Artisan rounded Celadon jade glazed ceramic planter */
        const float r = 0.44f, g = 0.69f, b = 0.62f;
        const float rl = 0.56f, gl = 0.78f, bl = 0.72f;
        const float rd = 0.30f, gd = 0.50f, bd = 0.45f;
        const lathe_pt_t P[] = {
            {0.46f, 0.00f, 0.38f, MAT_POT_GLAZE, rd, gd, bd},
            {0.58f, 0.10f, 0.74f, MAT_POT_GLAZE, r,  g,  b },
            {0.72f, 0.36f, 0.94f, MAT_POT_GLAZE, r,  g,  b },
            {0.76f, 0.66f, 1.00f, MAT_POT_GLAZE, rl, gl, bl},
            {0.71f, 0.92f, 0.98f, MAT_POT_GLAZE, rl, gl, bl},
            {0.73f, 1.03f, 1.00f, MAT_POT_GLAZE, rl, gl, bl},
            {0.68f, 1.07f, 1.00f, MAT_POT_GLAZE, rl, gl, bl},
            {0.62f, 1.04f, 0.82f, MAT_POT_GLAZE, rd, gd, bd},
            {0.60f, 0.88f, 0.42f, MAT_POT_GLAZE, rd * 0.72f, gd * 0.72f, bd * 0.72f},
        };
        emit_lathe(P, (int)(sizeof(P) / sizeof(P[0])), SEGS);
        *out_radius = 0.66f;
    } else if (pot == POT_OBSIDIAN) {
        /* Modern architectural fluted matte-obsidian ceramic with brushed-brass trim & saucer */
        const float r = 0.19f, g = 0.21f, b = 0.24f;
        const float br = 0.86f, bg = 0.69f, bb = 0.34f;
        const lathe_pt_t P[] = {
            /* Brushed brass coaster tray */
            {0.54f, 0.00f, 0.42f, MAT_BRASS, br * 0.75f, bg * 0.75f, bb * 0.75f},
            {0.65f, 0.03f, 0.85f, MAT_BRASS, br, bg, bb},
            {0.66f, 0.10f, 1.00f, MAT_BRASS, br, bg, bb},
            {0.58f, 0.10f, 0.62f, MAT_BRASS, br * 0.7f, bg * 0.7f, bb * 0.7f},
            /* Architectural fluted charcoal body */
            {0.56f, 0.11f, 0.60f, MAT_POT_MATTE, r * 0.85f, g * 0.85f, b * 0.85f},
            {0.61f, 0.48f, 0.92f, MAT_POT_MATTE, r, g, b},
            {0.67f, 0.90f, 0.98f, MAT_POT_MATTE, r * 1.08f, g * 1.08f, b * 1.08f},
            /* Brushed brass collar accent */
            {0.69f, 0.94f, 0.96f, MAT_BRASS, br, bg, bb},
            {0.70f, 1.05f, 1.00f, MAT_BRASS, br, bg, bb},
            {0.65f, 1.07f, 0.96f, MAT_BRASS, br * 0.9f, bg * 0.9f, bb * 0.9f},
            {0.61f, 1.04f, 0.72f, MAT_POT_MATTE, r * 0.7f, g * 0.7f, b * 0.7f},
            {0.59f, 0.88f, 0.38f, MAT_POT_MATTE, r * 0.5f, g * 0.5f, b * 0.5f},
        };
        emit_lathe(P, (int)(sizeof(P) / sizeof(P[0])), SEGS);
        *out_radius = 0.66f;
    } else {
        /* Scandinavian lustrous bone-china porcelain pot on warm walnut wood ring stand */
        const float r = 0.93f, g = 0.91f, b = 0.87f;
        const float wr = 0.46f, wg = 0.28f, wb = 0.17f;
        const lathe_pt_t P[] = {
            /* Warm walnut pedestal ring */
            {0.48f, 0.00f, 0.40f, MAT_WOOD, wr * 0.78f, wg * 0.78f, wb * 0.78f},
            {0.56f, 0.04f, 0.80f, MAT_WOOD, wr, wg, wb},
            {0.57f, 0.18f, 0.96f, MAT_WOOD, wr * 1.08f, wg * 1.08f, wb * 1.08f},
            {0.51f, 0.18f, 0.60f, MAT_WOOD, wr * 0.75f, wg * 0.75f, wb * 0.75f},
            /* Bone-china tapered bowl */
            {0.50f, 0.19f, 0.64f, MAT_POT_PORC, r * 0.90f, g * 0.90f, b * 0.90f},
            {0.63f, 0.50f, 0.95f, MAT_POT_PORC, r, g, b},
            {0.72f, 0.86f, 1.00f, MAT_POT_PORC, r, g, b},
            {0.73f, 1.04f, 1.00f, MAT_POT_PORC, r, g, b},
            {0.68f, 1.07f, 1.00f, MAT_POT_PORC, r, g, b},
            {0.63f, 1.04f, 0.82f, MAT_POT_PORC, r * 0.86f, g * 0.86f, b * 0.86f},
            {0.60f, 0.88f, 0.45f, MAT_POT_PORC, r * 0.65f, g * 0.65f, b * 0.65f},
        };
        emit_lathe(P, (int)(sizeof(P) / sizeof(P[0])), SEGS);
        *out_radius = 0.62f;
    }
}

/* ---------------- Sculpted 3D Organic Soil Mound + Decorative River Pebbles ---------------- */

static void emit_pebble(vec3_t c, float rx, float ry, float rz, float cr, float cg, float cb)
{
    const int SEG = 6;
    vec3_t top = v3(c.x, c.y + ry, c.z);
    for (int i = 0; i < SEG; i++) {
        float a0 = (float)i * (float)(2.0 * M_PI) / (float)SEG;
        float a1 = (float)(i + 1) * (float)(2.0 * M_PI) / (float)SEG;
        vec3_t p0 = v3(c.x + cosf(a0) * rx, c.y, c.z + sinf(a0) * rz);
        vec3_t p1 = v3(c.x + cosf(a1) * rx, c.y, c.z + sinf(a1) * rz);
        e3d_vtx_t vt = {.pos = top, .nrm = v3(0, 1, 0), .r = cr, .g = cg, .b = cb, .ao = 0.95f, .u = 128, .v = 128};
        e3d_vtx_t v0 = {.pos = p0,  .nrm = v3_norm(v3(cosf(a0), 0.45f, sinf(a0))), .r = cr, .g = cg, .b = cb, .ao = 0.62f, .u = 64, .v = 180};
        e3d_vtx_t v1 = {.pos = p1,  .nrm = v3_norm(v3(cosf(a1), 0.45f, sinf(a1))), .r = cr, .g = cg, .b = cb, .ao = 0.62f, .u = 192, .v = 180};
        e3d_submit_tri(&vt, &v0, &v1, MAT_POT_PORC, 0);
    }
}

static void emit_soil(const botany_state_t *st)
{
    const int SEGS = 16;
    const float RINGS[4] = {0.0f, 0.22f, 0.44f, 0.62f};
    const float HBASE[4] = {0.985f, 0.972f, 0.946f, 0.905f};
    const float AO[4]    = {0.90f, 0.94f, 0.82f, 0.48f};
    const float sr = 0.56f, sg = 0.42f, sb = 0.31f;

    e3d_vtx_t center = {
        .pos = v3(0.0f, HBASE[0], 0.0f),
        .nrm = v3(0.0f, 1.0f, 0.0f),
        .r = sr, .g = sg, .b = sb, .ao = AO[0], .u = 128, .v = 128
    };

    for (int ring = 0; ring < 3; ring++) {
        for (int s = 0; s < SEGS; s++) {
            float a0 = (float)s * (float)(2.0 * M_PI) / (float)SEGS;
            float a1 = (float)(s + 1) * (float)(2.0 * M_PI) / (float)SEGS;
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);

            /* Subtle organic clod bumps */
            float bump00 = sinf(a0 * 5.0f + ring * 1.7f) * 0.011f;
            float bump01 = sinf(a1 * 5.0f + ring * 1.7f) * 0.011f;
            float bump10 = sinf(a0 * 5.0f + (ring + 1) * 1.7f) * 0.011f;
            float bump11 = sinf(a1 * 5.0f + (ring + 1) * 1.7f) * 0.011f;

            float r1 = RINGS[ring + 1];
            e3d_vtx_t o0 = {
                .pos = v3(r1 * c0, HBASE[ring + 1] + bump10, r1 * s0),
                .nrm = v3_norm(v3(c0 * 0.22f, 0.97f, s0 * 0.22f)),
                .r = sr, .g = sg, .b = sb, .ao = AO[ring + 1],
                .u = (uint8_t)clampf(128.0f + c0 * r1 * 190.0f, 0.0f, 255.0f),
                .v = (uint8_t)clampf(128.0f + s0 * r1 * 190.0f, 0.0f, 255.0f),
            };
            e3d_vtx_t o1 = {
                .pos = v3(r1 * c1, HBASE[ring + 1] + bump11, r1 * s1),
                .nrm = v3_norm(v3(c1 * 0.22f, 0.97f, s1 * 0.22f)),
                .r = sr, .g = sg, .b = sb, .ao = AO[ring + 1],
                .u = (uint8_t)clampf(128.0f + c1 * r1 * 190.0f, 0.0f, 255.0f),
                .v = (uint8_t)clampf(128.0f + s1 * r1 * 190.0f, 0.0f, 255.0f),
            };

            if (ring == 0) {
                e3d_submit_tri(&center, &o0, &o1, MAT_SOIL, 0);
            } else {
                float r0 = RINGS[ring];
                e3d_vtx_t i0 = {
                    .pos = v3(r0 * c0, HBASE[ring] + bump00, r0 * s0),
                    .nrm = v3_norm(v3(c0 * 0.14f, 0.99f, s0 * 0.14f)),
                    .r = sr, .g = sg, .b = sb, .ao = AO[ring],
                    .u = (uint8_t)clampf(128.0f + c0 * r0 * 190.0f, 0.0f, 255.0f),
                    .v = (uint8_t)clampf(128.0f + s0 * r0 * 190.0f, 0.0f, 255.0f),
                };
                e3d_vtx_t i1 = {
                    .pos = v3(r0 * c1, HBASE[ring] + bump01, r0 * s1),
                    .nrm = v3_norm(v3(c1 * 0.14f, 0.99f, s1 * 0.14f)),
                    .r = sr, .g = sg, .b = sb, .ao = AO[ring],
                    .u = (uint8_t)clampf(128.0f + c1 * r0 * 190.0f, 0.0f, 255.0f),
                    .v = (uint8_t)clampf(128.0f + s1 * r0 * 190.0f, 0.0f, 255.0f),
                };
                e3d_submit_quad(&i0, &o0, &o1, &i1, MAT_SOIL, 0);
            }
        }
    }

    /* Decorative smooth river stones nestled naturally in soil */
    emit_pebble(v3( 0.34f, 0.945f,  0.19f), 0.085f, 0.048f, 0.068f, 0.68f, 0.65f, 0.60f);
    emit_pebble(v3(-0.36f, 0.942f,  0.14f), 0.072f, 0.042f, 0.064f, 0.44f, 0.45f, 0.47f);
    emit_pebble(v3( 0.12f, 0.944f, -0.37f), 0.082f, 0.044f, 0.072f, 0.76f, 0.72f, 0.66f);
    emit_pebble(v3(-0.24f, 0.946f, -0.30f), 0.064f, 0.038f, 0.056f, 0.58f, 0.54f, 0.50f);

    /* Visible nestled botanical seed when growth is just beginning */
    if (st->growth < 0.10f) {
        float emerge = smoothstep(0.0f, 0.08f, st->growth);
        emit_pebble(v3(0.0f, 0.985f + emerge * 0.04f, 0.0f),
                    0.065f, 0.075f, 0.052f, 0.58f, 0.42f, 0.24f);
    }
}

/* ---------------- Sculpted Curved 3D Stems, Botanical Leaves & Blossoms ---------------- */

static vec3_t bezier2(vec3_t a, vec3_t b, vec3_t c, float t)
{
    float u = 1.0f - t;
    return v3(
        u * u * a.x + 2.0f * u * t * b.x + t * t * c.x,
        u * u * a.y + 2.0f * u * t * b.y + t * t * c.y,
        u * u * a.z + 2.0f * u * t * b.z + t * t * c.z
    );
}

static vec3_t bezier2_tan(vec3_t a, vec3_t b, vec3_t c, float t)
{
    float u = 1.0f - t;
    return v3_norm(v3(
        2.0f * u * (b.x - a.x) + 2.0f * t * (c.x - b.x),
        2.0f * u * (b.y - a.y) + 2.0f * t * (c.y - b.y),
        2.0f * u * (b.z - a.z) + 2.0f * t * (c.z - b.z)
    ));
}

/* Smooth curved cylindrical 3D stem/branch (quadratic Bezier swept with 6 radial facets) */
static vec3_t emit_curved_stem(const botany_state_t *st, vec3_t p0, vec3_t p1, vec3_t p2,
                               float r0, float r1, int segs, int sides,
                               float cr, float cg, float cb, e3d_mat_t mat, float phase)
{
    if (sides > 8) sides = 8;
    vec3_t ring_p[2][9], ring_n[2][9];
    vec3_t last_c = p0;

    for (int i = 0; i <= segs; i++) {
        float t = (float)i / (float)segs;
        vec3_t c = apply_sway(bezier2(p0, p1, p2, t), st, phase);
        vec3_t tan = bezier2_tan(p0, p1, p2, t);
        vec3_t ref = fabsf(tan.y) < 0.92f ? v3(0, 1, 0) : v3(1, 0, 0);
        vec3_t bx  = v3_norm(v3_cross(tan, ref));
        vec3_t bz  = v3_cross(bx, tan);
        float rad  = r0 + (r1 - r0) * t;
        int cur = i & 1;

        for (int s = 0; s <= sides; s++) {
            float a = (float)s * (float)(2.0 * M_PI) / (float)sides;
            float cs = cosf(a), sn = sinf(a);
            vec3_t n = v3_add(v3_mul(bx, cs), v3_mul(bz, sn));
            ring_n[cur][s] = n;
            ring_p[cur][s] = v3_add(c, v3_mul(n, rad));
        }

        if (i > 0) {
            int prv = cur ^ 1;
            float ao0 = 0.62f + 0.38f * ((float)(i - 1) / (float)segs);
            float ao1 = 0.62f + 0.38f * t;
            uint8_t v0 = (uint8_t)(((i - 1) * 255) / segs);
            uint8_t v1 = (uint8_t)((i * 255) / segs);
            for (int s = 0; s < sides; s++) {
                uint8_t u0 = (uint8_t)((s * 255) / sides);
                uint8_t u1 = (uint8_t)(((s + 1) * 255) / sides);
                e3d_vtx_t va = {.pos = ring_p[prv][s],     .nrm = ring_n[prv][s],     .r = cr, .g = cg, .b = cb, .ao = ao0, .u = u0, .v = v0};
                e3d_vtx_t vb = {.pos = ring_p[prv][s + 1], .nrm = ring_n[prv][s + 1], .r = cr, .g = cg, .b = cb, .ao = ao0, .u = u1, .v = v0};
                e3d_vtx_t vc = {.pos = ring_p[cur][s + 1], .nrm = ring_n[cur][s + 1], .r = cr, .g = cg, .b = cb, .ao = ao1, .u = u1, .v = v1};
                e3d_vtx_t vd = {.pos = ring_p[cur][s],     .nrm = ring_n[cur][s],     .r = cr, .g = cg, .b = cb, .ao = ao1, .u = u0, .v = v1};
                e3d_submit_quad(&va, &vb, &vc, &vd, mat, 0);
            }
        }
        last_c = c;
    }
    return last_c;
}

/* Sculpted curved V-folded 3D botanical leaf (7 smooth organic stations = 22 tris/leaf with crisp veins!) */
static void emit_botanical_leaf(const botany_state_t *st, vec3_t base, vec3_t fwd,
                                float len, float wid, float arch, float vfold,
                                bool heart_shape, float cr, float cg, float cb,
                                float phase, bool add_dew)
{
    if (len < 0.03f || wid < 0.015f) return;

    /* Dry droop modulation: dehydrated plant droops gently; well-watered plant stands crisp! */
    float droop = (1.0f - st->hydration) * 0.42f;
    float leaf_arch = arch + droop;

    vec3_t F = v3_norm(fwd);
    vec3_t R = v3_norm(v3_cross(F, v3(0, 1, 0)));
    vec3_t U = v3_cross(R, F);

    /* 7 smooth organic stations along length (0.0 -> 1.0) for curved natural silhouette */
    static const float TS[7] = {0.0f, 0.14f, 0.30f, 0.50f, 0.70f, 0.87f, 1.0f};
    static const float WS_HEART[7] = {0.18f, 0.82f, 1.00f, 0.94f, 0.72f, 0.38f, 0.0f};
    static const float WS_OVAL[7]  = {0.12f, 0.58f, 0.90f, 1.00f, 0.80f, 0.42f, 0.0f};
    const float *WS = heart_shape ? WS_HEART : WS_OVAL;

    vec3_t mid[7], lft[7], rgt[7];
    vec3_t nm_m[7], nm_l[7], nm_r[7];

    for (int i = 0; i < 7; i++) {
        float t = TS[i];
        float back_lobe = (heart_shape && i == 0) ? -len * 0.10f : ((heart_shape && i == 1) ? -len * 0.05f : 0.0f);
        float dist = t * len;
        float bend = -leaf_arch * len * t * t;
        float w    = wid * WS[i];
        float lift = vfold * w * (1.0f - 0.32f * t);

        /* Subtle graceful leaf twist in the breeze */
        float roll = sinf(st->time * 1.55f + phase + t) * 0.06f * t;
        vec3_t Rr = v3_add(v3_mul(R, cosf(roll)), v3_mul(U, sinf(roll)));
        vec3_t Ur = v3_sub(v3_mul(U, cosf(roll)), v3_mul(R, sinf(roll)));

        vec3_t c   = v3_add(base, v3_add(v3_mul(F, dist), v3_mul(Ur, bend)));
        vec3_t cl  = v3_add(c, v3_add(v3_mul(Rr, -w), v3_add(v3_mul(Ur, lift), v3_mul(F, back_lobe))));
        vec3_t crp = v3_add(c, v3_add(v3_mul(Rr,  w), v3_add(v3_mul(Ur, lift), v3_mul(F, back_lobe))));

        mid[i] = apply_sway(c,   st, phase);
        lft[i] = apply_sway(cl,  st, phase);
        rgt[i] = apply_sway(crp, st, phase);

        /* Tangent slope along curved leaf gives realistic sweeping waxy highlights */
        float slope = -2.0f * leaf_arch * t;
        vec3_t up_t = v3_norm(v3_sub(Ur, v3_mul(F, slope)));
        nm_m[i] = up_t;
        nm_l[i] = v3_norm(v3_add(up_t, v3_mul(Rr,  vfold * 0.78f)));
        nm_r[i] = v3_norm(v3_add(up_t, v3_mul(Rr, -vfold * 0.78f)));
    }

    for (int i = 0; i < 6; i++) {
        uint8_t v0 = (uint8_t)(TS[i] * 255.0f);
        uint8_t v1 = (uint8_t)(TS[i + 1] * 255.0f);
        /* Rich botanical color gradient: deeper shade near stem, luminous sunlit emerald toward apex */
        float g0 = 0.80f + 0.34f * TS[i];
        float g1 = 0.80f + 0.34f * TS[i + 1];
        float ao0 = 0.74f + 0.26f * TS[i];
        float ao1 = 0.74f + 0.26f * TS[i + 1];

        e3d_vtx_t m0 = {.pos = mid[i],   .nrm = nm_m[i],   .r = cr * g0, .g = cg * g0, .b = cb * g0, .ao = ao0, .u = 128, .v = v0};
        e3d_vtx_t m1 = {.pos = mid[i+1], .nrm = nm_m[i+1], .r = cr * g1, .g = cg * g1, .b = cb * g1, .ao = ao1, .u = 128, .v = v1};
        e3d_vtx_t l0 = {.pos = lft[i],   .nrm = nm_l[i],   .r = cr * g0 * 0.96f, .g = cg * g0 * 0.99f, .b = cb * g0 * 0.94f, .ao = ao0, .u = 4,   .v = v0};
        e3d_vtx_t r0 = {.pos = rgt[i],   .nrm = nm_r[i],   .r = cr * g0 * 0.96f, .g = cg * g0 * 0.99f, .b = cb * g0 * 0.94f, .ao = ao0, .u = 251, .v = v0};

        if (i < 5) {
            e3d_vtx_t l1 = {.pos = lft[i+1], .nrm = nm_l[i+1], .r = cr * g1 * 0.96f, .g = cg * g1 * 0.99f, .b = cb * g1 * 0.94f, .ao = ao1, .u = 4,   .v = v1};
            e3d_vtx_t r1 = {.pos = rgt[i+1], .nrm = nm_r[i+1], .r = cr * g1 * 0.96f, .g = cg * g1 * 0.99f, .b = cb * g1 * 0.94f, .ao = ao1, .u = 251, .v = v1};
            e3d_submit_quad(&m0, &m1, &l1, &l0, MAT_LEAF, E3D_DOUBLE_SIDED);
            e3d_submit_quad(&m0, &r0, &r1, &m1, MAT_LEAF, E3D_DOUBLE_SIDED);
        } else {
            e3d_submit_tri(&m0, &m1, &l0, MAT_LEAF, E3D_DOUBLE_SIDED);
            e3d_submit_tri(&m0, &r0, &m1, MAT_LEAF, E3D_DOUBLE_SIDED);
        }
    }

    /* Morning dew bead resting gracefully on upper leaf blade */
    if (add_dew && st->dew > 0.14f) {
        vec3_t dp = v3_add(v3_mul(v3_add(mid[3], lft[3]), 0.5f), v3(0.0f, 0.024f, 0.0f));
        e3d_submit_particle(dp, 0.022f + 0.015f * st->dew, PART_DEW,
                            185, 238, 255, (uint8_t)(165.0f + 80.0f * st->dew), 0, 0);
    }
}

/* Sculpted rounded 3D flower petal (4 smooth curved stations = rounded natural petal contour!) */
static void emit_petal(vec3_t base, vec3_t dir, vec3_t up, float len, float wid, float cup,
                       float r0, float g0, float b0, float r1, float g1, float b1)
{
    if (len < 0.015f) return;
    vec3_t F = v3_norm(dir);
    vec3_t R = v3_norm(v3_cross(F, up));
    vec3_t U = v3_cross(R, F);

    static const float PT[4] = {0.0f, 0.34f, 0.74f, 1.0f};
    static const float PW[4] = {0.16f, 0.88f, 0.96f, 0.0f};

    vec3_t m[4], l[4], r[4];
    vec3_t nm[4], nl[4], nr[4];
    for (int i = 0; i < 4; i++) {
        float t = PT[i];
        float w = wid * PW[i];
        m[i] = v3_add(base, v3_add(v3_mul(F, len * t), v3_mul(U, cup * len * t * t * 0.48f)));
        l[i] = v3_add(m[i], v3_add(v3_mul(R, -w), v3_mul(U, w * 0.24f)));
        r[i] = v3_add(m[i], v3_add(v3_mul(R,  w), v3_mul(U, w * 0.24f)));
        vec3_t ut = v3_norm(v3_sub(U, v3_mul(F, cup * t * 0.52f)));
        nm[i] = ut;
        nl[i] = v3_norm(v3_add(ut, v3_mul(R,  0.35f)));
        nr[i] = v3_norm(v3_add(ut, v3_mul(R, -0.35f)));
    }

    for (int i = 0; i < 3; i++) {
        float t0 = PT[i], t1 = PT[i + 1];
        float cr0 = r0 + (r1 - r0) * t0, cg0 = g0 + (g1 - g0) * t0, cb0 = b0 + (b1 - b0) * t0;
        float cr1 = r0 + (r1 - r0) * t1, cg1 = g0 + (g1 - g0) * t1, cb1 = b0 + (b1 - b0) * t1;
        float ao0 = 0.78f + 0.22f * t0, ao1 = 0.78f + 0.22f * t1;
        uint8_t v0 = (uint8_t)(t0 * 255.0f), v1 = (uint8_t)(t1 * 255.0f);

        e3d_vtx_t vm0 = {.pos = m[i],   .nrm = nm[i],   .r = cr0, .g = cg0, .b = cb0, .ao = ao0, .u = 128, .v = v0};
        e3d_vtx_t vm1 = {.pos = m[i+1], .nrm = nm[i+1], .r = cr1, .g = cg1, .b = cb1, .ao = ao1, .u = 128, .v = v1};
        e3d_vtx_t vl0 = {.pos = l[i],   .nrm = nl[i],   .r = cr0, .g = cg0, .b = cb0, .ao = ao0, .u = 16,  .v = v0};
        e3d_vtx_t vr0 = {.pos = r[i],   .nrm = nr[i],   .r = cr0, .g = cg0, .b = cb0, .ao = ao0, .u = 240, .v = v0};
        if (i < 2) {
            e3d_vtx_t vl1 = {.pos = l[i+1], .nrm = nl[i+1], .r = cr1, .g = cg1, .b = cb1, .ao = ao1, .u = 16,  .v = v1};
            e3d_vtx_t vr1 = {.pos = r[i+1], .nrm = nr[i+1], .r = cr1, .g = cg1, .b = cb1, .ao = ao1, .u = 240, .v = v1};
            e3d_submit_quad(&vm0, &vm1, &vl1, &vl0, MAT_PETAL, E3D_DOUBLE_SIDED);
            e3d_submit_quad(&vm0, &vr0, &vr1, &vm1, MAT_PETAL, E3D_DOUBLE_SIDED);
        } else {
            e3d_submit_tri(&vm0, &vm1, &vl0, MAT_PETAL, E3D_DOUBLE_SIDED);
            e3d_submit_tri(&vm0, &vr0, &vm1, MAT_PETAL, E3D_DOUBLE_SIDED);
        }
    }
}

/* Multi-petal 3D Sakura cherry blossom flower */
static void emit_sakura_blossom(vec3_t center, vec3_t axis, float scale, float open)
{
    if (scale < 0.03f) return;
    vec3_t U = v3_norm(axis);
    vec3_t ref = fabsf(U.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0);
    vec3_t X = v3_norm(v3_cross(U, ref));
    vec3_t Z = v3_cross(X, U);

    float spread = 0.25f + 0.72f * open;
    for (int i = 0; i < 5; i++) {
        float a = (float)i * (float)(2.0 * M_PI / 5.0) + 0.3f;
        vec3_t rad = v3_add(v3_mul(X, cosf(a)), v3_mul(Z, sinf(a)));
        vec3_t dir = v3_norm(v3_add(v3_mul(rad, spread), v3_mul(U, 1.0f - 0.55f * open)));
        emit_petal(center, dir, U, scale * (0.85f + 0.25f * open), scale * 0.42f, 0.38f,
                   0.92f, 0.42f, 0.56f,  /* rose-pink heart */
                   0.99f, 0.84f, 0.89f); /* pale blush-white tips */
    }
    /* Golden stamen center bud */
    e3d_submit_particle(v3_add(center, v3_mul(U, scale * 0.14f)), scale * 0.18f, PART_POLLEN,
                        255, 220, 110, 210, 0, 0);
}

/* ---------------- Species 0: Monstera Deliciosa ---------------- */

static void emit_monstera(const botany_state_t *st, vec3_t *crown)
{
    const float g = st->growth;
    float dry_tint = (1.0f - st->hydration) * 0.16f;
    float vit = 0.82f + 0.18f * st->vitality;

    /* Baby cotyledon sprout leaves (grow in early stage 0.04..1.0) */
    float sp = smoothstep(0.03f, 0.20f, g);
    if (sp > 0.01f) {
        vec3_t tip = emit_curved_stem(st, v3(0, 0.94f, 0), v3(0.02f, 0.94f + 0.24f * sp, 0.01f),
                                      v3(0.0f, 0.94f + 0.42f * sp, 0.0f),
                                      0.032f + 0.035f * g, 0.022f + 0.018f * g, 3, 5,
                                      0.20f, 0.54f, 0.22f, MAT_STEM, 0.0f);
        *crown = tip;
        float cot_s = sp * (1.0f - 0.35f * smoothstep(0.45f, 0.85f, g));
        emit_botanical_leaf(st, tip, v3( 0.88f, 0.36f,  0.22f), 0.34f * cot_s, 0.17f * cot_s,
                            0.25f, 0.18f, false, 0.28f + dry_tint, 0.68f * vit, 0.24f, 0.4f, true);
        emit_botanical_leaf(st, tip, v3(-0.85f, 0.38f, -0.28f), 0.32f * cot_s, 0.16f * cot_s,
                            0.25f, 0.18f, false, 0.26f + dry_tint, 0.65f * vit, 0.23f, 1.5f, false);
    }

    /* 9 sweeping tropical Monstera petioles + broad sculpted heart leaves in golden-angle phyllotaxis! */
    const float GOLDEN = 2.3999632f; /* 137.5 degrees */
    for (int i = 0; i < 9; i++) {
        float start_g = 0.10f + (float)i * 0.072f;
        float lf = smoothstep(start_g, start_g + 0.22f, g);
        if (lf <= 0.01f) continue;

        float az = (float)i * GOLDEN + 0.45f;
        float tier = (float)i / 8.0f;
        float ca = cosf(az), sa = sinf(az);

        float reach = (0.38f + 0.42f * (1.0f - 0.32f * tier)) * lf;
        float height = (0.58f + 1.05f * tier) * lf;

        vec3_t p0 = v3(ca * 0.03f, 0.95f + 0.10f * tier * lf, sa * 0.03f);
        vec3_t p1 = v3(ca * reach * 0.48f, 0.95f + height * 0.84f, sa * reach * 0.48f);
        vec3_t p2 = v3(ca * reach, 0.95f + height, sa * reach);

        vec3_t tip = emit_curved_stem(st, p0, p1, p2,
                                      0.036f * (0.7f + 0.3f * lf), 0.018f * (0.7f + 0.3f * lf),
                                      4, 5, 0.16f, 0.46f, 0.20f, MAT_STEM, az);
        if (tip.y > crown->y) *crown = tip;

        /* Rich jungle emerald palette (inner young leaves brighter sunlit jade for vibrant depth) */
        bool withered = (st->wither_idx == i);
        float lr = withered ? 0.68f : (0.14f + 0.09f * tier + dry_tint);
        float lg = withered ? 0.56f : (0.50f + 0.16f * tier) * vit;
        float lb = withered ? 0.22f : (0.21f + 0.05f * tier);

        float llen = (0.56f + 0.38f * (1.0f - 0.25f * tier)) * lf;
        float lwid = llen * 0.46f;
        vec3_t ldir = v3_norm(v3(ca * 0.92f, 0.24f - 0.14f * (1.0f - tier), sa * 0.92f));
        emit_botanical_leaf(st, p2, ldir, llen, lwid, 0.34f, 0.24f, true,
                            lr, lg, lb, az, (i % 2 == 0));
    }

    /* Sculpted creamy-ivory Monstera Spathe & Golden Spadix flower at Budding -> Bloom! */
    float bl = smoothstep(0.68f, 0.96f, g);
    if (bl > 0.02f) {
        vec3_t s0 = v3(0.0f, 0.98f, 0.0f);
        vec3_t s1 = v3(0.08f, 1.85f * bl + 0.65f, 0.06f);
        vec3_t s2 = v3(0.14f, 2.28f + 0.30f * bl, 0.10f);
        vec3_t top = emit_curved_stem(st, s0, s1, s2, 0.036f, 0.022f, 4, 5,
                                      0.20f, 0.52f, 0.22f, MAT_STEM, 2.1f);
        *crown = top;

        /* Golden cream Spadix spike */
        emit_curved_stem(st, s2, v3(s2.x + 0.03f, s2.y + 0.24f * bl, s2.z + 0.02f),
                         v3(s2.x + 0.05f, s2.y + 0.46f * bl, s2.z + 0.04f),
                         0.046f * bl, 0.022f * bl, 3, 6, 0.96f, 0.86f, 0.54f, MAT_PETAL, 2.1f);

        /* Sculpted hooded ivory-cream Spathe petals cupping the spadix */
        float open = smoothstep(0.76f, 0.98f, g);
        for (int k = 0; k < 3; k++) {
            float a = -0.9f + (float)k * 0.9f;
            vec3_t dir = v3_norm(v3(cosf(a) * (0.35f + 0.30f * open), 0.85f, sinf(a) * (0.35f + 0.30f * open)));
            emit_petal(top, dir, v3(0, 1, 0), 0.56f * bl, 0.26f * bl, -0.35f,
                       0.84f, 0.90f, 0.72f, 0.99f, 0.98f, 0.92f);
        }
    }
}

/* ---------------- Species 1: Sakura Bonsai ---------------- */

static void emit_sakura(const botany_state_t *st, vec3_t *crown)
{
    const float g = st->growth;
    float tr = smoothstep(0.02f, 0.52f, g);
    if (tr <= 0.01f) return;

    float dry_tint = (1.0f - st->hydration) * 0.14f;
    float vit = 0.84f + 0.16f * st->vitality;

    /* Sculpted twisting S-curve woody bonsai trunk */
    vec3_t t0 = v3(-0.04f, 0.93f,  0.02f);
    vec3_t t1 = v3( 0.26f * tr, 0.93f + 0.64f * tr, -0.10f * tr);
    vec3_t t2 = v3(-0.10f * tr, 0.93f + 1.24f * tr,  0.08f * tr);
    vec3_t top = emit_curved_stem(st, t0, t1, t2,
                                  0.045f + 0.095f * tr, 0.026f + 0.042f * tr, 6, 6,
                                  0.36f, 0.24f, 0.19f, MAT_WOOD, 0.2f);
    *crown = top;

    /* Upper apex curve */
    float up_g = smoothstep(0.24f, 0.70f, g);
    vec3_t apex = top;
    if (up_g > 0.02f) {
        vec3_t a1 = v3(t2.x - 0.12f * up_g, t2.y + 0.32f * up_g, t2.z + 0.06f * up_g);
        vec3_t a2 = v3(t2.x + 0.08f * up_g, t2.y + 0.62f * up_g, t2.z - 0.04f * up_g);
        apex = emit_curved_stem(st, t2, a1, a2, 0.056f * up_g, 0.022f * up_g, 4, 5,
                                0.34f, 0.22f, 0.18f, MAT_WOOD, 0.5f);
        *crown = apex;
    }

    /* 4 sweeping sculptural bonsai boughs with foliage pads & Sakura blossom clouds */
    static const float BR[4][5] = {
        /* start_g, start_t, dx, dy, dz */
        {0.14f, 0.52f,  0.76f, 0.24f,  0.22f},
        {0.24f, 0.72f, -0.78f, 0.30f, -0.18f},
        {0.34f, 0.86f,  0.22f, 0.34f, -0.72f},
        {0.42f, 0.96f, -0.18f, 0.44f,  0.66f},
    };
    float bloom = smoothstep(0.64f, 0.96f, g);
    float open  = smoothstep(0.74f, 1.00f, g);

    for (int i = 0; i < 4; i++) {
        float bg = smoothstep(BR[i][0], BR[i][0] + 0.26f, g);
        if (bg <= 0.01f) continue;

        vec3_t b0 = bezier2(t0, t1, t2, BR[i][1]);
        vec3_t b1 = v3(b0.x + BR[i][2] * 0.55f * bg, b0.y + BR[i][3] * 0.85f * bg, b0.z + BR[i][4] * 0.55f * bg);
        vec3_t b2 = v3(b0.x + BR[i][2] * bg,         b0.y + BR[i][3] * bg,         b0.z + BR[i][4] * bg);
        vec3_t btip = emit_curved_stem(st, b0, b1, b2, 0.044f * bg, 0.015f * bg, 4, 5,
                                       0.36f, 0.24f, 0.19f, MAT_WOOD, 1.1f * i);

        /* Cluster of 3 curved emerald bonsai leaves around each bough tip */
        for (int k = 0; k < 3; k++) {
            float a = (float)i * 1.5f + (float)k * 2.1f;
            bool withered = (st->wither_idx == i * 3 + k);
            float lr = withered ? 0.68f : (0.16f + dry_tint);
            float lg = withered ? 0.54f : (0.50f * vit);
            float lb = withered ? 0.22f : 0.24f;
            emit_botanical_leaf(st, b2, v3(cosf(a), 0.30f, sinf(a)),
                                0.34f * bg, 0.14f * bg, 0.22f, 0.16f, false,
                                lr, lg, lb, a, k == 0);
        }

        /* Lush 3D Sakura blossom cloud (3 overlapping blooms per bough!) */
        if (bloom > 0.02f) {
            emit_sakura_blossom(v3_add(btip, v3(0.0f, 0.07f, 0.0f)), v3(BR[i][2] * 0.3f, 1.0f, BR[i][4] * 0.3f),
                                0.31f * bloom, open);
            vec3_t midb = apply_sway(bezier2(b0, b1, b2, 0.62f), st, 1.1f * i);
            emit_sakura_blossom(v3_add(midb, v3(0.05f, 0.09f, -0.04f)), v3(0.1f, 1.0f, 0.1f),
                                0.25f * bloom, open);
            emit_sakura_blossom(v3_add(btip, v3(-0.14f, 0.02f, 0.12f)), v3(-0.25f, 0.95f, 0.25f),
                                0.22f * bloom, open);
        }
    }

    /* Crown blossom canopy at apex */
    if (up_g > 0.1f) {
        vec3_t a2 = v3(t2.x + 0.08f * up_g, t2.y + 0.62f * up_g, t2.z - 0.04f * up_g);
        for (int k = 0; k < 3; k++) {
            float a = (float)k * 2.094f + 0.5f;
            emit_botanical_leaf(st, a2, v3(cosf(a), 0.25f, sinf(a)), 0.30f * up_g, 0.13f * up_g,
                                0.20f, 0.15f, false, 0.18f + dry_tint, 0.54f * vit, 0.25f, a, k == 1);
        }
        if (bloom > 0.02f) {
            emit_sakura_blossom(v3_add(apex, v3(0.0f, 0.09f, 0.0f)), v3(0.1f, 1.0f, 0.15f),
                                0.34f * bloom, open);
            emit_sakura_blossom(v3_add(apex, v3(-0.20f, 0.03f, 0.14f)), v3(-0.3f, 0.95f, 0.2f),
                                0.26f * bloom, open);
            emit_sakura_blossom(v3_add(apex, v3(0.20f, 0.04f, -0.10f)), v3(0.3f, 0.95f, -0.15f),
                                0.25f * bloom, open);
        }
    }
}

/* ---------------- Species 2: Golden Sunflower ---------------- */

static void emit_sunflower(const botany_state_t *st, vec3_t *crown)
{
    const float g = st->growth;
    float h = smoothstep(0.02f, 0.85f, g);
    if (h <= 0.01f) return;

    float dry_tint = (1.0f - st->hydration) * 0.15f;
    float vit = 0.85f + 0.15f * st->vitality;

    /* Tall sturdy sculpted sunflower stalk with slight graceful bow at top */
    float top_y = 0.94f + 1.88f * h;
    vec3_t s0 = v3(0.0f, 0.94f, 0.0f);
    vec3_t s1 = v3(-0.04f * h, 0.94f + 1.08f * h, 0.04f * h);
    vec3_t s2 = v3( 0.08f * h, top_y, 0.14f * h);
    vec3_t top = emit_curved_stem(st, s0, s1, s2,
                                  0.042f + 0.046f * h, 0.028f + 0.024f * h, 6, 6,
                                  0.22f, 0.52f, 0.18f, MAT_STEM, 0.1f);
    *crown = top;

    /* 6 lush broad heart-shaped sunflower leaves alternating up the stalk */
    for (int i = 0; i < 6; i++) {
        float lg_start = 0.06f + (float)i * 0.095f;
        float lf = smoothstep(lg_start, lg_start + 0.22f, g);
        if (lf <= 0.01f) continue;

        float t = 0.16f + (float)i * 0.125f;
        float az = (float)i * 2.25f + 0.35f;
        vec3_t attach = bezier2(s0, s1, s2, t);
        vec3_t pet = v3(attach.x + cosf(az) * 0.16f * lf, attach.y + 0.08f * lf, attach.z + sinf(az) * 0.16f * lf);
        emit_curved_stem(st, attach, v3_mul(v3_add(attach, pet), 0.5f), pet,
                         0.024f * lf, 0.014f * lf, 2, 5, 0.22f, 0.50f, 0.18f, MAT_STEM, az);

        bool withered = (st->wither_idx == i);
        float lr = withered ? 0.68f : (0.17f + dry_tint);
        float lg = withered ? 0.55f : (0.50f * vit);
        float lb = withered ? 0.20f : 0.18f;
        float size = (0.62f - 0.04f * i) * lf;
        emit_botanical_leaf(st, pet, v3(cosf(az), 0.22f, sinf(az)),
                            size, size * 0.46f, 0.34f, 0.22f, true,
                            lr, lg, lb, az, (i == 2 || i == 4));
    }

    /* Heroic 3D Sunflower Crown (dark domed Fibonacci seed disk + double ring of 14 golden petals!) */
    float bl = smoothstep(0.62f, 0.96f, g);
    if (bl > 0.02f) {
        float open = smoothstep(0.72f, 1.00f, g);
        vec3_t face = v3_norm(v3(0.24f, 0.42f, 0.87f)); /* Proudly tilted toward camera & sun */
        vec3_t R = v3_norm(v3_cross(face, v3(0, 1, 0)));
        vec3_t U = v3_cross(R, face);

        float disk_r = 0.24f * bl;
        vec3_t dome = v3_add(top, v3_mul(face, 0.08f * bl));
        vec3_t back = v3_sub(top, v3_mul(face, 0.05f * bl));

        /* Sculpted dark-chocolate domed seed disk + green calyx backing (12 segments) */
        const int DSEG = 12;
        for (int s = 0; s < DSEG; s++) {
            float a0 = (float)s * (float)(2.0 * M_PI) / (float)DSEG;
            float a1 = (float)(s + 1) * (float)(2.0 * M_PI) / (float)DSEG;
            vec3_t rim0 = v3_add(top, v3_add(v3_mul(R, cosf(a0) * disk_r), v3_mul(U, sinf(a0) * disk_r)));
            vec3_t rim1 = v3_add(top, v3_add(v3_mul(R, cosf(a1) * disk_r), v3_mul(U, sinf(a1) * disk_r)));

            /* Front dark Fibonacci seed dome */
            e3d_vtx_t vc = {.pos = dome, .nrm = face, .r = 0.24f, .g = 0.14f, .b = 0.08f, .ao = 0.90f, .u = 128, .v = 128};
            e3d_vtx_t v0 = {.pos = rim0, .nrm = v3_norm(v3_add(face, v3_mul(v3_sub(rim0, top), 1.4f))),
                            .r = 0.34f, .g = 0.21f, .b = 0.10f, .ao = 0.85f, .u = (uint8_t)(s * 21), .v = 200};
            e3d_vtx_t v1 = {.pos = rim1, .nrm = v3_norm(v3_add(face, v3_mul(v3_sub(rim1, top), 1.4f))),
                            .r = 0.34f, .g = 0.21f, .b = 0.10f, .ao = 0.85f, .u = (uint8_t)((s + 1) * 21), .v = 200};
            e3d_submit_tri(&vc, &v0, &v1, MAT_WOOD, E3D_NO_BACKFACE);

            /* Back green calyx cup */
            e3d_vtx_t vb = {.pos = back, .nrm = v3_mul(face, -1.0f), .r = 0.18f, .g = 0.44f, .b = 0.16f, .ao = 0.72f, .u = 128, .v = 64};
            e3d_vtx_t b0 = {.pos = rim0, .nrm = v3_norm(v3_sub(v3_sub(rim0, top), v3_mul(face, 0.3f))),
                            .r = 0.20f, .g = 0.48f, .b = 0.18f, .ao = 0.80f, .u = 64, .v = 190};
            e3d_vtx_t b1 = {.pos = rim1, .nrm = v3_norm(v3_sub(v3_sub(rim1, top), v3_mul(face, 0.3f))),
                            .r = 0.20f, .g = 0.48f, .b = 0.18f, .ao = 0.80f, .u = 190, .v = 190};
            e3d_submit_tri(&vb, &b1, &b0, MAT_STEM, E3D_NO_BACKFACE);
        }

        /* Double ring of 14 radiant curved golden-saffron petals */
        for (int i = 0; i < 14; i++) {
            float a = (float)i * (float)(2.0 * M_PI / 14.0);
            bool outer = (i & 1) != 0;
            vec3_t rad = v3_add(v3_mul(R, cosf(a)), v3_mul(U, sinf(a)));
            vec3_t pbase = v3_add(top, v3_mul(rad, disk_r * 0.86f));
            float tilt = (outer ? 0.12f : 0.28f) + (1.0f - open) * 0.65f;
            vec3_t pdir = v3_norm(v3_add(v3_mul(rad, 0.62f + 0.38f * open), v3_mul(face, tilt)));
            emit_petal(pbase, pdir, face, (outer ? 0.38f : 0.33f) * bl, 0.11f * bl, -0.22f,
                       0.94f, 0.54f, 0.05f,   /* rich amber-gold base */
                       1.00f, 0.84f, 0.14f);  /* glowing sunlit yellow tip */
        }
    }
}

/* ---------------- Species 3: Moon Orchid (Phalaenopsis) ---------------- */

static void emit_orchid_blossom(vec3_t center, vec3_t face, float scale, float open)
{
    if (scale < 0.03f) return;
    vec3_t F = v3_norm(face);
    vec3_t R = v3_norm(v3_cross(F, v3(0, 1, 0)));
    vec3_t U = v3_cross(R, F);

    float sp = 0.35f + 0.65f * open;
    /* 3 crisp ivory outer sepals (top, lower-left, lower-right) */
    const float SEP[3] = {1.5708f, -0.62f, -2.52f};
    for (int i = 0; i < 3; i++) {
        vec3_t rad = v3_add(v3_mul(R, cosf(SEP[i])), v3_mul(U, sinf(SEP[i])));
        vec3_t dir = v3_norm(v3_add(v3_mul(rad, sp), v3_mul(F, 0.35f - 0.18f * open)));
        emit_petal(center, dir, F, scale * 0.92f, scale * 0.30f, -0.15f,
                   0.94f, 0.92f, 0.96f, 0.99f, 0.99f, 1.00f);
    }
    /* 2 wide sculptural alabaster-white butterfly lateral wings */
    const float WNG[2] = {0.22f, 2.92f};
    for (int i = 0; i < 2; i++) {
        vec3_t rad = v3_add(v3_mul(R, cosf(WNG[i])), v3_mul(U, sinf(WNG[i])));
        vec3_t dir = v3_norm(v3_add(v3_mul(rad, sp), v3_mul(F, 0.42f - 0.18f * open)));
        emit_petal(center, dir, F, scale * 1.05f, scale * 0.48f, 0.16f,
                   0.95f, 0.88f, 0.97f, 1.00f, 1.00f, 1.00f);
    }
    /* Jewel magenta-violet & gold orchid labellum lip */
    vec3_t lip_dir = v3_norm(v3_add(v3_mul(F, 0.78f), v3_mul(U, -0.45f)));
    emit_petal(v3_add(center, v3_mul(F, 0.02f)), lip_dir, U, scale * 0.50f, scale * 0.24f, 0.45f,
               0.98f, 0.72f, 0.18f,  /* golden throat */
               0.82f, 0.18f, 0.56f); /* vivid orchid magenta lip */
}

static void emit_orchid(const botany_state_t *st, vec3_t *crown)
{
    const float g = st->growth;
    float dry_tint = (1.0f - st->hydration) * 0.14f;
    float vit = 0.86f + 0.14f * st->vitality;

    /* Basal rosette of 5 thick, glossy, arching dark-jade Phalaenopsis leaves */
    for (int i = 0; i < 5; i++) {
        float lf = smoothstep(0.02f + i * 0.06f, 0.20f + i * 0.08f, g);
        if (lf <= 0.01f) continue;
        float a = (float)i * 1.2566f + 0.3f;
        bool withered = (st->wither_idx == i);
        float lr = withered ? 0.62f : (0.09f + dry_tint);
        float lg = withered ? 0.50f : (0.36f * vit);
        float lb = withered ? 0.20f : 0.20f;
        emit_botanical_leaf(st, v3(0.0f, 0.98f + i * 0.018f, 0.0f),
                            v3(cosf(a), 0.34f + 0.06f * i, sinf(a)),
                            (0.68f - 0.04f * i) * lf, 0.23f * lf, 0.42f, 0.22f, false,
                            lr, lg, lb, a, (i == 0 || i == 2));
    }

    /* Graceful tall arching flower spike + slim brushed-brass orchid support stake */
    float spk = smoothstep(0.26f, 0.82f, g);
    if (spk > 0.02f) {
        /* Slim dark bamboo/brass orchid support stake */
        emit_curved_stem(st, v3(-0.14f, 0.95f, -0.06f),
                         v3(-0.12f, 0.95f + 0.72f * spk, -0.04f),
                         v3(-0.10f, 0.95f + 1.44f * spk, -0.02f),
                         0.015f, 0.013f, 3, 5, 0.78f, 0.64f, 0.32f, MAT_BRASS, 0.0f);

        /* Lower upright stalk */
        vec3_t a0 = v3(0.0f, 0.98f, 0.0f);
        vec3_t a1 = v3(-0.10f * spk, 0.98f + 0.92f * spk, -0.04f * spk);
        vec3_t a2 = v3( 0.08f * spk, 0.98f + 1.56f * spk,  0.04f * spk);
        vec3_t mid = emit_curved_stem(st, a0, a1, a2, 0.032f, 0.020f, 5, 5,
                                      0.18f, 0.42f, 0.20f, MAT_STEM, 0.3f);
        *crown = mid;

        /* Cascading upper floral arch */
        float arc = smoothstep(0.50f, 0.95f, g);
        if (arc > 0.02f) {
            vec3_t c1 = v3(a2.x + 0.36f * arc, a2.y + 0.30f * arc, a2.z + 0.14f * arc);
            vec3_t c2 = v3(a2.x + 0.74f * arc, a2.y - 0.04f * arc, a2.z + 0.24f * arc);
            vec3_t tip = emit_curved_stem(st, a2, c1, c2, 0.020f, 0.012f, 5, 5,
                                          0.20f, 0.44f, 0.22f, MAT_STEM, 0.6f);
            *crown = v3_mul(v3_add(mid, tip), 0.5f);

            /* 4 cascading sculpted Butterfly Orchid blooms along the floral arch! */
            float bloom = smoothstep(0.64f, 0.96f, g);
            float open  = smoothstep(0.74f, 1.00f, g);
            if (bloom > 0.02f) {
                static const float BT[4] = {0.18f, 0.46f, 0.74f, 0.98f};
                for (int k = 0; k < 4; k++) {
                    float b_each = clampf((bloom - k * 0.10f) / 0.70f, 0.0f, 1.0f);
                    if (b_each <= 0.02f) continue;
                    vec3_t bp = apply_sway(bezier2(a2, c1, c2, BT[k]), st, 0.6f);
                    vec3_t bface = v3_norm(v3(0.25f + 0.15f * k, 0.15f - 0.12f * k, 0.90f));
                    float bsc = (0.31f - 0.03f * k) * b_each;
                    emit_orchid_blossom(v3_add(bp, v3_mul(bface, 0.05f)), bface, bsc, open);
                }
            }
        }
    }
}

void botany_emit_scene(const botany_state_t *st, float *out_pot_radius, vec3_t *out_crown_pos)
{
    float pr = 0.65f;
    emit_pot(st->pot, &pr);
    emit_soil(st);
    if (out_pot_radius) *out_pot_radius = pr;

    vec3_t crown = v3(0.0f, 1.25f, 0.0f);
    switch (st->species % SPECIES_COUNT) {
    case SPECIES_MONSTERA:  emit_monstera(st, &crown);  break;
    case SPECIES_SAKURA:    emit_sakura(st, &crown);    break;
    case SPECIES_SUNFLOWER: emit_sunflower(st, &crown); break;
    case SPECIES_ORCHID:    emit_orchid(st, &crown);    break;
    default: break;
    }
    if (out_crown_pos) *out_crown_pos = crown;
}
