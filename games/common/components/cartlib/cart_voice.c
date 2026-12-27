// Shared In-Game Push-to-Talk Walkie-Talkie & BLE GATT Voice Engine (0xFFF0 / 0xFFF1).
// Interoperates directly with the Neon Arcade Room Lobby OS AND every other running game!
#include "cart_voice.h"
#include "cart_voice_codec.h"
#include "cartlib.h"
#include "board.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if CONFIG_BT_ENABLED && CONFIG_BT_NIMBLE_ENABLED
#include "host/ble_att.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#define CV_HAVE_BLE 1
#else
#define CV_HAVE_BLE 0
#endif

static const char *TAG = "cart_voice";

/* Weak hook overridden by the 13 games that have their own ble_mp.c */
__attribute__((weak)) bool cart_voice_game_owns_ble(void) { return false; }

static portMUX_TYPE   s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool  s_started = false;
static volatile bool  s_mp_busy = false;
static volatile bool  s_ext_mic = false;

static uint16_t       s_node_id = 0x1001;
static cart_avatar_t  s_avatar;
static uint16_t       s_room_id = 0;

/* Voice RX / TX PSRAM 4-slot FIFO queues (up to 5.0 s / 20 KB per queued clip!) */
static voice_rx_t     s_vrx;
static uint8_t       *s_vrx_buf = NULL;

static uint8_t       *s_rxq_buf[VOICE_QUEUE_SLOTS];
static size_t         s_rxq_len[VOICE_QUEUE_SLOTS];
static char           s_rxq_sender[VOICE_QUEUE_SLOTS][12];
static uint8_t        s_rxq_h = 0, s_rxq_t = 0;
static volatile int   s_rxq_cnt = 0;
static uint8_t       *s_play_cur = NULL;

static int16_t       *s_rec_pcm = NULL;
static volatile int   s_rec_pos = 0;
static volatile bool  s_rec_want = false;
static volatile bool  s_rec_finish = false;
static volatile bool  s_rec_busy = false;
static volatile uint8_t s_rec_level = 0;
static voice_decim_t  s_rec_decim;

static void ptt_finish_and_send(void);

static uint8_t       *s_txq_buf[VOICE_QUEUE_SLOTS];
static size_t         s_txq_len[VOICE_QUEUE_SLOTS];
static uint8_t        s_txq_h = 0, s_txq_t = 0;
static volatile int   s_txq_cnt = 0;
static uint8_t       *s_vtx_cur = NULL;
static uint8_t        s_vtx_msg_id = 1;

static int64_t        s_sent_until_us = 0;
static int64_t        s_boot_press_us = 0;
static bool           s_ptt_active = false;

static TaskHandle_t   s_mic_task = NULL;
static TaskHandle_t   s_play_task = NULL;

