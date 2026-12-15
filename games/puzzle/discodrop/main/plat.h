// Platform contract for DISCO DROP (ESP32-S3 plat_esp.c + PC host plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_MOVE = 0,
    SFX_ROTATE,
    SFX_LOCK,
    SFX_DROP,
    SFX_BEAT_DROP,
    SFX_CLEAR1,
    SFX_CLEAR2,
    SFX_CLEAR3,
    SFX_TETRIS,
    SFX_FEVER,
    SFX_LEVEL,
    SFX_GAMEOVER,
    SFX_TAP,
    SFX_COUNT
} sfx_t;

void     plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t plat_rand(void);
void     plat_sfx(sfx_t s);
void     plat_set_volume_mode(int mode);
void     plat_lock(void);
void     plat_unlock(void);
bool     plat_save(const void *rec, size_t n);
size_t   plat_load(void *rec, size_t n);
void     plat_wipe_save(void);
void     plat_open_library(void);
void     plat_power_off(void);
