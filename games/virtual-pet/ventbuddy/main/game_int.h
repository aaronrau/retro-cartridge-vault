// VENT BUDDY — Internal shared game, animation, prop, and palette definitions.
#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "plat.h"

#define PI_F 3.14159265f
#define MAX_PARTS 44
#define NSEG      48

/* Palette indices (0..255). Slots 1..27 are dynamically RGB-morphed every frame! */
enum {
    P_BLACK = 0,

    /* Dynamic emotion-tinted backdrop & subtle radial glow (1..5) */
    P_BG0 = 1, P_BG1, P_BG2, P_BG3, P_BG4,

    /* Dynamic smooth-morphed Pac-Man buddy body ramp (16..27) */
    P_BODY_SPEC = 16,   /* Glossy specular shine */
    P_BODY_HI,          /* Bright upper-left body highlight */
    P_BODY_MAIN,        /* Core mood-morphed body color */
    P_BODY_MID,         /* Gentle lower transition */
    P_BODY_SH,          /* Classic Chomp lower-right crescent rim shade */
    P_BODY_OUT,         /* Deep outer contrast rim */
    P_BODY_ARM,         /* Expressive little arms/feet */
    P_BODY_CHEEK,       /* Blended rosy cheek blush */
    P_AURA_HI,          /* Live voice visualizer peak */
    P_AURA_MID,         /* Live voice visualizer mid */
    P_AURA_DIM,         /* Ambient bezel ring */
    P_RING_STRESS,      /* Calmness vs Stress indicator accent */

    /* Fixed crisp pixel-art prop & UI colors (32..) */
    P_WHITE = 32,
    P_INK,              /* Big glossy dark eyes & outlines */
    P_SLATE,            /* Soft charcoal */
    P_GREY,
    P_LGREY,
    P_RED,
    P_RED_DK,
    P_CORAL,
    P_ORANGE,
    P_GOLD,
    P_YELLOW,
    P_LEMON,
    P_CREAM,
    P_LIME,
    P_GREEN,
    P_GREEN_DK,
    P_MINT,
    P_CYAN,
    P_SKY,
    P_BLUE,
    P_BLUE_DK,
    P_LAVENDER,
    P_PURPLE,
    P_PURPLE_DK,
    P_PINK,
    P_PINK_DK,
    P_HEART,
    P_BROWN,
    P_BROWN_DK,
    P_TAN,
    P_PANEL,
    P_PANEL_HI,
    P_PANEL_BDR,
    P_PANEL_ACT,
    P_COUNT
};

