// Ring Road Bluetooth LE multiplayer transport on ESP32-S3 (ESP-IDF NimBLE).
//
// Design goals:
//   - Zero NVS dependency (partitions.csv has no nvs partition: CONFIG_BT_NIMBLE_NVS_PERSIST=n,
//     CONFIG_ESP_PHY_CALIBRATION_AND_DATA_STORAGE=n, CONFIG_BT_NIMBLE_SECURITY_ENABLE=n).
//   - Non-blocking for the Core 1 60 fps game/render loop: all NimBLE GAP/GATT operations run on
//     the NimBLE host task (Core 0) via nimble_port_get_dflt_eventq().
//   - Three modes sharing the exact same custom 128-bit Ring Road service & 20-byte packets:
//       * AUTO (default): simultaneously advertises (with "RA" tag) and scans at low duty.
//         - Sees another AUTO board -> higher BLE MAC connects as Central (Guest), lower accepts as Host.
//         - Sees a dedicated HOST board -> connects immediately as Central (Guest).
//         - Seen by a dedicated JOIN board -> accepts immediately as Peripheral (Host).
//       * HOST: Peripheral-only fast advertising.
//       * JOIN: Central-only fast scanning.
#include "ble_mp.h"
#include "cart_voice.h"

#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "ble_mp";

#define PKT_MAX 20
#define RX_Q_N  16
#define TX_Q_N  12

/* Custom 128-bit UUIDs ("RINGROADMP" + 0x0001 / 0x0002), little-endian byte order for NimBLE. */
static const ble_uuid128_t s_svc_uuid = BLE_UUID128_INIT(
    0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x50, 0x4D,
    0x44, 0x41, 0x4F, 0x52, 0x47, 0x4E, 0x49, 0x52);

static const ble_uuid128_t s_chr_uuid = BLE_UUID128_INIT(
    0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x50, 0x4D,
    0x44, 0x41, 0x4F, 0x52, 0x47, 0x4E, 0x49, 0x52);

/* 4-byte manufacturer data included in AUTO advertisements (company 0xFFFF + "RA"). */
static const uint8_t s_auto_mfg[4] = {0xFF, 0xFF, 'R', 'A'};

typedef struct {
    uint8_t len;
    uint8_t data[PKT_MAX];
} pkt_slot_t;

enum { CMD_NONE, CMD_HOST, CMD_JOIN, CMD_AUTO, CMD_STOP };
enum { ROLE_OFF, ROLE_HOST, ROLE_JOIN, ROLE_AUTO };

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static volatile bool s_inited;
static volatile bool s_synced;
static volatile int s_state = PLAT_MP_OFF;
static volatile bool s_is_host;
static volatile int8_t s_rssi;
static volatile uint8_t s_pending_cmd = CMD_NONE;

/* RX ring (Core 0 NimBLE writes, Core 1 game loop reads) */
static pkt_slot_t s_rx_q[RX_Q_N];
static uint8_t s_rx_h, s_rx_t;

/* TX ring (Core 1 game loop writes, Core 0 NimBLE drains) */
static pkt_slot_t s_tx_q[TX_Q_N];
static uint8_t s_tx_h, s_tx_t;

/* NimBLE host-task-only state */
static uint8_t s_own_addr_type;
static uint8_t s_own_addr[6];
static uint8_t s_want_role = ROLE_OFF;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool s_conn_is_host;
static uint16_t s_svr_val_handle;
static uint16_t s_peer_svc_start, s_peer_svc_end;
static uint16_t s_peer_val_handle, s_peer_cccd_handle;
static bool s_peer_subscribed;
static int64_t s_last_rssi_us;

static struct ble_npl_event s_work_ev;
static volatile bool s_work_queued;
static const ble_uuid16_t s_cv_adv_uuid = BLE_UUID16_INIT(0xFFF0);
static struct ble_npl_event s_cv_resume_ev;
bool cart_voice_game_owns_ble(void) { return true; }

static int gap_event_cb(struct ble_gap_event *event, void *arg);
static void start_role(void);

static void rx_push(const uint8_t *data, size_t len)
{
    if (len == 0 || len > PKT_MAX) return;
    portENTER_CRITICAL(&s_mux);
    uint8_t next = (uint8_t)((s_rx_t + 1) % RX_Q_N);
    if (next == s_rx_h) s_rx_h = (uint8_t)((s_rx_h + 1) % RX_Q_N);
    s_rx_q[s_rx_t].len = (uint8_t)len;
    memcpy(s_rx_q[s_rx_t].data, data, len);
    s_rx_t = next;
    portEXIT_CRITICAL(&s_mux);
}

