// Retro Cartridge Library Wi-Fi + SoftAP Portal + UDP Discovery + HTTP Catalog + Streaming SHA-256 OTA.
#include "net_esp.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "park_net_esp.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "mbedtls/sha256.h"
#include "nvs.h"

static const char *TAG = "net_esp";

#define WIFI_CONNECTED_BIT     BIT0
#define WIFI_FAIL_BIT          BIT1
#define AP_SSID                "RETROCART-SETUP"
#define AUTO_SYNC_INTERVAL_US  (15LL * 1000000LL)  /* Silent automatic catalog refresh every 15 s */
#define AUTO_RETRY_INTERVAL_US (6LL  * 1000000LL)  /* Fast retry if initial sync failed */
#define AUTO_WIFI_RETRY_US     (15LL * 1000000LL)  /* Auto-reconnect Wi-Fi if router returns */

typedef enum {
    CMD_CONNECT_AND_SYNC = 1,
    CMD_USER_JOIN,
    CMD_SYNC,
    CMD_INSTALL,
    CMD_INSTALL_OS,
    CMD_AP_START,
    CMD_AP_STOP,
    CMD_FIND_LAN,
    CMD_SCAN,
} net_cmd_type_t;

typedef struct {
    char     id[24];
    char     ver[16];
    uint32_t size;
    char     sha256[65];
    char     bin_path[64];
} net_install_t;

typedef struct {
    net_cmd_type_t type;
    net_install_t  inst;
    char           ssid[33];
    char           pass[65];
} net_cmd_t;

static EventGroupHandle_t s_ev;
static QueueHandle_t      s_cmd_q;
static esp_netif_t       *s_sta_netif;
static esp_netif_t       *s_ap_netif;
static httpd_handle_t     s_httpd;
static int                s_retry_n;
static volatile bool      s_ap_active;
static TaskHandle_t       s_dns_task;
static lib_wifi_ap_t      s_scan_aps[LIB_MAX_SCAN];
static uint8_t            s_scan_ch[LIB_MAX_SCAN];
static int                s_scan_n;
static char               s_last_ch_ssid[33];
static uint8_t            s_last_ch;

static cartlib_net_t      s_cfg;
static lib_net_status_t   s_st;
static char               s_mac[18];
static int64_t            s_last_sync_us;
static int64_t            s_last_wifi_try_us;
static volatile bool      s_waiting_sta;
static volatile bool      s_scanning;
static volatile bool      s_stopping;
static volatile uint8_t   s_last_disc_reason;
static volatile uint32_t  s_conn_gen;
static volatile uint32_t  s_active_gen;
static volatile uint8_t   s_pinned_ch;
static volatile bool      s_bad_pass_sticky;

static void push_status(void)
{
    snprintf(s_st.ssid, sizeof(s_st.ssid), "%.32s", s_cfg.ssid);
    snprintf(s_st.server_url, sizeof(s_st.server_url), "%.95s", s_cfg.server_url);
    lib_on_net_status(&s_st);
    park_net_esp_set_network(s_st.wifi == WIFI_CONNECTED, s_st.ip, s_cfg.server_url);
}

static void refresh_slot_info(void)
{
    cartlib_installed_t ci;
    lib_slot_t sl = {0};
    if (cartlib_get_installed(&ci) && ci.valid) {
        sl.valid = true;
        snprintf(sl.id, sizeof(sl.id), "%.23s", ci.id);
        snprintf(sl.ver, sizeof(sl.ver), "%.15s", ci.version);
        sl.slot = ci.slot;
    }
    lib_on_slot(&sl);
}

static uint8_t lookup_hint_channel(const char *ssid)
{
    if (!ssid || !ssid[0]) return 0;
    for (int i = 0; i < s_scan_n; i++) {
        if (!strcmp(s_scan_aps[i].ssid, ssid) && s_scan_ch[i] >= 1 && s_scan_ch[i] <= 13)
            return s_scan_ch[i];
    }
    if (s_last_ch >= 1 && s_last_ch <= 13 && !strcmp(s_last_ch_ssid, ssid))
        return s_last_ch;
    return 0;
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (s_stopping) return;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (!s_ap_active && !s_scanning && s_cfg.ssid[0] && s_active_gen == s_conn_gen)
            esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_active_gen != s_conn_gen) return; /* Superseded by a newer user join */
        wifi_event_sta_disconnected_t *disc = (wifi_event_sta_disconnected_t *)data;
        uint8_t reason = disc ? disc->reason : 0;
        s_last_disc_reason = reason;
        s_st.ip[0] = '\0';
        if (s_scanning || s_ap_active) {
            /* Intentional disconnect for Wi-Fi scan or SoftAP portal: do NOT auto-reconnect! */
            xEventGroupSetBits(s_ev, WIFI_FAIL_BIT);
            return;
        }
        if (s_pinned_ch != 0) {
            /* Channel hint failed (e.g. AP moved channel): widen immediately to all-channel scan */
            s_pinned_ch = 0;
            wifi_config_t cur = {0};
            if (esp_wifi_get_config(WIFI_IF_STA, &cur) == ESP_OK) {
                cur.sta.channel = 0;
                cur.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
                esp_wifi_set_config(WIFI_IF_STA, &cur);
            }
        }
        bool auth_fail = (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                          reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE ||
                          reason == WIFI_REASON_ASSOC_FAIL);
        int max_retries = (reason == WIFI_REASON_NO_AP_FOUND || auth_fail) ? 1 : 2;
        ESP_LOGW(TAG, "Wi-Fi disconnected from '%s' (reason=%u, retry=%d/%d)",
                 s_cfg.ssid, (unsigned)reason, s_retry_n, max_retries);
        if (s_cfg.ssid[0] && s_retry_n < max_retries) {
            s_retry_n++;
            s_st.wifi = WIFI_CONNECTING;
            push_status();
            esp_wifi_connect();
        } else {
            s_st.wifi = WIFI_ERROR;
            if (reason == WIFI_REASON_NO_AP_FOUND) {
                snprintf(s_st.err, sizeof(s_st.err), "NO AP FOUND");
            } else if (auth_fail) {
                snprintf(s_st.err, sizeof(s_st.err), "BAD PASSWORD");
            } else {
                snprintf(s_st.err, sizeof(s_st.err), "WIFI ERR %u", (unsigned)reason);
            }
            push_status();
            xEventGroupSetBits(s_ev, WIFI_FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        if (s_active_gen != s_conn_gen) return; /* Ignore stale DHCP IP from superseded Wi-Fi */
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        snprintf(s_st.ip, sizeof(s_st.ip), IPSTR, IP2STR(&ev->ip_info.ip));
        wifi_ap_record_t ap = {0};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && ap.primary >= 1 && ap.primary <= 13) {
            snprintf(s_last_ch_ssid, sizeof(s_last_ch_ssid), "%.32s", s_cfg.ssid);
            s_last_ch = ap.primary;
        }
        s_retry_n = 0;
        s_last_disc_reason = 0;
        s_bad_pass_sticky = false;
        s_st.wifi = WIFI_CONNECTED;
        s_st.err[0] = '\0';
        ESP_LOGI(TAG, "Wi-Fi connected to '%s'! IP=%s (ch=%u)", s_cfg.ssid, s_st.ip, (unsigned)s_last_ch);
        push_status();
        xEventGroupSetBits(s_ev, WIFI_CONNECTED_BIT);
        /* If Wi-Fi reconnected asynchronously outside start_sta_and_sync, trigger immediate sync! */
        if (!s_waiting_sta && s_cmd_q) {
            net_cmd_t c = {.type = CMD_SYNC};
            xQueueSend(s_cmd_q, &c, 0);
        }
    }
}

