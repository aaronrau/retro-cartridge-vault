// The audio mixer (see audio.h). Speech: SAM renders a clause into 8-bit 22050 Hz PCM in the
// speak task; the mixer resamples it to 16 kHz chunk by chunk and tracks the mouth envelope.
// Effects: a tiny synthesiser (square, triangle, noise; pitch glides) from a table of segments.
#include "audio.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "audio";

#define MAX_SAM_SAMPLES (SAM_SAMPLE_RATE * 9)   /* SAM caps one call at ~10 s */
#define CHUNK           320                     /* 20 ms at 16 kHz */
#define MOUTH_LAG       3                       /* chunks queued in I2S DMA before they are heard */
#define ENV_RING        8
#define STEP_FRAC       ((uint32_t)((((uint64_t)(SAM_SAMPLE_RATE - AUDIO_SAMPLE_RATE)) << 16) / AUDIO_SAMPLE_RATE))
#define NFX             4                       /* effects at once */

/* ------------------------------------------------------------------ effects table */

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}
static const seg_t FX[SFX_COUNT][5] = {
    [SFX_BOOP] = {S(600, 950, 70, W_TRI, 200), END},
    [SFX_SQUEAK] = {S(1500, 2300, 60, W_SQ, 110), S(2300, 1600, 70, W_SQ, 110), END},
    [SFX_BITE] = {S(0, 0, 30, W_NOISE, 160), S(320, 140, 50, W_SQ, 150), END},
    [SFX_CRUNCH] = {S(0, 0, 30, W_NOISE, 200), S(0, 0, 25, W_REST, 0), S(0, 0, 35, W_NOISE, 170), S(0, 0, 40, W_NOISE, 120), END},
    [SFX_GULP] = {S(420, 140, 130, W_TRI, 230), END},
    [SFX_BURP] = {S(120, 80, 280, W_SQ, 150), END},
    [SFX_BIG_BURP] = {S(95, 60, 650, W_SQ, 170), END},
    [SFX_PLOP] = {S(750, 180, 100, W_TRI, 230), END},
    [SFX_WHISTLE] = {S(1400, 500, 550, W_TRI, 150), END},
    [SFX_SPLASH] = {S(0, 0, 260, W_NOISE, 150), END},
    [SFX_SPLAT] = {S(0, 0, 50, W_NOISE, 200), S(220, 80, 90, W_SQ, 140), END},
    [SFX_POP] = {S(900, 300, 35, W_SQ, 170), S(0, 0, 20, W_NOISE, 120), END},
    [SFX_HIC] = {S(500, 950, 60, W_SQ, 130), END},
    [SFX_DING] = {S(1320, 1320, 320, W_TRI, 180), END},
    [SFX_RASPBERRY] = {S(70, 64, 450, W_SQ, 170), S(0, 0, 60, W_NOISE, 100), END},
    [SFX_ZOOM] = {S(300, 1300, 420, W_SQ, 110), END},
    [SFX_KNOCK] = {S(0, 0, 25, W_NOISE, 220), S(0, 0, 110, W_REST, 0), S(0, 0, 25, W_NOISE, 220), END},
    [SFX_CRACK] = {S(0, 0, 55, W_NOISE, 210), END},
    [SFX_HATCH] = {S(0, 0, 60, W_NOISE, 200), S(500, 1000, 140, W_TRI, 200), S(1000, 1500, 110, W_TRI, 200), END},
    [SFX_FIZZ] = {S(0, 0, 600, W_NOISE, 70), END},
    [SFX_TICK] = {S(2000, 2000, 15, W_SQ, 90), END},
    [SFX_GOOD] = {S(660, 660, 80, W_TRI, 200), S(990, 990, 130, W_TRI, 200), END},
    [SFX_BAD] = {S(220, 150, 260, W_SQ, 130), END},
    [SFX_WHOOSH] = {S(0, 0, 220, W_NOISE, 110), END},
    [SFX_THUD] = {S(130, 60, 90, W_TRI, 255), END},
    [SFX_SLURP] = {S(300, 850, 220, W_TRI, 180), END},
    [SFX_YAWN] = {S(420, 260, 500, W_TRI, 160), S(260, 300, 300, W_TRI, 120), END},
    [SFX_PUMP] = {S(0, 0, 40, W_NOISE, 120), S(300, 520, 70, W_TRI, 170), END},
    [SFX_BLIP] = {S(1000, 1000, 30, W_SQ, 90), END},
    [SFX_TADA] = {S(523, 523, 100, W_TRI, 200), S(659, 659, 100, W_TRI, 200), S(784, 784, 260, W_TRI, 220), END},
    [SFX_SNIFF] = {S(0, 0, 60, W_NOISE, 110), S(0, 0, 60, W_REST, 0), S(0, 0, 70, W_NOISE, 120), END},
    [SFX_SNEEZE] = {S(500, 900, 260, W_TRI, 130), S(0, 0, 60, W_REST, 0), S(0, 0, 160, W_NOISE, 220), END},
    [SFX_PURR] = {S(70, 90, 180, W_SQ, 90), S(90, 70, 180, W_SQ, 90), S(70, 90, 180, W_SQ, 90), END},
    [SFX_TUNE] = {S(523, 523, 140, W_TRI, 190), S(659, 659, 140, W_TRI, 190), S(587, 587, 140, W_TRI, 190),
                  S(784, 784, 300, W_TRI, 200), END},
    [SFX_SAUCER] = {S(700, 1100, 220, W_TRI, 120), S(1100, 700, 220, W_TRI, 120), S(700, 1100, 220, W_TRI, 120), END},
    [SFX_BOING] = {S(180, 700, 90, W_SQ, 160), S(700, 300, 120, W_TRI, 150), END},
    [SFX_CORK] = {S(0, 0, 20, W_NOISE, 200), S(1300, 500, 60, W_SQ, 150), END},
    [SFX_QUACK] = {S(620, 440, 75, W_SQ, 140), S(440, 680, 85, W_SQ, 140), END},
    [SFX_SPOOK] = {S(520, 760, 180, W_TRI, 140), S(760, 420, 240, W_TRI, 140), S(420, 640, 180, W_TRI, 110), END},
    [SFX_MAGIC] = {S(587, 587, 65, W_TRI, 180), S(784, 784, 65, W_TRI, 190), S(1047, 1047, 80, W_TRI, 200),
                   S(1319, 1319, 180, W_TRI, 210), END},
    [SFX_DRUM] = {S(190, 75, 80, W_TRI, 240), S(0, 0, 25, W_NOISE, 130), END},
};

