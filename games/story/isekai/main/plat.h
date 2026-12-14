// Platform abstraction for Isekai Hero! (ESP32-S3 & PC host simulator).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_NONE = 0,
    SFX_UI_CLICK,
    SFX_UI_BACK,
    SFX_FLASH_CUE,    /* Dragon's Lair sparkle cue chime! */
    SFX_WHOOSH,       /* Hero dodge / leap */
    SFX_CLANG,        /* Legendary Skillet CLANG parry! */
    SFX_SUCCESS,      /* Anime sparkle victory chime */
    SFX_NANI,         /* Dramatic record-scratch shock! */
    SFX_BONK,         /* Cartoon slapstick bonk/fail! */
    SFX_BOING,        /* Bouncy slime/cow comedy gag */
    SFX_HONK,         /* Ramen Kei-Truck horn! */
    SFX_SNEEZE,       /* Dragon sneeze laser beam! */
    SFX_FANFARE,      /* Episode clear / True Ending */
} sfx_t;

typedef enum {
    BGM_NONE = 0,
    BGM_OPENING,      /* Upbeat J-Pop anime opening theme! */
    BGM_COMEDY,       /* Bouncy slapstick isekai adventure theme */
    BGM_BOSS,         /* Overly dramatic Demon Castle synth-rock! */
    BGM_ENDING,       /* Warm sunset anime ending credits theme */
} bgm_t;

typedef enum {
    PLAT_MP_OFF = 0,
    PLAT_MP_AUTO,
    PLAT_MP_HOSTING,
    PLAT_MP_SCANNING,
    PLAT_MP_CONNECTING,
    PLAT_MP_LINKED,
} plat_mp_state_t;

int64_t  plat_now_us(void);
uint32_t plat_rand(void);
void     plat_log(const char *fmt, ...);
void     plat_sfx(sfx_t s);
void     plat_bgm(bgm_t b);
void     plat_set_volume(int mode);
bool     plat_save(const void *rec, size_t n);
size_t   plat_load(void *rec, size_t n);
void     plat_lock(void);
void     plat_unlock(void);
void     plat_open_library(void);
void     plat_power_off(void);

/* Bluetooth LE 2-Player Co-Op Comedy */
void            plat_mp_auto(void);
void            plat_mp_start(bool host);
void            plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool            plat_mp_is_host(void);
int             plat_mp_rssi(void);
bool            plat_mp_send(const void *data, size_t len);
size_t          plat_mp_recv(void *data, size_t max_len);
