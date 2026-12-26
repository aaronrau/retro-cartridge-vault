// Retro Cartridge Game Library OS — permanent factory launcher & Wi-Fi OTA cartridge store.
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "input.h"
#include "lib.h"
#include "net_esp.h"
#include "park_net_esp.h"
#include "screen.h"

static const char *TAG = "library";

void app_main(void)
{
    ESP_LOGI(TAG, "Retro Cartridge Library v%s starting (PSRAM %u KB, internal %u KB)",
             cartlib_running_version(),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    ESP_ERROR_CHECK(board_init());
    cartlib_init("library");
    if (board_audio_init() != ESP_OK) ESP_LOGW(TAG, "audio codec unavailable");
    ESP_ERROR_CHECK(audio_init());
    lib_init();
    ESP_ERROR_CHECK(net_esp_start());
    ESP_ERROR_CHECK(park_net_esp_start());
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    console_start();

    ESP_LOGI(TAG, "Library ready: internal %u KB free (min %u KB)",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
}
