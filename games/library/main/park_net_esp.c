// ESP32-S3 ParkLink 10-Player Driver (NimBLE BLE Beacon Mesh + LWIP UDP :8091 + /api/party Relay).
#include "park_net_esp.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cartlib.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lib.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"

#if CONFIG_BT_ENABLED && CONFIG_BT_NIMBLE_ENABLED
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#define PARK_HAVE_BLE 1
#else
#define PARK_HAVE_BLE 0
#endif

static const char *TAG = "park_net";

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_running;
static volatile bool s_ota_busy;
static volatile bool s_wifi_up;
static volatile bool s_ble_synced;
static volatile bool s_ble_adv_dirty;
static volatile bool s_relay_poke;

static uint32_t s_lan_ipv4;
static uint32_t s_pub_ipv4;
static char     s_server_url[96];

static uint8_t  s_ble_mfg[PARK_BLE_BEACON_LEN];
static uint8_t  s_udp_pkt[PARK_UDP_PKT_LEN];
static bool     s_local_valid;
static bool     s_local_in_party;
static bool     s_local_is_host;
static uint16_t s_local_node_id;
static uint16_t s_local_room_id;
static uint32_t s_local_dna;
static char     s_local_name[CART_AVATAR_NAME_MAX];
static char     s_local_code[PARK_CODE_LEN];
static float    s_local_x, s_local_y;
static uint8_t  s_local_dir, s_local_emote, s_local_ride;
static uint8_t  s_local_sride, s_local_sseq;
static uint32_t s_target_ipv4;
static uint16_t s_target_port = PARK_UDP_PORT_BASE;

typedef struct {
    uint32_t ipv4;
    uint16_t port;
} known_peer_ip_t;

static known_peer_ip_t s_peer_ips[PARK_MAX_PLAYERS];
static int             s_peer_ip_n;

/* Callbacks into portable lib.c state */
extern void lib_on_park_ble_beacon(const uint8_t *data, int len, int8_t rssi);
extern void lib_on_park_udp_packet(const uint8_t *data, int len, uint32_t src_ip, uint16_t src_port, bool is_lan);
extern void lib_on_park_relay_peer(uint16_t node_id, uint16_t room_id, bool is_host,
                                   uint32_t dna, const char *name, float x, float y,
                                   uint8_t dir, uint8_t emote, uint8_t ride,
                                   uint8_t sride, uint8_t sseq, uint32_t peer_ip);
extern void lib_on_park_transport_ready(bool ble_ok, bool lan_ok, bool relay_ok, uint32_t pub_ipv4);

static void remember_peer_ip(uint32_t ip, uint16_t port)
{
    if (ip == 0 || ip == s_lan_ipv4) return;
    if (port == 0) port = PARK_UDP_PORT_BASE;
    portENTER_CRITICAL(&s_mux);
    for (int i = 0; i < s_peer_ip_n; i++) {
        if (s_peer_ips[i].ipv4 == ip) {
            s_peer_ips[i].port = port;
            portEXIT_CRITICAL(&s_mux);
            return;
        }
    }
    if (s_peer_ip_n < PARK_MAX_PLAYERS) {
        s_peer_ips[s_peer_ip_n].ipv4 = ip;
        s_peer_ips[s_peer_ip_n].port = port;
        s_peer_ip_n++;
    }
    portEXIT_CRITICAL(&s_mux);
}

#if PARK_HAVE_BLE
static uint8_t s_own_addr_type;
static bool    s_ble_adv_running;
static bool    s_ble_scan_running;

static int park_gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) == 0) {
            if (f.mfg_data && f.mfg_data_len >= PARK_BLE_BEACON_LEN &&
                f.mfg_data[0] == 0xFF && f.mfg_data[1] == 0xFF &&
                f.mfg_data[2] == 'P' && f.mfg_data[3] == 'K') {
                lib_on_park_ble_beacon(f.mfg_data, f.mfg_data_len, ev->disc.rssi);
                /* If peer advertised a LAN IPv4 in bytes 24..27, remember for instant LAN upgrade! */
                uint32_t pip = (uint32_t)f.mfg_data[24] | ((uint32_t)f.mfg_data[25] << 8) |
                               ((uint32_t)f.mfg_data[26] << 16) | ((uint32_t)f.mfg_data[27] << 24);
                if (pip != 0 && s_lan_ipv4 != 0 && ((pip & 0xFFFFFF00u) == (s_lan_ipv4 & 0xFFFFFF00u))) {
                    remember_peer_ip(pip, PARK_UDP_PORT_BASE);
                }
            }
        }
    } else if (ev->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        s_ble_scan_running = false;
    }
    return 0;
}

