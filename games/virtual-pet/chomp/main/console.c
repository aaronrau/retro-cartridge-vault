// Tiny line console on the USB serial port, for testing without touching the board:
//   say <text>   speak text through the normal TTS path
//   press        hold the virtual talk button        release   let go of it
//   level        print the current mic level          state     dialog state + memory
//   imu          accelerometer reading and shake strength
//   pmu          power: USB, battery present / voltage / percent, PWR-key timing
//   hear <text>  feed SAM's rendering of text to the recognizer (loopback benchmark)
//   loader <n>   MultiNet weights: 0 = PSRAM, 1 = PSRAM + flash, 2 = flash
//   s2i <mode>   off | hybrid | compare  (speech-to-intent model next to MultiNet)
//   pcm <n>      followed by n raw int16 LE samples (16 kHz mono): played into the recognizer
//                as a button press, so the PC can test with any voice or recording
//   rec <ms>     record the board mic; sent back as "REC <base64>" lines, then "REC END <n>"
// The pet (game.c), for testing without hands:
//   pet                      status line              pet set <field> <v>   tummy fun zip stage ...
//   pet skip <s>             fast-forward the clock   pet wipe              erase the save and restart
//   speech <INTENT> [p]      as if MultiNet heard it  ev <NAME> [a] [b]     any game event
//   tap <x> <y>              touch (logical 0-154)    swipe <x0> <y0> <x1> <y1> [ms]
//   stroke <x> <y>           rub back and forth       hold <x> <y> <ms>
//   boot | pwr | pwrhold     the buttons              sfx <n>  bright <0-255|-1>  fps  touch  gyro
#include "console.h"
#include "board.h"
#include "cartlib.h"
#include "cart_voice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dialog.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "audio.h"
#include "esp_system.h"
#include "game.h"
#include "motion.h"
#include "sense.h"
#include "store.h"
#include "ui.h"
#include "voice.h"

static const char *TAG = "console";

/* bytes as "<tag> <base64>" lines of 256 characters */
static void b64_lines(const char *tag, const uint8_t *p, int bytes)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char line[8 + 256 + 2];
    int tl = strlen(tag);
    for (int off = 0; off < bytes; off += 192) {      /* 192 bytes -> 256 base64 chars */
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

static void rec_dump(int ms)
{
    int n;
    const int16_t *pcm;
    voice_rec(ms, NULL);
    vTaskDelay(pdMS_TO_TICKS(ms + 100));
    while (!(pcm = voice_rec(0, &n))) vTaskDelay(pdMS_TO_TICKS(20));
    b64_lines("REC", (const uint8_t *)pcm, n * 2);
    printf("REC END %d\n", n);
}

/* The frame the device is drawing, as palette indices (155 x 155), then the palette (RGB565). */
static void shot_dump(void)
{
    uint8_t *buf = heap_caps_malloc(LWP * TH_ROWS, MALLOC_CAP_SPIRAM);
    if (!buf || !ui_snapshot(buf)) {
        ESP_LOGW(TAG, "no snapshot");
        free(buf);
        return;
    }
    for (int y = 1; y < LH; y++) memmove(buf + y * LW, buf + y * LWP, LW);
    b64_lines("SHOT", buf, LW * LH);
    b64_lines("PAL", (const uint8_t *)gfx_palette, C_COUNT * 2);
    printf("SHOT END %d %d\n", LW, LH);
    free(buf);
}

static void pcm_receive(int n)
{
    int max;
    int16_t *buf = voice_pcm_buffer(&max);
    if (n <= 0 || n > max) {
        ESP_LOGE(TAG, "pcm: 1..%d samples", max);
        return;
    }
    uint8_t *p = (uint8_t *)buf;
    int want = n * 2, got = 0;
    while (got < want) {
        int r = usb_serial_jtag_read_bytes(p + got, want - got, pdMS_TO_TICKS(2000));
        if (r <= 0) break;
        got += r;
    }
    if (got < want) {
        ESP_LOGE(TAG, "pcm: timed out after %d of %d bytes", got, want);
        return;
    }
    voice_pcm_play(n);
}
static volatile bool s_virtual_press;
static volatile float s_mic_db = -120;

bool console_virtual_press(void) { return s_virtual_press; }
void console_report_mic_db(float db) { s_mic_db = db; }

static const char *const EV_NAMES[] = {
    "NONE", "TOUCH_DOWN", "TOUCH_MOVE", "TOUCH_UP", "BOOT_TAP", "LISTEN_START", "LISTEN_END", "SPEECH", "PWR_TAP",
    "PWR_HOLD", "HANDLED", "JIGGLE", "SHAKE_START", "SHAKE_END", "DROP", "ROCK", "FLIP", "SPIN", "SPIN_END", "BLOW",
    "CABLE", "SET", "SKIP",
};
static const char *const SET_NAMES[SET_COUNT_] = {
    "tummy", "fun", "zip", "stage", "naps", "pips", "bond", "mess", "food", "reset", "form", "wish", "dust", "plant",
    "game", "prank", "save", "visit", "antic", "trinket",
};

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
}