/* 32 Hilarious & Heartwarming Purely Visual Cheer-Up / Comfort Actions! */
typedef enum {
    ACT_NONE = 0,
    /* Angry / Venting loud (9 total) */
    ACT_PUNCHBAG,       /* 1: Red boxing gloves + drops speed-bag + comic bap-bap-bap knockout! */
    ACT_COOL_FAN,       /* 2: Fire helmet + spinning fan + snowflakes + giant shivering ice cube! */
    ACT_WIND_BLAST,     /* 3: Blown back against glass by your loud voice blast, dusts off & salutes! */
    ACT_BALLOON_POP,    /* 4: Inflates huge red anger-balloon -> POP into rainbow confetti & ducks! */
    /* Stressed / Anxious / Fast rant (8 total) */
    ACT_BREATHE,        /* 5: Visual breathing bubble pacer (4s inhale, 2s hold, 4s exhale) puffball! */
    ACT_JUGGLE,         /* 6: Clumsy 3-object juggling (star, heart, rubber duck) -> BONK -> blush bow! */
    ACT_TEA_TIME,       /* 7: Steaming warm mug of cozy tea offered toward you with pinky-up sip! */
    /* Sad / Down / Sighing (8 total) */
    ACT_SCREEN_HUG,     /* 8: Zooms right up & squishes face against watch glass with wide hugging arms! */
    ACT_UMBRELLA,       /* 9: Cute umbrella under raindrops -> tiny sneeze blows clouds -> rainbow + sun! */
    ACT_FLOWER_POP,     /* 10: World's tiniest violin -> tosses it -> pulls HUGE blooming bouquet! */
    /* Happy / Calm / Upbeat (7 total) */
    ACT_DISCO_DANCE,    /* 11: Crooked party hat + shades + mini sparkle-ball + Pac-Man hip wiggle! */
    ACT_HANDSTAND,      /* 12: Wobbly upside-down handstand -> dizzy somersault -> proud sparkle pose! */
    /* ---- 20 NEW VISUAL CHEER-UP COMEDY ACTIONS (v1.1.0 Mega Variety Pack!) ---- */
    ACT_TABLE_FLIP,     /* 13: Dramatic cartoon table flip with flying papers & smug dust-off! */
    ACT_STEAM_WHISTLE,  /* 14: Vintage kettle whistle cap + twin locomotive steam jets out ears! */
    ACT_KARATE_CHOP,    /* 15: Ninja headband + karate chops wooden board in half + shakes sore hand! */
    ACT_VOLCANO_POP,    /* 16: Mini head-volcano rumbles & erupts rainbow hearts & gummy stars! */
    ACT_SMASH_PILLOW,   /* 17: Whacks fluffy cloud-pillow into a blizzard of feathers + nose feather! */
    ACT_BUBBLE_WRAP,    /* 18: 9-bubble glossy bubble-wrap sheet -> joyfully pops them one by one! */
    ACT_SPA_CUCUMBERS,  /* 19: Plush spa headband + green cucumber slices over eyes on steam cloud! */
    ACT_CAT_EARS,       /* 20: Cute cat ears + whiskers playfully batting a bouncing pink yarn ball! */
    ACT_CLOUD_NAP,      /* 21: Flops & bounces on a fluffy cumulus cloud trampoline with pastel Z-stars! */
    ACT_MAGIC_HAT,      /* 22: Magician top hat + star wand tap -> surprised bunny pops out waving! */
    ACT_BLANKET_BURRITO,/* 23: Tightly swaddled in cozy striped blanket burrito wiggling warmly! */
    ACT_HOT_COCOA,      /* 24: Giant steaming cocoa mug + bouncing marshmallows + marshmallow hat! */
    ACT_TEDDY_HUG,      /* 25: Hugs a tiny brown pixel teddy bear tight & holds it out to you! */
    ACT_FIREFLIES,      /* 26: Swirling golden fireflies -> catches one & releases a glowing heart! */
    ACT_PEEKABOO,       /* 27: Covers eyes with tiny hands -> peeks -> pops open with goofy BOO grin! */
    ACT_SKATEBOARD,     /* 28: Backwards red cap + rolling skateboard -> mid-air 360 kickflip! */
    ACT_PIZZA_SLICE,    /* 29: Big melty pepperoni pizza slice + comic cheese-stretch chomp! */
    ACT_ROCKET_ZOOM,    /* 30: Space goggles + mini jetpack -> figure-8 orbit & gentle parachute! */
    ACT_BUBBLE_BLOW,    /* 31: Blue bubble wand -> iridescent soap bubbles -> giant bubble pops on nose! */
    ACT_CROWN_BOW,      /* 32: Golden crown slides down over eyes during royal bow -> blind giggle! */
    ACT_COUNT
} act_t;

typedef enum {
    FACE_NEUTRAL = 0,
    FACE_ATTENTIVE,     /* Wide curious listening eyes + tiny 'o' */
    FACE_CALM,          /* Soft peaceful smile */
    FACE_HAPPY,         /* Crescent ^ ^ smiling eyes + big grin */
    FACE_GIGGLE,        /* Squinting laugh + bobbing grin */
    FACE_CONCERN,       /* Empathetic concerned brows + attentive soft mouth */
    FACE_SOLIDARITY,    /* Determined furrowed brows ("yeah! tell 'em!") */
    FACE_SAD_PUPPY,     /* Huge shimmering empathetic eyes + soft tilt */
    FACE_STARTLED,      /* White sclera wide eyes + blown cheeks */
    FACE_BREATHE_ZEN,   /* Peaceful closed curved eyes + serene smile */
    FACE_SILLY_DIZZY,   /* Spinning spiral/cross eyes + tongue out */
    FACE_CONCENTRATE,   /* Focused scrunched eyes + cute sticking-out tongue */
    FACE_HUG_SQUISH,    /* Squished blushing super-happy glass-hug face */
} face_expr_t;

typedef enum {
    PT_NONE = 0,
    PT_HEART,
    PT_STAR,
    PT_SPARK,
    PT_CONFETTI,
    PT_STEAM,
    PT_SWEAT,
    PT_RAIN,
    PT_SNOW,
    PT_NOTE,
    PT_DUCK,
    PT_PETAL,
    PT_BUBBLE,
    PT_WAVE,
    PT_FEATHER,
    PT_FIREFLY,
    PT_FLAME,
    PT_PAPER,
} ptype_t;

typedef struct {
    uint8_t type;
    uint8_t col;
    float   x, y, vx, vy;
    float   age, life;
    float   size, phase;
} part_t;