static void tx_clear(void)
{
    portENTER_CRITICAL(&s_mux);
    s_tx_h = s_tx_t = 0;
    portEXIT_CRITICAL(&s_mux);
}

static void rx_clear(void)
{
    portENTER_CRITICAL(&s_mux);
    s_rx_h = s_rx_t = 0;
    portEXIT_CRITICAL(&s_mux);
}

static void set_state(plat_mp_state_t st) { s_state = (int)st; cart_voice_ble_set_mp_busy(st != PLAT_MP_OFF); cart_voice_ble_set_mp_conn(st == PLAT_MP_CONNECTED ? s_conn_handle : BLE_HS_CONN_HANDLE_NONE); }

static void schedule_work(void)
{
    if (!s_inited) return;
    bool need = false;
    portENTER_CRITICAL(&s_mux);
    if (!s_work_queued) {
        s_work_queued = true;
        need = true;
    }
    portEXIT_CRITICAL(&s_mux);
    if (need) ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_work_ev);
}

/* ------------------------------------------------------------------ GATT Server (Host) */

static int gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t buf[PKT_MAX];
        uint16_t out_len = 0;
        int rc = ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &out_len);
        if (rc == 0 && out_len > 0) {
            rx_push(buf, out_len);
            if (s_conn_is_host && s_conn_handle != BLE_HS_CONN_HANDLE_NONE && s_state == PLAT_MP_CONNECTING) {
                s_peer_subscribed = true;
                set_state(PLAT_MP_CONNECTED);
            }
        }
        return 0;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        static const uint8_t tag[4] = {'R', 'R', 'M', 'P'};
        return os_mbuf_append(ctxt->om, tag, sizeof(tag)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_chr_uuid.u,
                .access_cb = gatt_access_cb,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_svr_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

/* ------------------------------------------------------------------ GATT Client (Guest) */

static int on_subscribe_done(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg)
{
    (void)attr;
    (void)arg;
    if (conn_handle != s_conn_handle) return 0;
    if (error->status == 0) {
        ESP_LOGI(TAG, "Guest subscribed to host (val=%u cccd=%u)", s_peer_val_handle, s_peer_cccd_handle);
        set_state(PLAT_MP_CONNECTED);
    } else {
        ESP_LOGW(TAG, "Subscribe failed status=%d; terminating", error->status);
        ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }
    return 0;
}

static int on_disc_dsc(uint16_t conn_handle, const struct ble_gatt_error *error,
                       uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    (void)chr_val_handle;
    (void)arg;
    if (conn_handle != s_conn_handle) return 0;
    if (error->status == 0 && dsc) {
        if (ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) s_peer_cccd_handle = dsc->handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_peer_cccd_handle != 0) {
        uint8_t val[2] = {0x01, 0x00};
        int rc = ble_gattc_write_flat(conn_handle, s_peer_cccd_handle, val, sizeof(val), on_subscribe_done, NULL);
        if (rc != 0) {
            ESP_LOGW(TAG, "CCCD write failed rc=%d", rc);
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        return 0;
    }
    ESP_LOGW(TAG, "CCCD discovery failed status=%d", error->status);
    ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    return 0;
}

static int on_disc_chr(uint16_t conn_handle, const struct ble_gatt_error *error,
                       const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (conn_handle != s_conn_handle) return 0;
    if (error->status == 0 && chr) {
        s_peer_val_handle = chr->val_handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_peer_val_handle != 0) {
        int rc = ble_gattc_disc_all_dscs(conn_handle, s_peer_val_handle, s_peer_svc_end, on_disc_dsc, NULL);
        if (rc != 0) {
            ESP_LOGW(TAG, "disc_all_dscs rc=%d", rc);
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        return 0;
    }
    ESP_LOGW(TAG, "Char discovery failed status=%d", error->status);
    ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    return 0;
}

static int on_disc_svc(uint16_t conn_handle, const struct ble_gatt_error *error,
                       const struct ble_gatt_svc *service, void *arg)
{
    (void)arg;
    if (conn_handle != s_conn_handle) return 0;
    if (error->status == 0 && service) {
        s_peer_svc_start = service->start_handle;
        s_peer_svc_end = service->end_handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_peer_svc_start != 0) {
        int rc = ble_gattc_disc_chrs_by_uuid(conn_handle, s_peer_svc_start, s_peer_svc_end,
                                             &s_chr_uuid.u, on_disc_chr, NULL);
        if (rc != 0) {
            ESP_LOGW(TAG, "disc_chrs rc=%d", rc);
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        return 0;
    }
    ESP_LOGW(TAG, "Service discovery failed status=%d", error->status);
    ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    return 0;
}

/* ------------------------------------------------------------------ GAP */

static bool parse_ringroad_adv(const struct ble_gap_disc_desc *disc, bool *peer_is_auto)
{
    *peer_is_auto = false;
    if (disc->event_type != BLE_HCI_ADV_RPT_EVTYPE_ADV_IND &&
        disc->event_type != BLE_HCI_ADV_RPT_EVTYPE_DIR_IND) return false;
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, disc->data, disc->length_data) != 0) return false;
    bool match = false;
    for (int i = 0; i < fields.num_uuids128; i++) {
        if (ble_uuid_cmp(&fields.uuids128[i].u, &s_svc_uuid.u) == 0) { match = true; break; }
    }
    if (!match) return false;
    if (fields.mfg_data && fields.mfg_data_len >= 4 &&
        fields.mfg_data[2] == 'R' && fields.mfg_data[3] == 'A') {
        *peer_is_auto = true;
    }
    return true;
}

static void start_advertising(bool is_auto)
{
    if (!s_synced) return;
    if (ble_gap_adv_active()) ble_gap_adv_stop();

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &s_svc_uuid;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;
    fields.uuids16 = &s_cv_adv_uuid;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 1;
    if (is_auto) {
        fields.mfg_data = s_auto_mfg;
        fields.mfg_data_len = sizeof(s_auto_mfg);
    }
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "adv_set_fields rc=%d", rc);
        return;
    }

    struct ble_hs_adv_fields rsp;
    memset(&rsp, 0, sizeof(rsp));
    static const char NAME[] = "RINGROAD";
    rsp.name = (uint8_t *)NAME;
    rsp.name_len = sizeof(NAME) - 1;
    rsp.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (rc != 0) ESP_LOGW(TAG, "adv_rsp_set_fields rc=%d", rc);

    struct ble_gap_adv_params params;
    memset(&params, 0, sizeof(params));
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    params.itvl_min = is_auto ? 128 : 48;  /* 80 ms in AUTO, 30 ms in HOST */
    params.itvl_max = is_auto ? 192 : 80;  /* 120 ms in AUTO, 50 ms in HOST */
    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "adv_start rc=%d", rc);
    } else if (!is_auto) {
        set_state(PLAT_MP_HOSTING);
        ESP_LOGI(TAG, "Advertising as RINGROAD Host");
    }
}