/* A finger from (x0,y0) to (x1,y1) over ms, a move every 16 ms. */
static void drag(float x0, float y0, float x1, float y1, int ms, bool lift)
{
    touch(EV_TOUCH_DOWN, x0, y0);
    int n = ms / 16 < 1 ? 1 : ms / 16;
    for (int i = 1; i <= n; i++) {
        vTaskDelay(pdMS_TO_TICKS(16));
        touch(EV_TOUCH_MOVE, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n);
    }
    if (lift) touch(EV_TOUCH_UP, x1, y1);
}

static bool pet_command(char *line)
{
    char a[32] = "", b[32] = "";
    float f[5] = {0};
    if (!strcmp(line, "pet")) {
        char st[400];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (sscanf(line, "pet set %31s %f", a, &f[0]) == 2) {
        for (int i = 0; i < SET_COUNT_; i++)
            if (!strcmp(a, SET_NAMES[i])) { game_post_simple(EV_SET, i, (int)f[0]); return true; }
        ESP_LOGW(TAG, "fields: tummy fun zip stage naps pips bond mess food reset form wish dust plant game prank save "
                      "visit antic trinket");
    } else if (sscanf(line, "pet skip %f", &f[0]) == 1) {
        game_post_simple(EV_SKIP, (int)f[0], 0);
    } else if (!strcmp(line, "ptt") || !strcmp(line, "ptt test")) {
        cart_voice_send_test();
    } else if (!strcmp(line, "library") || !strcmp(line, "lobby")) {
        cartlib_return_to_library();
    } else if (!strcmp(line, "ver")) {
        ESP_LOGI(TAG, "chomp v%s", cartlib_running_version());
    } else if (!strcmp(line, "pet wipe")) {
        store_wipe();
        ESP_LOGW(TAG, "save erased; restarting");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    } else if (sscanf(line, "speech %31s %f", a, &f[0]) >= 1) {
        int i = dialog_intent_find(a);
        if (i < 0) ESP_LOGW(TAG, "no intent %s", a);
        else {
            dialog_cand_t c = {.intent = i, .prob = f[0] > 0 ? f[0] : 0.9f, .phrase = dialog_phrase(i, 0)};
            dialog_result_t res;
            dialog_handle(&c, 1, &res);
            game_post_simple(EV_LISTEN_START, 0, 0);
            game_post_simple(EV_LISTEN_END, 1, 0);
            game_speech(res.intent, res.prob, res.heard, res.reply, 1200, -18);
        }
    } else if (sscanf(line, "ev %31s %f %f %f %f", a, &f[0], &f[1], &f[2], &f[3]) >= 1) {
        for (int i = 0; i < (int)(sizeof(EV_NAMES) / sizeof(EV_NAMES[0])); i++) {
            if (strcmp(a, EV_NAMES[i])) continue;
            game_ev_t e = {.type = (uint8_t)i, .a = (int16_t)f[0], .b = (int16_t)f[1], .x = f[2], .y = f[3]};
            game_post(&e);
            return true;
        }
        ESP_LOGW(TAG, "unknown event %s", a);
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        drag(f[0], f[1], f[0], f[1], 80, true);
    } else if (sscanf(line, "hold %f %f %f", &f[0], &f[1], &f[2]) == 3) {
        drag(f[0], f[1], f[0], f[1], (int)f[2], true);
    } else if (sscanf(line, "swipe %f %f %f %f %f", &f[0], &f[1], &f[2], &f[3], &f[4]) >= 4) {
        drag(f[0], f[1], f[2], f[3], f[4] > 0 ? (int)f[4] : 200, true);
    } else if (sscanf(line, "stroke %f %f", &f[0], &f[1]) == 2) {
        touch(EV_TOUCH_DOWN, f[0] - 12, f[1]);
        for (int k = 0; k < 4; k++) {   /* four slow passes of 24 px, 450 ms each */
            for (int i = 1; i <= 28; i++) {
                vTaskDelay(pdMS_TO_TICKS(16));
                float t = (float)i / 28, x = k % 2 ? f[0] + 12 - 24 * t : f[0] - 12 + 24 * t;
                touch(EV_TOUCH_MOVE, x, f[1]);
            }
        }
        touch(EV_TOUCH_UP, f[0] - 12, f[1]);
    } else if (!strcmp(line, "shot")) {
        shot_dump();
    } else if (!strcmp(line, "boot")) {
        game_post_simple(EV_BOOT_TAP, 0, 0);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
    } else if (!strcmp(line, "pwrhold")) {
        game_post_simple(EV_PWR_HOLD, 0, 0);
    } else if (sscanf(line, "sfx %f", &f[0]) == 1) {
        audio_sfx((sfx_t)(int)f[0]);
    } else if (sscanf(line, "bright %f", &f[0]) == 1) {
        ui_set_brightness_override((int)f[0]);
    } else if (!strcmp(line, "fps")) {
        float fps, ms;
        ui_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU per frame; internal %u KB free (min %u KB), PSRAM %u KB; stack hw: this %u",
                 fps, ms, heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, uxTaskGetStackHighWaterMark(NULL));
    } else if (!strcmp(line, "stacks")) {
        static const char *const T[] = {"ui", "mixer", "speak", "sense", "motion", "listen", "s2i", "console"};
        char b[200];
        int o = 0;
        for (int i = 0; i < 8; i++) {
            TaskHandle_t h = xTaskGetHandle(T[i]);
            o += snprintf(b + o, sizeof(b) - o, "%s %d  ", T[i], h ? (int)uxTaskGetStackHighWaterMark(h) : -1);
        }
        ESP_LOGI(TAG, "stack bytes never used: %s", b);
    } else if (!strcmp(line, "touch")) {
        int x, y, n;
        bool down;
        sense_last_touch(&x, &y, &down, &n);
        ESP_LOGI(TAG, "touch: last (%d,%d) screen = (%d,%d) logical, %s, %d touches", x, y, x / 3, y / 3,
                 down ? "down" : "up", n);
        uint8_t r[10];
        if (sense_probe(r))
            ESP_LOGI(TAG, "touch raw: %02X %02X %02X %02X %02X | count %d, ack 0x%02X | %02X %02X %02X", r[0], r[1], r[2],
                     r[3], r[4], r[5] & 0x7F, r[6], r[7], r[8], r[9]);
    } else if (!strcmp(line, "gyro")) {
        float gx, gy, gz;
        game_motion_t m;
        motion_get_gyro(&gx, &gy, &gz);
        motion_state(&m);
        ESP_LOGI(TAG, "gyro %.0f %.0f %.0f dps | game: g (%.2f,%.2f,%.2f) lin (%.2f,%.2f) wz %.0f shake %.2f", gx, gy, gz,
                 m.gx, m.gy, m.gz, m.lx, m.ly, m.wz, m.shake);
    } else {
        (void)b;
        return false;
    }
    return true;
}

