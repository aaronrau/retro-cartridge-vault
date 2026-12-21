// POCKET WATCH — Native 464x464 Flat Full-Circle Mechanical 3D Horology Cartridge (Silent).
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "game.h"
#include "game_int.h"
#include "input.h"
#include "screen.h"
#include "store.h"
#include "wifi_sync.h"

static const char *TAG = "pocketwatch";

void app_main(void)
{
    ESP_LOGI(TAG, "POCKET WATCH starting. PSRAM %u KB free, internal %u KB free",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    ESP_ERROR_CHECK(board_init());
    cartlib_init("pocketwatch");
    store_init();

    /* Check if user explicitly requested Wi-Fi atomic time resync, or cold-boot RTC unset!
     * Runs BEFORE r3d_init() allocates SRAM buffers, then fully tears down Wi-Fi! */
    pw_save_t pre = {0};
    bool force_sync = (store_load(&pre, sizeof(pre)) == sizeof(pre) &&
                       pre.magic == SAVE_MAGIC && pre.wifi_sync_req != 0);
    wifi_sync_boot(force_sync);

    /* Silent timepiece: audio codec intentionally left uninitialized to maximize SRAM & battery life. */
    game_init();
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/IMU unavailable");
    console_start();
    ESP_LOGI(TAG, "POCKET WATCH running: PSRAM %u KB free, internal %u KB free (min %u KB)",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
}
