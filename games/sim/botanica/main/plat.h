// BOTANICA 3D — Platform abstraction shared between ESP32-S3 hardware and PC host simulator.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_WATER = 0,
    SFX_MIST,
    SFX_SUN,
    SFX_FEED,
    SFX_PRUNE,
    SFX_STAGE_UP,
    SFX_TAP,
    SFX_COUNT
} sfx_t;

void   plat_sfx(sfx_t s);
void   plat_set_sound_mode(int mode); /* 0 = off, 1 = soft, 2 = full */
bool   plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);
void   plat_return_to_library(void);
void   plat_power_off(void);