static void ble_update_adv(void)
{
    if (!s_ble_synced || !s_running || s_ota_busy) return;
    uint8_t mfg[PARK_BLE_BEACON_LEN];
    portENTER_CRITICAL(&s_mux);
    memcpy(mfg, s_ble_mfg, sizeof(mfg));
    s_ble_adv_dirty = false;
    portEXIT_CRITICAL(&s_mux);

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.mfg_data = mfg;
    fields.mfg_data_len = PARK_BLE_BEACON_LEN;

    if (s_ble_adv_running) {
        ble_gap_adv_stop();
        s_ble_adv_running = false;
    }
    if (ble_gap_adv_set_fields(&fields) == 0) {
        struct ble_gap_adv_params ap;
        memset(&ap, 0, sizeof(ap));
        ap.conn_mode = BLE_GAP_CONN_MODE_NON; /* Connectionless -> scales to 10+ players with zero GATT slots! */
        ap.disc_mode = BLE_GAP_DISC_MODE_GEN;
        ap.itvl_min = 320; /* 200 ms — coexistence-friendly with Wi-Fi */
        ap.itvl_max = 420; /* 262 ms */
        if (ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &ap, park_gap_event, NULL) == 0) {
            s_ble_adv_running = true;
        }
    }
}

static void ble_ensure_scan(void)
{
    if (!s_ble_synced || !s_running) return;
    if (s_ota_busy) {
        if (s_ble_scan_running) { ble_gap_disc_cancel(); s_ble_scan_running = false; }
        if (s_ble_adv_running)  { ble_gap_adv_stop();    s_ble_adv_running = false; }
        return;
    }
    if (!s_ble_scan_running) {
        struct ble_gap_disc_params dp;
        memset(&dp, 0, sizeof(dp));
        dp.passive = 1;           /* Passive scan: lowest radio airtime for Wi-Fi coexistence */
        dp.filter_duplicates = 0; /* Keep receiving live position & avatar updates! */
        dp.itvl = 160;            /* 100 ms interval */
        dp.window = 32;           /* 20 ms window (20% duty cycle) */
        if (ble_gap_disc(s_own_addr_type, 8000, &dp, park_gap_event, NULL) == 0) {
            s_ble_scan_running = true;
        }
    }
}

static void on_ble_sync(void)
{
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    s_ble_synced = true;
    ESP_LOGI(TAG, "NimBLE ParkLink 10P beacon mesh online!");
    lib_on_park_transport_ready(true, s_wifi_up, s_wifi_up, s_pub_ipv4);
    ble_update_adv();
    ble_ensure_scan();
}

static void on_ble_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset reason=%d", reason);
    s_ble_synced = false;
    s_ble_adv_running = false;
    s_ble_scan_running = false;
}

static void nimble_host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}
#endif /* PARK_HAVE_BLE */

/* --- HTTP/HTTPS Internet Relay helper (/api/party) --- */
typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} relay_buf_t;