typedef struct {
    const seg_t *seg;
    int si, n, len;        /* segment index, sample in segment, segment length */
    uint32_t phase;
} fx_t;

/* ------------------------------------------------------------------ state */

typedef struct { char text[200]; voice_t v; } item_t;
typedef struct { uint8_t *buf; int n, max; } pcm8_t;

static QueueHandle_t s_q;
static SemaphoreHandle_t s_sam_lock, s_clause_done;
static TaskHandle_t s_mixer;
static sam_voice_t s_base;
static pcm8_t s_pcm;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static struct {
    /* voice slot: owned by the mixer while active */
    const uint8_t *vbuf;
    int vn;
    uint32_t vi, vfrac;
    int32_t vlast;
    int vgain_q8;
    volatile bool vactive;
    int vtail;             /* chunks of mouth lag left after the voice ends */
    float env[ENV_RING], bright[ENV_RING];
    int vchunk;
    /* parrot */
    const int16_t *ppcm;
    int pn, pi, pgain_q8;
    /* effects */
    fx_t fx[NFX];
    uint32_t lfsr;
    /* requests from other tasks, taken by the mixer at the start of each chunk */
    uint8_t req[8];
    int nreq;
    const int16_t *req_pcm;
    int req_pn, req_gain;
    bool req_parrot;
} M = {.lfsr = 0xACE1u};

static volatile bool s_abort, s_speaking, s_listening;
static volatile float s_mouth, s_viseme;
static volatile int s_gain_q8 = 256;
static volatile int64_t s_request_us;
static int16_t s_out[CHUNK * 2];
static int32_t s_mix[CHUNK];
static struct { int chunks, peak; int64_t sq; } s_burst;   /* level of the sound since the mixer woke */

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

static uint8_t clamp8(int v) { return (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v); }

