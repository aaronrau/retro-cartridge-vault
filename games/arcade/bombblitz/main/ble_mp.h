// ESP32-S3 NimBLE dual-role transport for Bomb Blitz 2P Watch-to-Watch Multiplayer.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "plat.h"

esp_err_t       ble_mp_init(void);
void            ble_mp_auto(void);
void            ble_mp_start(bool host);
void            ble_mp_stop(void);
plat_mp_state_t ble_mp_state(void);
bool            ble_mp_is_host(void);
int             ble_mp_rssi(void);
bool            ble_mp_send(const void *data, size_t len);
size_t          ble_mp_recv(void *buf, size_t max_len);
