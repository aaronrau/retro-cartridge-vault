// NOVA WING USB-Serial-JTAG console for automated hardware testing, FPS profiling & 232x232 screenshots.
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "cart_voice.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "engine3d.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "screen.h"
#include "store.h"

static const char *TAG = "console";

static void b64_lines(const char *tag, const uint8_t *p, int bytes)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char line[8 + 256 + 2];
    int tl = (int)strlen(tag);
    for (int off = 0; off < bytes; off += 192) {
        int len = bytes - off < 192 ? bytes - off : 192, k = tl + 1;
        memcpy(line, tag, (size_t)tl);
        line[tl] = ' ';
        for (int i = 0; i < len; i += 3) {
            uint32_t v = ((uint32_t)p[off + i] << 16)
                       | (i + 1 < len ? ((uint32_t)p[off + i + 1] << 8) : 0u)
                       | (i + 2 < len ? (uint32_t)p[off + i + 2] : 0u);
            line[k++] = b64[(v >> 18) & 63];
            line[k++] = b64[(v >> 12) & 63];
            line[k++] = i + 1 < len ? b64[(v >> 6) & 63] : '=';
            line[k++] = i + 2 < len ? b64[v & 63] : '=';
        }
        line[k++] = '\n';
        usb_serial_jtag_write_bytes(line, (size_t)k, portMAX_DELAY);
    }
}

static void shot_dump(void)
{
    uint8_t *buf = heap_caps_malloc(LWP * NBANDS * BAND_H, MALLOC_CAP_SPIRAM);
    if (!buf || !screen_snapshot(buf)) {
        ESP_LOGW(TAG, "no snapshot");
        free(buf);
        return;
    }
    for (int y = 1; y < LH; y++) memmove(buf + y * LW, buf + y * LWP, LW);
    esp_log_level_set("*", ESP_LOG_NONE);
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(20));
    usb_serial_jtag_write_bytes("\n", 1, portMAX_DELAY);
    b64_lines("SHOT", buf, LW * LH);
    b64_lines("PAL", (const uint8_t *)e3d_palette, 256 * 2);
    static const char end_msg[] = "SHOT END 232 232\n";
    usb_serial_jtag_write_bytes(end_msg, sizeof(end_msg) - 1, portMAX_DELAY);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
}

static const char *const SET_NAMES[SET_COUNT_] = {"stage", "steer", "sound", "auto", "god", "boss", "roll", "bomb"};

static void run(char *line)
{
    char a[32] = "";
    float f[3] = {0};
    if (!strcmp(line, "status")) {
        char st[320];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (sscanf(line, "set %31s %f", a, &f[0]) == 2) {
        for (int i = 0; i < SET_COUNT_; i++) {
            if (!strcmp(a, SET_NAMES[i])) { game_post_simple(EV_SET, i, (int)f[0]); return; }
        }
        ESP_LOGW(TAG, "fields: stage steer sound auto god boss roll bomb");
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "novawing v%s", cartlib_running_version());
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        ESP_LOGW(TAG, "save erased; restarting");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
        vTaskDelay(pdMS_TO_TICKS(70));
        touch(EV_TOUCH_UP, f[0], f[1]);
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(70));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "pwrhold")) {
        game_post_simple(EV_PWR_HOLD, 0, 0);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (!strcmp(line, "fps")) {
        float fps, ms;
        screen_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU per frame (tris=%d); internal %u KB free (min %u KB), PSRAM %u KB",
                 fps, ms, e3d_stat_tris(),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    } else if (!strcmp(line, "stacks")) {
        static const char *const T[] = {"screen", "render0", "mixer", "speak", "input", "tilt", "console"};
        char b[200];
        int o = 0;
        for (int i = 0; i < (int)(sizeof(T) / sizeof(T[0])); i++) {
            TaskHandle_t h = xTaskGetHandle(T[i]);
            o += snprintf(b + o, sizeof(b) - (size_t)o, "%s %d  ", T[i], h ? (int)uxTaskGetStackHighWaterMark(h) : -1);
        }
        ESP_LOGI(TAG, "stack bytes never used: %s", b);
    } else if (line[0]) {
        ESP_LOGI(TAG, "commands: ver | status | set <k> <v> | tap x y | boot | pwr | pwrhold | shot | fps | stacks | library | wipe");
    }
}

static void console_task(void *arg)
{
    char line[160];
    int n = 0;
    while (1) {
        uint8_t c;
        if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
        if (c == '\r' || c == '\n') {
            line[n] = 0;
            run(line);
            n = 0;
        } else if (n < (int)sizeof(line) - 1) {
            line[n++] = (char)c;
        }
    }
}

void console_start(void)
{
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.tx_buffer_size = 4096;
    cfg.rx_buffer_size = 1024;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
    usb_serial_jtag_vfs_use_driver();
    xTaskCreatePinnedToCore(console_task, "console", 4096, NULL, 2, NULL, 0);
}
