// BOTANICA 3D — Native 464x464 16-Bit High-Color Living Potted Plant Showcase for ESP32-S3 AMOLED.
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

static const char *TAG = "botanica";

void app_main(void)
{
    ESP_LOGI(TAG, "BOTANICA 3D starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("botanica");
    store_init();
    ESP_ERROR_CHECK(board_audio_init());
    ESP_ERROR_CHECK(audio_init());
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/IMU unavailable");
    console_start();
    ESP_LOGI(TAG, "BOTANICA 3D running (464x464 RGB565 dual-core): internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
