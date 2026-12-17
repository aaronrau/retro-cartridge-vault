// VENT BUDDY — Silent Emotional Support Buddy for Waveshare ESP32-S3-Touch-AMOLED-1.75C.
// Continuously listens to your voice prosody, pitch, Teager stress & cadence via ES7210 dual mics,
// smoothly shifts colors with your mood, nods supportively, and cheers you up with 100% visual comedy!
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game.h"
#include "input.h"
#include "mic_esp.h"
#include "screen.h"
#include "store.h"

static const char *TAG = "ventbuddy";

void app_main(void)
{
    ESP_LOGI(TAG, "VENT BUDDY starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("ventbuddy");
    store_init();

    /* Open I2S ES7210 dual mics; keep speaker muted & PA off (100% visual, zero speaker echo!) */
    ESP_ERROR_CHECK(board_audio_init());
    board_set_volume(0);
    gpio_set_level(PIN_PA_EN, 0);

    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (mic_start() != ESP_OK) ESP_LOGW(TAG, "mic DSP unavailable");
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    console_start();

    ESP_LOGI(TAG, "VENT BUDDY listening passively: internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
