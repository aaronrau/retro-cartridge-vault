// Monster Vale RPG audio mixer: 16 chiptune monster-battle & taming SFX + SAM voice on Core 0.
#include "audio.h"

#include <ctype.h>
#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "game.h"
#include "sam_tts.h"

static const char *TAG = "audio";

#define SR              AUDIO_SAMPLE_RATE
#define MAX_SAM_SAMPLES (SAM_SAMPLE_RATE * 6)
#define CHUNK           320
#define STEP_FRAC       ((uint32_t)((((uint64_t)(SAM_SAMPLE_RATE - SR)) << 16) / SR))
#define NFX             4

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_OK]         = {S(880, 1175, 45, W_TRI, 150), END},
    [SFX_BACK]       = {S(520, 360, 55, W_TRI, 130), END},
    [SFX_TICK]       = {S(1200, 1320, 22, W_SQ, 80), END},
    [SFX_HIT]        = {S(0, 0, 45, W_NOISE, 190), S(240, 100, 90, W_TRI, 180), END},
    [SFX_SUPER]      = {S(0, 0, 55, W_NOISE, 210), S(784, 1568, 120, W_SQ, 160), S(1047, 1568, 90, W_TRI, 180), END},
    [SFX_RESIST]     = {S(280, 200, 80, W_TRI, 120), END},
    [SFX_TAME_THROW] = {S(440, 1200, 140, W_TRI, 160), S(600, 480, 90, W_SQ, 100), END},
    [SFX_TAME_OK]    = {S(523, 523, 80, W_TRI, 190), S(659, 659, 80, W_TRI, 190), S(784, 784, 80, W_TRI, 200),
                        S(1047, 1047, 260, W_TRI, 220), END},
    [SFX_TAME_FAIL]  = {S(440, 220, 160, W_SQ, 130), END},
    [SFX_HEAL]       = {S(659, 880, 75, W_TRI, 170), S(880, 1319, 120, W_TRI, 185), END},
    [SFX_LEVEL]      = {S(523, 523, 70, W_SQ, 135), S(659, 659, 70, W_SQ, 135), S(784, 784, 70, W_SQ, 140),
                        S(1047, 1319, 220, W_SQ, 160), END},
    [SFX_ENCOUNTER]  = {S(440, 659, 70, W_SQ, 135), S(659, 880, 70, W_SQ, 145), S(880, 1175, 110, W_SQ, 155), END},
    [SFX_WIN]        = {S(523, 523, 85, W_TRI, 195), S(784, 784, 85, W_TRI, 195), S(1047, 1047, 240, W_TRI, 210), END},
    [SFX_FAINT]      = {S(392, 330, 120, W_TRI, 160), S(294, 196, 220, W_TRI, 150), END},
    [SFX_CHALLENGE]  = {S(784, 784, 65, W_SQ, 140), S(0, 0, 25, W_REST, 0), S(1047, 1047, 130, W_SQ, 155), END},
    [SFX_TRADE]      = {S(587, 587, 70, W_TRI, 200), S(880, 880, 70, W_TRI, 200), S(1175, 1175, 80, W_TRI, 210),
                        S(1568, 1568, 280, W_TRI, 225), END},
};

typedef struct {
    const seg_t *seg;
    int si, n, len;
    uint32_t phase;
} fx_t;

typedef struct { char text[128]; } item_t;
typedef struct { uint8_t *buf; int n, max; } pcm8_t;

static QueueHandle_t s_q;
static SemaphoreHandle_t s_clause_done;
static TaskHandle_t s_mixer;
static pcm8_t s_pcm;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    const uint8_t *vbuf;
    int vn;
    uint32_t vi, vfrac;
    volatile bool vactive;
    fx_t fx[NFX];
    uint8_t req[8];
    int nreq;
    uint32_t lfsr;
} M = {.lfsr = 0xACE1u};

static volatile bool s_abort, s_speaking;
static volatile int s_gain_q8 = 256;
static int16_t s_out[CHUNK * 2];
static int32_t s_mix[CHUNK];

static void on_sample(void *ctx, uint8_t b)
{
    pcm8_t *p = ctx;
    if (p->n < p->max) p->buf[p->n++] = b;
}

static void sanitize(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 1 < n; in++) {
        char c = *in;
        if (isalnum((unsigned char)c) || strchr(" .,?!-", c)) out[o++] = c;
        else if (c == '\'') continue;
        else out[o++] = ' ';
    }
    out[o] = 0;
}

