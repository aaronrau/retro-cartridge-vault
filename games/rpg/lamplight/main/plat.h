// What the game needs from the platform. The board implements it in plat_esp.c; the PC simulator
// in host/plat_host.c. The game itself (game.c, battle.c, world.c, data.c, art.c, draw.c, music.c,
// gfx.c) is portable C with no FreeRTOS or ESP-IDF calls.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One-shot sound effects (synthesised by the audio mixer). */
typedef enum {
    SFX_TICK, SFX_OK, SFX_BACK, SFX_BUMP, SFX_HIT, SFX_CRIT, SFX_MISS, SFX_HURT, SFX_FIRE, SFX_ICE, SFX_BOLT,
    SFX_HOLY, SFX_HEAL, SFX_DIE, SFX_LEVEL, SFX_CHEST, SFX_STAIRS, SFX_RUN, SFX_ENCOUNTER, SFX_BUY, SFX_LAMP,
    SFX_POISON, SFX_GUARD, SFX_COUNT
} sfx_t;

int64_t plat_now_us(void);
uint32_t plat_rand(void);
void plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/** Speak a line (queued). Returns false if the queue was full. */
bool plat_say(const char *text);
void plat_hush(void);
bool plat_talking(void);
void plat_sfx(sfx_t s);
/** 0 mute, 1 quiet, 2 loud. */
void plat_set_volume_mode(int mode);

/** Persist one record (<= 256 bytes); load returns bytes read or 0. */
bool plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);

/** A short critical section (spinlock on the device; nothing on the PC). */
void plat_lock(void);
void plat_unlock(void);

/* Bluetooth LE multiplayer transport (20-byte packets, non-blocking). */
typedef enum {
    PLAT_MP_OFF,
    PLAT_MP_HOSTING,      /* Peripheral advertising, waiting for P2 */
    PLAT_MP_SCANNING,     /* Central scanning for a Lamplight host */
    PLAT_MP_AUTO,         /* Auto-detect: advertising + scanning, MAC tie-break */
    PLAT_MP_CONNECTING,   /* Link up, finishing GATT discovery / subscribe */
    PLAT_MP_CONNECTED,    /* Ready to exchange packets */
} plat_mp_state_t;

void plat_mp_auto(void);
void plat_mp_start(bool host);
void plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool plat_mp_is_host(void);
int plat_mp_rssi(void);
bool plat_mp_send(const void *data, size_t len);
size_t plat_mp_recv(void *buf, size_t max_len);

void plat_open_library(void);
void plat_power_off(void);
