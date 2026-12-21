// GAME DEMO — Photorealistic 3D Ray-Traced & PBR Showcase on Waveshare ESP32-S3-Touch-AMOLED-1.75C.
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game.h"
#include "input.h"
#include "screen.h"
#include "store.h"

static const char *TAG = "gamedemo";

void app_main(void)
{
    ESP_LOGI(TAG, "GAME DEMO starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("gamedemo");
    store_init();
    if (board_audio_init() == ESP_OK) {
        if (audio_init() != ESP_OK) ESP_LOGW(TAG, "audio mixer unavailable");
    } else {
        ESP_LOGW(TAG, "audio codec unavailable; visual-only mode");
    }
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/IMU unavailable");
    console_start();
    ESP_LOGI(TAG, "GAME DEMO running: PSRAM %u KB free, internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
