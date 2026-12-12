// The audio mixer. One task writes 20 ms chunks of 16 kHz to the speaker and mixes:
//   - the car: a buzzy engine (25% pulse plus a square an octave down) whose pitch follows the
//     revs and whose loudness follows the throttle, a two-tone siren wail when a cop is chasing,
//     and filtered noise for skids; all read from game_sound() once per chunk;
//   - one-shot effects from a table of segments (square, triangle, noise; pitch glides);
//   - the fixer's voice: SAM renders a clause at a time into 8-bit 22050 Hz PCM in the speak
//     task; the mixer resamples it, and the engine ducks under it.
// The game state is read without a lock: a few floats and flags, a chunk late at worst.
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
#define MAX_SAM_SAMPLES (SAM_SAMPLE_RATE * 9)   /* SAM caps one call at ~10 s */
#define CHUNK           320                     /* 20 ms */
#define STEP_FRAC       ((uint32_t)((((uint64_t)(SAM_SAMPLE_RATE - SR)) << 16) / SR))
#define NFX             4

/* ------------------------------------------------------------------ effects */

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}
static const seg_t FX[SFX_COUNT][5] = {
    [SFX_TAP] = {S(1200, 1200, 25, W_SQ, 90), END},
    [SFX_BUMP] = {S(0, 0, 40, W_NOISE, 110), S(140, 90, 40, W_TRI, 150), END},
    [SFX_CRASH] = {S(0, 0, 60, W_NOISE, 230), S(0, 0, 90, W_NOISE, 150), S(0, 0, 120, W_NOISE, 80), END},
    [SFX_BOOM] = {S(0, 0, 80, W_NOISE, 255), S(90, 40, 260, W_TRI, 255), S(0, 0, 300, W_NOISE, 120), END},
    [SFX_DOOR] = {S(0, 0, 20, W_NOISE, 160), S(220, 160, 50, W_TRI, 180), END},
    [SFX_HORN] = {S(370, 370, 220, W_SQ, 130), END},
    [SFX_CASH] = {S(1320, 1320, 60, W_SQ, 110), S(1760, 1760, 140, W_SQ, 110), END},
    [SFX_JOB] = {S(523, 523, 90, W_TRI, 200), S(784, 784, 160, W_TRI, 200), END},
    [SFX_DONE] = {S(523, 523, 90, W_TRI, 210), S(659, 659, 90, W_TRI, 210), S(784, 784, 90, W_TRI, 210),
                  S(1047, 1047, 300, W_TRI, 220), END},
    [SFX_FAIL] = {S(392, 392, 160, W_SQ, 120), S(330, 330, 160, W_SQ, 120), S(262, 200, 380, W_SQ, 120), END},
    [SFX_CHECK] = {S(880, 1320, 90, W_TRI, 200), END},
    [SFX_HEAT] = {S(988, 988, 80, W_SQ, 110), S(0, 0, 40, W_REST, 0), S(988, 988, 80, W_SQ, 110), END},
    [SFX_LOST] = {S(784, 523, 300, W_TRI, 180), END},
    [SFX_PAINT] = {S(0, 0, 400, W_NOISE, 90), S(660, 990, 150, W_TRI, 180), END},
    [SFX_BEEP] = {S(1000, 1000, 50, W_SQ, 90), END},
    [SFX_THUD] = {S(120, 60, 70, W_TRI, 230), END},
};

typedef struct {
    const seg_t *seg;
    int si, n, len;
    uint32_t phase;
} fx_t;

/* ------------------------------------------------------------------ state */

typedef struct { char text[160]; } item_t;
typedef struct { uint8_t *buf; int n, max; } pcm8_t;

static QueueHandle_t s_q;
static SemaphoreHandle_t s_clause_done;
static TaskHandle_t s_mixer;
static pcm8_t s_pcm;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    /* voice */
    const uint8_t *vbuf;
    int vn;
    uint32_t vi, vfrac;
    volatile bool vactive;
    /* effects */
    fx_t fx[NFX];
    uint8_t req[8];
    int nreq;
    uint32_t lfsr;
    /* the car */
    uint32_t eng_ph, sub_ph, siren_ph;
    float eng_f, eng_v, siren_v, siren_t, skid_v, skid_lp;
} M = {.lfsr = 0xACE1u, .eng_f = 50};

static volatile bool s_abort, s_speaking;
static volatile int s_gain_q8 = 256;
static int16_t s_out[CHUNK * 2];
static int32_t s_mix[CHUNK];

/* ------------------------------------------------------------------ SAM */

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

static const char *next_clause(const char *p, char *dst, size_t n)
{
    while (*p == ' ') p++;
    if (!*p) return NULL;
    size_t i = 0, cut = 0;
    while (p[i] && i + 1 < n) {
        char c = p[i++];
        if (c == '.' || c == '!' || c == '?') { cut = i; break; }
        if (i >= 100) {
            size_t j = i;
            while (j > 40 && p[j - 1] != ',' && p[j - 1] != ' ') j--;
            cut = j > 40 ? j : i;
            break;
        }
    }
    if (!cut) cut = i;
    memcpy(dst, p, cut);
    dst[cut] = 0;
    return p + cut;
}