static void start_scanning(bool is_auto)
{
    if (!s_synced) return;
    if (ble_gap_disc_active()) ble_gap_disc_cancel();

    struct ble_gap_disc_params params;
    memset(&params, 0, sizeof(params));
    params.filter_duplicates = 1;
    params.passive = 0;
    params.itvl = is_auto ? 160 : 48;   /* 100 ms in AUTO, 30 ms in JOIN */
    params.window = 24;                 /* 15 ms window */
    int rc = ble_gap_disc(s_own_addr_type, is_auto ? 10000 : 15000, &params, gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "ble_gap_disc rc=%d", rc);
    } else if (!is_auto) {
        set_state(PLAT_MP_SCANNING);
        ESP_LOGI(TAG, "Scanning for RINGROAD Host");
    }
}

static void start_role(void)
{
    if (!s_synced || s_conn_handle != BLE_HS_CONN_HANDLE_NONE) return;
    if (s_want_role == ROLE_HOST) {
        s_is_host = true;
        start_advertising(false);
    } else if (s_want_role == ROLE_JOIN) {
        s_is_host = false;
        start_scanning(false);
    } else if (s_want_role == ROLE_AUTO) {
        s_is_host = false;
        start_advertising(true);
        start_scanning(true);
        set_state(PLAT_MP_AUTO);
        ESP_LOGI(TAG, "Auto-detect active (advertising + scanning for RINGROAD)");
    } else {
        set_state(PLAT_MP_OFF);
    }
}

