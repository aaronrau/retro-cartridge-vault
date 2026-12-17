// HAMSTER SKIES — Classic Asteroids Heartbeat Thump, Bird Squawks, Seed Blasters & 8-Bit Sky Theme!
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
#define NFX   5

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_SEED]      = {S(1380, 460, 48, W_SQ, 110), END},
    [SFX_POOF_BIG]  = {S(0, 0, 60, W_NOISE, 185), S(620, 290, 70, W_TRI, 155), END},
    [SFX_POOF_SM]   = {S(920, 1480, 35, W_SQ, 105), S(0, 0, 35, W_NOISE, 130), END},
    [SFX_DASH]      = {S(340, 1280, 110, W_TRI, 175), S(0, 0, 75, W_NOISE, 110), END},
    [SFX_SHIELD]    = {S(320, 780, 75, W_TRI, 180), S(780, 440, 65, W_TRI, 155), END},
    [SFX_HIT]       = {S(0, 0, 95, W_NOISE, 220), S(260, 72, 180, W_TRI, 200), END},
    [SFX_POWERUP]   = {S(523, 523, 50, W_SQ, 125), S(659, 659, 50, W_SQ, 125),
                       S(784, 784, 50, W_SQ, 130), S(1047, 1319, 130, W_TRI, 185), END},
    [SFX_OWL_SIREN] = {S(620, 880, 105, W_TRI, 145), S(880, 620, 105, W_TRI, 145), END},
    [SFX_OWL_DOWN]  = {S(0, 0, 120, W_NOISE, 225), S(523, 1047, 140, W_SQ, 145), S(1047, 1568, 180, W_TRI, 195), END},
    [SFX_WAVE]      = {S(587, 587, 60, W_SQ, 125), S(784, 784, 60, W_SQ, 130),
                       S(988, 988, 65, W_SQ, 135), S(1175, 1568, 170, W_TRI, 195), END},
    [SFX_REVIVE]    = {S(440, 880, 90, W_TRI, 170), S(880, 1319, 140, W_TRI, 185), END},
    [SFX_LINK]      = {S(659, 659, 55, W_SQ, 125), S(988, 1319, 120, W_TRI, 175), END},
    [SFX_GAMEOVER]  = {S(440, 349, 130, W_SQ, 130), S(349, 262, 150, W_SQ, 125), S(262, 110, 260, W_TRI, 175), END},
    [SFX_TAP]       = {S(1047, 1319, 24, W_SQ, 90), END},
};

/* Cheerful upbeat 8-bit sky-adventure theme for Title & Lobby */
static const uint16_t SKY_MEL[32] = {
    587, 659, 784,   0,  880, 784, 659, 587,  659,   0, 784, 988,  880,   0,   0,   0,
    988, 880, 784, 659,  784,   0, 587,   0,  659, 784, 880, 784,  587,   0,   0,   0,
};
static const uint16_t SKY_BAS[32] = {
    147, 147, 220, 147,  147, 147, 220, 147,  165, 165, 247, 165,  196, 196, 294, 196,
    196, 196, 294, 196,  147, 147, 220, 147,  165, 165, 220, 220,  147, 220, 147,   0,
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; } fx_t;

static TaskHandle_t s_mixer;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    fx_t     fx[NFX];
    uint8_t  req[8];
    int      nreq;
    uint32_t lfsr;
    double   bgm_acc;
    double   thump_acc;
    int      thump_tog;
    float    thump_env;
    uint32_t lead_ph, bass_ph, thump_ph, owl_ph;
} M = {.lfsr = 0x4853u};

static volatile int s_gain_q8 = 230;
static volatile int s_mode = 2;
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
        if (f->si >= 5 || f->seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = f->seg[f->si].ms * (SR / 1000);
    }
    if (!f->seg) return 0;
    const seg_t *s = &f->seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;
    int32_t env = 256;
    if (n < 18) env = n * 14;
    int rel = f->len / 3;
    if (n > f->len - rel) env = env * (f->len - n) / (rel ? rel : 1);
    int32_t v;
    if (s->wave == W_NOISE) {
        v = ((int32_t)(noise() & 0xFF) - 128) << 8;
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / SR);
        v = (s->wave == W_SQ) ? ((f->phase & 0x80000000u) ? 32767 : -32767) : tri_wave(f->phase);
    }
    return ((v * (int32_t)s->vol >> 8) * env >> 8) >> (s->wave == W_SQ ? 2 : 1);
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