/* --- UDP LAN Auto-Discovery (port 8089: "RETROCART?" -> "RETROCART http://...") --- */
static bool discover_server_udp(char *out_url, size_t out_n)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) return false;
    int bc = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &bc, sizeof(bc));
    struct timeval tv = {.tv_sec = 0, .tv_usec = 850000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct sockaddr_in dst = {0};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(CARTLIB_UDP_PORT);
    dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);

    const char *req = "RETROCART?";
    sendto(sock, req, strlen(req), 0, (struct sockaddr *)&dst, sizeof(dst));

    char buf[160];
    struct sockaddr_in from = {0};
    socklen_t flen = sizeof(from);
    int r = recvfrom(sock, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &flen);
    close(sock);
    if (r <= 0) return false;
    buf[r] = '\0';
    if (strncmp(buf, "RETROCART ", 10) != 0) return false;
    char *url = buf + 10;
    while (*url == ' ') url++;
    char *end = url + strlen(url);
    while (end > url && (end[-1] == '\r' || end[-1] == '\n' || end[-1] == ' ')) *--end = '\0';
    if (strncmp(url, "http://", 7) != 0) return false;
    snprintf(out_url, out_n, "%.95s", url);
    ESP_LOGI(TAG, "UDP discovered Retro Cartridge Server: %s", out_url);
    return true;
}

/* --- HTTP Helpers --- */
typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} http_buf_t;

static esp_err_t on_http_data(esp_http_client_event_t *evt)
{
    http_buf_t *b = (http_buf_t *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA && b && b->buf && evt->data_len > 0) {
        size_t avail = (b->cap > b->len + 1) ? (b->cap - b->len - 1) : 0;
        size_t take = ((size_t)evt->data_len < avail) ? (size_t)evt->data_len : avail;
        if (take > 0) {
            memcpy(b->buf + b->len, evt->data, take);
            b->len += take;
            b->buf[b->len] = '\0';
        }
    }
    return ESP_OK;
}

static void uppercase_trim(char *dst, size_t n, const char *src)
{
    if (!n) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t o = 0;
    for (; *src && o + 1 < n; src++) {
        unsigned char c = (unsigned char)*src;
        dst[o++] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : (char)c;
    }
    dst[o] = '\0';
}

static void normalize_server_url(char *dst, size_t n, const char *raw)
{
    if (!n) return;
    if (!raw) { snprintf(dst, n, "%s", CARTLIB_DEFAULT_SERVER); return; }
    while (*raw == ' ' || *raw == '\t') raw++;
    if (!raw[0]) { snprintf(dst, n, "%s", CARTLIB_DEFAULT_SERVER); return; }

    char tmp[112];
    if (!strncmp(raw, "http://", 7) || !strncmp(raw, "https://", 8)) {
        snprintf(tmp, sizeof(tmp), "%s", raw);
    } else if (strchr(raw, ':')) {
        snprintf(tmp, sizeof(tmp), "http://%s", raw);
    } else if (strstr(raw, ".vercel.app")) {
        snprintf(tmp, sizeof(tmp), "https://%s", raw);
    } else {
        snprintf(tmp, sizeof(tmp), "http://%s:8088", raw);
    }
    size_t len = strlen(tmp);
    while (len > 0 && (tmp[len - 1] == '/' || tmp[len - 1] == ' ' || tmp[len - 1] == '\r' || tmp[len - 1] == '\n'))
        tmp[--len] = '\0';
    snprintf(dst, n, "%.95s", tmp);
}

static uint32_t fnv1a_id(const char *s)
{
    uint32_t h = 2166136261u;
    if (!s) return h;
    for (; *s; s++) {
        h ^= (uint8_t)*s;
        h *= 16777619u;
    }
    return h;
}

static bool fetch_catalog_from(const char *base_url)
{
    char url[160];
    snprintf(url, sizeof(url), "%s/api/device/catalog.json", base_url);

    size_t body_cap = 65536;
    char *body = heap_caps_malloc(body_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!body) {
        body_cap = 16384;
        body = malloc(body_cap);
    }
    if (!body) return false;
    body[0] = '\0';
    http_buf_t hb = {.buf = body, .len = 0, .cap = body_cap};

    esp_http_client_config_t hc = {
        .url = url,
        .timeout_ms = 9000,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .max_redirection_count = 5,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_http_data,
        .user_data = &hb,
    };
    esp_http_client_handle_t cl = esp_http_client_init(&hc);
    if (!cl) { free(body); return false; }
    esp_err_t err = esp_http_client_perform(cl);
    int code = esp_http_client_get_status_code(cl);
    esp_http_client_cleanup(cl);

    if (err != ESP_OK || code != 200 || hb.len == 0) {
        ESP_LOGW(TAG, "catalog fetch %s failed: err=%s code=%d", url, esp_err_to_name(err), code);
        free(body);
        return false;
    }

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        ESP_LOGW(TAG, "catalog JSON parse error");
        return false;
    }

    cJSON *arr = cJSON_GetObjectItem(root, "games");
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(root);
        return false;
    }

    lib_game_t *list = heap_caps_calloc(LIB_MAX_GAMES, sizeof(lib_game_t),
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!list) list = calloc(LIB_MAX_GAMES, sizeof(lib_game_t));
    if (!list) { cJSON_Delete(root); return false; }
    int count = 0;

    cJSON *it = NULL;
    cJSON_ArrayForEach(it, arr) {
        if (count >= LIB_MAX_GAMES) break;
        cJSON *jid   = cJSON_GetObjectItem(it, "id");
        cJSON *jname = cJSON_GetObjectItem(it, "name");
        cJSON *jver  = cJSON_GetObjectItem(it, "ver");
        if (!cJSON_IsString(jid) || !cJSON_IsString(jname) || !cJSON_IsString(jver)) continue;

        lib_game_t *g = &list[count];
        snprintf(g->id, sizeof(g->id), "%.23s", jid->valuestring);
        uppercase_trim(g->name, sizeof(g->name), jname->valuestring);
        snprintf(g->ver, sizeof(g->ver), "%.15s", jver->valuestring);

        cJSON *jgen = cJSON_GetObjectItem(it, "genre");
        uppercase_trim(g->genre, sizeof(g->genre), cJSON_IsString(jgen) ? jgen->valuestring : "RETRO GAME");

        cJSON *jsz = cJSON_GetObjectItem(it, "size");
        g->size = cJSON_IsNumber(jsz) ? (uint32_t)jsz->valuedouble : 0;

        cJSON *jsha = cJSON_GetObjectItem(it, "sha256");
        if (cJSON_IsString(jsha)) snprintf(g->sha256, sizeof(g->sha256), "%.64s", jsha->valuestring);

        cJSON *jbin = cJSON_GetObjectItem(it, "bin");
        if (cJSON_IsString(jbin)) snprintf(g->bin_path, sizeof(g->bin_path), "%.63s", jbin->valuestring);
        else snprintf(g->bin_path, sizeof(g->bin_path), "/api/games/%s.bin", g->id);

        uint32_t h = fnv1a_id(g->id);
        cJSON *jsh = cJSON_GetObjectItem(it, "shell");
        g->shell = (cJSON_IsNumber(jsh) && jsh->valueint >= 0)
                 ? (uint8_t)(jsh->valueint & 7) : (uint8_t)(h & 7u);

        cJSON *jic = cJSON_GetObjectItem(it, "icon");
        if (cJSON_IsNumber(jic) && jic->valueint >= 1 && jic->valueint < 21) {
            g->icon = (uint8_t)jic->valueint;
        } else {
            /* Omitted, >=21, or legacy server default 0 on non-monvale games -> unique procedural arcade art! */
            g->icon = LIB_ICON_AUTO;
        }

        /* Complete built-in game art map (fixes legacy Vercel icon wrapping on pingpong/hamstersky/ventbuddy/pawpounce!) */
        if (!strcmp(g->id, "monvale"))           { g->shell = 0; g->icon = 0; }
        else if (!strcmp(g->id, "minigp"))       { g->shell = 1; g->icon = 1; }
        else if (!strcmp(g->id, "ringroad"))     { g->shell = 2; g->icon = 2; }
        else if (!strcmp(g->id, "lamplight"))    { g->shell = 3; g->icon = 3; }
        else if (!strcmp(g->id, "chomp"))        { g->shell = 4; g->icon = 4; }
        else if (!strcmp(g->id, "gigawatt"))     { g->shell = 5; g->icon = 5; }
        else if (!strcmp(g->id, "cryptrush"))    { g->shell = 6; g->icon = 6; }
        else if (!strcmp(g->id, "warpdrift"))    { g->shell = 7; g->icon = 7; }
        else if (!strcmp(g->id, "nightheist"))   { g->shell = 5; g->icon = 8; }
        else if (!strcmp(g->id, "isekai"))       { g->shell = 1; g->icon = 9; }
        else if (!strcmp(g->id, "novawing"))     { g->shell = 2; g->icon = 10; }
        else if (!strcmp(g->id, "botanica"))     { g->shell = 3; g->icon = 11; }
        else if (!strcmp(g->id, "discodrop"))    { g->shell = 5; g->icon = 12; }
        else if (!strcmp(g->id, "pingpong"))     { g->shell = 6; g->icon = 13; }
        else if (!strcmp(g->id, "hamstersky"))   { g->shell = 4; g->icon = 14; }
        else if (!strcmp(g->id, "ventbuddy"))    { g->shell = 7; g->icon = 15; }
        else if (!strcmp(g->id, "pawpounce"))    { g->shell = 4; g->icon = 16; }
        else if (!strcmp(g->id, "gamedemo"))     { g->shell = 2; g->icon = 17; }
        else if (!strcmp(g->id, "pocketwatch"))  { g->shell = 1; g->icon = 18; }
        else if (!strcmp(g->id, "bombblitz"))    { g->shell = 0; g->icon = 19; }
        else if (!strcmp(g->id, "acecourt"))     { g->shell = 3; g->icon = 20; }

        /* Optional server-sent custom 16x16 pixel art (256-char string OR 16-row array) -> zero OS reflash! */
        cJSON *jart = cJSON_GetObjectItem(it, "icon16");
        if (cJSON_IsString(jart) && strlen(jart->valuestring) == 256) {
            memcpy(g->icon16, jart->valuestring, 256);
            g->icon16[256] = '\0';
        } else if (cJSON_IsArray(jart) && cJSON_GetArraySize(jart) == 16) {
            bool ok_art = true;
            for (int r = 0; r < 16; r++) {
                cJSON *jr = cJSON_GetArrayItem(jart, r);
                if (!cJSON_IsString(jr) || strlen(jr->valuestring) < 16) { ok_art = false; break; }
                memcpy(g->icon16 + r * 16, jr->valuestring, 16);
            }
            if (ok_art) g->icon16[256] = '\0';
            else g->icon16[0] = '\0';
        }

        cJSON *jnotes = cJSON_GetObjectItem(it, "notes");
        g->note_n = 0;
        if (cJSON_IsArray(jnotes)) {
            cJSON *jn = NULL;
            cJSON_ArrayForEach(jn, jnotes) {
                if (g->note_n >= LIB_MAX_NOTES) break;
                if (cJSON_IsString(jn)) {
                    uppercase_trim(g->notes[g->note_n], sizeof(g->notes[0]), jn->valuestring);
                    g->note_n++;
                }
            }
        }
        count++;
    }

    /* Parse Arcade / Library OS update metadata advertised by Vercel Vault or local LAN server */
    lib_os_update_t os_upd = {0};
    cJSON *jlv = cJSON_GetObjectItem(root, "lib_ver");
    if (cJSON_IsString(jlv) && jlv->valuestring[0]) {
        os_upd.available = true;
        snprintf(os_upd.ver, sizeof(os_upd.ver), "%.15s", jlv->valuestring);
        cJSON *jlsz = cJSON_GetObjectItem(root, "lib_size");
        if (cJSON_IsNumber(jlsz) && jlsz->valuedouble > 0) os_upd.size = (uint32_t)jlsz->valuedouble;
        cJSON *jlsha = cJSON_GetObjectItem(root, "lib_sha256");
        if (cJSON_IsString(jlsha)) snprintf(os_upd.sha256, sizeof(os_upd.sha256), "%.64s", jlsha->valuestring);
        cJSON *jlbin = cJSON_GetObjectItem(root, "lib_bin");
        if (cJSON_IsString(jlbin) && jlbin->valuestring[0]) {
            snprintf(os_upd.bin_path, sizeof(os_upd.bin_path), "%.63s", jlbin->valuestring);
        } else {
            snprintf(os_upd.bin_path, sizeof(os_upd.bin_path), "/api/games/library.bin");
        }
    }

    cJSON_Delete(root);
    lib_on_os_update(&os_upd);
    lib_on_catalog(list, count);
    free(list);
    ESP_LOGI(TAG, "synced %d retro cartridges from %s (server os=v%s)",
             count, base_url, os_upd.available ? os_upd.ver : "?");
    return count > 0;
}

