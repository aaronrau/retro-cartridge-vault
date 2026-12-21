// Internal shared state & native 464x464 scene interfaces for GAME DEMO v2.
#pragma once

#include "game.h"
#include "plat.h"
#include "render3d.h"

#define PI_F          3.14159265f
#define GD_SAVE_MAGIC 0x47443436u /* "GD46" */
#define GD_SAVE_VER   2u

typedef enum {
    UI_DEMO = 0,
    UI_MENU,
} ui_mode_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t  scene;         /* Last active demo_scene_t */
    uint8_t  mat_aurelia;   /* 0..5 PBR MatCap for Aurelia sculpture */
    uint8_t  mat_car;       /* 0..5 PBR MatCap for Apex GT paint */
    uint8_t  auto_tour;     /* 0=manual, 1=auto cycle scenes every 14s */
    uint8_t  show_hud;      /* 1=frosted glass HUD, 0=pure full-bleed cinema */
    uint8_t  brightness;    /* 1..5 AMOLED level */
    uint8_t  sound_on;      /* 1=on, 0=mute */
    uint8_t  reserved;
} gd_save_t;

/* World 0: Aurelia 3D Sculpted PBR Knot + Ring + Diamond */
typedef struct {
    float yaw, pitch;
    float vyaw, vpitch;
    float ring_spin;
    float flash_t;          /* Material-swap light sweep timer */
} aurelia_state_t;

/* World 1: Native 464p NASA Blue Marble Earth */
typedef struct {
    float lon, lat;
    float vlon, vlat;
    float sun_ang;
    float sun_target;
    float cloud_off;
    float moon_ang;
    float flash_t;
    /* Precomputed per-frame 3x3 globe rotation & lighting (Q14 fixed-point) */
    int32_t m00, m01, m02;
    int32_t m10, m11, m12;
    int32_t m20, m21, m22;
    int32_t lx, ly, lz;     /* Sun vector in view space (Q14) */
    int32_t hx, hy, hz;     /* Half-vector for ocean sun glint (Q14) */
    int     cld_shift;      /* Horizontal cloud texture shift [0..511] */
    /* Precomputed orbiting 3D Moon in screen space */
    float   moon_sx, moon_sy, moon_r, moon_z;
    bool    moon_front;
} earth_state_t;

/* World 2: Swiss Mechanical 3D Tourbillon Movement */
typedef struct {
    float yaw, pitch;
    float vyaw, vpitch;
    float gear_t;
    float flash_t;
} tourb_state_t;

/* World 3: Native 464p Studio Orbs (Mirror Chrome, Snell Glass, 24K Gold, Plasma) */
typedef struct {
    float cam_yaw, cam_pitch;
    float vyaw, vpitch;
    float ripple_t;
    float ripple_x, ripple_z;
    float pulse_t;
    r3d_v3_t pulse_col;
    r3d_v3_t orb_pos[4];
    float    orb_rad[4];
    /* Precomputed per-frame projected spheres sorted back-to-front */
    int      order[4];
    float    sx[4], sy[4], sr[4], sz[4];
    float    sh_x[4], sh_z[4], sh_r[4];
    r3d_v3_t cam_pos, cam_r, cam_u, cam_f;
    float    focal;
} orbs_state_t;

typedef struct {
    gd_save_t       save;
    ui_mode_t       ui;
    demo_scene_t    scene;
    float           t;
    float           scene_t;
    float           trans_t;        /* Cross-scene light iris transition */
    float           hint_t;         /* Subtle ephemeral tap/drag hint timer */
    float           fps;
    float           cpu_ms;
    bool            touch_down;
    float           tx0, ty0, tx, ty, last_tx, last_ty;
    float           touch_dist;
    game_motion_t   mot;
    aurelia_state_t aur;
    earth_state_t   earth;
    tourb_state_t   tourb;
    orbs_state_t    orbs;
} gd_state_t;

extern gd_state_t G;

void scenes_init(void);
void scenes_tick(float dt);
void scenes_frame_begin(void);
void scenes_draw_band(const band_t *B, uint16_t zbuf[BAND_H][LW]);
void scenes_on_tap(float x, float y);
void scenes_on_drag(float dx, float dy);
void scenes_cycle_material(void);
int  scenes_active_material(void);

void draw_hud_band(const band_t *B);
void draw_menu_band(const band_t *B);
