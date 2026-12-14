// NOVA WING — Custom DOOM-Inspired (id Tech 1) High-Def 232x232 3D Software Engine.
// Low-level retro-3D algorithms combined for ESP32-S3 dual-core performance:
//   - Master 256-color full-spectrum sci-fi PLAYPAL + 32 full-bright emissive indices (224..255)
//   - Precomputed DOOM COLORMAP[34][256] (8.7 KB L1-hot DRAM): 32 depth-diminishing + atmospheric
//     fog light levels, plus impact flash [32] and barrel-roll energy shimmer [33]
//   - 14 procedural 64x64 full-color DOOM-grade sci-fi & nature textures (56 KB PSRAM / DCache)
//   - 4 procedural 64x64 DOOM VISPLANE perspective floor flats (ocean / nebula / LAVA1 / tech deck)
//   - 256x96 DOOM cylindrical painted SKY panoramas with fBm clouds, distant mountains & planets
//   - Exact 3D Sutherland-Hodgman frustum clipping + 16-pixel perspective-correct (u/z, v/z, 1/z)
//     sub-span interpolation (zero affine texture swimming!) + 2x2 ordered Bayer light dithering
//   - Thread-safe dual-core L1-cache 16-bit inverse-Z strip buffers (Core 0 + Core 1 parallel!)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* Semantic material tint IDs (used for FX / untextured fallback / stage overrides) */
enum {
    MAT_SKY      = 0,
    MAT_WHITE    = 1,
    MAT_BLUE     = 2,
    MAT_RED      = 3,
    MAT_TERRAIN  = 4,
    MAT_STEEL    = 5,
    MAT_GOLD     = 6,
    MAT_GREEN    = 7,
    MAT_FIRE     = 8,
    MAT_CYAN     = 9,
    MAT_PURPLE   = 10,
    MAT_GROUND   = 11,
    MAT_ROCK     = 12,
    MAT_ORANGE   = 13,
    MAT_HUD      = 14,
    MAT_GLOW     = 15,
};

/* 14 High-Definition 64x64 Full-Color DOOM-Grade Sci-Fi & Nature Textures */
enum {
    TEX_NONE          = 0,
    TEX_NOVAX_HULL    = 1,  /* Weathered ceramic titanium panels, dark seams, rivets & cyan vents */
    TEX_NOVAX_WING    = 2,  /* Metallic cobalt aerospace wing armor, gold ace stripes & wingtip LEDs */
    TEX_CANOPY        = 3,  /* Multi-tone tinted sapphire glass, titanium frame & HUD reflection */
    TEX_FRIGATE       = 4,  /* DOOM STARTAN/STARGR heavy warship steel + warm lit deck viewports */
    TEX_BOSS_DREAD    = 5,  /* DOOM TEKWALL/BRONZE dreadnought armor, hazard stripes & glowing crimson vents */
    TEX_CLIFF_ALPINE  = 6,  /* Stratified multi-hue alpine rock, slate fissures & snow-dusted ridge */
    TEX_FOREST_SLOPE  = 7,  /* Dappled emerald pine forest canopy + rocky cliff outcrops */
    TEX_ASTEROID      = 8,  /* Multi-hue pitted asteroid regolith with 5 shaded craters & ore veins */
    TEX_ARCH_TECH     = 9,  /* DOOM SUPPORT3/LITEBLU4 steel truss mega-gate, hazard bars & cyan beacons */
    TEX_GOLD_RING     = 10, /* Ornate burnished gold & bronze warp ring + glowing cyan plasma core */
    TEX_TRENCH_WALL   = 11, /* DOOM TEKWALL4/COMPBLUE orbital citadel monolith + lit cyber LED banks */
    TEX_VIPER         = 12, /* Carbon-crimson enemy fighter armor, gunmetal bevels & amber vents */
    TEX_VOLCANIC      = 13, /* DOOM ROCKRED1/ASHWALL charred basalt split by glowing molten lava veins */
    TEX_BOSS_CORE     = 14, /* Fractured incandescent crimson-gold reactor crystal + containment bars */
    TEX_COUNT         = 15,
};

/* Explicit HUD palette indices inside PLAYPAL[208..223] (invariant across all 4 stages!) */
enum {
    C_BLACK      = 0,
    C_HUD_BG     = 208, /* Riveted dark STBAR steel-navy */
    C_HUD_BG2    = 209, /* Beveled lighter steel panel */
    C_HUD_EDGE   = 210, /* Crisp metallic rim highlight */
    C_HUD_WHITE  = 211, /* Pure white */
    C_HUD_SILVER = 212, /* Brushed alloy silver */
    C_HUD_GREY   = 213, /* Weathered gunmetal */
    C_HUD_GOLD   = 214, /* Arcade gold / LED amber */
    C_HUD_GOLD_D = 215, /* Dark bronze shadow */
    C_HUD_GREEN  = 216, /* Shield / online emerald */
    C_HUD_GRN_D  = 217, /* Dark forest green */
    C_HUD_CYAN   = 218, /* Targeting HUD cyan */
    C_HUD_CYN_D  = 219, /* Deep cyber teal */
    C_HUD_RED    = 220, /* Danger / lock-on crimson */
    C_HUD_RED_D  = 221, /* Dark crimson bezel */
    C_HUD_ORANGE = 222, /* Warning orange */
    C_HUD_INK    = 223, /* Deep crisp outline ink */
};

