// Game internals shared by game.c (logic), games.c (mini-games) and draw.c (pictures).
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "game.h"
#include "lines.h"
#include "plat.h"

#define PI_F 3.14159265f
#define MAXP 48         /* props in the jar */
#define MAXCUE 24       /* scheduled beats */

typedef enum {
    STAGE_EGG,
    STAGE_CHOMPLET,
    STAGE_KID,
    STAGE_TEEN,
    STAGE_GROWN,
    STAGE_ELDER,
    STAGE_ANCIENT,
    STAGE_COUNT
} stage_t;
typedef enum { FORM_NONE, FORM_SIR, FORM_GREMLIN, FORM_CHONK, FORM_WOBBLER, FORM_SOFTIE, FORM_DUST, FORM_COUNT } form_t;
typedef enum { F_DOTS, F_SODA, F_CHILI, F_BROCCOLI, F_PANCAKE, F_GUM, F_ICE, F_LEMON, F_CANDY, F_POPCORN, F_FRUIT,
               F_COUNT, F_NONE = 0xFF } food_t;
typedef enum { PR_EGG, PR_PLAYING, PR_POTTERING, PR_DOZING, PR_ASLEEP, PR_PAUSE } presence_t;
typedef enum { MOOD_NEUTRAL, MOOD_HAPPY, MOOD_SAD, MOOD_SCARED, MOOD_SLEEPY, MOOD_LOVE, MOOD_ANGRY, MOOD_BULGE,
               MOOD_SHUT, MOOD_LAUGH, MOOD_LOOKUP } mood_t;
typedef enum { FACE_NORMAL, FACE_LOOSE, FACE_BOTTOM } face_t;
typedef enum { MOUTH_AUTO, MOUTH_BITE, MOUTH_HUGE, MOUTH_CLAMP, MOUTH_PUCKER, MOUTH_O, MOUTH_GRIN, MOUTH_CHEW,
               MOUTH_WIDE } mouthmode_t;
typedef enum { P_NONE, P_CRUMB, P_FOOD, P_HEART, P_Z, P_SOCK, P_PLOP, P_FLY, P_EYE, P_MOUTH, P_HAT, P_LETTER, P_PUFF,
               P_STAR, P_SHELL, P_DROP, P_KERNEL, P_SPARK, P_NOTE, P_BALL, P_TRINKET, P_BUBBLE } ptype_t;
typedef enum { HAT_NONE, HAT_PARTY, HAT_TOP, HAT_PROP, HAT_PANCAKE, HAT_BOW, HAT_HORNS, HAT_FUZZ, HAT_CROWN } hat_t;
typedef enum { WISH_NONE, WISH_ROLL, WISH_SNACK, WISH_DARK, WISH_TICKLE, WISH_ON_HEAD, WISH_FIZZ, WISH_WIND, WISH_GAME,
               WISH_FACE, WISH_HOT, WISH_SHH, WISH_WRONG_SIDE, WISH_STROKE, WISH_FLICK, WISH_COUNT } wish_t;
typedef enum { ASK_NONE, ASK_TUMMY, ASK_FUN, ASK_ZIP, ASK_MESS, ASK_SUPPER } ask_t;
typedef enum { GAME_NONE, GAME_SAYS, GAME_STARE, GAME_RAIN, GAME_ALPHA, GAME_LR, GAME_STATUE, GAME_SEEK,
               GAME_COUNT } minigame_t;
typedef enum { PANEL_CLOSED, PANEL_MAIN, PANEL_FOOD, PANEL_GAMES, PANEL_BOOK, PANEL_HELP, PANEL_SOUND,
               PANEL_EVO, PANEL_WORDS, PANEL_SETUP } panel_t;

/* Four clear action-driven Tamagotchi evolution paths */
enum { EVO_FEED = 0, EVO_PLAY = 1, EVO_TALK = 2, EVO_CARE = 3, EVO_PATHS = 4 };