static void speak_task(void *arg)
{
    item_t it;
    char clause[128], clean[128];
    while (1) {
        xQueueReceive(s_q, &it, portMAX_DELAY);
        s_speaking = true;
        s_abort = false;
        const char *p = it.text;
        while (!s_abort && (p = next_clause(p, clause, sizeof(clause)))) {
            sanitize(clause, clean, sizeof(clean));
            s_pcm.n = 0;
            if (!sam_tts_say(clean, false, on_sample, &s_pcm) || s_pcm.n < 2 || s_abort) continue;
            xSemaphoreTake(s_clause_done, 0);
            portENTER_CRITICAL(&s_mux);
            M.vbuf = s_pcm.buf;
            M.vn = s_pcm.n;
            M.vi = M.vfrac = 0;
            M.vactive = true;
            portEXIT_CRITICAL(&s_mux);
            xTaskNotifyGive(s_mixer);
            xSemaphoreTake(s_clause_done, portMAX_DELAY);
            if (!s_abort) vTaskDelay(pdMS_TO_TICKS(90));   /* a breath between clauses */
        }
        s_speaking = uxQueueMessagesWaiting(s_q) > 0;
    }
}

/* ------------------------------------------------------------------ mixer */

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

/* The car's continuous sounds for one chunk. Targets glide from chunk to chunk (no clicks). */
static void IRAM_ATTR mix_car(const game_sound_t *g)
{
    float want_v = g->engine && !g->paused ? 0.10f + 0.08f * g->load + 0.05f * g->rpm : 0;
    if (M.vactive) want_v *= 0.45f;   /* duck under the voice */
    float want_f = 38 + 95 * g->rpm + 18 * g->load;
    float v0 = M.eng_v, f0 = M.eng_f;
    M.eng_v += (want_v - M.eng_v) * 0.35f;
    M.eng_f += (want_f - M.eng_f) * 0.30f;
    float s0 = M.siren_v, s1 = g->paused ? 0 : g->siren * 0.22f;
    M.siren_v += (s1 - M.siren_v) * 0.3f;
    float k0 = M.skid_v, k1 = g->paused ? 0 : g->skid * 0.20f;
    M.skid_v += (k1 - M.skid_v) * 0.5f;
    if (v0 < 0.002f && M.eng_v < 0.002f && s0 < 0.002f && M.siren_v < 0.002f && k0 < 0.002f && M.skid_v < 0.002f) return;
    for (int j = 0; j < CHUNK; j++) {
        float t = (float)j / CHUNK;
        int32_t acc = 0;
        float ev = v0 + (M.eng_v - v0) * t;
        if (ev > 0.001f) {
            float f = f0 + (M.eng_f - f0) * t;
            M.eng_ph += (uint32_t)(f * (4294967296.0f / SR));
            M.sub_ph += (uint32_t)(f * (2147483648.0f / SR));
            int32_t pulse = (M.eng_ph >> 30) == 0 ? 32767 : -10922;   /* 25% duty */
            int32_t sub = (M.sub_ph & 0x80000000u) ? 16000 : -16000;
            acc += (int32_t)((pulse + sub) * ev);
        }
        float sv = s0 + (M.siren_v - s0) * t;
        if (sv > 0.001f) {
            /* a wail: up over 0.45 s, down over 0.45 s, 640..1180 Hz */
            M.siren_t += 1.0f / SR;
            if (M.siren_t > 0.9f) M.siren_t -= 0.9f;
            float w = M.siren_t < 0.45f ? M.siren_t / 0.45f : (0.9f - M.siren_t) / 0.45f;
            M.siren_ph += (uint32_t)((640 + 540 * w) * (4294967296.0f / SR));
            uint32_t ph = M.siren_ph >> 16;
            int32_t tri = ph < 32768 ? (int32_t)ph * 2 - 32768 : 32767 - ((int32_t)ph - 32768) * 2;
            acc += (int32_t)(tri * sv);
        }
        float kv = k0 + (M.skid_v - k0) * t;
        if (kv > 0.001f) {
            float n = (float)((int32_t)(noise() & 0xFFFF) - 32768);
            M.skid_lp += (n - M.skid_lp) * 0.45f;   /* takes the hiss off: a tyre squeal-ish rush */
            acc += (int32_t)((n - M.skid_lp) * kv);
        }
        s_mix[j] += acc;
    }
}

static bool sources_active(const game_sound_t *g)
{
    if (M.vactive || M.nreq) return true;
    if (!g->paused && (g->engine || g->siren > 0.01f || g->skid > 0.01f)) return true;
    if (M.eng_v > 0.002f || M.siren_v > 0.002f || M.skid_v > 0.002f) return true;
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
            s_mix[j] += (((a << 8) + (((b - a) * (int32_t)frac) >> 8)) * 205) >> 8;
            frac += STEP_FRAC;
            i += 1 + (frac >> 16);
            frac &= 0xFFFF;
        }
        M.vi = i, M.vfrac = frac;
        if (j < CHUNK || s_abort) {
            M.vactive = false;
            xSemaphoreGive(s_clause_done);
        }
    }
    mix_car(g);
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
            M.eng_v = M.siren_v = M.skid_v = 0;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
            continue;
        }
        take_requests();
        mix_chunk(&g);
        esp_codec_dev_write(spk, s_out, sizeof(s_out));   /* blocks while the DMA queue is full */
    }
}

/* ------------------------------------------------------------------ API */

esp_err_t audio_init(void)
{
    if (!sam_tts_init()) return ESP_ERR_NO_MEM;
    /* the fixer: a little lower and quicker than SAM's default */
    sam_voice_t v = {.speed = 66, .pitch = 72, .throat = 118, .mouth = 150};
    sam_tts_set_voice(&v);
    s_pcm = (pcm8_t){heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    s_q = xQueueCreate(4, sizeof(item_t));
    s_clause_done = xSemaphoreCreateBinary();
    if (!s_pcm.buf || !s_q || !s_clause_done) return ESP_ERR_NO_MEM;
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    xTaskCreatePinnedToCore(speak_task, "speak", 5120, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "mixer up: engine, siren, skid, %d effects, SAM voice", SFX_COUNT);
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
