// A line console on the USB serial port, for testing without hands:
//   status                    the game's status line     set <field> <v>   cash mult heat job steer sound car wipe god
//   warp <tx> <ty>            put the player on a tile   wipe              erase the save and restart
//   tap <x> <y>               touch (logical 0-154)      hold <x> <y> <ms>
//   down <x> <y> | move <x> <y> | up                     drive <deg> <ms> [mag 0-1]  steer toward deg (0 = right)
//   boot | boothold <ms> | pwr | pwrhold                 the buttons
//   shot                      the frame as SHOT/PAL lines (tools/shot.py)
//   fps | stacks | imu | touch | pmu | sfx <n> | bright <0-255|-1> | pause <0|1> | say <text>
#include "console.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "board.h"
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
#include "input.h"
#include "screen.h"
#include "store.h"

static const char *TAG = "console";

/* bytes as "<tag> <base64>" lines of 256 characters */
static void b64_lines(const char *tag, const uint8_t *p, int bytes)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char line[8 + 256 + 2];
    int tl = strlen(tag);
    for (int off = 0; off < bytes; off += 192) {
        int len = bytes - off < 192 ? bytes - off : 192, k = tl + 1;
        memcpy(line, tag, tl);
        line[tl] = ' ';
        for (int i = 0; i < len; i += 3) {
            uint32_t v = p[off + i] << 16 | (i + 1 < len ? p[off + i + 1] << 8 : 0) | (i + 2 < len ? p[off + i + 2] : 0);
            line[k++] = b64[v >> 18 & 63];
            line[k++] = b64[v >> 12 & 63];
            line[k++] = i + 1 < len ? b64[v >> 6 & 63] : '=';
            line[k++] = i + 2 < len ? b64[v & 63] : '=';
        }
        line[k++] = '\n';
        usb_serial_jtag_write_bytes(line, k, portMAX_DELAY);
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
    b64_lines("SHOT", buf, LW * LH);
    b64_lines("PAL", (const uint8_t *)gfx_palette, P_COUNT * 2);
    printf("SHOT END %d %d\n", LW, LH);
    free(buf);
}

static const char *const SET_NAMES[SET_COUNT_] = {"cash", "mult", "heat", "job", "steer", "sound", "car", "wipe", "god"};

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
}

