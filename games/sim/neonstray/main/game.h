// NEON STRAY — Stray-Inspired 3D Isometric Voice-Controlled Pixel Cat Sandbox (232x232 -> 464x464 AMOLED).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LW     232
#define LH     232
#define LC     116
#define VIEW_R 113
#define LWP    232
#define TILE   8

typedef struct {
    uint16_t *px;
    int       y0, y1;
} band_t;

typedef enum {
    VCMD_NONE = 0,
    VCMD_LEFT,        /* Move visually left in isometric alley */
    VCMD_RIGHT,       /* Move visually right in isometric alley */
    VCMD_UP,          /* Move visually up / forward */
    VCMD_DOWN,        /* Move visually down / back */
    VCMD_RUN,         /* Sprint / zoomie gait! */
    VCMD_WALK,        /* Relaxed walk / sneak */
    VCMD_STOP,        /* Stop & sit/stay */
    VCMD_COME,        /* Trot toward camera / player focus */
    VCMD_JUMP_UP,     /* Contextual 3D leap up onto nearest higher crate/AC/rooftop */
    VCMD_JUMP_DOWN,   /* Graceful 3D leap down to lower ledge/street */
    VCMD_MEOW,        /* Expressive meow (NPC cats turn heads & answer!) */
    VCMD_SLEEP,       /* Trot to nearest box/cushion or curl into purring loaf */
    VCMD_WAKE,        /* Big anterior cat stretch & wake up! */
    VCMD_SIT,         /* Sit neatly with wrapped tail */
    VCMD_GROOM,       /* Sit & wash face/ear with paw */
    VCMD_PLAY,        /* Stalk, butt-wiggle & pounce on friend or bat neon bottle off ledge! */
    VCMD_SCRATCH,     /* Trot to rug/post and scratch with claw sparks */
    VCMD_GREET,       /* Trot to nearest NPC cat for nose-boop & cheek-bunt nuzzle! */
    VCMD_EXPLORE,     /* Hand control back to autonomous curiosity & NPC socializing */
    VCMD_PRAISE,      /* "Good kitty!" -> happy chirp, hearts & high '?' tail! */
    VCMD_COUNT
} voice_cmd_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_VOICE_CMD,     /* a = voice_cmd_t, b = confidence 0..100 */
    EV_LISTEN_START,  /* mic VAD actively hearing speech */
    EV_LISTEN_END,
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} game_ev_t;

void     game_init(void);
void     game_post(const game_ev_t *e);
void     game_post_simple(ev_type_t type, int a, int b);
void     game_tick(float t, float dt);
void     game_frame_begin(void);
void     game_draw(const band_t *B);
int      game_frame_ms(void);
uint8_t  game_brightness(void);
bool     game_wants_voice(void);
const char *voice_cmd_label(voice_cmd_t cmd);
void     game_status(char *buf, int n);
