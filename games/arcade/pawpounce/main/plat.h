#pragma once
// PAW POUNCE — Portable platform interface (ESP32-S3 firmware & PC host simulator).
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_SQUEAK_HIT = 0, /* playful double mouse squeak when swatted! */
    SFX_PEEK,           /* soft tiny chirp + rustle when mouse peeks back in */
    SFX_SPOOK,          /* quick startled squeak on a near-miss dodge */
    SFX_SCURRY,         /* subtle delicate patter tick while scurrying */
    SFX_CALL,           /* triple mouse chirp when human taps BOOT to call cat */
    SFX_TAP,            /* soft gentle tap feedback */
    SFX_COUNT,
} sfx_t;

uint32_t plat_rand(void);
void     plat_log(const char *fmt, ...);
void     plat_lock(void);
void     plat_unlock(void);

void     plat_sfx(sfx_t s);
void     plat_set_sound_mode(int mode); /* 0=mute, 1=quiet, 2=on */

bool     plat_save(const void *rec, size_t n);
size_t   plat_load(void *rec, size_t n);
void     plat_wipe_save(void);

void     plat_open_library(void);
void     plat_power_off(void);
