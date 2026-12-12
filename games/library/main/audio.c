// Lightweight retro chiptune SFX synthesizer for Retro Cartridge Library OS.
#include "audio.h"

#include <string.h>
#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SR    AUDIO_SAMPLE_RATE
#define CHUNK 320

enum { W_SQ, W_TRI };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_TICK]   = {S(1100, 1320, 24, W_SQ,  90), END},
    [SFX_OK]     = {S(784,  1175, 45, W_TRI, 150), END},
    [SFX_BACK]   = {S(520,  340,  55, W_TRI, 130), END},
    [SFX_INSERT] = {S(440,  440,  40, W_SQ,  140), S(880, 1319, 90, W_TRI, 175), END},
    [SFX_WIN]    = {S(523,  523,  70, W_TRI, 180), S(659, 659, 70, W_TRI, 180),
                    S(784,  784,  70, W_TRI, 190), S(1047, 1047, 220, W_TRI, 210), END},
    [SFX_ERR]    = {S(320,  180,  140, W_SQ, 140), END},
};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint8_t s_req = 0xFF;
static volatile int s_gain_q8 = 220;
static int16_t s_out[CHUNK * 2];

static void mixer_task(void *arg)
{
    (void)arg;
    const seg_t *cur = NULL;
    int si = 0, n = 0, len = 0;
    uint32_t phase = 0;

    while (1) {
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
            vTaskDelay(pdMS_TO_TICKS(20));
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
        esp_codec_dev_write(board_speaker(), s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 2, NULL, 0);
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
    s_gain_q8 = (mode == 0) ? 0 : (mode == 1 ? 100 : 220);
}
