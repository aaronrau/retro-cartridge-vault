// GAME DEMO v2 — Dual-Core Native 464x464 16-Bit RGB565 QSPI AMOLED Driver (Zero Pixel Scaling).
// Core 1 renders even bands, Core 0 renders odd bands in parallel, byte-swapping active circular
// chords directly into the free ping-pong QSPI DMA buffer BEFORE waiting for the prior transfer!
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
#include "input.h"
#include "render3d.h"

static const char *TAG = "screen";

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

static volatile int   s_bright_override = -1;
static volatile bool  s_paused;
static volatile float s_fps, s_cpu_ms;
static uint16_t *volatile s_shot;

/* Dual-core private 14.5 KB RGB565 band + private 14.5 KB 16-bit inverse-Z buffers in Internal SRAM */
static uint16_t DRAM_ATTR s_band[2][LW * BAND_H]  __attribute__((aligned(16)));
static uint16_t DRAM_ATTR s_zbuf[2][BAND_H][LW]   __attribute__((aligned(16)));
static uint16_t s_chord_x0[NBANDS], s_chord_x1[NBANDS];

/* Ping-pong QSPI DMA strip buffers (2 x 14.5 KB = 29 KB DMA Internal SRAM) */
static uint16_t *s_buf[2];
static int s_bi;
static SemaphoreHandle_t s_free;

/* Dual-core band worker sync */
static TaskHandle_t      s_worker;
static SemaphoreHandle_t s_worker_done;
static volatile int      s_worker_ty = -1;
static void (*volatile   s_par_fn)(int half, void *ctx);
static void *volatile    s_par_ctx;

static struct {
    int64_t busy_us, wait_us, tick_us, prep_us, c1_us, c0w_us;
    int frames;
} st;

static bool IRAM_ATTR on_flush_done(void *ctx)
{
    (void)ctx;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_free, &woken);
    return woken == pdTRUE;
}

/* Fast 32-bit two-pixel host-endian -> big-endian CO5300 DMA copy */
static void IRAM_ATTR copy_swap_row(uint16_t *dst, const uint16_t *src, int n_px)
{
    const uint32_t *s32 = (const uint32_t *)src;
    uint32_t *d32 = (uint32_t *)dst;
    int pairs = n_px >> 1;
    for (int i = 0; i < pairs; i++) {
        uint32_t w = s32[i];
        d32[i] = ((w & 0x00FF00FFu) << 8) | ((w >> 8) & 0x00FF00FFu);
    }
    if (n_px & 1) {
        uint16_t c = src[n_px - 1];
        dst[n_px - 1] = (uint16_t)((c >> 8) | (c << 8));
    }
}

static void IRAM_ATTR send_band_chord(int ty, const uint16_t *band_px, int lx0, int lx1)
{
    int sy0 = ty * BAND_H;
    int sy1 = mini(LH, sy0 + BAND_H);
    int nrows = sy1 - sy0;
    int W = lx1 - lx0;
    if (W <= 0 || nrows <= 0) return;

    /* Copy & byte-swap into the FREE back DMA buffer FIRST while the prior band streams over QSPI! */
    uint16_t *dst = s_buf[s_bi];
    uint16_t *out = dst;
    for (int r = 0; r < nrows; r++) {
        copy_swap_row(out, band_px + r * LW + lx0, W);
        out += W;
    }

    int64_t t0 = esp_timer_get_time();
    xSemaphoreTake(s_free, portMAX_DELAY);
    st.wait_us += esp_timer_get_time() - t0;

    board_display_draw(lx0, sy0, lx1, sy1, dst);
    s_bi ^= 1;
}

