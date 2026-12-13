// plat.h on the board: ESP-IDF clocks, the audio mixer, the recognizer's mic level, the PMU and
// the flash store.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_rtc_time.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "store.h"
#include "voice.h"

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
    ESP_LOGI("pet", "%s", b);
}

bool plat_say(const char *text, voice_t v)
{
    ESP_LOGI("pet", "say \"%s\" (voice %d)", text, v);
    return audio_say(text, v);
}

void plat_hush(void) { audio_hush(); }
bool plat_talking(void) { return audio_talking(); }
float plat_mouth(void) { return audio_mouth(); }
float plat_viseme(void) { return audio_viseme(); }
void plat_sfx(sfx_t s) { audio_sfx(s); }
void plat_parrot(void) { voice_parrot(); }
void plat_set_volume_mode(int mode) { audio_set_mode(mode); }
void plat_brightness(uint8_t level) { board_display_brightness(level); }
float plat_mic_level(void) { return voice_mic_level(); }
bool plat_on_cable(void) { return board_on_cable(); }

bool plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n) { return store_load(rec, n); }

/* The RTC timer keeps counting through resets (not through a power cut). */
uint32_t plat_clock_s(void) { return (uint32_t)(esp_rtc_get_time_us() / 1000000ULL); }

bool plat_cold_boot(void)
{
    esp_reset_reason_t r = esp_reset_reason();
    return r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT || r == ESP_RST_UNKNOWN;
}

void plat_lock(void) { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }
void plat_open_library(void) { cartlib_return_to_library(); }
void plat_power_off(void) { cartlib_power_off(); }
