// GigaWatt original news-inspired 4-channel chiptune BGM & 22-SFX mixer on Core 0.
// 100% original compositions inspired by AI datacenter buildouts, power-grid queues & orbital launches.
#include "audio.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"

static const char *TAG = "audio";

#define SR    AUDIO_SAMPLE_RATE
#define CHUNK 320
#define NFX   5

/* MIDI note -> Hz lookup (C2=36 .. C7=96) */
static uint16_t midi_hz(uint8_t note)
{
    if (note == 0) return 0;
    static const uint16_t OCT4[12] = {
        262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494
    };
    int semi = (int)note - 60;
    int oct = 0;
    while (semi < 0) { semi += 12; oct--; }
    while (semi >= 12) { semi -= 12; oct++; }
    uint32_t f = OCT4[semi];
    if (oct > 0) f <<= oct;
    else if (oct < 0) f >>= (-oct);
    return (uint16_t)f;
}

/* ------------------------------------------------------------------ 22 Arcade SFX */
enum { W_SQ25, W_SQ50, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}

static const seg_t FX[SFX_COUNT][5] = {
    [SFX_TAP]         = {S(1100, 1480, 22, W_SQ25, 90), END},
    [SFX_JUMP]        = {S(240, 680, 115, W_SQ25, 130), END},
    [SFX_CLIMB]       = {S(340, 480, 28, W_TRI, 110), S(0, 0, 14, W_NOISE, 65), END},
    [SFX_WATT]        = {S(1047, 1047, 45, W_SQ25, 115), S(1568, 1568, 125, W_SQ25, 130), END},
    [SFX_LETTER]      = {S(659, 659, 55, W_SQ25, 125), S(880, 880, 55, W_SQ25, 130), S(1319, 1319, 140, W_SQ25, 145), END},
    [SFX_BUMP]        = {S(170, 85, 55, W_TRI, 175), END},
    [SFX_SMASH]       = {S(0, 0, 75, W_NOISE, 195), S(240, 95, 70, W_TRI, 165), END},
    [SFX_STOMP]       = {S(480, 160, 75, W_SQ50, 140), S(320, 720, 65, W_SQ25, 125), END},
    [SFX_KICK]        = {S(220, 620, 80, W_SQ50, 145), S(0, 0, 35, W_NOISE, 120), END},
    [SFX_BARREL_LEAP] = {S(784, 784, 42, W_SQ25, 120), S(1175, 1568, 110, W_SQ25, 140), END},
    [SFX_POWERUP]     = {S(440, 554, 65, W_SQ25, 125), S(659, 880, 75, W_SQ25, 135), S(1109, 1319, 130, W_SQ25, 145), END},
    [SFX_CRYO]        = {S(1650, 520, 95, W_SQ25, 125), S(0, 0, 35, W_NOISE, 95), END},
    [SFX_CANNON]      = {S(0, 0, 95, W_NOISE, 220), S(180, 960, 180, W_SQ50, 165), END},
    [SFX_COIL]        = {S(280, 1180, 145, W_SQ25, 145), END},
    [SFX_BREAKER]     = {S(0, 0, 85, W_NOISE, 225), S(980, 120, 170, W_SQ50, 180), S(620, 90, 120, W_TRI, 180), END},
    [SFX_1UP]         = {S(523, 523, 55, W_SQ25, 125), S(659, 659, 55, W_SQ25, 125), S(784, 784, 55, W_SQ25, 130),
                         S(1047, 1047, 150, W_SQ25, 145), END},
    [SFX_HURT]        = {S(580, 190, 130, W_SQ50, 155), S(380, 140, 130, W_TRI, 150), END},
    [SFX_DIE]         = {S(494, 494, 90, W_SQ50, 145), S(440, 392, 110, W_SQ50, 145), S(330, 175, 260, W_TRI, 165), END},
    [SFX_BEACON]      = {S(523, 1047, 110, W_SQ25, 135), S(659, 1319, 110, W_SQ25, 135), S(784, 1568, 170, W_SQ25, 145), END},
    [SFX_WIN]         = {S(523, 523, 80, W_SQ25, 135), S(659, 659, 80, W_SQ25, 135), S(784, 784, 80, W_SQ25, 135),
                         S(1047, 1047, 260, W_SQ25, 155), END},
    [SFX_REACTOR]     = {S(587, 880, 70, W_SQ25, 135), S(880, 1175, 70, W_SQ25, 140), S(1175, 1760, 150, W_SQ25, 150), END},
    [SFX_POD]         = {S(620, 1240, 85, W_TRI, 150), S(930, 1480, 85, W_SQ25, 120), END},
};