static void clear_panel_black(void)
{
    memset(s_buf[0], 0, LCD_W * BAND_H * sizeof(uint16_t));
    memset(s_buf[1], 0, LCD_W * BAND_H * sizeof(uint16_t));
    for (int sy = 0; sy < LCD_H; sy += BAND_H) {
        int sy1 = mini(LCD_H, sy + BAND_H);
        if ((sy1 - sy) & 1) sy1--;
        if (sy1 <= sy) break;
        xSemaphoreTake(s_free, portMAX_DELAY);
        board_display_draw(0, sy, LCD_W, sy1, s_buf[s_bi]);
        s_bi ^= 1;
    }
}

static inline void clear_chord_margins(const band_t *B, int ty)
{
    int x0 = s_chord_x0[ty], x1 = s_chord_x1[ty];
    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LW;
        int xa = gd_xa[y], xb = gd_xb[y];
        for (int x = x0; x < xa && x < x1; x++) row[x] = 0;
        for (int x = xb; x < x1; x++) if (x >= x0) row[x] = 0;
    }
}

static void render_worker_c0(void *arg)
{
    (void)arg;
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        void (*pfn)(int, void *) = s_par_fn;
        if (pfn) {
            void *pctx = s_par_ctx;
            s_par_fn = NULL;
            pfn(0, pctx);
        } else {
            int ty = s_worker_ty;
            if (ty >= 0 && ty < NBANDS) {
                band_t B = {s_band[1], ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
                clear_chord_margins(&B, ty);
                game_draw_z(&B, s_zbuf[1]);
            }
        }
        xSemaphoreGive(s_worker_done);
    }
}

void screen_parallel_run(void (*fn)(int half, void *ctx), void *ctx)
{
    if (!fn) return;
    if (!s_worker) { fn(0, ctx); fn(1, ctx); return; }
    s_par_ctx = ctx;
    s_par_fn  = fn;
    xTaskNotifyGive(s_worker);
    fn(1, ctx);
    xSemaphoreTake(s_worker_done, portMAX_DELAY);
}