static void stop_all_radio(void)
{
    if (ble_gap_adv_active()) ble_gap_adv_stop();
    if (ble_gap_disc_active()) ble_gap_disc_cancel();
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }
    s_peer_svc_start = s_peer_svc_end = 0;
    s_peer_val_handle = s_peer_cccd_handle = 0;
    s_peer_subscribed = false;
    s_rssi = 0;
    tx_clear();
    rx_clear();
}

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    if (cart_voice_ble_handle_gap(event)) return 0;
    switch (event->type) {
    case BLE_GAP_EVENT_DISC: {
        if ((s_want_role != ROLE_JOIN && s_want_role != ROLE_AUTO) ||
            s_conn_handle != BLE_HS_CONN_HANDLE_NONE || s_state == PLAT_MP_CONNECTING) return 0;
        bool peer_is_auto = false;
        if (!parse_ringroad_adv(&event->disc, &peer_is_auto)) return 0;
        if (s_want_role == ROLE_AUTO && peer_is_auto) {
            /* Deterministic tie-break: higher BLE MAC initiates Central connection, lower stays Peripheral Host */
            if (memcmp(s_own_addr, event->disc.addr.val, 6) <= 0) return 0;
        }
        ESP_LOGI(TAG, "Found RINGROAD %s (rssi %d); connecting...",
                 peer_is_auto ? "Auto peer" : "Host", event->disc.rssi);
        s_rssi = event->disc.rssi;
        if (ble_gap_disc_active()) ble_gap_disc_cancel();
        if (ble_gap_adv_active()) ble_gap_adv_stop();
        set_state(PLAT_MP_CONNECTING);
        {
            struct ble_gap_conn_params cp;
            memset(&cp, 0, sizeof(cp));
            cp.scan_itvl = 16;
            cp.scan_window = 16;
            cp.itvl_min = 6;               /* 7.5 ms */
            cp.itvl_max = 10;              /* 12.5 ms */
            cp.latency = 0;
            cp.supervision_timeout = 300;  /* 3.0 s */
            cp.min_ce_len = 0;
            cp.max_ce_len = 0;
            int rc = ble_gap_connect(s_own_addr_type, &event->disc.addr, 6000, &cp, gap_event_cb, NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "ble_gap_connect rc=%d", rc);
                start_role();
            }
        }
        return 0;
    }

    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE && s_state != PLAT_MP_CONNECTING) {
            if (s_want_role == ROLE_JOIN) start_scanning(false);
            else if (s_want_role == ROLE_AUTO) start_scanning(true);
        }
        return 0;

    case BLE_GAP_EVENT_CONNECT: {
        if (event->connect.status != 0) {
            ESP_LOGW(TAG, "Connect failed status=%d", event->connect.status);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            start_role();
            return 0;
        }
        if (s_want_role == ROLE_OFF) {
            ble_gap_terminate(event->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            return 0;
        }
        if (ble_gap_adv_active()) ble_gap_adv_stop();
        if (ble_gap_disc_active()) ble_gap_disc_cancel();

        s_conn_handle = event->connect.conn_handle;
        s_peer_svc_start = s_peer_svc_end = 0;
        s_peer_val_handle = s_peer_cccd_handle = 0;
        s_peer_subscribed = false;
        tx_clear();
        rx_clear();

        struct ble_gap_conn_desc desc;
        bool as_host = (s_want_role == ROLE_HOST);
        if (ble_gap_conn_find(s_conn_handle, &desc) == 0) {
            as_host = (desc.role == BLE_GAP_ROLE_SLAVE);
        }
        s_conn_is_host = as_host;
        s_is_host = as_host;
        set_state(PLAT_MP_CONNECTING);

        if (as_host) {
            struct ble_gap_upd_params upd = {
                .itvl_min = 6,
                .itvl_max = 10,
                .latency = 0,
                .supervision_timeout = 300,
                .min_ce_len = 0,
                .max_ce_len = 0,
            };
            ble_gap_update_params(s_conn_handle, &upd);
            ESP_LOGI(TAG, "Connected as Host (handle=%u), waiting for subscribe", s_conn_handle);
        } else {
            ESP_LOGI(TAG, "Connected as Guest (handle=%u), discovering service", s_conn_handle);
            int rc = ble_gattc_disc_svc_by_uuid(s_conn_handle, &s_svc_uuid.u, on_disc_svc, NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "disc_svc rc=%d", rc);
                ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            }
        }
        return 0;
    }

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.conn_handle == s_conn_handle && event->subscribe.attr_handle == s_svr_val_handle) {
            s_peer_subscribed = event->subscribe.cur_notify != 0;
            if (s_peer_subscribed && s_conn_is_host) {
                ESP_LOGI(TAG, "Host peer subscribed -> LINKED");
                set_state(PLAT_MP_CONNECTED);
            }
        }
        return 0;

    case BLE_GAP_EVENT_NOTIFY_RX:
        if (event->notify_rx.conn_handle == s_conn_handle && event->notify_rx.om) {
            uint8_t buf[PKT_MAX];
            uint16_t out_len = 0;
            if (ble_hs_mbuf_to_flat(event->notify_rx.om, buf, sizeof(buf), &out_len) == 0 && out_len > 0) {
                rx_push(buf, out_len);
            }
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected (reason=%d)", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_conn_is_host = false;
        s_peer_subscribed = false;
        s_peer_val_handle = s_peer_cccd_handle = 0;
        s_rssi = 0;
        tx_clear();
        start_role();
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE && s_state != PLAT_MP_CONNECTING) {
            if (s_want_role == ROLE_HOST) start_advertising(false);
            else if (s_want_role == ROLE_AUTO) start_advertising(true);
        }
        return 0;

    default:
        return 0;
    }
}

