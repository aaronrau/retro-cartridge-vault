// NEON STRAY — USB-Serial-JTAG Debug & Voice Command Test Console.
#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "screen.h"

static const char *TAG = "console";

static voice_cmd_t parse_cmd_word(const char *w)
{
    if (!strcmp(w, "left"))    return VCMD_LEFT;
    if (!strcmp(w, "right"))   return VCMD_RIGHT;
    if (!strcmp(w, "up"))      return VCMD_UP;
    if (!strcmp(w, "down"))    return VCMD_DOWN;
    if (!strcmp(w, "run"))     return VCMD_RUN;
    if (!strcmp(w, "walk"))    return VCMD_WALK;
    if (!strcmp(w, "stop"))    return VCMD_STOP;
    if (!strcmp(w, "come"))    return VCMD_COME;
    if (!strcmp(w, "jump"))    return VCMD_JUMP_UP;
    if (!strcmp(w, "jumpdown"))return VCMD_JUMP_DOWN;
    if (!strcmp(w, "meow"))    return VCMD_MEOW;
    if (!strcmp(w, "sleep"))   return VCMD_SLEEP;
    if (!strcmp(w, "wake"))    return VCMD_WAKE;
    if (!strcmp(w, "sit"))     return VCMD_SIT;
    if (!strcmp(w, "groom"))   return VCMD_GROOM;
    if (!strcmp(w, "play"))    return VCMD_PLAY;
    if (!strcmp(w, "scratch")) return VCMD_SCRATCH;
    if (!strcmp(w, "greet"))   return VCMD_GREET;
    if (!strcmp(w, "explore")) return VCMD_EXPLORE;
    if (!strcmp(w, "praise"))  return VCMD_PRAISE;
    return VCMD_NONE;
}

static void run(char *line)
{
    char a[32] = "";
    float f[2] = {0};

    if (!strcmp(line, "status")) {
        char st[256];
        game_status(st, sizeof(st));
        ESP_LOGI(TAG, "%s", st);
    } else if (!strcmp(line, "fps")) {
        float fps = 0, ms = 0;
        screen_stats(&fps, &ms);
        ESP_LOGI(TAG, "%.1f fps, %.2f ms CPU | int %u KB (min %u KB) | psram %u KB",
                 fps, ms,
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    } else if (sscanf(line, "say %31s", a) == 1) {
        voice_cmd_t vc = parse_cmd_word(a);
        if (vc != VCMD_NONE) {
            game_post_simple(EV_VOICE_CMD, (int)vc, 99);
            ESP_LOGI(TAG, "injected voice cmd '%s' -> %s", a, voice_cmd_label(vc));
        } else {
            ESP_LOGW(TAG, "unknown say cmd '%s' (left/right/up/down/run/walk/stop/come/jump/jumpdown/meow/sleep/wake/sit/groom/play/scratch/greet/explore/praise)", a);
        }
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        game_ev_t d = {.type = EV_TOUCH_DOWN, .x = f[0], .y = f[1]};
        game_ev_t u = {.type = EV_TOUCH_UP,   .x = f[0], .y = f[1]};
        game_post(&d);
        vTaskDelay(pdMS_TO_TICKS(60));
        game_post(&u);
    } else if (!strcmp(line, "library")) {
        cartlib_return_to_library();
    } else if (line[0]) {
        ESP_LOGI(TAG, "cmds: status | fps | say <cmd> | tap <x> <y> | library");
    }
}

static void console_task(void *arg)
{
    (void)arg;
    char line[128];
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
    cfg.tx_buffer_size = 2048;
    cfg.rx_buffer_size = 512;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
    usb_serial_jtag_vfs_use_driver();
    xTaskCreatePinnedToCore(console_task, "console", 3584, NULL, 2, NULL, 0);
}