/* ------------------------------------------------------------------ Original News-Inspired BGM Tracks */
/* Each step = 16th note: lead MIDI, harm MIDI, bass MIDI, drum (0=none, 1=kick, 2=snare, 3=hat) */
typedef struct { uint8_t lead, harm, bass, drum; } step_t;
typedef struct { const step_t *steps; int len; int step_ms; bool loop; } song_t;

/* 1. BGM_RALLY ("Keynote Power Surge" — upbeat 144 BPM C-major executive brass march) */
static const step_t SONG_RALLY[32] = {
    {72, 64, 48, 1}, {0,  0,  48, 3}, {76, 67, 55, 2}, {79, 72, 48, 3},
    {84, 76, 48, 1}, {0,  0,  55, 3}, {81, 72, 53, 2}, {79, 71, 55, 3},
    {77, 69, 53, 1}, {79, 71, 53, 3}, {81, 72, 48, 2}, {76, 67, 52, 3},
    {74, 67, 55, 1}, {0,  0,  43, 3}, {74, 65, 55, 2}, {79, 71, 43, 3},
    {72, 64, 48, 1}, {76, 67, 48, 3}, {79, 72, 55, 2}, {84, 76, 52, 3},
    {86, 79, 53, 1}, {84, 76, 53, 3}, {81, 72, 55, 2}, {79, 71, 55, 3},
    {83, 74, 55, 1}, {84, 76, 55, 3}, {86, 79, 43, 2}, {83, 74, 47, 3},
    {84, 76, 48, 1}, {0,  0,  55, 3}, {79, 72, 48, 2}, {0,  0,  43, 3},
};

/* 2. BGM_FAB ("40-Month Transformer Queue" — tense 128 BPM D-minor industrial groove) */
static const step_t SONG_FAB[32] = {
    {62, 57, 38, 1}, {0,  0,  38, 3}, {65, 60, 45, 3}, {62, 57, 38, 2},
    {69, 62, 41, 1}, {67, 60, 41, 3}, {65, 57, 45, 3}, {64, 57, 40, 2},
    {62, 57, 38, 1}, {0,  0,  38, 3}, {65, 60, 43, 3}, {67, 62, 43, 2},
    {70, 65, 46, 1}, {69, 64, 45, 3}, {67, 62, 43, 3}, {64, 57, 45, 2},
    {74, 69, 38, 1}, {0,  0,  38, 3}, {72, 67, 45, 3}, {69, 65, 38, 2},
    {70, 65, 46, 1}, {69, 64, 46, 3}, {67, 62, 43, 3}, {65, 60, 41, 2},
    {64, 57, 40, 1}, {65, 60, 40, 3}, {67, 62, 45, 3}, {69, 64, 45, 2},
    {62, 57, 38, 1}, {0,  0,  45, 3}, {61, 55, 45, 2}, {0,  0,  38, 3},
};

/* 3. BGM_ROCKET ("Orbital Launch Gantry" — soaring 152 BPM G-major synth arpeggio) */
static const step_t SONG_ROCKET[32] = {
    {67, 59, 43, 1}, {71, 62, 43, 3}, {74, 67, 50, 2}, {79, 71, 43, 3},
    {83, 74, 43, 1}, {79, 71, 50, 3}, {74, 67, 47, 2}, {71, 62, 50, 3},
    {72, 64, 48, 1}, {76, 67, 48, 3}, {79, 72, 55, 2}, {84, 76, 48, 3},
    {81, 74, 50, 1}, {78, 69, 50, 3}, {74, 66, 45, 2}, {78, 69, 50, 3},
    {79, 71, 47, 1}, {83, 74, 47, 3}, {86, 79, 52, 2}, {83, 74, 47, 3},
    {84, 76, 48, 1}, {81, 72, 48, 3}, {79, 71, 43, 2}, {76, 67, 48, 3},
    {74, 66, 50, 1}, {78, 69, 50, 3}, {81, 74, 45, 2}, {86, 78, 50, 3},
    {79, 71, 43, 1}, {0,  0,  50, 3}, {79, 74, 43, 2}, {0,  0,  43, 3},
};