/* Sound is available before hatching, too. Coordinates are logical screen pixels. */
#define EGG_SOUND_X (LC - 39)
#define EGG_SOUND_Y 119
#define EGG_SOUND_W 78
#define EGG_SOUND_H 18

/* 3 round Tamagotchi shell buttons hugging the lower circular bezel (all r <= 71.0 <= JAR_R) */
#define DOCK_BTN_R    15
#define DOCK_L_X      44
#define DOCK_L_Y      121
#define DOCK_C_X      77
#define DOCK_C_Y      133
#define DOCK_R_X      110
#define DOCK_R_Y      121

/* Quick 4-food / 3-game picker bar cleanly in upper sky above Chomp (r <= 70.9 <= JAR_R) */
#define TRAY_X        23
#define TRAY_Y        31
#define TRAY_W        108
#define TRAY_H        22

/* help.c: the tutorial pages (markup described there) */
typedef struct {
    const char *title;
    const char *line[6];
    const char *say;   /* Chomp reads this aloud */
    bool ring;         /* show the growth ring on this page */
} help_page_t;
int help_count(void);
const help_page_t *help_page(int i);

#define PF_GRAV   0x01  /* slides with gravity */
#define PF_HELD   0x02  /* under a finger */
#define PF_FLOAT  0x04  /* rises (hearts, Z's) */
#define PF_RIM    0x08  /* falls out over the rim */
#define PF_EAT    0x10  /* he eats it on contact */
#define PF_STICK  0x20  /* stays where it lands */
#define PF_BOUNCE 0x40  /* bounces off the glass */
#define PF_SPLAT  0x80  /* pops when it reaches the glass (snack rain) */

typedef struct {
    uint8_t type, sub, flags, alive;
    float x, y, vx, vy;     /* relative to the jar centre, y down */
    float age, life;        /* seconds; life 0 = until removed */
    float a;                /* free parameter (rotation, phase, ...) */
} prop_t;

/* Saved record (256 bytes, CRC at the end). Bump PET_VERSION when the layout changes. */
#define PET_MAGIC   0x43484D50u   /* "CHMP" */
#define PET_VERSION 3
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version, size;
    uint32_t seq;
    uint32_t clock;          /* plat_clock_s() at save */
    uint32_t age_s;          /* awake seconds, lifetime */
    uint8_t stage, form, naps, pips;
    uint8_t tummy, fun, zip, mess;
    int8_t manners;          /* + manners, - mischief */
    uint8_t bond, roundness, rim_trips;
    uint8_t pantry[3];       /* food_t, F_NONE = empty */
    uint8_t wish, wish_idx, name_idx;
    uint8_t plant;           /* 0 none, 1 planted, 2 sprout, 3 ripe */
    uint32_t plant_at;       /* clock when planted */
    uint8_t dust, hat, flags, volume_mode;
    uint8_t votes[3];        /* form voted for in each of the last three counted naps */
    uint8_t naps_since_form, passed_over, kevin, alpha_plays;
    uint16_t foods_found;    /* bit per food_t */
    uint8_t forms_met, hats_met;
    uint32_t once;           /* once-ever events seen (bits) */
    uint32_t boops, burps, strokes, meals;
    uint16_t decks[L_HOT_END_];
    /* added in v5 (from the padding, which older saves left at zero, so they load unchanged) */
    uint16_t hoard;          /* trinkets found (bit per trinket_t) */
    uint8_t notes;           /* bottle notes read */
    uint8_t complaint;       /* the running complaint: how far it has got */
    uint8_t complaint_nap;   /* the nap it last moved on (once a nap) */
    uint8_t visits;          /* visitors met (bit per visitor_t) */
    uint8_t laws;            /* Jar Laws decreed */
    uint8_t kevins;          /* times you found Kevin hiding */
    uint8_t milestones;      /* lifetime counts announced (bits) */
    /* added in v6 (from the padding, zero in older saves) */
    uint8_t visits_ex;       /* v6 visitors met (bits 0..4 for VIS_DUCK..VIS_SPIDER) */
    uint8_t tricks_done;     /* v6 funny interactions discovered */
    /* added in v2.0 (from the padding, zero in older saves -> backwards compatible!) */
    uint8_t evo_xp;          /* actions earned toward next stage */
    uint8_t path_pts[4];     /* 0=FEED(Chef Chonk), 1=PLAY(Star Champ), 2=TALK(Sweetie), 3=CARE(Sir Chomps) */
    uint8_t pad[256 - 98 - 2 * L_HOT_END_];   /* 98 = every other field, CRC included */
    uint32_t crc;
} pet_save_t;
_Static_assert(sizeof(pet_save_t) == 256, "save record must be 256 bytes");

