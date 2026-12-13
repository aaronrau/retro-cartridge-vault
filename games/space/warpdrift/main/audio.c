// Warp Drift 4-channel 16-bit 16 kHz sci-fi synth & deep-space arcade SFX.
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
static uint32_t s_noise = 0x57525031u;

static const float NOTE_HZ[24] = {
    110.0f, 116.5f, 123.5f, 130.8f, 138.6f, 146.8f, 155.6f, 164.8f,
    174.6f, 185.0f, 196.0f, 207.7f, 220.0f, 233.1f, 246.9f, 261.6f,
    277.2f, 293.7f, 311.1f, 329.6f, 349.2f, 370.0f, 392.0f, 440.0f
};

/* Original sci-fi arpeggio melodies (indices into NOTE_HZ, 255 = rest) */
static const uint8_t MEL_TITLE[16]   = {12,15,19,23, 22,19,15,19, 10,14,17,22, 19,17,15,14};
static const uint8_t MEL_SPACE[16]   = {12,19,15,22, 12,19,17,15, 10,17,14,19, 12,15,14,10};
static const uint8_t MEL_NEBULA[16]  = {15,255,19,22, 17,255,15,12, 14,255,17,19, 15,255,12,10};
static const uint8_t MEL_BOSS[16]    = {12,13,19,12, 13,22,19,18, 12,13,23,22, 19,18,17,15};
static const uint8_t MEL_VICTORY[16] = {15,19,22,23, 255,22,23,23, 19,22,23,23, 22,19,22,23};

static void trigger_sfx(sfx_t s)
{
    s_sfx_t = 0.0f;
    s_sfx_wave = 0;
    switch (s) {
    case SFX_UI_CLICK:   s_sfx_f0 = 720;  s_sfx_f1 = 1080; s_sfx_dur = 0.05f; break;
    case SFX_UI_BACK:    s_sfx_f0 = 520;  s_sfx_f1 = 300;  s_sfx_dur = 0.06f; break;
    case SFX_LASER:      s_sfx_f0 = 1320; s_sfx_f1 = 380;  s_sfx_dur = 0.06f; break;
    case SFX_PLASMA:     s_sfx_f0 = 380;  s_sfx_f1 = 110;  s_sfx_dur = 0.11f; s_sfx_wave = 1; break;
    case SFX_SEEKER:     s_sfx_f0 = 560;  s_sfx_f1 = 1180; s_sfx_dur = 0.09f; break;
    case SFX_ION:        s_sfx_f0 = 920;  s_sfx_f1 = 1520; s_sfx_dur = 0.08f; break;
    case SFX_SPECIAL:    s_sfx_f0 = 260;  s_sfx_f1 = 1280; s_sfx_dur = 0.24f; break;
    case SFX_BLINK:      s_sfx_f0 = 1480; s_sfx_f1 = 620;  s_sfx_dur = 0.10f; break;
    case SFX_SHIELD_HIT: s_sfx_f0 = 880;  s_sfx_f1 = 440;  s_sfx_dur = 0.08f; break;
    case SFX_HULL_HIT:   s_sfx_f0 = 220;  s_sfx_f1 = 75;   s_sfx_dur = 0.11f; s_sfx_wave = 1; break;
    case SFX_ROCK_SPLIT: s_sfx_f0 = 180;  s_sfx_f1 = 60;   s_sfx_dur = 0.13f; s_sfx_wave = 1; break;
    case SFX_EXPLODE:    s_sfx_f0 = 160;  s_sfx_f1 = 42;   s_sfx_dur = 0.26f; s_sfx_wave = 1; break;
    case SFX_SCRAP:      s_sfx_f0 = 780;  s_sfx_f1 = 1380; s_sfx_dur = 0.09f; break;
    case SFX_REACTOR:    s_sfx_f0 = 420;  s_sfx_f1 = 980;  s_sfx_dur = 0.12f; break;
    case SFX_WARP:       s_sfx_f0 = 220;  s_sfx_f1 = 1480; s_sfx_dur = 0.28f; break;
    case SFX_UPGRADE:    s_sfx_f0 = 523;  s_sfx_f1 = 1046; s_sfx_dur = 0.22f; break;
    case SFX_BOSS_WARN:  s_sfx_f0 = 140;  s_sfx_f1 = 72;   s_sfx_dur = 0.36f; s_sfx_wave = 1; break;
    case SFX_VICTORY:    s_sfx_f0 = 520;  s_sfx_f1 = 1320; s_sfx_dur = 0.34f; break;
    case SFX_GAMEOVER:   s_sfx_f0 = 320;  s_sfx_f1 = 80;   s_sfx_dur = 0.42f; break;
    default:             s_sfx_dur = 0.0f; break;
    }
}

