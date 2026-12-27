// GAME DEMO ESP32-S3 platform bindings.
#include "plat.h"

#include "audio.h"
#include "cartlib.h"
#include "esp_heap_caps.h"
#include "screen.h"
#include "store.h"

void *plat_alloc_psram(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p;
}

void *plat_alloc_sram(size_t bytes)
{
    /* Keep at least 84 KB of Internal DMA SRAM free for QSPI screen buffers, tasks & active BLE PTT. */
    const size_t RESERVE = 84 * 1024;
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

void   plat_sfx(sfx_t id)                 { audio_play(id); }
void   plat_audio_mode(int mode)          { audio_set_mode(mode); }
bool   plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)     { return store_load(rec, n); }
void   plat_return_to_library(void)       { cartlib_return_to_library(); }
void   plat_power_off(void)               { cartlib_power_off(); }
