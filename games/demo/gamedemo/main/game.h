// GAME DEMO v2 — Native 464x464 Retina PBR Studio 3D Showcase (1:1 RGB565, Zero Pixel Scaling).
// Dual-core band-binned Path-Traced MatCap + 64-Ray Baked AO + 512x256 NASA Earth + Analytic Refraction.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LW       464        /* Native 1:1 Retina AMOLED width (even for CO5300) */
#define LH       464        /* Native 1:1 Retina AMOLED height */
#define VIEW_CX  232        /* Circular viewport center X */
#define VIEW_CY  232        /* Circular viewport center Y */
#define VIEW_R   231        /* Full-bleed circular radius on 464x464 */
#define BAND_H   16         /* 16 rows/band -> 29 bands (14.5 KB band + 14.5 KB Z-buf per core in SRAM!) */
#define NBANDS   ((LH + BAND_H - 1) / BAND_H)

typedef struct {
    uint16_t *px;           /* LW * BAND_H native little-endian RGB565 pixels */
    int       y0, y1;       /* Screen scanlines [y0, y1) */
} band_t;

typedef enum {
    SCENE_AURELIA = 0,      /* 2,160-Tri Sculpted PBR Trefoil + Ring + Diamond (64-Ray Baked AO) */
    SCENE_EARTH,            /* Native 464p NASA Blue Marble Earth + Clouds + Night Cities + Moon */
    SCENE_TOURB,            /* Living 3D Swiss Mechanical Tourbillon (Meshing Gears + Ruby Jewels) */
    SCENE_ORBS,             /* Native 464p Mirror Chrome, Snell Refraction Glass & 24K Gold Orbs */
    SCENE_COUNT
} demo_scene_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_SET_SCENE,
    EV_SET_MAT,
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz;       /* Gravity vector in screen coords */
    float wz;               /* Angular rate Z */
    float shake;            /* Shake magnitude */
    bool  valid;
} game_motion_t;

extern uint16_t gd_xa[LH], gd_xb[LH]; /* Circular chord bounds [xa, xb) per scanline */

void        game_init(void);
void        game_post(const game_ev_t *e);
void        game_post_simple(ev_type_t type, int a, int b);
void        game_tick(float t, float dt, const game_motion_t *m);
void        game_frame_begin(void);
void        game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);
int         game_frame_ms(void);
uint8_t     game_brightness(void);
void        game_set_perf(float fps, float cpu_ms);
void        game_status(char *buf, int n);
const char *game_scene_name(demo_scene_t sc);
const char *game_mat_name(int mat_idx);