static void run(char *line)
{
    char a[32] = "";
    float f[4] = {0};
    int n;
    if (!strcmp(line, "status")) {
        char st[400];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (sscanf(line, "set %31s %f", a, &f[0]) == 2) {
        for (int i = 0; i < SET_COUNT_; i++)
            if (!strcmp(a, SET_NAMES[i])) { game_post_simple(EV_SET, i, (int)f[0]); return; }
        ESP_LOGW(TAG, "fields: cash mult heat job steer sound car wipe god");
    } else if (sscanf(line, "warp %f %f", &f[0], &f[1]) == 2) {
        game_post_simple(EV_WARP, (int)f[0], (int)f[1]);
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "ringroad v%s", cartlib_running_version());
    } else if (!strcmp(line, "wipe")) {
        store_wipe();
        ESP_LOGW(TAG, "save erased; restarting");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
        vTaskDelay(pdMS_TO_TICKS(80));
        touch(EV_TOUCH_UP, f[0], f[1]);
    } else if (sscanf(line, "hold %f %f %f", &f[0], &f[1], &f[2]) == 3) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
        vTaskDelay(pdMS_TO_TICKS((int)f[2]));
        touch(EV_TOUCH_UP, f[0], f[1]);
    } else if (sscanf(line, "down %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0], f[1]);
    } else if (sscanf(line, "move %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_MOVE, f[0], f[1]);
    } else if (!strcmp(line, "up")) {
        touch(EV_TOUCH_UP, LC, LC);
    } else if ((n = sscanf(line, "drive %f %f %f", &f[0], &f[1], &f[2])) >= 2) {
        float ang = f[0] * 3.14159265f / 180, mag = n >= 3 ? f[2] : 1, r = 9 + mag * 42;
        float x = LC + cosf(ang) * r, y = LC + sinf(ang) * r;
        touch(EV_TOUCH_DOWN, x, y);
        for (int t = 0; t < (int)f[1]; t += 50) {
            vTaskDelay(pdMS_TO_TICKS(50));
            touch(EV_TOUCH_MOVE, x, y);
        }
        touch(EV_TOUCH_UP, x, y);
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(80));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (sscanf(line, "boothold %f", &f[0]) == 1) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        vTaskDelay(pdMS_TO_TICKS((int)f[0]));
        game_post_simple(EV_BOOT_UP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "pwrhold")) {
        game_post_simple(EV_PWR_HOLD, 0, 0);
    } else if (!strcmp(line, "mp host")) {
        game_post_simple(EV_MP, MP_CMD_HOST, 0);
    } else if (!strcmp(line, "mp join")) {
        game_post_simple(EV_MP, MP_CMD_JOIN, 0);
    } else if (!strcmp(line, "mp auto")) {
        game_post_simple(EV_MP, MP_CMD_AUTO, 0);
    } else if (!strcmp(line, "mp off")) {
        game_post_simple(EV_MP, MP_CMD_OFF, 0);
    } else if (!strcmp(line, "mp meet")) {
        game_post_simple(EV_MP, MP_CMD_MEET, 0);
    } else if (!strcmp(line, "mp honk")) {
        game_post_simple(EV_MP, MP_CMD_HONK, 0);
    } else if (sscanf(line, "mp mode %f", &f[0]) == 1) {
        game_post_simple(EV_MP, MP_CMD_MODE, (int)f[0]);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (sscanf(line, "sfx %f", &f[0]) == 1) {
        audio_sfx((sfx_t)(int)f[0]);
    } else if (sscanf(line, "bright %f", &f[0]) == 1) {
        screen_brightness_override((int)f[0]);
    } else if (sscanf(line, "pause %f", &f[0]) == 1) {
        screen_pause(f[0] != 0);
    } else if (!strncmp(line, "say ", 4)) {
        audio_say(line + 4);
    } else if (!strcmp(line, "fps")) {
        float fps, ms;
        screen_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU per frame; internal %u KB free (min %u KB), PSRAM %u KB", fps, ms,
                 heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    } else if (!strcmp(line, "stacks")) {
        static const char *const T[] = {"screen", "mixer", "speak", "input", "tilt", "console", "nimble_host"};
        char b[200];
        int o = 0;
        for (int i = 0; i < (int)(sizeof(T) / sizeof(T[0])); i++) {
            TaskHandle_t h = xTaskGetHandle(T[i]);
            o += snprintf(b + o, sizeof(b) - o, "%s %d  ", T[i], h ? (int)uxTaskGetStackHighWaterMark(h) : -1);
        }
        ESP_LOGI(TAG, "stack bytes never used: %s", b);
    } else if (!strcmp(line, "imu")) {
        float ax, ay, az;
        game_motion_t m;
        input_accel(&ax, &ay, &az);
        input_motion(&m);
        ESP_LOGI(TAG, "accel %.2f %.2f %.2f g | screen gravity (%.2f, %.2f, %.2f)", ax, ay, az, m.gx, m.gy, m.gz);
        float wx, wy, wz, bias;
        input_gyro(&wx, &wy, &wz, &bias);
        char st[400];
        game_status(st, sizeof(st));
        const char *w = strstr(st, "wheel=");
        ESP_LOGI(TAG, "gyro %.1f %.1f %.1f dps, z bias %.2f, turn rate %.1f dps | %s", wx, wy, wz, bias,
                 m.wz * 57.2958f, w ? w : "");
    } else if (!strcmp(line, "touch")) {
        int x, y, c;
        bool down;
        input_last_touch(&x, &y, &down, &c);
        ESP_LOGI(TAG, "touch: last (%d,%d) screen = (%d,%d) logical, %s, %d touches", x, y, x / 3, y / 3,
                 down ? "down" : "up", c);
    } else if (!strcmp(line, "prof")) {   /* where the drawing time goes since the last "prof" */
        extern uint32_t draw_prof_us[8];
        static const char *const N[] = {"ground", "sprites", "trees", "buildings", "hud", "ring"};
        char b[200];
        int o = 0;
        for (int i = 0; i < 6; i++) o += snprintf(b + o, sizeof(b) - o, "%s %lu  ", N[i], (unsigned long)draw_prof_us[i] / 1000);
        memset(draw_prof_us, 0, sizeof(draw_prof_us));
        ESP_LOGI(TAG, "draw ms since last prof: %s", b);
    } else if (!strcmp(line, "pmu")) {
        board_power_log();
    } else if (line[0]) {
        ESP_LOGI(TAG, "commands: status | set <field> <v> | warp <tx> <ty> | wipe | tap | hold | down | move | up | "
                 "drive <deg> <ms> [mag] | boot | boothold <ms> | pwr | pwrhold | shot | fps | stacks | imu | touch | "
                 "pmu | sfx <n> | bright <v> | pause <0|1> | say <text>");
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
