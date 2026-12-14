// Platform contract for NOVA WING (ESP32-S3 plat_esp.c + PC host plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_LASER = 0,
    SFX_HYPER,
    SFX_CHARGE,
    SFX_TORPEDO,
    SFX_ROLL,
    SFX_BOOST,
    SFX_BOMB,
    SFX_HIT,
    SFX_EXPLODE,
    SFX_RING,
    SFX_POWERUP,
    SFX_ALARM,
    SFX_BOSS_DOWN,
    SFX_TAP,
    SFX_COUNT
} sfx_t;

void     plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t plat_rand(void);
void     plat_sfx(sfx_t s);
void     plat_say(const char *text);
void     plat_hush(void);
void     plat_set_volume_mode(int mode);
void     plat_lock(void);
void     plat_unlock(void);
bool     plat_save(const void *rec, size_t n);
size_t   plat_load(void *rec, size_t n);
void     plat_wipe_save(void);
void     plat_open_library(void);
void     plat_power_off(void);