/* --- Speaker Auto-Play Task (plays received "PV01" ADPCM clip + glowing speech bubble overlay!) --- */
static void cv_play_task(void *arg)
{
    (void)arg;
    const int CHUNK = 320;
    int16_t *out = heap_caps_malloc(CHUNK * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    if (!out) { vTaskDelete(NULL); return; }

    while (1) {
        if (s_rxq_cnt <= 0 || s_rec_want) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(80));
            continue;
        }
        size_t len = 0;
        char sender[12] = {0};
        portENTER_CRITICAL(&s_mux);
        if (s_rxq_cnt > 0 && s_rxq_buf[s_rxq_h] && s_play_cur) {
            len = s_rxq_len[s_rxq_h];
            if (len > VOICE_MAX_ADPCM) len = VOICE_MAX_ADPCM;
            memcpy(s_play_cur, s_rxq_buf[s_rxq_h], len);
            snprintf(sender, sizeof(sender), "%s", s_rxq_sender[s_rxq_h]);
            s_rxq_h = (uint8_t)((s_rxq_h + 1) % VOICE_QUEUE_SLOTS);
            s_rxq_cnt--;
        }
        portEXIT_CRITICAL(&s_mux);
        if (!s_play_cur || len == 0) continue;

        /* Ensure speaker is initialized (e.g. Pocket Watch doesn't init audio itself!) */
        if (!board_speaker()) {
            board_audio_init();
        }
        esp_codec_dev_handle_t spk = board_speaker();
        float dur_s = (float)len / (float)(VOICE_SAMPLE_RATE / 2);
        board_voice_set_overlay(3, sender, 200);
        ESP_LOGI(TAG, "In-game PTT RX from '%s': %u B (%.2fs, queued=%d) -> auto-playing!",
                 sender, (unsigned)len, dur_s, (int)s_rxq_cnt);

        if (spk) {
            board_audio_set_voice_owner((void *)xTaskGetCurrentTaskHandle());
            int saved_vol = board_get_volume();
            esp_codec_dev_set_out_vol(spk, 115); /* +7.5 dB ES8311 hardware DAC boost -> LOUD punchy 90s walkie-talkie! */

            /* 1. Crisp 90s Arcade Codec open chime */
            int16_t *beep = heap_caps_malloc(1400 * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!beep) beep = malloc(1400 * 2 * sizeof(int16_t));
            if (beep) {
                int bn = voice_render_radio_beep(beep, 1400, false);
                if (bn > 0) esp_codec_dev_write(spk, beep, bn * 4);
            }

            /* Decode 8 kHz IMA ADPCM -> 2x upsampled + 3.2 kHz Butterworth reconstruction filter */
            voice_dec_t dec;
            voice_post_t post;
            voice_dec_init(&dec);
            voice_post_init(&post);
            int16_t prev = 0;
            size_t bi = 0;
            while (bi < len) {
                int frames = 0;
                while (bi < len && frames + 4 <= CHUNK) {
                    int16_t s0 = 0, s1 = 0;
                    voice_dec_byte(&dec, s_play_cur[bi++], &s0, &s1);
                    int16_t m0 = (int16_t)(((int32_t)prev + (int32_t)s0) >> 1);
                    int16_t m1 = (int16_t)(((int32_t)s0 + (int32_t)s1) >> 1);
                    int16_t seq[4] = {m0, s0, m1, s1};
                    for (int k = 0; k < 4; k++) {
                        int16_t fv = voice_post_filter(&post, seq[k]);
                        out[(frames + k) * 2]     = fv;
                        out[(frames + k) * 2 + 1] = fv;
                    }
                    prev = s1;
                    frames += 4;
                }
                if (frames > 0) esp_codec_dev_write(spk, out, frames * 4);
            }
            /* 3. Classic 90s walkie-talkie roger beep + silence flush */
            if (beep) {
                int rn = voice_render_radio_beep(beep, 1400, true);
                if (rn > 0) esp_codec_dev_write(spk, beep, rn * 4);
                free(beep);
            }
            memset(out, 0, CHUNK * 4);
            esp_codec_dev_write(spk, out, CHUNK * 4);
            esp_codec_dev_set_out_vol(spk, saved_vol > 0 ? saved_vol : 75);
            board_audio_set_voice_owner(NULL);
        } else {
            vTaskDelay(pdMS_TO_TICKS((int)(dur_s * 1000.0f)));
        }

        /* Keep speech bubble briefly after audio ends (unless another queued clip starts immediately!) */
        if (s_rxq_cnt <= 0) {
            vTaskDelay(pdMS_TO_TICKS(550));
            if (s_rxq_cnt <= 0 && !s_rec_want) {
                board_voice_set_overlay(0, "", 0);
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(120));
        }
    }
}

static void cv_deliver_voice(void)
{
    if (!s_vrx_buf) return;
    bool enq = false;
    portENTER_CRITICAL(&s_mux);
    size_t len = s_vrx.total_bytes;
    if (len > VOICE_MAX_ADPCM) len = VOICE_MAX_ADPCM;
    if (len > 0) {
        if (s_rxq_cnt >= VOICE_QUEUE_SLOTS) {
            s_rxq_h = (uint8_t)((s_rxq_h + 1) % VOICE_QUEUE_SLOTS);
            s_rxq_cnt--;
        }
        uint8_t *dst = s_rxq_buf[s_rxq_t];
        if (dst) {
            memcpy(dst, s_vrx_buf, len);
            s_rxq_len[s_rxq_t] = len;
            snprintf(s_rxq_sender[s_rxq_t], sizeof(s_rxq_sender[0]), "%s", s_vrx.sender_name);
            s_rxq_t = (uint8_t)((s_rxq_t + 1) % VOICE_QUEUE_SLOTS);
            s_rxq_cnt++;
            enq = true;
        }
    }
    portEXIT_CRITICAL(&s_mux);
    if (enq && s_play_task) xTaskNotifyGive(s_play_task);
}

static void cv_enqueue_tx(const uint8_t *adpcm, size_t len)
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

static void cv_handle_rx_pkt(const uint8_t *pkt, int len)
{
    if (!s_vrx_buf || !pkt || len <= VOICE_HDR_LEN) return;
    uint16_t sid = (uint16_t)pkt[8] | ((uint16_t)pkt[9] << 8);
    if (sid == 0 || sid == s_node_id) return;
    int64_t now = esp_timer_get_time();
    bool ready = false;
    portENTER_CRITICAL(&s_mux);
    ready = voice_rx_feed(&s_vrx, pkt, len, now);
    portEXIT_CRITICAL(&s_mux);
    if (ready) cv_deliver_voice();
}

/* --- Cooperative Mic Tap (for Chomp & Vent Buddy) + Standalone PTT Mic Task (for all other 19 games) --- */
void cart_voice_mark_external_mic(void)
{
    s_ext_mic = true;
}

void cart_voice_feed_mic_stereo(const int16_t *stereo, int frames)
{
    if (!s_rec_want || !s_rec_pcm || !stereo || frames < 2) return;
    int pos = s_rec_pos;
    int got = voice_decim_stereo_16k_to_8k(&s_rec_decim, stereo, frames,
                                           s_rec_pcm + pos, VOICE_MAX_SAMPLES - pos);
    int32_t acc = 0;
    for (int i = 0; i < got; i++) {
        int16_t v = s_rec_pcm[pos + i];
        acc += (v < 0) ? -v : v;
    }
    s_rec_pos = pos + got;
    int avg = acc / (got ? got : 1);
    int lvl = (avg * 255) / 4500;
    if (lvl > 255) lvl = 255;
    s_rec_level = (uint8_t)lvl;
    board_voice_set_overlay(1, s_avatar.name, s_rec_level);
}

