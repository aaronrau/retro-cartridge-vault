// NEON STRAY — Stray-Inspired 3D Isometric Voice-Controlled Pixel Cat Sandbox.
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
#include "voice.h"

static const char *TAG = "neonstray";

void app_main(void)
{
    ESP_LOGI(TAG, "NEON STRAY starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("neonstray");
    store_init();
    if (board_audio_init() == ESP_OK) {
        if (audio_init() != ESP_OK) ESP_LOGW(TAG, "audio synth unavailable");
    } else {
        ESP_LOGW(TAG, "audio codec unavailable; silent mode");
    }
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    if (voice_start() != ESP_OK) ESP_LOGW(TAG, "offline MultiNet7 voice unavailable; touch controls active");
    console_start();
    ESP_LOGI(TAG, "NEON STRAY running: PSRAM %u KB free, internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