/* The character's voices are SAM's four knobs moved from the dialog's base voice. */
static sam_voice_t voice_for(voice_t v)
{
    sam_voice_t s = s_base;
    switch (v) {
    case VOICE_BABY: s.pitch = clamp8(s.pitch - 18); s.speed = clamp8(s.speed - 8); s.mouth = clamp8(s.mouth + 10); break;
    case VOICE_SLOW: s.speed = clamp8(s.speed + 35); s.pitch = clamp8(s.pitch + 6); break;
    case VOICE_FAST: s.speed = clamp8(s.speed - 24); s.pitch = clamp8(s.pitch - 6); break;
    case VOICE_LOW: s.pitch = clamp8(s.pitch + 24); break;
    case VOICE_HIGH: s.pitch = clamp8(s.pitch - 16); break;
    case VOICE_WARBLE: s.pitch = clamp8(s.pitch - 12 + (int)(esp_timer_get_time() % 25)); break;
    case VOICE_CREAKY: s.speed = clamp8(s.speed + 18); s.pitch = clamp8(s.pitch + 14); s.throat = clamp8(s.throat + 30); break;
    default: break;
    }
    return s;
}

static int64_t sam_render(const char *text, const sam_voice_t *v, pcm8_t *p)
{
    char clean[200];
    sanitize(text, clean, sizeof(clean));
    p->n = 0;
    xSemaphoreTake(s_sam_lock, portMAX_DELAY);
    sam_tts_set_voice(v);
    int64_t t0 = esp_timer_get_time();
    bool ok = sam_tts_say(clean, false, on_sample, p);
    int64_t dt = esp_timer_get_time() - t0;
    xSemaphoreGive(s_sam_lock);
    if (!ok || p->n < 2) {
        ESP_LOGW(TAG, "SAM could not say \"%s\"", clean);
        return -1;
    }
    return dt;
}

