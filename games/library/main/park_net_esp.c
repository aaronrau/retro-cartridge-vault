// ESP32-S3 ParkLink 10-Player Driver:
//   - Fast NimBLE BLE 5.0 Presence Mesh (30-50 ms live adv + 50% passive scan -> smooth real-time movement!)
//   - Built-in NimBLE GATT Push-to-Talk Voice Service (0xFFF0 / 0xFFF1, MTU 247) for zero-Wi-Fi voice messages
//   - Fast LWIP LAN/WAN UDP :8091 (10 Hz movement + chunked "PV01" voice broadcast/unicast)
//   - Non-blocking /api/party Internet Relay with smart 60s backoff when unavailable
#include "park_net_esp.h"
#include "audio.h"
#include "cart_voice_codec.h"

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
#include "host/ble_att.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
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
static bool     s_local_moving;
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

/* Voice RX + 4-slot FIFO TX queue in PSRAM (up to 5.0 s / 20 KB per clip!) */
static voice_rx_t       s_vrx;
static uint8_t         *s_vrx_buf = NULL;
static uint8_t         *s_txq_buf[VOICE_QUEUE_SLOTS];
static size_t           s_txq_len[VOICE_QUEUE_SLOTS];
static uint8_t          s_txq_h = 0, s_txq_t = 0;
static volatile int     s_txq_cnt = 0;
static uint8_t         *s_vtx_cur = NULL;
static uint8_t          s_vtx_msg_id = 1;

/* Callbacks into portable lib.c state */
extern void lib_on_park_ble_beacon(const uint8_t *data, int len, int8_t rssi);
extern void lib_on_park_udp_packet(const uint8_t *data, int len, uint32_t src_ip, uint16_t src_port, bool is_lan);
extern void lib_on_park_relay_peer(uint16_t node_id, uint16_t room_id, bool is_host,
                                   uint32_t dna, const char *name, float x, float y,
                                   uint8_t dir, uint8_t emote, uint8_t ride,
                                   uint8_t sride, uint8_t sseq, uint32_t peer_ip);
extern void lib_on_park_transport_ready(bool ble_ok, bool lan_ok, bool relay_ok, uint32_t pub_ipv4);
extern void lib_on_voice_msg(uint16_t sender_id, const char *sender_name, float duration_s);

static void deliver_completed_voice(void)
{
    uint16_t sid = 0;
    char sname[10] = {0};
    uint16_t tbytes = 0;
    uint8_t *copy = NULL;

    portENTER_CRITICAL(&s_mux);
    sid = s_vrx.sender_id;
    snprintf(sname, sizeof(sname), "%s", s_vrx.sender_name);
    tbytes = s_vrx.total_bytes;
    portEXIT_CRITICAL(&s_mux);

    if (!s_vrx_buf || tbytes == 0) return;
    copy = heap_caps_malloc(tbytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) copy = malloc(tbytes);
    if (!copy) return;

    portENTER_CRITICAL(&s_mux);
    memcpy(copy, s_vrx_buf, tbytes);
    portEXIT_CRITICAL(&s_mux);

    float dur_s = (float)tbytes / (float)(VOICE_SAMPLE_RATE / 2);
    ESP_LOGI(TAG, "PTT RX complete from '%s' (0x%04X): %u B (%.2fs) -> queued for auto-play!",
             sname, (unsigned)sid, (unsigned)tbytes, dur_s);
    audio_enqueue_voice_adpcm(sid, sname, copy, tbytes);
    free(copy);
}

static void handle_rx_voice_pkt(const uint8_t *pkt, int len)
{
    if (!s_vrx_buf || !pkt || len <= VOICE_HDR_LEN) return;
    uint16_t sid = (uint16_t)pkt[8] | ((uint16_t)pkt[9] << 8);
    if (sid == 0 || sid == s_local_node_id) return;

    int64_t now = esp_timer_get_time();
    bool ready = false;
    portENTER_CRITICAL(&s_mux);
    ready = voice_rx_feed(&s_vrx, pkt, len, now);
    portEXIT_CRITICAL(&s_mux);
    if (ready) {
        deliver_completed_voice();
    }
}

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
static volatile bool s_ble_adv_running;
static volatile bool s_ble_scan_running;
static volatile bool s_ble_tx_busy;

