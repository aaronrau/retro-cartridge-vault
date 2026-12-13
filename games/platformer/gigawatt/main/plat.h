// Platform abstraction for GigaWatt (ESP32-S3 plat_esp.c + PC sim host/plat_host.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SFX_TAP = 0,
    SFX_JUMP,
    SFX_CLIMB,
    SFX_WATT,
    SFX_LETTER,
    SFX_BUMP,
    SFX_SMASH,
    SFX_STOMP,
    SFX_KICK,
    SFX_BARREL_LEAP,
    SFX_POWERUP,
    SFX_CRYO,
    SFX_CANNON,
    SFX_COIL,
    SFX_BREAKER,
    SFX_1UP,
    SFX_HURT,
    SFX_DIE,
    SFX_BEACON,
    SFX_WIN,
    SFX_REACTOR,
    SFX_POD,
    SFX_COUNT
} sfx_t;

int64_t plat_now_us(void);
uint32_t plat_rand(void);
void plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

void plat_sfx(sfx_t s);
void plat_set_volume_mode(int mode);

bool plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);

void plat_lock(void);
void plat_unlock(void);

typedef enum {
    PLAT_MP_OFF,
    PLAT_MP_HOSTING,
    PLAT_MP_SCANNING,
    PLAT_MP_AUTO,
    PLAT_MP_CONNECTING,
    PLAT_MP_CONNECTED,
} plat_mp_state_t;

void plat_mp_auto(void);
void plat_mp_start(bool host);
void plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool plat_mp_is_host(void);
int plat_mp_rssi(void);
bool plat_mp_send(const void *data, size_t len);
size_t plat_mp_recv(void *buf, size_t max_len);

void plat_open_library(void);
void plat_power_off(void);
