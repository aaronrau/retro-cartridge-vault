// NOVA WING — Dual-Core (Core 0 + Core 1) High-Def 232x232 -> 464x464 (2x) QSPI AMOLED Driver.
//
// Core 1 (screen_task) prepares the immutable 3D scene for the frame, then dispatches odd bands
// (ty = 1, 3, 5, ...) to Core 0 (render_c0) while Core 1 renders even bands (ty = 0, 2, 4, ...)
// and streams finished 16-row physical strips over ping-pong QSPI DMA via PIE SIMD row doubling.
// Both 240 MHz Xtensa LX7 cores rasterize UV-textured Gouraud 3D strips in parallel with private
// L1-cache 16-bit inverse-Z buffers (3.7 KB each) and zero lock contention!
#include "screen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "engine3d.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "game.h"
#include "input.h"
#include "pie.h"

static const char *TAG = "screen";

#define SCALE       2
#define BAND_SCR    (BAND_H * SCALE)

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

static DRAM_ATTR uint32_t s_lut[256];
static uint32_t s_pal_gen;
static volatile int s_bright_override = -1;
static volatile bool s_paused;
static volatile float s_fps, s_cpu_ms;
static uint8_t *volatile s_shot;

/* Dual-core private band + L1-cache 16-bit inverse-Z strip buffers (Core 1 = [0], Core 0 = [1]) */
static uint8_t  s_band[2][LWP * BAND_H] __attribute__((aligned(16)));
static uint16_t s_zbuf[2][BAND_H][LW]   __attribute__((aligned(16)));
static uint32_t s_band_hash[NBANDS];
static uint8_t  s_chord_x0[NBANDS], s_chord_x1[NBANDS];

static uint16_t *s_buf[2];
static int s_bi;
static SemaphoreHandle_t s_free;

/* Dual-core band worker synchronization */
static TaskHandle_t      s_worker;
static SemaphoreHandle_t s_worker_done;
static volatile int      s_worker_ty = -1;

static struct {
    int64_t busy_us, wait_us, tick_us, draw_us;
    int frames, idle, windows, pixels;
} st;

static bool IRAM_ATTR on_flush_done(void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_free, &woken);
    return woken == pdTRUE;
}

static void sync_palette(void)
{
    uint32_t pg = game_palette_gen();
    if (pg == s_pal_gen) return;
    s_pal_gen = pg;
    for (int i = 0; i < 256; i++) {
        uint16_t c = e3d_palette[i];
        s_lut[i] = (uint16_t)((c >> 8) | (c << 8));
    }
}

static void IRAM_ATTR expand_row_2x(uint16_t *out, const uint8_t *src, int lpx)
{
    uint32_t *o = (uint32_t *)out;
    for (int i = 0; i < lpx; i++) {
        uint32_t a = s_lut[src[i]];
        o[i] = a | (a << 16);
    }
}

static inline uint32_t hash_band_chord(const uint8_t *band_px, int lx0, int lx1)
{
    uint32_t h = 0x811C9DC5u;
    int nw = (lx1 - lx0) >> 2;
    for (int r = 0; r < BAND_H; r++) {
        const uint32_t *w = (const uint32_t *)(band_px + r * LWP + lx0);
        for (int i = 0; i < nw; i++) h = (h ^ w[i]) * 0x01000193u;
    }
    return h;
}

static void IRAM_ATTR send_band_chord(int ty, const uint8_t *band_px, int lx0, int lx1)
{
    int sx0 = lx0 * SCALE;
    int sx1 = lx1 * SCALE;
    int sy0 = ty * BAND_SCR;
    int sy1 = sy0 + BAND_SCR;
    int lpx = lx1 - lx0;
    int W   = sx1 - sx0;
    int rowbytes = W * 2;

    int64_t t0 = esp_timer_get_time();
    xSemaphoreTake(s_free, portMAX_DELAY);
    st.wait_us += esp_timer_get_time() - t0;

    uint16_t *dst = s_buf[s_bi];
    uint16_t *out = dst;
    for (int r = 0; r < BAND_H; r++) {
        expand_row_2x(out, band_px + r * LWP + lx0, lpx);
        pie_copy128(out + W, out, rowbytes >> 4);
        out += W * 2;
    }
    board_display_draw(sx0, sy0, sx1, sy1, dst);
    s_bi ^= 1;
    st.windows++;
    st.pixels += W * BAND_SCR;
}

