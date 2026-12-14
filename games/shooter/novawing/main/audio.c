// NOVA WING — Retro Space-Shooter Synth BGM, Starfighter Afterburner, 12 Crisp SFX & SAM Radio Comms.
#include "audio.h"

#include <ctype.h>
#include <math.h>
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
#define NFX             5

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_LASER]     = {S(1550, 420, 68, W_SQ, 105), END},
    [SFX_HYPER]     = {S(1980, 520, 82, W_SQ, 120), S(960, 280, 40, W_TRI, 120), END},
    [SFX_CHARGE]    = {S(440, 1320, 140, W_TRI, 145), S(1320, 1760, 60, W_SQ, 90), END},
    [SFX_TORPEDO]   = {S(1200, 300, 130, W_SQ, 135), S(0, 0, 120, W_NOISE, 140), END},
    [SFX_ROLL]      = {S(380, 1180, 95, W_TRI, 175), S(1180, 460, 110, W_TRI, 165), END},
    [SFX_BOOST]     = {S(240, 1120, 180, W_TRI, 190), S(0, 0, 180, W_NOISE, 135), END},
    [SFX_BOMB]      = {S(0, 0, 160, W_NOISE, 235), S(260, 55, 290, W_TRI, 230), S(0, 0, 190, W_NOISE, 180), END},
    [SFX_RING]      = {S(784, 784, 52, W_SQ, 115), S(1047, 1047, 52, W_SQ, 115), S(1568, 1568, 130, W_TRI, 185), END},
    [SFX_POWERUP]   = {S(523, 523, 55, W_SQ, 120), S(659, 659, 55, W_SQ, 120), S(784, 784, 55, W_SQ, 120),
                       S(1319, 1319, 160, W_TRI, 200), END},
    [SFX_HIT]       = {S(0, 0, 55, W_NOISE, 210), S(310, 95, 110, W_TRI, 190), END},
    [SFX_EXPLODE]   = {S(0, 0, 115, W_NOISE, 225), S(220, 58, 220, W_TRI, 210), END},
    [SFX_BOSS_DOWN] = {S(0, 0, 140, W_NOISE, 240), S(320, 62, 240, W_TRI, 230), S(0, 0, 180, W_NOISE, 210),
                       S(523, 1047, 260, W_TRI, 210), END},
    [SFX_ALARM]     = {S(880, 660, 130, W_SQ, 135), S(0, 0, 50, W_REST, 0), S(880, 660, 130, W_SQ, 135), END},
    [SFX_TAP]       = {S(1100, 1380, 26, W_SQ, 90), END},
};

/* Original heroic arcade space-wing melodies (C minor / D heroic brass-synth motifs) */
static const uint16_t MEL_FLIGHT[16] = {
    392, 523, 587, 659,  784, 659, 587, 523,
    440, 587, 659, 784,  880, 784, 659, 587,
};
static const uint16_t BASS_FLIGHT[16] = {
    131, 131, 196, 131,  147, 147, 220, 147,
    175, 175, 262, 175,  196, 196, 294, 196,
};
static const uint16_t MEL_BOSS[16] = {
    330, 349, 330, 294,  330, 392, 440, 392,
    494, 440, 392, 349,  330, 294, 247, 294,
};
static const uint16_t BASS_BOSS[16] = {
    110, 110, 165, 110,  117, 117, 175, 117,
    131, 131, 196, 131,  123, 123, 185, 123,
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; } fx_t;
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
    uint32_t lead_ph, bass_ph, jet_ph;
    float bgm_t, jet_v;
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
        else if (c != '\'') out[o++] = ' ';
    }
    out[o] = 0;
}