static void post_device_checkin(const char *base_url)
{
    char url[160], payload[280];
    snprintf(url, sizeof(url), "%s/api/checkin", base_url);
    cartlib_installed_t ci = {0};
    cartlib_get_installed(&ci);
    cartlib_storage_t st = {0};
    cartlib_storage_info(&st);
    snprintf(payload, sizeof(payload),
             "{\"mac\":\"%s\",\"ip\":\"%s\",\"lib_ver\":\"%s\",\"slot_id\":\"%s\",\"slot_ver\":\"%s\",\"slot_total_kb\":%lu,\"slot_free_kb\":%lu,\"ota_slots\":%u}",
             s_mac, s_st.ip, cartlib_running_version(),
             ci.valid ? ci.id : "", ci.valid ? ci.version : "",
             (unsigned long)(st.slot_total / 1024u),
             (unsigned long)(st.slot_free / 1024u),
             (unsigned)st.ota_slots);

    esp_http_client_config_t hc = {
        .url = url,
        .timeout_ms = 4000,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t cl = esp_http_client_init(&hc);
    if (!cl) return;
    esp_http_client_set_header(cl, "Content-Type", "application/json");
    esp_http_client_set_post_field(cl, payload, (int)strlen(payload));
    esp_http_client_perform(cl);
    esp_http_client_cleanup(cl);
}

static void do_sync(bool silent)
{
    if (s_st.wifi != WIFI_CONNECTED || s_active_gen != s_conn_gen) return;
    s_last_sync_us = esp_timer_get_time();
    if (!silent) {
        s_st.syncing = true;
        push_status();
    }

    bool ok = false;
    if (s_cfg.server_url[0]) {
        ok = fetch_catalog_from(s_cfg.server_url);
    }
    if (s_active_gen != s_conn_gen) {
        s_st.syncing = false;
        return;
    }
    /* Never silently overwrite the user's configured default server URL in NVS;
     * use explicit FIND LAN IP or Setup Portal to switch to a custom local IP. */
    if (!ok && !net_esp_is_default_server(s_cfg.server_url) && uxQueueMessagesWaiting(s_cmd_q) == 0) {
        ok = fetch_catalog_from(CARTLIB_DEFAULT_SERVER);
    }
    s_st.syncing = false;
    if (s_active_gen != s_conn_gen) return;
    if (ok) {
        s_st.synced = true;
        s_st.err[0] = '\0';
        if (uxQueueMessagesWaiting(s_cmd_q) == 0) post_device_checkin(s_cfg.server_url);
    } else if (!silent) {
        s_st.synced = false;
        snprintf(s_st.err, sizeof(s_st.err), "HOST OFFLINE");
    }
    if (s_active_gen == s_conn_gen) push_status();
}

/* Capture authoritative X-Cart-Sha256 & X-Cart-Version headers from the download response */
typedef struct {
    char sha256[65];
    char ver[16];
} ota_hdr_t;

static esp_err_t on_ota_header(esp_http_client_event_t *evt)
{
    ota_hdr_t *h = (ota_hdr_t *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_HEADER && h && evt->header_key && evt->header_value) {
        if (strcasecmp(evt->header_key, "X-Cart-Sha256") == 0) {
            snprintf(h->sha256, sizeof(h->sha256), "%.64s", evt->header_value);
        } else if (strcasecmp(evt->header_key, "X-Cart-Version") == 0) {
            snprintf(h->ver, sizeof(h->ver), "%.15s", evt->header_value);
        }
    }
    return ESP_OK;
}

/* --- Streaming HTTP OTA Installer into Inactive ota_0 / ota_1 Slot with SHA-256 Verification --- */
static void do_install(const net_install_t *g)
{
    if (!g || s_st.wifi != WIFI_CONNECTED || !s_cfg.server_url[0]) {
        lib_on_install_progress(INST_ERROR, 0, 0, "NO WIFI");
        return;
    }

    uint8_t target_slot = 0;
    const esp_partition_t *part = cartlib_next_install_partition(&target_slot);
    if (!part) {
        lib_on_install_progress(INST_ERROR, 0, 0, "NO OTA SLOT");
        return;
    }

    char url[180];
    if (!strncmp(g->bin_path, "http://", 7) || !strncmp(g->bin_path, "https://", 8))
        snprintf(url, sizeof(url), "%s", g->bin_path);
    else
        snprintf(url, sizeof(url), "%s%s", s_cfg.server_url, g->bin_path);

    ESP_LOGI(TAG, "OTA installing %s v%s -> %s (%lu KB slot) from %s",
             g->id, g->ver, part->label, (unsigned long)(part->size / 1024u), url);
    lib_on_install_progress(INST_DOWNLOAD, 0, g->size, "CONNECTING...");

    ota_hdr_t hdr = {0};
    esp_http_client_config_t hc = {
        .url = url,
        .timeout_ms = 20000,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .max_redirection_count = 5,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_ota_header,
        .user_data = &hdr,
    };
    esp_http_client_handle_t cl = esp_http_client_init(&hc);
    if (!cl) {
        lib_on_install_progress(INST_ERROR, 0, g->size, "HTTP INIT ERR");
        return;
    }

    esp_err_t err = esp_http_client_open(cl, 0);
    if (err != ESP_OK) {
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, g->size, "OPEN FAILED");
        return;
    }

    int64_t content_len = esp_http_client_fetch_headers(cl);
    int code = esp_http_client_get_status_code(cl);
    if (code != 200) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, g->size, "HTTP NOT 200");
        return;
    }

    uint32_t total = (content_len > 0) ? (uint32_t)content_len : g->size;
    if (total > part->size) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "TOO LARGE");
        return;
    }

    esp_ota_handle_t ota_h = 0;
    err = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota_h);
    if (err != ESP_OK) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "FLASH ERASE ERR");
        return;
    }

    uint8_t *buf = heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(4096);
    if (!buf) {
        esp_ota_abort(ota_h);
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "NO MEMORY");
        return;
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);

    uint32_t done = 0;
    bool ok = true;
    int64_t last_ui = 0;

    for (;;) {
        int r = esp_http_client_read(cl, (char *)buf, 4096);
        if (r < 0) {
            ESP_LOGE(TAG, "HTTP read error at %lu bytes", (unsigned long)done);
            ok = false;
            break;
        }
        if (r == 0) {
            if (esp_http_client_is_complete_data_received(cl) || (total > 0 && done >= total)) break;
            ok = false;
            break;
        }
        if (done == 0 && buf[0] != 0xE9) {
            ESP_LOGE(TAG, "bad ESP image magic byte 0x%02x", buf[0]);
            ok = false;
            break;
        }
        mbedtls_sha256_update(&sha, buf, (size_t)r);
        err = esp_ota_write(ota_h, buf, (size_t)r);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
            ok = false;
            break;
        }
        done += (uint32_t)r;
        int64_t now = esp_timer_get_time();
        if (now - last_ui > 120000 || done == total) {
            last_ui = now;
            lib_on_install_progress(INST_DOWNLOAD, done, total ? total : done, "FLASHING CART...");
        }
    }

    free(buf);
    esp_http_client_close(cl);
    esp_http_client_cleanup(cl);

    if (!ok || done < 32768 || (total > 0 && done != total)) {
        mbedtls_sha256_free(&sha);
        esp_ota_abort(ota_h);
        lib_on_install_progress(INST_ERROR, done, total, "INCOMPLETE DL");
        return;
    }

    lib_on_install_progress(INST_VERIFY, done, done, "VERIFYING SHA...");
    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);

    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);

    /* Prefer authoritative X-Cart-Sha256 header sent with this exact response stream so
     * rebuilding a game on the server never causes a stale-cache checksum mismatch. */
    const char *exp_sha = (strlen(hdr.sha256) == 64) ? hdr.sha256 : g->sha256;
    if (exp_sha[0] && strcasecmp(hex, exp_sha) != 0) {
        ESP_LOGE(TAG, "SHA256 mismatch! got=%s exp=%s (hdr=%s)", hex, exp_sha, hdr.sha256);
        esp_ota_abort(ota_h);
        lib_on_install_progress(INST_ERROR, done, done, "BAD CHECKSUM");
        return;
    }

    err = esp_ota_end(ota_h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
        lib_on_install_progress(INST_ERROR, done, done, "INVALID IMAGE");
        return;
    }

    char sha_short[17];
    snprintf(sha_short, sizeof(sha_short), "%.16s", hex);
    const char *inst_ver = hdr.ver[0] ? hdr.ver : g->ver;
    cartlib_set_installed(g->id, inst_ver, sha_short, target_slot);
    post_device_checkin(s_cfg.server_url);

    if (esp_ota_get_app_partition_count() == 1) {
        /* Single max-capacity ota_0 layout: reset otadata first so ota_seq always starts cleanly at 1 */
        const esp_partition_t *otad = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
        if (otad) esp_partition_erase_range(otad, 0, otad->size);
    }

    err = esp_ota_set_boot_partition(part);
    if (err != ESP_OK) {
        lib_on_install_progress(INST_ERROR, done, done, "BOOT SET ERR");
        return;
    }

    ESP_LOGI(TAG, "OTA verified! Booting %s v%s from %s...", g->id, g->ver, part->label);
    lib_on_install_progress(INST_DONE, done, done, "BOOTING GAME!");
    vTaskDelay(pdMS_TO_TICKS(700));
    esp_restart();
}

