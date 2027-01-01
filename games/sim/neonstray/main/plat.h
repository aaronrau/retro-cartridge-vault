// NEON STRAY — Portable platform bindings (ESP32-S3 hardware + PC host simulator).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_MEOW_RUSTY = 0,
    SFX_MEOW_MOCHI,
    SFX_MEOW_SHADOW,
    SFX_MEOW_BLUE,
    SFX_MEOW_CREAM,
    SFX_CHIRP,
    SFX_PURR,
    SFX_PAW,
    SFX_JUMP,
    SFX_LAND,
    SFX_SCRATCH,
    SFX_CLATTER,
    SFX_HEART,
    SFX_CMD_OK,
    SFX_TAP,
    SFX_COUNT
} sfx_t;

void   plat_lock(void);
void   plat_unlock(void);
void   plat_sfx(sfx_t id);
void   plat_set_sound(bool on);
bool   plat_audio_busy(void);
float  plat_mic_level(void);
bool   plat_voice_ready(void);
bool   plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);
void   plat_return_to_library(void);
void   plat_power_off(void);
