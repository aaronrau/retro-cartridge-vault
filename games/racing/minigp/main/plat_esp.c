// plat.h on the board: ESP-IDF clocks and randomness, the audio mixer, and the flash store.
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

int64_t plat_now_us(void) { return esp_timer_get_time(); }
uint32_t plat_rand(void) { return esp_random(); }

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    ESP_LOGI("game", "%s", b);
}

bool plat_say(const char *text) { return audio_say(text); }   /* game.c logs the line */

void plat_hush(void) { audio_hush(); }
bool plat_talking(void) { return audio_talking(); }
void plat_sfx(sfx_t s) { audio_sfx(s); }
void plat_set_volume_mode(int mode) { audio_set_mode(mode); }
bool plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n) { return store_load(rec, n); }
void plat_lock(void) { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }

void plat_mp_auto(void) { ble_mp_auto(); }
void plat_mp_start(bool host) { ble_mp_start(host); }
void plat_mp_stop(void) { ble_mp_stop(); }
plat_mp_state_t plat_mp_state(void) { return ble_mp_state(); }
bool plat_mp_is_host(void) { return ble_mp_is_host(); }
int plat_mp_rssi(void) { return ble_mp_rssi(); }
bool plat_mp_send(const void *data, size_t len) { return ble_mp_send(data, len); }
size_t plat_mp_recv(void *buf, size_t max_len) { return ble_mp_recv(buf, max_len); }
void plat_open_library(void) { cartlib_return_to_library(); }
void plat_power_off(void) { cartlib_power_off(); }