static void speak_task(void *arg)
{
    item_t it;
    char clean[128];
    while (1) {
        xQueueReceive(s_q, &it, portMAX_DELAY);
        s_speaking = true;
        s_abort = false;
        sanitize(it.text, clean, sizeof(clean));
        s_pcm.n = 0;
        if (clean[0] && sam_tts_say(clean, false, on_sample, &s_pcm) && s_pcm.n >= 2 && !s_abort) {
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
    if (n < 28) env = n * 9;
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

static void IRAM_ATTR mix_bgm_and_jet(const game_sound_t *g)
{
    if (g->paused) return;
    bool play_bgm = (g->playing || g->title);
    float duck = M.vactive ? 0.35f : 1.0f;
    float tempo = g->boss ? 7.8f : (g->title ? 4.8f : 6.4f);
    const uint16_t *mel = g->boss ? MEL_BOSS : MEL_FLIGHT;
    const uint16_t *bas = g->boss ? BASS_BOSS : BASS_FLIGHT;
    float want_j = g->engine ? (0.04f + 0.04f * g->boost) * duck : 0.0f;
    M.jet_v += (want_j - M.jet_v) * 0.25f;

    for (int j = 0; j < CHUNK; j++) {
        int32_t acc = 0;
        if (play_bgm) {
            M.bgm_t += tempo / (float)SR;
            int step = ((int)M.bgm_t) & 15;
            float frac = M.bgm_t - floorf(M.bgm_t);
            uint16_t lf = mel[step];
            uint16_t bf = bas[step];
            M.lead_ph += (uint32_t)(lf * (4294967296.0f / SR));
            M.bass_ph += (uint32_t)(bf * (4294967296.0f / SR));
            /* Crisp arcade 25% pulse lead + deep triangle synth bass */
            int32_t lead = ((M.lead_ph >> 30) == 0 ? 1900 : -650);
            if (frac > 0.78f) lead >>= 1;
            uint32_t bp = M.bass_ph >> 16;
            int32_t bass = (bp < 32768 ? (int32_t)bp * 2 - 32768 : 32767 - ((int32_t)bp - 32768) * 2) >> 4;
            acc += (int32_t)((lead + bass) * duck);
        }
        if (M.jet_v > 0.002f) {
            M.jet_ph += (uint32_t)((78.0f + g->boost * 55.0f) * (4294967296.0f / SR));
            int32_t hum = ((M.jet_ph & 0x80000000u) ? 14000 : -14000);
            acc += (int32_t)(hum * M.jet_v);
        }
        s_mix[j] += acc;
    }
}

static bool sources_active(const game_sound_t *g)
{
    if (M.vactive || M.nreq) return true;
    if (!g->paused && (g->playing || g->title || g->engine)) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void IRAM_ATTR mix_chunk(const game_sound_t *g)
{
    memset(s_mix, 0, sizeof(s_mix));
    if (M.vactive) {
        uint32_t i = M.vi, frac = M.vfrac;
        int j = 0;
        for (; j < CHUNK && i + 1 < (uint32_t)M.vn && !s_abort; j++) {
            int32_t a = (int32_t)M.vbuf[i] - 128, b = (int32_t)M.vbuf[i + 1] - 128;
            s_mix[j] += (((a << 8) + (((b - a) * (int32_t)frac) >> 8)) * 210) >> 8;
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
    mix_bgm_and_jet(g);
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
    esp_codec_dev_handle_t spk = board_speaker();
    game_sound_t g;
    while (1) {
        game_sound(&g);
        if (!sources_active(&g)) {
            M.jet_v = 0;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
            continue;
        }
        take_requests();
        mix_chunk(&g);
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    if (!sam_tts_init()) return ESP_ERR_NO_MEM;
    sam_voice_t v = {.speed = 62, .pitch = 72, .throat = 118, .mouth = 148};
    sam_tts_set_voice(&v);
    s_pcm = (pcm8_t){heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    s_q = xQueueCreate(3, sizeof(item_t));
    s_clause_done = xSemaphoreCreateBinary();
    if (!s_pcm.buf || !s_q || !s_clause_done) return ESP_ERR_NO_MEM;
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    xTaskCreatePinnedToCore(speak_task, "speak", 5120, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "NOVA WING synth mixer + %d SFX + SAM radio ready", SFX_COUNT);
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
