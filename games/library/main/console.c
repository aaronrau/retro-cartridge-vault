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
#include "input.h"
#include "lib.h"
#include "lib_int.h"
#include "net_esp.h"
#include "park_net_esp.h"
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
    uint16_t *buf = heap_caps_malloc((size_t)LWP * TH_ROWS * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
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
    printf("SHOT565 END %d %d\n", LW, LH);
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
    } else if (!strcmp(line, "park")) {
        lib_post_simple(EV_OPEN_MODE, 0, 0);
    } else if (!strcmp(line, "rides")) {
        lib_post_simple(EV_OPEN_MODE, 1, 0);
    } else if (!strcmp(line, "avatar")) {
        lib_post_simple(EV_OPEN_MODE, 2, 0);
    } else if (!strcmp(line, "party")) {
        lib_post_simple(EV_OPEN_MODE, 4, 0);
    } else if (!strcmp(line, "map")) {
        lib_post_simple(EV_OPEN_MODE, 6, 0);
    } else if (!strcmp(line, "menu")) {
        lib_post_simple(EV_OPEN_MODE, 14, 0);
    } else if (!strcmp(line, "imu")) {
        float acc[3] = {0}, gyr[3] = {0}, gx0 = 0, gy0 = 0, gz0 = 0;
        lib_motion_t m = {0};
        input_imu_raw(acc, gyr);
        bool ok = input_motion(&m);
        lib_gyro_get_neutral(&gx0, &gy0, &gz0);
        ESP_LOGI(TAG, "IMU valid=%d gyro_move=%s | acc=(%.2f,%.2f,%.2f)g gyr=(%.1f,%.1f,%.1f)dps | tilt=(%.2f,%.2f,%.2f) zero=(%.2f,%.2f,%.2f)",
                 (int)ok, lib_gyro_is_enabled() ? "ON" : "OFF",
                 acc[0], acc[1], acc[2], gyr[0], gyr[1], gyr[2], m.gx, m.gy, m.gz, gx0, gy0, gz0);
    } else if (!strcmp(line, "level")) {
        lib_gyro_level();
        ESP_LOGI(TAG, "gyro neutral angle re-leveled");
    } else if (sscanf(line, "gyro %f", &f[0]) == 1) {
        lib_gyro_set_enabled(f[0] != 0.0f);
        ESP_LOGI(TAG, "gyro movement -> %s", lib_gyro_is_enabled() ? "ON" : "OFF");
    } else if (sscanf(line, "tilt %f %f", &f[0], &f[1]) == 2) {
        lib_motion_t m = {.gx = f[0], .gy = f[1], .gz = 0.9f, .valid = true};
        lib_on_motion(&m);
        ESP_LOGI(TAG, "injected tilt gx=%.2f gy=%.2f", f[0], f[1]);
    } else if (!strcmp(line, "host")) {
        lib_park_host();
    } else if (!strcmp(line, "nearby")) {
        lib_park_join_nearby();
    } else if (sscanf(line, "code %15s", a) == 1) {
        ESP_LOGI(TAG, "joining park code '%s' -> %s", a, lib_park_join_code(a) ? "OK" : "BAD CODE");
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
    } else if (!strcmp(line, "osupdate")) {
        ESP_LOGI(TAG, "triggering 2-stage Wi-Fi Arcade OS self-update from server...");
        lib_post_simple(EV_NET_OS_UPDATE, 0, 0);
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
        vTaskDelay(pdMS_TO_TICKS(70));
        touch(EV_TOUCH_UP, f[0], f[1]);
    } else if (!strcmp(line, "boot")) {
        lib_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(70));
        lib_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "ptt long")) {
        ESP_LOGI(TAG, "sending 2.80s (52-chunk) long test PTT voice message over BLE GATT...");
        park_net_esp_send_long_test_voice();
    } else if (!strcmp(line, "ptt mic")) {
        ESP_LOGI(TAG, "recording 1.5s from REAL watch mic & sending over PTT...");
        lib_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(1500));
        lib_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "ptt test") || !strcmp(line, "ptt")) {
        ESP_LOGI(TAG, "sending 0.75s test PTT voice message over LAN + BLE GATT...");
        park_net_esp_send_test_voice();
    } else if (sscanf(line, "setav %31s %15s", a, b) >= 1) {
        cart_avatar_t av = L.avatar;
        av.registered = 1;
        if (!strcmp(a, "asian_m") || !strcmp(a, "east_asian_m")) {
            av.demo       = AV_DEMO_EAST_ASIAN;
            av.gender     = AV_GEN_MASC;
            av.skin       = AV_SKIN_PEACH;
            av.hair_style = AV_HAIR_SPIKY;
            av.hair_color = AV_HCOL_BLACK;
            av.body       = AV_BODY_AVERAGE;
            av.age        = AV_AGE_ADULT;
            av.outfit     = AV_OUTFIT_BLUE;
            av.accessory  = AV_ACC_NONE;
            snprintf(av.name, sizeof(av.name), "%.9s", b[0] ? b : "KENJI");
        } else if (!strcmp(a, "asian_f") || !strcmp(a, "east_asian_f")) {
            av.demo       = AV_DEMO_EAST_ASIAN;
            av.gender     = AV_GEN_FEM;
            av.skin       = AV_SKIN_PEACH;
            av.hair_style = AV_HAIR_LONG;
            av.hair_color = AV_HCOL_BLACK;
            av.body       = AV_BODY_SLIM;
            av.age        = AV_AGE_ADULT;
            av.outfit     = AV_OUTFIT_PINK;
            av.accessory  = AV_ACC_BOW;
            snprintf(av.name, sizeof(av.name), "%.9s", b[0] ? b : "MEI");
        } else if (!strncmp(a, "pet", 3)) {
            int bi = atoi(a + 3);
            if (bi < 0 || bi >= AV_PET_COUNT) bi = 0;
            cart_avatar_apply_pet(&av, (uint8_t)bi);
            snprintf(av.name, sizeof(av.name), "%.9s", b[0] ? b : cart_av_pet_label((uint8_t)bi));
        } else {
            ESP_LOGW(TAG, "usage: setav asian_m [NAME] | setav asian_f [NAME] | setav pet<0..11> [NAME]");
            return;
        }
        cart_avatar_sanitize(&av);
        plat_lock();
        L.avatar = av;
        L.av_edit = av;
        L.avatar_registered = true;
        park_link_set_local_avatar(&L.park, &av);
        plat_unlock();
        plat_avatar_save(&av);
        plat_park_notify(&L.park);
        ESP_LOGI(TAG, "setav -> '%s' demo=%u gen=%u skin=%u hair=%u outfit=%u acc=%u",
                 av.name, av.demo, av.gender, av.skin, av.hair_style, av.outfit, av.accessory);
    } else if (!strcmp(line, "peers")) {
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            const park_peer_t *p = &L.park.peers[i];
            if (!p->active) continue;
            ESP_LOGI(TAG, "peer[%d] id=0x%04X name=%s tier=%s party=%d pos=(%.0f,%.0f) world=(%.0f,%.0f) voice=%.1f",
                     i, (unsigned)p->node_id, p->avatar.name, park_transport_tag(p->transport),
                     (int)p->in_my_party, p->x, p->y, lib_peer_world_x(p), lib_peer_world_y(p), p->voice_t);
        }
    } else if (!strcmp(line, "pwr")) {
        lib_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "pwrhold")) {
        lib_post_simple(EV_PWR_HOLD, 0, 0);
    } else if (!strcmp(line, "lowpower") || !strcmp(line, "lp")) {
        lib_set_low_power(true);
        ESP_LOGI(TAG, "forced Arcade Low Power Mode (lp=%s, bright=%u, frame_ms=%d)",
                 lib_is_low_power() ? "ON" : "OFF", (unsigned)lib_brightness(), lib_frame_ms());
    } else if (!strcmp(line, "wake")) {
        lib_set_low_power(false);
        ESP_LOGI(TAG, "woke Arcade from Low Power Mode (lp=%s, bright=%u, frame_ms=%d)",
                 lib_is_low_power() ? "ON" : "OFF", (unsigned)lib_brightness(), lib_frame_ms());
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
        ESP_LOGI(TAG, "cmds: status | ver | imu | gyro <0|1> | level | park | menu | rides | avatar | party | map | host | nearby | code <XXXX-XXXX> | wifi <ssid> [pass] | server <url> | sync | install <idx> | play | ap | tap x y | boot | pwr | shot | fps | stacks");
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
