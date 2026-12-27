// VENT BUDDY USB-Serial-JTAG debug console for live emotion telemetry, simulation & screenshots.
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
#include "mic_esp.h"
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
    b64_lines("PAL", (const uint8_t *)vb_palette, 256 * 2);
    static const char end_msg[] = "SHOT END 232 232\n";
    usb_serial_jtag_write_bytes(end_msg, sizeof(end_msg) - 1, portMAX_DELAY);
    esp_log_level_set("*", ESP_LOG_INFO);
    free(buf);
}

static void run(char *line)
{
    char a[32] = "";
    int v = 0;
    float f0 = 0, f1 = 0;
    if (!strcmp(line, "status")) {
        char st[384];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (!strcmp(line, "feat")) {
        float fv[EMO_FEAT_DIM];
        if (mic_get_features(fv)) {
            char fbuf[640];
            int pos = snprintf(fbuf, sizeof(fbuf), "FEAT:");
            for (int i = 0; i < EMO_FEAT_DIM && pos < (int)sizeof(fbuf) - 16; i++) {
                pos += snprintf(fbuf + pos, sizeof(fbuf) - (size_t)pos, "%s%.4f", i ? "," : " ", fv[i]);
            }
            ESP_LOGI(TAG, "%s", fbuf);
        } else {
            ESP_LOGW(TAG, "FEAT: none");
        }
    } else if (sscanf(line, "emo %31s", a) == 1) {
        static const char *const EN[EMO_COUNT] = {"quiet", "calm", "happy", "stressed", "angry", "sad"};
        for (int i = 0; i < EMO_COUNT; i++) {
            if (!strcmp(a, EN[i])) { game_post_simple(EV_SIM_EMO, i, 50); return; }
        }
        ESP_LOGW(TAG, "emotions: quiet calm happy stressed angry sad");
    } else if (sscanf(line, "trick %d", &v) == 1) {
        game_post_simple(EV_TRICK, v, 0);
    } else if (!strcmp(line, "trick")) {
        game_post_simple(EV_TRICK, -1, 0);
    } else if (sscanf(line, "sens %d", &v) == 1) {
        mic_set_sens(v);
    } else if (sscanf(line, "preset %d", &v) == 1) {
        emo_algo_cfg_t c;
        emo_algo_preset((algo_preset_t)(v & 3), &c);
        mic_set_algo_cfg(&c);
        game_post_simple(EV_SET_PRESET, v & 3, 0);
    } else if (!strcmp(line, "rezero")) {
        mic_reset_baseline();
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "ventbuddy v%s", cartlib_running_version());
    } else if (!strcmp(line, "fps")) {
        float fps = 0, cpu = 0, dsp = 0;
        screen_stats(&fps, &cpu);
        mic_stats(&dsp);
        ESP_LOGI(TAG, "%.1f fps | render %.2f ms | voice DSP %.2f ms/32ms | free int %u KB",
                 fps, cpu, dsp, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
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
    } else if (!strncmp(line, "rec", 3)) {
        int ms = 3000, ch = 0;
        sscanf(line + 3, "%d %d", &ms, &ch);
        if (ms < 200) ms = 200;
        if (ms > 6000) ms = 6000;
        int nsamp = (ms * EMO_SR) / 1000;
        int16_t *pcm = heap_caps_malloc((size_t)nsamp * sizeof(int16_t), MALLOC_CAP_SPIRAM);
        if (!pcm) {
            ESP_LOGE(TAG, "REC ERR no psram");
        } else {
            int got = mic_capture_pcm(pcm, nsamp, ch);
            esp_log_level_set("*", ESP_LOG_NONE);
            fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(10));
            usb_serial_jtag_write_bytes("\n", 1, portMAX_DELAY);
            b64_lines("PCM", (const uint8_t *)pcm, got * 2);
            char endb[64];
            int el = snprintf(endb, sizeof(endb), "PCM END %d %d\n", got, ch);
            usb_serial_jtag_write_bytes(endb, (size_t)el, portMAX_DELAY);
            esp_log_level_set("*", ESP_LOG_INFO);
            free(pcm);
        }
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        ESP_LOGI(TAG, "save wiped");
    } else if (!strcmp(line, "reboot")) {
        esp_restart();
    } else if (line[0]) {
        ESP_LOGW(TAG, "cmds: status | emo <name> | trick [1-32] | preset [0-3] | sens <0-2> | rezero | fps | shot | library");
    }
}

static void console_task(void *arg)
{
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
