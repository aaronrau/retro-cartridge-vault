// Platform contract for BOMB BLITZ (ESP32-S3 plat_esp.c + PC host plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_PLANT = 0,  /* Bomb planted thump */
    SFX_BOOM,       /* Big cross explosion */
    SFX_CHAIN,      /* Secondary chain-reaction blast */
    SFX_CRUMBLE,    /* Soft brick shattered */
    SFX_POWERUP,    /* Power-up chime */
    SFX_KICK,       /* Bomb kicked sliding */
    SFX_SHIELD,     /* Shield absorbed blast */
    SFX_CURSE,      /* Skull curse warning */
    SFX_KO,         /* Bomber / monster knocked out */
    SFX_PORTAL,     /* Stage portal warp fanfare */
    SFX_HURRY,      /* Sudden Death hurry-up alarm */
    SFX_BLOCK_DROP, /* Sudden Death falling steel block thud */
    SFX_ROUND_WIN,  /* Round victory jingle */
    SFX_TROPHY,     /* Match champion fanfare */
    SFX_GAMEOVER,   /* Retro game over descent */
    SFX_LINK,       /* 2P BLE linked chime */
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

void            plat_mp_start(int role); /* 0=auto, 1=host, 2=join */
void            plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool            plat_mp_is_host(void);
int             plat_mp_rssi(void);
bool            plat_mp_send(const void *data, size_t len);
size_t          plat_mp_recv(void *buf, size_t max_len);
