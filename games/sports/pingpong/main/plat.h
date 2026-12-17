// Platform contract for RETRO PING PONG (ESP32-S3 plat_esp.c + PC host plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_PING = 0,   /* P1 paddle hit (high iconic retro square) */
    SFX_PONG,       /* P2 / CPU paddle hit (classic lower pitch) */
    SFX_WALL,       /* Side rail bounce */
    SFX_SPIN,       /* Curve/spin strike shimmer */
    SFX_SMASH,      /* Blazing Fireball Power Smash! */
    SFX_SCORE,      /* Point scored chime */
    SFX_LOSE_PT,    /* Opponent scored drop */
    SFX_SERVE,      /* Serve launch beep */
    SFX_WIN,        /* Match victory retro fanfare */
    SFX_LOSE,       /* Match defeat descending jingle */
    SFX_LINK,       /* BLE 2P watch linked chime */
    SFX_TAP,        /* UI click */
    SFX_COUNT
} sfx_t;

typedef enum {
    PLAT_MP_OFF = 0,
    PLAT_MP_ADVERTISING,
    PLAT_MP_SCANNING,
    PLAT_MP_CONNECTING,
    PLAT_MP_CONNECTED,
} plat_mp_state_t;

void            plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t        plat_rand(void);
void            plat_sfx(sfx_t s);
void            plat_set_volume_mode(int mode);
void            plat_lock(void);
void            plat_unlock(void);
bool            plat_save(const void *rec, size_t n);
size_t          plat_load(void *rec, size_t n);
void            plat_wipe_save(void);
void            plat_open_library(void);
void            plat_power_off(void);

/* Wireless 2P BLE multiplayer hooks */
void            plat_mp_start(int role); /* 0 = auto, 1 = host, 2 = join */
void            plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool            plat_mp_is_host(void);
int             plat_mp_rssi(void);
bool            plat_mp_send(const void *data, size_t len);
size_t          plat_mp_recv(void *buf, size_t max_len);
