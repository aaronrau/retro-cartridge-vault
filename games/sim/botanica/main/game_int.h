// BOTANICA 3D — Shared internal game state between game.c (simulation) and draw.c (modern HUD).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "botany.h"
#include "engine3d.h"
#include "game.h"

typedef enum {
    SCR_TITLE = 0,
    SCR_PLAY,
    SCR_MENU,
} screen_id_t;

typedef struct {
    bool  active;
    uint8_t kind;
    vec3_t pos;
    vec3_t vel;
    float age, life;
    float rad;
    uint8_t r, g, b, alpha;
} sim_part_t;

#define MAX_SIM_PARTS 96

/* Per-species persistent garden slot */
typedef struct {
    float   growth;      /* 0.0 .. 1.0 */
    float   water;       /* 0.0 .. 1.0 */
    float   light;       /* 0.0 .. 1.0 */
    float   nutrients;   /* 0.0 .. 1.0 */
    float   humidity;    /* 0.0 .. 1.0 */
    uint8_t pot;         /* plant_pot_t */
    uint8_t blooms;      /* times brought to full bloom */
    int8_t  wither_idx;  /* -1 = healthy, >= 0 = leaf index needing prune */
    uint8_t pad;
} plant_slot_t;

typedef struct {
    screen_id_t scr;
    float time;

    /* Active species & persistent slots */
    uint8_t      species;
    uint8_t      studio;
    uint8_t      gyro_on;
    uint8_t      sound_mode;
    plant_slot_t slots[SPECIES_COUNT];

    /* Smoothly eased visual parameters */
    float vis_growth;
    float soil_wet;
    float sun_beam;
    float pour_timer;
    float pour_emit_acc;
    float mist_timer;
    float mist_emit_acc;
    float feed_timer;
    float btn_flash[4];
    int   last_stage;

    /* 3D Camera (gyro tilt + wrist twist + touch drag) */
    float cam_yaw;          /* Continuous orbit angle (rad) */
    float cam_pitch;        /* Elevation angle (rad, 0.22..1.06) */
    float gyro_yaw_off;     /* Smooth tilt-induced azimuth offset */
    float gyro_pitch_off;   /* Smooth tilt-induced pitch offset */
    float gyro_ref_gx;      /* Smooth resting tilt reference */
    float gyro_ref_gy;
    bool  gyro_cal_ok;
    bool  gyro_live;

    /* Touch tracking */
    bool  touching;
    bool  dragging;
    float t_down_x, t_down_y;
    float t_last_x, t_last_y;
    float t_down_time;

    /* Spring-damped living plant physics */
    float sway_x, sway_z;
    float sway_vx, sway_vz;
    float bounce, bounce_v;
    float prev_gx, prev_gy;

    /* Toast notification */
    char  toast[40];
    float toast_t;

    /* 3D particle pool */
    sim_part_t parts[MAX_SIM_PARTS];
    vec3_t     crown_pos;

    /* Save bookkeeping */
    bool  dirty;
    float save_cd;
} botanica_t;

extern botanica_t G;

/* Helper geometry positions for the 4 bottom arc buttons (shared by hit-testing & HUD drawing) */
void hud_action_btn_pos(int idx, float *cx, float *cy, float *rad);
void draw_hud_band(const band_t *B);
