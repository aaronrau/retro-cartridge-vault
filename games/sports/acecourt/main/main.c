// ACE COURT — Retro 2D-HD Single & Multiplayer Tennis on Waveshare ESP32-S3-Touch-AMOLED-1.75C.
#include "audio.h"
#include "ble_mp.h"
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game.h"
#include "input.h"
#include "screen.h"
#include "store.h"

static const char *TAG = "acecourt";

void app_main(void)
{
    ESP_LOGI(TAG, "ACE COURT 2D-HD Tennis starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("acecourt");
    store_init();
    ESP_ERROR_CHECK(board_audio_init());
    ESP_ERROR_CHECK(audio_init());
    if (ble_mp_init() != ESP_OK) ESP_LOGW(TAG, "BLE 2P unavailable; 1P & Tabletop active");
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    console_start();
    ESP_LOGI(TAG, "ACE COURT running: internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