static void render_frame(void)
{
    int64_t t0 = esp_timer_get_time();
    game_frame_begin();
    st.prep_us += esp_timer_get_time() - t0;

    for (int ty = 0; ty < NBANDS; ty += 2) {
        int odd = ty + 1;
        bool has_odd = (odd < NBANDS && s_chord_x0[odd] < s_chord_x1[odd]);

        if (has_odd) {
            s_worker_ty = odd;
            xTaskNotifyGive(s_worker);
        }

        if (s_chord_x0[ty] < s_chord_x1[ty]) {
            band_t B = {s_band[0], ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
            clear_chord_margins(&B, ty);
            t0 = esp_timer_get_time();
            game_draw_z(&B, s_zbuf[0]);
            st.c1_us += esp_timer_get_time() - t0;
            send_band_chord(ty, s_band[0], s_chord_x0[ty], s_chord_x1[ty]);
        }

        if (has_odd) {
            t0 = esp_timer_get_time();
            xSemaphoreTake(s_worker_done, portMAX_DELAY);
            st.c0w_us += esp_timer_get_time() - t0;
            send_band_chord(odd, s_band[1], s_chord_x0[odd], s_chord_x1[odd]);
        }
    }
    st.frames++;
}

static void screen_task(void *arg)
{
    (void)arg;
    int64_t last = esp_timer_get_time(), stat_at = last + 2000000;
    int last_bright = -1;
    clear_panel_black();

    while (1) {
        if (s_paused) {
            vTaskDelay(pdMS_TO_TICKS(50));
            last = esp_timer_get_time();
            continue;
        }
        int64_t now = esp_timer_get_time();
        float dt = (float)(now - last) * 1e-6f;
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;

        game_motion_t mot = {0};
        input_motion(&mot);
        int64_t t_tick = esp_timer_get_time();
        game_tick((float)now * 1e-6f, dt, &mot);
        st.tick_us += esp_timer_get_time() - t_tick;

        uint8_t br = s_bright_override >= 0 ? (uint8_t)s_bright_override : game_brightness();
        if ((int)br != last_bright) {
            board_display_brightness(br);
            last_bright = (int)br;
        }

        render_frame();

        if (s_shot) {
            uint16_t *dst = s_shot;
            game_frame_begin();
            for (int ty = 0; ty < NBANDS; ty++) {
                band_t B = {dst + ty * BAND_H * LW, ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
                memset(B.px, 0, (size_t)(B.y1 - B.y0) * LW * sizeof(uint16_t));
                game_draw_z(&B, s_zbuf[0]);
            }
            s_shot = NULL;
        }

        int64_t after = esp_timer_get_time();
        st.busy_us += after - now;

        if (after >= stat_at) {
            float sec = (float)(after - (stat_at - 2000000)) * 1e-6f;
            float n = st.frames > 0 ? (float)st.frames : 1.0f;
            s_fps = (float)st.frames / sec;
            s_cpu_ms = (float)(st.busy_us - st.wait_us) / (1000.0f * n);
            game_set_perf(s_fps, s_cpu_ms);
            ESP_LOGI(TAG, "%.1f fps (464p native) | render %.2f ms (prep %.2f, c1 %.2f, c0w %.2f, dma_wait %.2f) | tris=%d | int %u KB",
                     s_fps, s_cpu_ms, (float)st.prep_us / (1000.0f * n),
                     (float)st.c1_us / (1000.0f * n), (float)st.c0w_us / (1000.0f * n),
                     (float)st.wait_us / (1000.0f * n),
                     r3d_stat_tris(),
                     (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
            memset(&st, 0, sizeof(st));
            stat_at = after + 2000000;
        }

        int target_ms = game_frame_ms();
        int spent_ms = (int)((esp_timer_get_time() - now) / 1000);
        if (target_ms > spent_ms) {
            vTaskDelay(pdMS_TO_TICKS(target_ms - spent_ms));
        } else {
            taskYIELD();
        }
    }
}

esp_err_t screen_start(void)
{
    for (int ty = 0; ty < NBANDS; ty++) {
        int y0 = ty * BAND_H, y1 = mini(LH, y0 + BAND_H);
        int x0 = LW, x1 = 0;
        for (int y = y0; y < y1; y++) {
            if (gd_xa[y] < gd_xb[y]) {
                if (gd_xa[y] < x0) x0 = gd_xa[y];
                if (gd_xb[y] > x1) x1 = gd_xb[y];
            }
        }
        if (x0 >= x1) {
            s_chord_x0[ty] = 0;
            s_chord_x1[ty] = 0;
        } else {
            x0 &= ~1;
            x1 = (x1 + 1) & ~1;
            if (x1 > LW) x1 = LW;
            s_chord_x0[ty] = (uint16_t)x0;
            s_chord_x1[ty] = (uint16_t)x1;
        }
    }

    size_t buf_bytes = (size_t)LCD_W * BAND_H * sizeof(uint16_t);
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) return ESP_ERR_NO_MEM;
    }
    s_free = xSemaphoreCreateBinary();
    xSemaphoreGive(s_free);
    s_worker_done = xSemaphoreCreateBinary();

    esp_err_t err = board_display_init(buf_bytes, on_flush_done, NULL);
    if (err != ESP_OK) return err;

    xTaskCreatePinnedToCore(render_worker_c0, "gd_c0", 5120, NULL, 5, &s_worker, 0);
    xTaskCreatePinnedToCore(screen_task, "screen", 8192, NULL, 5, NULL, 1);
    return ESP_OK;
}

void screen_pause(bool pause) { s_paused = pause; }
void screen_set_brightness(uint8_t level) { s_bright_override = level; }
void screen_stats(float *fps, float *cpu_ms) { if (fps) *fps = s_fps; if (cpu_ms) *cpu_ms = s_cpu_ms; }

bool screen_snapshot(uint16_t *dst_rgb565)
{
    if (!dst_rgb565) return false;
    s_shot = dst_rgb565;
    for (int i = 0; i < 120 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