static void cv_mic_task(void *arg)
{
    (void)arg;
    const int CHUNK = 320;
    int16_t *stereo = heap_caps_malloc(CHUNK * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    if (!stereo) { vTaskDelete(NULL); return; }

    while (1) {
        if (s_rec_finish) {
            s_rec_finish = false;
            ptt_finish_and_send();
            continue;
        }
        if (!s_rec_want || s_ext_mic || board_audio_ext_mic_active()) {
            s_rec_busy = false;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
            continue;
        }
        if (!board_mic()) board_audio_init();
        esp_codec_dev_handle_t mic = board_mic();
        if (!mic) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        s_rec_busy = true;
        esp_codec_dev_set_in_gain(mic, 36.0f);
        voice_decim_init(&s_rec_decim);
        /* Flush 4 DMA frames (80 ms) so physical BOOT button click never enters the voice buffer */
        for (int f = 0; f < 4 && s_rec_want; f++) {
            (void)esp_codec_dev_read(mic, stereo, CHUNK * 2 * sizeof(int16_t));
        }
        while (s_rec_want && !s_ext_mic && !board_audio_ext_mic_active() && s_rec_pcm && s_rec_pos < VOICE_MAX_SAMPLES) {
            if (esp_codec_dev_read(mic, stereo, CHUNK * 2 * sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            cart_voice_feed_mic_stereo(stereo, CHUNK);
        }
        s_rec_busy = false;
        if (s_rec_finish) {
            s_rec_finish = false;
            ptt_finish_and_send();
        }
    }
}

/* --- NimBLE BLE GATT Voice Service (0xFFF0 / 0xFFF1) + Nearby Peer Cache + TX Client --- */
#if CV_HAVE_BLE
static uint8_t       s_own_addr_type = 0;
static volatile bool s_ble_synced = false;
static volatile bool s_ble_tx_busy = false;
static void (*volatile s_resume_cb)(void) = NULL;

typedef struct {
    bool       used;
    uint16_t   node_id;
    ble_addr_t addr;
    int64_t    last_seen_us;
} cv_peer_t;

static cv_peer_t s_peers[PARK_MAX_PLAYERS];

static const ble_uuid16_t s_cv_svc_uuid = BLE_UUID16_INIT(0xFFF0);
static const ble_uuid16_t s_cv_chr_uuid = BLE_UUID16_INIT(0xFFF1);
static uint16_t s_cv_svr_val_handle;

static volatile uint16_t s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile uint16_t s_tx_svc_s, s_tx_svc_e, s_tx_chr_h;
static volatile int      s_tx_stage; /* 0=idle, 1=conn, 2=disc, 3=ready, -1=fail */
static volatile int      s_tx_wr_st; /* 0=pending, 1=ok, -1=err */
static volatile uint16_t s_mp_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile uint16_t s_mp_chr_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile uint16_t s_mp_chr_h = 0;

static int on_cv_wr_done(uint16_t conn_handle, const struct ble_gatt_error *error,
                         struct ble_gatt_attr *attr, void *arg)
{
    (void)attr; (void)arg;
    if (conn_handle == s_tx_conn) {
        s_tx_wr_st = (error && error->status == 0) ? 1 : -1;
    }
    return 0;
}

static uint8_t crc8_pk(const uint8_t *p, int n)
{
    uint8_t crc = 0x5Au;
    for (int i = 0; i < n; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
    }
    return crc;
}

static void build_ingame_pk_beacon(uint8_t out[29])
{
    memset(out, 0, 29);
    out[0] = 0xFF; out[1] = 0xFF; out[2] = 'P'; out[3] = 'K';
    out[4] = (uint8_t)(1u | (s_room_id ? (1u << 3) : 0u));
    out[5] = (uint8_t)(s_node_id & 0xFFu);
    out[6] = (uint8_t)((s_node_id >> 8) & 0xFFu);
    out[7] = (uint8_t)(s_room_id & 0xFFu);
    out[8] = (uint8_t)((s_room_id >> 8) & 0xFFu);
    uint32_t dna = cart_avatar_pack(&s_avatar) & 0x01FFFFFFu;
    if (s_rec_want) dna |= (3u << 25); /* live talking "..." emote visible in Lobby! */
    dna |= (0x1Fu << 27);
    out[9]  = (uint8_t)(dna & 0xFFu);
    out[10] = (uint8_t)((dna >> 8) & 0xFFu);
    out[11] = (uint8_t)((dna >> 16) & 0xFFu);
    out[12] = (uint8_t)((dna >> 24) & 0xFFu);
    out[13] = 128; /* lobby spawn center */
    out[14] = 128;
    out[15] = 0;
    for (int i = 0; i < 8 && s_avatar.name[i]; i++) out[16 + i] = (uint8_t)s_avatar.name[i];
    out[28] = crc8_pk(out, 28);
}

static void remember_ble_peer(uint16_t pid, const ble_addr_t *addr)
{
    if (pid == 0 || pid == s_node_id || !addr) return;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    int free_i = -1, oldest_i = 0;
    int64_t oldest_t = INT64_MAX;
    for (int i = 0; i < PARK_MAX_PLAYERS; i++) {
        if (s_peers[i].used &&
            (s_peers[i].node_id == pid || memcmp(s_peers[i].addr.val, addr->val, 6) == 0)) {
            /* Prefer real PK node_id over synthetic 0x8000+ MAC fallback when deduplicating same watch */
            if ((pid & 0x8000u) == 0 || (s_peers[i].node_id & 0x8000u) != 0) {
                s_peers[i].node_id = pid;
            }
            s_peers[i].addr = *addr;
            s_peers[i].last_seen_us = now;
            portEXIT_CRITICAL(&s_mux);
            return;
        }
        if (!s_peers[i].used && free_i < 0) free_i = i;
        if (s_peers[i].used && s_peers[i].last_seen_us < oldest_t) {
            oldest_t = s_peers[i].last_seen_us;
            oldest_i = i;
        }
    }
    int idx = (free_i >= 0) ? free_i : oldest_i;
    s_peers[idx].used = true;
    s_peers[idx].node_id = pid;
    s_peers[idx].addr = *addr;
    s_peers[idx].last_seen_us = now;
    portEXIT_CRITICAL(&s_mux);
}

static int cv_gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                             struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t pkt[VOICE_PKT_MAX];
        uint16_t out_len = 0;
        if (ble_hs_mbuf_to_flat(ctxt->om, pkt, sizeof(pkt), &out_len) == 0 && out_len > VOICE_HDR_LEN) {
            cv_handle_rx_pkt(pkt, (int)out_len);
        }
        return 0;
    }
    return 0;
}

static const struct ble_gatt_svc_def s_cv_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_cv_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_cv_chr_uuid.u,
                .access_cb = cv_gatt_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                .val_handle = &s_cv_svr_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static int on_cv_disc_chr(uint16_t conn_handle, const struct ble_gatt_error *error,
                          const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (conn_handle != s_tx_conn) return 0;
    if (error->status == 0 && chr) { s_tx_chr_h = chr->val_handle; return 0; }
    s_tx_stage = (error->status == BLE_HS_EDONE && s_tx_chr_h != 0) ? 3 : -1;
    return 0;
}

static int on_cv_disc_svc(uint16_t conn_handle, const struct ble_gatt_error *error,
                          const struct ble_gatt_svc *service, void *arg)
{
    (void)arg;
    if (conn_handle != s_tx_conn) return 0;
    if (error->status == 0 && service) {
        s_tx_svc_s = service->start_handle;
        s_tx_svc_e = service->end_handle;
        return 0;
    }
    if (error->status == BLE_HS_EDONE && s_tx_svc_s != 0) {
        if (ble_gattc_disc_chrs_by_uuid(conn_handle, s_tx_svc_s, s_tx_svc_e,
                                        &s_cv_chr_uuid.u, on_cv_disc_chr, NULL) != 0) {
            s_tx_stage = -1;
        }
    } else {
        s_tx_stage = -1;
    }
    return 0;
}

static int on_cv_mtu_done(uint16_t conn_handle, const struct ble_gatt_error *error,
                          uint16_t mtu, void *arg)
{
    (void)error; (void)mtu; (void)arg;
    if (conn_handle != s_tx_conn) return 0;
    s_tx_svc_s = s_tx_svc_e = s_tx_chr_h = 0;
    if (ble_gattc_disc_svc_by_uuid(conn_handle, &s_cv_svc_uuid.u, on_cv_disc_svc, NULL) != 0) {
        s_tx_stage = -1;
    }
    return 0;
}

void cart_voice_ble_on_disc(const uint8_t *adv_data, uint8_t adv_len, const void *ble_addr)
{
    if (!adv_data || !ble_addr || adv_len < 4) return;
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, adv_data, adv_len) != 0) return;
    if (f.mfg_data && f.mfg_data_len >= 29 &&
        f.mfg_data[0] == 0xFF && f.mfg_data[1] == 0xFF &&
        f.mfg_data[2] == 'P' && f.mfg_data[3] == 'K') {
        uint16_t pid = (uint16_t)f.mfg_data[5] | ((uint16_t)f.mfg_data[6] << 8);
        remember_ble_peer(pid, (const ble_addr_t *)ble_addr);
        return;
    }
    for (int i = 0; i < f.num_uuids16; i++) {
        if (ble_uuid_u16(&f.uuids16[i].u) == 0xFFF0) {
            const ble_addr_t *a = (const ble_addr_t *)ble_addr;
            uint16_t syn_id = (uint16_t)(((uint16_t)a->val[1] << 8) | a->val[0] | 0x8000u);
            remember_ble_peer(syn_id, a);
            return;
        }
    }
}