/* Cache of nearby BLE watch addresses (learned passively from every "PK" beacon!) */
typedef struct {
    bool       used;
    uint16_t   node_id;
    ble_addr_t addr;
    int64_t    last_seen_us;
} ble_peer_addr_t;

static ble_peer_addr_t s_ble_peers[PARK_MAX_PLAYERS];

/* GATT PTT Voice Service: 0xFFF0 / Characteristic 0xFFF1 (Write-No-Response) */
static const ble_uuid16_t s_ptt_svc_uuid = BLE_UUID16_INIT(0xFFF0);
static const ble_uuid16_t s_ptt_chr_uuid = BLE_UUID16_INIT(0xFFF1);
static uint16_t s_ptt_svr_val_handle;

/* Outgoing BLE GATT client connection state (used briefly during ~0.5s PTT voice burst) */
static volatile uint16_t s_tx_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static volatile uint16_t s_tx_svc_start;
static volatile uint16_t s_tx_svc_end;
static volatile uint16_t s_tx_chr_handle;
static volatile int      s_tx_stage; /* 0=idle, 1=connecting, 2=discovering, 3=ready, -1=failed */
static volatile int      s_tx_wr_st; /* 0=pending, 1=ok, -1=err */

static int on_ptt_wr_done(uint16_t conn_handle, const struct ble_gatt_error *error,
                          struct ble_gatt_attr *attr, void *arg)
{
    (void)attr; (void)arg;
    if (conn_handle == s_tx_conn_handle) {
        s_tx_wr_st = (error && error->status == 0) ? 1 : -1;
    }
    return 0;
}

static void remember_ble_peer(uint16_t node_id, const ble_addr_t *addr)
{
    if (node_id == 0 || node_id == s_local_node_id || !addr) return;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    int free_i = -1, oldest_i = 0;
    int64_t oldest_t = INT64_MAX;
    for (int i = 0; i < PARK_MAX_PLAYERS; i++) {
        if (s_ble_peers[i].used &&
            (s_ble_peers[i].node_id == node_id || memcmp(s_ble_peers[i].addr.val, addr->val, 6) == 0)) {
            if ((node_id & 0x8000u) == 0 || (s_ble_peers[i].node_id & 0x8000u) != 0) {
                s_ble_peers[i].node_id = node_id;
            }
            s_ble_peers[i].addr = *addr;
            s_ble_peers[i].last_seen_us = now;
            portEXIT_CRITICAL(&s_mux);
            return;
        }
        if (!s_ble_peers[i].used && free_i < 0) free_i = i;
        if (s_ble_peers[i].used && s_ble_peers[i].last_seen_us < oldest_t) {
            oldest_t = s_ble_peers[i].last_seen_us;
            oldest_i = i;
        }
    }
    int idx = (free_i >= 0) ? free_i : oldest_i;
    s_ble_peers[idx].used = true;
    s_ble_peers[idx].node_id = node_id;
    s_ble_peers[idx].addr = *addr;
    s_ble_peers[idx].last_seen_us = now;
    portEXIT_CRITICAL(&s_mux);
}

static int ptt_gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t pkt[VOICE_PKT_MAX];
        uint16_t out_len = 0;
        if (ble_hs_mbuf_to_flat(ctxt->om, pkt, sizeof(pkt), &out_len) == 0 && out_len > VOICE_HDR_LEN) {
            handle_rx_voice_pkt(pkt, (int)out_len);
        }
        return 0;
    }
    return 0;
}

static const struct ble_gatt_svc_def s_ptt_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_ptt_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_ptt_chr_uuid.u,
                .access_cb = ptt_gatt_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                .val_handle = &s_ptt_svr_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static int on_ptt_disc_chr(uint16_t conn_handle, const struct ble_gatt_error *error,
                           const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (conn_handle != s_tx_conn_handle) return 0;
    if (error->status == 0 && chr) {
        s_tx_chr_handle = chr->val_handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_tx_chr_handle != 0) {
        s_tx_stage = 3; /* ready to stream! */
    } else {
        s_tx_stage = -1;
    }
    return 0;
}