typedef enum {
    UI_BUDDY = 0,       /* Pure expressive Vent Buddy view */
    UI_MENU,            /* Compact circular-safe Quick Settings & Mood Stats panel */
    UI_STATS,           /* Visual Emotion Color Ring Breakdown */
    UI_ALGO,            /* Live Emotional Voice Algorithm Tuner (opened via 2nd button / PWR click!) */
} ui_mode_t;

/* Persistent NVS save (v3 expands tricks_mask to 32-bit for all 32 gags; clean upgrade from v1/v2) */
#define VB_SAVE_MAGIC 0x31425655u   /* "UVB1" */
#define VB_SAVE_VER   3
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint8_t  mic_sens;          /* Legacy 0..2 mirror */
    uint8_t  flags;
    uint32_t sessions;
    uint32_t vents_heard;
    uint32_t nods_given;
    uint32_t tricks_shown;
    uint32_t pets_received;
    uint32_t emo_secs[EMO_COUNT];   /* Lifetime seconds spent in each emotion */
    uint32_t tricks_mask;           /* Bitmask of all 32 actions witnessed */
    emo_algo_cfg_t algo;            /* Live algorithm tuner settings */
} vb_save_t;

typedef struct {
    float t;
    ui_mode_t ui;
    float ui_t;

    /* Live emotion snapshot & simulated override */
    emo_snapshot_t emo;
    emo_state_t    sim_emo;
    float          sim_timer;
    uint32_t       last_nod_seq;
    uint32_t       last_phrase_seq;
    uint32_t       last_shout_seq;
    uint32_t       last_sigh_seq;
    uint32_t       last_laugh_seq;

    /* Smooth RGB mood color state (0..255 float RGB) */
    float cur_r, cur_g, cur_b;
    float tgt_r, tgt_g, tgt_b;
    float aura_r, aura_g, aura_b;
    uint32_t pal_gen;

    /* Buddy body physics (relative to center LC, LC) */
    float x, y, vx, vy;
    float R;                /* Current body radius (base ~43 px) */
    float scale;            /* Zoom multiplier (1.0 normal, up to 1.48 during Screen-Hug!) */
    float th;               /* Head tilt angle (radians) */
    float sq_x, sq_y;       /* Squash & stretch multipliers */
    float nod_t;            /* >0 during empathetic nod animation */
    float nod_amp;          /* Depth of current nod */
    float hop_t;            /* >0 during happy bounce */
    float shiver;           /* Shiver / purr amplitude */
    float blush;            /* 0..1 cheek blush strength */
    float eye_open;         /* 0..1 blink state */
    float blink_cd;         /* Next blink timer */
    float gaze_x, gaze_y;   /* Eye look target (-1..+1) */
    float gaze_tx, gaze_ty;
    float gaze_cd;
    float wind_t;           /* >0 when wind-blasted by loud sound */
    float purr_t;           /* >0 when being petted */
    float poke_t;           /* >0 when poked/booped */
    float listen_glow;      /* 0..1 smoothed active-voice aura glow */
    float voice_ring[NSEG]; /* Per-segment live voice visualizer heights */
    face_expr_t face;

    /* Funny visual cheer-up action state */
    act_t act;
    act_t last_act;
    act_t recent_acts[6];   /* Non-repeating history across all 32 gags */
    int   recent_head;
    act_t queued_act;
    float act_t;            /* Elapsed seconds in current action */
    float act_dur;          /* Total duration of current action */
    float act_delay;        /* Brief natural pause before starting queued action */
    float act_cooldown;     /* Prevent action spam */
    float action_p0;        /* Per-action helper phase/state */
    int   action_step;      /* Per-action sub-stage (e.g. punch count, bonk triggered) */

    /* Touch & gesture tracking */
    bool  touch_down;
    float tx0, ty0, tx, ty;
    float touch_dur;
    float rub_dist;         /* Accumulated drag distance over buddy -> triggers petting! */
    float last_tap_t;

    /* IMU tilt & shake */
    game_motion_t motion;
    float shake_cd;

    /* Particles & floating props */
    part_t parts[MAX_PARTS];

    /* Persistent stats & save cadence */
    vb_save_t save;
    float     save_acc_s;
    float     emo_sec_frac;
    bool      save_dirty;
} vb_state_t;

extern vb_state_t V;

/* Shared helpers between game.c and draw.c */
void vb_init_geometry(void);
void vb_update_palette(void);
void vb_spawn_part(ptype_t type, uint8_t col, float x, float y, float vx, float vy, float life, float size);
void vb_start_action(act_t a);
void vb_trigger_nod(float amp);
void draw_prepare(void);
void draw_band(const band_t *B);
