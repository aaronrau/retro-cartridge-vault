// BOTANICA 3D — Native 464x464 16-Bit High-Color (RGB565) Dual-Core Studio 3D Engine.
//
// Features:
//  - True 1:1 native 464x464 AMOLED resolution (29 bands x 16 rows, zero pixel upscaling)
//  - Full 16-bit RGB565 true-color rendering with 2x2 Bayer sub-bit dithering (24-bit smoothness)
//  - 3-point studio Blinn-Phong lighting: key sun + sky/table hemisphere + Fresnel rim + leaf SSS
//  - Per-pixel procedural botanical shaders (leaf midrib & lateral veins, glazed ceramic, ribbed
//    obsidian, hand-thrown terracotta, moisture-reactive granular soil, brushed brass, silk petals)
//  - Perspective-projected 3D tabletop with real-time soft pot AO + directional cast shadow + bokeh
//  - Depth-tested 3D specular water droplets, morning dew beads, mist & sunlit volumetric motes
//  - Anti-aliased frosted-glass modern UI primitives & smooth bezel progress arcs
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LW       464
#define LH       464
#define BAND_H   16
#define NBANDS   (LH / BAND_H)   /* 29 bands x 16 = 464 */
#define VIEW_CX  232
#define VIEW_CY  232
#define VIEW_R   231

#define E3D_MAX_TRIS      1700
#define E3D_MAX_BIN       512
#define E3D_MAX_PARTICLES 112

/* Material shader IDs */
typedef enum {
    MAT_LEAF = 0,       /* Analytical midrib + lateral herringbone veins + waxy cuticle + SSS */
    MAT_STEM,           /* Fibrous botanical stem/bark + smooth cylindrical specular */
    MAT_PETAL,          /* Delicate velvety striated flower petal + translucent glow */
    MAT_POT_TERRA,      /* Hand-thrown terracotta clay rings + fine kiln grain */
    MAT_POT_GLAZE,      /* High-gloss celadon ceramic glaze + sharp studio window reflection */
    MAT_POT_MATTE,      /* Architectural fluted obsidian ceramic with vertical ribs */
    MAT_POT_PORC,       /* Lustrous Scandinavian bone-china porcelain + soft studio sheen */
    MAT_SOIL,           /* Multi-scale organic loam + perlite specks + live moisture gloss */
    MAT_BRASS,          /* Brushed warm metallic gold/brass rim & accents */
    MAT_WOOD,           /* Warm satin walnut wood stand & seed center */
    MAT_WATER,          /* Glossy translucent cyan-white water surface / puddle */
} e3d_mat_t;

/* Triangle submission flags */
#define E3D_DOUBLE_SIDED  0x01u   /* Leaves & petals: flip normal for underside lighting */
#define E3D_NO_BACKFACE   0x02u

/* Particle visual styles */
typedef enum {
    PART_WATER = 0,     /* Glistening teardrop / water droplet with bright white glint */
    PART_MIST,          /* Soft pearlescent translucent mist cloud puff */
    PART_DEW,           /* Tiny refractive morning dew bead resting on foliage */
    PART_POLLEN,        /* Warm glowing golden sunlight dust / pollen mote */
    PART_NUTRIENT,      /* Sparkling emerald-gold nutrient pearl */
    PART_SAKURA,        /* Soft pink floating cherry blossom petal */
    PART_RING,          /* Expanding translucent splash / ripple ring on soil */
} e3d_part_kind_t;

/* Studio backdrop lighting themes */
typedef enum {
    STUDIO_MORNING = 0, /* Sunlit cream-sage conservatory, crisp warm morning sun */
    STUDIO_GOLDEN,      /* Warm honey-amber golden hour sunset glow */
    STUDIO_ZEN,         /* Airy mist-blue Nordic architectural gallery */
    STUDIO_GROWLAMP,    /* Moody evening botanical studio with warm violet-gold grow lamp */
    STUDIO_COUNT
} e3d_studio_t;

typedef struct {
    float x, y, z;
} vec3_t;

typedef struct {
    vec3_t pos;         /* World-space position */
    vec3_t nrm;         /* Unit world-space normal */
    float  r, g, b;     /* Base linear albedo (0..1) */
    float  ao;          /* Ambient occlusion (0.25..1.0) */
    uint8_t u, v;       /* Material UV (0..255) */
} e3d_vtx_t;