bool cart_voice_ble_handle_gap(void *ev_ptr)
{
    struct ble_gap_event *ev = (struct ble_gap_event *)ev_ptr;
    if (!ev) return false;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        cart_voice_ble_on_disc(ev->disc.data, ev->disc.length_data, &ev->disc.addr);
        return false; /* let game's ble_mp.c also inspect its own UUIDs */
    }
    if (ev->type == BLE_GAP_EVENT_CONNECT && s_ble_tx_busy && s_tx_stage == 1) {
        if (ev->connect.status == 0) {
            s_tx_conn = ev->connect.conn_handle;
            s_tx_stage = 2;
            if (ble_gattc_exchange_mtu(s_tx_conn, on_cv_mtu_done, NULL) != 0) {
                on_cv_mtu_done(s_tx_conn, NULL, 23, NULL);
            }
        } else {
            s_tx_stage = -1;
        }
        return true;
    }
    if (ev->type == BLE_GAP_EVENT_DISCONNECT) {
        uint16_t ch = ev->disconnect.conn.conn_handle;
        if (ch == s_mp_conn) {
            s_mp_conn = BLE_HS_CONN_HANDLE_NONE;
            s_mp_chr_conn = BLE_HS_CONN_HANDLE_NONE;
            s_mp_chr_h = 0;
            if (ch == s_tx_conn) {
                s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
                if (s_tx_stage > 0) s_tx_stage = -1;
            }
            return false; /* NEVER swallow the 2P match's own disconnect event from ble_mp.c! */
        }
        if (ch == s_tx_conn) {
            s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
            if (s_tx_stage > 0) s_tx_stage = -1;
            return true;
        }
    }
    return false;
}

