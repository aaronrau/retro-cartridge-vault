// Platform abstraction shared by ESP32-S3 firmware and PC host simulator.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_TICK = 0,       /* Crisp Swiss lever escapement tick */
    SFX_TOCK,           /* Complementary escapement tock */
    SFX_RATCHET,        /* Crown winding / watchmaker setting ratchet click */
    SFX_CHIME,          /* Caseback flip / golden horological chime */
    SFX_TAP,            /* Subtle glass UI tap */
    SFX_COUNT
} sfx_t;

void   *plat_alloc_psram(size_t bytes);
void   *plat_alloc_sram(size_t bytes);
void    plat_parallel_run(void (*fn)(int half, void *ctx), void *ctx);
void    plat_sfx(sfx_t id);
void    plat_audio_mode(int mode);      /* 0=mute, 1=soft, 2=loud */
bool    plat_save(const void *rec, size_t n);
size_t  plat_load(void *rec, size_t n);
int64_t plat_wall_epoch_us(void);       /* Live system wall-clock UTC microseconds (or 0 if unset) */
void    plat_set_wall_epoch_us(int64_t utc_us);
bool    plat_wifi_time_synced(void);    /* True if SNTP atomic time synced on this boot */
void    plat_request_wifi_resync(void); /* Save & reboot cleanly to run atomic SNTP sync */
void    plat_return_to_library(void);
void    plat_power_off(void);
