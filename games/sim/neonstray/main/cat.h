// NEON STRAY — Biomechanical 3D Articulated Cat Rig & Multi-Cat Social Ecosystem.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "world.h"

#define CAT_COUNT 5 /* 0 = Rusty (player's Stray cat), 1..4 = autonomous NPC cats */

typedef enum {
    CAT_COAT_GINGER = 0,  /* RUSTY: Iconic Stray orange/marmalade tabby + cyan B-12 harness! */
    CAT_COAT_CALICO,      /* MOCHI: White + orange + charcoal calico explorer */
    CAT_COAT_TUXEDO,      /* SHADOW: Sleek void-black tuxedo w/ white paws & emerald eyes */
    CAT_COAT_BLUE,        /* BLUE: Plush Russian Blue silver-gray rooftop lounger */
    CAT_COAT_SIAMESE,     /* CREAM: Warm cream-point Siamese chatterbox w/ sapphire eyes */
} cat_coat_t;

typedef enum {
    CAT_ACT_IDLE = 0,
    CAT_ACT_MOVE,
    CAT_ACT_JUMP,
    CAT_ACT_SIT,
    CAT_ACT_GROOM,
    CAT_ACT_SLEEP,
    CAT_ACT_STRETCH,
    CAT_ACT_SCRATCH,
    CAT_ACT_POUNCE,
    CAT_ACT_MEOW,
    CAT_ACT_NUZZLE,
} cat_act_t;

typedef enum {
    CAT_GAIT_WALK = 0,    /* 4-beat lateral walk: BL -> FL -> BR -> FR */
    CAT_GAIT_TROT,        /* 2-beat diagonal trot: (BL+FR) / (BR+FL) */
    CAT_GAIT_GALLOP,      /* Asymmetric rotary gallop / zoomie! */
    CAT_GAIT_STALK,       /* Low crouched feline stalk before pounce */
} cat_gait_t;

typedef enum {
    CAT_JUMP_NONE = 0,
    CAT_JUMP_CROUCH,      /* Coiling hindquarters & aiming at target ledge */
    CAT_JUMP_AIR,         /* Parabolic 3D leap with spine stretch & paw reach */
    CAT_JUMP_LAND,        /* Soft 4-paw impact compression & tail balance */
} cat_jump_phase_t;

typedef struct {
    float x, y, z;
} v3_t;

/* Computed 3D articulated cat skeleton for true depth-sorted isometric rendering! */
typedef struct {
    v3_t pelvis;          /* Rear hip spine anchor */
    v3_t mid_spine;       /* Flexible mid-back joint (arches/ripples!) */
    v3_t chest;           /* Front shoulder spine anchor */
    v3_t neck;
    v3_t head;
    v3_t ear_l, ear_r;
    v3_t nose;
    /* 4 legs: [0]=FL, [1]=FR, [2]=BL, [3]=BR -> hip/shoulder, knee/elbow, paw */
    v3_t leg_top[4];
    v3_t leg_mid[4];
    v3_t leg_paw[4];
    /* 5-joint damped spring-physics tail */
    v3_t tail[5];
    float body_r;         /* Torso thickness radius (world units) */
    float head_r;
    float eye_open;       /* 0=closed/sleep/blink, 1=open */
    float mouth_open;     /* >0 when meowing */
    bool  curled;         /* Curled sleeping loaf posture */
} cat_pose_t;

typedef struct {
    uint8_t    id;
    char       name[10];
    cat_coat_t coat;
    bool       is_player;
    bool       cmd_active;      /* Player cat: true while obeying spoken/tap command; false = AUTO! */
    float      cmd_idle_t;      /* Countdown back to AUTO social mode after finishing a command */
    uint8_t    personality;     /* 0=curious, 1=playful, 2=sleepy, 3=social */

    /* Continuous 3D world position, velocity & orientation (with real feline inertia!) */
    float      x, y, z;
    float      vx, vy, vz;
    float      yaw;             /* Body heading (radians in world XY) */
    float      yaw_rate;        /* Turning velocity -> drives tail counterweight & body lean! */
    float      speed;           /* Horizontal speed (tiles/sec) */
    float      want_speed;      /* Target cruising speed */
    float      head_yaw;        /* Independent head-look yaw (turns BEFORE body!) */
    float      head_pitch;      /* Looking up at rooftops / down at puddles / at player */
    float      look_x, look_y, look_z;
    bool       has_look;

    /* Locomotion & Biomechanical State */
    cat_act_t  act;
    cat_gait_t gait;
    float      act_t;           /* Time in current action */
    float      act_dur;         /* Planned duration for timed actions (sleep/groom/stretch/nuzzle) */
    float      gait_phase;      /* Continuous [0..1) leg cycle */
    float      spine_arch;      /* + = dorsal arch (stretch/startle/land), - = ventral crouch/dip */
    float      body_drop;       /* Vertical squat/compression (crouch, stalk, landing absorb) */
    float      lean_roll;       /* Lateral lean into turns */
    float      breath_t;        /* Continuous breathing phase */
    float      blink_t;         /* Periodic natural blinking */
    float      ear_twitch;      /* Subtle independent ear swivel */
    float      mood;            /* 0..1 happiness/excitement (affects tail height & '?' curl!) */
    float      meow_t;          /* Active meow ring & open mouth timer */
    float      heart_t;         /* Floating warm heart timer */
    float      paw_sfx_phase;

    /* Contextual 3-phase 3D Parabolic Jump State */
    cat_jump_phase_t jphase;
    float      jx0, jy0, jz0;
    float      jx1, jy1, jz1;
    float      jt, jdur, jpeak;

    /* 5-Joint Spring-Physics Tail State (yaw offset & pitch angle per joint) */
    float      tail_yaw[5];
    float      tail_vyaw[5];
    float      tail_pitch[5];

    /* Navigation & Social Interaction Targets */
    bool       has_goal;
    float      goal_x, goal_y, goal_z;
    bool       goal_jump;       /* Jump onto goal_z when approaching edge */
    bool       walk_dir_hold;   /* Continuous directional command ("GO LEFT", "RUN RIGHT"...) */
    float      hold_dx, hold_dy;
    int8_t     social_target;   /* Partner cat index (-1 = none) */
    int8_t     spot_idx;        /* Claimed sleep/scratch spot (-1 = none) */
    int8_t     bottle_idx;      /* Targeted knockable bottle (-1 = none) */
    float      ai_think_t;      /* Next autonomous AI decision timer */
    float      social_cd;       /* Cooldown before starting another automatic greeting */

    /* Cached 3D skeleton for current frame */
    cat_pose_t pose;
} cat_t;

void cat_init_all(cat_t cats[CAT_COUNT], const alley_world_t *w);
void cat_start_jump(cat_t *c, float tx, float ty, float tz);
void cat_rig_update(cat_t *c, const alley_world_t *w, float dt, bool *played_step, bool *played_land);
void cat_ai_tick_all(cat_t cats[CAT_COUNT], alley_world_t *w, float dt,
                     int *stat_meows, int *stat_jumps, int *stat_bottles, int *stat_friends);
void cat_apply_voice_cmd(cat_t cats[CAT_COUNT], alley_world_t *w, int cmd,
                         int *stat_meows, int *stat_jumps);
void cat_command_goto(cat_t cats[CAT_COUNT], alley_world_t *w, float wx, float wy, float wz,
                      int hit_cat, int hit_bottle);
