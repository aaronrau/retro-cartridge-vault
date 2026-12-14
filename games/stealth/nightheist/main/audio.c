// Night Heist 4-channel 16-bit 16 kHz noir stealth-spy chiptune synthesizer & burglary SFX.
#include "audio.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "esp_codec_dev.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define FS      AUDIO_SAMPLE_RATE
#define FRAMES  256

static volatile int   s_mode = 2;
static volatile bgm_t s_bgm  = BGM_NONE;
static volatile sfx_t s_sfx_req = SFX_NONE;

static float s_ph0, s_ph1, s_ph2;
static float s_sfx_t, s_sfx_dur, s_sfx_f0, s_sfx_f1;
static int   s_sfx_wave;
static uint32_t s_noise = 0x5A17BEEFu;

static const float NOTE_HZ[24] = {
    110.0f, 116.5f, 123.5f, 130.8f, 138.6f, 146.8f, 155.6f, 164.8f,
    174.6f, 185.0f, 196.0f, 207.7f, 220.0f, 233.1f, 246.9f, 261.6f,
    277.2f, 293.7f, 311.1f, 329.6f, 349.2f, 370.0f, 392.0f, 440.0f
};

/* Original stealth-noir pizzicato bass & spy-heist motifs (0xFF = rest) */
static const uint8_t MEL_TITLE[16]   = {12,255,15,255, 18,17,15,255, 12,255,14,15, 19,255,17,15};
static const uint8_t MEL_SNEAK[16]   = { 0,255, 3,255,  6,255, 5,255,  0,255, 7,255,  5, 3, 2,255};
static const uint8_t MEL_ALERT[16]   = {12,13,12,18,   12,13,17,15,   12,13,12,19,   18,17,15,13};
static const uint8_t MEL_VICTORY[16] = {12,15,19,23,  255,19,23,23,   15,19,22,23,  255,22,23,255};

static void trigger_sfx(sfx_t s)
{
    s_sfx_t = 0;
    s_sfx_wave = 0;
    switch (s) {
    case SFX_UI_CLICK:  s_sfx_f0 = 680; s_sfx_f1 = 960;  s_sfx_dur = 0.045f; break;
    case SFX_UI_BACK:   s_sfx_f0 = 460; s_sfx_f1 = 280;  s_sfx_dur = 0.055f; break;
    case SFX_STEP:      s_sfx_f0 = 160; s_sfx_f1 = 95;   s_sfx_dur = 0.025f; s_sfx_wave = 1; break;
    case SFX_PICK_TICK: s_sfx_f0 = 1280; s_sfx_f1 = 1520; s_sfx_dur = 0.028f; break;
    case SFX_LOOT:      s_sfx_f0 = 740; s_sfx_f1 = 1480; s_sfx_dur = 0.16f;  break;
    case SFX_TARGET:    s_sfx_f0 = 523; s_sfx_f1 = 1568; s_sfx_dur = 0.34f;  break;
    case SFX_KEY:       s_sfx_f0 = 980; s_sfx_f1 = 1480; s_sfx_dur = 0.12f;  break;
    case SFX_DOOR:      s_sfx_f0 = 220; s_sfx_f1 = 440;  s_sfx_dur = 0.16f;  break;
    case SFX_SWITCH:    s_sfx_f0 = 520; s_sfx_f1 = 260;  s_sfx_dur = 0.11f;  break;
    case SFX_EMP:       s_sfx_f0 = 1100; s_sfx_f1 = 140; s_sfx_dur = 0.28f;  s_sfx_wave = 1; break;
    case SFX_SPOTTED:   s_sfx_f0 = 580; s_sfx_f1 = 880;  s_sfx_dur = 0.14f;  break;
    case SFX_ALARM:     s_sfx_f0 = 920; s_sfx_f1 = 620;  s_sfx_dur = 0.24f;  break;
    case SFX_BUSTED:    s_sfx_f0 = 320; s_sfx_f1 = 80;   s_sfx_dur = 0.44f;  s_sfx_wave = 1; break;
    case SFX_ESCAPE:    s_sfx_f0 = 587; s_sfx_f1 = 1320; s_sfx_dur = 0.38f;  break;
    case SFX_BUY:       s_sfx_f0 = 660; s_sfx_f1 = 1180; s_sfx_dur = 0.16f;  break;
    case SFX_EMPTY:     s_sfx_f0 = 240; s_sfx_f1 = 170;  s_sfx_dur = 0.08f;  break;
    default:            s_sfx_dur = 0; break;
    }
}

