// Host simulator platform stubs for Retro Amusement Park Library OS.
#include "plat.h"
#include "lib.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern double host_t;
bool host_play_called = false;
bool host_installing = false;
int  host_sync_count = 0;
int  host_poweroff_count = 0;
int  host_avatar_saves = 0;
int  host_relay_pokes = 0;
int  host_handoff_saves = 0;
int  host_ptt_sends = 0;
bool host_ptt_recording = false;
int  host_voice_replays = 0;
int  host_voice_deletes = 0;
int  host_os_updates = 0;
lib_game_t host_inst_game;
lib_os_update_t host_inst_os;
static char s_mock_os_ver[16] = "2.1.0";

void host_set_os_version(const char *ver)
{
    snprintf(s_mock_os_ver, sizeof(s_mock_os_ver), "%.15s", ver ? ver : "2.1.0");
}

static cart_avatar_t s_mock_avatar;
static bool          s_mock_avatar_set = false;

void host_reset_avatar(bool registered)
{
    cart_avatar_default(&s_mock_avatar);
    s_mock_avatar.registered = registered ? 1 : 0;
    s_mock_avatar_set = registered;
}

void plat_log(const char *fmt, ...)
{
    printf("[%6.2f] ", host_t);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

void plat_sfx(sfx_t s) { (void)s; }
void plat_set_volume_mode(int mode) { (void)mode; }
void plat_lock(void) {}
void plat_unlock(void) {}
void *plat_psram_calloc(size_t n, size_t sz) { return calloc(n, sz); }

void plat_net_sync(void) { host_sync_count++; plat_log("sync requested (#%d)", host_sync_count); }

void plat_net_install(const lib_game_t *game)
{
    if (!game) return;
    host_installing = true;
    host_inst_game = *game;
    plat_log("OTA install started: %s v%s", game->id, game->ver);
    lib_on_install_progress(INST_DOWNLOAD, game->size * 68 / 100, game->size, "FLASHING CART...");
}

void plat_net_install_os(const lib_os_update_t *upd)
{
    host_installing = true;
    host_os_updates++;
    if (upd) host_inst_os = *upd;
    uint32_t sz = (upd && upd->size) ? upd->size : 1325000u;
    plat_log("Arcade OS Wi-Fi OTA update started: v%s (%u B, #%d)",
             (upd && upd->ver[0]) ? upd->ver : "latest", (unsigned)sz, host_os_updates);
    lib_on_install_progress(INST_DOWNLOAD, sz * 64 / 100, sz, "DOWNLOADING OS...");
}

void plat_net_play_slot(void)
{
    host_play_called = true;
    plat_log("booting active ride cartridge slot!");
}

void plat_net_ap_start(void) { plat_log("SoftAP RETROCART-SETUP started"); }
void plat_net_ap_stop(void)  { plat_log("SoftAP stopped"); }
void plat_net_use_default_server(void) { plat_log("switched server -> Vercel Cloud default"); }
void plat_net_find_lan(void) { plat_log("searching LAN for local server IP"); }
bool plat_net_is_default_server(const char *url)
{
    return url && strstr(url, ".vercel.app") != NULL;
}

void plat_net_scan(void)
{
    plat_log("scanning nearby 2.4GHz Wi-Fi networks");
    lib_wifi_ap_t aps[5] = {
        {.ssid = "HOME-WIFI",       .rssi = -46, .locked = true,  .saved = true},
        {.ssid = "RETROCART-VAULT", .rssi = -52, .locked = true,  .saved = true},
        {.ssid = "COFFEE-SHOP",     .rssi = -64, .locked = false, .saved = false},
        {.ssid = "PHONE-HOTSPOT",   .rssi = -71, .locked = true,  .saved = false},
        {.ssid = "STUDIO-2G",       .rssi = -78, .locked = true,  .saved = false},
    };
    lib_on_wifi_scan(aps, 5);
}

bool host_defer_wifi_join = false;
static char s_pending_ssid[33];

void host_complete_wifi_join(bool ok, const char *err_msg)
{
    lib_net_status_t st = {0};
    st.wifi = ok ? WIFI_CONNECTED : WIFI_ERROR;
    st.synced = ok;
    snprintf(st.ssid, sizeof(st.ssid), "%.32s", s_pending_ssid);
    if (ok) snprintf(st.ip, sizeof(st.ip), "192.168.1.99");
    else snprintf(st.err, sizeof(st.err), "%.31s", err_msg ? err_msg : "BAD PASSWORD");
    snprintf(st.server_url, sizeof(st.server_url), "https://retro-cartridge-vault.vercel.app");
    lib_on_net_status(&st);
}

void plat_net_connect_wifi(const char *ssid, const char *pass)
{
    plat_log("joining Wi-Fi '%s' (pass len=%d)", ssid ? ssid : "", pass ? (int)strlen(pass) : 0);
    snprintf(s_pending_ssid, sizeof(s_pending_ssid), "%.32s", ssid ? ssid : "");
    if (!host_defer_wifi_join) {
        host_complete_wifi_join(true, NULL);
    }
}

bool plat_wifi_lookup(const char *ssid, char *pass_out, int pass_n)
{
    if (!ssid) return false;
    if (!strcmp(ssid, "HOME-WIFI") || !strcmp(ssid, "RETROCART-VAULT")) {
        if (pass_out && pass_n > 0) snprintf(pass_out, (size_t)pass_n, "savedpass");
        return true;
    }
    return false;
}

static bool s_mock_save[6] = {true, false, true, false, true, false};
static int mock_idx(const char *id)
{
    if (!id) return -1;
    if (!strcmp(id, "monvale")) return 0;
    if (!strcmp(id, "minigp")) return 1;
    if (!strcmp(id, "ringroad")) return 2;
    if (!strcmp(id, "lamplight")) return 3;
    if (!strcmp(id, "chomp")) return 4;
    if (!strcmp(id, "gigawatt")) return 5;
    return -1;
}
bool plat_has_save(const char *game_id)
{
    int i = mock_idx(game_id);
    return i >= 0 ? s_mock_save[i] : false;
}
void plat_wipe_save(const char *game_id)
{
    int i = mock_idx(game_id);
    if (i >= 0) s_mock_save[i] = false;
    plat_log("wiped save partition for %s", game_id ? game_id : "?");
}

bool plat_avatar_load(cart_avatar_t *out)
{
    if (!out) return false;
    if (s_mock_avatar_set) {
        *out = s_mock_avatar;
        return true;
    }
    cart_avatar_default(out);
    return false;
}

void plat_avatar_save(const cart_avatar_t *in)
{
    if (!in) return;
    s_mock_avatar = *in;
    s_mock_avatar.registered = 1;
    s_mock_avatar_set = true;
    host_avatar_saves++;
    plat_log("saved registered avatar '%s' dna=0x%08lX (#%d)",
             s_mock_avatar.name, (unsigned long)cart_avatar_pack(&s_mock_avatar), host_avatar_saves);
}

uint16_t plat_node_id(void) { return 0x4201u; }
void plat_park_notify(const park_link_t *pl) { (void)pl; }
void plat_park_request_relay(void) { host_relay_pokes++; }
void plat_ptt_start(void)
{
    host_ptt_recording = true;
    plat_log("PTT recording started (non-power BOOT button held)");
}
void plat_ptt_stop_and_send(const park_link_t *pl)
{
    if (host_ptt_recording) {
        host_ptt_recording = false;
        host_ptt_sends++;
        plat_log("PTT voice clip sent (#%d, peers=%d)", host_ptt_sends, pl ? pl->nearby_count : 0);
    }
}
uint8_t plat_ptt_level(void) { return host_ptt_recording ? 168u : 0u; }
void plat_voice_replay(void)
{
    host_voice_replays++;
    plat_log("replaying saved voice clip (#%d)", host_voice_replays);
}
void plat_voice_delete(void)
{
    host_voice_deletes++;
    plat_log("deleted saved voice clip (#%d)", host_voice_deletes);
}
void plat_party_handoff_save(const park_link_t *pl, const char *game_id)
{
    host_handoff_saves++;
    plat_log("saved 10P party handoff for '%s' (players=%d code=%s)",
             game_id ? game_id : "", pl ? pl->party_count : 1, pl ? pl->local.room_code : "");
}

void plat_power_off(void)
{
    host_poweroff_count++;
    plat_log("device powered off (#%d; next PWR press boots Park Library)", host_poweroff_count);
}
const char *plat_os_version(void) { return s_mock_os_ver; }

static plat_battery_t s_mock_bat = {
    .valid = true, .present = true, .usb = false, .charging = false, .percent = 82, .mv = 4020,
};
void host_set_battery(int pct, bool charging, bool usb, bool present)
{
    s_mock_bat.valid = true;
    s_mock_bat.present = present;
    s_mock_bat.usb = usb;
    s_mock_bat.charging = charging;
    s_mock_bat.percent = pct;
    s_mock_bat.mv = present ? (3300 + (pct < 0 ? 0 : pct) * 850 / 100) : 0;
}
bool plat_battery_read(plat_battery_t *out)
{
    if (!out) return false;
    *out = s_mock_bat;
    return true;
}

static plat_storage_t s_mock_sto = {
    .valid = true,
    .slot_total = 0xA00000,
    .slot_used  = 766912,
    .slot_free  = 0xA00000 - 766912,
    .factory_total = 0x180000,
    .factory_used  = 1180000,
    .ota_slots  = 1,
};
bool plat_storage_read(plat_storage_t *out)
{
    if (!out) return false;
    *out = s_mock_sto;
    return true;
}
