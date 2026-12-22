// USB-Serial-JTAG console for Retro Cartridge Library OS (Wi-Fi setup, sync, OTA install, screenshots).
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "cartlib.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "lib.h"
#include "net_esp.h"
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
    b64_lines("PAL", (const uint8_t *)gfx_palette, P_COUNT * 2);
    printf("SHOT END %d %d\n", LW, LH);
    fflush(stdout);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void touch(ev_type_t t, float x, float y)
{
    lib_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    lib_post(&e);
}

static void run(char *line)
{
    char a[104] = "", b[64] = "";
    float f[2] = {0};

    if (!strcmp(line, "status")) {
        char st[320];
        lib_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "library v%s", cartlib_running_version());
    } else if (!strcmp(line, "storage")) {
        cartlib_storage_t st = {0};
        if (cartlib_storage_info(&st)) {
            ESP_LOGI(TAG, "slot: total=%lu KB (%.2f MB), used=%lu KB, free=%lu KB (%.2f MB), ota_slots=%u | factory: %lu/%lu KB",
                     (unsigned long)(st.slot_total / 1024u), (float)st.slot_total / 1048576.0f,
                     (unsigned long)(st.slot_used / 1024u),
                     (unsigned long)(st.slot_free / 1024u), (float)st.slot_free / 1048576.0f,
                     (unsigned)st.ota_slots,
                     (unsigned long)(st.factory_used / 1024u), (unsigned long)(st.factory_total / 1024u));
        } else {
            ESP_LOGW(TAG, "storage info unavailable");
        }
    } else if (!strcmp(line, "power")) {
        board_power_log();
    } else if (!strcmp(line, "scan")) {
        net_esp_request_scan();
    } else if (!strcmp(line, "sync")) {
        lib_post_simple(EV_NET_SYNC, 0, 0);
    } else if (!strcmp(line, "play")) {
        lib_post_simple(EV_NET_PLAY, 0, 0);
    } else if (!strcmp(line, "ap")) {
        lib_post_simple(EV_NET_AP_TOGGLE, 0, 0);
    } else if (sscanf(line, "wifi %63s %63s", a, b) == 2) {
        ESP_LOGI(TAG, "setting Wi-Fi SSID='%s'...", a);
        net_esp_set_wifi(a, b);
    } else if (sscanf(line, "wifi %63s", a) == 1) {
        ESP_LOGI(TAG, "setting open Wi-Fi SSID='%s'...", a);
        net_esp_set_wifi(a, "");
    } else if (!strcmp(line, "server default")) {
        ESP_LOGI(TAG, "resetting server to default...");
        net_esp_use_default_server();
    } else if (sscanf(line, "server %95s", a) == 1) {
        ESP_LOGI(TAG, "setting server='%s'...", a);
        net_esp_set_server(a);
    } else if (sscanf(line, "install %f", &f[0]) == 1) {
        lib_post_simple(EV_NET_INSTALL, (int)f[0], 0);
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
        vTaskDelay(pdMS_TO_TICKS(70));
        touch(EV_TOUCH_UP, f[0], f[1]);
    } else if (!strcmp(line, "boot")) {
        lib_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(70));
        lib_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        lib_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "pwrhold")) {
        lib_post_simple(EV_PWR_HOLD, 0, 0);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (!strcmp(line, "fps")) {
        float fps, ms;
        screen_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU; internal %u KB free (min %u KB), PSRAM %u KB",
                 fps, ms,
                 heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    } else if (!strcmp(line, "stacks")) {
        static const char *const T[] = {"screen", "mixer", "input", "console", "net_lib"};
        char out[200];
        int o = 0;
        for (int i = 0; i < (int)(sizeof(T) / sizeof(T[0])); i++) {
            TaskHandle_t h = xTaskGetHandle(T[i]);
            o += snprintf(out + o, sizeof(out) - (size_t)o, "%s %d  ",
                          T[i], h ? (int)uxTaskGetStackHighWaterMark(h) : -1);
        }
        ESP_LOGI(TAG, "stack bytes free: %s", out);
    } else if (line[0]) {
        ESP_LOGI(TAG, "cmds: status | ver | wifi <ssid> [pass] | server <url> | sync | install <idx> | play | ap | tap x y | boot | pwr | shot | fps | stacks");
    }
}

static void console_task(void *arg)
{
    (void)arg;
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
