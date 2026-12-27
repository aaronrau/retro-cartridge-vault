// ACE COURT — Dual-Core (Core 0 + Core 1) Native 464x464 16-Bit RGB565 QSPI AMOLED Driver.
// Zero pixel scaling: renders 1:1 native 464x464 RGB565 into dual 14.5 KB band buffers,
// hashing active circular chords and overlapping byte-swap with ping-pong QSPI DMA.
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

static const char *TAG = "screen";

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

static volatile int   s_bright_override = -1;
static volatile bool  s_paused;
static volatile float s_fps, s_cpu_ms;
static uint16_t *volatile s_shot;

/* Dual-core private native 464x16 16-bit RGB565 band buffers (29 KB internal SRAM) */
static uint16_t DRAM_ATTR s_band[2][LW * BAND_H] __attribute__((aligned(16)));
static uint32_t s_band_hash[NBANDS];
static uint16_t s_chord_x0[NBANDS], s_chord_x1[NBANDS];

/* Ping-pong QSPI DMA strip buffers (2 x 14.5 KB = 29 KB DMA internal SRAM) */
static uint16_t *s_buf[2];
static int s_bi;
static SemaphoreHandle_t s_free;

/* Dual-core band worker sync */
static TaskHandle_t      s_worker;
static SemaphoreHandle_t s_worker_done;
static volatile int      s_worker_ty = -1;

static struct {
    int64_t busy_us, wait_us, tick_us, draw_us;
    int frames, idle, windows, pixels;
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

static inline uint32_t hash_band_chord(const uint16_t *band_px, int nrows, int lx0, int lx1)
{
    uint32_t h = 0x811C9DC5u;
    int nw = (lx1 - lx0) >> 1; /* 2 pixels per uint32_t (lx0, lx1 are even) */
    for (int r = 0; r < nrows; r++) {
        const uint32_t *w = (const uint32_t *)(band_px + r * LW + lx0);
        for (int i = 0; i < nw; i++) h = (h ^ w[i]) * 0x01000193u;
    }
    return h;
}

static inline void clear_chord_margins(const band_t *B, int ty)
{
    int x0 = s_chord_x0[ty], x1 = s_chord_x1[ty];
    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LW;
        int xa = ac_xa[y], xb = ac_xb[y];
        for (int x = x0; x < xa && x < x1; x++) row[x] = 0;
        for (int x = xb; x < x1; x++) if (x >= x0) row[x] = 0;
    }
}

static void IRAM_ATTR send_band_chord(int ty, const uint16_t *band_px, int lx0, int lx1)
{
    int sy0 = ty * BAND_H;
    int sy1 = mini(LH, sy0 + BAND_H);
    int nrows = sy1 - sy0;
    int W = lx1 - lx0;
    if (W <= 0 || nrows <= 0) return;

    /* Copy & byte-swap into the FREE back DMA buffer FIRST while prior band streams over QSPI */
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
    st.windows++;
    st.pixels += W * nrows;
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

static void render_worker_c0(void *arg)
{
    (void)arg;
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int ty = s_worker_ty;
        if (ty >= 0 && ty < NBANDS) {
            band_t B = {s_band[1], ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
            clear_chord_margins(&B, ty);
            game_draw(&B);
        }
        xSemaphoreGive(s_worker_done);
    }
}

static void render_frame(bool force)
{
    static uint32_t s_prev_vov = 0;
    uint32_t vov_gen = board_voice_overlay_gen();
    if (vov_gen != s_prev_vov) { s_prev_vov = vov_gen; force = true; }
    int sent_before = st.windows;

    int64_t t0 = esp_timer_get_time();
    game_frame_begin();
    st.draw_us += esp_timer_get_time() - t0;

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
            game_draw(&B);
            st.draw_us += esp_timer_get_time() - t0;

            uint32_t h = hash_band_chord(s_band[0], B.y1 - B.y0, s_chord_x0[ty], s_chord_x1[ty]);
            if (force || h != s_band_hash[ty]) {
                s_band_hash[ty] = h;
                send_band_chord(ty, s_band[0], s_chord_x0[ty], s_chord_x1[ty]);
            }
        }

        if (has_odd) {
            t0 = esp_timer_get_time();
            xSemaphoreTake(s_worker_done, portMAX_DELAY);
            st.draw_us += esp_timer_get_time() - t0;

            int odd_rows = mini(LH, (odd + 1) * BAND_H) - odd * BAND_H;
            uint32_t h = hash_band_chord(s_band[1], odd_rows, s_chord_x0[odd], s_chord_x1[odd]);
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
    (void)arg;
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
            uint16_t *dst = s_shot;
            game_frame_begin();
            for (int ty = 0; ty < NBANDS; ty++) {
                band_t B = {dst + ty * BAND_H * LW, ty * BAND_H, mini(LH, ty * BAND_H + BAND_H)};
                memset(B.px, 0, (size_t)(B.y1 - B.y0) * LW * sizeof(uint16_t));
                game_draw(&B);
            }
            s_shot = NULL;
        }
        st.busy_us += esp_timer_get_time() - now;
        if (now > stat_at) {
            int f = st.frames ? st.frames : 1;
            s_fps = st.frames / 10.0f;
            s_cpu_ms = (st.busy_us - st.wait_us) / 1000.0f / f;
            ESP_LOGI(TAG, "%.1f fps (464x464 RGB565 dual-core) | %.2f ms CPU (tick %.2f, draw %.2f), %.2f ms bus wait, %.1f bands",
                     s_fps, s_cpu_ms, st.tick_us / 1000.0f / f, st.draw_us / 1000.0f / f,
                     st.wait_us / 1000.0f / f, (float)st.windows / f);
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
            if (ac_xa[y] < ac_xb[y]) {
                lo = mini(lo, ac_xa[y]);
                hi = maxi(hi, ac_xb[y]);
            }
        }
        if (lo >= hi) {
            s_chord_x0[ty] = 0;
            s_chord_x1[ty] = 0;
        } else {
            /* Align to even pixel boundaries (4-byte aligned for 32-bit swap & CO5300!) */
            lo &= ~1;
            hi = (hi + 1) & ~1;
            if (hi > LW) hi = LW;
            s_chord_x0[ty] = (uint16_t)lo;
            s_chord_x1[ty] = (uint16_t)hi;
        }
    }

    s_free = xSemaphoreCreateBinary();
    xSemaphoreGive(s_free);
    s_worker_done = xSemaphoreCreateBinary();

    size_t bytes = LCD_W * BAND_H * sizeof(uint16_t);
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) {
            ESP_LOGE(TAG, "no DMA memory for native 464x16 RGB565 strip buffers");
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

bool screen_snapshot(uint16_t *dst)
{
    if (!dst) return false;
    s_shot = dst;
    for (int i = 0; i < 80 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