static void run(char *line)
{
    if (pet_command(line)) {
        return;
    } else if (!strncmp(line, "say ", 4)) {
        audio_say(line + 4, VOICE_NORMAL);
    } else if (!strcmp(line, "press")) {
        s_virtual_press = true;
    } else if (!strcmp(line, "release")) {
        s_virtual_press = false;
    } else if (!strncmp(line, "hear ", 5)) {
        voice_inject(line + 5);
    } else if (!strncmp(line, "loader ", 7)) {
        voice_set_loader(atoi(line + 7));
    } else if (!strncmp(line, "s2i ", 4)) {
        const char *m = line + 4;
        voice_set_s2i_mode(!strcmp(m, "off") ? VOICE_S2I_OFF : !strcmp(m, "compare") ? VOICE_S2I_COMPARE : VOICE_S2I_HYBRID);
        ESP_LOGI(TAG, "s2i mode: %s", m);
    } else if (!strncmp(line, "pcm ", 4)) {
        pcm_receive(atoi(line + 4));
    } else if (!strncmp(line, "rec ", 4)) {
        rec_dump(atoi(line + 4));
    } else if (!strncmp(line, "flush ", 6)) {      /* flush <noise amplitude> [peek] */
        voice_set_flush(atoi(line + 6), strstr(line, "peek") != NULL);
    } else if (!strcmp(line, "imu")) {
        float ax, ay, az, sh;
        motion_get(&ax, &ay, &az, &sh);
        ESP_LOGI(TAG, "accel x %.2f y %.2f z %.2f g, shake %.2f g RMS", ax, ay, az, sh);
    } else if (!strcmp(line, "pmu")) {
        board_power_log();
    } else if (!strcmp(line, "level")) {
        ESP_LOGI(TAG, "mic level %.1f dBFS", s_mic_db);
    } else if (!strcmp(line, "state")) {
        ESP_LOGI(TAG, "dialog state '%s', free PSRAM %u KB, internal %u KB (min %u KB)", dialog_state(),
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                 heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
    } else if (line[0]) {
        ESP_LOGI(TAG, "commands: say <text> | hear <text> | pcm <n> | rec <ms> | s2i off|hybrid|compare | loader <0-2> | "
                 "press | release | level | state | imu | gyro | pmu | pet [set|skip|wipe] | speech <INTENT> | "
                 "ev <NAME> | tap | swipe | stroke | hold | boot | pwr | pwrhold | sfx | bright | fps | touch");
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
    cfg.tx_buffer_size = 4096;      /* default 256 B refuses whole "REC" lines */
    cfg.rx_buffer_size = 4096;      /* PC audio arrives in bulk */
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
    usb_serial_jtag_vfs_use_driver();
    xTaskCreatePinnedToCore(console_task, "console", 4096, NULL, 2, NULL, 0);
}
