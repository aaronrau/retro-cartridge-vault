// DISCO DROP — Real-Time 5-Voice Funky Disco Music Synthesizer (Kick, Hat/Clap, Octave Bass,
// Shimmering Disco Strings/Clav, Synth-Brass Lead) + 13 Arcade Disco SFX on ES8311 DAC!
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

/* 13 crisp funky arcade SFX layered over the disco beat */
static const seg_t FX[SFX_COUNT][5] = {
    [SFX_MOVE]      = {S(980, 1240, 18, W_TRI, 72), END},
    [SFX_ROTATE]    = {S(587, 880, 38, W_SQ, 92), S(880, 1175, 28, W_TRI, 95), END},
    [SFX_LOCK]      = {S(240, 110, 48, W_TRI, 145), S(0, 0, 22, W_NOISE, 75), END},
    [SFX_DROP]      = {S(320, 72, 95, W_TRI, 200), S(0, 0, 32, W_NOISE, 110), END},
    [SFX_BEAT_DROP] = {S(280, 68, 85, W_TRI, 205), S(880, 1760, 75, W_SQ, 115), END},
    [SFX_CLEAR1]    = {S(523, 523, 55, W_SQ, 115), S(659, 659, 55, W_SQ, 120),
                       S(784, 1047, 130, W_TRI, 175), END},
    [SFX_CLEAR2]    = {S(587, 587, 50, W_SQ, 120), S(784, 784, 50, W_SQ, 125),
                       S(988, 988, 55, W_SQ, 130), S(1175, 1568, 150, W_TRI, 190), END},
    [SFX_CLEAR3]    = {S(659, 659, 48, W_SQ, 125), S(880, 880, 48, W_SQ, 130),
                       S(1175, 1175, 52, W_SQ, 135), S(1319, 1760, 180, W_TRI, 200), END},
    [SFX_TETRIS]    = {S(440, 880, 70, W_SQ, 145), S(554, 1109, 70, W_SQ, 145),
                       S(659, 1319, 75, W_SQ, 150), S(880, 1760, 230, W_TRI, 215), END},
    [SFX_FEVER]     = {S(440, 1760, 160, W_SQ, 135), S(880, 1760, 180, W_TRI, 200), END},
    [SFX_LEVEL]     = {S(523, 659, 65, W_SQ, 120), S(659, 784, 65, W_SQ, 125),
                       S(1047, 1568, 150, W_TRI, 185), END},
    [SFX_GAMEOVER]  = {S(523, 392, 160, W_SQ, 130), S(392, 262, 180, W_SQ, 125),
                       S(262, 92, 340, W_TRI, 185), END},
    [SFX_TAP]       = {S(1047, 1397, 26, W_SQ, 90), END},
};

/* ------------------------------------------------------------------ 3 Original 64-Step (4-Bar) Funky Disco Tracks!
 * Each bar = 16 sixteenth-notes (4 quarter-note four-on-the-floor disco kicks on steps 0, 4, 8, 12).
 * Frequencies in Hz (0 = rest). Classic octave-jumping disco bass + catchy funky brass/string leads!
 */

/* Track 0: "MIRROR BALL" (A Minor 122 BPM: Am7 -> Fmaj7 -> Dm7 -> E7) */
static const uint16_t TRK0_BASS[64] = {
    110, 220, 110, 220,  110, 220, 131, 147,  110, 220, 110, 220,  165, 220, 196, 165,
     87, 175,  87, 175,   87, 175, 110, 131,   87, 175,  87, 175,  131, 175, 147, 131,
    147, 294, 147, 294,  147, 294, 175, 220,  147, 294, 147, 294,  220, 294, 262, 220,
    165, 330, 165, 330,  165, 330, 208, 247,  165, 330, 247, 208,  165, 196, 208, 247,
};
static const uint16_t TRK0_LEAD[64] = {
    440,   0, 523,   0,  659,   0, 587, 523,  440,   0, 392, 440,  523,   0, 659,   0,
    698,   0, 659,   0,  523,   0, 440, 523,  659,   0, 587, 523,  440,   0,   0,   0,
    587,   0, 659,   0,  698,   0, 880, 784,  698,   0, 659, 587,  523,   0, 587,   0,
    659,   0, 659, 784,  831,   0, 659,   0,  988, 880, 831, 659,  523, 587, 659,   0,
};
static const uint16_t TRK0_CHORD[4][2] = {
    {330, 523}, /* Am7 (E4 + C5) */
    {349, 523}, /* Fmaj7 (F4 + C5) */
    {349, 587}, /* Dm7 (F4 + D5) */
    {330, 494}, /* E7 (E4 + B4) */
};

