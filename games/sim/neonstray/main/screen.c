// NEON STRAY — 232x232 -> 464x464 2x Tile-Hashed RGB565 QSPI AMOLED Band Driver.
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
#include "game.h"
#include "pie.h"

static const char *TAG = "screen";

#define SCALE       2
#define TW          (LWP / TILE)
#define TH          ((LH + TILE - 1) / TILE)
#define TILE_SCR    (TILE * SCALE)
#define MERGE_TILES 4                 /* Coalesce dirty spans into 1 fast QSPI burst per band! */

static inline int mini(int a, int b) { return a < b ? a : b; }

static volatile float     s_fps, s_cpu_ms;
static uint16_t *volatile s_shot;

static uint16_t          *s_fb[2];    /* Double-buffered 232x232 PSRAM framebuffers (210 KB PSRAM, 0 B int SRAM!) */
static uint32_t           s_tile_hash[TH][TW];
static uint16_t          *s_buf[2];
static int                s_bi;
static SemaphoreHandle_t  s_free;
static SemaphoreHandle_t  s_can_render;
static SemaphoreHandle_t  s_ready_flush;
static volatile bool      s_force_q[2];
static volatile uint8_t   s_bright_q[2];
static int                s_rbi, s_fbi;
static uint8_t            s_band_tx0[TH], s_band_tx1[TH]; /* Exact circular disc tile bounds per band! */

static bool IRAM_ATTR on_flush_done(void *ctx)
{
    (void)ctx;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_free, &woken);
    return woken == pdTRUE;
}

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

static void IRAM_ATTR send_window(const uint16_t *band_px, int ty, int tx0, int tx1)
{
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
            expand_row_2x(out, band_px + (sy / SCALE - ty * TILE) * LWP + sx0 / SCALE, W);
        }
    }
    board_display_draw(sx0, sy0, sx1, sy1, dst);
    s_bi ^= 1;
}

static void flush_fb_to_display(const uint16_t *fb, bool force)
{
    for (int ty = 0; ty < TH; ty++) {
        int tx_lo = s_band_tx0[ty], tx_hi = s_band_tx1[ty];
        if (tx_lo >= tx_hi) continue;
        const uint16_t *band_px = fb + ty * TILE * LWP;
        bool dirty[TW];
        memset(dirty, 0, sizeof(dirty));
        for (int tx = tx_lo; tx < tx_hi; tx++) {
            uint32_t h = tile_hash(band_px + tx * TILE);
            dirty[tx] = force || h != s_tile_hash[ty][tx];
            s_tile_hash[ty][tx] = h;
        }
        for (int tx = tx_lo; tx < tx_hi;) {
            if (!dirty[tx]) { tx++; continue; }
            int a = tx, b = tx + 1;
            for (int k = b; k < tx_hi; k++) {
                if (dirty[k]) b = k + 1;
                else if (k - b + 1 > MERGE_TILES) break;
            }
            send_window(band_px, ty, a, b);
            tx = b;
        }
    }
}

/* Core 0 async QSPI flusher (SOLE owner of SPI bus!): streams frame N while Core 1 renders frame N+1! */
static void flush_task(void *arg)
{
    (void)arg;
    int last_b = -1;
    while (1) {
        xSemaphoreTake(s_ready_flush, portMAX_DELAY);
        int idx = s_fbi;
        s_fbi ^= 1;
        uint8_t nb = s_bright_q[idx];
        if ((int)nb != last_b) {
            /* Drain both in-flight DMA slots before polling SPI brightness command */
            xSemaphoreTake(s_free, portMAX_DELAY);
            xSemaphoreTake(s_free, portMAX_DELAY);
            board_display_brightness(nb);
            xSemaphoreGive(s_free);
            xSemaphoreGive(s_free);
            last_b = (int)nb;
        }
        if (nb > 0 || s_force_q[idx]) {
            flush_fb_to_display(s_fb[idx], s_force_q[idx]);
        }
        xSemaphoreGive(s_can_render);
    }
}

static void render_frame(bool force, uint8_t bright)
{
    xSemaphoreTake(s_can_render, portMAX_DELAY);
    int idx = s_rbi;
    s_rbi ^= 1;
    if (bright > 0 || force) {
        game_frame_begin();
        band_t full = {s_fb[idx], 0, LH};
        game_draw(&full);
    }
    if (s_shot) {
        memcpy(s_shot, s_fb[idx], (size_t)LW * LH * sizeof(uint16_t));
        s_shot = NULL;
    }
    s_force_q[idx] = force;
    s_bright_q[idx] = bright;
    xSemaphoreGive(s_ready_flush);
}

