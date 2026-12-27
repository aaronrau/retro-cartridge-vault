// Retro chiptune SFX synthesizer + Walkie-Talkie Push-to-Talk Mic Capture & ADPCM Voice Playback.
#include "audio.h"
#include "cart_voice_codec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "audio";

#define SR    AUDIO_SAMPLE_RATE /* 16,000 Hz */
#define CHUNK 320               /* 20 ms stereo frames */

enum { W_SQ, W_TRI };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_TICK]    = {S(1100, 1320, 24, W_SQ,  90), END},
    [SFX_OK]      = {S(784,  1175, 45, W_TRI, 150), END},
    [SFX_BACK]    = {S(520,  340,  55, W_TRI, 130), END},
    [SFX_INSERT]  = {S(440,  440,  40, W_SQ,  140), S(880, 1319, 90, W_TRI, 175), END},
    [SFX_WIN]     = {S(523,  523,  70, W_TRI, 180), S(659, 659, 70, W_TRI, 180),
                     S(784,  784,  70, W_TRI, 190), S(1047, 1047, 220, W_TRI, 210), END},
    [SFX_ERR]     = {S(320,  180,  140, W_SQ, 140), END},
    [SFX_PTT_ON]  = {S(880,  1320, 38, W_TRI, 165), END},
    [SFX_PTT_OFF] = {S(1175, 784,  48, W_TRI, 150), END},
};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint8_t s_req = 0xFF;
static volatile int     s_gain_q8 = 220;
static volatile int     s_vol_mode = 4; /* 0=MUTE, 1=LOW, 2=MED, 3=HI, 4=MAX (+7.5 dB voice boost!) */
static int16_t          s_out[CHUNK * 2];

/* Incoming 4-slot FIFO voice playback queue (PSRAM, up to 5.0 s / 20 KB per clip!) */
extern void lib_on_voice_msg(uint16_t sender_id, const char *sender_name, float duration_s);

static uint8_t         *s_rxq_buf[VOICE_QUEUE_SLOTS];
static size_t           s_rxq_len[VOICE_QUEUE_SLOTS];
static uint16_t         s_rxq_sid[VOICE_QUEUE_SLOTS];
static char             s_rxq_name[VOICE_QUEUE_SLOTS][12];
static uint8_t          s_rxq_h = 0, s_rxq_t = 0;
static volatile int     s_rxq_cnt = 0;
static uint8_t         *s_play_cur = NULL;
static volatile bool    s_playing_voice = false;

/* Last received peer voice message mailbox (PSRAM) for avatar-head Replay / Delete menu */
static uint8_t         *s_saved_buf = NULL;
static size_t           s_saved_len = 0;
static uint16_t         s_saved_sid = 0;
static char             s_saved_name[12];

/* Outgoing Push-to-Talk mic capture buffer (PSRAM, up to 5.0 s 8 kHz mono PCM16) */
static int16_t         *s_rec_pcm = NULL;
static volatile int     s_rec_pos = 0;
static volatile bool    s_rec_want = false;
static volatile bool    s_rec_busy = false;
static volatile uint8_t s_rec_level = 0;
static TaskHandle_t     s_mic_task = NULL;

