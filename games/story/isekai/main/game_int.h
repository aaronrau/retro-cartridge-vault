// Isekai Hero! internal shared state, episode scripting structs, QTE engine & persistence.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "gfx.h"
#include "plat.h"

#define NUM_EPISODES 12

typedef enum {
    MODE_TITLE = 0,
    MODE_EP_SELECT,   /* Story Episode Select + Gag Reel counter + Turbo toggle */
    MODE_GAG_GALLERY, /* Watch any unlocked hilarious slapstick Fail Gag! */
    MODE_PLAY,        /* Live Dragon's Lair animated anime episode */
    MODE_GAMEOVER,    /* Out of hearts (3 per run -> 1-tap instant retry at current episode!) */
    MODE_ENDING,      /* True Anime Credits Finale + Rank S/A/B/C + Turbo Unlock! */
    MODE_PAUSE,       /* Pause / Sound / Co-Op / Library */
    MODE_MP_MENU,     /* Bluetooth Co-Op Duo setup */
} game_mode_t;

typedef enum {
    ACT_NONE = 0,
    ACT_UP,           /* Swipe Up (or tap top zone) */
    ACT_DOWN,         /* Swipe Down (or tap bottom zone) */
    ACT_LEFT,         /* Swipe Left (or tap left zone) */
    ACT_RIGHT,        /* Swipe Right (or tap right zone) */
    ACT_TAP,          /* Quick Tap / BOOT button (Parry / Catch / Action!) */
} qte_act_t;

typedef enum {
    PH_CARD = 0,      /* Anime Episode Title Card ("EP.1 - CROSSWALK!") */
    PH_SETUP,         /* Animated comedy danger setup */
    PH_QTE,           /* Flashing Dragon's Lair reflex decision window! */
    PH_SUCCESS,       /* Heroic slapstick success animation! */
    PH_FAIL,          /* Hilarious cartoon anime fail gag animation! */
} phase_t;

typedef enum {
    BG_TOKYO = 0,     /* Twilight Japanese crosswalk + vending machine */
    BG_CLOUDS,        /* Starry pink/gold Useless Goddess Cloud Realm */
    BG_SKY,           /* High-altitude zooming anime clouds + tiny castle below */
    BG_GUILD,         /* Cozy timber Fantasy Adventurer's Guild Hall */
    BG_MEADOW,        /* Sunny emerald anime meadow + distant castle */
    BG_LAVA,          /* Mount Dramatic crimson lava chasm + rope bridge */
    BG_CASTLE,        /* Gothic purple Demon Castle + disco beams */
    BG_THRONE,        /* Lightning-lit Crimson Dragon Throne Room */
    BG_SUNSET,        /* Crumbling sky castle / golden anime sunset finale */
} bg_kind_t;

typedef struct {
    uint8_t     chapter;     /* 1..4 */
    uint8_t     bg;          /* bg_kind_t */
    uint8_t     nbeats;      /* 1 (normal) or 2 (epic boss combo!) */
    uint8_t     act[2];      /* qte_act_t required for beat 0 & beat 1 */
    const char *title;       /* Short episode title (<= 17 chars) */
    const char *setup_line;  /* Setup comedy line */
    const char *cue_word;    /* Prompt word ("JUMP!", "SKILLET!", "DUCK!", etc.) */
    const char *cue_word2;   /* Beat 2 prompt word (for 2-beat boss combos) */
    const char *win_sfx;     /* Big comic impact pop ("CLANG!", "WHOOSH!", etc.) */
    const char *win_line;    /* Victory comedy punchline */
    const char *fail_sfx;    /* Slapstick fail pop ("BONK!", "MOOO!", "ZAP!") */
    const char *fail_line;   /* Goddess Lumi's snarky fail quip! */
    const char *gag_name;    /* Name in the 12-Gag Comedy Gallery */
    uint8_t     cue_sfx;     /* sfx_t played on setup/cue */
    uint8_t     win_snd;     /* sfx_t played on success */
    uint8_t     fail_snd;    /* sfx_t played on fail */
} episode_t;

typedef struct {
    uint32_t magic;
    uint32_t best_score;
    uint8_t  unlocked;       /* highest unlocked episode (0..11) */
    uint8_t  cleared;        /* bit 0 = cleared story (unlocks Turbo Mode!) */
    uint8_t  best_rank;      /* 0=none, 1=C, 2=B, 3=A, 4=S */
    uint8_t  sound;          /* 0..2 */
    uint16_t gags_seen;      /* bitmask of 12 discovered slapstick fail gags! */
    uint8_t  turbo;          /* 0=Normal anime timing, 1=Turbo reflex mode */
    uint8_t  pad;
} save_data_t;

typedef struct {
    bool            linked;
    bool            is_host;
    bool            peer_valid;
    plat_mp_state_t state;
    int8_t          rssi;
    uint8_t         pep;
    uint8_t         pphase;
    uint8_t         plast_ok;  /* 1 if peer nailed current beat! */
    uint8_t         pcombo;
    float           tx_t, rx_age;
} mp_t;

typedef struct {
    game_mode_t mode, prev_mode;
    float       t, mode_t;
    save_data_t save;

    /* Run state */
    int     ep;              /* current episode 0..11 */
    int     sel_ep;          /* cursor in Episode Select / Gag Gallery */
    phase_t phase;
    float   ph_t;            /* elapsed seconds in current phase */
    float   ph_dur;          /* total duration of current phase */
    int     beat;            /* 0 or 1 inside multi-beat boss episode */
    int     hearts;          /* 3 hearts per story run */
    int     score;
    int     combo;           /* consecutive clean QTEs */
    int     fails_run;       /* fails this story run (for S/A/B/C Rank) */
    bool    gag_preview;     /* true when replaying a gag from Gag Gallery */
    bool    peer_saved;      /* P2 co-op saved this beat! */
    float   flash_t;         /* impact white/gold screen flash */
    float   shake;           /* screen shake timer */
    uint8_t wrong_act;       /* wrong input pressed (for comic feedback) */

    /* Touch swipe detection */
    bool    touch_down;
    float   tx0, ty0, tx, ty;
    float   touch_t;
    bool    swipe_fired;

    /* Toast */
    char    toast[26];
    uint8_t toast_col;
    float   toast_t;

    mp_t    mp;
} game_t;

extern game_t G;
extern const episode_t EPISODES[NUM_EPISODES];

void  play_start_story(int start_ep);
void  play_start_gag(int ep);
void  play_input(qte_act_t act);
void  play_tick(float dt);
void  play_peer_hit(uint8_t ep, uint8_t beat);

void  game_toast(const char *msg, uint8_t col, float dur);
void  game_save_profile(void);
int   story_gags_count(void);

void  mp_tick(float dt);
void  mp_send_hit(uint8_t ep, uint8_t beat);
void  mp_set_mode(int cmd);
const char *mp_state_str(void);

void  draw_prepare(void);
void  draw_band(const band_t *B);
