// Isekai Hero! USB-Serial-JTAG console (status, ver, fps, shot, ep, act, tap, boot, pwr, library).
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "cart_voice.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "gfx.h"
#include "screen.h"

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
            uint32_t v = ((uint32_t)p[off + i] << 16) |
                         (i + 1 < len ? ((uint32_t)p[off + i + 1] << 8) : 0) |
                         (i + 2 < len ? (uint32_t)p[off + i + 2] : 0);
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
    uint8_t *buf = heap_caps_malloc(LWP * TH_ROWS, MALLOC_CAP_SPIRAM);
    if (!buf || !screen_snapshot(buf)) { free(buf); return; }
    for (int y = 1; y < LH; y++) memmove(buf + y * LW, buf + y * LWP, LW);
    esp_log_level_set("*", ESP_LOG_NONE);
    vTaskDelay(pdMS_TO_TICKS(15));
    usb_serial_jtag_write_bytes("\n", 1, portMAX_DELAY);
    b64_lines("SHOT", buf, LW * LH);
    b64_lines("PAL", (const uint8_t *)gfx_palette, P_COUNT * 2);
    static const char END_LINE[] = "SHOT END 155 155\n";
    usb_serial_jtag_write_bytes(END_LINE, sizeof(END_LINE) - 1, portMAX_DELAY);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void run_cmd(char *line)
{
    int a = 0;
    float fx = 0, fy = 0;
    if (!strcmp(line, "status")) {
        char st[256];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "isekai v%s", cartlib_running_version());
    } else if (!strcmp(line, "fps")) {
        float fps = 0, ms = 0;
        screen_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU; internal %u KB free, PSRAM %u KB",
                 fps, ms,
                 heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (sscanf(line, "ep %d", &a) == 1) {
        game_post_simple(EV_CMD_EP, a, 0);
    } else if (sscanf(line, "act %d", &a) == 1) {
        game_post_simple(EV_CMD_INPUT, a, 0);
    } else if (sscanf(line, "tap %f %f", &fx, &fy) == 2) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = fx, .y = fy};
        game_post(&e);
        vTaskDelay(pdMS_TO_TICKS(60));
        e.type = EV_TOUCH_UP;
        game_post(&e);
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(60));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (sscanf(line, "mp %d", &a) == 1) {
        game_post_simple(EV_CMD_MP, a, 0);
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        game_save_now();
        cartlib_return_to_library();
    }
}

static void console_task(void *arg)
{
    (void)arg;
    usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 512, .tx_buffer_size = 512};
    if (!usb_serial_jtag_is_driver_installed()) usb_serial_jtag_driver_install(&cfg);
    char line[128];
    int n = 0;
    while (1) {
        uint8_t ch;
        if (usb_serial_jtag_read_bytes(&ch, 1, pdMS_TO_TICKS(100)) == 1) {
            if (ch == '\r' || ch == '\n') {
                if (n > 0) { line[n] = '\0'; run_cmd(line); n = 0; }
            } else if (n < (int)sizeof(line) - 1) {
                line[n++] = (char)ch;
            }
        }
    }
}

void console_start(void)
{
    xTaskCreatePinnedToCore(console_task, "ik_con", 4096, NULL, 2, NULL, 0);
}