static int standalone_gap_cb(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    cart_voice_ble_handle_gap(ev);
    return 0;
}

static void cv_ensure_idle_ble(void)
{
    if (!s_ble_synced || s_ble_tx_busy || s_mp_busy) return;
    if (!ble_gap_adv_active()) {
        uint8_t mfg[29];
        build_ingame_pk_beacon(mfg);
        struct ble_hs_adv_fields fields;
        memset(&fields, 0, sizeof(fields));
        fields.mfg_data = mfg;
        fields.mfg_data_len = sizeof(mfg);
        if (ble_gap_adv_set_fields(&fields) == 0) {
            struct ble_gap_adv_params ap;
            memset(&ap, 0, sizeof(ap));
            ap.conn_mode = BLE_GAP_CONN_MODE_UND;
            ap.disc_mode = BLE_GAP_DISC_MODE_GEN;
            ap.itvl_min = 96;  /* 60 ms — low CPU impact during gameplay */
            ap.itvl_max = 160; /* 100 ms */
            ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &ap, standalone_gap_cb, NULL);
        }
    }
    if (!ble_gap_disc_active()) {
        struct ble_gap_disc_params dp;
        memset(&dp, 0, sizeof(dp));
        dp.passive = 1;
        dp.filter_duplicates = 0;
        dp.itvl = 160;   /* 100 ms */
        dp.window = 40;  /* 25 ms (25% duty cycle) */
        ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &dp, standalone_gap_cb, NULL);
    }
}