/* 4. BGM_OVERLOAD ("Grid Meltdown Boss" — frantic 164 BPM E-Phrygian heavy boss riff) */
static const step_t SONG_OVERLOAD[32] = {
    {64, 59, 40, 1}, {65, 60, 40, 3}, {64, 59, 40, 2}, {67, 62, 43, 3},
    {71, 64, 40, 1}, {72, 65, 41, 3}, {71, 64, 40, 2}, {67, 62, 43, 3},
    {65, 60, 41, 1}, {64, 59, 41, 3}, {62, 57, 38, 2}, {64, 59, 40, 3},
    {67, 62, 43, 1}, {65, 60, 41, 3}, {64, 59, 40, 2}, {59, 52, 35, 3},
    {76, 71, 40, 1}, {77, 72, 40, 3}, {76, 71, 40, 2}, {74, 69, 38, 3},
    {72, 67, 41, 1}, {71, 64, 41, 3}, {69, 62, 38, 2}, {71, 64, 40, 3},
    {76, 71, 40, 1}, {72, 67, 41, 3}, {71, 64, 40, 2}, {67, 62, 43, 3},
    {65, 60, 41, 1}, {64, 59, 40, 3}, {64, 52, 40, 2}, {0,  0,  35, 1},
};

/* 5. BGM_CLASH ("Tycoon Duel" — hyper 158 BPM F-major competitive arcade riff) */
static const step_t SONG_CLASH[16] = {
    {77, 69, 41, 1}, {81, 72, 41, 3}, {84, 77, 48, 2}, {81, 72, 41, 3},
    {82, 74, 46, 1}, {84, 77, 46, 3}, {86, 79, 43, 2}, {84, 76, 48, 3},
    {79, 72, 48, 1}, {81, 74, 48, 3}, {84, 76, 43, 2}, {89, 81, 41, 3},
    {88, 79, 48, 1}, {84, 76, 48, 3}, {81, 72, 41, 2}, {79, 72, 48, 3},
};

/* 6. BGM_REACTOR ("SMR Overdrive" — blazing 186 BPM rapid heroic arpeggio) */
static const step_t SONG_REACTOR[16] = {
    {74, 66, 50, 1}, {78, 69, 50, 3}, {81, 74, 50, 2}, {86, 78, 57, 3},
    {76, 68, 52, 1}, {80, 71, 52, 3}, {83, 76, 52, 2}, {88, 80, 59, 3},
    {77, 69, 53, 1}, {81, 72, 53, 3}, {84, 77, 53, 2}, {89, 81, 60, 3},
    {79, 71, 55, 1}, {83, 74, 55, 3}, {86, 79, 55, 2}, {91, 83, 62, 3},
};

/* 7. BGM_HAMMER ("Giga-Hammer Barrel Smash" — driving 176 BPM arcade hammer stomp!) */
static const step_t SONG_HAMMER[16] = {
    {69, 64, 45, 1}, {72, 69, 45, 2}, {76, 72, 52, 1}, {72, 69, 45, 2},
    {69, 64, 45, 1}, {76, 72, 52, 2}, {79, 76, 55, 1}, {76, 72, 52, 2},
    {71, 67, 47, 1}, {74, 71, 47, 2}, {79, 74, 55, 1}, {74, 71, 47, 2},
    {76, 72, 48, 1}, {79, 76, 55, 2}, {81, 76, 45, 1}, {0,  0,  45, 2},
};

/* 8. BGM_VICTORY ("Grid Online Fanfare") */
static const step_t SONG_VICTORY[16] = {
    {72, 64, 48, 1}, {76, 67, 48, 0}, {79, 72, 55, 2}, {84, 76, 48, 0},
    {0,  0,  55, 3}, {81, 72, 53, 1}, {83, 74, 55, 2}, {84, 76, 48, 1},
    {84, 76, 48, 0}, {84, 76, 48, 0}, {0,  0,  0,  0}, {0,  0,  0,  0},
    {0,  0,  0,  0}, {0,  0,  0,  0}, {0,  0,  0,  0}, {0,  0,  0,  0},
};