static void screen_task(void *arg)
{
    (void)arg;
    int64_t last = esp_timer_get_time(), stat_at = last + 10000000;
    int64_t busy_us = 0;
    int frames = 0;
    bool first = true;
    uint32_t last_ov = 0;
    float bright = 0.0f;
    int shown = -1;

    while (1) {
        int64_t now = esp_timer_get_time();
        float dt = (float)(now - last) * 1e-6f;
        last = now;
        game_tick((float)now * 1e-6f, dt);

        int want = game_brightness();
        bright += ((float)want - bright) * fminf(1.0f, dt * 8.0f);
        if (fabsf((float)want - bright) < 1.0f) bright = (float)want;
        shown = (int)bright;
        if (shown < 0) shown = 0; else if (shown > 255) shown = 255;

        uint32_t ov = board_voice_overlay_gen();
        if (shown > 0 || first || want == 0) {
            render_frame(first || ov != last_ov, (uint8_t)shown);
            last_ov = ov;
            first = false;
        } else if (s_shot) {
            memset(s_shot, 0, (size_t)LW * LH * sizeof(uint16_t));
            s_shot = NULL;
        }
        busy_us += esp_timer_get_time() - now;
        frames++;
        if (now > stat_at) {
            s_fps = (float)frames / 10.0f;
            s_cpu_ms = (float)busy_us / 1000.0f / (float)(frames ? frames : 1);
            busy_us = 0;
            frames = 0;
            stat_at = now + 10000000;
        }
        int ms = game_frame_ms();
        int64_t used = (esp_timer_get_time() - now) / 1000;
        vTaskDelay(pdMS_TO_TICKS(ms > used ? ms - used : 1));
    }
}

esp_err_t screen_start(void)
{
    /* Precompute exact circular AMOLED tile bounds per band (skips 22% black corner tiles!) */
    for (int ty = 0; ty < TH; ty++) {
        int lo = TW, hi = 0;
        for (int r = 0; r < TILE; r++) {
            int y = ty * TILE + r;
            if (y >= LH) break;
            float dy = (float)y + 0.5f - (float)LC;
            float d2 = (float)(VIEW_R * VIEW_R) - dy * dy;
            if (d2 <= 0.0f) continue;
            float dx = sqrtf(d2);
            int a = (int)floorf((float)LC - dx) / TILE;
            int b = ((int)ceilf((float)LC + dx) + TILE - 1) / TILE;
            if (a < 0) a = 0;
            if (b > TW) b = TW;
            if (a < lo) lo = a;
            if (b > hi) hi = b;
        }
        s_band_tx0[ty] = (uint8_t)lo;
        s_band_tx1[ty] = (uint8_t)hi;
    }

    s_free = xSemaphoreCreateCounting(2, 2);
    s_can_render = xSemaphoreCreateCounting(2, 2);
    s_ready_flush = xSemaphoreCreateCounting(2, 0);
    for (int i = 0; i < 2; i++) {
        s_fb[i] = heap_caps_aligned_alloc(16, (size_t)LWP * LH * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
        if (!s_fb[i]) {
            ESP_LOGE(TAG, "no PSRAM for double-buffered 232x232 framebuffers");
            return ESP_ERR_NO_MEM;
        }
        memset(s_fb[i], 0, (size_t)LWP * LH * sizeof(uint16_t));
    }
    size_t bytes = 464 * TILE_SCR * sizeof(uint16_t);
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) {
            ESP_LOGE(TAG, "no DMA memory for display buffers");
            return ESP_ERR_NO_MEM;
        }
    }
    esp_err_t err = board_display_init(bytes, on_flush_done, NULL);
    if (err != ESP_OK) return err;
    board_display_brightness(0);
    xTaskCreatePinnedToCore(flush_task, "flush", 4096, NULL, 3, NULL, 0);
    xTaskCreatePinnedToCore(screen_task, "screen", 7168, NULL, 3, NULL, 1);
    return ESP_OK;
}

void screen_stats(float *fps, float *cpu_ms) { *fps = s_fps; *cpu_ms = s_cpu_ms; }

bool screen_snapshot(uint16_t *dst_rgb565)
{
    if (!dst_rgb565) return false;
    s_shot = dst_rgb565;
    for (int i = 0; i < 60 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
