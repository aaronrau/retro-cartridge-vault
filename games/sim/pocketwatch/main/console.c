// POCKET WATCH USB-Serial-JTAG console (live time/date/tz/tide sync, tilt test, FPS, 464p RGB565 screenshots).
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "cart_voice.h"
#include "clock_astro.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "game_int.h"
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
    uint16_t *buf = heap_caps_malloc((size_t)LW * LH * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (!buf || !screen_snapshot(buf)) {
        ESP_LOGW(TAG, "no snapshot");
        free(buf);
        return;
    }
    esp_log_level_set("*", ESP_LOG_NONE);
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(20));
    usb_serial_jtag_write_bytes("\n", 1, portMAX_DELAY);
    b64_lines("SHOT565", (const uint8_t *)buf, LW * LH * 2);
    char end_msg[32];
    int elen = snprintf(end_msg, sizeof(end_msg), "SHOT565 END %d %d\n", LW, LH);
    usb_serial_jtag_write_bytes(end_msg, (size_t)elen, portMAX_DELAY);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void run(char *line)
{
    int v = 0, yr = 0, mo = 0, dy = 0, hr = 0, mn = 0, sc = 0;
    long long ep = 0;
    float f0 = 0, f1 = 0;

    if (!strcmp(line, "status")) {
        char st[256];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (sscanf(line, "epoch %lld", &ep) == 1) {
        game_set_utc_epoch((int64_t)ep, true);
        ESP_LOGI(TAG, "UTC epoch synced -> %lld", ep);
    } else if (sscanf(line, "settime %d-%d-%d %d:%d:%d", &yr, &mo, &dy, &hr, &mn, &sc) == 6) {
        int64_t u = astro_make_utc_epoch(yr, mo, dy, hr, mn, sc, W.save.tz_offset_min);
        game_set_utc_epoch(u, false);
        ESP_LOGI(TAG, "Local clock set -> %04d-%02d-%02d %02d:%02d:%02d", yr, mo, dy, hr, mn, sc);
    } else if (sscanf(line, "tz %d", &v) == 1) {
        game_set_tz_min(v);
        ESP_LOGI(TAG, "Timezone offset -> %+d min", v);
    } else if (sscanf(line, "tide %d", &v) == 1) {
        game_set_tide_off_min(v);
        ESP_LOGI(TAG, "Tide port offset -> %+d min", v);
    } else if (sscanf(line, "finish %d", &v) == 1) {
        if (v >= 0 && v < FINISH_COUNT) game_post_simple(EV_SET_FINISH, v, 0);
    } else if (sscanf(line, "speed %d", &v) == 1) {
        game_post_simple(EV_SET_SPEED, v & 3, 0);
    } else if (sscanf(line, "view %d", &v) == 1) {
        game_post_simple(EV_SET_VIEW, v ? 1 : 0, 0);
    } else if (sscanf(line, "tilt %f %f", &f0, &f1) == 2) {
        game_ev_t e = {.type = EV_SET_TILT, .x = f0, .y = f1};
        game_post(&e);
    } else if (sscanf(line, "bright %d", &v) == 1) {
        if (v >= 1 && v <= 5) {
            game_post_simple(EV_SET_BRIGHT, v - 1, 0);
            ESP_LOGI(TAG, "Brightness level -> %d/5", v);
        } else if (v >= 0 && v <= 255) {
            screen_set_brightness((uint8_t)v);
            ESP_LOGI(TAG, "Brightness raw -> %d/255", v);
        }
    } else if (!strcmp(line, "chrono")) {
        game_post_simple(EV_CHRONO, 0, 0);
    } else if (!strcmp(line, "reset")) {
        game_post_simple(EV_CHRONO, 1, 0);
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "pocketwatch v%s", cartlib_running_version());
    } else if (!strcmp(line, "fps")) {
        float fps = 0, cpu = 0;
        screen_stats(&fps, &cpu);
        ESP_LOGI(TAG, "%.1f fps | render %.2f ms | free int %u KB | free psram %u KB",
                 fps, cpu,
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    } else if (sscanf(line, "tap %f %f", &f0, &f1) == 2) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f0, .y = f1};
        game_post(&e);
        vTaskDelay(pdMS_TO_TICKS(50));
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
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        ESP_LOGI(TAG, "save wiped");
    } else if (!strcmp(line, "reboot")) {
        esp_restart();
    } else if (line[0]) {
        ESP_LOGW(TAG, "cmds: status | epoch <utc> | settime YYYY-MM-DD HH:MM:SS | tz <min> | tide <min> | finish <0-3> | speed <0-3> | view <0|1> | tilt <yaw> <pitch> | fps | shot | library");
    }
}

static void console_task(void *arg)
{
    (void)arg;
    usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 512, .tx_buffer_size = 512};
    if (usb_serial_jtag_driver_install(&cfg) == ESP_OK) {
        usb_serial_jtag_vfs_use_driver();
    }
    char buf[128];
    int n = 0;
    while (1) {
        uint8_t c;
        int r = usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(100));
        if (r <= 0) continue;
        if (c == '\r' || c == '\n') {
            if (n > 0) { buf[n] = 0; run(buf); n = 0; }
        } else if (n + 1 < (int)sizeof(buf)) {
            buf[n++] = (char)c;
        }
    }
}

void console_start(void)
{
    xTaskCreatePinnedToCore(console_task, "console", 4096, NULL, 2, NULL, 0);
}