/* Full-bright emissive shortcuts inside PLAYPAL[224..255] */
enum {
    C_EMIT_CYAN   = 228,
    C_EMIT_GREEN  = 236,
    C_EMIT_GOLD   = 245,
    C_EMIT_FIRE   = 242,
    C_EMIT_RED    = 252,
};

/* Triangle shading flags */
#define E3D_FLAT      0x00u
#define E3D_GOURAUD   0x01u
#define E3D_UNLIT     0x02u /* Force COLORMAP[0] full-bright */
#define E3D_TWOSIDED  0x04u
#define E3D_FLASH     0x08u /* Force DOOM COLORMAP[32] impact hit-flash */
#define E3D_SHIMMER   0x10u /* Force DOOM COLORMAP[33] barrel-roll energy shield tint */

typedef struct {
    float x, y, z;
} vec3_t;

typedef struct {
    float m[9];
} mat3_t;

typedef struct {
    int8_t  x, y, z;    /* Q6 vertex coords (-127..127 -> -2.0..+2.0 scaled by obj scale) */
    int8_t  nx, ny, nz; /* smooth vertex normal (-127..127) */
    uint8_t u, v;       /* texture coords (0..255 -> 0.0..64.0 texels) */
} mesh_vert_t;

typedef struct {
    uint8_t v0, v1, v2;
    uint8_t mat;        /* fallback MAT_* */
    uint8_t tex;        /* TEX_* 0..14 */
    uint8_t flags;      /* E3D_* */
} mesh_tri_t;

typedef struct {
    const mesh_vert_t *verts;
    uint16_t           nverts;
    const mesh_tri_t  *tris;
    uint16_t           ntris;
} mesh3d_t;

typedef enum {
    FX3D_DISC = 0,
    FX3D_BEAM,
    FX3D_RING,
    FX3D_SPARK,
} fx3d_kind_t;

typedef struct {
    float   x, y, z;
    float   pitch, yaw, roll;
    float   fov_scale;
    float   fog_start, fog_end;
    float   sun_x, sun_y, sun_z;
    float   ground_y;
    float   scroll_z;
    int     stage_theme;
    float   time;
} e3d_cam_t;

extern uint8_t e3d_xa[LH], e3d_xb[LH];

/* Engine lifecycle */
void e3d_init(void);
void e3d_set_theme(int stage_theme);
void e3d_begin_frame(const e3d_cam_t *cam);

/* Math helpers */
mat3_t e3d_rot_euler(float pitch, float yaw, float roll);
mat3_t e3d_mat_mul(const mat3_t *a, const mat3_t *b);

/* Submit 3D geometry (override_tex < TEX_COUNT overrides mesh face textures; 0xFF keeps mesh tex!) */
void e3d_submit_mesh(const mesh3d_t *mesh, vec3_t pos, const mat3_t *rot, float scale,
                     uint8_t override_tex, uint8_t extra_flags);
void e3d_submit_mesh_nonuniform(const mesh3d_t *mesh, vec3_t pos, const mat3_t *rot,
                                vec3_t scale, uint8_t override_tex, uint8_t extra_flags);

/* Submit depth-tested 3D FX */
void e3d_submit_disc(vec3_t world_pos, float radius_world, uint8_t mat, uint8_t shade, bool halo);
void e3d_submit_beam(vec3_t p0, vec3_t p1, float half_w_world, uint8_t mat, uint8_t core_col);
void e3d_submit_ring(vec3_t world_pos, float radius_world, uint8_t col);
void e3d_submit_spark(vec3_t p0, vec3_t p1, uint8_t col);

/* Project world point to logical screen */
bool e3d_project_point(vec3_t world_pos, float *sx, float *sy, float *inv_z_out);

/* Render one 8-row logical band (single-core wrapper or dual-core thread-safe zbuf!) */
void e3d_render_band(const band_t *B);
void e3d_render_band_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);

int  e3d_stat_tris(void);

/* Crisp 2D STBAR / Cockpit HUD primitives */
void h2d_pset(const band_t *B, int x, int y, uint8_t c);
void h2d_hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void h2d_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void h2d_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge);
void h2d_pill(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t hi, uint8_t edge);
void h2d_stbar_panel(const band_t *B, int x, int y, int w, int h, uint8_t edge);
void h2d_circle_ring(const band_t *B, int cx, int cy, int r, uint8_t c);
void h2d_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c);
int  h2d_text_w(const char *t, int scale);
void h2d_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
void h2d_text_out(const band_t *B, const char *t, int x, int y, uint8_t c, uint8_t out, int scale);
void h2d_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
void h2d_label_out(const band_t *B, const char *t, int y, uint8_t c, uint8_t out, int scale);
