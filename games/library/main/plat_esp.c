// ESP32-S3 platform bindings for Retro Cartridge Library OS.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "net_esp.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    ESP_LOGI("lib", "%s", b);
}

void plat_sfx(sfx_t s) { audio_sfx(s); }
void plat_set_volume_mode(int mode) { audio_set_mode(mode); }
void plat_lock(void) { portENTER_CRITICAL(&s_lock); }
void plat_unlock(void) { portEXIT_CRITICAL(&s_lock); }

void plat_net_sync(void) { net_esp_request_sync(); }
void plat_net_install(const lib_game_t *game) { net_esp_request_install(game); }
void plat_net_play_slot(void) { cartlib_launch_installed(); }
void plat_net_ap_start(void) { net_esp_ap_start(); }
void plat_net_ap_stop(void) { net_esp_ap_stop(); }
void plat_net_use_default_server(void) { net_esp_use_default_server(); }
void plat_net_find_lan(void) { net_esp_find_lan(); }
bool plat_net_is_default_server(const char *url) { return net_esp_is_default_server(url); }
void plat_net_scan(void) { net_esp_request_scan(); }
void plat_net_connect_wifi(const char *ssid, const char *pass) { net_esp_set_wifi(ssid, pass); }
bool plat_wifi_lookup(const char *ssid, char *pass_out, int pass_n)
{
    return cartlib_wifi_lookup(ssid, pass_out, pass_n > 0 ? (size_t)pass_n : 0);
}

bool plat_has_save(const char *game_id) { return cartlib_has_save(game_id); }
void plat_wipe_save(const char *game_id) { cartlib_wipe_save(game_id); }
void plat_power_off(void)
{
    net_esp_prepare_sleep();
    cartlib_power_off();
}
const char *plat_os_version(void) { return cartlib_running_version(); }

bool plat_battery_read(plat_battery_t *out)
{
    if (!out) return false;
    board_battery_t b;
    if (!board_battery_read(&b)) {
        out->valid = false;
        out->present = false;
        out->usb = false;
        out->charging = false;
        out->percent = -1;
        out->mv = 0;
        return false;
    }
    out->valid = b.valid;
    out->present = b.present;
    out->usb = b.usb;
    out->charging = b.charging;
    out->percent = b.percent;
    out->mv = b.mv;
    return true;
}

bool plat_storage_read(plat_storage_t *out)
{
    if (!out) return false;
    cartlib_storage_t s;
    if (!cartlib_storage_info(&s)) {
        out->valid = false;
        return false;
    }
    out->valid         = true;
    out->slot_total    = s.slot_total;
    out->slot_used     = s.slot_used;
    out->slot_free     = s.slot_free;
    out->factory_total = s.factory_total;
    out->factory_used  = s.factory_used;
    out->ota_slots     = s.ota_slots;
    return true;
}
