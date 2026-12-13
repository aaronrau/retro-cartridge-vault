// Crypt Rush platform hooks (implemented by plat_esp.c on ESP32-S3 and plat_host.c on PC).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "game.h"

typedef enum {
    PLAT_MP_OFF = 0,
    PLAT_MP_ADVERTISING,
    PLAT_MP_SCANNING,
    PLAT_MP_CONNECTING,
    PLAT_MP_CONNECTED,
} plat_mp_state_t;

void plat_log(const char *fmt, ...);
void plat_sfx(sfx_t s);
void plat_bgm(bgm_t b);
void plat_set_volume_mode(int mode); /* 0=OFF, 1=MED, 2=LOUD */

bool   plat_save_write(const void *data, size_t n);
size_t plat_save_read(void *data, size_t n);
void   plat_save_wipe(void);

void            plat_mp_start(int role); /* 1=host, 2=join, 3=auto */
void            plat_mp_stop(void);
plat_mp_state_t plat_mp_state(void);
bool            plat_mp_is_host(void);
int8_t          plat_mp_rssi(void);
bool            plat_mp_send(const void *data, size_t len);
size_t          plat_mp_recv(void *out, size_t max_len);

void plat_return_to_library(void);
void plat_power_off(void);