static void audio_task(void *arg)
{
    (void)arg;
    static int16_t s_out[FRAMES * 2];
    int step = 0;
    float step_t = 0.0f;

    while (1) {
        if (s_sfx_req != SFX_NONE) {
            sfx_t req = s_sfx_req;
            s_sfx_req = SFX_NONE;
            trigger_sfx(req);
        }

        int m = s_mode;
        float gain = (m == 2) ? 0.26f : (m == 1 ? 0.12f : 0.0f);
        bgm_t b = s_bgm;
        float step_len = (b == BGM_BOSS) ? 0.12f : (b == BGM_NEBULA ? 0.22f : 0.15f);
        const uint8_t *mel = NULL;
        if (b == BGM_TITLE) mel = MEL_TITLE;
        else if (b == BGM_SPACE) mel = MEL_SPACE;
        else if (b == BGM_NEBULA) mel = MEL_NEBULA;
        else if (b == BGM_BOSS) mel = MEL_BOSS;
        else if (b == BGM_VICTORY) mel = MEL_VICTORY;

        for (int i = 0; i < FRAMES; i++) {
            float mix = 0.0f;
            if (gain > 0.0f) {
                step_t += 1.0f / (float)FS;
                if (step_t >= step_len) { step_t -= step_len; step = (step + 1) & 15; }
                if (mel) {
                    uint8_t ni = mel[step];
                    if (ni < 24) {
                        float hz = NOTE_HZ[ni];
                        s_ph0 += hz / (float)FS;
                        if (s_ph0 >= 1.0f) s_ph0 -= 1.0f;
                        mix += (s_ph0 < 0.30f ? 0.26f : -0.26f);
                    }
                    float bhz = NOTE_HZ[(step & 4) ? 7 : 0] * 0.5f;
                    s_ph1 += bhz / (float)FS;
                    if (s_ph1 >= 1.0f) s_ph1 -= 1.0f;
                    mix += (s_ph1 < 0.5f ? 0.20f : -0.20f);
                }
                if (s_sfx_dur > 0.0f && s_sfx_t < s_sfx_dur) {
                    float u = s_sfx_t / s_sfx_dur;
                    float f = s_sfx_f0 + (s_sfx_f1 - s_sfx_f0) * u;
                    s_ph2 += f / (float)FS;
                    if (s_ph2 >= 1.0f) s_ph2 -= 1.0f;
                    float env = 1.0f - u;
                    float w = (s_sfx_wave == 0) ? (s_ph2 < 0.5f ? 1.0f : -1.0f)
                                                : ((((s_noise = s_noise * 1664525u + 1013904223u) >> 24) / 128.0f) - 1.0f);
                    mix += w * env * 0.65f;
                    s_sfx_t += 1.0f / (float)FS;
                }
            }
            int32_t sample = (int32_t)(mix * gain * 32767.0f);
            if (sample > 32767) sample = 32767;
            if (sample < -32767) sample = -32767;
            s_out[i * 2] = (int16_t)sample;
            s_out[i * 2 + 1] = (int16_t)sample;
        }
        esp_codec_dev_handle_t spk = board_speaker();
        if (spk) esp_codec_dev_write(spk, s_out, sizeof(s_out));
        else vTaskDelay(pdMS_TO_TICKS(16));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(audio_task, "wd_audio", 3072, NULL, 5, NULL, 0);
    return ESP_OK;
}

void audio_sfx(sfx_t s) { s_sfx_req = s; }
void audio_bgm(bgm_t b) { s_bgm = b; }
void audio_set_mode(int mode) { s_mode = mode; }