#define FLAG_FIRST_DONE 0x01   /* the scripted first session has run */
#define FLAG_LIGHTS_OFF 0x02
#define FLAG_ASLEEP     0x04   /* saved while asleep: restore silently */
#define FLAG_TUCKED     0x08   /* last sleep was a tuck-in */
#define FLAG_VOICE_BTN  0x10   /* 0 = AUTO passive always-on voice (default), 1 = manual BOOT button only */

/* once-ever bits */
#define ONCE_ALPHA_Z   0x01
#define ONCE_SPAGHETTI 0x02
#define ONCE_FIRST_HAT 0x04
#define ONCE_GROWN     0x08
#define ONCE_TEEN      0x10
#define ONCE_KID       0x20
#define ONCE_RIM_SELF  0x40

/* extras.c: visitors, the hoard, antics (v5 + v6) */
typedef enum { VIS_NONE, VIS_SNAIL, VIS_MOTH, VIS_CLOUD, VIS_BUBBLES, VIS_BOTTLE, VIS_BALL, VIS_BUG, VIS_SAUCER,
               VIS_DUCK, VIS_GHOST, VIS_FIREFLY, VIS_PLANE, VIS_SPIDER, VIS_COUNT } visitor_t;
typedef enum { T_BUTTON, T_MARBLE, T_KEY, T_COIN, T_PEBBLE, T_THIMBLE, T_CAP, T_SPOON, T_DIE, T_STAR_ROCK, T_BELL,
               T_BOOT, T_COUNT } trinket_t;

/* Things counted since the last nap: votes and dreams. */
typedef struct {
    uint16_t strokes, helpings, windups, laughed, timeouts, praise, boops, burps, shakes, tickles, meals, flicks,
        spins, games;
    uint8_t answered;        /* asks answered (for the ring) */
} session_t;

typedef struct {
    float x, y, vx, vy;          /* centre, relative to the jar centre */
    float R, R_target;
    float sq, sq_v;              /* squash (+ flattened along the squash axis) */
    float sq_nx, sq_ny;          /* squash axis (unit) */
    float th, th_v;              /* face angle (rad, clockwise) */
    float gaze_x, gaze_y, gx_t, gy_t, gaze_at;
    float eye_open, blink_at;
    float hop;                   /* hop animation phase (s left) */
    mood_t mood;
    float mood_until;
    face_t face;
    mouthmode_t mouth;
    float mouth_until, mouth_open;
    bool custom_face;            /* features re-attached by the player */
    float face_off[3][2];        /* custom positions of eye L, eye R, mouth (unrotated, fraction of R) */
    float custom_until;
    float splat, splat_nx, splat_ny;
    float shiver;                /* vibration amplitude */
    float swell;                 /* soda 0..1 */
    float zoom;                  /* zoomies seconds left */
    float laugh;                 /* laughing fit seconds left */
    int hiccups;
    float hic_at;
    float freeze;                /* ice cream seconds */
    float fire;                  /* chili: seconds left until he runs laps; >0 = hot */
    float cool;                  /* cooling progress 0..1 */
    float candy;                 /* candy seconds */
    float pucker;                /* lemon seconds */
    float uhoh;                  /* seconds left of the uh-oh face */
    float queasy;                /* tummy ache */
    float gum;                   /* bubble size 0..1 */
    float floaty;                /* floating on a bubble: seconds */
    float wobble;                /* wobbly stance for Wobbler */
    bool on_head;
    float head_t;                /* time spent upside down */
    bool hidden;                 /* over the rim, out of sight */
    float clamp;                 /* holding the rim with eyes shut (dull response) */
    float bitten;                /* hanging on a finger */
    float lean;                  /* leaning toward a finger */
    float lean_x, lean_y;
    float stretch;               /* stretched by a finger */
    float stretch_x, stretch_y;
    float pinball;               /* seconds of bouncy flight after a flick */
    float glass;                 /* face pressed to the glass: seconds */
    float glass_nx, glass_ny;
    float yawn;                  /* yawn animation */
    float dance;                 /* dancing */
    float invisible;             /* Gremlin / hide-and-seek: 0..1 */
    float look_x, look_y, look_t;/* look at a point */
    float dizzy;                 /* 0..1 after a shake */
    float bow;                   /* fell flat on his face */
    float transform;             /* transformation sparkle */
    float melt;                  /* stroked into a puddle: seconds left */
    float wet;                   /* rained on: seconds left */
} chomp_t;