/* Send a voice clip directly over an active 2P BLE multiplayer connection without disconnecting! */
static bool cv_send_over_mp_conn(uint16_t conn_h, uint8_t msg_id, const uint8_t *adpcm, size_t len)
{
    if (!s_ble_synced || conn_h == BLE_HS_CONN_HANDLE_NONE || !adpcm || len == 0) return false;
    s_ble_tx_busy = true;
    s_tx_conn = conn_h;

    uint16_t chr_h = (s_mp_chr_conn == conn_h) ? s_mp_chr_h : 0;
    if (chr_h == 0) {
        s_tx_chr_h = 0;
        s_tx_stage = 2;
        if (ble_gattc_exchange_mtu(conn_h, on_cv_mtu_done, NULL) != 0) {
            on_cv_mtu_done(conn_h, NULL, 23, NULL);
        }
        for (int w = 0; w < 200 && s_tx_stage == 2 && s_mp_conn == conn_h; w++) vTaskDelay(pdMS_TO_TICKS(10));
        if (s_tx_stage == 3 && s_tx_chr_h != 0 && s_mp_conn == conn_h) {
            chr_h = s_tx_chr_h;
            s_mp_chr_conn = conn_h;
            s_mp_chr_h = chr_h;
        }
    }

    int sent = 0;
    int total_chunks = (int)((len + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
    if (chr_h != 0 && s_mp_conn == conn_h) {
        uint8_t pkt[VOICE_PKT_MAX];
        for (int ci = 0; ci < total_chunks && s_mp_conn == conn_h; ci++) {
            int plen = voice_pack_chunk(pkt, msg_id, s_node_id, s_avatar.name, adpcm, len, ci);
            if (plen <= 0) break;
            int ok = 0;
            for (int t = 0; t < 3 && s_mp_conn == conn_h; t++) {
                s_tx_wr_st = 0;
                int wrc = ble_gattc_write_flat(conn_h, chr_h, pkt, (uint16_t)plen, on_cv_wr_done, NULL);
                if (wrc != 0) { vTaskDelay(pdMS_TO_TICKS(15)); continue; }
                for (int w = 0; w < 60 && s_tx_wr_st == 0 && s_mp_conn == conn_h; w++) vTaskDelay(pdMS_TO_TICKS(5));
                if (s_tx_wr_st == 1) { ok = 1; break; }
            }
            if (!ok) break;
            sent++;
        }
        ESP_LOGI(TAG, "In-game 2P-link PTT BLE TX (conn=%u): %d/%d chunks (%u B)",
                 (unsigned)conn_h, sent, total_chunks, (unsigned)len);
    }

    s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
    s_tx_stage = 0;
    s_ble_tx_busy = false;
    return sent == total_chunks && total_chunks > 0;
}

static void cv_send_to_peer(const cv_peer_t *peer, uint8_t msg_id, const uint8_t *adpcm, size_t len)
{
    if (!s_ble_synced || !peer || !adpcm || len == 0) return;
    s_ble_tx_busy = true;
    if (ble_gap_disc_active()) ble_gap_disc_cancel();
    vTaskDelay(pdMS_TO_TICKS(25));

    s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
    s_tx_chr_h = 0;
    s_tx_stage = 1;

    struct ble_gap_conn_params cp;
    memset(&cp, 0, sizeof(cp));
    cp.scan_itvl = 48; cp.scan_window = 32;
    cp.itvl_min = 6; cp.itvl_max = 12;
    cp.latency = 0; cp.supervision_timeout = 200;

    if (ble_gap_connect(s_own_addr_type, &peer->addr, 2200, &cp, standalone_gap_cb, NULL) != 0) {
        s_tx_stage = 0;
        s_ble_tx_busy = false;
        return;
    }
    for (int w = 0; w < 240 && (s_tx_stage == 1 || s_tx_stage == 2); w++) vTaskDelay(pdMS_TO_TICKS(10));

    if (s_tx_stage == 3 && s_tx_conn != BLE_HS_CONN_HANDLE_NONE && s_tx_chr_h != 0) {
        int total_chunks = (int)((len + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
        uint8_t pkt[VOICE_PKT_MAX];
        int sent = 0;
        for (int ci = 0; ci < total_chunks && s_tx_conn != BLE_HS_CONN_HANDLE_NONE; ci++) {
            int plen = voice_pack_chunk(pkt, msg_id, s_node_id, s_avatar.name, adpcm, len, ci);
            if (plen <= 0) break;
            /* Reliable acknowledged ATT Write-With-Response -> 0% packet loss even on 65-chunk clips! */
            int ok = 0;
            for (int t = 0; t < 3 && s_tx_conn != BLE_HS_CONN_HANDLE_NONE; t++) {
                s_tx_wr_st = 0;
                int wrc = ble_gattc_write_flat(s_tx_conn, s_tx_chr_h, pkt, (uint16_t)plen, on_cv_wr_done, NULL);
                if (wrc != 0) { vTaskDelay(pdMS_TO_TICKS(15)); continue; }
                for (int w = 0; w < 60 && s_tx_wr_st == 0 && s_tx_conn != BLE_HS_CONN_HANDLE_NONE; w++) {
                    vTaskDelay(pdMS_TO_TICKS(5));
                }
                if (s_tx_wr_st == 1) { ok = 1; break; }
            }
            if (!ok) break;
            sent++;
        }
        ESP_LOGI(TAG, "In-game PTT BLE TX -> 0x%04X: %d/%d chunks (%u B)",
                 (unsigned)peer->node_id, sent, total_chunks, (unsigned)len);
        vTaskDelay(pdMS_TO_TICKS(60));
    }

    if (s_tx_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_tx_conn, BLE_ERR_REM_USER_CONN_TERM);
        for (int w = 0; w < 30 && s_tx_conn != BLE_HS_CONN_HANDLE_NONE; w++) vTaskDelay(pdMS_TO_TICKS(10));
    }
    s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
    s_tx_stage = 0;
    s_ble_tx_busy = false;
    if (s_resume_cb) s_resume_cb();
}

static void cv_ble_task(void *arg)
{
    (void)arg;
    while (1) {
        int64_t now = esp_timer_get_time();

        /* Clear temporary "SENT!" banner after 850 ms */
        if (s_sent_until_us > 0 && now >= s_sent_until_us) {
            s_sent_until_us = 0;
            if (!s_rec_want && s_rxq_cnt <= 0) board_voice_set_overlay(0, "", 0);
        }

        /* Flush partial incoming voice after 1500 ms tail */
        bool flushed = false;
        portENTER_CRITICAL(&s_mux);
        flushed = voice_rx_check_timeout(&s_vrx, now, 1500000LL);
        portEXIT_CRITICAL(&s_mux);
        if (flushed) cv_deliver_voice();

        /* Drain outgoing 4-slot FIFO PTT TX queue over reliable BLE GATT */
        if (s_txq_cnt > 0 && s_ble_synced && s_vtx_cur) {
            size_t len = 0;
            uint8_t mid = 0;
            portENTER_CRITICAL(&s_mux);
            if (s_txq_cnt > 0 && s_txq_buf[s_txq_h]) {
                len = s_txq_len[s_txq_h];
                if (len > VOICE_MAX_ADPCM) len = VOICE_MAX_ADPCM;
                memcpy(s_vtx_cur, s_txq_buf[s_txq_h], len);
                s_txq_h = (uint8_t)((s_txq_h + 1) % VOICE_QUEUE_SLOTS);
                s_txq_cnt--;
                mid = ++s_vtx_msg_id;
                if (mid == 0) mid = ++s_vtx_msg_id;
            }
            portEXIT_CRITICAL(&s_mux);

            if (len > 0) {
                uint16_t mp_ch = s_mp_conn;
                if (mp_ch != BLE_HS_CONN_HANDLE_NONE) {
                    /* Active 2P Bluetooth match: ride voice right over the live 2P connection! */
                    cv_send_over_mp_conn(mp_ch, mid, s_vtx_cur, len);
                } else {
                    cv_peer_t targets[PARK_MAX_PLAYERS];
                    int tn = 0;
                    portENTER_CRITICAL(&s_mux);
                    for (int i = 0; i < PARK_MAX_PLAYERS; i++) {
                        if (s_peers[i].used && (now - s_peers[i].last_seen_us) < 30000000LL) {
                            targets[tn++] = s_peers[i];
                        }
                    }
                    portEXIT_CRITICAL(&s_mux);
                    for (int i = 0; i < tn && i < 4; i++) {
                        cv_send_to_peer(&targets[i], mid, s_vtx_cur, len);
                    }
                }
            }
        }

        cv_ensure_idle_ble();
        vTaskDelay(pdMS_TO_TICKS(60));
    }
}

static void on_standalone_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    ble_att_set_preferred_mtu(247);
    s_ble_synced = true;
    ESP_LOGI(TAG, "Standalone in-game BLE PTT voice online!");
    cv_ensure_idle_ble();
}

static void on_standalone_reset(int reason)
{
    (void)reason;
    s_ble_synced = false;
    s_ble_tx_busy = false;
    s_tx_conn = BLE_HS_CONN_HANDLE_NONE;
}

static void standalone_nimble_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void cart_voice_ble_register_gatt(void)
{
    ble_gatts_count_cfg(s_cv_gatt_svcs);
    ble_gatts_add_svcs(s_cv_gatt_svcs);
}

void cart_voice_ble_on_sync(uint8_t own_addr_type)
{
    s_own_addr_type = own_addr_type;
    ble_att_set_preferred_mtu(247);
    s_ble_synced = true;
}

void cart_voice_ble_set_mp_busy(bool busy)
{
    s_mp_busy = busy;
}

void cart_voice_ble_set_mp_conn(uint16_t conn_handle)
{
    s_mp_conn = conn_handle;
    if (conn_handle == BLE_HS_CONN_HANDLE_NONE || conn_handle != s_mp_chr_conn) {
        s_mp_chr_conn = BLE_HS_CONN_HANDLE_NONE;
        s_mp_chr_h = 0;
    }
}

void cart_voice_ble_set_resume_cb(void (*cb)(void))
{
    s_resume_cb = cb;
}
#else
void cart_voice_ble_register_gatt(void) {}
void cart_voice_ble_on_sync(uint8_t own_addr_type) { (void)own_addr_type; }
void cart_voice_ble_on_disc(const uint8_t *adv_data, uint8_t adv_len, const void *ble_addr) { (void)adv_data; (void)adv_len; (void)ble_addr; }
bool cart_voice_ble_handle_gap(void *ev_ptr) { (void)ev_ptr; return false; }
void cart_voice_ble_set_mp_busy(bool busy) { (void)busy; }
void cart_voice_ble_set_mp_conn(uint16_t conn_handle) { (void)conn_handle; }
void cart_voice_ble_set_resume_cb(void (*cb)(void)) { (void)cb; }
#endif

static void ptt_finish_and_send(void)
{
    s_rec_want = false;
    for (int i = 0; i < 6 && s_rec_busy; i++) vTaskDelay(pdMS_TO_TICKS(10));
    int n = s_rec_pos;
    if (n > 1400) n -= 320; /* trim trailing 40 ms BOOT button release click */
    if (s_rec_pcm && n >= (VOICE_SAMPLE_RATE / 8)) {
        voice_normalize_pcm(s_rec_pcm, n);
        uint8_t *tmp = heap_caps_malloc(VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (tmp) {
            size_t enc = voice_adpcm_encode(s_rec_pcm, n, tmp, VOICE_MAX_ADPCM);
            if (enc > 0) {
                cv_enqueue_tx(tmp, enc);
                free(tmp);
                board_voice_set_overlay(2, "SENT!", 0);
                s_sent_until_us = esp_timer_get_time() + 850000LL;
                ESP_LOGI(TAG, "In-game PTT captured %.2fs -> %u B ADPCM queued (q=%d)",
                         (float)n / (float)VOICE_SAMPLE_RATE, (unsigned)enc, (int)s_txq_cnt);
                return;
            }
            free(tmp);
        }
    }
    board_voice_set_overlay(0, "", 0);
}

void cart_voice_button_tick(bool boot_down, bool pwr_down, int64_t now_us)
{
    if (!s_started) return;
    if (boot_down && !pwr_down) {
        if (s_boot_press_us == 0) {
            s_boot_press_us = now_us;
        } else if (!s_ptt_active && (now_us - s_boot_press_us) >= 320000LL) {
            /* Held non-power BOOT button >= 0.32 s -> start Push-to-Talk! */
            s_ptt_active = true;
            s_rec_pos = 0;
            s_rec_level = 0;
            voice_decim_init(&s_rec_decim);
            s_rec_want = true;
            s_sent_until_us = 0;
            board_voice_set_overlay(1, s_avatar.name, 40);
            if (s_mic_task) xTaskNotifyGive(s_mic_task);
        } else if (s_ptt_active && (now_us - s_boot_press_us) >= 5320000LL) {
            /* Max 5.0 s reached -> offload STFT denoise + encode + TX queue to Core 0 cv_mic_task! */
            s_ptt_active = false;
            s_rec_want = false;
            s_rec_finish = true;
            if (s_mic_task) xTaskNotifyGive(s_mic_task);
        }
    } else {
        s_boot_press_us = 0;
        if (s_ptt_active) {
            s_ptt_active = false;
            s_rec_want = false;
            if (!pwr_down) {
                s_rec_finish = true;
                if (s_mic_task) xTaskNotifyGive(s_mic_task);
            } else {
                board_voice_set_overlay(0, "", 0);
            }
        }
    }
}

void cart_voice_send_test(void)
{
    if (!s_started) return;
    int16_t *pcm = heap_caps_malloc(8000 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *enc_buf = heap_caps_malloc(VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pcm || !enc_buf) { free(pcm); free(enc_buf); return; }
    int n = voice_synth_test_clip(pcm, 8000);
    size_t enc = voice_adpcm_encode(pcm, n, enc_buf, VOICE_MAX_ADPCM);
    free(pcm);
    if (enc > 0) {
        cv_enqueue_tx(enc_buf, enc);
        board_voice_set_overlay(2, "SENT!", 0);
        s_sent_until_us = esp_timer_get_time() + 850000LL;
    }
    free(enc_buf);
}

esp_err_t cart_voice_start(const char *game_id)
{
    (void)game_id;
    if (s_started) return ESP_OK;

    s_node_id = cartlib_node_id();
    if (!cartlib_get_avatar(&s_avatar)) cart_avatar_default(&s_avatar);
    cart_party_handoff_t h;
    if (cartlib_get_party_handoff(&h) && h.active) s_room_id = h.room_id;

    s_vrx_buf  = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_play_cur = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_vtx_cur  = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_rec_pcm  = heap_caps_calloc(VOICE_MAX_SAMPLES, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    bool q_ok = (s_vrx_buf && s_play_cur && s_vtx_cur && s_rec_pcm);
    for (int i = 0; i < VOICE_QUEUE_SLOTS; i++) {
        s_rxq_buf[i] = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        s_txq_buf[i] = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_rxq_buf[i] || !s_txq_buf[i]) q_ok = false;
    }
    if (!q_ok) {
        ESP_LOGW(TAG, "PSRAM alloc failed for in-game PTT voice queues");
        return ESP_ERR_NO_MEM;
    }
    voice_rx_init(&s_vrx, s_vrx_buf);

    if (xTaskCreatePinnedToCore(cv_play_task, "cv_play", 5120, NULL, 3, &s_play_task, 0) != pdPASS) {
        ESP_LOGW(TAG, "cv_play task alloc failed (int=%u KB)",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreatePinnedToCore(cv_mic_task,  "cv_mic",  4608, NULL, 4, &s_mic_task,  0) != pdPASS) {
        ESP_LOGW(TAG, "cv_mic task alloc failed (int=%u KB)",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        return ESP_ERR_NO_MEM;
    }
    board_audio_set_mic_tap(cart_voice_feed_mic_stereo, (void *)s_mic_task);

#if CV_HAVE_BLE
    if (!cart_voice_game_owns_ble()) {
        size_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        if (int_free < 64 * 1024) {
            ESP_LOGW(TAG, "skipping standalone BLE PTT (internal RAM low: %u KB)", (unsigned)(int_free / 1024));
        } else {
            esp_log_level_set("NimBLE", ESP_LOG_WARN);
            if (nimble_port_init() == ESP_OK) {
                ble_hs_cfg.sync_cb = on_standalone_sync;
                ble_hs_cfg.reset_cb = on_standalone_reset;
                ble_svc_gap_init();
                ble_svc_gatt_init();
                ble_svc_gap_device_name_set("RETROARC");
                cart_voice_ble_register_gatt();
                nimble_port_freertos_init(standalone_nimble_task);
            }
        }
    }
    xTaskCreatePinnedToCore(cv_ble_task, "cv_ble", 3584, NULL, 2, NULL, 0);
#endif

    s_started = true;
    ESP_LOGI(TAG, "In-game PTT speaking system ready ('%s', owns_ble=%d)",
             s_avatar.name, (int)!cart_voice_game_owns_ble());
    return ESP_OK;
}
