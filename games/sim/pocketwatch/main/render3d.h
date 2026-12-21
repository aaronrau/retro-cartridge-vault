// POCKET WATCH — Native 464x464 Sub-Pixel Anti-Aliased Swiss Grand Complication Chronograph Engine.
// Sunburst / Clous-de-Paris Guilloche, Azurage Sub-Dials, Open-Heart Escapement, Starry Moonphase & Gyro Parallax.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

typedef struct {
    float tilt_x, tilt_y;       /* Smoothed QMI8658 gyro tilt in [-1..+1] (+x right, +y down) */
    bool  caseback;             /* false = Grand Complication Chronograph Dial, true = Exhibition Caseback */
    float flash_boost;          /* Subtle sheen pulse when switching edition/view */

    /* Live Astronomical & Mechanical Angles (radians; 0 = 12 o'clock, clockwise = positive) */
    float ang_hr;               /* Hour hand clockwise angle */
    float ang_min;              /* Minute hand clockwise angle */
    float ang_sec_live;         /* Live real-time running seconds hand clockwise angle */
    float ang_sec_center;       /* Central sweeping hand (live seconds when chrono idle, 1/5s stopwatch when active) */
    float ang_chrono_min;       /* 3:00 30-Minute chronograph counter angle */
    float ang_tide;             /* 9:00 Ocean tide indicator angle (0=HIGH, PI/2=EBB, PI=LOW, 3PI/2=FLOOD) */
    float ang_moon_disc;        /* 12:00 Starry cobalt-enamel moonphase disc angle (0..PI per lunation) */
    float ang_balance;          /* 6:00 4 Hz oscillating free-sprung balance wheel angle */
    float ang_escape;           /* 15-tooth club-tooth Swiss escape wheel stepping angle */
    float ang_pallet;           /* Swiss lever pallet fork rocking angle */
    float ang_gear_fourth;      /* Fine-toothed 32T fourth/seconds wheel spin */
    float ang_gear_third;       /* Fine-toothed 28T intermediate wheel spin */
    float ang_gear_barrel;      /* Caseback 36T mainspring barrel spin */
    float ang_gear_center;      /* Caseback 40T center great wheel spin */
    float ang_column;           /* Caseback 8-pillar blued steel chronograph column wheel angle */
    float ang_rotor;            /* Caseback QMI8658 gravity/gyro-driven 24K gold automatic rotor (0 = 6:00) */
    float rotor_wind_acc;       /* Cumulative winding motion */

    /* Chronograph & Calendar Readouts */
    bool    chrono_active;      /* True while stopwatch is engaged or holding a split (> 0) */
    bool    chrono_running;     /* True while chronograph clutch is actively engaged */
    float   chrono_sec;         /* Elapsed chronograph seconds (for optional split indicator) */
    uint8_t finish;             /* watch_finish_t: 0=Geneva Blue, 1=Savoy Ivory, 2=Glashutte, 3=Noir Chrono */
    int     day_num;            /* 1..31 for 4:30 chamfered date window */
    int     month_num;          /* 1..12 for 12:00 right calendar aperture */
    int     wday_num;           /* 0..6 for 12:00 left calendar aperture */
    int     moon_illum_pct;     /* 0..100 live Jean Meeus lunar illumination % */
    float   moon_phase;         /* 0..1 synodic phase (0=New, 0.25=1st Qtr, 0.5=Full, 0.75=3rd Qtr) */
    float   local_hour_f;       /* 0..24 local solar time */
    float   lst_deg;            /* Real Local Sidereal Time [0..360) deg for live constellation chart */
    float   obs_lat_deg;        /* Observer latitude (+37.5 deg N) */
    float   sun_alt_deg, sun_az_deg;   /* Real Solar horizontal Altitude & Azimuth */
    float   moon_alt_deg, moon_az_deg; /* Real Lunar horizontal Altitude & Azimuth */
    int     tide_pct;           /* 0..100 live M2+S2 ocean tide height % */
    int     bat_pct;            /* 0..100 AXP2101 battery power reserve (-1 if absent) */
    int     bat_mv;             /* Live battery voltage in mV */
    bool    bat_valid;          /* True when battery telemetry is valid */
    bool    bat_present;        /* True when LiPo battery is detected */
    bool    bat_usb;            /* True when USB VBUS is attached */
    bool    bat_charging;       /* True when actively charging */
} r3d_watch_pose_t;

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
    uint32_t a = ((uint32_t)alpha + 4u) >> 3;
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
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void r3d_init(void);
void r3d_prepare_watch(const r3d_watch_pose_t *pose);
void r3d_render_watch_band(const band_t *B, uint16_t zbuf[BAND_H][LW]);
int  r3d_stat_tris(void);

/* Anti-Aliased Native 464x464 UI & Horology Primitives */
void r3d_fill_circle_aa(const band_t *B, float cx, float cy, float r, uint16_t c, uint8_t alpha);
void r3d_stroke_circle_aa(const band_t *B, float cx, float cy, float r, float thick, uint16_t c, uint8_t alpha);
void r3d_fill_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad, uint16_t c, uint8_t alpha);
void r3d_stroke_rrect_aa(const band_t *B, float x0, float y0, float x1, float y1, float rad, float thick, uint16_t c, uint8_t alpha);
void r3d_draw_arc_aa(const band_t *B, float cx, float cy, float r, float thick, float a0_deg, float a1_deg, uint16_t c, uint8_t alpha);
int  r3d_text_width(const char *s, int scale);
void r3d_text(const band_t *B, int x, int y, const char *s, int scale, uint16_t c, uint8_t alpha, bool shadow);
void r3d_text_center(const band_t *B, int cx, int y, const char *s, int scale, uint16_t c, uint8_t alpha, bool shadow);
