// The audio mixer. One task writes 20 ms chunks of 16 kHz to the speaker and mixes:
//   - the music and the sound effects (music.c: four chiptune voices and four effect voices; the
//     song comes from game_sound() once per chunk, effects from plat_sfx());
//   - the narrator: SAM renders a clause at a time into 8-bit 22050 Hz PCM in the speak task; the
//     mixer resamples it, and the music ducks under it.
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
#include "music.h"
#include "sam_tts.h"

static const char *TAG = "audio";

#define SR              AUDIO_SAMPLE_RATE
#define MAX_SAM_SAMPLES (SAM_SAMPLE_RATE * 9)   /* SAM caps one call at ~10 s */
#define CHUNK           320                     /* 20 ms */
#define STEP_FRAC       ((uint32_t)((((uint64_t)(SAM_SAMPLE_RATE - SR)) << 16) / SR))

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
    /* effects asked for since the last chunk */
    uint8_t req[8];
    int nreq;
} M;
static music_t s_music;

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

static void take_requests(void)
{
    portENTER_CRITICAL(&s_mux);
    for (int r = 0; r < M.nreq; r++) music_sfx(&s_music, M.req[r]);
    M.nreq = 0;
    portEXIT_CRITICAL(&s_mux);
}

static bool sources_active(const game_sound_t *g)
{
    if (M.vactive || M.nreq) return true;
    if (!g->paused && g->song != SONG_NONE) return true;
    return music_active(&s_music);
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
    music_duck(&s_music, M.vactive ? 104 : 256);
    music_play(&s_music, g->paused ? SONG_NONE : g->song);
    music_render(&s_music, s_mix, CHUNK);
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
    /* the narrator: slow and a little low, an old storyteller */
    sam_voice_t v = {.speed = 78, .pitch = 70, .throat = 120, .mouth = 140};
    sam_tts_set_voice(&v);
    s_pcm = (pcm8_t){heap_caps_malloc(MAX_SAM_SAMPLES, MALLOC_CAP_SPIRAM), 0, MAX_SAM_SAMPLES};
    s_q = xQueueCreate(4, sizeof(item_t));
    s_clause_done = xSemaphoreCreateBinary();
    if (!s_pcm.buf || !s_q || !s_clause_done) return ESP_ERR_NO_MEM;
    music_init(&s_music, SR);
    xTaskCreatePinnedToCore(mixer_task, "mixer", 3072, NULL, 6, &s_mixer, 0);
    xTaskCreatePinnedToCore(speak_task, "speak", 5120, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "mixer up: %d songs, %d effects, SAM voice", SONG_COUNT - 1, SFX_COUNT);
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
    if (s >= SFX_COUNT) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < (int)sizeof(M.req)) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode) { s_gain_q8 = mode >= 2 ? 256 : mode == 1 ? 80 : 0; }
