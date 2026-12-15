// Chomp the pet: the game layer. It owns the world (Chomp in his jar, props), the pet's needs,
// presence, growth and saving, and draws the scene. Inputs arrive as events; motion also as a
// continuous state. Portable: the same code runs on the board and in the PC simulator.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

typedef enum {
    EV_NONE,
    /* touch, in logical pixels (0..154) */
    EV_TOUCH_DOWN, EV_TOUCH_MOVE, EV_TOUCH_UP,
    /* buttons */
    EV_BOOT_TAP,        /* pressed and let go within 155 ms (never reaches the recognizer) */
    EV_LISTEN_START,    /* listening started (a = 1 passive VAD, 0 = manual BOOT hold) */
    EV_LISTEN_END,      /* finished recording; a = 1 if speech energy was heard */
    EV_SPEECH,          /* a = intent index (-1 = not understood), b = utterance ms; x = peak dBFS */
    EV_PWR_TAP, EV_PWR_HOLD,
    /* motion gestures (motion.c) */
    EV_HANDLED,         /* tilted past 25 degrees for a second, or other deliberate handling */
    EV_JIGGLE,          /* in the hand, three quick reversals */
    EV_SHAKE_START,
    EV_SHAKE_END,       /* a = 1 shake, 2 too hard; b = shakes counted */
    EV_DROP,            /* free fall */
    EV_ROCK,            /* a = sways so far */
    EV_FLIP,            /* turned over and back */
    EV_SPIN,            /* a = half turns so far while flat */
    EV_SPIN_END,        /* a = half turns in total */
    EV_BLOW,            /* sustained loud sound with nobody holding the button */
    EV_CABLE,           /* a = 1 plugged in, 0 unplugged */
    /* testing */
    EV_SET,             /* a = field, b = value */
    EV_SKIP,            /* fast-forward a seconds of the pet's clock */
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float x, y;
} game_ev_t;

/** Continuous motion state, screen axes: x right, y down, z out of the screen toward you. */
typedef struct {
    float gx, gy, gz;   /* gravity direction (unit vector, from the accelerometer) */
    float lx, ly;       /* linear acceleration in the screen plane (g) */
    float wz;           /* rotation rate about the screen normal (deg/s) */
    float shake;        /* RMS of motion (g) */
    bool valid;
} game_motion_t;

/* EV_SET fields (console "pet set ...") */
enum { SET_TUMMY, SET_FUN, SET_ZIP, SET_STAGE, SET_NAPS, SET_PIPS, SET_BOND, SET_MESS, SET_FOOD, SET_RESET,
       SET_FORM, SET_WISH, SET_DUST, SET_PLANT, SET_GAME, SET_PRANK, SET_SAVE, SET_VISIT, SET_ANTIC, SET_TRINKET,
       SET_COUNT_ };

void game_init(void);
/** Queue an event (thread-safe on the device). */
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
/** Advance the world by dt seconds; t = monotonic seconds. Drains the event queue. */
void game_tick(float t, float dt, const game_motion_t *m);
/** Draw one band of the scene. */
void game_draw(const band_t *B);
/** Frame period the game wants (ms): fast while awake, slow while asleep. */
int game_frame_ms(void);
/** Brightness the game wants (0..255). */
uint8_t game_brightness(void);
/** False while the pet is paused (the recognizer then ignores the button). */
bool game_wants_listen(void);
/** True when passive always-on VAD listening should actively listen for commands. */
bool game_wants_passive(void);
/** One-line status for the console. */
void game_status(char *buf, int n);
/** Intent names -> indices, from the dialog script. Returns -1 if unknown. */
void game_set_intent_lookup(int (*lookup)(const char *name));
/** A recognised utterance: the dialog engine's choice of intent and its reply (the game may use
 *  the reply or replace it). intent -1 = not understood. ms = utterance length, peak in dBFS. */
void game_speech(int intent, float prob, const char *heard, const char *reply, int ms, float peak_db);
/** Captions (thread-safe): line 0 = what Chomp heard, line 1 = what Chomp says. */
void captions_set(int line, const char *text);