typedef struct {
    float at;
    void (*fn)(int arg);
    int arg;
} cue_t;

typedef struct {
    pet_save_t s;                /* saved part */
    session_t ses;
    chomp_t c;
    prop_t p[MAXP];
    cue_t cue[MAXCUE];
    game_motion_t m;
    float t, dt;                 /* seconds since boot, this frame */

    presence_t pr;
    float handled_at;            /* last time handled */
    float pr_since;
    float asleep_since, sleep_dim_until;
    bool sleep_counts, sleep_began_empty, sleep_tucked;
    float next_peek;             /* seconds of sleep until the next peek */
    int peeks;
    float peek_until;
    float clock_skip;            /* seconds added by EV_SKIP */
    uint32_t clock_base;
    float awake_acc, play_acc, save_acc;

    /* asks */
    ask_t ask;
    int ask_step;
    float ask_at;
    float ask_cooldown;

    /* input state */
    struct {
        bool down;
        float x, y, x0, y0, t0, last_t;
        float vx, vy, path, still_t;
        int target;               /* TGT_* */
        int prop;                 /* index of a held prop */
        int rev, dirx, diry;
        float rev_t, stroke_acc;
        bool held, moved, panel_swipe, wiping;
        float last_tap_t, last_tap_x, last_tap_y;
        int tap_count;
        float tap_ladder_t;
        int ladder;
    } touch;
    float last_input;
    bool listening, listen_passive;
    float listen_t;
    int listen_shakes;
    bool cable;

    /* light, sound */
    bool lights_off;
    float lights_off_t;
    int volume_mode;

    /* panel */
    panel_t panel;
    float panel_until;
    int panel_sel;
    int help_page;              /* PANEL_HELP: the page showing */

    /* ring */
    float ring_until;            /* show the growth ring */
    int windup_segs;
    float pict_until;            /* ask pictogram */
    int pict;

    /* pranks */
    int prank;
    float prank_until;           /* waiting for laugh / time-out */
    float timeout_until;         /* grumbling in the dark */
    int pickups;

    /* the hat on trial */
    bool trial;
    int trial_form;
    float trial_until;
    bool dust_trial;

    /* do not press */
    bool dnp;
    int dnp_count;
    float dnp_until;

    /* food */
    int refusals;
    float last_burp;
    int burp_letter;
    bool parrot_pending;

    /* mess */
    float next_uhoh_play;        /* playing seconds until the next uh-oh */
    float mess_since;
    bool kevin_blame;

    /* first session */
    int hatch_hits;
    float egg_wobble;
    int script;                  /* first-session step */
    float script_t;
    char egg_caption[16];
    int egg_caption_n;

    /* party */
    bool party;
    pet_save_t party_backup;

    /* mini-game */
    minigame_t game;
    float game_t, game_until;
    int game_round, game_score, game_miss, game_verb, game_state;
    float game_window, game_a, game_b;
    bool game_ok;

    /* shake-related memory */
    bool shook_asleep;
    int shake_count;

    /* wake beats */
    int wake_beat;
    float wake_t;
    bool wake_counted;

    /* misc */
    float flat_since, upright_since;
    bool was_flat;
    float face_down_t;
    float last_line_t;
    float kevin_x, kevin_y;
    int kevin_mode;              /* 0 about, 1 on his head, 2 missing, 3 two of him, 4 on the rim, 5 hiding, 6 beamed up */
    float teen_at;
    float sky_said;
    float last_speech;
    bool oracle;
    float praise_until;
    char hint[40];
    float hint_until;
    bool thinking;
    float think_until;
    float name_until;            /* "no" now corrects the wrong name */
    int pending_food;            /* food prop being served (-1 none) */
    float pancake_air;           /* pancake in the air */
    float mouth_open_until;      /* tickled open for broccoli */
    float teen_back;             /* moving-out bit: seconds until he comes back */
    float popcorn_until;
    float flat_up_t;             /* time lying flat on his back */
    bool on_back;
    float shh_t;                 /* quiet time for the "Shh" wish */
    float cable_check;
    float listen_level;
    float last_handled_kind;
    int dream_n;
    const char *dream_noun;
    bool first_nap;
    bool sleep_first;            /* this sleep is the scripted first nap */
    uint8_t early_wakes;         /* wake attempts inside the first minute of this nap */
    float supper_said;
    float uhoh_ang;              /* where the uh-oh began (angle in the jar) */
    bool uhoh_from_rim;

    /* extras.c (v5) */
    struct {
        uint8_t kind, state;     /* visitor_t; what it is doing */
        float t, st;             /* seconds since it came; since this state began */
        float x, y, vx, vy, a;   /* where it is (relative to the jar centre) */
        float next;              /* awake seconds until the next visitor */
        int took;                /* the saucer: what it beamed up (0 none, 1 Kevin, 2 a crumb) */
        float back_at;           /* the saucer brings Kevin back at this time */
        bool talked;
    } vis;
    float antic_next;            /* the next antic, at the earliest */
    int antic_deck;              /* antics used (bits) */
    uint8_t kevin_hat;           /* Kevin came back from the saucer in a hat */
    float kevin_hop;             /* Kevin hops until then (tapped, watched) */
    float kevin_hide_until;      /* Kevin hiding: he gives up and comes out then */
    float bonk_t;                /* flying at the lid after six boops: seconds left */
    float ball_talk;             /* the ball: next time he may say something about it */
    int peekaboo;                /* peekaboos in a row */
    float peekaboo_t;
    int combo;                   /* boops in a row */
    float combo_t;
    int stroke_run;              /* strokes in a row */
    float stroke_run_t;
    float note_until;            /* a bottle note held up */
    bool note_blank;             /* ... and it is Kevin's: blank */
    bool stalked;                /* this drag on the glass already ended in a pounce */
    int book_page;
    /* v6: broccoli fix, clues, 20+ funny interactions */
    float broc_cool;             /* cooldown between broccoli refusal speeches */
    int broc_refusals;           /* refusals on current broccoli */
    float swirl_ang, swirl_prev; /* circle-rub angle around Chomp */
    bool swirl_has_prev;
    int drum_taps;
    float drum_t;
    int knock_run;
    float knock_run_t;
    int pinball_hits;
    int straw_tugs;
    float straw_t;
    float sip_t;                 /* active slurping/drinking animation timer while charging */
    float next_sip;              /* next autonomous straw slurp while charging */
    float startle_until, startle_cool;
    float cliff_t, cliff_cool;
    bool cliff_on;
    int bottom_taps;
    float bottom_tap_t;
    bool peeked_lid;
    int antic_wait;              /* 0 none, 1 magic, 2 faint, 3 highfive */
    float antic_wait_until;
    int duck_taps;
    float glow_t;                /* firefly eaten: glowing sparkles */
    int tip_idx;
    /* v2.0 Tamagotchi evolution & streamlined UX */
    float evo_cool[4];           /* short per-path anti-spam cooldown (s) */
    float evo_flash_t;           /* evolution sparkle celebration timer */
    float age_quip_at;           /* next autonomous old-age / senile moment */
    bool  reset_confirm;         /* SETUP tab: tap NEW EGG twice to confirm */
    bool  nap_credit_done;       /* current nap already awarded CARE evo credit */
} game_t;

