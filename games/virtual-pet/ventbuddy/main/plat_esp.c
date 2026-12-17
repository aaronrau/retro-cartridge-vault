// VENT BUDDY platform glue on ESP32-S3: RNG, live mic emotion DSP, NVS store, cartlib.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "cartlib.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "mic_esp.h"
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
    ESP_LOGI("ventbuddy", "%s", b);
}

void plat_lock(void)   { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }

bool plat_get_emotion(emo_snapshot_t *out)          { return mic_get_emotion(out); }
void plat_set_mic_sens(int sens)                    { mic_set_sens(sens); }
void plat_set_algo_cfg(const emo_algo_cfg_t *cfg)   { mic_set_algo_cfg(cfg); }
void plat_reset_voice_baseline(void)                { mic_reset_baseline(); }

bool   plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)       { return store_load(rec, n); }
void   plat_wipe_save(void)                 { (void)store_wipe(); }

void plat_open_library(void) { cartlib_return_to_library(); }
void plat_power_off(void)    { cartlib_power_off(); }
