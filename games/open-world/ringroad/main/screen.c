// Ring Road on the screen: the 8-bit band renderer and the game loop (adapted from Chomp's ui.c).
//
// The scene is drawn at 155x155 logical pixels, one palette byte per pixel, no anti-aliasing,
// and shown 3x enlarged on the 466x466 AMOLED. Drawing happens one band of 8 logical rows at a
// time into a 1.3 KB buffer (gfx.h, draw.c). Each 8x8 tile of the band is hashed; only tiles
// that differ from the last frame are expanded (palette lookup + 3x3 upscale, row copies on the
// PIE SIMD unit) and sent over QSPI, merged into windows. A frame where nothing moved costs no
// bus time. The game ticks in the same task, so the world is single-threaded. While driving the
// whole view scrolls, so most frames send most tiles: about 18 ms of QSPI per full frame.
#include "screen.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "game.h"
#include "gfx.h"
#include "input.h"
#include "pie.h"

static const char *TAG = "screen";

#define SCALE       3
#define TW          (LWP / TILE)              /* 20 tiles across */
#define TH          ((LH + TILE - 1) / TILE)  /* 20 bands */
#define TILE_SCR    (TILE * SCALE)            /* 24 screen px */
#define MERGE_TILES 1                         /* bridge gaps of up to 1 clean tile per window */

static inline int mini(int a, int b) { return a < b ? a : b; }

/* index -> RGB565 byte-swapped (the panel takes big-endian), 32-bit so expand_row avoids zero-extends */
static DRAM_ATTR uint32_t s_lut[256];
static volatile int s_bright_override = -1;   /* console: fixed brightness */
static volatile bool s_paused;                /* console: stop the game clock */
static volatile float s_fps, s_cpu_ms;
static uint8_t *volatile s_shot;              /* console: draw one frame here too */


static uint8_t s_band[LWP * TILE] __attribute__((aligned(16)));
static uint32_t s_tile_hash[TH][TW];
static uint16_t *s_buf[2];
static int s_bi;
static SemaphoreHandle_t s_free;
static struct { int64_t busy_us, wait_us, tick_us, draw_us; int frames, idle, windows, pixels; } st;

static bool IRAM_ATTR on_flush_done(void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_free, &woken);
    return woken == pdTRUE;
}

/* One logical row -> W screen pixels: palette lookup, each pixel written 3x (6 px per 3 words). */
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

/* Upscale tiles [tx0, tx1) of band ty into a DMA buffer and send it. */
static void IRAM_ATTR send_window(int ty, int tx0, int tx1)
{
    int sx0 = tx0 * TILE_SCR, sx1 = mini(LCD_W, tx1 * TILE_SCR);
    int sy0 = ty * TILE_SCR, sy1 = mini(LCD_H, sy0 + TILE_SCR);
    int W = sx1 - sx0, rowbytes = W * 2;
    bool simd = (rowbytes & 15) == 0;
    int64_t t0 = esp_timer_get_time();
    xSemaphoreTake(s_free, portMAX_DELAY);
    st.wait_us += esp_timer_get_time() - t0;
    uint16_t *dst = s_buf[s_bi], *out = dst;
    for (int sy = sy0; sy < sy1; sy++, out += W) {
        if (sy != sy0 && sy % SCALE) {   /* same logical row as the screen row above */
            if (simd) pie_copy128(out, out - W, rowbytes >> 4);
            else memcpy(out, out - W, rowbytes);
        } else {
            expand_row(out, s_band + (sy / SCALE - ty * TILE) * LWP + sx0 / SCALE, W);
        }
    }
    board_display_draw(sx0, sy0, sx1, sy1, dst);
    s_bi ^= 1;
    st.windows++;
    st.pixels += W * (sy1 - sy0);
}

static void render_frame(bool force)
{
    static uint32_t s_prev_vov = 0;
    uint32_t vov_gen = board_voice_overlay_gen();
    if (vov_gen != s_prev_vov) { s_prev_vov = vov_gen; force = true; }
    static const uint32_t zero = 0;
    int sent_before = st.windows;
    int64_t t0 = esp_timer_get_time();
    game_frame_begin();
    st.draw_us += esp_timer_get_time() - t0;
    for (int ty = 0; ty < TH; ty++) {
        band_t B = {s_band, ty * TILE, mini(LH, ty * TILE + TILE)};
        pie_fill128(s_band, &zero, sizeof(s_band) / 16);
        t0 = esp_timer_get_time();
        game_draw(&B);
        st.draw_us += esp_timer_get_time() - t0;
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
    while (1) {
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f;
        last = now;
        input_motion(&m);
        if (!s_paused) game_tick(now / 1e6f, dt, &m);
        st.tick_us += esp_timer_get_time() - now;
        /* brightness eases toward what the game wants (black when the game goes dark) */
        int want = s_bright_override >= 0 ? s_bright_override : game_brightness();
        bright += (want - bright) * fminf(1.0f, dt * 6);
        if (fabsf(want - bright) < 1) bright = (float)want;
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
            for (int ty = 0; ty < TH; ty++) {
                band_t B = {s_shot + ty * TILE * LWP, ty * TILE, mini(LH, ty * TILE + TILE)};
                memset(B.px, 0, LWP * TILE);
                game_draw(&B);
            }
            s_shot = NULL;
        }
        st.busy_us += esp_timer_get_time() - now;
        if (now > stat_at) {
            int f = st.frames ? st.frames : 1;
            s_fps = st.frames / 10.0f;
            s_cpu_ms = (st.busy_us - st.wait_us) / 1000.0f / f;
            ESP_LOGI(TAG, "%.1f fps | per frame: %.3f ms CPU (tick %.2f, draw %.2f), %.3f ms bus wait, %.1f windows, "
                     "%d px sent (%.1f%% of screen) | %d%% of frames sent nothing",
                     st.frames / 10.0f, s_cpu_ms, st.tick_us / 1000.0f / f, st.draw_us / 1000.0f / f,
                     st.wait_us / 1000.0f / f, (float)st.windows / f, st.pixels / f,
                     100.0f * st.pixels / f / (LCD_W * LCD_H), 100 * st.idle / f);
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
    s_free = xSemaphoreCreateCounting(2, 2);
    for (int i = 0; i < P_COUNT; i++) s_lut[i] = (uint16_t)((gfx_palette[i] >> 8) | (gfx_palette[i] << 8));
    size_t bytes = LCD_W * TILE_SCR * sizeof(uint16_t);
    for (int i = 0; i < 2; i++) {
        s_buf[i] = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!s_buf[i]) {
            ESP_LOGE(TAG, "no DMA memory for window buffers");
            return ESP_ERR_NO_MEM;
        }
    }
    gfx_init();
    esp_err_t err = board_display_init(bytes, on_flush_done, NULL);
    if (err != ESP_OK) return err;
    board_display_brightness(0);
    /* the game loop allocates nothing; check its stack with the console's "stacks" */
    xTaskCreatePinnedToCore(screen_task, "screen", 8192, NULL, 3, NULL, 1);
    return ESP_OK;
}

void screen_brightness_override(int level) { s_bright_override = level; }
void screen_pause(bool on) { s_paused = on; }
void screen_stats(float *fps, float *cpu_ms) { *fps = s_fps; *cpu_ms = s_cpu_ms; }

bool screen_snapshot(uint8_t *dst)
{
    s_shot = dst;
    for (int i = 0; i < 50 && s_shot; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_shot) { s_shot = NULL; return false; }
    return true;
}
