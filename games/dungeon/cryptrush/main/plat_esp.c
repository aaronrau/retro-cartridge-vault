// Crypt Rush ESP32-S3 platform bindings (plat.h).
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
#include "ble_mp.h"
#include "cartlib.h"
#include "esp_log.h"
#include "store.h"

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    ESP_LOGI("cryptrush", "%s", b);
}

void plat_sfx(sfx_t s) { audio_sfx(s); }
void plat_bgm(bgm_t b) { audio_bgm(b); }
void plat_set_volume_mode(int mode) { audio_set_mode(mode); }

bool   plat_save_write(const void *data, size_t n) { return store_save(data, n); }
size_t plat_save_read(void *data, size_t n) { return store_load(data, n); }
void   plat_save_wipe(void) { store_wipe(); }

void plat_mp_start(int role)
{
    if (role == 3) ble_mp_auto();
    else ble_mp_start(role == 1);
}
void            plat_mp_stop(void) { ble_mp_stop(); }
plat_mp_state_t plat_mp_state(void) { return ble_mp_state(); }
bool            plat_mp_is_host(void) { return ble_mp_is_host(); }
int8_t          plat_mp_rssi(void) { return (int8_t)ble_mp_rssi(); }
bool            plat_mp_send(const void *data, size_t len) { return ble_mp_send(data, len); }
size_t          plat_mp_recv(void *out, size_t max_len) { return ble_mp_recv(out, max_len); }

void plat_return_to_library(void) { cartlib_return_to_library(); }
void plat_power_off(void) { cartlib_power_off(); }