static int on_ptt_disc_svc(uint16_t conn_handle, const struct ble_gatt_error *error,
                           const struct ble_gatt_svc *service, void *arg)
{
    (void)arg;
    if (conn_handle != s_tx_conn_handle) return 0;
    if (error->status == 0 && service) {
        s_tx_svc_start = service->start_handle;
        s_tx_svc_end   = service->end_handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_tx_svc_start != 0) {
        if (ble_gattc_disc_chrs_by_uuid(conn_handle, s_tx_svc_start, s_tx_svc_end,
                                        &s_ptt_chr_uuid.u, on_ptt_disc_chr, NULL) != 0) {
            s_tx_stage = -1;
        }
    } else {
        s_tx_stage = -1;
    }
    return 0;
}

static int on_ptt_mtu_done(uint16_t conn_handle, const struct ble_gatt_error *error,
                           uint16_t mtu, void *arg)
{
    (void)error; (void)mtu; (void)arg;
    if (conn_handle != s_tx_conn_handle) return 0;
    s_tx_svc_start = s_tx_svc_end = s_tx_chr_handle = 0;
    if (ble_gattc_disc_svc_by_uuid(conn_handle, &s_ptt_svc_uuid.u, on_ptt_disc_svc, NULL) != 0) {
        s_tx_stage = -1;
    }
    return 0;
}

static int park_gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) == 0) {
            if (f.mfg_data && f.mfg_data_len >= PARK_BLE_BEACON_LEN &&
                f.mfg_data[0] == 0xFF && f.mfg_data[1] == 0xFF &&
                f.mfg_data[2] == 'P' && f.mfg_data[3] == 'K') {
                uint16_t pid = (uint16_t)f.mfg_data[5] | ((uint16_t)f.mfg_data[6] << 8);
                remember_ble_peer(pid, &ev->disc.addr);
                lib_on_park_ble_beacon(f.mfg_data, f.mfg_data_len, ev->disc.rssi);
                uint32_t pip = (uint32_t)f.mfg_data[24] | ((uint32_t)f.mfg_data[25] << 8) |
                               ((uint32_t)f.mfg_data[26] << 16) | ((uint32_t)f.mfg_data[27] << 24);
                if (pip != 0 && s_lan_ipv4 != 0 && cart_ipv4_is_private(pip) &&
                    ((pip & 0xFFFF0000u) == (s_lan_ipv4 & 0xFFFF0000u))) {
                    remember_peer_ip(pip, PARK_UDP_PORT_BASE);
                }
            } else {
                /* Also discover watches currently playing an in-game BLE 2P game (advertising 0xFFF0)! */
                for (int i = 0; i < f.num_uuids16; i++) {
                    if (ble_uuid_u16(&f.uuids16[i].u) == 0xFFF0) {
                        uint16_t syn_id = (uint16_t)(((uint16_t)ev->disc.addr.val[1] << 8) |
                                                     ev->disc.addr.val[0] | 0x8000u);
                        remember_ble_peer(syn_id, &ev->disc.addr);
                        break;
                    }
                }
            }
        }
        break;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        s_ble_scan_running = false;
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        s_ble_adv_running = false;
        break;
    case BLE_GAP_EVENT_CONNECT:
        if (s_ble_tx_busy && s_tx_stage == 1) {
            if (ev->connect.status == 0) {
                s_tx_conn_handle = ev->connect.conn_handle;
                s_tx_stage = 2;
                /* Request 247-byte ATT MTU so each 236-byte PV01 voice chunk goes in 1 BLE packet! */
                if (ble_gattc_exchange_mtu(s_tx_conn_handle, on_ptt_mtu_done, NULL) != 0) {
                    on_ptt_mtu_done(s_tx_conn_handle, NULL, 23, NULL);
                }
            } else {
                s_tx_stage = -1;
            }
        } else if (ev->connect.status == 0) {
            /* Incoming peripheral GATT connection from another watch sending us a voice clip! */
            s_ble_adv_running = false;
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        if (ev->disconnect.conn.conn_handle == s_tx_conn_handle) {
            s_tx_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            if (s_tx_stage > 0) s_tx_stage = -1;
        } else {
            /* Incoming peer finished sending voice clip -> resume our beacon advertising right away */
            s_ble_adv_running = false;
            s_ble_adv_dirty = true;
        }
        break;
    default:
        break;
    }
    return 0;
}