static const song_t SONGS[] = {
    [BGM_NONE]     = {NULL, 0, 120, false},
    [BGM_RALLY]    = {SONG_RALLY,    32, 104, true},
    [BGM_FAB]      = {SONG_FAB,      32, 117, true},
    [BGM_ROCKET]   = {SONG_ROCKET,   32,  98, true},
    [BGM_OVERLOAD] = {SONG_OVERLOAD, 32,  91, true},
    [BGM_CLASH]    = {SONG_CLASH,    16,  95, true},
    [BGM_REACTOR]  = {SONG_REACTOR,  16,  80, true},
    [BGM_HAMMER]   = {SONG_HAMMER,   16,  84, true},
    [BGM_VICTORY]  = {SONG_VICTORY,  16, 115, false},
};

typedef struct {
    const seg_t *seg;
    int si, n, len;
    uint32_t phase;
} fx_ch_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile int s_gain_q8 = 256;
static uint8_t s_req[8];
static int s_nreq;

static struct {
    fx_ch_t fx[NFX];
    uint32_t lfsr;
    uint8_t cur_bgm;
    int step_idx;
    int step_left;
    bool song_done;
    uint32_t ph_lead, ph_harm, ph_bass;
    int drum_left;
    uint8_t drum_kind;
    uint32_t drum_ph;
} M = {.lfsr = 0xACE1u};

static int16_t s_out[CHUNK * 2];

static int32_t wave_sample(uint8_t wave, uint32_t ph)
{
    uint32_t p = ph >> 24;
    if (wave == W_SQ25) return p < 64 ? 120 : -120;
    if (wave == W_SQ50) return p < 128 ? 115 : -115;
    if (wave == W_TRI)  return p < 128 ? (int32_t)(p * 2 - 128) : (int32_t)(383 - p * 2);
    if (wave == W_NOISE) {
        uint32_t l = M.lfsr;
        uint32_t b = ((l >> 0) ^ (l >> 2) ^ (l >> 3) ^ (l >> 5)) & 1u;
        M.lfsr = (l >> 1) | (b << 15);
        return (M.lfsr & 1u) ? 110 : -110;
    }
    return 0;
}

static void start_fx(sfx_t s)
{
    if (s >= SFX_COUNT) return;
    int slot = 0;
    for (int i = 0; i < NFX; i++) {
        if (!M.fx[i].seg) { slot = i; break; }
    }
    M.fx[slot].seg = FX[s];
    M.fx[slot].si = 0;
    M.fx[slot].n = 0;
    M.fx[slot].len = FX[s][0].ms * (SR / 1000);
    M.fx[slot].phase = 0;
}