/* --- Stage-1 Brick-Proof Arcade / Library OS Self-Updater ---
 * Downloads verified library.bin into an inactive OTA slot, checks project_name == "library",
 * records expected SHA-256 in NVS, sets boot to that OTA slot, and reboots into Stage 2. */
static void do_install_os(const net_install_t *g)
{
    if (!g || s_st.wifi != WIFI_CONNECTED || !s_cfg.server_url[0]) {
        lib_on_install_progress(INST_ERROR, 0, 0, "NO WIFI");
        return;
    }

    const esp_partition_t *fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (!fac) {
        lib_on_install_progress(INST_ERROR, 0, 0, "NO FACTORY PART");
        return;
    }

    uint8_t target_slot = 0;
    const esp_partition_t *part = cartlib_next_install_partition(&target_slot);
    if (!part) {
        lib_on_install_progress(INST_ERROR, 0, 0, "NO OTA SLOT");
        return;
    }

    const char *bp = g->bin_path[0] ? g->bin_path : "/api/games/library.bin";
    char url[180];
    if (!strncmp(bp, "http://", 7) || !strncmp(bp, "https://", 8))
        snprintf(url, sizeof(url), "%s", bp);
    else
        snprintf(url, sizeof(url), "%s%s", s_cfg.server_url, bp);

    ESP_LOGI(TAG, "Stage 1 OS OTA: staging library v%s -> %s (fac=%lu KB) from %s",
             g->ver[0] ? g->ver : "latest", part->label, (unsigned long)(fac->size / 1024u), url);
    lib_on_install_progress(INST_DOWNLOAD, 0, g->size, "CONNECTING...");

    ota_hdr_t hdr = {0};
    esp_http_client_config_t hc = {
        .url = url,
        .timeout_ms = 20000,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .max_redirection_count = 5,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_ota_header,
        .user_data = &hdr,
    };
    esp_http_client_handle_t cl = esp_http_client_init(&hc);
    if (!cl) {
        lib_on_install_progress(INST_ERROR, 0, g->size, "HTTP INIT ERR");
        return;
    }

    if (esp_http_client_open(cl, 0) != ESP_OK) {
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, g->size, "OPEN FAILED");
        return;
    }

    int64_t content_len = esp_http_client_fetch_headers(cl);
    int code = esp_http_client_get_status_code(cl);
    if (code != 200) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, g->size, "HTTP NOT 200");
        return;
    }

    uint32_t total = (content_len > 0) ? (uint32_t)content_len : g->size;
    if (total > fac->size || total > part->size) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "OS TOO LARGE");
        return;
    }

    esp_ota_handle_t ota_h = 0;
    if (esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota_h) != ESP_OK) {
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "FLASH ERASE ERR");
        return;
    }

    uint8_t *buf = heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(4096);
    if (!buf) {
        esp_ota_abort(ota_h);
        esp_http_client_close(cl);
        esp_http_client_cleanup(cl);
        lib_on_install_progress(INST_ERROR, 0, total, "NO MEMORY");
        return;
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);

    uint32_t done = 0;
    bool ok = true;
    int64_t last_ui = 0;

    for (;;) {
        int r = esp_http_client_read(cl, (char *)buf, 4096);
        if (r < 0) { ok = false; break; }
        if (r == 0) {
            if (esp_http_client_is_complete_data_received(cl) || (total > 0 && done >= total)) break;
            ok = false;
            break;
        }
        if (done == 0 && buf[0] != 0xE9) { ok = false; break; }
        if (done + (uint32_t)r > fac->size || done + (uint32_t)r > part->size) { ok = false; break; }
        mbedtls_sha256_update(&sha, buf, (size_t)r);
        if (esp_ota_write(ota_h, buf, (size_t)r) != ESP_OK) { ok = false; break; }
        done += (uint32_t)r;
        int64_t now = esp_timer_get_time();
        if (now - last_ui > 120000 || done == total) {
            last_ui = now;
            lib_on_install_progress(INST_DOWNLOAD, done, total ? total : done, "DOWNLOADING OS...");
        }
    }

    free(buf);
    esp_http_client_close(cl);
    esp_http_client_cleanup(cl);

    if (!ok || done < 32768 || (total > 0 && done != total)) {
        mbedtls_sha256_free(&sha);
        esp_ota_abort(ota_h);
        lib_on_install_progress(INST_ERROR, done, total, "INCOMPLETE DL");
        return;
    }

    lib_on_install_progress(INST_VERIFY, done, done, "VERIFYING SHA...");
    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);

    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);

    const char *exp_sha = (strlen(hdr.sha256) == 64) ? hdr.sha256 : g->sha256;
    if (!exp_sha[0] || strcasecmp(hex, exp_sha) != 0) {
        ESP_LOGE(TAG, "OS SHA256 mismatch! got=%s exp=%s", hex, exp_sha);
        esp_ota_abort(ota_h);
        lib_on_install_progress(INST_ERROR, done, done, "BAD CHECKSUM");
        return;
    }

    if (esp_ota_end(ota_h) != ESP_OK) {
        lib_on_install_progress(INST_ERROR, done, done, "INVALID IMAGE");
        return;
    }

    /* Safety guard: confirm the staged binary truly IS the "library" project before booting Stage 2! */
    esp_app_desc_t desc = {0};
    if (esp_ota_get_partition_description(part, &desc) != ESP_OK || strcmp(desc.project_name, "library") != 0) {
        ESP_LOGE(TAG, "Refusing OS update: staged project_name='%s' != 'library'", desc.project_name);
        lib_on_install_progress(INST_ERROR, done, done, "NOT LIBRARY OS");
        return;
    }

    nvs_handle_t nh;
    if (nvs_open("cartlib", NVS_READWRITE, &nh) == ESP_OK) {
        nvs_set_u32(nh, "os_upd_size", done);
        nvs_set_str(nh, "os_upd_sha", hex);
        nvs_commit(nh);
        nvs_close(nh);
    }

    if (esp_ota_get_app_partition_count() == 1) {
        const esp_partition_t *otad = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
        if (otad) esp_partition_erase_range(otad, 0, otad->size);
    }

    if (esp_ota_set_boot_partition(part) != ESP_OK) {
        lib_on_install_progress(INST_ERROR, done, done, "BOOT SET ERR");
        return;
    }

    ESP_LOGI(TAG, "Stage 1 OS verified (v%s, %lu B, sha=%.16s...) -> rebooting into %s for Stage 2!",
             desc.version, (unsigned long)done, hex, part->label);
    lib_on_install_progress(INST_DONE, done, done, "REBOOTING STAGE 2");
    vTaskDelay(pdMS_TO_TICKS(700));
    esp_restart();
}

