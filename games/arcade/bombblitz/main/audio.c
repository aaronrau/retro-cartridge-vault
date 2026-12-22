// BOMB BLITZ — 4-Channel Retro 16-Bit Chiptune Battle Synth & 17 Layered Arcade SFX!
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

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_PLANT]      = {S(240, 120, 42, W_TRI, 175), S(520, 380, 26, W_SQ, 90), END},
    [SFX_BOOM]       = {S(0, 0, 150, W_NOISE, 235), S(160, 48, 170, W_TRI, 225), END},
    [SFX_CHAIN]      = {S(0, 0, 110, W_NOISE, 210), S(240, 68, 125, W_TRI, 200), END},
    [SFX_CRUMBLE]    = {S(0, 0, 55, W_NOISE, 150), S(380, 140, 45, W_SQ, 95), END},
    [SFX_POWERUP]    = {S(523, 523, 45, W_SQ, 120), S(659, 659, 45, W_SQ, 125),
                        S(784, 784, 45, W_SQ, 130), S(1047, 1319, 130, W_TRI, 195), END},
    [SFX_KICK]       = {S(210, 680, 75, W_TRI, 180), S(0, 0, 35, W_NOISE, 110), END},
    [SFX_SHIELD]     = {S(880, 1319, 60, W_SQ, 135), S(660, 990, 80, W_TRI, 170), END},
    [SFX_CURSE]      = {S(420, 290, 70, W_SQ, 130), S(370, 220, 90, W_SQ, 130), END},
    [SFX_KO]         = {S(620, 180, 110, W_SQ, 140), S(0, 0, 90, W_NOISE, 190), S(200, 75, 160, W_TRI, 180), END},
    [SFX_PORTAL]     = {S(440, 659, 65, W_TRI, 160), S(659, 880, 65, W_TRI, 170),
                        S(880, 1319, 110, W_SQ, 140), S(1319, 1760, 140, W_TRI, 190), END},
    [SFX_HURRY]      = {S(880, 880, 75, W_SQ, 155), S(0, 0, 35, W_REST, 0),
                        S(1175, 1175, 85, W_SQ, 165), S(880, 1319, 140, W_SQ, 160), END},
    [SFX_BLOCK_DROP] = {S(130, 52, 80, W_TRI, 210), S(0, 0, 40, W_NOISE, 160), END},
    [SFX_ROUND_WIN]  = {S(523, 523, 65, W_SQ, 130), S(659, 659, 65, W_SQ, 135),
                        S(784, 784, 70, W_SQ, 140), S(1047, 1047, 180, W_TRI, 200), END},
    [SFX_TROPHY]     = {S(523, 523, 60, W_SQ, 135), S(659, 659, 60, W_SQ, 140),
                        S(784, 784, 65, W_SQ, 145), S(1047, 1568, 240, W_TRI, 210), END},
    [SFX_GAMEOVER]   = {S(440, 392, 120, W_SQ, 135), S(349, 294, 140, W_SQ, 130),
                        S(262, 131, 260, W_TRI, 185), END},
    [SFX_LINK]       = {S(659, 659, 55, W_SQ, 130), S(988, 1319, 125, W_TRI, 180), END},
    [SFX_TAP]        = {S(1047, 1319, 22, W_SQ, 90), END},
};

/* Upbeat bouncy 64-step retro arcade Bomberman-inspired Battle Theme (C Major / A Minor bounce) */
static const uint16_t BATTLE_LEAD[64] = {
    523, 659, 784,   0,  659, 784, 1047,   0,  880, 784, 659, 587,  659,   0, 523,   0,
    587, 659, 784, 880,  784,   0,  659,   0,  587, 523, 587, 659,  784,   0,   0,   0,
    1047,  0, 880, 784,  880,   0,  784, 659,  784, 659, 587, 523,  587, 659, 784,   0,
    880, 988, 1047,  0,  784, 659,  587, 659,  523,   0, 659,   0,  523,   0,   0,   0,
};
static const uint16_t BATTLE_BASS[64] = {
    131, 262, 131, 262,  131, 262, 165, 196,  175, 349, 175, 349,  131, 262, 131, 196,
    147, 294, 147, 294,  196, 392, 196, 392,  147, 294, 196, 392,  196, 247, 294, 196,
    175, 349, 175, 349,  165, 330, 165, 330,  147, 294, 147, 294,  196, 392, 196, 247,
    175, 349, 196, 392,  165, 330, 147, 294,  131, 262, 196, 165,  131, 196, 131,   0,
};

