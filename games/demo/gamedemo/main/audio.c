// GAME DEMO — Crystalline Harmonic Synth Chimes, Orbital Pulses & Scene SFX (ES8311).
#include "audio.h"

#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "audio";

#define SR    AUDIO_SAMPLE_RATE
#define CHUNK 320
#define NFX   4
#define NSEGS 5

enum { W_SIN, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][NSEGS] = {
    [SFX_CHIME] = {
        S(880,  1320, 65, W_TRI, 175),
        S(1320, 1760, 95, W_TRI, 145),
        S(1760, 1760, 80, W_TRI,  75),
        END
    },
    [SFX_RING] = {
        S(587,  880,  55, W_TRI, 170),
        S(880,  1174, 75, W_TRI, 165),
        S(1174, 1568, 95, W_TRI, 110),
        END
    },
    [SFX_LASER] = {
        S(1900, 420,  90, W_TRI, 185),
        S(0,    0,    35, W_NOISE, 95),
        END
    },
    [SFX_BURST] = {
        S(440,  660,  60, W_TRI, 175),
        S(660,  990,  75, W_TRI, 185),
        S(990,  1320, 90, W_TRI, 160),
        S(1320, 1760, 120, W_TRI, 95),
        END
    },
    [SFX_SWITCH] = {
        S(320,  960,  55, W_TRI, 110),
        S(0,    0,    30, W_NOISE, 40),
        END
    },
    [SFX_TAP] = {
        S(740,  520,  22, W_TRI, 80),
        END
    },
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; } fx_t;

static TaskHandle_t s_mixer;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    fx_t     fx[NFX];
    uint8_t  req[8];
    int      nreq;
    uint32_t lfsr;
    int32_t  lp;
} M = {.lfsr = 0x3D51u};

static volatile int s_mode = 1;
static int16_t s_out[CHUNK * 2];
static int32_t s_mix[CHUNK];

static inline uint32_t noise(void)
{
    M.lfsr = (M.lfsr >> 1) ^ (-(M.lfsr & 1u) & 0xB400u);
    return M.lfsr;
}

static inline int32_t tri_wave(uint32_t ph)
{
    uint32_t p = ph >> 16;
    return (p < 32768u) ? ((int32_t)p * 2 - 32768) : (32767 - ((int32_t)p - 32768) * 2);
}

static inline int32_t fx_sample(fx_t *f)
{
    while (f->seg && f->n >= f->len) {
        f->si++;
        f->n = 0;
        if (f->si >= NSEGS || f->seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = f->seg[f->si].ms * (SR / 1000);
    }
    if (!f->seg) return 0;
    const seg_t *s = &f->seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;

    int32_t env = 256;
    if (n < 40) env = (n * 256) / 40;
    else if (f->len - n < 90) env = ((f->len - n) * 256) / 90;
    if (env < 0) env = 0;

    int32_t raw;
    if (s->wave == W_NOISE) {
        int32_t w = (int32_t)(noise() & 0xFFFFu) - 32768;
        M.lp += (w - M.lp) >> 2;
        raw = M.lp;
    } else {
        int32_t hz = (int32_t)s->f0 + ((int32_t)(s->f1 - s->f0) * n) / (f->len > 0 ? f->len : 1);
        f->phase += (uint32_t)((int64_t)hz * 4294967296LL / SR);
        raw = tri_wave(f->phase);
    }
    return ((raw * (int32_t)s->vol) >> 8) * env >> 8;
}

static void start_fx(uint8_t id)
{
    if (id >= SFX_COUNT) return;
    int slot = 0;
    for (int i = 0; i < NFX; i++) {
        if (!M.fx[i].seg) { slot = i; break; }
    }
    M.fx[slot] = (fx_t){.seg = FX[id], .si = 0, .n = 0, .len = FX[id][0].ms * (SR / 1000), .phase = 0};
}

static void mixer_task(void *arg)
{
    esp_codec_dev_handle_t spk = board_speaker();
    if (!spk) { vTaskDelete(NULL); return; }
    board_set_volume(76);
    while (1) {
        uint8_t q[8];
        int nq = 0;
        portENTER_CRITICAL(&s_mux);
        nq = M.nreq;
        if (nq > 0) memcpy(q, M.req, (size_t)nq);
        M.nreq = 0;
        portEXIT_CRITICAL(&s_mux);
        for (int i = 0; i < nq; i++) start_fx(q[i]);

        int mode = s_mode;
        bool active = false;
        for (int i = 0; i < NFX; i++) if (M.fx[i].seg) active = true;

        if (!active || mode == 0) {
            memset(s_out, 0, sizeof(s_out));
        } else {
            memset(s_mix, 0, sizeof(s_mix));
            for (int f = 0; f < NFX; f++) {
                if (!M.fx[f].seg) continue;
                for (int i = 0; i < CHUNK; i++) s_mix[i] += fx_sample(&M.fx[f]);
            }
            for (int i = 0; i < CHUNK; i++) {
                int32_t v = s_mix[i] >> 1;
                if (v > 30000) v = 30000;
                if (v < -30000) v = -30000;
                s_out[2 * i] = s_out[2 * i + 1] = (int16_t)v;
            }
        }
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    if (!board_speaker()) return ESP_ERR_NOT_FOUND;
    xTaskCreatePinnedToCore(mixer_task, "audio", 3072, NULL, 4, &s_mixer, 0);
    ESP_LOGI(TAG, "ES8311 harmonic synth mixer started");
    return ESP_OK;
}

void audio_play(sfx_t id)
{
    if (s_mode == 0 || id >= SFX_COUNT) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < 8) M.req[M.nreq++] = (uint8_t)id;
    portEXIT_CRITICAL(&s_mux);
}

void audio_set_mode(int mode) { s_mode = mode ? 1 : 0; }