/* Track 1: "BOOGIE RING" (D Dorian 126 BPM: Dm7 -> G7 -> Bbmaj7 -> A7) */
static const uint16_t TRK1_BASS[64] = {
    147, 294, 147, 294,  147, 294, 175, 196,  147, 294, 147, 294,  220, 294, 262, 220,
     98, 196,  98, 196,   98, 196, 123, 147,   98, 196,  98, 196,  147, 196, 175, 147,
    117, 233, 117, 233,  117, 233, 147, 175,  117, 233, 117, 233,  175, 233, 220, 175,
    110, 220, 110, 220,  110, 220, 139, 165,  110, 220, 165, 139,  110, 123, 131, 139,
};
static const uint16_t TRK1_LEAD[64] = {
    587,   0, 659, 698,  880,   0, 698, 659,  587,   0, 523, 587,  698,   0,   0,   0,
    784,   0, 784, 698,  659,   0, 587, 523,  587, 659, 784,   0,  659,   0,   0,   0,
    698,   0, 784, 880,  932,   0, 880, 784,  698,   0, 587, 698,  784,   0, 698,   0,
    659,   0, 880,   0,  831, 880, 988, 880,  659,   0, 554, 659,  587,   0,   0,   0,
};
static const uint16_t TRK1_CHORD[4][2] = {
    {349, 523}, /* Dm7 */
    {392, 587}, /* G7 */
    {349, 466}, /* Bbmaj7 */
    {330, 554}, /* A7 */
};

/* Track 2: "NEON FEVER" (E Minor 130 BPM: Em7 -> Cmaj7 -> Am7 -> B7) */
static const uint16_t TRK2_BASS[64] = {
    165, 330, 165, 330,  165, 330, 196, 220,  165, 330, 165, 330,  247, 330, 294, 247,
    131, 262, 131, 262,  131, 262, 165, 196,  131, 262, 131, 262,  196, 262, 247, 196,
    110, 220, 110, 220,  110, 220, 131, 165,  110, 220, 110, 220,  165, 220, 196, 165,
    123, 247, 123, 247,  123, 247, 156, 185,  123, 247, 185, 156,  123, 139, 147, 156,
};
static const uint16_t TRK2_LEAD[64] = {
    659,   0, 784,   0,  988,   0, 880, 784,  659,   0, 587, 659,  784,   0, 988,   0,
    784, 880, 988,   0, 1047,   0, 988, 784,  659,   0, 587, 659,  784,   0,   0,   0,
    880,   0, 784, 659,  659,   0, 523, 659,  880,   0, 988, 880,  784,   0, 659,   0,
    740,   0, 988,   0,  932, 988,1175, 988,  740, 659, 587, 494,  587, 659,   0,   0,
};
static const uint16_t TRK2_CHORD[4][2] = {
    {392, 587}, /* Em7 */
    {330, 494}, /* Cmaj7 */
    {330, 523}, /* Am7 */
    {370, 494}, /* B7 */
};

typedef struct { const seg_t *seg; int si, n, len; uint32_t phase; } fx_t;

static TaskHandle_t s_mixer;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static struct {
    fx_t     fx[NFX];
    uint8_t  req[8];
    int      nreq;
    uint32_t lfsr;
    int32_t  hp_prev;
    /* Disco synth oscillator phases & drum envelopes */
    double   step_acc;     /* 16th-note clock accumulator */
    int      last_step;
    uint32_t kick_ph;
    float    kick_env;
    float    hat_env;
    bool     hat_open;
    uint32_t snare_ph;
    float    snare_env;
    uint32_t bass_ph;
    uint32_t lead_ph;
    uint32_t str1_ph, str2_ph;
    uint32_t vib_ph;
    uint16_t cur_lead;
    float    lead_env;
    float    chord_env;
} M = {.lfsr = 0xD15Cu, .last_step = -1};