int audio_render_mono16k(const char *text, int16_t *out, int max)
{
    pcm8_t p = {heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    if (!p.buf) return 0;
    int n = 0;
    if (sam_render(text, &s_base, &p) >= 0) {
        uint32_t i = 0, frac = 0;
        for (; n < max && i + 1 < (uint32_t)p.n; n++) {
            int32_t a = (int32_t)p.buf[i] - 128, b = (int32_t)p.buf[i + 1] - 128;
            out[n] = (int16_t)((((a << 8) + (((b - a) * (int32_t)frac) >> 8)) * 205) >> 8);
            frac += STEP_FRAC;
            i += 1 + (frac >> 16);
            frac &= 0xFFFF;
        }
    }
    free(p.buf);
    return n;
}

/* One clause at a time: render, hand to the mixer, wait for it to finish. */
static void speak_task(void *arg)
{
    item_t it;
    char clause[160];
    while (1) {
        xQueueReceive(s_q, &it, portMAX_DELAY);
        s_speaking = true;
        s_abort = false;
        const char *p = it.text;
        sam_voice_t sv = voice_for(it.v);
        while (!s_abort && (p = next_clause(p, clause, sizeof(clause)))) {
            int64_t us = sam_render(clause, &sv, &s_pcm);
            if (us < 0 || s_abort) continue;
            ESP_LOGI(TAG, "say \"%s\": %d ms audio, SAM %lld us", clause, s_pcm.n * 1000 / SAM_SAMPLE_RATE, us);
            if (s_request_us) {
                ESP_LOGI(TAG, "latency: release -> first audio queued %lld ms", (esp_timer_get_time() - s_request_us) / 1000);
                s_request_us = 0;
            }
            xSemaphoreTake(s_clause_done, 0);
            portENTER_CRITICAL(&s_mux);
            M.vbuf = s_pcm.buf;
            M.vn = s_pcm.n;
            M.vi = M.vfrac = 0;
            M.vlast = 0;
            M.vgain_q8 = it.v == VOICE_QUIET ? 120 : 205;
            M.vchunk = 0;
            M.vactive = true;
            portEXIT_CRITICAL(&s_mux);
            xTaskNotifyGive(s_mixer);
            xSemaphoreTake(s_clause_done, portMAX_DELAY);
            if (!s_abort) vTaskDelay(pdMS_TO_TICKS(110));   /* a breath between clauses */
        }
        s_speaking = uxQueueMessagesWaiting(s_q) > 0;
    }
}

/* ------------------------------------------------------------------ mixer */

static inline int32_t fx_sample(fx_t *f)
{
    while (f->seg && f->n >= f->len) {   /* next segment */
        f->si++;
        f->n = 0;
        if (f->si >= 5 || f->seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = f->seg[f->si].ms * (AUDIO_SAMPLE_RATE / 1000);
    }
    if (!f->seg) return 0;
    const seg_t *s = &f->seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;
    /* envelope: 2 ms attack, linear release over the last third */
    int32_t env = 256;
    if (n < 32) env = n * 8;
    int rel = f->len / 3;
    if (n > f->len - rel) env = env * (f->len - n) / (rel ? rel : 1);
    int32_t v;
    if (s->wave == W_NOISE) {
        M.lfsr = (M.lfsr >> 1) ^ (-(M.lfsr & 1u) & 0xB400u);
        v = ((int32_t)(M.lfsr & 0xFF) - 128) << 8;
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / AUDIO_SAMPLE_RATE);
        if (s->wave == W_SQ) {
            v = (f->phase & 0x80000000u) ? 32767 : -32767;
        } else {   /* triangle */
            uint32_t ph = f->phase >> 16;
            v = ph < 32768 ? (int32_t)ph * 2 - 32768 : 32767 - ((int32_t)ph - 32768) * 2;
        }
    }
    /* squares about -12 dB under full scale, the softer waves -6 dB: all near the voice's loudness */
    return (v * (int32_t)s->vol >> 8) * env >> 8 >> (s->wave == W_SQ ? 2 : 1);
}

static void take_requests(void)
{
    portENTER_CRITICAL(&s_mux);
    if (s_listening) M.nreq = 0;   /* effects while the mic listens are dropped */
    for (int r = 0; r < M.nreq; r++) {
        int s = M.req[r], k = 0;
        for (int i = 0; i < NFX; i++) {
            if (!M.fx[i].seg) { k = i; break; }
            if (M.fx[i].si > M.fx[k].si) k = i;   /* all busy: replace the one furthest along */
        }
        M.fx[k] = (fx_t){.seg = FX[s], .si = 0, .n = 0, .len = FX[s][0].ms * (AUDIO_SAMPLE_RATE / 1000)};
    }
    M.nreq = 0;
    if (M.req_parrot) {
        M.ppcm = M.req_pcm;
        M.pn = M.req_pn;
        M.pgain_q8 = M.req_gain;
        M.pi = 0;
        M.req_parrot = false;
    }
    portEXIT_CRITICAL(&s_mux);
}

static bool sources_active(void)
{
    if (M.vactive || M.vtail > 0 || M.pi < M.pn || M.nreq || M.req_parrot) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void IRAM_ATTR mix_chunk(void)
{
    memset(s_mix, 0, sizeof(s_mix));
    /* voice: 8-bit 22050 Hz -> 16 kHz, linear interpolation in Q16 */
    if (M.vactive) {
        uint32_t i = M.vi, frac = M.vfrac;
        int32_t last = M.vlast;
        int64_t acc = 0;
        int j = 0, zc = 0;
        for (; j < CHUNK && i + 1 < (uint32_t)M.vn && !s_abort; j++) {
            int32_t a = (int32_t)M.vbuf[i] - 128, b = (int32_t)M.vbuf[i + 1] - 128;
            int32_t v = (((a << 8) + (((b - a) * (int32_t)frac) >> 8)) * M.vgain_q8) >> 8;
            s_mix[j] += v;
            acc += v * v;
            zc += (v ^ last) < 0;
            last = v;
            frac += STEP_FRAC;
            i += 1 + (frac >> 16);
            frac &= 0xFFFF;
        }
        M.vi = i;
        M.vfrac = frac;
        M.vlast = last;
        int c = M.vchunk++;
        M.env[c % ENV_RING] = j ? fminf(1.0f, sqrtf((float)acc / j) / 7000.0f) : 0;
        M.bright[c % ENV_RING] = j ? fminf(1.0f, fmaxf(0.0f, ((float)zc / j - 0.06f) / 0.22f)) : 0;
        if (j < CHUNK || s_abort) {   /* clause finished */
            M.vactive = false;
            M.vtail = MOUTH_LAG;
            xSemaphoreGive(s_clause_done);
        }
    }
    /* the mouth follows what is being heard, MOUTH_LAG chunks behind what is queued */
    if (M.vactive || M.vtail > 0) {
        int e = M.vchunk - 1 - MOUTH_LAG + (M.vactive ? 0 : MOUTH_LAG - M.vtail);
        if (!M.vactive) M.vtail--;
        if (e >= 0 && e < M.vchunk) {
            s_mouth = M.env[e % ENV_RING];
            s_viseme = M.bright[e % ENV_RING];
        } else {
            s_mouth = 0;
        }
        if (!M.vactive && M.vtail <= 0) s_mouth = 0;
    }
    /* parrot: every second sample, so it comes back twice as fast and an octave up */
    for (int j = 0; j < CHUNK && M.pi < M.pn; j++, M.pi += 2) s_mix[j] += M.ppcm[M.pi] * M.pgain_q8 >> 8;
    /* effects */
    for (int k = 0; k < NFX; k++) {
        fx_t *f = &M.fx[k];
        if (!f->seg) continue;
        for (int j = 0; j < CHUNK && f->seg; j++) s_mix[j] += fx_sample(f);
    }
    int g = s_listening ? 0 : s_gain_q8;
    for (int j = 0; j < CHUNK; j++) {
        int32_t v = s_mix[j] * g >> 8;
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        s_out[2 * j] = s_out[2 * j + 1] = (int16_t)v;
        int a = v < 0 ? -v : v;
        if (a > s_burst.peak) s_burst.peak = a;
        s_burst.sq += v * v;
    }
    s_burst.chunks++;
}

static void mixer_task(void *arg)
{
    esp_codec_dev_handle_t spk = board_speaker();
    while (1) {
        if (!sources_active()) {
            if (s_burst.chunks && s_burst.peak) {
                ESP_LOGI(TAG, "played %d ms: peak %.1f dBFS, rms %.1f dBFS", s_burst.chunks * 20,
                         20 * log10f(s_burst.peak / 32768.0f + 1e-9f),
                         10 * log10f((float)s_burst.sq / (s_burst.chunks * CHUNK) / (32768.0f * 32768.0f) + 1e-12f));
            }
            memset(&s_burst, 0, sizeof(s_burst));
            s_mouth = 0;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
            continue;
        }
        take_requests();
        mix_chunk();
        esp_codec_dev_write(spk, s_out, sizeof(s_out));   /* blocks while the DMA queue is full */
    }
}

/* ------------------------------------------------------------------ API */

esp_err_t audio_init(const sam_voice_t *base)
{
    if (!sam_tts_init()) return ESP_ERR_NO_MEM;
    s_base = *base;
    sam_tts_set_voice(base);
    s_pcm = (pcm8_t){heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    s_q = xQueueCreate(4, sizeof(item_t));
    s_sam_lock = xSemaphoreCreateMutex();
    s_clause_done = xSemaphoreCreateBinary();
    if (!s_pcm.buf || !s_q || !s_sam_lock || !s_clause_done) return ESP_ERR_NO_MEM;
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    xTaskCreatePinnedToCore(speak_task, "speak", 5120, NULL, 4, NULL, 0);
    return ESP_OK;
}

bool audio_say(const char *text, voice_t v)
{
    item_t it;
    strlcpy(it.text, text, sizeof(it.text));
    it.v = v;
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
bool audio_busy(void) { return audio_talking() || sources_active(); }
float audio_mouth(void) { return s_mouth; }
float audio_viseme(void) { return s_viseme; }

void audio_sfx(sfx_t s)
{
    if (s >= SFX_COUNT || !FX[s][0].ms) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < (int)sizeof(M.req)) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_parrot(const int16_t *pcm, int n)
{
    /* the mic's speech is far quieter than SAM: bring its peak to about -4 dBFS (at most 12x) */
    int peak = 1;
    for (int i = 0; i < n; i++) {
        int a = pcm[i] < 0 ? -pcm[i] : pcm[i];
        if (a > peak) peak = a;
    }
    int gain = 20000 * 256 / peak;
    gain = gain < 256 ? 256 : gain > 12 * 256 ? 12 * 256 : gain;
    if (n <= 0) {   /* stop */
        portENTER_CRITICAL(&s_mux);
        M.pn = M.pi = 0;
        M.req_parrot = false;
        portEXIT_CRITICAL(&s_mux);
        return;
    }
    portENTER_CRITICAL(&s_mux);
    M.req_gain = gain;
    M.req_pcm = pcm;
    M.req_pn = n;
    M.req_parrot = true;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_listening(bool on)
{
    s_listening = on;
    if (on) {
        audio_hush();
        s_request_us = 0;   /* a decision that got no spoken reply: nothing to time */
    }
}

void audio_set_mode(int mode) { s_gain_q8 = mode >= 2 ? 256 : mode == 1 ? 80 : 0; }
void audio_mark_request(int64_t t_us) { s_request_us = t_us; }
