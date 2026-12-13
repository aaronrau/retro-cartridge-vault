// Crypt Rush 4-channel 16-bit 16 kHz dungeon chiptune synthesizer & arcade SFX.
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
static uint32_t s_noise = 0x12345678u;

static const float NOTE_HZ[24] = {
    110.0f, 116.5f, 123.5f, 130.8f, 138.6f, 146.8f, 155.6f, 164.8f,
    174.6f, 185.0f, 196.0f, 207.7f, 220.0f, 233.1f, 246.9f, 261.6f,
    277.2f, 293.7f, 311.1f, 329.6f, 349.2f, 370.0f, 392.0f, 440.0f
};

/* Original dark-fantasy dungeon arcade melodies (indices into NOTE_HZ, 0xFF = rest) */
static const uint8_t MEL_TITLE[16]   = {12,15,19,22, 19,15,17,14, 12,15,19,23, 22,19,17,15};
static const uint8_t MEL_CRYPT[16]   = {12,12,15,12, 17,12,15,14, 12,12,19,17, 15,14,12,10};
static const uint8_t MEL_DEEP[16]    = { 9,12,15,14,  9,12,17,15,  7,10,14,12,  9,12,10, 7};
static const uint8_t MEL_BOSS[16]    = {12,13,12,19, 12,13,18,17, 12,13,12,22, 19,18,17,15};
static const uint8_t MEL_VICTORY[16] = {15,19,22,23, 255,22,23,23, 19,22,23,23, 22,19,22,23};

static void trigger_sfx(sfx_t s)
{
    s_sfx_t = 0;
    s_sfx_wave = 0;
    switch (s) {
    case SFX_UI_CLICK:    s_sfx_f0 = 640; s_sfx_f1 = 920; s_sfx_dur = 0.05f; break;
    case SFX_UI_BACK:     s_sfx_f0 = 480; s_sfx_f1 = 300; s_sfx_dur = 0.06f; break;
    case SFX_SLASH:       s_sfx_f0 = 420; s_sfx_f1 = 130; s_sfx_dur = 0.07f; s_sfx_wave = 1; break;
    case SFX_ARROW:       s_sfx_f0 = 980; s_sfx_f1 = 420; s_sfx_dur = 0.06f; break;
    case SFX_MAGIC:       s_sfx_f0 = 520; s_sfx_f1 = 1120; s_sfx_dur = 0.09f; break;
    case SFX_HOLY:        s_sfx_f0 = 660; s_sfx_f1 = 990; s_sfx_dur = 0.10f; break;
    case SFX_HIT:         s_sfx_f0 = 260; s_sfx_f1 = 110; s_sfx_dur = 0.05f; s_sfx_wave = 1; break;
    case SFX_HURT:        s_sfx_f0 = 190; s_sfx_f1 = 80;  s_sfx_dur = 0.14f; s_sfx_wave = 1; break;
    case SFX_KILL:        s_sfx_f0 = 320; s_sfx_f1 = 680; s_sfx_dur = 0.09f; break;
    case SFX_SPAWNER:     s_sfx_f0 = 210; s_sfx_f1 = 55;  s_sfx_dur = 0.24f; s_sfx_wave = 1; break;
    case SFX_KEY:         s_sfx_f0 = 880; s_sfx_f1 = 1320; s_sfx_dur = 0.11f; break;
    case SFX_DOOR:        s_sfx_f0 = 240; s_sfx_f1 = 520; s_sfx_dur = 0.18f; break;
    case SFX_CHEST:       s_sfx_f0 = 523; s_sfx_f1 = 1046; s_sfx_dur = 0.30f; break;
    case SFX_FOOD:        s_sfx_f0 = 440; s_sfx_f1 = 880; s_sfx_dur = 0.14f; break;
    case SFX_SKILL:       s_sfx_f0 = 300; s_sfx_f1 = 1200; s_sfx_dur = 0.22f; break;
    case SFX_BOSS_ROAR:   s_sfx_f0 = 140; s_sfx_f1 = 58;  s_sfx_dur = 0.38f; s_sfx_wave = 1; break;
    case SFX_FLOOR_CLEAR: s_sfx_f0 = 520; s_sfx_f1 = 1240; s_sfx_dur = 0.35f; break;
    case SFX_REVIVE:      s_sfx_f0 = 440; s_sfx_f1 = 1180; s_sfx_dur = 0.28f; break;
    case SFX_GAMEOVER:    s_sfx_f0 = 320; s_sfx_f1 = 90;  s_sfx_dur = 0.45f; break;
    default:              s_sfx_dur = 0; break;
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
        float gain = (m == 2) ? 0.28f : (m == 1 ? 0.13f : 0.0f);
        bgm_t b = s_bgm;
        float step_len = (b == BGM_BOSS) ? 0.13f : (b == BGM_CRYPT ? 0.15f : 0.18f);
        const uint8_t *mel = NULL;
        if (b == BGM_TITLE) mel = MEL_TITLE;
        else if (b == BGM_CRYPT) mel = MEL_CRYPT;
        else if (b == BGM_DEEP) mel = MEL_DEEP;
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
                        mix += (s_ph0 < 0.25f ? 0.28f : -0.28f);
                    }
                    /* Bass pulse */
                    float bhz = NOTE_HZ[(step & 4) ? 5 : 0] * 0.5f;
                    s_ph1 += bhz / (float)FS;
                    if (s_ph1 >= 1.0f) s_ph1 -= 1.0f;
                    mix += (s_ph1 < 0.5f ? 0.22f : -0.22f);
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
    xTaskCreatePinnedToCore(audio_task, "cr_audio", 3072, NULL, 5, NULL, 0);
    return ESP_OK;
}

void audio_sfx(sfx_t s) { s_sfx_req = s; }
void audio_bgm(bgm_t b) { s_bgm = b; }
void audio_set_mode(int mode) { s_mode = mode; }