static esp_err_t on_relay_http(esp_http_client_event_t *evt)
{
    relay_buf_t *b = (relay_buf_t *)evt->user_data;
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

static void poll_internet_relay(void)
{
    if (!s_wifi_up || s_ota_busy || !s_server_url[0]) return;

    char url[140];
    char body_req[260];
    char code_copy[PARK_CODE_LEN];
    char name_copy[CART_AVATAR_NAME_MAX];
    char lan_str[16];
    uint16_t nid, rid;
    uint32_t dna;
    float lx, ly;
    uint8_t dir, emote, ride, sride, sseq;
    bool in_party, is_host;

    portENTER_CRITICAL(&s_mux);
    snprintf(url, sizeof(url), "%s/api/party", s_server_url);
    snprintf(code_copy, sizeof(code_copy), "%s", s_local_code);
    snprintf(name_copy, sizeof(name_copy), "%s", s_local_name);
    cart_ipv4_format(s_lan_ipv4, lan_str);
    nid = s_local_node_id;
    rid = s_local_room_id;
    dna = s_local_dna;
    lx = s_local_x; ly = s_local_y;
    dir = s_local_dir; emote = s_local_emote; ride = s_local_ride;
    sride = s_local_sride; sseq = s_local_sseq;
    in_party = s_local_in_party;
    is_host = s_local_is_host;
    portEXIT_CRITICAL(&s_mux);

    snprintf(body_req, sizeof(body_req),
             "{\"action\":\"%s\",\"code\":\"%s\",\"id\":%u,\"room\":%u,\"host\":%s,"
             "\"name\":\"%s\",\"dna\":%lu,\"x\":%d,\"y\":%d,\"dir\":%u,"
             "\"emote\":%u,\"ride\":%u,\"sride\":%u,\"sseq\":%u,\"lan_ip\":\"%s\"}",
             in_party ? "sync" : "whoami",
             code_copy, (unsigned)nid, (unsigned)rid, is_host ? "true" : "false",
             name_copy, (unsigned long)dna, (int)lx, (int)ly, (unsigned)dir,
             (unsigned)emote, (unsigned)ride, (unsigned)sride, (unsigned)sseq, lan_str);

    char *resp = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!resp) resp = malloc(4096);
    if (!resp) return;
    resp[0] = '\0';
    relay_buf_t rb = {.buf = resp, .len = 0, .cap = 4096};

    esp_http_client_config_t hc = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 2500,
        .event_handler = on_relay_http,
        .user_data = &rb,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
    };
    esp_http_client_handle_t cli = esp_http_client_init(&hc);
    if (cli) {
        esp_http_client_set_header(cli, "Content-Type", "application/json");
        esp_http_client_set_post_field(cli, body_req, (int)strlen(body_req));
        if (esp_http_client_perform(cli) == ESP_OK && esp_http_client_get_status_code(cli) == 200) {
            cJSON *root = cJSON_Parse(resp);
            if (root) {
                const cJSON *pip = cJSON_GetObjectItem(root, "public_ip");
                if (cJSON_IsString(pip) && pip->valuestring) {
                    uint32_t parsed = 0;
                    if (cart_ipv4_parse(pip->valuestring, &parsed) && parsed != 0) {
                        s_pub_ipv4 = parsed;
                        lib_on_park_transport_ready(s_ble_synced, s_wifi_up, true, s_pub_ipv4);
                    }
                }
                const cJSON *players = cJSON_GetObjectItem(root, "players");
                if (cJSON_IsArray(players)) {
                    int n = cJSON_GetArraySize(players);
                    for (int i = 0; i < n && i < PARK_MAX_PLAYERS; i++) {
                        const cJSON *it = cJSON_GetArrayItem(players, i);
                        if (!cJSON_IsObject(it)) continue;
                        uint16_t pid = (uint16_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "id"));
                        if (pid == 0 || pid == nid) continue;
                        uint16_t prid = (uint16_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "room"));
                        bool phost = cJSON_IsTrue(cJSON_GetObjectItem(it, "host"));
                        uint32_t pdna = (uint32_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "dna"));
                        const cJSON *pn = cJSON_GetObjectItem(it, "name");
                        float px = (float)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "x"));
                        float py = (float)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "y"));
                        uint8_t pdir = (uint8_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "dir"));
                        uint8_t pem = (uint8_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "emote"));
                        uint8_t pride = (uint8_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "ride"));
                        uint8_t psride = (uint8_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "sride"));
                        uint8_t psseq = (uint8_t)cJSON_GetNumberValue(cJSON_GetObjectItem(it, "sseq"));
                        uint32_t peer_ip = 0;
                        const cJSON *pip2 = cJSON_GetObjectItem(it, "lan_ip");
                        if (cJSON_IsString(pip2) && pip2->valuestring) cart_ipv4_parse(pip2->valuestring, &peer_ip);
                        lib_on_park_relay_peer(pid, prid ? prid : rid, phost, pdna,
                                               cJSON_IsString(pn) ? pn->valuestring : "GUEST",
                                               px, py, pdir, pem, pride, psride, psseq, peer_ip);
                    }
                }
                cJSON_Delete(root);
            }
        }
        esp_http_client_cleanup(cli);
    }
    free(resp);
}