static void clear_panel_black(void)
{
    memset(s_buf[0], 0, LCD_W * BAND_SCR * sizeof(uint16_t));
    memset(s_buf[1], 0, LCD_W * BAND_SCR * sizeof(uint16_t));
    for (int sy = 0; sy < LCD_H; sy += BAND_SCR) {
        int sy1 = mini(LCD_H, sy + BAND_SCR);
        if ((sy1 - sy) & 1) sy1--;
        if (sy1 <= sy) break;
        xSemaphoreTake(s_free, portMAX_DELAY);
        board_display_draw(0, sy, LCD_W, sy1, s_buf[s_bi]);
        s_bi ^= 1;
    }
}

/* Core 0 parallel 3D band rasterizer worker (runs concurrently with Core 1!) */
static void render_worker_c0(void *arg)
{
    static const uint32_t zero = 0;
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int ty = s_worker_ty;
        if (ty >= 0 && ty < NBANDS) {
            pie_fill128(s_band[1], &zero, sizeof(s_band[1]) / 16);
            band_t B = {s_band[1], ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
            game_draw_z(&B, s_zbuf[1]);
        }
        xSemaphoreGive(s_worker_done);
    }
}

static void render_frame(bool force)
{
    static uint32_t s_prev_vov = 0;
    uint32_t vov_gen = board_voice_overlay_gen();
    if (vov_gen != s_prev_vov) { s_prev_vov = vov_gen; force = true; }
    static const uint32_t zero = 0;
    uint32_t prev_pal = s_pal_gen;
    int sent_before = st.windows;

    int64_t t0 = esp_timer_get_time();
    game_frame_begin();
    st.draw_us += esp_timer_get_time() - t0;

    sync_palette();
    if (s_pal_gen != prev_pal) force = true;

    for (int ty = 0; ty < NBANDS; ty += 2) {
        int odd = ty + 1;
        bool has_odd = (odd < NBANDS && s_chord_x0[odd] < s_chord_x1[odd]);

        /* Kick Core 0 immediately to render odd band while Core 1 renders even band! */
        if (has_odd) {
            s_worker_ty = odd;
            xTaskNotifyGive(s_worker);
        }

        /* Core 1 renders & flushes even band */
        if (s_chord_x0[ty] < s_chord_x1[ty]) {
            pie_fill128(s_band[0], &zero, sizeof(s_band[0]) / 16);
            band_t B = {s_band[0], ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
            t0 = esp_timer_get_time();
            game_draw_z(&B, s_zbuf[0]);
            st.draw_us += esp_timer_get_time() - t0;

            uint32_t h = hash_band_chord(s_band[0], s_chord_x0[ty], s_chord_x1[ty]);
            if (force || h != s_band_hash[ty]) {
                s_band_hash[ty] = h;
                send_band_chord(ty, s_band[0], s_chord_x0[ty], s_chord_x1[ty]);
            }
        }

        /* Collect odd band finished on Core 0 and stream over QSPI DMA */
        if (has_odd) {
            t0 = esp_timer_get_time();
            xSemaphoreTake(s_worker_done, portMAX_DELAY);
            st.draw_us += esp_timer_get_time() - t0;

            uint32_t h = hash_band_chord(s_band[1], s_chord_x0[odd], s_chord_x1[odd]);
            if (force || h != s_band_hash[odd]) {
                s_band_hash[odd] = h;
                send_band_chord(odd, s_band[1], s_chord_x0[odd], s_chord_x1[odd]);
            }
        }
    }
    st.frames++;
    if (st.windows == sent_before) st.idle++;
}

static void screen_task(void *arg)
{
    int64_t last = esp_timer_get_time(), stat_at = last + 10000000;
    bool first = true;
    float bright = 0;
    int shown = -1;
    game_motion_t m = {0};

    clear_panel_black();

    while (1) {
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        input_motion(&m);
        if (!s_paused) game_tick(now / 1e6f, dt, &m);
        st.tick_us += esp_timer_get_time() - now;

        int want = s_bright_override >= 0 ? s_bright_override : game_brightness();
        bright += (want - bright) * fminf(1.0f, dt * 6.0f);
        if (fabsf(want - bright) < 1.0f) bright = (float)want;
        if ((int)bright != shown) {
            shown = (int)bright;
            board_display_brightness((uint8_t)shown);
        }
        if (shown > 0 || first) {
            render_frame(first);
            first = false;
        }
        if (s_shot) {
            game_frame_begin();
            sync_palette();
            for (int ty = 0; ty < NBANDS; ty++) {
                band_t B = {s_shot + ty * BAND_H * LWP, ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
                memset(B.px, 0, LWP * BAND_H);
                game_draw_z(&B, s_zbuf[0]);
            }
            s_shot = NULL;
        }
        st.busy_us += esp_timer_get_time() - now;
        if (now > stat_at) {
            int f = st.frames ? st.frames : 1;
            s_fps = st.frames / 10.0f;
            s_cpu_ms = (st.busy_us - st.wait_us) / 1000.0f / f;
            ESP_LOGI(TAG, "%.1f fps (dual-core) | per frame: %.2f ms CPU (tick %.2f, 3D+HUD %.2f), %.2f ms bus wait, "
                     "%.1f bands, %d px (%.1f%%) | tris=%d",
                     s_fps, s_cpu_ms, st.tick_us / 1000.0f / f, st.draw_us / 1000.0f / f,
                     st.wait_us / 1000.0f / f, (float)st.windows / f, st.pixels / f,
                     100.0f * st.pixels / f / (LCD_W * LCD_H), e3d_stat_tris());
            memset(&st, 0, sizeof(st));
            stat_at = now + 10000000;
        }
        int ms = game_frame_ms();
        int64_t used = (esp_timer_get_time() - now) / 1000;
        vTaskDelay(pdMS_TO_TICKS(ms > used ? ms - used : 1));
    }
}

esp_err_t screen_start(void)
{
    for (int ty = 0; ty < NBANDS; ty++) {
        int lo = LW, hi = 0;
        for (int y = ty * BAND_H; y < mini(LH, (ty + 1) * BAND_H); y++) {
            if (e3d_xa[y] < e3d_xb[y]) {
                lo = mini(lo, e3d_xa[y]);
                hi = maxi(hi, e3d_xb[y]);
            }
        }
        if (lo >= hi) {
            s_chord_x0[ty] = 0;
            s_chord_x1[ty] = 0;
        } else {
            lo &= ~3;
            hi = (hi + 3) & ~3;
            if (hi > LW) hi = LW;
            s_chord_x0[ty] = (uint8_t)lo;
            s_chord_x1[ty] = (uint8_t)hi;
        }
    }

    s_free = xSemaphoreCreateCounting(2, 2);
    s_worker_done = xSemaphoreCreateBinary();
    s_pal_gen = 0;
    sync_palette();

    size_t bytes = LCD_W * BAND_SCR * sizeof(uint16_t);
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) {
            ESP_LOGE(TAG, "no DMA memory for 2x band buffers");
            return ESP_ERR_NO_MEM;
        }
    }
    esp_err_t err = board_display_init(bytes, on_flush_done, NULL);
    if (err != ESP_OK) return err;
    board_display_brightness(0);

    xTaskCreatePinnedToCore(render_worker_c0, "render0", 4096, NULL, 5, &s_worker, 0);
    xTaskCreatePinnedToCore(screen_task,      "screen", 10240, NULL, 3, NULL,      1);
    return ESP_OK;
}

void screen_brightness_override(int level) { s_bright_override = level; }
void screen_pause(bool on) { s_paused = on; }
void screen_stats(float *fps, float *cpu_ms) { *fps = s_fps; *cpu_ms = s_cpu_ms; }

bool screen_snapshot(uint8_t *dst)
{
    s_shot = dst;
    for (int i = 0; i < 60 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