static void audio_task(void *arg)
{
    (void)arg;
    static int16_t s_out[FRAMES * 2];
    int step = 0;
    float step_t = 0;

    while (1) {
        if (s_sfx_req != SFX_NONE) {
            sfx_t req = s_sfx_req;
            s_sfx_req = SFX_NONE;
            trigger_sfx(req);
        }

        int m = s_mode;
        float gain = (m == 2) ? 0.26f : (m == 1 ? 0.12f : 0.0f);
        bgm_t b = s_bgm;
        float step_len = (b == BGM_ALERT) ? 0.115f : (b == BGM_SNEAK) ? 0.21f : 0.185f;
        const uint8_t *mel = (b == BGM_TITLE) ? MEL_TITLE :
                             (b == BGM_SNEAK) ? MEL_SNEAK :
                             (b == BGM_ALERT) ? MEL_ALERT :
                             (b == BGM_VICTORY) ? MEL_VICTORY : NULL;

        for (int i = 0; i < FRAMES; i++) {
            float sample = 0;
            if (gain > 0.0f) {
                if (mel) {
                    step_t += 1.0f / (float)FS;
                    if (step_t >= step_len) {
                        step_t -= step_len;
                        step = (step + 1) & 15;
                    }
                    uint8_t n = mel[step];
                    if (n < 24) {
                        float env = 1.0f - (step_t / step_len);
                        env = env * env; /* crisp pizzicato pluck! */
                        float f = NOTE_HZ[n] * ((b == BGM_SNEAK) ? 1.0f : 1.5f);
                        s_ph0 += f / (float)FS;
                        if (s_ph0 >= 1.0f) s_ph0 -= 1.0f;
                        float tri = (s_ph0 < 0.5f) ? (4.0f * s_ph0 - 1.0f) : (3.0f - 4.0f * s_ph0);
                        float sq = (s_ph0 < 0.30f) ? 1.0f : -1.0f;
                        sample += ((b == BGM_ALERT ? sq : tri) * 0.24f * env);

                        /* Deep walking stealth bass every other step */
                        float bf = NOTE_HZ[n % 12] * 0.5f;
                        s_ph1 += bf / (float)FS;
                        if (s_ph1 >= 1.0f) s_ph1 -= 1.0f;
                        sample += ((s_ph1 < 0.5f ? 0.14f : -0.14f) * env);
                    }
                }
                if (s_sfx_dur > 0.0f && s_sfx_t < s_sfx_dur) {
                    float u = s_sfx_t / s_sfx_dur;
                    float f = s_sfx_f0 + (s_sfx_f1 - s_sfx_f0) * u;
                    float env = 1.0f - u;
                    s_ph2 += f / (float)FS;
                    if (s_ph2 >= 1.0f) s_ph2 -= 1.0f;
                    float wv;
                    if (s_sfx_wave == 1) {
                        s_noise = s_noise * 1664525u + 1013904223u;
                        float nz = ((int32_t)(s_noise >> 16) - 32768) / 32768.0f;
                        wv = nz * 0.65f + (s_ph2 < 0.5f ? 0.35f : -0.35f);
                    } else {
                        wv = (s_ph2 < 0.35f) ? 1.0f : -1.0f;
                    }
                    sample += wv * 0.55f * env;
                    s_sfx_t += 1.0f / (float)FS;
                }
            }
            if (sample > 0.95f) sample = 0.95f;
            if (sample < -0.95f) sample = -0.95f;
            int16_t pcm = (int16_t)(sample * gain * 32767.0f);
            s_out[i * 2]     = pcm;
            s_out[i * 2 + 1] = pcm;
        }
        esp_codec_dev_handle_t spk = board_speaker();
        if (spk) esp_codec_dev_write(spk, s_out, sizeof(s_out));
        else vTaskDelay(pdMS_TO_TICKS(16));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(audio_task, "nh_aud", 3072, NULL, 2, NULL, 0);
    return ESP_OK;
}

void audio_sfx(sfx_t s)      { s_sfx_req = s; }
void audio_bgm(bgm_t b)      { s_bgm = b; }
void audio_set_mode(int m)   { s_mode = m < 0 ? 0 : (m > 2 ? 2 : m); }
