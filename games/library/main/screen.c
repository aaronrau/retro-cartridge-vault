// Pixel Park HD-2D 16-bit RGB565 Band Renderer (232x232 logical -> 464x464 2x QSPI AMOLED).
// Saves ~15 KB of internal DMA RAM compared to 155x155@3x while delivering 2.24x higher pixel
// density and full 65,536-color real-time HD-2D lighting, shadows, and bloom!
#include "screen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gfx.h"
#include "input.h"
#include "lib.h"
#include "pie.h"

static const char *TAG = "screen";

#define SCALE       2
#define TW          (LWP / TILE)
#define TH          ((LH + TILE - 1) / TILE)
#define TILE_SCR    (TILE * SCALE) /* 16 physical AMOLED rows per band */
#define MERGE_TILES 1

static inline int mini(int a, int b) { return a < b ? a : b; }

static volatile float s_fps, s_cpu_ms;
static uint16_t *volatile s_shot;

static uint16_t DRAM_ATTR s_band[LWP * TILE] __attribute__((aligned(16)));
static uint32_t s_tile_hash[TH][TW];
static uint16_t *s_buf[2];
static int s_bi;
static SemaphoreHandle_t s_free;

static bool IRAM_ATTR on_flush_done(void *ctx)
{
    (void)ctx;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_free, &woken);
    return woken == pdTRUE;
}

/* Expand 1 logical RGB565 row -> 2x horizontal big-endian CO5300 pixels (1 32-bit store/px!) */
static void IRAM_ATTR expand_row_2x(uint16_t *out, const uint16_t *src, int scr_w)
{
    uint32_t *o = (uint32_t *)out;
    int pairs = scr_w >> 1;
    for (int i = 0; i < pairs; i++) {
        uint32_t be = (uint32_t)__builtin_bswap16(src[i]);
        o[i] = be | (be << 16);
    }
    if (scr_w & 1) {
        out[scr_w - 1] = __builtin_bswap16(src[pairs]);
    }
}

static inline uint32_t tile_hash(const uint16_t *p)
{
    uint32_t h = 0x811C9DC5u;
    for (int r = 0; r < TILE; r++, p += LWP) {
        const uint32_t *w = (const uint32_t *)p;
        h = (h ^ w[0]) * 0x01000193u;
        h = (h ^ w[1]) * 0x01000193u;
        h = (h ^ w[2]) * 0x01000193u;
        h = (h ^ w[3]) * 0x01000193u;
    }
    return h;
}

static void IRAM_ATTR send_window(int ty, int tx0, int tx1)
{
    /* CO5300 requires even coordinates; 232*2 = 464 fits inside 466 with clean 0..464 alignment */
    int sx0 = tx0 * TILE_SCR;
    int sx1 = mini(464, tx1 * TILE_SCR);
    int sy0 = ty * TILE_SCR;
    int sy1 = mini(464, sy0 + TILE_SCR);
    int W = sx1 - sx0;
    if (W <= 0 || sy0 >= sy1) return;
    int rowbytes = W * 2;
    bool simd = (rowbytes & 15) == 0;

    xSemaphoreTake(s_free, portMAX_DELAY);
    uint16_t *dst = s_buf[s_bi], *out = dst;
    for (int sy = sy0; sy < sy1; sy++, out += W) {
        if ((sy & 1) && sy != sy0) {
            if (simd) pie_copy128(out, out - W, rowbytes >> 4);
            else memcpy(out, out - W, (size_t)rowbytes);
        } else {
            expand_row_2x(out, s_band + (sy / SCALE - ty * TILE) * LWP + sx0 / SCALE, W);
        }
    }
    board_display_draw(sx0, sy0, sx1, sy1, dst);
    s_bi ^= 1;
}

static void render_frame(bool force)
{
    lib_frame_begin();
    for (int ty = 0; ty < TH; ty++) {
        band_t B = {s_band, ty * TILE, mini(LH, ty * TILE + TILE)};
        memset(s_band, 0, sizeof(s_band));
        lib_draw(&B);
        bool dirty[TW];
        for (int tx = 0; tx < TW; tx++) {
            uint32_t h = tile_hash(s_band + tx * TILE);
            dirty[tx] = force || h != s_tile_hash[ty][tx];
            s_tile_hash[ty][tx] = h;
        }
        for (int tx = 0; tx < TW;) {
            if (!dirty[tx]) { tx++; continue; }
            int a = tx, b = tx + 1;
            for (int k = b; k < TW; k++) {
                if (dirty[k]) b = k + 1;
                else if (k - b + 1 > MERGE_TILES) break;
            }
            send_window(ty, a, b);
            tx = b;
        }
    }
}

static void screen_task(void *arg)
{
    (void)arg;
    int64_t last = esp_timer_get_time(), stat_at = last + 10000000;
    int64_t busy_us = 0;
    int frames = 0;
    bool first = true;
    float bright = 0;
    int shown = -1;

    while (1) {
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        lib_motion_t mot;
        if (input_motion(&mot)) lib_on_motion(&mot);
        lib_tick(now / 1e6f, dt);

        int want = lib_brightness();
        bright += (want - bright) * fminf(1.0f, dt * 8.0f);
        if (fabsf((float)want - bright) < 1.0f) bright = (float)want;
        if ((int)bright != shown) {
            shown = (int)bright;
            board_display_brightness((uint8_t)shown);
        }
        if (shown > 0 || first) {
            render_frame(first);
            first = false;
        }
        if (s_shot) {
            lib_frame_begin();
            for (int ty = 0; ty < TH; ty++) {
                band_t B = {s_shot + ty * TILE * LWP, ty * TILE, mini(LH, ty * TILE + TILE)};
                memset(B.px, 0, (size_t)(B.y1 - B.y0) * LWP * sizeof(uint16_t));
                lib_draw(&B);
            }
            s_shot = NULL;
        }
        busy_us += esp_timer_get_time() - now;
        frames++;
        if (now > stat_at) {
            s_fps = frames / 10.0f;
            s_cpu_ms = busy_us / 1000.0f / (frames ? frames : 1);
            busy_us = 0;
            frames = 0;
            stat_at = now + 10000000;
        }
        int ms = lib_frame_ms();
        int64_t used = (esp_timer_get_time() - now) / 1000;
        vTaskDelay(pdMS_TO_TICKS(ms > used ? ms - used : 1));
    }
}

esp_err_t screen_start(void)
{
    s_free = xSemaphoreCreateCounting(2, 2);
    gfx_init();
    size_t bytes = 464 * TILE_SCR * sizeof(uint16_t); /* 14,848 B per ping-pong DMA strip */
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) {
            ESP_LOGE(TAG, "no DMA memory for window buffers");
            return ESP_ERR_NO_MEM;
        }
    }
    esp_err_t err = board_display_init(bytes, on_flush_done, NULL);
    if (err != ESP_OK) return err;
    board_display_brightness(0);
    xTaskCreatePinnedToCore(screen_task, "screen", 8192, NULL, 3, NULL, 1);
    return ESP_OK;
}

void screen_stats(float *fps, float *cpu_ms) { *fps = s_fps; *cpu_ms = s_cpu_ms; }

bool screen_snapshot(uint16_t *dst)
{
    s_shot = dst;
    for (int i = 0; i < 50 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
