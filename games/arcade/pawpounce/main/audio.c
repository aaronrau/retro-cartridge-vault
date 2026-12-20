// PAW POUNCE — Cat-Friendly Mouse Squeaks, Delicate Patter & Peek Chirps (ES8311).
// Pure silence between events so every mouse chirp & rustle triggers real feline curiosity!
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
#define NSEGS 6

enum { W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

/* Frequency-modulated soft triangle chirps tuned to realistic audible mouse squeaks (2.0-4.2 kHz) */
static const seg_t FX[SFX_COUNT][NSEGS] = {
    [SFX_SQUEAK_HIT] = {
        S(2350, 3850, 62, W_TRI, 215),
        S(0,    0,    24, W_REST,  0),
        S(3350, 2100, 82, W_TRI, 185),
        END
    },
    [SFX_PEEK] = {
        S(0,    0,    28, W_NOISE, 42),
        S(3050, 3680, 48, W_TRI,  108),
        END
    },
    [SFX_SPOOK] = {
        S(2550, 4150, 58, W_TRI, 155),
        END
    },
    [SFX_SCURRY] = {
        S(0,    0,    14, W_NOISE, 32),
        END
    },
    [SFX_CALL] = {
        S(2600, 3750, 56, W_TRI, 200),
        S(0,    0,    38, W_REST,  0),
        S(2850, 4050, 58, W_TRI, 210),
        S(0,    0,    42, W_REST,  0),
        S(3400, 2250, 74, W_TRI, 185),
        END
    },
    [SFX_TAP] = {
        S(680,  420,  22, W_TRI, 72),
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
} M = {.lfsr = 0x5041u};

static volatile int s_mode = 2; /* 0=mute, 1=quiet, 2=on */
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
    int atk = f->len / 5;
    if (atk < 18) atk = 18;
    if (n < atk) env = (n * 256) / atk;
    int rel = f->len / 3;
    if (rel < 18) rel = 18;
    if (n > f->len - rel) env = env * (f->len - n) / rel;
    if (env < 0) env = 0;

    int32_t v;
    if (s->wave == W_NOISE) {
        int32_t raw = ((int32_t)(noise() & 0xFF) - 128) << 7;
        M.lp += (raw - M.lp) >> 2;
        v = M.lp;
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / SR);
        v = tri_wave(f->phase);
    }
    return ((v * (int32_t)s->vol >> 8) * env >> 8) >> 1;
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
        M.fx[k] = (fx_t){
            .seg = FX[s],
            .si  = 0,
            .n   = 0,
            .len = FX[s][0].ms * (SR / 1000),
            .phase = 0,
        };
    }
    M.nreq = 0;
    portEXIT_CRITICAL(&s_mux);
}

static void audio_task(void *arg)
{
    esp_codec_dev_handle_t spk = board_speaker();
    bool playing = false;
    while (1) {
        take_requests();
        bool any = false;
        for (int i = 0; i < NFX; i++) {
            if (M.fx[i].seg) { any = true; break; }
        }
        if (!any || s_mode == 0 || !spk) {
            if (playing && spk) {
                memset(s_out, 0, sizeof(s_out));
                esp_codec_dev_write(spk, s_out, sizeof(s_out));
                playing = false;
            }
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
            continue;
        }

        int gain = (s_mode == 1) ? 105 : 220;
        memset(s_mix, 0, sizeof(s_mix));
        for (int i = 0; i < NFX; i++) {
            if (!M.fx[i].seg) continue;
            for (int j = 0; j < CHUNK; j++) {
                s_mix[j] += fx_sample(&M.fx[i]);
            }
        }
        for (int j = 0; j < CHUNK; j++) {
            int32_t v = (s_mix[j] * gain) >> 8;
            if (v > 30000) v = 30000;
            else if (v < -30000) v = -30000;
            s_out[2 * j]     = (int16_t)v;
            s_out[2 * j + 1] = (int16_t)v;
        }
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
        playing = true;
    }
}

esp_err_t audio_init(void)
{
    BaseType_t ok = xTaskCreatePinnedToCore(audio_task, "audio", 3072, NULL, 4, &s_mixer, 0);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "cat-friendly mouse squeak synth ready");
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    if ((unsigned)s >= SFX_COUNT || s_mode == 0) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < 8) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 2) mode = 2;
    s_mode = mode;
}