extern game_t G;

/* game.c helpers used by games.c and draw.c */
float frand(void);
int irand(int n);
bool say(const char *text);
bool say_line(line_t set);
bool say_hot(line_t set);
void cue(float delay, void (*fn)(int), int arg);
void set_mood(mood_t m, float secs);
void set_mouth(mouthmode_t m, float secs);
int prop_add(ptype_t type, int sub, float x, float y, float vx, float vy, uint8_t flags, float life);
void prop_kill(int i);
void give_prize(food_t f);
void touched_need(int which, float amount);
void handled(void);
bool awake(void);
float clock_now(void);
const char *food_name(food_t f);
bool chomp_hit(float x, float y, float extra);
void chomp_hop(float strength);
void spawn_crumbs(int n, float x, float y);
uint8_t body_colour(void);
float stage_radius(void);
hat_t form_hat_of(int form);
int   evo_need_for_stage(stage_t st);
int   evo_leading_path(void);
int   evo_form_for_path(int path);
const char *evo_form_name(int form);
void  award_evo(int path, int pts, bool bypass_cool);
bool captions_top(void);
void draw_food(const band_t *B, int f, int x, int y, int s);

/* game.c, for extras.c */
void face_pop(void);             /* his eyes and mouth pop off */
void hiccups_start(int n);
void mouth_xy(float *x, float *y);
int props_of(ptype_t t);
void say_after(float delay, line_t set);
float dist2d(float ax, float ay, float bx, float by);
void show_hint(const char *text, float secs);

