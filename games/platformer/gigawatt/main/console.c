// GigaWatt USB-Serial-JTAG console for automated testing, snapshots & live BLE control.
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "cartlib.h"
#include "cart_voice.h"
#include "driver/usb_serial_jtag.h"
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
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(20));
    usb_serial_jtag_write_bytes("\n", 1, portMAX_DELAY);
    b64_lines("SHOT", buf, LW * LH);
    b64_lines("PAL", (const uint8_t *)gfx_palette, P_COUNT * 2);
    printf("SHOT END %d %d\n", LW, LH);
    fflush(stdout);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static const char *const SET_NAMES[SET_COUNT_] = {
    "stage", "ctrl", "sound", "hero", "outfit", "secret", "power", "mpmode", "god", "posx", "posy"
};

static void run(char *line)
{
    char a[32] = "";
    float f[2] = {0};
    if (!strcmp(line, "status")) {
        char st[320];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (sscanf(line, "set %31s %f", a, &f[0]) == 2) {
        for (int i = 0; i < SET_COUNT_; i++)
            if (!strcmp(a, SET_NAMES[i])) { game_post_simple(EV_SET, i, (int)f[0]); return; }
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "gigawatt v%s", cartlib_running_version());
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f[0], .y = f[1]};
        game_post(&e);
        vTaskDelay(pdMS_TO_TICKS(70));
        e.type = EV_TOUCH_UP;
        game_post(&e);
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(70));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "mp off")) {
        game_post_simple(EV_MP, MP_CMD_OFF, 0);
    } else if (!strcmp(line, "mp auto")) {
        game_post_simple(EV_MP, MP_CMD_AUTO, 0);
    } else if (!strcmp(line, "mp host")) {
        game_post_simple(EV_MP, MP_CMD_HOST, 0);
    } else if (!strcmp(line, "mp join")) {
        game_post_simple(EV_MP, MP_CMD_JOIN, 0);
    } else if (!strcmp(line, "mp start")) {
        game_post_simple(EV_MP, MP_CMD_START, -1);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (!strcmp(line, "reboot")) {
        esp_restart();
    }
}

static void console_task(void *arg)
{
    (void)arg;
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.rx_buffer_size = 256;
    cfg.tx_buffer_size = 512;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) { vTaskDelete(NULL); return; }

    char line[128];
    int n = 0;
    while (1) {
        uint8_t c;
        if (usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(200)) <= 0) continue;
        if (c == '\r' || c == '\n') {
            if (n > 0) {
                line[n] = 0;
                run(line);
                n = 0;
            }
        } else if (n < (int)sizeof(line) - 1) {
            line[n++] = (char)c;
        }
    }
}

void console_start(void)
{
    xTaskCreatePinnedToCore(console_task, "console", 4096, NULL, 2, NULL, 0);
}