static void mixer_task(void *arg)
{
    (void)arg;
    esp_codec_dev_handle_t spk = board_speaker();
    while (1) {
        /* Drain pending SFX requests */
        uint8_t req[8];
        int nr = 0;
        portENTER_CRITICAL(&s_mux);
        nr = s_nreq;
        for (int i = 0; i < nr; i++) req[i] = s_req[i];
        s_nreq = 0;
        portEXIT_CRITICAL(&s_mux);
        for (int i = 0; i < nr; i++) start_fx((sfx_t)req[i]);

        game_sound_t gs;
        game_sound(&gs);
        if (gs.bgm != M.cur_bgm) {
            M.cur_bgm = gs.bgm;
            M.step_idx = 0;
            M.step_left = 0;
            M.song_done = false;
        }
        int gain = s_gain_q8;

        for (int i = 0; i < CHUNK; i++) {
            int32_t acc = 0;

            /* 4-Channel Chiptune BGM */
            if (gain > 0 && !gs.paused && M.cur_bgm > BGM_NONE &&
                M.cur_bgm < (uint8_t)(sizeof(SONGS) / sizeof(SONGS[0])) && !M.song_done) {
                const song_t *sg = &SONGS[M.cur_bgm];
                if (M.step_left <= 0 && sg->steps && sg->len > 0) {
                    int ms = gs.hurry ? (sg->step_ms * 3) / 4 : sg->step_ms;
                    M.step_left = ms * (SR / 1000);
                    const step_t *st = &sg->steps[M.step_idx];
                    if (st->drum) {
                        M.drum_kind = st->drum;
                        M.drum_left = (st->drum == 3 ? 18 : 42) * (SR / 1000);
                        M.drum_ph = 0;
                    }
                    M.step_idx++;
                    if (M.step_idx >= sg->len) {
                        if (sg->loop) M.step_idx = 0;
                        else M.song_done = true;
                    }
                }
                if (sg->steps && sg->len > 0) {
                    int idx = (M.step_idx + sg->len - 1) % sg->len;
                    const step_t *st = &sg->steps[idx];
                    uint16_t fl = midi_hz(st->lead);
                    uint16_t fh = midi_hz(st->harm);
                    uint16_t fb = midi_hz(st->bass);
                    if (fl) {
                        M.ph_lead += (uint32_t)(((uint64_t)fl << 32) / SR);
                        acc += wave_sample(W_SQ25, M.ph_lead) * 14;
                    }
                    if (fh) {
                        M.ph_harm += (uint32_t)(((uint64_t)fh << 32) / SR);
                        acc += wave_sample(W_SQ50, M.ph_harm) * 8;
                    }
                    if (fb) {
                        M.ph_bass += (uint32_t)(((uint64_t)fb << 32) / SR);
                        acc += wave_sample(W_TRI, M.ph_bass) * 16;
                    }
                    if (M.drum_left > 0) {
                        M.drum_left--;
                        if (M.drum_kind == 1) {
                            M.drum_ph += (uint32_t)(((uint64_t)(55 + (M.drum_left >> 4)) << 32) / SR);
                            acc += wave_sample(W_TRI, M.drum_ph) * 18;
                        } else if (M.drum_kind == 2) {
                            acc += wave_sample(W_NOISE, 0) * 12;
                        } else {
                            acc += wave_sample(W_NOISE, 0) * 5;
                        }
                    }
                }
                if (M.step_left > 0) M.step_left--;
            }

            /* 5-Channel Arcade SFX Mixer */
            for (int c = 0; c < NFX; c++) {
                fx_ch_t *ch = &M.fx[c];
                if (!ch->seg) continue;
                const seg_t *sg = &ch->seg[ch->si];
                if (sg->ms == 0) { ch->seg = NULL; continue; }
                uint32_t f = sg->f0 + (uint32_t)(((int32_t)(sg->f1 - sg->f0) * ch->n) / (ch->len > 0 ? ch->len : 1));
                ch->phase += (uint32_t)(((uint64_t)f << 32) / SR);
                if (sg->wave != W_REST) {
                    acc += (wave_sample(sg->wave, ch->phase) * (int32_t)sg->vol) >> 2;
                }
                ch->n++;
                if (ch->n >= ch->len) {
                    ch->si++;
                    if (ch->si >= 5 || ch->seg[ch->si].ms == 0) {
                        ch->seg = NULL;
                    } else {
                        ch->n = 0;
                        ch->len = ch->seg[ch->si].ms * (SR / 1000);
                    }
                }
            }

            acc = (acc * gain) >> 8;
            if (acc > 28000) acc = 28000;
            if (acc < -28000) acc = -28000;
            s_out[i * 2] = (int16_t)acc;
            s_out[i * 2 + 1] = (int16_t)acc;
        }
        if (spk) esp_codec_dev_write(spk, s_out, sizeof(s_out));
        else vTaskDelay(pdMS_TO_TICKS(20));
    }
}

esp_err_t audio_init(void)
{
    xTaskCreatePinnedToCore(mixer_task, "audio", 3584, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "GigaWatt 4-channel chiptune mixer started");
    return ESP_OK;
}

void audio_sfx(sfx_t s)
{
    portENTER_CRITICAL(&s_mux);
    if (s_nreq < 8) s_req[s_nreq++] = (uint8_t)s;
    portEXIT_CRITICAL(&s_mux);
}

void audio_set_mode(int mode)
{
    /* 0=MUTE, 1=SFX ONLY (BGM muted via game_sound), 2=FULL */
    s_gain_q8 = (mode <= 0) ? 0 : 256;
}
