// PAW POUNCE platform glue on ESP32-S3: RNG, mouse squeak audio, NVS store, cartlib.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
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
    ESP_LOGI("pawpounce", "%s", b);
}

void plat_lock(void)   { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }

void plat_sfx(sfx_t s)               { audio_sfx(s); }
void plat_set_sound_mode(int mode)   { audio_set_mode(mode); }

bool   plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)       { return store_load(rec, n); }
void   plat_wipe_save(void)                 { (void)store_wipe(); }

void plat_open_library(void) { cartlib_return_to_library(); }
void plat_power_off(void)    { cartlib_power_off(); }