static void speak_task(void *arg)
{
    (void)arg;
    item_t it;
    char clean[128];
    while (1) {
        xQueueReceive(s_q, &it, portMAX_DELAY);
        s_speaking = true;
        s_abort = false;
        sanitize(it.text, clean, sizeof(clean));
        s_pcm.n = 0;
        if (sam_tts_say(clean, false, on_sample, &s_pcm) && s_pcm.n >= 2 && !s_abort) {
            xSemaphoreTake(s_clause_done, 0);
            portENTER_CRITICAL(&s_mux);
            M.vbuf = s_pcm.buf;
            M.vn = s_pcm.n;
            M.vi = M.vfrac = 0;
            M.vactive = true;
            portEXIT_CRITICAL(&s_mux);
            xTaskNotifyGive(s_mixer);
            xSemaphoreTake(s_clause_done, portMAX_DELAY);
        }
        s_speaking = uxQueueMessagesWaiting(s_q) > 0;
    }
}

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
        if (f->si >= 5 || f->seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = f->seg[f->si].ms * (SR / 1000);
    }
    if (!f->seg) return 0;
    const seg_t *s = &f->seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;
    int32_t env = 256;
    if (n < 32) env = n * 8;
    int rel = f->len / 3;
    if (n > f->len - rel) env = env * (f->len - n) / (rel ? rel : 1);
    int32_t v;
    if (s->wave == W_NOISE) {
        v = ((int32_t)(noise() & 0xFF) - 128) << 8;
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / SR);
        if (s->wave == W_SQ) {
            v = (f->phase & 0x80000000u) ? 32767 : -32767;
        } else {
            uint32_t ph = f->phase >> 16;
            v = ph < 32768 ? (int32_t)ph * 2 - 32768 : 32767 - ((int32_t)ph - 32768) * 2;
        }
    }
    return (v * (int32_t)s->vol >> 8) * env >> 8 >> (s->wave == W_SQ ? 2 : 1);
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

static bool sources_active(void)
{
    if (M.vactive || M.nreq) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void IRAM_ATTR mix_chunk(void)
{
    memset(s_mix, 0, sizeof(s_mix));
    if (M.vactive) {
        uint32_t i = M.vi, frac = M.vfrac;
        int j = 0;
        for (; j < CHUNK && i + 1 < (uint32_t)M.vn && !s_abort; j++) {
            int32_t a = (int32_t)M.vbuf[i] - 128, b = (int32_t)M.vbuf[i + 1] - 128;
            s_mix[j] += (((a << 8) + (((b - a) * (int32_t)frac) >> 8)) * 205) >> 8;
            frac += STEP_FRAC;
            i += 1 + (frac >> 16);
            frac &= 0xFFFF;
        }
        M.vi = i; M.vfrac = frac;
        if (j < CHUNK || s_abort) {
            M.vactive = false;
            xSemaphoreGive(s_clause_done);
        }
    }
    for (int k = 0; k < NFX; k++) {
        fx_t *f = &M.fx[k];
        for (int j = 0; j < CHUNK && f->seg; j++) s_mix[j] += fx_sample(f);
    }
    int gq = s_gain_q8;
    for (int j = 0; j < CHUNK; j++) {
        int32_t v = s_mix[j] * gq >> 8;
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        s_out[2 * j] = s_out[2 * j + 1] = (int16_t)v;
    }
}

static void mixer_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t spk = board_speaker();
    while (1) {
        if (!sources_active()) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
            continue;
        }
        take_requests();
        mix_chunk();
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    if (!sam_tts_init()) return ESP_ERR_NO_MEM;
    sam_voice_t v = {.speed = 66, .pitch = 68, .throat = 118, .mouth = 148};
    sam_tts_set_voice(&v);
    s_pcm = (pcm8_t){heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    s_q = xQueueCreate(4, sizeof(item_t));
    s_clause_done = xSemaphoreCreateBinary();
    if (!s_pcm.buf || !s_q || !s_clause_done) return ESP_ERR_NO_MEM;
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    xTaskCreatePinnedToCore(speak_task, "speak", 5120, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "Monster Vale audio mixer up: %d RPG SFX + SAM", SFX_COUNT);
    return ESP_OK;
}

bool audio_say(const char *text)
{
    item_t it;
    strlcpy(it.text, text, sizeof(it.text));
    if (xQueueSend(s_q, &it, 0) != pdTRUE) return false;
    s_speaking = true;
    return true;
}

void audio_hush(void)
{
    xQueueReset(s_q);
    s_abort = true;
    s_speaking = false;
}

bool audio_talking(void) { return s_speaking || M.vactive; }

void audio_sfx(sfx_t s)
{
    if (s >= SFX_COUNT || !FX[s][0].ms) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < (int)sizeof(M.req)) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode) { s_gain_q8 = mode >= 2 ? 256 : mode == 1 ? 80 : 0; }