static void IRAM_ATTR mix_bgm(const game_sound_t *g)
{
    if (s_mode < 2 || g->paused || g->gameover) return;
    const float inv_sr = 4294967296.0f / (float)SR;

    if (g->title || g->lobby) {
        double rate = 6.8 / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            M.bgm_acc += rate;
            int step = ((int)M.bgm_acc) & 31;
            float frac = (float)(M.bgm_acc - floor(M.bgm_acc));
            uint16_t lf = SKY_MEL[step], bf = SKY_BAS[step];
            int32_t acc = 0;
            if (lf > 0 && frac < 0.78f) {
                M.lead_ph += (uint32_t)((float)lf * inv_sr);
                acc += ((M.lead_ph >> 30) == 0 ? 1300 : -430);
            }
            if (bf > 0) {
                M.bass_ph += (uint32_t)((float)bf * inv_sr);
                acc += tri_wave(M.bass_ph) >> 5;
            }
            s_mix[j] += acc;
        }
    } else if (g->playing) {
        /* Classic Asteroids heartbeat BA-DUM pulse speeding up as the flock shrinks! */
        float hz = 1.6f + (g->enemies_left < 10 ? (10 - g->enemies_left) * 0.28f : 0.0f);
        double rate = (double)hz / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            double prev = floor(M.thump_acc);
            M.thump_acc += rate;
            if (floor(M.thump_acc) > prev) {
                M.thump_tog ^= 1;
                M.thump_env = 1.0f;
            }
            int32_t acc = 0;
            if (M.thump_env > 0.005f) {
                float freq = M.thump_tog ? 82.0f : 65.0f;
                M.thump_ph += (uint32_t)(freq * inv_sr);
                acc += (int32_t)((tri_wave(M.thump_ph) >> 4) * M.thump_env * 1.15f);
                M.thump_env *= 0.9978f;
            }
            if (g->owl_active) {
                /* Subtle classic UFO Owl warble while Golden Owl is on screen */
                float wfreq = 540.0f + 120.0f * sinf((float)M.thump_acc * 18.0f);
                M.owl_ph += (uint32_t)(wfreq * inv_sr);
                acc += (tri_wave(M.owl_ph) >> 6);
            }
            s_mix[j] += acc;
        }
    }
}

static bool sources_active(const game_sound_t *g)
{
    if (M.nreq) return true;
    if (s_mode >= 2 && !g->paused && !g->gameover && (g->title || g->lobby || g->playing)) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void IRAM_ATTR mix_chunk(const game_sound_t *g)
{
    memset(s_mix, 0, sizeof(s_mix));
    mix_bgm(g);
    for (int i = 0; i < NFX; i++) {
        if (!M.fx[i].seg) continue;
        for (int j = 0; j < CHUNK; j++) s_mix[j] += fx_sample(&M.fx[i]);
    }
    int gain = s_gain_q8;
    for (int j = 0; j < CHUNK; j++) {
        int32_t v = (s_mix[j] * gain) >> 8;
        if (v > 32767) v = 32767;
        else if (v < -32768) v = -32768;
        s_out[2 * j] = s_out[2 * j + 1] = (int16_t)v;
    }
}

static void mixer_task(void *arg)
{
    esp_codec_dev_handle_t spk = board_speaker();
    while (1) {
        take_requests();
        game_sound_t g;
        game_sound_state(&g);
        if (s_gain_q8 == 0 || !sources_active(&g)) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(30));
            continue;
        }
        mix_chunk(&g);
        esp_codec_dev_write(spk, s_out, sizeof(s_out));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(mixer_task, "audio", 3584, NULL, 6, &s_mixer, 0);
    ESP_LOGI(TAG, "Hamster Skies retro synth initialized at %d Hz", SR);
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    if (s < 0 || s >= SFX_COUNT) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < 8) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode)
{
    s_mode = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
    s_gain_q8 = (s_mode == 0) ? 0 : 230;
    if (s_mixer) xTaskNotifyGive(s_mixer);
}
