// Platform abstraction shared by ESP32-S3 firmware and PC host simulator.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_CHIME = 0,      /* Crystalline PBR orb resonance / score chime */
    SFX_RING,           /* Alpine flight ring pass / boost */
    SFX_LASER,          /* Orbital Earth meteor intercept pulse */
    SFX_BURST,          /* Prism Sanctum harmonic supernova chord */
    SFX_SWITCH,         /* Sleek scene transition swoosh */
    SFX_TAP,            /* Subtle glass UI tap */
    SFX_COUNT
} sfx_t;

void  *plat_alloc_psram(size_t bytes);
void  *plat_alloc_sram(size_t bytes);  /* Fast internal SRAM for hot LUTs/textures (falls back to PSRAM) */
void   plat_parallel_run(void (*fn)(int half, void *ctx), void *ctx); /* Dual-core Core0+Core1 fork/join */
void   plat_sfx(sfx_t id);
void   plat_audio_mode(int mode);      /* 0=mute, 1=on */
bool   plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);
void   plat_return_to_library(void);
void   plat_power_off(void);