static void ble_update_adv(void)
{
    if (!s_ble_synced || !s_running || s_ota_busy || s_ble_tx_busy) return;
    uint8_t mfg[PARK_BLE_BEACON_LEN];
    portENTER_CRITICAL(&s_mux);
    memcpy(mfg, s_ble_mfg, sizeof(mfg));
    s_ble_adv_dirty = false;
    portEXIT_CRITICAL(&s_mux);

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.mfg_data = mfg;
    fields.mfg_data_len = PARK_BLE_BEACON_LEN;

    /* Update advertising payload IN-PLACE without stopping/restarting advertising so live movement
     * packets NEVER get starved while walking! Only start advertising if not currently active. */
    if (ble_gap_adv_active()) {
        if (ble_gap_adv_set_fields(&fields) == 0) {
            s_ble_adv_running = true;
            return;
        }
        ble_gap_adv_stop();
        s_ble_adv_running = false;
    }

    if (ble_gap_adv_set_fields(&fields) == 0) {
        struct ble_gap_adv_params ap;
        memset(&ap, 0, sizeof(ap));
        ap.conn_mode = BLE_GAP_CONN_MODE_UND; /* Connectable for instant BLE GATT PTT voice + passive PK beacons! */
        ap.disc_mode = BLE_GAP_DISC_MODE_GEN;
        ap.itvl_min = 48;  /* 30 ms — ensures 3-4 beacons transmit between every movement update! */
        ap.itvl_max = 80;  /* 50 ms */
        if (ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &ap, park_gap_event, NULL) == 0) {
            s_ble_adv_running = true;
        }
    }
}

static void ble_ensure_scan(void)
{
    if (!s_ble_synced || !s_running || s_ble_tx_busy) return;
    if (s_ota_busy) {
        if (s_ble_scan_running) { ble_gap_disc_cancel(); s_ble_scan_running = false; }
        if (ble_gap_adv_active()) { ble_gap_adv_stop(); s_ble_adv_running = false; }
        return;
    }
    if (!s_ble_scan_running && !ble_gap_disc_active()) {
        struct ble_gap_disc_params dp;
        memset(&dp, 0, sizeof(dp));
        dp.passive = 1;           /* Passive scan: hears connectable & non-connectable PK beacons cleanly */
        dp.filter_duplicates = 0; /* Receive every live position & avatar update immediately! */
        dp.itvl = 80;             /* 50 ms interval */
        dp.window = 40;           /* 25 ms window (50% duty cycle -> fast < 80 ms peer tracking!) */
        if (ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &dp, park_gap_event, NULL) == 0) {
            s_ble_scan_running = true;
        }
    }
}

