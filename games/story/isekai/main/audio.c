// Isekai Hero! upbeat anime opening chiptune synthesizer & slapstick cartoon SFX.
#include "audio.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "esp_codec_dev.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define FS     AUDIO_SAMPLE_RATE
#define FRAMES 256

static volatile int   s_mode = 2;
static volatile bgm_t s_bgm  = BGM_NONE;
static volatile sfx_t s_sfx_req = SFX_NONE;

static float s_ph0, s_ph1, s_ph2;
static float s_sfx_t, s_sfx_dur, s_sfx_f0, s_sfx_f1;
static int   s_sfx_wave;
static uint32_t s_noise = 0x15E4A101u;

/* Bright anime major/pentatonic notes (A3..E5) */
static const float NOTE_HZ[24] = {
    220.0f, 233.1f, 246.9f, 261.6f, 277.2f, 293.7f, 311.1f, 329.6f,
    349.2f, 370.0f, 392.0f, 415.3f, 440.0f, 466.2f, 493.9f, 523.3f,
    554.4f, 587.3f, 622.3f, 659.3f, 698.5f, 740.0f, 784.0f, 880.0f
};

/* Original cheerful anime OP, comedy town, dramatic boss & warm ending chiptunes (0xFF = rest) */
static const uint8_t MEL_OP[16]     = {15,17,19,22, 19,17,15,12, 15,17,19,23, 22,19,17,15};
static const uint8_t MEL_COMEDY[16] = {12,15,17,15, 19,15,14,255, 12,15,19,17, 15,14,12,255};
static const uint8_t MEL_BOSS[16]   = {12,12,15,18, 17,15,14,12, 12,12,19,18, 17,15,13,12};
static const uint8_t MEL_ENDING[16] = {15,255,19,17, 15,255,12,14, 15,17,19,22, 23,22,19,255};

static void trigger_sfx(sfx_t s)
{
    s_sfx_t = 0;
    s_sfx_wave = 0;
    switch (s) {
    case SFX_UI_CLICK:  s_sfx_f0 = 760;  s_sfx_f1 = 1120; s_sfx_dur = 0.045f; break;
    case SFX_UI_BACK:   s_sfx_f0 = 520;  s_sfx_f1 = 310;  s_sfx_dur = 0.055f; break;
    case SFX_FLASH_CUE: s_sfx_f0 = 880;  s_sfx_f1 = 1760; s_sfx_dur = 0.11f;  break;
    case SFX_WHOOSH:    s_sfx_f0 = 420;  s_sfx_f1 = 1280; s_sfx_dur = 0.14f;  s_sfx_wave = 1; break;
    case SFX_CLANG:     s_sfx_f0 = 1480; s_sfx_f1 = 920;  s_sfx_dur = 0.22f;  break;
    case SFX_SUCCESS:   s_sfx_f0 = 587;  s_sfx_f1 = 1568; s_sfx_dur = 0.28f;  break;
    case SFX_NANI:      s_sfx_f0 = 980;  s_sfx_f1 = 220;  s_sfx_dur = 0.20f;  s_sfx_wave = 1; break;
    case SFX_BONK:      s_sfx_f0 = 380;  s_sfx_f1 = 95;   s_sfx_dur = 0.26f;  s_sfx_wave = 1; break;
    case SFX_BOING:     s_sfx_f0 = 190;  s_sfx_f1 = 720;  s_sfx_dur = 0.24f;  break;
    case SFX_HONK:      s_sfx_f0 = 310;  s_sfx_f1 = 290;  s_sfx_dur = 0.25f;  break;
    case SFX_SNEEZE:    s_sfx_f0 = 640;  s_sfx_f1 = 110;  s_sfx_dur = 0.34f;  s_sfx_wave = 1; break;
    case SFX_FANFARE:   s_sfx_f0 = 523;  s_sfx_f1 = 1568; s_sfx_dur = 0.42f;  break;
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
        float step_len = (b == BGM_BOSS) ? 0.125f : (b == BGM_OPENING) ? 0.14f : (b == BGM_ENDING) ? 0.22f : 0.165f;
        const uint8_t *mel = (b == BGM_OPENING) ? MEL_OP :
                             (b == BGM_COMEDY)  ? MEL_COMEDY :
                             (b == BGM_BOSS)    ? MEL_BOSS :
                             (b == BGM_ENDING)  ? MEL_ENDING : NULL;

        for (int i = 0; i < FRAMES; i++) {
            float sample = 0;
            if (gain > 0.0f) {
                if (mel) {
                    step_t += 1.0f / (float)FS;
                    if (step_t >= step_len) { step_t -= step_len; step = (step + 1) & 15; }
                    uint8_t n = mel[step];
                    if (n < 24) {
                        float env = 1.0f - (step_t / step_len) * 0.7f;
                        float f = NOTE_HZ[n];
                        s_ph0 += f / (float)FS;
                        if (s_ph0 >= 1.0f) s_ph0 -= 1.0f;
                        float lead = (s_ph0 < 0.25f) ? 1.0f : -1.0f; /* punchy NES anime pulse wave */
                        sample += lead * 0.20f * env;

                        float bf = NOTE_HZ[n % 12] * 0.5f;
                        s_ph1 += bf / (float)FS;
                        if (s_ph1 >= 1.0f) s_ph1 -= 1.0f;
                        float tri = (s_ph1 < 0.5f) ? (4.0f * s_ph1 - 1.0f) : (3.0f - 4.0f * s_ph1);
                        sample += tri * 0.16f;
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
                        wv = nz * 0.55f + (s_ph2 < 0.5f ? 0.45f : -0.45f);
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
            s_out[i * 2] = s_out[i * 2 + 1] = pcm;
        }
        esp_codec_dev_handle_t spk = board_speaker();
        if (spk) esp_codec_dev_write(spk, s_out, sizeof(s_out));
        else vTaskDelay(pdMS_TO_TICKS(16));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(audio_task, "ik_aud", 3072, NULL, 2, NULL, 0);
    return ESP_OK;
}

void audio_sfx(sfx_t s)    { s_sfx_req = s; }
void audio_bgm(bgm_t b)    { s_bgm = b; }
void audio_set_mode(int m) { s_mode = m < 0 ? 0 : (m > 2 ? 2 : m); }