/* --- Built-In SoftAP Captive Portal (RETROCART-SETUP -> http://192.168.4.1) --- */
static void url_decode(char *dst, size_t n, const char *src)
{
    size_t o = 0;
    for (; *src && o + 1 < n; src++) {
        if (*src == '+') { dst[o++] = ' '; }
        else if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char h[3] = {src[1], src[2], 0};
            dst[o++] = (char)strtol(h, NULL, 16);
            src += 2;
        } else {
            dst[o++] = *src;
        }
    }
    dst[o] = '\0';
}

static void form_get(const char *body, const char *key, char *out, size_t n)
{
    out[0] = '\0';
    size_t kl = strlen(key);
    const char *p = body;
    while (p && *p) {
        const char *amp = strchr(p, '&');
        size_t len = amp ? (size_t)(amp - p) : strlen(p);
        if (len > kl && !strncmp(p, key, kl) && p[kl] == '=') {
            char raw[128];
            size_t vl = len - kl - 1;
            if (vl >= sizeof(raw)) vl = sizeof(raw) - 1;
            memcpy(raw, p + kl + 1, vl);
            raw[vl] = '\0';
            url_decode(out, n, raw);
            return;
        }
        p = amp ? amp + 1 : NULL;
    }
}

static void html_esc_attr(char *dst, size_t n, const char *src)
{
    size_t o = 0;
    for (; src && *src && o + 6 < n; src++) {
        if (*src == '\'') { memcpy(dst + o, "&#39;", 5); o += 5; }
        else if (*src == '"') { memcpy(dst + o, "&quot;", 6); o += 6; }
        else if (*src == '<') { memcpy(dst + o, "&lt;", 4); o += 4; }
        else if (*src == '&') { memcpy(dst + o, "&amp;", 5); o += 5; }
        else dst[o++] = *src;
    }
    dst[o] = '\0';
}

static void run_wifi_scan_internal(bool ensure_sta_started)
{
    /* Pause any in-flight STA reconnect and cleanly disconnect first so esp_wifi_scan_start()
     * NEVER fails with ESP_ERR_WIFI_STATE or ESP_ERR_WIFI_NOT_STARTED! */
    bool was_connected = (s_st.wifi == WIFI_CONNECTED);
    s_scanning = true;
    if (!s_ap_active) {
        if (ensure_sta_started) {
            esp_wifi_set_mode(WIFI_MODE_STA);
            esp_wifi_start();
            esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        }
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(150));
    } else {
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(80));
    }

    wifi_scan_config_t sc = {.show_hidden = false};
    esp_wifi_scan_stop();
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    if (err == ESP_ERR_WIFI_STATE) {
        /* One clean retry after extra settle delay if driver was mid-transition */
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(250));
        err = esp_wifi_scan_start(&sc, true);
    }
    int out_n = 0;
    if (err == ESP_OK) {
        uint16_t count = 20;
        wifi_ap_record_t *recs = calloc(count, sizeof(wifi_ap_record_t));
        if (recs && esp_wifi_scan_get_ap_records(&count, recs) == ESP_OK) {
            for (int i = 0; i < count && out_n < LIB_MAX_SCAN; i++) {
                const char *ssid = (const char *)recs[i].ssid;
                if (!ssid[0] || !strcmp(ssid, AP_SSID)) continue;
                bool dup = false;
                for (int j = 0; j < out_n; j++) {
                    if (!strcmp(ssid, s_scan_aps[j].ssid)) { dup = true; break; }
                }
                if (dup) continue;
                snprintf(s_scan_aps[out_n].ssid, sizeof(s_scan_aps[0].ssid), "%.32s", ssid);
                s_scan_aps[out_n].rssi   = recs[i].rssi;
                s_scan_aps[out_n].locked = (recs[i].authmode != WIFI_AUTH_OPEN);
                s_scan_aps[out_n].saved  = cartlib_wifi_lookup(ssid, NULL, 0);
                s_scan_ch[out_n]         = recs[i].primary;
                out_n++;
            }
        }
        free(recs);
    } else {
        ESP_LOGW(TAG, "wifi scan failed: %s", esp_err_to_name(err));
    }
    s_scan_n = out_n;
    lib_on_wifi_scan(s_scan_aps, s_scan_n);
    ESP_LOGI(TAG, "wifi scan complete: %d networks found", s_scan_n);
    s_scanning = false;
    if (was_connected && !s_ap_active && s_cfg.ssid[0] &&
        s_active_gen == s_conn_gen && uxQueueMessagesWaiting(s_cmd_q) == 0) {
        s_retry_n = 0;
        esp_wifi_connect();
    }
}

