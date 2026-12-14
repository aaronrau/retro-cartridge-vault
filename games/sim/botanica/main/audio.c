// BOTANICA 3D — Serene Organic Acoustic Synthesizer (Pure Sine Water Droplets, Silky Mist & Harp Chimes).
#include "audio.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"

static const char *TAG = "audio";

#define SR    AUDIO_SAMPLE_RATE
#define CHUNK 320
#define NFX   6

enum { W_SINE, W_SOFT, W_MIST, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

/* Pure acoustic botanical sound palette (no harsh retro square waves!) */
static const seg_t FX[SFX_COUNT][6] = {
    [SFX_WATER]    = {S(460, 840, 62, W_SINE, 155), S(0, 0, 38, W_REST, 0),
                      S(580, 990, 58, W_SINE, 135), S(0, 0, 32, W_REST, 0),
                      S(520, 920, 65, W_SINE, 125), END},
    [SFX_MIST]     = {S(0, 0, 280, W_MIST, 140), S(1046, 1318, 120, W_SINE, 75), END},
    [SFX_SUN]      = {S(523, 523, 95, W_SINE, 125), S(784, 784, 95, W_SINE, 130),
                      S(988, 988, 180, W_SINE, 115), END},
    [SFX_FEED]     = {S(587, 587, 72, W_SOFT, 130), S(740, 740, 72, W_SOFT, 130),
                      S(880, 880, 150, W_SINE, 120), END},
    [SFX_PRUNE]    = {S(1850, 920, 32, W_MIST, 145), S(1046, 1046, 140, W_SINE, 125), END},
    [SFX_STAGE_UP] = {S(523, 523, 80, W_SINE, 135), S(659, 659, 80, W_SINE, 135),
                      S(784, 784, 80, W_SINE, 140), S(988, 988, 90, W_SINE, 140),
                      S(1175, 1175, 240, W_SINE, 130), END},
    [SFX_TAP]      = {S(740, 860, 28, W_SINE, 85), END},
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; int32_t lp; } fx_t;

static int16_t s_sin[256];
static TaskHandle_t s_mixer;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    fx_t fx[NFX];
    uint8_t req[8];
    int nreq;
    uint32_t lfsr;
} M = {.lfsr = 0x5EEDu};

static volatile int s_gain_q8 = 256;
static int16_t s_out[CHUNK * 2];
static int32_t s_mix[CHUNK];

static inline uint32_t noise(void)
{
    M.lfsr = (M.lfsr >> 1) ^ (-(M.lfsr & 1u) & 0xB400u);
    return M.lfsr;
}

static inline int32_t fx_sample(fx_t *f)
{
    while (f->seg && f->n >= f->len) {
        f->si++;
        f->n = 0;
        if (f->si >= 6 || f->seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = f->seg[f->si].ms * (SR / 1000);
    }
    if (!f->seg) return 0;
    const seg_t *s = &f->seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;

    /* Smooth percussive acoustic envelope (soft attack, exponential-like smooth decay) */
    int32_t env = 256;
    if (n < 48) env = (n * 256) / 48;
    else {
        int rem = f->len - n;
        int dec = f->len - 48;
        if (dec > 0) {
            int32_t t = (rem * 256) / dec;
            env = (t * t) >> 8;
        }
    }

    int32_t v;
    if (s->wave == W_MIST) {
        /* Band-smoothed silky water mist air hiss */
        int32_t raw = ((int32_t)(noise() & 0xFF) - 128) << 7;
        f->lp += (raw - f->lp) >> 2;
        v = raw - (f->lp >> 1);
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / SR);
        v = s_sin[(f->phase >> 24) & 255];
        if (s->wave == W_SOFT) {
            /* Warm wooden marimba overtone (fundamental + subtle 2nd harmonic) */
            v = (v * 3 + s_sin[(f->phase >> 23) & 255]) >> 2;
        }
    }
    return ((v * (int32_t)s->vol) >> 8) * env >> 9;
}

static void take_requests(void)
{
    portENTER_CRITICAL(&s_mux);
    for (int r = 0; r < M.nreq; r++) {
        int s = M.req[r], k = 0;
        for (int i = 0; i < NFX; i++) {
            if (!M.fx[i].seg) { k = i; break; }
            if (M.fx[i].si > M.fx[k].si) k = i;
        }
        M.fx[k] = (fx_t){.seg = FX[s], .si = 0, .n = 0, .len = FX[s][0].ms * (SR / 1000)};
    }
    M.nreq = 0;
    portEXIT_CRITICAL(&s_mux);
}

static bool any_active(void)
{
    if (M.nreq) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void mixer_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t spk = board_speaker();
    while (1) {
        if (!any_active()) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
            continue;
        }
        take_requests();
        memset(s_mix, 0, sizeof(s_mix));
        for (int k = 0; k < NFX; k++) {
            fx_t *f = &M.fx[k];
            for (int j = 0; j < CHUNK && f->seg; j++) s_mix[j] += fx_sample(f);
        }
        int gq = s_gain_q8;
        for (int j = 0; j < CHUNK; j++) {
            int32_t v = (s_mix[j] * gq) >> 8;
            if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
            s_out[2 * j] = s_out[2 * j + 1] = (int16_t)v;
        }
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    for (int i = 0; i < 256; i++) {
        s_sin[i] = (int16_t)(sinf((float)i * (6.2831853f / 256.0f)) * 30000.0f);
    }
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    ESP_LOGI(TAG, "BOTANICA acoustic sine/harp/mist audio ready");
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    if (s >= SFX_COUNT || !FX[s][0].ms) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < (int)sizeof(M.req)) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode)
{
    s_gain_q8 = mode >= 2 ? 256 : (mode == 1 ? 110 : 0);
}
