// Retro Cartridge Library 8-bit band renderer (155x155 logical -> 465x465 QSPI AMOLED).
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
#include "lib.h"
#include "pie.h"

static const char *TAG = "screen";

#define SCALE       3
#define TW          (LWP / TILE)
#define TH          ((LH + TILE - 1) / TILE)
#define TILE_SCR    (TILE * SCALE)
#define MERGE_TILES 1

static inline int mini(int a, int b) { return a < b ? a : b; }

static DRAM_ATTR uint32_t s_lut[256];
static volatile float s_fps, s_cpu_ms;
static uint8_t *volatile s_shot;

static uint8_t s_band[LWP * TILE] __attribute__((aligned(16)));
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

static void IRAM_ATTR expand_row(uint16_t *out, const uint8_t *src, int W)
{
    uint32_t *o = (uint32_t *)out;
    for (; W >= 6; W -= 6, src += 2, o += 3) {
        uint32_t a = s_lut[src[0]], b = s_lut[src[1]];
        o[0] = a | (a << 16);
        o[1] = a | (b << 16);
        o[2] = b | (b << 16);
    }
    uint16_t *o16 = (uint16_t *)o;
    for (int i = 0; i < W; i++) o16[i] = (uint16_t)s_lut[src[i / 3]];
}

static inline uint32_t tile_hash(const uint8_t *p)
{
    uint32_t h = 0x811C9DC5u;
    for (int r = 0; r < TILE; r++, p += LWP) {
        const uint32_t *w = (const uint32_t *)p;
        h = (h ^ w[0]) * 0x01000193u;
        h = (h ^ w[1]) * 0x01000193u;
    }
    return h;
}

static void IRAM_ATTR send_window(int ty, int tx0, int tx1)
{
    int sx0 = tx0 * TILE_SCR, sx1 = mini(LCD_W, tx1 * TILE_SCR);
    int sy0 = ty * TILE_SCR, sy1 = mini(LCD_H, sy0 + TILE_SCR);
    int W = sx1 - sx0, rowbytes = W * 2;
    bool simd = (rowbytes & 15) == 0;
    xSemaphoreTake(s_free, portMAX_DELAY);
    uint16_t *dst = s_buf[s_bi], *out = dst;
    for (int sy = sy0; sy < sy1; sy++, out += W) {
        if (sy != sy0 && sy % SCALE) {
            if (simd) pie_copy128(out, out - W, rowbytes >> 4);
            else memcpy(out, out - W, (size_t)rowbytes);
        } else {
            expand_row(out, s_band + (sy / SCALE - ty * TILE) * LWP + sx0 / SCALE, W);
        }
    }
    board_display_draw(sx0, sy0, sx1, sy1, dst);
    s_bi ^= 1;
}

static void render_frame(bool force)
{
    static const uint32_t zero = 0;
    lib_frame_begin();
    for (int ty = 0; ty < TH; ty++) {
        band_t B = {s_band, ty * TILE, mini(LH, ty * TILE + TILE)};
        pie_fill128(s_band, &zero, sizeof(s_band) / 16);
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
                memset(B.px, 0, LWP * TILE);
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
    for (int i = 0; i < P_COUNT; i++) s_lut[i] = (uint16_t)((gfx_palette[i] >> 8) | (gfx_palette[i] << 8));
    size_t bytes = LCD_W * TILE_SCR * sizeof(uint16_t);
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

bool screen_snapshot(uint8_t *dst)
{
    s_shot = dst;
    for (int i = 0; i < 50 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
