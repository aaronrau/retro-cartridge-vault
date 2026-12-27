// ESP32-S3 platform bindings for Retro Amusement Park Library OS.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "net_esp.h"
#include "park_net_esp.h"
#include "cart_voice_codec.h"

static StaticSemaphore_t s_mtx_buf;
static SemaphoreHandle_t s_mtx = NULL;
static portMUX_TYPE      s_init_mux = portMUX_INITIALIZER_UNLOCKED;

static inline void ensure_mtx(void)
{
    if (!s_mtx) {
        portENTER_CRITICAL(&s_init_mux);
        if (!s_mtx) s_mtx = xSemaphoreCreateRecursiveMutexStatic(&s_mtx_buf);
        portEXIT_CRITICAL(&s_init_mux);
    }
}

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
void plat_lock(void)
{
    ensure_mtx();
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
}
void plat_unlock(void)
{
    if (s_mtx) xSemaphoreGiveRecursive(s_mtx);
}
void *plat_psram_calloc(size_t n, size_t sz)
{
    void *p = heap_caps_calloc(n, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = calloc(n, sz);
    return p;
}

void plat_net_sync(void) { net_esp_request_sync(); }
void plat_net_install(const lib_game_t *game) { net_esp_request_install(game); }
void plat_net_install_os(const lib_os_update_t *upd) { net_esp_request_os_update(upd); }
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

bool plat_avatar_load(cart_avatar_t *out) { return cartlib_get_avatar(out); }
void plat_avatar_save(const cart_avatar_t *in) { cartlib_set_avatar(in); }
uint16_t plat_node_id(void) { return cartlib_node_id(); }
void plat_park_notify(const park_link_t *pl) { park_net_esp_notify_state(pl); }
void plat_park_request_relay(void) { park_net_esp_request_relay_now(); }

void plat_ptt_start(void) { audio_ptt_start(); }
void plat_ptt_stop_and_send(const park_link_t *pl)
{
    (void)pl;
    uint8_t *buf = heap_caps_malloc(VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(VOICE_MAX_ADPCM);
    size_t n = audio_ptt_stop(buf, buf ? VOICE_MAX_ADPCM : 0);
    if (buf && n > 0) {
        park_net_esp_send_voice(buf, n);
    }
    free(buf);
}
uint8_t plat_ptt_level(void) { return audio_ptt_level(); }
void    plat_voice_replay(void) { (void)audio_voice_replay(); }
void    plat_voice_delete(void) { audio_voice_delete(); }

void plat_party_handoff_save(const park_link_t *pl, const char *game_id)
{
    if (!pl) return;
    cart_party_handoff_t h;
    memset(&h, 0, sizeof(h));
    h.active     = pl->local.in_party;
    h.is_host    = pl->local.is_host;
    h.transport  = pl->active_tier;
    h.local_slot = pl->local_slot;
    h.room_id    = pl->local.room_id;
    h.host_ipv4  = pl->target_ipv4 ? pl->target_ipv4 : (pl->local.pub_ipv4 ? pl->local.pub_ipv4 : pl->local.lan_ipv4);
    h.host_port  = pl->target_port ? pl->target_port : PARK_UDP_PORT_BASE;
    snprintf(h.room_code, sizeof(h.room_code), "%s", pl->local.room_code);
    if (game_id) snprintf(h.target_game, sizeof(h.target_game), "%.23s", game_id);

    int n = 0;
    h.members[n].node_id    = pl->local.node_id;
    h.members[n].avatar_dna = cart_avatar_pack(&pl->local.avatar);
    snprintf(h.members[n].name, sizeof(h.members[n].name), "%s", pl->local.avatar.name);
    h.members[n].slot      = pl->local_slot;
    h.members[n].transport = pl->active_tier;
    n++;

    for (int i = 0; i < PARK_MAX_PLAYERS - 1 && n < PARK_MAX_PLAYERS; i++) {
        const park_peer_t *p = &pl->peers[i];
        if (!p->active || (pl->local.in_party && !p->in_my_party)) continue;
        h.members[n].node_id    = p->node_id;
        h.members[n].avatar_dna = cart_avatar_pack(&p->avatar);
        snprintf(h.members[n].name, sizeof(h.members[n].name), "%s", p->avatar.name);
        h.members[n].slot      = p->slot;
        h.members[n].transport = p->transport;
        n++;
    }
    h.count = (uint8_t)n;
    cartlib_set_party_handoff(&h);
}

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
