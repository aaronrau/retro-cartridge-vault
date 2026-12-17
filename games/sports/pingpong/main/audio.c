// RETRO PING PONG — Classic 1972 Arcade Ping/Pong Acoustics, Power Smash Boom & 8-Bit Retro Synth BGM!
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

/* Iconic crisp retro arcade Ping Pong sound effects */
static const seg_t FX[SFX_COUNT][5] = {
    [SFX_PING]    = {S(587, 587, 44, W_SQ, 145), END},
    [SFX_PONG]    = {S(440, 440, 44, W_SQ, 140), END},
    [SFX_WALL]    = {S(294, 294, 28, W_SQ, 110), END},
    [SFX_SPIN]    = {S(659, 988, 52, W_SQ, 130), S(988, 1319, 36, W_TRI, 120), END},
    [SFX_SMASH]   = {S(0, 0, 55, W_NOISE, 220), S(880, 196, 130, W_SQ, 175), S(220, 72, 110, W_TRI, 190), END},
    [SFX_SCORE]   = {S(523, 523, 55, W_SQ, 130), S(659, 659, 55, W_SQ, 135), S(1047, 1047, 140, W_TRI, 185), END},
    [SFX_LOSE_PT] = {S(392, 330, 75, W_SQ, 130), S(262, 175, 145, W_TRI, 165), END},
    [SFX_SERVE]   = {S(784, 1047, 45, W_TRI, 130), END},
    [SFX_WIN]     = {S(523, 523, 70, W_SQ, 140), S(659, 659, 70, W_SQ, 140),
                     S(784, 784, 70, W_SQ, 145), S(1047, 1047, 220, W_TRI, 200), END},
    [SFX_LOSE]    = {S(392, 392, 95, W_SQ, 135), S(349, 349, 95, W_SQ, 130),
                     S(330, 330, 95, W_SQ, 125), S(262, 196, 240, W_TRI, 170), END},
    [SFX_LINK]    = {S(659, 659, 55, W_SQ, 130), S(988, 988, 55, W_SQ, 135), S(1319, 1319, 140, W_TRI, 180), END},
    [SFX_TAP]     = {S(988, 1245, 24, W_SQ, 90), END},
};

/* Upbeat 32-step retro 8-bit arcade cabinet title & rally pulse melody (C major / A minor chiptune!) */
static const uint16_t TITLE_MEL[32] = {
    523,   0, 659,   0,  784,   0, 659, 523,  587,   0, 659, 784,  880,   0, 784,   0,
    659,   0, 784,   0, 1047,   0, 880, 784,  659, 587, 523, 587,  659,   0, 523,   0,
};
static const uint16_t TITLE_BASS[32] = {
    131, 131, 196, 131,  131, 131, 196, 131,  147, 147, 220, 147,  175, 175, 262, 175,
    131, 131, 196, 131,  165, 165, 247, 165,  147, 147, 196, 196,  131, 196, 131,   0,
};
static const uint16_t RALLY_BASS[16] = {
    131, 0, 196, 0,  147, 0, 196, 0,  165, 0, 196, 0,  175, 0, 196, 165,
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
    uint32_t lead_ph, bass_ph;
} M = {.lfsr = 0x7096u};

static volatile int s_gain_q8 = 230;
static volatile int s_mode = 2; /* 0=MUTE, 1=SFX ONLY, 2=FULL */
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
        double rate = (g->lobby ? 7.2 : 6.4) / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            M.bgm_acc += rate;
            int step = ((int)M.bgm_acc) & 31;
            float frac = (float)(M.bgm_acc - floor(M.bgm_acc));
            uint16_t lf = TITLE_MEL[step];
            uint16_t bf = TITLE_BASS[step];
            int32_t acc = 0;
            if (lf > 0 && frac < 0.78f) {
                M.lead_ph += (uint32_t)((float)lf * inv_sr);
                acc += ((M.lead_ph >> 30) == 0 ? 1350 : -450);
            }
            if (bf > 0) {
                M.bass_ph += (uint32_t)((float)bf * inv_sr);
                acc += tri_wave(M.bass_ph) >> 5;
            }
            s_mix[j] += acc;
        }
    } else if (g->playing && (g->rally >= 2 || g->match_point)) {
        /* Subtle retro arcade pulse bass that builds excitement during rallies & match point! */
        float spd = 5.5f + fminf((float)g->rally * 0.35f, 4.5f) + (g->match_point ? 1.5f : 0.0f);
        double rate = (double)spd / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            M.bgm_acc += rate;
            int step = ((int)M.bgm_acc) & 15;
            float frac = (float)(M.bgm_acc - floor(M.bgm_acc));
            uint16_t bf = RALLY_BASS[step];
            if (bf > 0 && frac < 0.55f) {
                M.bass_ph += (uint32_t)((float)bf * inv_sr);
                s_mix[j] += (tri_wave(M.bass_ph) >> 5);
            }
        }
    }
}

static bool sources_active(const game_sound_t *g)
{
    if (M.nreq) return true;
    if (s_mode >= 2 && !g->paused && !g->gameover &&
        (g->title || g->lobby || (g->playing && (g->rally >= 2 || g->match_point))))
        return true;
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
    ESP_LOGI(TAG, "Retro Ping Pong arcade synth initialized at %d Hz", SR);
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
