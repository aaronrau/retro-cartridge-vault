// POCKET WATCH ESP32-S3 platform bindings (Silent Horology Timepiece).
#include "plat.h"

#include <sys/time.h>
#include "board.h"
#include "cartlib.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "screen.h"
#include "store.h"
#include "wifi_sync.h"

void *plat_alloc_psram(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p;
}

void *plat_alloc_sram(size_t bytes)
{
    /* Keep at least 64 KB of Internal DMA SRAM free for QSPI screen buffers & FreeRTOS task stacks. */
    const size_t RESERVE = 64 * 1024;
    size_t free_int = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    void *p = NULL;
    if (free_int > bytes + RESERVE) {
        p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p;
}

void plat_parallel_run(void (*fn)(int half, void *ctx), void *ctx)
{
    screen_parallel_run(fn, ctx);
}

int64_t plat_wall_epoch_us(void)
{
    struct timeval tv;
    if (gettimeofday(&tv, NULL) != 0) return 0;
    return (int64_t)tv.tv_sec * 1000000LL + (int64_t)tv.tv_usec;
}

void plat_set_wall_epoch_us(int64_t utc_us)
{
    struct timeval tv = {
        .tv_sec  = (time_t)(utc_us / 1000000LL),
        .tv_usec = (suseconds_t)(utc_us % 1000000LL),
    };
    settimeofday(&tv, NULL);
}

void   plat_sfx(sfx_t id)                 { (void)id; }
void   plat_audio_mode(int mode)          { (void)mode; }
bool   plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)     { return store_load(rec, n); }
bool   plat_wifi_time_synced(void)        { return wifi_sync_was_ok(); }
void   plat_request_wifi_resync(void)     { esp_restart(); }
bool plat_battery_read(plat_battery_t *out)
{
    if (!out) return false;
    board_battery_t b;
    if (!board_battery_read(&b)) {
        out->valid = false;
        out->present = false;
        out->usb = false;
        out->charging = false;
        out->percent = -1;
        out->mv = 0;
        return false;
    }
    out->valid    = true;
    out->present  = b.present;
    out->usb      = b.usb;
    out->charging = b.charging;
    out->percent  = b.percent;
    out->mv       = b.mv;
    return true;
}

void   plat_return_to_library(void)       { cartlib_return_to_library(); }
void   plat_power_off(void)               { cartlib_power_off(); }