/* Stream a complete "PV01" ADPCM clip over BLE GATT (0xFFF0/0xFFF1) to one nearby BLE watch */
static void ble_send_voice_to_peer(const ble_peer_addr_t *peer, uint8_t msg_id,
                                   uint16_t nid, const char *sname,
                                   const uint8_t *adpcm, size_t len)
{
    if (!s_ble_synced || !peer || !adpcm || len == 0) return;

    s_ble_tx_busy = true;
    if (ble_gap_disc_active()) {
        ble_gap_disc_cancel();
        s_ble_scan_running = false;
    }
    vTaskDelay(pdMS_TO_TICKS(25));

    s_tx_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_tx_chr_handle = 0;
    s_tx_stage = 1;

    struct ble_gap_conn_params cp;
    memset(&cp, 0, sizeof(cp));
    cp.scan_itvl = 48;
    cp.scan_window = 32;
    cp.itvl_min = 6;   /* 7.5 ms fast connection interval for ~25 KB/s voice transfer! */
    cp.itvl_max = 12;  /* 15 ms */
    cp.latency = 0;
    cp.supervision_timeout = 200;

    int rc = ble_gap_connect(s_own_addr_type, &peer->addr, 2200, &cp, park_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "PTT BLE connect to 0x%04X rc=%d", (unsigned)peer->node_id, rc);
        s_tx_stage = 0;
        s_ble_tx_busy = false;
        return;
    }

    /* Wait up to 2.4 s for connect + MTU + GATT char discovery */
    for (int w = 0; w < 240 && (s_tx_stage == 1 || s_tx_stage == 2); w++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (s_tx_stage == 3 && s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE && s_tx_chr_handle != 0) {
        int total_chunks = (int)((len + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
        uint8_t pkt[VOICE_PKT_MAX];
        int sent = 0;
        for (int ci = 0; ci < total_chunks && s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE; ci++) {
            int plen = voice_pack_chunk(pkt, msg_id, nid, sname, adpcm, len, ci);
            if (plen <= 0) break;
            /* Reliable acknowledged ATT Write-With-Response -> 0% chunk loss even on 3.5s clips during Wi-Fi coex! */
            int ok = 0;
            for (int tries = 0; tries < 3 && s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE; tries++) {
                s_tx_wr_st = 0;
                int wrc = ble_gattc_write_flat(s_tx_conn_handle, s_tx_chr_handle, pkt, (uint16_t)plen,
                                               on_ptt_wr_done, NULL);
                if (wrc != 0) {
                    vTaskDelay(pdMS_TO_TICKS(15));
                    continue;
                }
                for (int w = 0; w < 60 && s_tx_wr_st == 0 && s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE; w++) {
                    vTaskDelay(pdMS_TO_TICKS(5));
                }
                if (s_tx_wr_st == 1) { ok = 1; break; }
            }
            if (!ok) {
                ESP_LOGW(TAG, "PTT BLE TX aborted at chunk %d/%d (st=%d)", ci, total_chunks, (int)s_tx_wr_st);
                break;
            }
            sent++;
        }
        ESP_LOGI(TAG, "PTT BLE TX -> 0x%04X: %d/%d chunks (%u B)",
                 (unsigned)peer->node_id, sent, total_chunks, (unsigned)len);
        vTaskDelay(pdMS_TO_TICKS(60)); /* drain last ACK cleanly before disconnect */
    }

    if (s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_tx_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        for (int w = 0; w < 30 && s_tx_conn_handle != BLE_HS_CONN_HANDLE_NONE; w++) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    s_tx_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_tx_stage = 0;
    s_ble_tx_busy = false;
    s_ble_adv_dirty = true;
}

static void on_ble_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    ble_att_set_preferred_mtu(247);
    s_ble_synced = true;
    ESP_LOGI(TAG, "NimBLE ParkLink 10P fast mesh + GATT PTT voice online!");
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
    s_ble_tx_busy = false;
    s_tx_conn_handle = BLE_HS_CONN_HANDLE_NONE;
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

static bool poll_internet_relay(void)
{
    if (!s_wifi_up || s_ota_busy || !s_server_url[0]) return false;
    bool ok = false;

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
    if (!resp) return false;
    resp[0] = '\0';
    relay_buf_t rb = {.buf = resp, .len = 0, .cap = 4096};

    esp_http_client_config_t hc = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 2000,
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
            ok = true;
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
    return ok;
}

static void transmit_pending_voice(int sock)
{
    if (s_txq_cnt <= 0 || !s_vtx_cur) return;

    size_t vlen = 0;
    uint8_t mid = 0;
    uint16_t nid = 0;
    char sname[CART_AVATAR_NAME_MAX] = {0};
    uint32_t tip = 0;
    uint16_t tport = PARK_UDP_PORT_BASE;
    int q_rem = 0;

    portENTER_CRITICAL(&s_mux);
    if (s_txq_cnt > 0 && s_txq_buf[s_txq_h]) {
        vlen = s_txq_len[s_txq_h];
        if (vlen > VOICE_MAX_ADPCM) vlen = VOICE_MAX_ADPCM;
        memcpy(s_vtx_cur, s_txq_buf[s_txq_h], vlen);
        s_txq_h = (uint8_t)((s_txq_h + 1) % VOICE_QUEUE_SLOTS);
        s_txq_cnt--;
        q_rem = s_txq_cnt;
        mid = ++s_vtx_msg_id;
        if (mid == 0) mid = ++s_vtx_msg_id;
    }
    nid = s_local_node_id;
    snprintf(sname, sizeof(sname), "%s", s_local_name);
    tip = s_target_ipv4;
    tport = s_target_port;
    portEXIT_CRITICAL(&s_mux);

    if (vlen == 0 || vlen > VOICE_MAX_ADPCM) return;
    int total_chunks = (int)((vlen + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
    ESP_LOGI(TAG, "PTT TX sending msg=%u (%u B, %d chunks, q_rem=%d)...",
             (unsigned)mid, (unsigned)vlen, total_chunks, q_rem);

    /* 1. Fast LAN/WAN UDP burst ONLY when Wi-Fi peers exist (avoid 800ms delay when peer is BLE-only!) */
    if (sock >= 0 && s_wifi_up) {
        known_peer_ip_t peers_ip[PARK_MAX_PLAYERS];
        int pn = 0;
        portENTER_CRITICAL(&s_mux);
        pn = s_peer_ip_n;
        memcpy(peers_ip, s_peer_ips, (size_t)pn * sizeof(known_peer_ip_t));
        portEXIT_CRITICAL(&s_mux);

        if (pn > 0 || (tip != 0 && tip != s_lan_ipv4)) {
            uint8_t pkt[VOICE_PKT_MAX];
            for (int pass = 0; pass < 2; pass++) {
                for (int ci = 0; ci < total_chunks; ci++) {
                    int plen = voice_pack_chunk(pkt, mid, nid, sname, s_vtx_cur, vlen, ci);
                    if (plen <= 0) break;

                    struct sockaddr_in bc = {0};
                    bc.sin_family = AF_INET;
                    bc.sin_port = htons(PARK_UDP_PORT_BASE);
                    bc.sin_addr.s_addr = htonl(INADDR_BROADCAST);
                    sendto(sock, pkt, (size_t)plen, 0, (struct sockaddr *)&bc, sizeof(bc));

                    if (tip != 0 && tip != s_lan_ipv4) {
                        struct sockaddr_in dst = {0};
                        dst.sin_family = AF_INET;
                        dst.sin_port = htons(tport ? tport : PARK_UDP_PORT_BASE);
                        dst.sin_addr.s_addr = htonl(tip);
                        sendto(sock, pkt, (size_t)plen, 0, (struct sockaddr *)&dst, sizeof(dst));
                    }
                    for (int i = 0; i < pn; i++) {
                        if (peers_ip[i].ipv4 == tip) continue;
                        struct sockaddr_in dst = {0};
                        dst.sin_family = AF_INET;
                        dst.sin_port = htons(peers_ip[i].port);
                        dst.sin_addr.s_addr = htonl(peers_ip[i].ipv4);
                        sendto(sock, pkt, (size_t)plen, 0, (struct sockaddr *)&dst, sizeof(dst));
                    }
                    vTaskDelay(pdMS_TO_TICKS(6));
                }
            }
        }
    }

#if PARK_HAVE_BLE
    /* 2. Direct BLE GATT Voice Stream to all nearby BLE watches (works even with ZERO Wi-Fi!) */
    if (s_ble_synced && !s_ota_busy) {
        ble_peer_addr_t targets[PARK_MAX_PLAYERS];
        int tn = 0;
        int64_t now = esp_timer_get_time();
        portENTER_CRITICAL(&s_mux);
        for (int i = 0; i < PARK_MAX_PLAYERS; i++) {
            if (s_ble_peers[i].used && (now - s_ble_peers[i].last_seen_us) < 15000000LL) {
                targets[tn++] = s_ble_peers[i];
            }
        }
        portEXIT_CRITICAL(&s_mux);

        for (int i = 0; i < tn && i < 4; i++) {
            ble_send_voice_to_peer(&targets[i], mid, nid, sname, s_vtx_cur, vlen);
        }
        ble_update_adv();
        ble_ensure_scan();
    }
#endif
}

static void park_net_task(void *arg)
{
    (void)arg;
    int sock = -1;
    int64_t last_udp_tx = 0;
    int64_t last_ble_tx = 0;
    int64_t last_relay  = 0;
    bool    relay_ok    = true;

    while (s_running) {
        int64_t now = esp_timer_get_time();

        /* Flush any partial incoming voice clip after generous 1500ms tail timeout (handles Wi-Fi/BLE coex!) */
        bool timed_out_voice = false;
        portENTER_CRITICAL(&s_mux);
        timed_out_voice = voice_rx_check_timeout(&s_vrx, now, 1500000LL);
        portEXIT_CRITICAL(&s_mux);
        if (timed_out_voice) deliver_completed_voice();

        /* Priority: immediately drain any queued Push-to-Talk voice clips! */
        if (s_txq_cnt > 0) {
            transmit_pending_voice(sock);
            continue;
        }

#if PARK_HAVE_BLE
        if (s_ble_synced && !s_ble_tx_busy) {
            /* Restart BLE adv immediately after GATT disconnect, or refresh in-place every >= 130 ms */
            if (!ble_gap_adv_active() || (s_ble_adv_dirty && (now - last_ble_tx >= 130000LL))) {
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
                    struct timeval tv = {.tv_sec = 0, .tv_usec = 25000};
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
                /* Drain incoming UDP packets (both "PL10" movement & "PV01" PTT voice chunks!) */
                uint8_t rx[VOICE_PKT_MAX + 8];
                struct sockaddr_in from = {0};
                socklen_t flen = sizeof(from);
                for (int k = 0; k < 16; k++) {
                    int r = recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr *)&from, &flen);
                    if (r <= 0) break;
                    uint32_t sip = ntohl(from.sin_addr.s_addr);
                    uint16_t sport = ntohs(from.sin_port);
                    if (r > VOICE_HDR_LEN && rx[0] == 'P' && rx[1] == 'V' && rx[2] == '0' && rx[3] == '1') {
                        handle_rx_voice_pkt(rx, r);
                    } else if (r >= PARK_UDP_PKT_LEN) {
                        bool is_lan = (s_lan_ipv4 != 0 && ((sip & 0xFFFF0000u) == (s_lan_ipv4 & 0xFFFF0000u))) ||
                                      cart_ipv4_is_private(sip);
                        remember_peer_ip(sip, sport);
                        lib_on_park_udp_packet(rx, r, sip, sport, is_lan);
                    }
                }

                /* Transmit UDP movement heartbeat (100 ms walking, 350 ms idle, 1500 ms in Low Power Mode!)
                 * Socket RX stays 100% live so incoming Wi-Fi audio ("PV01") wakes the watch immediately! */
                int64_t udp_iv = s_local_moving ? 100000LL : (lib_is_low_power() ? 1500000LL : 350000LL);
                if (s_local_valid && (now - last_udp_tx >= udp_iv)) {
                    uint8_t pkt[PARK_UDP_PKT_LEN];
                    uint32_t tip;
                    uint16_t tport;
                    portENTER_CRITICAL(&s_mux);
                    memcpy(pkt, s_udp_pkt, sizeof(pkt));
                    tip = s_target_ipv4;
                    tport = s_target_port;
                    portEXIT_CRITICAL(&s_mux);

                    struct sockaddr_in bc = {0};
                    bc.sin_family = AF_INET;
                    bc.sin_port = htons(PARK_UDP_PORT_BASE);
                    bc.sin_addr.s_addr = htonl(INADDR_BROADCAST);
                    sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&bc, sizeof(bc));

                    if (tip != 0 && tip != s_lan_ipv4) {
                        struct sockaddr_in dst = {0};
                        dst.sin_family = AF_INET;
                        dst.sin_port = htons(tport ? tport : PARK_UDP_PORT_BASE);
                        dst.sin_addr.s_addr = htonl(tip);
                        sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&dst, sizeof(dst));
                    }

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

            /* Tier 3 Internet Cloud Relay (backs off 60 s on non-200 so BLE & LAN UDP never stall!) */
            int64_t relay_iv = (!relay_ok) ? 60000000LL : (s_local_in_party ? 3000000LL : 60000000LL);
            if (s_relay_poke || (last_relay == 0 && s_wifi_up) || (now - last_relay >= relay_iv)) {
                s_relay_poke = false;
                relay_ok = poll_internet_relay();
                last_relay = esp_timer_get_time();
            }
        } else if (sock >= 0) {
            close(sock);
            sock = -1;
        }

        vTaskDelay(pdMS_TO_TICKS(35));
    }

    if (sock >= 0) close(sock);
    vTaskDelete(NULL);
}

esp_err_t park_net_esp_start(void)
{
    if (s_running) return ESP_OK;
    s_running = true;

    s_vrx_buf = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_vtx_cur = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    for (int i = 0; i < VOICE_QUEUE_SLOTS; i++) {
        s_txq_buf[i] = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    voice_rx_init(&s_vrx, s_vrx_buf);

#if PARK_HAVE_BLE
    esp_log_level_set("NimBLE", ESP_LOG_WARN);
    esp_err_t err = nimble_port_init();
    if (err == ESP_OK) {
        ble_hs_cfg.sync_cb = on_ble_sync;
        ble_hs_cfg.reset_cb = on_ble_reset;
        ble_svc_gap_init();
        ble_svc_gatt_init();
        ble_svc_gap_device_name_set("RETROARC");
        ble_gatts_count_cfg(s_ptt_gatt_svcs);
        ble_gatts_add_svcs(s_ptt_gatt_svcs);
        nimble_port_freertos_init(nimble_host_task);
    } else {
        ESP_LOGW(TAG, "nimble_port_init failed (%s); continuing with LAN+Internet", esp_err_to_name(err));
    }
#endif

    xTaskCreatePinnedToCore(park_net_task, "park_net", 6144, NULL, 3, NULL, 0);
    return ESP_OK;
}

void park_net_esp_stop(void)
{
    s_running = false;
#if PARK_HAVE_BLE
    if (s_ble_synced) {
        if (ble_gap_disc_active()) ble_gap_disc_cancel();
        if (ble_gap_adv_active())  ble_gap_adv_stop();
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
    s_local_moving = pl->local.moving;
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

void park_net_esp_send_voice(const uint8_t *adpcm, size_t len)
{
    if (!adpcm || len == 0) return;
    if (len > VOICE_MAX_ADPCM) len = VOICE_MAX_ADPCM;
    portENTER_CRITICAL(&s_mux);
    if (s_txq_cnt >= VOICE_QUEUE_SLOTS) {
        s_txq_h = (uint8_t)((s_txq_h + 1) % VOICE_QUEUE_SLOTS);
        s_txq_cnt--;
    }
    uint8_t *dst = s_txq_buf[s_txq_t];
    if (dst) {
        memcpy(dst, adpcm, len);
        s_txq_len[s_txq_t] = len;
        s_txq_t = (uint8_t)((s_txq_t + 1) % VOICE_QUEUE_SLOTS);
        s_txq_cnt++;
    }
    portEXIT_CRITICAL(&s_mux);
}

void park_net_esp_send_test_voice(void)
{
    int16_t *pcm = heap_caps_malloc(8000 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *enc = heap_caps_malloc(VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pcm && enc) {
        int n = voice_synth_test_clip(pcm, 8000);
        size_t nb = voice_adpcm_encode(pcm, n, enc, VOICE_MAX_ADPCM);
        if (nb > 0) park_net_esp_send_voice(enc, nb);
    }
    free(pcm);
    free(enc);
}

void park_net_esp_send_long_test_voice(void)
{
    /* Synthesize a full 5.00 s (93-chunk, 20,000 B) max-length test clip! */
    int n = VOICE_MAX_SAMPLES;
    int16_t *pcm = heap_caps_malloc((size_t)n * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *enc = heap_caps_malloc(VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pcm && enc) {
        int pos = 0;
        while (pos < n) {
            int take = (n - pos > 6000) ? 6000 : (n - pos);
            int got = voice_synth_test_clip(pcm + pos, take);
            if (got <= 0) break;
            pos += got;
        }
        size_t nb = voice_adpcm_encode(pcm, pos, enc, VOICE_MAX_ADPCM);
        if (nb > 0) park_net_esp_send_voice(enc, nb);
    }
    free(pcm);
    free(enc);
}