typedef struct {
    uint16_t *px;       /* Band RGB565 pixels (host endian), stride LW */
    int y0, y1;         /* Band vertical range [y0, y1) */
} band_t;

typedef struct {
    vec3_t key_dir;     /* Unit direction toward key sun/lamp */
    float key_r, key_g, key_b;
    float sky_r, sky_g, sky_b;
    float gnd_r, gnd_g, gnd_b;
    float rim_r, rim_g, rim_b;
    float soil_wet;     /* 0.0 (dry pale loam) .. 1.0 (rich glossy wet espresso soil) */
    float sun_beam;     /* 0.0 .. 1.0 volumetric sunbeam burst intensity */
    float time;         /* Animation clock for gentle bokeh & caustic shimmer */
    e3d_studio_t studio;
    float pot_radius;   /* Base pot radius on tabletop for AO & cast shadow */
    float cam_yaw;      /* Camera yaw for backdrop parallax */
    float cam_pitch;    /* Camera pitch for backdrop parallax */
} e3d_env_t;

/* Circle bezel bounds for each scanline y in [0, LH) */
extern uint16_t e3d_xa[LH], e3d_xb[LH];

/* Allocate internal/PSRAM engine buffers (call once at boot). */
void e3d_init(void);

/* Configure camera & environment and clear per-frame geometry queues. */
void e3d_begin_frame(vec3_t cam_pos, vec3_t cam_target, float focal, const e3d_env_t *env);

/* Submit a 3D world-space triangle with full studio PBR lighting & material shader. */
void e3d_submit_tri(const e3d_vtx_t *a, const e3d_vtx_t *b, const e3d_vtx_t *c,
                    e3d_mat_t mat, uint8_t flags);

/* Submit a 3D world-space quad (split into two triangles). */
void e3d_submit_quad(const e3d_vtx_t *a, const e3d_vtx_t *b,
                     const e3d_vtx_t *c, const e3d_vtx_t *d,
                     e3d_mat_t mat, uint8_t flags);

/* Submit a depth-tested 3D particle / droplet / dew bead / petal billboard. */
void e3d_submit_particle(vec3_t pos, float world_r, e3d_part_kind_t kind,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t alpha,
                         float vx_scr, float vy_scr);

/* Project a 3D world point to screen coordinates (returns false if behind camera). */
bool e3d_project(vec3_t p, float *sx, float *sy, float *inv_z);

/* Finalize frame triangle & particle binning into 29 screen bands (call once before band draw). */
void e3d_finish_scene(void);

/* Render one 16-row horizontal band (thread-safe across Core 0 & Core 1 with private zbuf!). */
void e3d_render_band(const band_t *B, uint16_t zbuf[BAND_H][LW]);

/* Frame triangle count telemetry. */
int e3d_stat_tris(void);

/* ---------------- Modern Anti-Aliased 16-Bit RGB565 2D / Frosted Glass UI ---------------- */

static inline uint16_t e3d_rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void e3d_blend_px(const band_t *B, int x, int y, uint16_t c, uint8_t alpha);
void e3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha);
void e3d_stroke_circle_aa(const band_t *B, float cx, float cy, float r, float thick,
                          uint16_t c, uint8_t alpha);
void e3d_fill_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
                       uint16_t c, uint8_t alpha);
void e3d_stroke_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad,
                         float thick, uint16_t c, uint8_t alpha);
void e3d_draw_arc_aa(const band_t *B, float cx, float cy, float r, float thick,
                     float a0_deg, float a1_deg, uint16_t c, uint8_t alpha);
void e3d_draw_line_aa(const band_t *B, float x0, float y0, float x1, float y1, float thick,
                      uint16_t c, uint8_t alpha);

/* Crisp modern sans-serif text (scale = 1 -> 10x14, scale = 2 -> 20x28, smooth anti-aliased) */
int  e3d_text_width(const char *s, int scale);
void e3d_text(const band_t *B, int x, int y, const char *s, int scale,
              uint16_t c, uint8_t alpha, bool shadow);
void e3d_text_center(const band_t *B, int cx, int y, const char *s, int scale,
                     uint16_t c, uint8_t alpha, bool shadow);
