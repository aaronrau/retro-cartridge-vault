// Isekai Hero! ESP32-S3 platform bindings.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
#include "ble_mp.h"
#include "cartlib.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "store.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

int64_t  plat_now_us(void) { return esp_timer_get_time(); }
uint32_t plat_rand(void)   { return esp_random(); }

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    ESP_LOGI("isekai", "%s", b);
}

void   plat_sfx(sfx_t s)               { audio_sfx(s); }
void   plat_bgm(bgm_t b)               { audio_bgm(b); }
void   plat_set_volume(int mode)       { audio_set_mode(mode); }
bool   plat_save(const void *r, size_t n) { return store_save(r, n); }
size_t plat_load(void *r, size_t n)    { return store_load(r, n); }
void   plat_lock(void)                 { portENTER_CRITICAL(&s_lock); }
void   plat_unlock(void)               { portEXIT_CRITICAL(&s_lock); }
void   plat_open_library(void)         { cartlib_return_to_library(); }
void   plat_power_off(void)            { cartlib_power_off(); }

void            plat_mp_auto(void)                      { ble_mp_auto(); }
void            plat_mp_start(bool host)                { ble_mp_start(host); }
void            plat_mp_stop(void)                      { ble_mp_stop(); }
plat_mp_state_t plat_mp_state(void)                     { return ble_mp_state(); }
bool            plat_mp_is_host(void)                   { return ble_mp_is_host(); }
int             plat_mp_rssi(void)                      { return ble_mp_rssi(); }
bool            plat_mp_send(const void *d, size_t len) { return ble_mp_send(d, len); }
size_t          plat_mp_recv(void *d, size_t max_len)   { return ble_mp_recv(d, max_len); }