/* Cheerful 32-step Title / Lobby Fanfare Loop */
static const uint16_t TITLE_LEAD[32] = {
    523, 0, 659, 784,  1047, 0, 784, 0,  880, 784, 659, 523,  587, 0, 784, 0,
    659, 784, 880, 988, 1047, 0, 880, 784,  659, 587, 523, 587,  523, 0, 0, 0,
};
static const uint16_t TITLE_BASS[32] = {
    131, 196, 262, 196,  131, 196, 262, 196,  175, 220, 262, 220,  196, 247, 294, 247,
    165, 196, 262, 196,  175, 220, 349, 220,  196, 294, 247, 196,  131, 196, 131,   0,
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; } fx_t;

static TaskHandle_t s_mixer;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    fx_t     fx[NFX];
    uint8_t  req[10];
    int      nreq;
    uint32_t lfsr;
    double   bgm_acc;
    uint32_t lead_ph, harm_ph, bass_ph;
} M = {.lfsr = 0x4242u};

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
    if (n < 16) env = n * 16;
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
        double rate = 7.2 / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            M.bgm_acc += rate;
            int step = ((int)M.bgm_acc) & 31;
            float frac = (float)(M.bgm_acc - floor(M.bgm_acc));
            uint16_t lf = TITLE_LEAD[step], bf = TITLE_BASS[step];
            int32_t acc = 0;
            if (lf > 0 && frac < 0.74f) {
                M.lead_ph += (uint32_t)((float)lf * inv_sr);
                acc += ((M.lead_ph >> 30) == 0 ? 1180 : -390);
            }
            if (bf > 0) {
                M.bass_ph += (uint32_t)((float)bf * inv_sr);
                acc += tri_wave(M.bass_ph) >> 5;
            }
            s_mix[j] += acc;
        }
    } else if (g->playing) {
        double step_hz = g->hurry ? 11.4 : 8.4;
        double rate = step_hz / (double)SR;
        for (int j = 0; j < CHUNK; j++) {
            M.bgm_acc += rate;
            int step = ((int)M.bgm_acc) & 63;
            float frac = (float)(M.bgm_acc - floor(M.bgm_acc));
            uint16_t lf = BATTLE_LEAD[step];
            uint16_t bf = BATTLE_BASS[step];
            /* Slight pitch lift in HURRY UP sudden death! */
            if (g->hurry) {
                lf = (uint16_t)((lf * 18) >> 4);
                bf = (uint16_t)((bf * 18) >> 4);
            }
            int32_t acc = 0;
            if (lf > 0 && frac < 0.72f) {
                M.lead_ph += (uint32_t)((float)lf * inv_sr);
                acc += ((M.lead_ph >> 30) == 0 ? 1220 : -410);
                /* Subtle fifth/octave pulse sparkle */
                M.harm_ph += (uint32_t)((float)(lf >> 1) * inv_sr);
                acc += ((M.harm_ph & 0x80000000u) ? 310 : -310);
            }
            if (bf > 0) {
                M.bass_ph += (uint32_t)((float)bf * inv_sr);
                acc += tri_wave(M.bass_ph) >> 4;
            }
            /* Snappy retro hi-hat & snare ticks */
            if ((step & 3) == 2 && frac < 0.16f) {
                acc += (((int32_t)(noise() & 0xFF) - 128) * 5);
            } else if ((step & 1) == 1 && frac < 0.08f) {
                acc += (((int32_t)(noise() & 0xFF) - 128) * 2);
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
    ESP_LOGI(TAG, "Bomb Blitz retro chiptune synth initialized at %d Hz", SR);
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    if (s < 0 || s >= SFX_COUNT) return;
    portENTER_CRITICAL(&s_mux);
    if (M.nreq < 10) M.req[M.nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
    if (s_mixer) xTaskNotifyGive(s_mixer);
}

void audio_set_mode(int mode)
{
    s_mode = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
    s_gain_q8 = (s_mode == 0) ? 0 : 230;
    if (s_mixer) xTaskNotifyGive(s_mixer);
}
