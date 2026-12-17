// HAMSTER SKIES platform glue on ESP32-S3: RNG, audio, NimBLE BLE 2P, NVS store, cartlib.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
#include "ble_mp.h"
#include "cartlib.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "store.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

uint32_t plat_rand(void) { return esp_random(); }

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    ESP_LOGI("hamstersky", "%s", b);
}

void plat_sfx(sfx_t s) { audio_sfx(s); }
void plat_set_volume_mode(int mode) { audio_set_mode(mode); }
bool plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n) { return store_load(rec, n); }
void plat_wipe_save(void) { (void)store_wipe(); }
void plat_lock(void) { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }
void plat_open_library(void) { cartlib_return_to_library(); }
void plat_power_off(void) { cartlib_power_off(); }

void plat_mp_start(int role)
{
    if (role == 0) ble_mp_auto();
    else ble_mp_start(role == 1);
}
void plat_mp_stop(void) { ble_mp_stop(); }
plat_mp_state_t plat_mp_state(void) { return ble_mp_state(); }
bool plat_mp_is_host(void) { return ble_mp_is_host(); }
int plat_mp_rssi(void) { return ble_mp_rssi(); }
bool plat_mp_send(const void *data, size_t len) { return ble_mp_send(data, len); }
size_t plat_mp_recv(void *buf, size_t max_len) { return ble_mp_recv(buf, max_len); }