/* Lightweight UDP :53 Captive Portal DNS responder -> always resolves to 192.168.4.1 */
static void captive_dns_task(void *arg)
{
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock >= 0) {
        int reuse = 1;
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        struct timeval tv = {.tv_sec = 0, .tv_usec = 300000};
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        struct sockaddr_in bind_addr = {0};
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_port = htons(53);
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) == 0) {
            uint8_t buf[256];
            while (s_ap_active) {
                struct sockaddr_in from = {0};
                socklen_t flen = sizeof(from);
                int r = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&from, &flen);
                if (r < 12) continue;
                /* Build minimal DNS A-record reply pointing to 192.168.4.1 */
                buf[2] = 0x81; buf[3] = 0x80; /* Standard response, no error */
                buf[6] = 0x00; buf[7] = 0x01; /* 1 answer */
                buf[8] = 0x00; buf[9] = 0x00;
                buf[10] = 0x00; buf[11] = 0x00;
                static const uint8_t ans[16] = {
                    0xC0, 0x0C,       /* Name pointer to offset 12 */
                    0x00, 0x01,       /* Type A */
                    0x00, 0x01,       /* Class IN */
                    0x00, 0x00, 0x00, 0x3C, /* TTL 60s */
                    0x00, 0x04,       /* RDLENGTH 4 */
                    192, 168, 4, 1    /* 192.168.4.1 */
                };
                memcpy(buf + r, ans, sizeof(ans));
                sendto(sock, buf, r + sizeof(ans), 0, (struct sockaddr *)&from, flen);
            }
        }
        close(sock);
    }
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

static esp_err_t ap_err_redirect(httpd_req_t *req, httpd_err_code_t err)
{
    (void)err;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, "Redirecting to RetroCart Wi-Fi Setup...", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t ap_get_scan(httpd_req_t *req)
{
    char q[32] = {0};
    bool fresh = (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK && strstr(q, "fresh=1"));
    if (fresh || s_scan_n == 0) {
        run_wifi_scan_internal(false);
    }
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < s_scan_n; i++) {
        cJSON *it = cJSON_CreateObject();
        cJSON_AddStringToObject(it, "ssid", s_scan_aps[i].ssid);
        cJSON_AddNumberToObject(it, "rssi", s_scan_aps[i].rssi);
        cJSON_AddBoolToObject(it, "open", !s_scan_aps[i].locked);
        cJSON_AddBoolToObject(it, "saved", s_scan_aps[i].saved);
        cJSON_AddItemToArray(arr, it);
    }
    char *json = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_sendstr(req, json ? json : "[]");
    free(json);
    return r;
}

static esp_err_t ap_get_root(httpd_req_t *req)
{
    char *html = malloc(4608);
    if (!html) return httpd_resp_send_500(req);
    char e_ssid[96], e_srv[160], e_def[160];
    html_esc_attr(e_ssid, sizeof(e_ssid), s_cfg.ssid);
    html_esc_attr(e_srv, sizeof(e_srv), s_cfg.server_url[0] ? s_cfg.server_url : CARTLIB_DEFAULT_SERVER);
    html_esc_attr(e_def, sizeof(e_def), CARTLIB_DEFAULT_SERVER);

    snprintf(html, 4608,
             "<!doctype html><html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
             "<title>RetroCart Wi-Fi &amp; Server Setup</title>"
             "<style>body{background:#101424;color:#eef;font-family:monospace;padding:16px;max-width:440px;margin:auto}"
             "h2{color:#ffd63e;margin:0 0 6px}label{display:block;color:#40e0ec;font-size:13px;margin-top:10px}"
             "input,button{width:100%%;padding:10px;margin:6px 0;box-sizing:border-box;font-family:monospace;font-size:15px}"
             "input{background:#1c243e;color:#fff;border:2px solid #5a6ea8;border-radius:6px}"
             "button{background:#2a9d56;color:#fff;border:2px solid #ffd63e;border-radius:6px;font-weight:bold;cursor:pointer}"
             ".row{display:flex;gap:8px}.mini{background:#243058;border:1px solid #40e0ec;font-size:12px;padding:7px}"
             ".nets{display:flex;flex-wrap:wrap;gap:6px;margin:8px 0}.net{width:auto;padding:6px 10px;font-size:13px;"
             "background:#1a2240;border:1px solid #6c80ba;color:#eef;border-radius:6px}</style>"
             "</head><body><h2>RETRO CARTRIDGE SETUP</h2>"
             "<p style='font-size:12px;color:#9ab'>Watch %s &middot; Pick a 2.4 GHz Wi-Fi network &amp; server:</p>"
             "<div class=row><button type=button class=mini onclick='scan(true)'>RESCAN NEARBY WIFI</button></div>"
             "<div id=nets class=nets><span style='font-size:12px;color:#9ab'>Loading nearby Wi-Fi...</span></div>"
             "<form method=POST action=/save>"
             "<label>Wi-Fi Name (2.4 GHz SSID)</label><input id=ssid name=ssid value='%s' required>"
             "<label>Wi-Fi Password (blank if open or saved)</label><input id=pass name=pass type=password placeholder='Enter password'>"
             "<label>Game Server (Vercel Default or Custom IP)</label><input id=srv name=srv value='%s'>"
             "<div class=row>"
             "<button type=button class=mini onclick=\"document.getElementById('srv').value='%s'\">VERCEL DEFAULT</button>"
             "<button type=button class=mini onclick=\"document.getElementById('srv').value='http://192.168.1.100:8088'\">CUSTOM LAN IP</button>"
             "</div>"
             "<button type=submit>SAVE &amp; CONNECT</button></form>"
             "<script>async function scan(fresh){var el=document.getElementById('nets');el.textContent='Scanning...';"
             "try{var r=await fetch(fresh?'/scan?fresh=1':'/scan');var a=await r.json();el.innerHTML='';"
             "if(!a.length){el.textContent='No 2.4GHz networks found. Enter SSID manually.';return;}"
             "a.forEach(function(n){var b=document.createElement('button');b.type='button';b.className='net';"
             "b.textContent=n.ssid+' ('+n.rssi+'dBm)'+(n.saved?' [SAVED]':(n.open?'':' *'));"
             "b.onclick=function(){document.getElementById('ssid').value=n.ssid;document.getElementById('pass').focus();};"
             "el.appendChild(b);});}catch(e){el.textContent='Scan failed - type SSID below.';}}scan(false);</script>"
             "</body></html>",
             s_mac, e_ssid, e_srv, e_def);
    httpd_resp_set_type(req, "text/html");
    esp_err_t r = httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    free(html);
    return r;
}

