// POCKET WATCH internal shared state across watch.c, render3d.c & draw.c.
#pragma once

#include "clock_astro.h"
#include "game.h"
#include "plat.h"
#include "render3d.h"

#define SAVE_MAGIC   0x50573436u /* "PW46" */
#define SAVE_VERSION 1

typedef enum {
    UI_WATCH = 0,       /* Pure 3D Mechanical Pocket Watch (+ optional tap telemetry overlay) */
    UI_DECK,            /* Native 464x464 Frosted-Glass Watchmaker Deck (PWR button) */
    UI_SETCLOCK,        /* Precision Watchmaker Time, Date, Timezone & Tide Port Adjuster */
} ui_mode_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t  finish;            /* 0..3: Gold / Rose / Platinum / Obsidian */
    uint8_t  bright_lvl;        /* 0..4 AMOLED dimmer */
    uint8_t  sfx_mode;          /* 0=mute, 1=soft tick, 2=loud tick */
    uint8_t  hud_mode;          /* 0=clean watch, 1=complication telemetry ring */
    uint8_t  wifi_sync_req;     /* 1=run atomic SNTP boot sync on next boot */
    uint8_t  pad;
    int16_t  tz_offset_min;     /* Minutes from UTC (default -480 = PST UTC-8) */
    int16_t  tide_offset_min;   /* Port lunitidal lag in minutes (-360..+360) */
    int64_t  saved_utc_sec;     /* Last saved UTC epoch for offline RTC continuity */
} pw_save_t;

typedef struct {
    float         t;
    float         fps, cpu_ms;
    ui_mode_t     ui;
    pw_save_t     save;
    game_motion_t mot;

    /* Live Astronomical Clock & Mechanical Kinematics */
    double        base_utc_sec;     /* Anchor UTC epoch when real-time clock was synced/set */
    float         base_mono_t;      /* Monotonic clock t at anchor */
    double        sim_offset_sec;   /* Accumulated offset while time speed > 1x */
    double        live_utc_sec;     /* Current displayed UTC epoch */
    astro_state_t astro;
    int           speed_idx;        /* 0=REAL (1x), 1=60x, 2=1800x, 3=43200x (1 day/2s!) */
    bool          atomic_synced;
    int           last_beat;        /* 4 Hz escapement beat tracker for tick/tock SFX */
    float         save_timer;       /* Periodic NVS epoch checkpoint timer */
    plat_battery_t bat;             /* Live AXP2101 battery power reserve state */
    float         bat_timer;        /* Periodic 3-second AXP2101 poll timer */

    /* 3D Gyroscope + Touch Parallax & Real-Physics Automatic Gravity Winding Rotor */
    float         yaw, pitch;       /* Current smoothed off-axis parallax tilt (rad) */
    float         target_yaw;       /* Unused legacy field kept for struct layout */
    float         drag_yaw, drag_pitch;
    float         vyaw, vpitch;
    float         gyro_yaw, gyro_pitch;
    float         gyro_zero_x, gyro_zero_y;
    bool          gyro_zeroed;
    float         rotor_ang;        /* Automatic gravity winding rotor angle (rad; 0 = 6:00 bottom) */
    float         rotor_vel;        /* Automatic rotor angular velocity (rad/s) */
    float         rotor_wind_acc;   /* Cumulative mechanical winding motion driving reverser/barrel */
    bool          caseback;         /* True when viewing Flat Circular Exhibition Caseback */
    bool          force_tilt;       /* True when explicit tilt angle injected (sim/console) */
    float         force_yaw, force_pitch;
    float         flash_t;          /* Shimmer glint when changing finish/flipping */

    /* Mechanical Stopwatch Chronograph State (1/5-second sweep + 30-minute counter + flyback!) */
    bool          chrono_active;    /* True when chrono stopwatch owns central hand (>0 or running) */
    bool          chrono_running;   /* True when horizontal clutch engaged & stopwatch counting */
    float         chrono_sec;       /* Elapsed stopwatch seconds (0..1800+) */
    float         column_ang;       /* Smoothly indexed 8-pillar blued steel column wheel angle */
    float         column_target;    /* Target column wheel step (+PI/4 per pusher actuation!) */
    bool          flyback_anim;     /* Smooth mechanical flyback snap-back to 0 */

    /* Watchmaker Clock-Setting Cursor (UI_SETCLOCK) */
    int           set_field;        /* 0=HR, 1=MIN, 2=DAY, 3=MON, 4=YR, 5=TZ, 6=TIDE */

    /* Touch Gesture State */
    bool          touch_down;
    bool          touch_dragged;
    float         tx0, ty0, tx, ty;
    float         touch_down_t;
    float         last_tap_t;

    /* Status Toast */
    char          toast[44];
    float         toast_t;
} pw_state_t;

extern pw_state_t W;

void pw_save_now(void);
void pw_toast(const char *msg, float secs);

void draw_watch_band(const band_t *B, uint16_t zbuf[BAND_H][LW]);
void draw_hud_and_menus_band(const band_t *B);