/* ------------------------------------------------------------------ Host-task work drain */

static void work_cb(struct ble_npl_event *ev)
{
    (void)ev;
    uint8_t cmd;
    portENTER_CRITICAL(&s_mux);
    s_work_queued = false;
    cmd = s_pending_cmd;
    s_pending_cmd = CMD_NONE;
    portEXIT_CRITICAL(&s_mux);

    if (cmd != CMD_NONE) {
        if (cmd == CMD_STOP) {
            s_want_role = ROLE_OFF;
            s_is_host = false;
            stop_all_radio();
            set_state(PLAT_MP_OFF);
            return;
        }
        s_want_role = (cmd == CMD_HOST) ? ROLE_HOST : (cmd == CMD_JOIN) ? ROLE_JOIN : ROLE_AUTO;
        stop_all_radio();
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
            if (s_synced) start_role();
            else set_state(s_want_role == ROLE_HOST ? PLAT_MP_HOSTING :
                           s_want_role == ROLE_JOIN ? PLAT_MP_SCANNING : PLAT_MP_AUTO);
        }
        /* If a connection was active, BLE_GAP_EVENT_DISCONNECT will call start_role() cleanly. */
        return;
    }

    while (true) {
        pkt_slot_t pkt;
        bool has = false;
        portENTER_CRITICAL(&s_mux);
        if (s_tx_h != s_tx_t) {
            pkt = s_tx_q[s_tx_h];
            s_tx_h = (uint8_t)((s_tx_h + 1) % TX_Q_N);
            has = true;
        }
        portEXIT_CRITICAL(&s_mux);
        if (!has) break;
        if (s_state != PLAT_MP_CONNECTED || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) continue;

        if (s_conn_is_host && s_peer_subscribed) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt.data, pkt.len);
            if (om) ble_gatts_notify_custom(s_conn_handle, s_svr_val_handle, om);
        } else if (!s_conn_is_host && s_peer_val_handle != 0) {
            ble_gattc_write_no_rsp_flat(s_conn_handle, s_peer_val_handle, pkt.data, pkt.len);
        }
    }

    if (s_state == PLAT_MP_CONNECTED && s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        int64_t now = plat_now_us();
        if (now - s_last_rssi_us > 3000000) {
            s_last_rssi_us = now;
            int8_t r = 0;
            if (ble_gap_conn_rssi(s_conn_handle, &r) == 0) s_rssi = r;
        }
    }
}

static void cv_resume_work_cb(struct ble_npl_event *ev)
{
    (void)ev;
    if (!s_synced || s_conn_handle != BLE_HS_CONN_HANDLE_NONE) return;
    if ((s_want_role == ROLE_HOST || s_want_role == ROLE_AUTO) && !ble_gap_adv_active()) {
        start_advertising(s_want_role == ROLE_AUTO);
    }
    if ((s_want_role == ROLE_JOIN || s_want_role == ROLE_AUTO) && !ble_gap_disc_active()) {
        start_scanning(s_want_role == ROLE_AUTO);
    }
}

static void cv_resume_cb(void)
{
    if (s_inited) ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_cv_resume_ev);
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset reason=%d", reason);
    s_synced = false;
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ensure_addr failed rc=%d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "infer_auto failed rc=%d", rc);
        return;
    }
    ble_hs_id_copy_addr(s_own_addr_type, s_own_addr, NULL);
    s_synced = true;
    ESP_LOGI(TAG, "NimBLE synced (addr %02x:%02x:%02x:%02x:%02x:%02x)",
             s_own_addr[5], s_own_addr[4], s_own_addr[3], s_own_addr[2], s_own_addr[1], s_own_addr[0]);
    cart_voice_ble_on_sync(s_own_addr_type);
    start_role();
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ------------------------------------------------------------------ Public API */