static esp_err_t ap_post_save(httpd_req_t *req)
{
    char body[384] = {0};
    int len = req->content_len;
    if (len >= (int)sizeof(body)) len = (int)sizeof(body) - 1;
    int got = httpd_req_recv(req, body, (size_t)len);
    if (got > 0) body[got] = '\0';

    char ssid[33], pass[65], srv[96];
    form_get(body, "ssid", ssid, sizeof(ssid));
    form_get(body, "pass", pass, sizeof(pass));
    form_get(body, "srv", srv, sizeof(srv));

    if (ssid[0]) {
        /* If password left blank and SSID is already saved in NVS, reuse saved password */
        snprintf(s_cfg.ssid, sizeof(s_cfg.ssid), "%s", ssid);
        if (pass[0]) {
            snprintf(s_cfg.pass, sizeof(s_cfg.pass), "%s", pass);
        } else if (!cartlib_wifi_lookup(ssid, s_cfg.pass, sizeof(s_cfg.pass))) {
            s_cfg.pass[0] = '\0';
        }
        normalize_server_url(s_cfg.server_url, sizeof(s_cfg.server_url), srv);
        cartlib_set_net(&s_cfg);
        httpd_resp_set_type(req, "text/html");
        httpd_resp_sendstr(req, "<html><body style='background:#101424;color:#6f8;font-family:monospace;padding:24px'>"
                                "<h2>SAVED!</h2><p>Device is joining Wi-Fi and syncing now...</p></body></html>");
        net_cmd_t c = {.type = CMD_AP_STOP};
        xQueueSend(s_cmd_q, &c, 0);
        return ESP_OK;
    }
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID required");
    return ESP_FAIL;
}

static void start_ap_portal(void)
{
    /* Pre-scan nearby 2.4 GHz networks BEFORE bringing up SoftAP so phone connections never drop! */
    run_wifi_scan_internal(true);

    s_ap_active = true;
    esp_wifi_stop();
    if (!s_ap_netif) s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_config_t ap = {0};
    snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", AP_SSID);
    ap.ap.ssid_len = (uint8_t)strlen(AP_SSID);
    ap.ap.channel = 6;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;

    /* APSTA mode allows hosting RETROCART-SETUP while also supporting manual rescans! */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    if (!s_httpd) {
        httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
        cfg.stack_size = 6144;
        if (httpd_start(&s_httpd, &cfg) == ESP_OK) {
            static const httpd_uri_t r_get  = {.uri = "/",     .method = HTTP_GET,  .handler = ap_get_root};
            static const httpd_uri_t r_scan = {.uri = "/scan", .method = HTTP_GET,  .handler = ap_get_scan};
            static const httpd_uri_t r_post = {.uri = "/save", .method = HTTP_POST, .handler = ap_post_save};
            httpd_register_uri_handler(s_httpd, &r_get);
            httpd_register_uri_handler(s_httpd, &r_scan);
            httpd_register_uri_handler(s_httpd, &r_post);
            httpd_register_err_handler(s_httpd, HTTPD_404_NOT_FOUND, ap_err_redirect);
        }
    }
    if (!s_dns_task) {
        xTaskCreatePinnedToCore(captive_dns_task, "cap_dns", 3072, NULL, 2, &s_dns_task, 0);
    }
    s_st.wifi = WIFI_AP_MODE;
    snprintf(s_st.ip, sizeof(s_st.ip), "192.168.4.1");
    s_st.err[0] = '\0';
    push_status();
    ESP_LOGI(TAG, "SoftAP captive portal active: join '%s' (auto-popup or http://192.168.4.1)", AP_SSID);
}

static bool try_connect_sta_once(const char *ssid, const char *pass, int timeout_ms)
{
    if (!ssid || !ssid[0] || s_stopping) return false;

    uint32_t my_gen = s_conn_gen;
    s_active_gen = my_gen;

    s_scanning = true;
    esp_wifi_disconnect();
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(40));
    s_scanning = false;

    if (s_conn_gen != my_gen || s_stopping) return false;

    uint8_t hint_ch = lookup_hint_channel(ssid);
    wifi_config_t sta = {0};
    snprintf((char *)sta.sta.ssid, sizeof(sta.sta.ssid), "%.31s", ssid);
    snprintf((char *)sta.sta.password, sizeof(sta.sta.password), "%.63s", pass ? pass : "");
    sta.sta.channel = hint_ch;
    sta.sta.scan_method = (hint_ch > 0) ? WIFI_FAST_SCAN : WIFI_ALL_CHANNEL_SCAN;
    sta.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    sta.sta.threshold.authmode = (pass && pass[0]) ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    sta.sta.pmf_cfg.capable = true;
    sta.sta.pmf_cfg.required = false;

    s_pinned_ch = hint_ch;
    s_retry_n = 0;
    s_last_disc_reason = 0;
    xEventGroupClearBits(s_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    s_st.wifi = WIFI_CONNECTING;
    s_st.ip[0] = '\0';
    s_st.err[0] = '\0';
    push_status();

    ESP_LOGI(TAG, "Joining Wi-Fi '%s' (ch=%u, fast=%d)...", ssid, (unsigned)hint_ch, hint_ch > 0 ? 1 : 0);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

    s_waiting_sta = true;
    int waited = 0;
    EventBits_t bits = 0;
    while (waited < timeout_ms && !s_stopping) {
        /* Yield immediately if user tapped PICK WIFI NET / PHONE SETUP AP / manual wifi */
        if (s_conn_gen != my_gen || uxQueueMessagesWaiting(s_cmd_q) > 0) {
            ESP_LOGI(TAG, "Wi-Fi connect preempted by user command");
            break;
        }
        bits = xEventGroupWaitBits(s_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                   pdFALSE, pdFALSE, pdMS_TO_TICKS(100));
        if (bits & (WIFI_CONNECTED_BIT | WIFI_FAIL_BIT)) break;
        waited += 100;
    }
    s_waiting_sta = false;

    if ((bits & WIFI_CONNECTED_BIT) && s_conn_gen == my_gen) {
        return true;
    }

    /* Cleanly cancel connecting state so future scans / retries NEVER hit ESP_ERR_WIFI_STATE! */
    s_scanning = true;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(40));
    s_scanning = false;
    return false;
}

static void start_sta_and_sync(bool user_initiated)
{
    if (s_httpd) { httpd_stop(s_httpd); s_httpd = NULL; }
    s_ap_active = false;
    s_last_wifi_try_us = esp_timer_get_time();

    if (!s_cfg.ssid[0]) {
        esp_wifi_stop();
        s_st.wifi = WIFI_OFF;
        snprintf(s_st.err, sizeof(s_st.err), "NO WIFI SET");
        push_status();
        return;
    }

    if (try_connect_sta_once(s_cfg.ssid, s_cfg.pass, 10000)) {
        if (user_initiated) {
            /* Persist verified SSID + password to NVS only after association & DHCP succeed */
            cartlib_set_net(&s_cfg);
        }
        do_sync(false);
        return;
    }
    if (s_stopping || s_active_gen != s_conn_gen || uxQueueMessagesWaiting(s_cmd_q) > 0) return;

    if (user_initiated) {
        /* Explicit user join failed: surface the exact failure cleanly instead of silently
         * flipping green onto an older saved Wi-Fi or overwriting NVS with a typo'd password! */
        if (!strcmp(s_st.err, "BAD PASSWORD")) s_bad_pass_sticky = true;
        s_st.wifi = WIFI_ERROR;
        if (!s_st.err[0]) snprintf(s_st.err, sizeof(s_st.err), "WIFI TIMEOUT");
        push_status();
        return;
    }

    /* Primary SSID was unreachable (e.g. hotspot off or moved locations after wake):
     * scan nearby 2.4 GHz APs and auto-fallback to the strongest known saved network in NVS! */
    ESP_LOGI(TAG, "Primary Wi-Fi '%s' unreachable; scanning for any saved known network...", s_cfg.ssid);
    run_wifi_scan_internal(true);
    if (s_stopping || s_active_gen != s_conn_gen || uxQueueMessagesWaiting(s_cmd_q) > 0) return;

    int best_i = -1;
    int best_rssi = -127;
    for (int i = 0; i < s_scan_n; i++) {
        if (!s_scan_aps[i].saved) continue;
        if (!strcmp(s_scan_aps[i].ssid, s_cfg.ssid)) continue;
        if (s_scan_aps[i].rssi > best_rssi) {
            best_rssi = s_scan_aps[i].rssi;
            best_i = i;
        }
    }
    if (best_i >= 0) {
        char alt_pass[65] = {0};
        if (cartlib_wifi_lookup(s_scan_aps[best_i].ssid, alt_pass, sizeof(alt_pass))) {
            ESP_LOGI(TAG, "Auto-switching to visible saved Wi-Fi '%s' (%d dBm)",
                     s_scan_aps[best_i].ssid, (int)s_scan_aps[best_i].rssi);
            snprintf(s_cfg.ssid, sizeof(s_cfg.ssid), "%.32s", s_scan_aps[best_i].ssid);
            snprintf(s_cfg.pass, sizeof(s_cfg.pass), "%.64s", alt_pass);
            push_status();
            if (try_connect_sta_once(s_cfg.ssid, s_cfg.pass, 10000)) {
                cartlib_set_net(&s_cfg); /* remember this active network as primary MRU */
                do_sync(false);
                return;
            }
        }
    }

    s_st.wifi = WIFI_ERROR;
    if (!s_st.err[0]) snprintf(s_st.err, sizeof(s_st.err), "WIFI TIMEOUT");
    push_status();
}