/* extras.c */
void extras_init(void);
void extras_tick(float dt);
bool extras_touch_down(float x, float y);   /* a tap on a visitor: true if it took it */
bool extras_event(const game_ev_t *e);      /* blow, jiggle, shake on a visitor: true if it took it */
bool extras_lights(bool off);               /* the big light switched: true if that was peekaboo */
bool extras_boop(void);                     /* a BOOT boop: true if it took it */
void extras_stalk(float x, float y, float speed, float path);   /* a slow drag on the glass */
void extras_milestones(void);               /* lifetime counts worth announcing */
void extras_stroke(void);
void extras_nap(void);                      /* he fell asleep */
void extras_visit(int kind);                /* bring a visitor now (console, simulator) */
void extras_antic(int which);               /* do an antic now (console, simulator); -1 any */
void extras_gift(int trinket);              /* a trinket drops into the jar */
void extras_draw_back(const band_t *B);     /* behind him */
void extras_draw_front(const band_t *B);    /* in front of him */
void draw_trinket(const band_t *B, int t, int x, int y);
const char *trinket_name(int t);
int hoard_count(void);
int visitors_seen_count(void);
bool extras_antic_react(int kind, float x, float y);   /* 0 tap chomp/boot, 1 stroke, 2 tap glass, 3 blow */
void wish_clue(bool speak);                 /* hint + optional spoken clue for the active wish */
bool wish_bubble_pos(float *bx, float *by); /* wish bubble centre in jar coordinates */
bool kevin_xy(float *x, float *y);           /* where Kevin is (jar coordinates); false if he is not to be seen */

/* games.c */
void minigame_start(minigame_t g);
void minigame_stop(bool won);
bool minigame_event(const game_ev_t *e);
void minigame_tick(float dt);
void minigame_draw(const band_t *B);
const char *minigame_name(minigame_t g);
bool minigame_unlocked(minigame_t g);
