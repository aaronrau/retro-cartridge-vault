// Lamplight: a fantasy role-playing game in the Japanese style for the Waveshare
// ESP32-S3-Touch-AMOLED-1.75C. Relight the three Great Lamps and end the Dusk. The game itself is
// portable C (game.c, battle.c, world.c, data.c, art.c, draw.c, music.c, gfx.c); this file and its
// neighbours put it on the board.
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

static const char *TAG = "lamplight";

void app_main(void)
{
    ESP_LOGI(TAG, "Lamplight starting. PSRAM %u KB free, internal %u KB free",
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    ESP_ERROR_CHECK(board_init());
    cartlib_init("lamplight");
    store_init();
    if (ble_mp_init() != ESP_OK) ESP_LOGW(TAG, "Bluetooth multiplayer unavailable");
    ESP_ERROR_CHECK(board_audio_init());
    ESP_ERROR_CHECK(audio_init());
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    console_start();
    ESP_LOGI(TAG, "up and running: internal %u KB free (min %u KB)", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
}