static void net_task(void *arg)
{
    (void)arg;
    refresh_slot_info();
    cartlib_get_net(&s_cfg);
    push_status();

    if (s_cfg.ssid[0]) {
        start_sta_and_sync(false);
    }

    net_cmd_t cmd;
    while (1) {
        if (xQueueReceive(s_cmd_q, &cmd, pdMS_TO_TICKS(4000)) != pdTRUE) {
            /* Automatic background catalog sync & Wi-Fi reconnect — zero manual tapping required! */
            if (!s_ap_active && lib_can_auto_sync()) {
                int64_t now = esp_timer_get_time();
                if (s_st.wifi == WIFI_CONNECTED) {
                    int64_t interval = s_st.synced ? AUTO_SYNC_INTERVAL_US : AUTO_RETRY_INTERVAL_US;
                    if (now - s_last_sync_us >= interval) {
                        do_sync(s_st.synced);
                    }
                } else if (s_cfg.ssid[0] && !s_bad_pass_sticky &&
                           (now - s_last_wifi_try_us >= AUTO_WIFI_RETRY_US)) {
                    start_sta_and_sync(false);
                }
            }
            continue;
        }
        switch (cmd.type) {
        case CMD_CONNECT_AND_SYNC: start_sta_and_sync(false); break;
        case CMD_USER_JOIN:
            s_bad_pass_sticky = false;
            snprintf(s_cfg.ssid, sizeof(s_cfg.ssid), "%.32s", cmd.ssid);
            snprintf(s_cfg.pass, sizeof(s_cfg.pass), "%.64s", cmd.pass);
            start_sta_and_sync(true);
            break;
        case CMD_SYNC:
            s_bad_pass_sticky = false;
            if (s_st.wifi == WIFI_CONNECTED) do_sync(false);
            else start_sta_and_sync(false);
            break;
        case CMD_INSTALL:
            park_net_esp_set_ota_busy(true);
            do_install(&cmd.inst);
            park_net_esp_set_ota_busy(false);
            break;
        case CMD_INSTALL_OS:
            park_net_esp_set_ota_busy(true);
            do_install_os(&cmd.inst);
            park_net_esp_set_ota_busy(false);
            break;
        case CMD_AP_START:         start_ap_portal(); break;
        case CMD_AP_STOP:          s_bad_pass_sticky = false; start_sta_and_sync(false); break;
        case CMD_SCAN:
            if (s_ap_active) {
                run_wifi_scan_internal(false);
            } else {
                run_wifi_scan_internal(true);
            }
            break;
        case CMD_FIND_LAN: {
            if (s_st.wifi != WIFI_CONNECTED) { start_sta_and_sync(false); break; }
            char found[96] = {0};
            if (discover_server_udp(found, sizeof(found))) {
                snprintf(s_cfg.server_url, sizeof(s_cfg.server_url), "%s", found);
                cartlib_set_net(&s_cfg);
                push_status();
                do_sync(false);
            } else {
                snprintf(s_st.err, sizeof(s_st.err), "NO LAN HOST");
                push_status();
            }
            break;
        }
        }
    }
}

esp_err_t net_esp_start(void)
{
    ESP_LOGI(TAG, "net_esp_start (wakeup_cause=%d)", (int)esp_sleep_get_wakeup_cause());
    cartlib_device_id(s_mac);
    s_ev = xEventGroupCreate();
    s_cmd_q = xQueueCreate(6, sizeof(net_cmd_t));
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    s_sta_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL));

    xTaskCreatePinnedToCore(net_task, "net_lib", 10240, NULL, 3, NULL, 0);
    return ESP_OK;
}

void net_esp_prepare_sleep(void)
{
    ESP_LOGI(TAG, "Cleanly shutting down Wi-Fi & BLE ParkLink before sleep/power-off...");
    s_stopping = true;
    s_ap_active = false;
    park_net_esp_stop();
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    esp_wifi_disconnect();
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(60));
    esp_wifi_deinit();
}

void net_esp_request_sync(void)
{
    net_cmd_t c = {.type = CMD_SYNC};
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_request_install(const lib_game_t *game)
{
    if (!game || !s_cmd_q) return;
    net_cmd_t c = {.type = CMD_INSTALL};
    snprintf(c.inst.id, sizeof(c.inst.id), "%.23s", game->id);
    snprintf(c.inst.ver, sizeof(c.inst.ver), "%.15s", game->ver);
    c.inst.size = game->size;
    snprintf(c.inst.sha256, sizeof(c.inst.sha256), "%.64s", game->sha256);
    snprintf(c.inst.bin_path, sizeof(c.inst.bin_path), "%.63s", game->bin_path);
    xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_request_os_update(const lib_os_update_t *upd)
{
    if (!s_cmd_q) return;
    net_cmd_t c = {.type = CMD_INSTALL_OS};
    snprintf(c.inst.id, sizeof(c.inst.id), "library");
    if (upd) {
        snprintf(c.inst.ver, sizeof(c.inst.ver), "%.15s", upd->ver);
        c.inst.size = upd->size;
        snprintf(c.inst.sha256, sizeof(c.inst.sha256), "%.64s", upd->sha256);
        snprintf(c.inst.bin_path, sizeof(c.inst.bin_path), "%.63s",
                 upd->bin_path[0] ? upd->bin_path : "/api/games/library.bin");
    } else {
        snprintf(c.inst.bin_path, sizeof(c.inst.bin_path), "/api/games/library.bin");
    }
    xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_ap_start(void)
{
    net_cmd_t c = {.type = CMD_AP_START};
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_ap_stop(void)
{
    net_cmd_t c = {.type = CMD_AP_STOP};
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_set_wifi(const char *ssid, const char *pass)
{
    /* Bump connection generation immediately so any late GOT_IP / DISCONNECTED event
     * from a prior Wi-Fi connection is ignored before CMD_USER_JOIN starts! */
    s_conn_gen++;
    s_bad_pass_sticky = false;
    s_st.wifi = WIFI_CONNECTING;
    s_st.ip[0] = '\0';
    s_st.err[0] = '\0';
    net_cmd_t c = {.type = CMD_USER_JOIN};
    snprintf(c.ssid, sizeof(c.ssid), "%.32s", ssid ? ssid : "");
    snprintf(c.pass, sizeof(c.pass), "%.64s", pass ? pass : "");
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}

void net_esp_set_server(const char *url)
{
    normalize_server_url(s_cfg.server_url, sizeof(s_cfg.server_url), url);
    cartlib_set_net(&s_cfg);
    push_status();
    net_esp_request_sync();
}

void net_esp_use_default_server(void)
{
    net_esp_set_server(CARTLIB_DEFAULT_SERVER);
}

void net_esp_find_lan(void)
{
    net_cmd_t c = {.type = CMD_FIND_LAN};
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}

bool net_esp_is_default_server(const char *url)
{
    if (!url || !url[0]) return true;
    return strcmp(url, CARTLIB_DEFAULT_SERVER) == 0;
}

void net_esp_request_scan(void)
{
    net_cmd_t c = {.type = CMD_SCAN};
    if (s_cmd_q) xQueueSend(s_cmd_q, &c, 0);
}