static volatile int s_gain_q8 = 240;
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
    if (n < 24) env = n * 10;
    int rel = f->len / 3;
    if (n > f->len - rel) env = env * (f->len - n) / (rel ? rel : 1);
    int32_t v;
    if (s->wave == W_NOISE) {
        v = ((int32_t)(noise() & 0xFF) - 128) << 8;
    } else {
        uint32_t freq = s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1);
        f->phase += (uint32_t)(((uint64_t)freq << 32) / SR);
        if (s->wave == W_SQ) v = (f->phase & 0x80000000u) ? 32767 : -32767;
        else v = tri_wave(f->phase);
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

static void IRAM_ATTR mix_disco_bgm(const game_sound_t *g)
{
    if (g->paused || g->gameover) return;
    if (!g->playing && !g->title) return;

    const uint16_t *bass_tbl = (g->track == 1) ? TRK1_BASS : (g->track == 2) ? TRK2_BASS : TRK0_BASS;
    const uint16_t *lead_tbl = (g->track == 1) ? TRK1_LEAD : (g->track == 2) ? TRK2_LEAD : TRK0_LEAD;
    const uint16_t (*ch_tbl)[2] = (g->track == 1) ? TRK1_CHORD : (g->track == 2) ? TRK2_CHORD : TRK0_CHORD;

    /* 16th-notes per second = (BPM / 60) * 4 */
    double steps_per_sample = ((double)g->bpm * 4.0) / (60.0 * (double)SR);
    float bgm_scale = g->title ? 0.68f : (g->fever ? 1.08f : 0.92f);
    const float inv_sr_u32 = 4294967296.0f / (float)SR;

    for (int j = 0; j < CHUNK; j++) {
        M.step_acc += steps_per_sample;
        int step_total = (int)M.step_acc;
        int step = step_total & 63;
        int sub = step & 15;
        float frac = (float)(M.step_acc - floor(M.step_acc));

        /* Trigger step transients cleanly on each new 16th note */
        if (step_total != M.last_step) {
            M.last_step = step_total;

            /* 1. Four-on-the-Floor Disco Kick Drum (steps 0, 4, 8, 12) */
            if ((sub & 3) == 0) {
                M.kick_env = 1.0f;
                M.kick_ph = 0;
            }
            /* 2. Backbeat Disco Snare / Handclap (steps 4, 12) */
            if (sub == 4 || sub == 12) {
                M.snare_env = 1.0f;
                M.snare_ph = 0;
            }
            /* 3. Signature Offbeat Open Disco Hi-Hat on "&" (steps 2, 6, 10, 14) + crisp 16th ticks */
            if ((sub & 3) == 2) {
                M.hat_env = 1.0f;
                M.hat_open = true;
            } else if ((sub & 1) == 1) {
                M.hat_env = 0.48f;
                M.hat_open = false;
            }
            /* 4. Syncopated Funk Clavinet / Disco String Stabs */
            if (sub == 2 || sub == 6 || sub == 10 || sub == 14 || (g->fever && (sub & 1) == 0)) {
                M.chord_env = 1.0f;
            }
            /* 5. Synth-Brass Disco Lead note trigger */
            uint16_t lf = lead_tbl[step];
            if (lf > 0) {
                M.cur_lead = g->fever ? (uint16_t)(lf * 2) : lf;
                if (M.cur_lead > 1800) M.cur_lead = lf;
                M.lead_env = 1.0f;
            }
        }

        int32_t acc = 0;

        /* Voice 1: Punchy Pitch-Swept Disco Kick Drum (165 Hz -> 48 Hz) */
        if (M.kick_env > 0.004f) {
            float kfreq = 48.0f + 125.0f * (M.kick_env * M.kick_env);
            M.kick_ph += (uint32_t)(kfreq * inv_sr_u32);
            int32_t kw = tri_wave(M.kick_ph);
            acc += (int32_t)(kw * M.kick_env * 0.24f);
            M.kick_env *= 0.9968f;
        }

        /* High-passed crisp noise for disco hi-hats & handclap */
        int32_t rn = ((int32_t)(noise() & 0xFF) - 128) << 6;
        int32_t hp = rn - M.hp_prev;
        M.hp_prev = (M.hp_prev * 3 + rn) >> 2;

        /* Voice 2a: Crisp Offbeat Disco Hi-Hat */
        if (M.hat_env > 0.005f) {
            acc += (int32_t)(hp * M.hat_env * (M.hat_open ? 0.34f : 0.16f));
            M.hat_env *= M.hat_open ? 0.9974f : 0.9910f;
        }

        /* Voice 2b: Snappy Disco Snare/Clap */
        if (M.snare_env > 0.005f) {
            float sfreq = 145.0f + 85.0f * M.snare_env;
            M.snare_ph += (uint32_t)(sfreq * inv_sr_u32);
            int32_t body = tri_wave(M.snare_ph) >> 3;
            int32_t snap = (hp * 5) >> 3;
            acc += (int32_t)((body + snap) * M.snare_env * 0.44f);
            M.snare_env *= 0.9958f;
        }

        /* Voice 3: Funky Octave-Jumping Disco Bass (warm saw+tri pluck!) */
        uint16_t bf = bass_tbl[step];
        if (bf > 0) {
            M.bass_ph += (uint32_t)((float)bf * inv_sr_u32);
            int32_t saw = ((int32_t)(M.bass_ph >> 16) - 32768) >> 1;
            int32_t tri = tri_wave(M.bass_ph);
            float benv = (frac < 0.72f) ? (1.0f - frac * 0.55f) : (0.60f * (1.0f - (frac - 0.72f) * 3.2f));
            if (benv < 0) benv = 0;
            acc += (int32_t)(((saw + tri) >> 4) * benv * 1.15f);
        }

        /* Voice 4: Shimmering Disco String / Funk Clavinet Chord Stabs */
        if (M.chord_env > 0.01f) {
            int bar = (step >> 4) & 3;
            uint16_t c1 = ch_tbl[bar][0];
            uint16_t c2 = ch_tbl[bar][1];
            M.str1_ph += (uint32_t)((float)c1 * inv_sr_u32);
            M.str2_ph += (uint32_t)(((float)c2 + 1.5f) * inv_sr_u32); /* subtle lush chorus detune */
            int32_t s1 = ((M.str1_ph >> 30) == 0) ? 1400 : -480;
            int32_t s2 = tri_wave(M.str2_ph) >> 4;
            acc += (int32_t)((s1 + s2) * M.chord_env * 0.62f);
            M.chord_env *= 0.9985f;
        }

        /* Voice 5: Catchy Melodic Disco Synth-Brass Lead (with subtle vibrato!) */
        if (M.lead_env > 0.01f && M.cur_lead > 0) {
            M.vib_ph += (uint32_t)(5.8f * inv_sr_u32);
            float vib = ((float)tri_wave(M.vib_ph) / 32768.0f) * 0.008f;
            M.lead_ph += (uint32_t)((float)M.cur_lead * (1.0f + vib) * inv_sr_u32);
            /* Warm 25% pulse brass wave blended with silky triangle */
            int32_t pw = ((M.lead_ph >> 30) == 0) ? 2350 : -780;
            int32_t tw = tri_wave(M.lead_ph) >> 4;
            acc += (int32_t)((pw + tw) * M.lead_env * 0.56f);
            M.lead_env *= 0.9993f;
        }

        s_mix[j] += (int32_t)(acc * bgm_scale);
    }
}

static bool sources_active(const game_sound_t *g)
{
    if (M.nreq) return true;
    if (!g->paused && !g->gameover && (g->playing || g->title)) return true;
    for (int i = 0; i < NFX; i++) if (M.fx[i].seg) return true;
    return false;
}

static void IRAM_ATTR mix_chunk(const game_sound_t *g)
{
    memset(s_mix, 0, sizeof(s_mix));
    mix_disco_bgm(g);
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
    xTaskCreatePinnedToCore(mixer_task, "audio", 4096, NULL, 6, &s_mixer, 0);
    ESP_LOGI(TAG, "5-voice funky disco synthesizer initialized at %d Hz", SR);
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
    static const int G[3] = {0, 150, 240};
    s_gain_q8 = G[mode < 0 ? 0 : (mode > 2 ? 2 : mode)];
    if (s_mixer) xTaskNotifyGive(s_mixer);
}
