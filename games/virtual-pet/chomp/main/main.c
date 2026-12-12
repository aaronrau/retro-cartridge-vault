// Chomp: an offline pocket pet for the Waveshare ESP32-S3-Touch-AMOLED-1.75C. He lives in a round
// jar on the screen; poke, tilt, shake and talk to him (hold BOOT). MultiNet7 hears you, the game
// (game.c) decides, SAM answers. No network.
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "dialog.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game.h"
#include "motion.h"
#include "sense.h"
#include "store.h"
#include "ui.h"
#include "voice.h"

static const char *TAG = "chomp";

void app_main(void)
{
    ESP_LOGI(TAG, "Chomp starting. PSRAM %u KB free, internal %u KB free",
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    ESP_ERROR_CHECK(board_init());
    cartlib_init("chomp");
    ESP_ERROR_CHECK(dialog_init());
    store_init();
    sam_voice_t voice;
    dialog_voice(&voice);
    ESP_ERROR_CHECK(board_audio_init());
    ESP_ERROR_CHECK(audio_init(&voice));
    game_set_intent_lookup(dialog_intent_find);
    game_init();
    if (motion_start() != ESP_OK) ESP_LOGW(TAG, "no motion sensor: tilting does nothing");
    ESP_ERROR_CHECK(ui_start());
    ESP_LOGI(TAG, "after display: internal %u KB free (min %u KB)", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
    if (sense_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    ESP_ERROR_CHECK(voice_start());
    console_start();
    ESP_LOGI(TAG, "up and running");
}
