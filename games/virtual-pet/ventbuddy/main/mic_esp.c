// VENT BUDDY — Continuous Passive Dual-Mic ES7210 I2S Reader & Real-Time Emotional Voice DSP Task.
#include "mic_esp.h"

#include <string.h>
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "mic_dsp";

static emo_dsp_t       s_dsp;
static emo_snapshot_t  s_snap;
static float           s_feat[EMO_FEAT_DIM];
static bool            s_feat_ok = false;
static emo_algo_cfg_t  s_req_cfg = {3, 3, 3, 3, ALGO_PRESET_BALANCED};
static portMUX_TYPE    s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool   s_cfg_dirty = true;
static volatile bool   s_req_reset = false;
static volatile bool   s_ready = false;
static volatile float  s_dsp_ms = 0.0f;

/* Optional on-demand raw PCM capture (used only by serial debug `rec` command) */
static int16_t *volatile s_cap_buf = NULL;
static volatile int      s_cap_len = 0;
static volatile int      s_cap_pos = 0;
static volatile int      s_cap_ch  = 0;

static void mic_task(void *arg)
{
    esp_codec_dev_handle_t mic = board_mic();
    if (!mic) {
        ESP_LOGE(TAG, "no ES7210 mic codec handle");
        vTaskDelete(NULL);
        return;
    }

    int16_t *stereo = heap_caps_malloc(EMO_FRAME * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *mono   = heap_caps_malloc(EMO_FRAME * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    if (!stereo || !mono) {
        ESP_LOGE(TAG, "no internal RAM for mic buffers");
        free(stereo);
        free(mono);
        vTaskDelete(NULL);
        return;
    }

    emo_dsp_init(&s_dsp);
    s_snap = emo_dsp_snapshot(&s_dsp);
    s_ready = true;

    static const float GAIN_DB[5] = {27.0f, 30.0f, 34.5f, 36.0f, 37.5f};
    int64_t acc_us = 0;
    int frames = 0;

    while (1) {
        if (s_cfg_dirty) {
            emo_algo_cfg_t cfg;
            portENTER_CRITICAL(&s_mux);
            cfg = s_req_cfg;
            s_cfg_dirty = false;
            portEXIT_CRITICAL(&s_mux);
            emo_dsp_set_config(&s_dsp, &cfg);
            int gi = (cfg.mic_gain < 1 ? 1 : (cfg.mic_gain > 5 ? 5 : cfg.mic_gain)) - 1;
            esp_codec_dev_set_in_gain(mic, GAIN_DB[gi]);
            ESP_LOGI(TAG, "algo cfg: %s gain=%u(%.1fdB) stress=%u pitch=%u smooth=%u",
                     emo_preset_name((algo_preset_t)cfg.preset),
                     cfg.mic_gain, GAIN_DB[gi], cfg.stress_bias, cfg.pitch_react, cfg.smoothing);
        }
        if (s_req_reset) {
            s_req_reset = false;
            emo_dsp_reset_baseline(&s_dsp);
            ESP_LOGI(TAG, "speaker F0 & ambient noise baseline reset");
        }

        if (esp_codec_dev_read(mic, stereo, EMO_FRAME * 2 * sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        /* Use primary MIC1 cleanly (avoids off-axis 4.3 kHz comb-filter cancellation between opposite watch mics!) */
        for (int i = 0; i < EMO_FRAME; i++) {
            mono[i] = stereo[2 * i];
        }
        if (s_cap_buf && s_cap_pos < s_cap_len) {
            int16_t *cb = s_cap_buf;
            int pos = s_cap_pos;
            int rem = s_cap_len - pos;
            int take = rem < EMO_FRAME ? rem : EMO_FRAME;
            int ch = s_cap_ch;
            for (int i = 0; i < take; i++) {
                if (ch == 1)      cb[pos + i] = stereo[2 * i + 1];
                else if (ch == 2) cb[pos + i] = (int16_t)(((int32_t)stereo[2 * i] + (int32_t)stereo[2 * i + 1]) >> 1);
                else              cb[pos + i] = stereo[2 * i];
            }
            s_cap_pos = pos + take;
        }

        int64_t t0 = esp_timer_get_time();
        emo_dsp_process_frame(&s_dsp, mono, EMO_FRAME);
        acc_us += esp_timer_get_time() - t0;
        frames++;

        emo_snapshot_t snap = emo_dsp_snapshot(&s_dsp);
        float tmp_feat[EMO_FEAT_DIM];
        bool f_ok = emo_dsp_get_features(&s_dsp, tmp_feat);
        portENTER_CRITICAL(&s_mux);
        s_snap = snap;
        if (f_ok) {
            memcpy(s_feat, tmp_feat, sizeof(s_feat));
            s_feat_ok = true;
        }
        portEXIT_CRITICAL(&s_mux);

        if (frames >= 156) {   /* Log telemetry every ~5 seconds */
            s_dsp_ms = (float)acc_us / (float)frames / 1000.0f;
            ESP_LOGI(TAG, "emo=%s spk=%d vol=%.2f snr=%.1fdB f0=%.0f(b=%.0f) hnr=%.1fdB teo=%.2f ham=%.1f syl=%.1f | DSP %.2f ms/32ms",
                     emo_name(snap.emo), snap.speaking ? 1 : 0, snap.volume, snap.snr_db,
                     snap.f0_hz, snap.base_f0_hz, snap.hnr_db, snap.teo_stress,
                     snap.hammarberg_db, snap.syl_rate, s_dsp_ms);
            acc_us = 0;
            frames = 0;
        }
    }
}

esp_err_t mic_start(void)
{
    BaseType_t ok = xTaskCreatePinnedToCore(mic_task, "mic_dsp", 12288, NULL, 6, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_FAIL;
}

bool mic_get_emotion(emo_snapshot_t *out)
{
    if (!s_ready || !out) return false;
    portENTER_CRITICAL(&s_mux);
    *out = s_snap;
    portEXIT_CRITICAL(&s_mux);
    return true;
}

bool mic_get_features(float out[EMO_FEAT_DIM])
{
    if (!s_ready || !out) return false;
    bool ok;
    portENTER_CRITICAL(&s_mux);
    ok = s_feat_ok;
    if (ok) memcpy(out, s_feat, sizeof(s_feat));
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

void mic_set_sens(int sens)
{
    int s = sens < 0 ? 0 : (sens > 2 ? 2 : sens);
    portENTER_CRITICAL(&s_mux);
    s_req_cfg.mic_gain = (uint8_t)(s == 0 ? 1 : (s == 2 ? 5 : 3));
    s_cfg_dirty = true;
    portEXIT_CRITICAL(&s_mux);
}

void mic_set_algo_cfg(const emo_algo_cfg_t *cfg)
{
    if (!cfg) return;
    portENTER_CRITICAL(&s_mux);
    s_req_cfg = *cfg;
    s_cfg_dirty = true;
    portEXIT_CRITICAL(&s_mux);
}

void mic_reset_baseline(void)
{
    s_req_reset = true;
}

void mic_stats(float *dsp_ms)
{
    if (dsp_ms) *dsp_ms = s_dsp_ms;
}

int mic_capture_pcm(int16_t *dst, int n_samples, int ch)
{
    if (!s_ready || !dst || n_samples <= 0) return 0;
    s_cap_ch = ch;
    s_cap_pos = 0;
    s_cap_len = n_samples;
    s_cap_buf = dst;
    int wait_ms = (n_samples * 1000) / EMO_SR + 600;
    int elapsed = 0;
    while (s_cap_pos < n_samples && elapsed < wait_ms) {
        vTaskDelay(pdMS_TO_TICKS(10));
        elapsed += 10;
    }
    int got = s_cap_pos;
    s_cap_buf = NULL;
    return got;
}