static void park_net_task(void *arg)
{
    (void)arg;
    int sock = -1;
    int64_t last_udp_tx = 0;
    int64_t last_ble_tx = 0;
    int64_t last_relay  = 0;

    while (s_running) {
        int64_t now = esp_timer_get_time();

#if PARK_HAVE_BLE
        if (s_ble_synced) {
            if (s_ble_adv_dirty && (now - last_ble_tx >= 180000LL)) {
                ble_update_adv();
                last_ble_tx = now;
            }
            ble_ensure_scan();
        }
#endif

        /* Open / maintain non-blocking LAN+WAN UDP :8091 socket when Wi-Fi STA is connected */
        if (s_wifi_up && !s_ota_busy) {
            if (sock < 0) {
                sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                if (sock >= 0) {
                    int yes = 1;
                    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
                    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
                    struct timeval tv = {.tv_sec = 0, .tv_usec = 40000};
                    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
                    struct sockaddr_in ba = {0};
                    ba.sin_family = AF_INET;
                    ba.sin_port = htons(PARK_UDP_PORT_BASE);
                    ba.sin_addr.s_addr = htonl(INADDR_ANY);
                    if (bind(sock, (struct sockaddr *)&ba, sizeof(ba)) != 0) {
                        close(sock);
                        sock = -1;
                    } else {
                        ESP_LOGI(TAG, "ParkLink LAN/WAN UDP listening on :%d", PARK_UDP_PORT_BASE);
                    }
                }
            }
            if (sock >= 0) {
                /* Drain incoming UDP packets */
                uint8_t rx[64];
                struct sockaddr_in from = {0};
                socklen_t flen = sizeof(from);
                for (int k = 0; k < 8; k++) {
                    int r = recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr *)&from, &flen);
                    if (r < PARK_UDP_PKT_LEN) break;
                    uint32_t sip = ntohl(from.sin_addr.s_addr);
                    uint16_t sport = ntohs(from.sin_port);
                    bool is_lan = (s_lan_ipv4 != 0 && ((sip & 0xFFFFFF00u) == (s_lan_ipv4 & 0xFFFFFF00u))) ||
                                  cart_ipv4_is_private(sip);
                    remember_peer_ip(sip, sport);
                    lib_on_park_udp_packet(rx, r, sip, sport, is_lan);
                }

                /* Transmit UDP heartbeat every 300 ms */
                if (s_local_valid && (now - last_udp_tx >= 300000LL)) {
                    uint8_t pkt[PARK_UDP_PKT_LEN];
                    uint32_t tip;
                    uint16_t tport;
                    portENTER_CRITICAL(&s_mux);
                    memcpy(pkt, s_udp_pkt, sizeof(pkt));
                    tip = s_target_ipv4;
                    tport = s_target_port;
                    portEXIT_CRITICAL(&s_mux);

                    /* 1. LAN Broadcast to all watches on same Wi-Fi */
                    struct sockaddr_in bc = {0};
                    bc.sin_family = AF_INET;
                    bc.sin_port = htons(PARK_UDP_PORT_BASE);
                    bc.sin_addr.s_addr = htonl(INADDR_BROADCAST);
                    sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&bc, sizeof(bc));

                    /* 2. Direct unicast to decoded Park Code IP (same LAN or port-forwarded WAN!) */
                    if (tip != 0 && tip != s_lan_ipv4) {
                        struct sockaddr_in dst = {0};
                        dst.sin_family = AF_INET;
                        dst.sin_port = htons(tport ? tport : PARK_UDP_PORT_BASE);
                        dst.sin_addr.s_addr = htonl(tip);
                        sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&dst, sizeof(dst));
                    }

                    /* 3. Unicast to known peer IPs for reliability on broadcast-throttled routers */
                    known_peer_ip_t copy[PARK_MAX_PLAYERS];
                    int cn = 0;
                    portENTER_CRITICAL(&s_mux);
                    cn = s_peer_ip_n;
                    memcpy(copy, s_peer_ips, (size_t)cn * sizeof(known_peer_ip_t));
                    portEXIT_CRITICAL(&s_mux);
                    for (int i = 0; i < cn; i++) {
                        if (copy[i].ipv4 == tip) continue;
                        struct sockaddr_in dst = {0};
                        dst.sin_family = AF_INET;
                        dst.sin_port = htons(copy[i].port);
                        dst.sin_addr.s_addr = htonl(copy[i].ipv4);
                        sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&dst, sizeof(dst));
                    }
                    last_udp_tx = now;
                }
            }

            /* Tier 3 Internet Cloud Relay & automatic Public IP discovery:
             * - Poll every 900 ms while in an active party room
             * - Otherwise check once on connect (and back off to 60 s if offline/404 so idle TLS stays quiet!) */
            int64_t relay_iv = s_local_in_party ? 900000LL : 60000000LL;
            if (s_relay_poke || (last_relay == 0 && s_wifi_up) || (now - last_relay >= relay_iv)) {
                s_relay_poke = false;
                poll_internet_relay();
                last_relay = esp_timer_get_time();
            }
        } else if (sock >= 0) {
            close(sock);
            sock = -1;
        }

        vTaskDelay(pdMS_TO_TICKS(60));
    }

    if (sock >= 0) close(sock);
    vTaskDelete(NULL);
}

