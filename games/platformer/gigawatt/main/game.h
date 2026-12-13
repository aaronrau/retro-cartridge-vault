// GigaWatt public game-loop interface (portable C; shared by board screen.c and PC host/sim.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN, EV_TOUCH_MOVE, EV_TOUCH_UP,
    EV_BOOT_DOWN, EV_BOOT_UP,
    EV_PWR_TAP, EV_PWR_HOLD,
    EV_SET,
    EV_MP,
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float x, y;
} game_ev_t;

typedef struct {
    float gx, gy, gz;
    float wz;
    bool valid;
} game_motion_t;

/* EV_SET fields (console / sim "set ...") */
enum {
    SET_STAGE = 0,
    SET_CTRL,
    SET_SOUND,
    SET_HERO,
    SET_OUTFIT,
    SET_SECRET,
    SET_POWER,
    SET_MPMODE,
    SET_GOD,
    SET_POSX,
    SET_POSY,
    SET_COUNT_
};

/* EV_MP commands (console / sim "mp ...") */
enum {
    MP_CMD_OFF = 0,
    MP_CMD_HOST,
    MP_CMD_JOIN,
    MP_CMD_AUTO,
    MP_CMD_START,
    MP_CMD_MODE,
};

typedef enum {
    BGM_NONE = 0,
    BGM_RALLY,      /* Title & 1-1 Silicon Yard: upbeat executive keynote brass march */
    BGM_FAB,        /* 1-2 Sub-Grid Vault: tense industrial transformer backlog groove */
    BGM_ROCKET,     /* 1-3 Starbase Tower: soaring retro orbital synth arpeggio */
    BGM_OVERLOAD,   /* 1-4 Giga-Cluster Boss: frantic Donkey-Kong style grid meltdown beat */
    BGM_CLASH,      /* VS Grid Clash: hyper-energetic tycoon duel riff */
    BGM_REACTOR,    /* Nuclear Micro-Reactor Overdrive: blazing heroic arpeggio */
    BGM_HAMMER,     /* Donkey Kong-inspired Giga-Hammer barrel-smash stomp! */
    BGM_VICTORY,
} bgm_track_t;

typedef struct {
    uint8_t bgm;        /* bgm_track_t */
    bool hurry;
    bool paused;
} game_sound_t;

void game_init(void);
void game_post(const game_ev_t *e);
void game_post_simple(ev_type_t t, int a, int b);
void game_tick(float t, float dt, const game_motion_t *m);
void game_frame_begin(void);
void game_draw(const band_t *B);
int game_frame_ms(void);
uint8_t game_brightness(void);
void game_sound(game_sound_t *s);
void game_status(char *buf, int n);