esp_err_t ble_mp_init(void)
{
    if (s_inited) return ESP_OK;
    esp_log_level_set("NimBLE", ESP_LOG_WARN);
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(err));
        return err;
    }
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_svc_gap_device_name_set("RINGROAD");

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_count_cfg rc=%d", rc);
        return ESP_FAIL;
    }
    rc = ble_gatts_add_svcs(s_gatt_svcs);
    cart_voice_ble_register_gatt();
    ble_npl_event_init(&s_cv_resume_ev, cv_resume_work_cb, NULL);
    cart_voice_ble_set_resume_cb(cv_resume_cb);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_add_svcs rc=%d", rc);
        return ESP_FAIL;
    }

    ble_npl_event_init(&s_work_ev, work_cb, NULL);
    s_inited = true;
    nimble_port_freertos_init(nimble_host_task);
    ESP_LOGI(TAG, "Bluetooth multiplayer ready (auto-detect enabled)");
    return ESP_OK;
}

void ble_mp_auto(void)
{
    if (!s_inited) return;
    portENTER_CRITICAL(&s_mux);
    s_pending_cmd = CMD_AUTO;
    s_is_host = false;
    s_state = PLAT_MP_AUTO;
    portEXIT_CRITICAL(&s_mux);
    schedule_work();
}

void ble_mp_start(bool host)
{
    if (!s_inited) return;
    portENTER_CRITICAL(&s_mux);
    s_pending_cmd = host ? CMD_HOST : CMD_JOIN;
    s_is_host = host;
    s_state = host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING;
    portEXIT_CRITICAL(&s_mux);
    schedule_work();
}

void ble_mp_stop(void)
{
    if (!s_inited) return;
    portENTER_CRITICAL(&s_mux);
    s_pending_cmd = CMD_STOP;
    s_is_host = false;
    s_state = PLAT_MP_OFF;
    portEXIT_CRITICAL(&s_mux);
    schedule_work();
}

plat_mp_state_t ble_mp_state(void) { return (plat_mp_state_t)s_state; }
bool ble_mp_is_host(void) { return s_is_host; }
int ble_mp_rssi(void) { return s_rssi; }

bool ble_mp_send(const void *data, size_t len)
{
    if (!s_inited || s_state != PLAT_MP_CONNECTED || len == 0 || len > PKT_MAX) return false;
    const uint8_t *b = (const uint8_t *)data;
    bool is_state = (b[0] & 0x0Fu) == 1u;   /* MP_PKT_STATE: coalesce stale snapshots in-place */
    portENTER_CRITICAL(&s_mux);
    bool replaced = false;
    if (is_state) {
        for (uint8_t i = s_tx_h; i != s_tx_t; i = (uint8_t)((i + 1) % TX_Q_N)) {
            if (s_tx_q[i].len > 0 && (s_tx_q[i].data[0] & 0x0Fu) == 1u) {
                s_tx_q[i].len = (uint8_t)len;
                memcpy(s_tx_q[i].data, data, len);
                replaced = true;
                break;
            }
        }
    }
    if (!replaced) {
        uint8_t next = (uint8_t)((s_tx_t + 1) % TX_Q_N);
        if (next == s_tx_h) s_tx_h = (uint8_t)((s_tx_h + 1) % TX_Q_N);
        s_tx_q[s_tx_t].len = (uint8_t)len;
        memcpy(s_tx_q[s_tx_t].data, data, len);
        s_tx_t = next;
    }
    portEXIT_CRITICAL(&s_mux);
    schedule_work();
    return true;
}

size_t ble_mp_recv(void *buf, size_t max_len)
{
    if (!s_inited) return 0;
    size_t n = 0;
    portENTER_CRITICAL(&s_mux);
    if (s_rx_h != s_rx_t) {
        n = s_rx_q[s_rx_h].len;
        if (n > max_len) n = max_len;
        memcpy(buf, s_rx_q[s_rx_h].data, n);
        s_rx_h = (uint8_t)((s_rx_h + 1) % RX_Q_N);
    }
    portEXIT_CRITICAL(&s_mux);
    return n;
}
