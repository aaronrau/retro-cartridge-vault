// PAW POUNCE USB-Serial-JTAG debug console for telemetry, testing & screenshots.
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
    b64_lines("PAL", (const uint8_t *)pp_palette, 256 * 2);
    static const char end_msg[] = "SHOT END 232 232\n";
    usb_serial_jtag_write_bytes(end_msg, sizeof(end_msg) - 1, portMAX_DELAY);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void run(char *line)
{
    float f0 = 0, f1 = 0;
    if (!strcmp(line, "status")) {
        char st[256];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (!strcmp(line, "hit")) {
        game_post_simple(EV_SIM_HIT, 0, 0);
    } else if (!strcmp(line, "call")) {
        game_post_simple(EV_SIM_CALL, 0, 0);
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "pawpounce v%s", cartlib_running_version());
    } else if (!strcmp(line, "fps")) {
        float fps = 0, cpu = 0;
        screen_stats(&fps, &cpu);
        ESP_LOGI(TAG, "%.1f fps | render %.2f ms | free int %u KB",
                 fps, cpu, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    } else if (sscanf(line, "tap %f %f", &f0, &f1) == 2) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f0, .y = f1};
        game_post(&e);
        vTaskDelay(pdMS_TO_TICKS(45));
        e.type = EV_TOUCH_UP;
        game_post(&e);
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(50));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        ESP_LOGI(TAG, "save wiped");
    } else if (!strcmp(line, "reboot")) {
        esp_restart();
    } else if (!strcmp(line, "help") || !strcmp(line, "?")) {
        ESP_LOGI(TAG, "cmds: status | fps | hit | call | tap x y | boot | pwr | shot | ver | library | wipe | reboot");
    }
}

static void console_task(void *arg)
{
    usb_serial_jtag_driver_config_t cfg = {.tx_buffer_size = 1024, .rx_buffer_size = 512};
    usb_serial_jtag_driver_install(&cfg);
    usb_serial_jtag_vfs_use_driver();
    char line[128];
    int n = 0;
    while (1) {
        uint8_t c;
        if (usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(200)) != 1) continue;
        if (c == '\r' || c == '\n') {
            line[n] = 0;
            if (n > 0) run(line);
            n = 0;
        } else if (c == 8 || c == 127) {
            if (n > 0) n--;
        } else if (c >= 32 && c < 127 && n < (int)sizeof(line) - 1) {
            line[n++] = (char)c;
        }
    }
}

void console_start(void)
{
    xTaskCreatePinnedToCore(console_task, "console", 4096, NULL, 2, NULL, 0);
}
