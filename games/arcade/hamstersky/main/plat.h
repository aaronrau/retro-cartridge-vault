// Platform contract for HAMSTER SKIES (ESP32-S3 plat_esp.c + PC host plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_SEED = 0,   /* Sunflower seed / feather dart shot */
    SFX_POOF_BIG,   /* Jumbo Bird / Acorn split poof + squawk */
    SFX_POOF_SM,    /* Tiny Chick pop */
    SFX_DASH,       /* Hyperspace barrel-roll zip */
    SFX_SHIELD,     /* Hamster-ball shield bounce */
    SFX_HIT,        /* Player hit / KO */
    SFX_POWERUP,    /* Spread / Turbo / Shield pickup */
    SFX_OWL_SIREN,  /* Golden Owl UFO warble */
    SFX_OWL_DOWN,   /* Golden Owl boss defeated! */
    SFX_WAVE,       /* Wave cleared fanfare */
    SFX_REVIVE,     /* 2P buddy revived! */
    SFX_LINK,       /* 2P BLE linked chime */
    SFX_GAMEOVER,   /* Game over retro descent */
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

void            plat_mp_start(int role);
void            plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool            plat_mp_is_host(void);
int             plat_mp_rssi(void);
bool            plat_mp_send(const void *data, size_t len);
size_t          plat_mp_recv(void *buf, size_t max_len);