static void ptt_mic_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t mic = board_mic();
    int16_t *stereo = heap_caps_malloc(CHUNK * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    if (!mic || !stereo) {
        ESP_LOGW(TAG, "PTT mic unavailable (mic=%p buf=%p)", mic, stereo);
        free(stereo);
        vTaskDelete(NULL);
        return;
    }
    esp_codec_dev_set_in_gain(mic, 36.0f); /* Full clean wrist-distance mic pickup; STFT strips hiss! */

    while (1) {
        if (!s_rec_want) {
            s_rec_busy = false;
            s_rec_level = 0;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(120));
            continue;
        }
        s_rec_busy = true;
        voice_decim_t decim;
        voice_decim_init(&decim);
        /* Flush 5 DMA frames (100 ms) so BOOT press click & PTT_ON chirp NEVER bleed into mic capture! */
        for (int f = 0; f < 5 && s_rec_want; f++) {
            (void)esp_codec_dev_read(mic, stereo, CHUNK * 2 * sizeof(int16_t));
        }

        while (s_rec_want && s_rec_pcm && s_rec_pos < VOICE_MAX_SAMPLES) {
            if (esp_codec_dev_read(mic, stereo, CHUNK * 2 * sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            /* Anti-aliased 9-tap FIR decimation 16 kHz -> clean 8 kHz mono (zero aliasing fuzz!) */
            int pos = s_rec_pos;
            int got = voice_decim_stereo_16k_to_8k(&decim, stereo, CHUNK,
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
        }
        s_rec_busy = false;
        s_rec_level = 0;
    }
}

static void play_voice_stream(esp_codec_dev_handle_t spk, const uint8_t *adpcm, size_t len)
{
    if (!spk || !adpcm || len == 0) return;
    int vm = s_vol_mode;
    if (vm <= 0) {
        ESP_LOGI(TAG, "PTT speaker playback skipped (muted, mode=0)");
        return;
    }
    static const int VOICE_VOL[5] = {0, 84, 96, 106, 115};
    int vvol = VOICE_VOL[vm > 4 ? 4 : vm];
    int saved_vol = board_get_volume();
    esp_codec_dev_set_out_vol(spk, vvol); /* Scales cleanly from LOW (84) to MAX (115 = +7.5 dB ES8311 boost!) */

    /* 1. Crisp 90s Arcade Codec open chime before voice transmission */
    int16_t *beep = heap_caps_malloc(1400 * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!beep) beep = malloc(1400 * 2 * sizeof(int16_t));
    if (beep) {
        int bn = voice_render_radio_beep(beep, 1400, false);
        if (bn > 0) esp_codec_dev_write(spk, beep, bn * 4);
    }

    /* Decode 8 kHz IMA ADPCM -> 2x upsampled + 3.2 kHz Butterworth reconstruction filter (zero buzz!) */
    voice_dec_t dec;
    voice_post_t post;
    voice_dec_init(&dec);
    voice_post_init(&post);
    int16_t prev = 0;
    size_t bi = 0;
    int64_t sum_sq = 0;
    int64_t n_out = 0;
    while (bi < len) {
        int frames = 0;
        /* Each ADPCM byte yields 2 samples @ 8 kHz -> 4 filtered frames @ 16 kHz */
        while (bi < len && frames + 4 <= CHUNK) {
            int16_t s0 = 0, s1 = 0;
            voice_dec_byte(&dec, adpcm[bi++], &s0, &s1);
            int16_t m0 = (int16_t)(((int32_t)prev + (int32_t)s0) >> 1);
            int16_t m1 = (int16_t)(((int32_t)s0 + (int32_t)s1) >> 1);
            int16_t seq[4] = {m0, s0, m1, s1};
            for (int k = 0; k < 4; k++) {
                int16_t fv = voice_post_filter(&post, seq[k]);
                s_out[(frames + k) * 2]     = fv;
                s_out[(frames + k) * 2 + 1] = fv;
                sum_sq += (int64_t)fv * (int64_t)fv;
                n_out++;
            }
            prev = s1;
            frames += 4;
        }
        if (frames > 0) {
            esp_codec_dev_write(spk, s_out, frames * 4);
        }
    }
    /* 3. Classic 90s walkie-talkie roger beep ("over!") + clean silence tail */
    if (beep) {
        int rn = voice_render_radio_beep(beep, 1400, true);
        if (rn > 0) esp_codec_dev_write(spk, beep, rn * 4);
        free(beep);
    }
    memset(s_out, 0, sizeof(s_out));
    esp_codec_dev_write(spk, s_out, sizeof(s_out));
    esp_codec_dev_set_out_vol(spk, saved_vol > 0 ? saved_vol : 75);
    int rms = (n_out > 0) ? (int)(__builtin_sqrt((double)sum_sq / (double)n_out)) : 0;
    ESP_LOGI(TAG, "PTT speaker playback done (%u B ADPCM, out_rms=%d, vol=%d, strong 90s codec)",
             (unsigned)len, rms, vvol);
}

static void mixer_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t spk = board_speaker();
    const seg_t *cur = NULL;
    int si = 0, n = 0, len = 0;
    uint32_t phase = 0;

    while (1) {
        /* Priority 1: Drain incoming 4-slot FIFO walkie-talkie queue cleanly in order!
         * (Waits while local user is actively holding BOOT to talk so speaker doesn't feed into mic!) */
        if (s_rxq_cnt > 0 && !s_rec_want && s_play_cur) {
            size_t vlen = 0;
            uint16_t sid = 0;
            char sname[12] = {0};
            portENTER_CRITICAL(&s_mux);
            if (s_rxq_cnt > 0 && s_rxq_buf[s_rxq_h]) {
                vlen = s_rxq_len[s_rxq_h];
                if (vlen > VOICE_MAX_ADPCM) vlen = VOICE_MAX_ADPCM;
                memcpy(s_play_cur, s_rxq_buf[s_rxq_h], vlen);
                sid = s_rxq_sid[s_rxq_h];
                snprintf(sname, sizeof(sname), "%s", s_rxq_name[s_rxq_h]);
                s_rxq_h = (uint8_t)((s_rxq_h + 1) % VOICE_QUEUE_SLOTS);
                s_rxq_cnt--;
            }
            portEXIT_CRITICAL(&s_mux);
            if (vlen > 0) {
                cur = NULL;
                s_playing_voice = true;
                float dur_s = (float)vlen / (float)(VOICE_SAMPLE_RATE / 2);
                if (sid != 0) lib_on_voice_msg(sid, sname, dur_s);
                if (!spk) spk = board_speaker();
                play_voice_stream(spk, s_play_cur, vlen);
                s_playing_voice = false;
                if (s_rxq_cnt > 0) vTaskDelay(pdMS_TO_TICKS(120));
                continue;
            }
        }

        portENTER_CRITICAL(&s_mux);
        uint8_t rq = s_req;
        s_req = 0xFF;
        portEXIT_CRITICAL(&s_mux);

        if (rq < SFX_COUNT) {
            cur = FX[rq];
            si = 0; n = 0; phase = 0;
            len = cur[0].ms ? (cur[0].ms * SR) / 1000 : 0;
            if (!len) cur = NULL;
        }

        if (!cur) {
            vTaskDelay(pdMS_TO_TICKS(15));
            continue;
        }

        int gain = s_gain_q8;
        for (int i = 0; i < CHUNK; i++) {
            int32_t samp = 0;
            if (cur) {
                const seg_t *sg = &cur[si];
                uint32_t f = (uint32_t)sg->f0 + (uint32_t)((int32_t)(sg->f1 - sg->f0) * n / (len ? len : 1));
                phase += (uint32_t)(((uint64_t)f << 32) / SR);
                int32_t w = (sg->wave == W_SQ)
                          ? ((phase & 0x80000000u) ? 16000 : -16000)
                          : (int32_t)((((phase >> 16) < 32768u) ? (phase >> 16) : (65535u - (phase >> 16))) - 16384);
                samp = (w * sg->vol * gain) >> 16;
                if (++n >= len) {
                    si++; n = 0;
                    if (si < 5 && cur[si].ms > 0) len = (cur[si].ms * SR) / 1000;
                    else cur = NULL;
                }
            }
            if (samp > 32767) samp = 32767;
            if (samp < -32768) samp = -32768;
            s_out[i * 2] = (int16_t)samp;
            s_out[i * 2 + 1] = (int16_t)samp;
        }
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    s_play_cur = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_saved_buf = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    for (int i = 0; i < VOICE_QUEUE_SLOTS; i++) {
        s_rxq_buf[i] = heap_caps_calloc(1, VOICE_MAX_ADPCM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    s_rec_pcm  = heap_caps_calloc(VOICE_MAX_SAMPLES, sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3584, NULL, 3, NULL, 0);
    xTaskCreatePinnedToCore(ptt_mic_task, "ptt_mic", 3584, NULL, 4, &s_mic_task, 0);
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    if (s >= SFX_COUNT || s_gain_q8 == 0) return;
    portENTER_CRITICAL(&s_mux);
    s_req = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
}

void audio_set_mode(int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 4) mode = 4;
    s_vol_mode = mode;
    static const int SFX_GAIN[5] = {0, 110, 165, 215, 250};
    static const int HW_VOL[5]   = {0, 52,  72,  92,  100};
    s_gain_q8 = SFX_GAIN[mode];
    board_set_volume(HW_VOL[mode]);
    ESP_LOGI(TAG, "Master volume -> level %d/4 (hw=%d, voice_boost=%d)",
             mode, HW_VOL[mode], (mode == 4) ? 115 : (mode == 3 ? 106 : (mode == 2 ? 96 : (mode == 1 ? 84 : 0))));
}

void audio_ptt_start(void)
{
    if (!s_rec_pcm) return;
    s_rec_pos = 0;
    s_rec_level = 0;
    s_rec_want = true;
    audio_sfx(SFX_PTT_ON);
    if (s_mic_task) xTaskNotifyGive(s_mic_task);
}

size_t audio_ptt_stop(uint8_t *adpcm_out, size_t max_bytes)
{
    s_rec_want = false;
    /* Wait briefly (up to 60 ms) for final 20ms DMA frame to settle */
    for (int i = 0; i < 6 && s_rec_busy; i++) vTaskDelay(pdMS_TO_TICKS(10));
    int n = s_rec_pos;
    if (n > 1400) n -= 320; /* trim trailing 40 ms BOOT button release click */
    audio_sfx(SFX_PTT_OFF);
    if (!s_rec_pcm || !adpcm_out || max_bytes == 0 || n < (VOICE_SAMPLE_RATE / 8)) {
        return 0; /* < 0.125 s accidental tap: ignore */
    }
    int32_t raw_pk = 0;
    for (int i = 0; i < n; i++) { int32_t a = s_rec_pcm[i] < 0 ? -s_rec_pcm[i] : s_rec_pcm[i]; if (a > raw_pk) raw_pk = a; }
    voice_normalize_pcm(s_rec_pcm, n);
    int32_t norm_pk = 0;
    for (int i = 0; i < n; i++) { int32_t a = s_rec_pcm[i] < 0 ? -s_rec_pcm[i] : s_rec_pcm[i]; if (a > norm_pk) norm_pk = a; }
    size_t enc = voice_adpcm_encode(s_rec_pcm, n, adpcm_out, max_bytes);
    ESP_LOGI(TAG, "PTT captured %d samples (%.2fs, raw_pk=%ld -> norm_pk=%ld) -> %u B ADPCM",
             n, (float)n / (float)VOICE_SAMPLE_RATE, (long)raw_pk, (long)norm_pk, (unsigned)enc);
    return enc;
}

uint8_t audio_ptt_level(void) { return s_rec_level; }
bool    audio_ptt_is_recording(void) { return s_rec_want; }
bool    audio_is_playing_voice(void) { return s_playing_voice; }

void audio_enqueue_voice_adpcm(uint16_t sender_id, const char *sender_name, const uint8_t *adpcm, size_t len)
{
    if (!adpcm || len == 0) return;
    if (len > VOICE_MAX_ADPCM) len = VOICE_MAX_ADPCM;
    portENTER_CRITICAL(&s_mux);
    if (s_rxq_cnt >= VOICE_QUEUE_SLOTS) {
        s_rxq_h = (uint8_t)((s_rxq_h + 1) % VOICE_QUEUE_SLOTS);
        s_rxq_cnt--;
    }
    uint8_t *dst = s_rxq_buf[s_rxq_t];
    if (dst) {
        memcpy(dst, adpcm, len);
        s_rxq_len[s_rxq_t] = len;
        s_rxq_sid[s_rxq_t] = sender_id;
        snprintf(s_rxq_name[s_rxq_t], sizeof(s_rxq_name[0]), "%.10s", sender_name ? sender_name : "FRIEND");
        s_rxq_t = (uint8_t)((s_rxq_t + 1) % VOICE_QUEUE_SLOTS);
        s_rxq_cnt++;
    }
    if (sender_id != 0 && s_saved_buf) {
        memcpy(s_saved_buf, adpcm, len);
        s_saved_len = len;
        s_saved_sid = sender_id;
        snprintf(s_saved_name, sizeof(s_saved_name), "%.10s", sender_name ? sender_name : "FRIEND");
    }
    portEXIT_CRITICAL(&s_mux);
}

bool audio_voice_replay(void)
{
    size_t len = 0;
    char sname[12] = {0};
    portENTER_CRITICAL(&s_mux);
    if (s_saved_buf && s_saved_len > 0) {
        len = s_saved_len;
        snprintf(sname, sizeof(sname), "%.10s", s_saved_name[0] ? s_saved_name : "FRIEND");
        if (s_rxq_cnt < 2) {
            uint8_t *dst = s_rxq_buf[s_rxq_t];
            if (dst) {
                memcpy(dst, s_saved_buf, len);
                s_rxq_len[s_rxq_t] = len;
                s_rxq_sid[s_rxq_t] = s_saved_sid;
                snprintf(s_rxq_name[s_rxq_t], sizeof(s_rxq_name[0]), "%.10s", sname);
                s_rxq_t = (uint8_t)((s_rxq_t + 1) % VOICE_QUEUE_SLOTS);
                s_rxq_cnt++;
            }
        }
    }
    portEXIT_CRITICAL(&s_mux);
    if (len > 0) {
        ESP_LOGI(TAG, "Replaying saved voice from %s (%u B ADPCM)", sname, (unsigned)len);
        return true;
    }
    return false;
}

void audio_voice_delete(void)
{
    portENTER_CRITICAL(&s_mux);
    s_saved_len = 0;
    s_saved_sid = 0;
    s_saved_name[0] = '\0';
    s_rxq_cnt = 0;
    s_rxq_h = 0;
    s_rxq_t = 0;
    portEXIT_CRITICAL(&s_mux);
    ESP_LOGI(TAG, "Deleted saved voice message");
}

void audio_play_voice_adpcm(const uint8_t *adpcm, size_t len)
{
    audio_enqueue_voice_adpcm(0, "", adpcm, len);
}
