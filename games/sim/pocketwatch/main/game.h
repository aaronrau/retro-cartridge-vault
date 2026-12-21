// POCKET WATCH — Native 464x464 Mechanical 3D Grand Complication Horology Engine.
// 6-Axis QMI8658 Gyroscope 3D Tilt View, Multi-Layer Meshing Gears, Accurate Time, Date, Moonphase & Ocean Tide.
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
    FINISH_GOLD = 0,        /* Geneva Blue: Royal Sapphire Blue & 18K Warm Gold */
    FINISH_ROSE,            /* Savoy Ivory: Clous-de-Paris Cream & Thermal-Blued Steel */
    FINISH_PLATINUM,        /* Glashutte: Brushed Slate & Platinum / Rose Gold */
    FINISH_OBSIDIAN,        /* Noir Chrono: Piano Black & Gold / Ice-White */
    FINISH_RETRO,           /* Retro 1978: Vintage Racing Checkered Track, Aged Brass & VFD Phosphor-Mint! */
    FINISH_ROMAN,           /* Roma Antiqua: Ancient Roman Travertine Marble, Roman Numerals & Antikythera Bronze! */
    FINISH_COUNT
} watch_finish_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_SET_FINISH,
    EV_SET_SPEED,
    EV_SET_VIEW,            /* a: 0=dial, 1=caseback */
    EV_SET_TILT,            /* x=yaw_deg, y=pitch_deg (for host sim & console!) */
    EV_SET_EPOCH,           /* a=hi32, b=lo32 via game_set_utc_epoch() */
    EV_SET_BRIGHT,          /* a=0..4 brightness level */
    EV_CHRONO,              /* a: 0=toggle start/stop, 1=reset/flyback */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz;       /* Gravity vector in screen coords (+gx right, +gy down) */
    float wx, wy, wz;       /* 3-axis gyroscope angular rates (rad/s) */
    float shake;            /* Linear acceleration shake magnitude */
    bool  valid;
} game_motion_t;

extern uint16_t pw_xa[LH], pw_xb[LH]; /* Circular chord bounds [xa, xb) per scanline */

void        game_init(void);
void        game_post(const game_ev_t *e);
void        game_post_simple(ev_type_t type, int a, int b);
void        game_set_utc_epoch(int64_t utc_sec, bool synced_atomic);
void        game_set_tz_min(int tz_min);
void        game_set_tide_off_min(int tide_min);
void        game_tick(float t, float dt, const game_motion_t *m);
void        game_frame_begin(void);
void        game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW]);
int         game_frame_ms(void);
uint8_t     game_brightness(void);
void        game_set_perf(float fps, float cpu_ms);
void        game_status(char *buf, int n);
const char *game_finish_name(watch_finish_t fin);
const char *game_speed_name(int spd_idx);