esp_err_t park_net_esp_start(void)
{
    if (s_running) return ESP_OK;
    s_running = true;

#if PARK_HAVE_BLE
    esp_err_t err = nimble_port_init();
    if (err == ESP_OK) {
        ble_hs_cfg.sync_cb = on_ble_sync;
        ble_hs_cfg.reset_cb = on_ble_reset;
        nimble_port_freertos_init(nimble_host_task);
    } else {
        ESP_LOGW(TAG, "nimble_port_init failed (%s); continuing with LAN+Internet", esp_err_to_name(err));
    }
#endif

    xTaskCreatePinnedToCore(park_net_task, "park_net", 6144, NULL, 2, NULL, 0);
    return ESP_OK;
}

void park_net_esp_stop(void)
{
    s_running = false;
#if PARK_HAVE_BLE
    if (s_ble_synced) {
        if (s_ble_scan_running) ble_gap_disc_cancel();
        if (s_ble_adv_running)  ble_gap_adv_stop();
        nimble_port_stop();
        s_ble_synced = false;
    }
#endif
}

void park_net_esp_set_ota_busy(bool busy)
{
    s_ota_busy = busy;
}

void park_net_esp_notify_state(const park_link_t *pl)
{
    if (!pl) return;
    uint8_t ble[PARK_BLE_BEACON_LEN];
    uint8_t udp[PARK_UDP_PKT_LEN];
    park_ble_encode(pl, ble);
    park_udp_encode(pl, PL_UDP_STATE, udp);

    portENTER_CRITICAL(&s_mux);
    if (memcmp(s_ble_mfg, ble, sizeof(ble)) != 0) {
        memcpy(s_ble_mfg, ble, sizeof(ble));
        s_ble_adv_dirty = true;
    }
    memcpy(s_udp_pkt, udp, sizeof(udp));
    s_local_valid = true;
    s_local_in_party = pl->local.in_party;
    s_local_is_host = pl->local.is_host;
    s_local_node_id = pl->local.node_id;
    s_local_room_id = pl->local.room_id;
    s_local_dna = cart_avatar_pack(&pl->local.avatar);
    snprintf(s_local_name, sizeof(s_local_name), "%s", pl->local.avatar.name);
    snprintf(s_local_code, sizeof(s_local_code), "%s", pl->local.room_code);
    s_local_x = pl->local.x;
    s_local_y = pl->local.y;
    s_local_dir = pl->local.dir;
    s_local_emote = pl->local.emote;
    s_local_ride = pl->local.ride_idx;
    s_local_sride = pl->local.summon_ride;
    s_local_sseq = pl->local.summon_seq;
    s_target_ipv4 = pl->target_ipv4;
    s_target_port = pl->target_port;
    portEXIT_CRITICAL(&s_mux);
}

void park_net_esp_set_network(bool wifi_up, const char *lan_ip, const char *server_url)
{
    uint32_t parsed = 0;
    if (wifi_up && lan_ip && lan_ip[0]) cart_ipv4_parse(lan_ip, &parsed);
    portENTER_CRITICAL(&s_mux);
    s_wifi_up = wifi_up;
    s_lan_ipv4 = parsed;
    if (server_url && server_url[0]) snprintf(s_server_url, sizeof(s_server_url), "%.95s", server_url);
    portEXIT_CRITICAL(&s_mux);
    if (wifi_up) s_relay_poke = true;
    lib_on_park_transport_ready(s_ble_synced, wifi_up, wifi_up, s_pub_ipv4);
}

void park_net_esp_request_relay_now(void)
{
    s_relay_poke = true;
}
