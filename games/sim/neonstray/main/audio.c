// NEON STRAY — 16 kHz ES8311 Procedural Feline Voice & Cyberpunk Alley Sound Synthesizer.
// Synthesizes distinct formant-swept cat meows per cat, soft rhythmic purring, trills, claw scratches,
// soft paw pads, jump/land thuds, and metallic neon-can clatter!
#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "audio";
#define SR    16000
#define CHUNK 256

static volatile uint32_t s_pending_mask;
static volatile bool     s_sound_on = true;
static volatile bool     s_busy;
static TaskHandle_t      s_task;

typedef struct {
    bool     active;
    sfx_t    id;
    float    t, dur;
    float    ph1, ph2, ph3;
    float    f0, f1;
    uint32_t rng;
} voice_snd_t;

static voice_snd_t s_v[4];

static float frand(uint32_t *st)
{
    *st = (*st) * 1664525u + 1013904223u;
    return (float)((int32_t)(*st >> 16) - 32768) / 32768.0f;
}

static void start_voice(sfx_t id)
{
    int slot = 0;
    for (int i = 0; i < 4; i++) {
        if (!s_v[i].active) { slot = i; break; }
        if (s_v[i].t > s_v[slot].t) slot = i;
    }
    voice_snd_t *v = &s_v[slot];
    memset(v, 0, sizeof(*v));
    v->active = true;
    v->id = id;
    v->rng = 0x12345678u ^ ((uint32_t)id * 0x9E3779B9u);

    switch (id) {
    case SFX_MEOW_RUSTY:  v->dur = 0.44f; v->f0 = 540.0f; v->f1 = 760.0f; break;
    case SFX_MEOW_MOCHI:  v->dur = 0.38f; v->f0 = 660.0f; v->f1 = 890.0f; break;
    case SFX_MEOW_SHADOW: v->dur = 0.42f; v->f0 = 430.0f; v->f1 = 610.0f; break;
    case SFX_MEOW_BLUE:   v->dur = 0.46f; v->f0 = 480.0f; v->f1 = 640.0f; break;
    case SFX_MEOW_CREAM:  v->dur = 0.36f; v->f0 = 720.0f; v->f1 = 980.0f; break;
    case SFX_CHIRP:       v->dur = 0.22f; v->f0 = 580.0f; v->f1 = 1040.0f; break;
    case SFX_PURR:        v->dur = 0.65f; v->f0 = 26.0f;  v->f1 = 26.0f; break;
    case SFX_PAW:         v->dur = 0.045f; v->f0 = 180.0f; v->f1 = 90.0f; break;
    case SFX_JUMP:        v->dur = 0.14f; v->f0 = 220.0f; v->f1 = 520.0f; break;
    case SFX_LAND:        v->dur = 0.09f; v->f0 = 150.0f; v->f1 = 65.0f; break;
    case SFX_SCRATCH:     v->dur = 0.14f; v->f0 = 1400.0f; v->f1 = 900.0f; break;
    case SFX_CLATTER:     v->dur = 0.26f; v->f0 = 1180.0f; v->f1 = 1690.0f; break;
    case SFX_HEART:       v->dur = 0.28f; v->f0 = 660.0f; v->f1 = 990.0f; break;
    case SFX_CMD_OK:      v->dur = 0.16f; v->f0 = 520.0f; v->f1 = 780.0f; break;
    case SFX_TAP:         v->dur = 0.06f; v->f0 = 640.0f; v->f1 = 820.0f; break;
    default: v->active = false; break;
    }
}

static float sample_voice(voice_snd_t *v)
{
    float u = v->t / (v->dur + 1e-5f);
    if (u >= 1.0f) { v->active = false; return 0.0f; }

    const float two_pi = 6.2831853f;
    float s = 0.0f;

    if (v->id >= SFX_MEOW_RUSTY && v->id <= SFX_MEOW_CREAM) {
        /* Realistic feline meow contour: rapid rise ("me-") -> warm peak ("-ee-") -> gentle fall ("-ow") */
        float pitch_env = (u < 0.28f) ? (u / 0.28f) : (1.0f - (u - 0.28f) * 0.72f);
        float freq = v->f0 + (v->f1 - v->f0) * pitch_env + sinf(u * 38.0f) * 14.0f;
        float amp = sinf(u * 3.1415926f);
        amp = powf(amp, 0.75f);
        v->ph1 += freq / (float)SR;
        v->ph2 += (freq * 2.0f) / (float)SR;
        v->ph3 += (freq * 3.0f) / (float)SR;
        /* Nasal feline harmonics + subtle breathy air */
        s = (0.58f * sinf(v->ph1 * two_pi) +
             0.32f * sinf(v->ph2 * two_pi) +
             0.16f * sinf(v->ph3 * two_pi) +
             0.05f * frand(&v->rng)) * amp * 0.42f;
    } else if (v->id == SFX_CHIRP) {
        /* Adorable feline greeting trill ("mrrp!") */
        float freq = v->f0 + (v->f1 - v->f0) * (u * u);
        float trill = 0.72f + 0.28f * sinf(u * 85.0f);
        v->ph1 += freq / (float)SR;
        v->ph2 += (freq * 2.0f) / (float)SR;
        s = (0.7f * sinf(v->ph1 * two_pi) + 0.25f * sinf(v->ph2 * two_pi)) * trill * sinf(u * 3.14159f) * 0.34f;
    } else if (v->id == SFX_PURR) {
        /* Soft 26 Hz feline purr rumble */
        float env = sinf(u * 3.14159f);
        v->ph1 += 26.0f / (float)SR;
        v->ph2 += 52.0f / (float)SR;
        float mod = 0.5f + 0.5f * sinf(v->ph1 * two_pi);
        s = (0.55f * sinf(v->ph2 * two_pi) + 0.45f * frand(&v->rng) * 0.35f) * mod * env * 0.20f;
    } else if (v->id == SFX_SCRATCH) {
        float env = (1.0f - u) * (0.5f + 0.5f * sinf(u * 55.0f));
        s = frand(&v->rng) * env * 0.24f;
    } else if (v->id == SFX_CLATTER) {
        /* Metallic aluminum soda can bounce clatter */
        float env = expf(-u * 6.5f);
        v->ph1 += v->f0 / (float)SR;
        v->ph2 += v->f1 / (float)SR;
        v->ph3 += (v->f0 * 2.31f) / (float)SR;
        s = (0.45f * sinf(v->ph1 * two_pi) + 0.35f * sinf(v->ph2 * two_pi) + 0.25f * sinf(v->ph3 * two_pi)) * env * 0.32f;
    } else if (v->id == SFX_PAW || v->id == SFX_LAND) {
        float freq = v->f0 + (v->f1 - v->f0) * u;
        v->ph1 += freq / (float)SR;
        s = (sinf(v->ph1 * two_pi) * 0.7f + frand(&v->rng) * 0.3f) * (1.0f - u) * (v->id == SFX_LAND ? 0.26f : 0.10f);
    } else {
        float freq = (v->id == SFX_HEART || v->id == SFX_CMD_OK)
                   ? ((u < 0.48f) ? v->f0 : v->f1)
                   : (v->f0 + (v->f1 - v->f0) * u);
        v->ph1 += freq / (float)SR;
        s = sinf(v->ph1 * two_pi) * sinf(u * 3.14159f) * 0.24f;
    }

    v->t += 1.0f / (float)SR;
    return s;
}

static void mixer_task(void *arg)
{
    (void)arg;
    int16_t *buf = heap_caps_malloc(CHUNK * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    if (!buf) { vTaskDelete(NULL); return; }
    esp_codec_dev_handle_t spk = board_speaker();
    int quiet_chunks = 0;

    while (1) {
        uint32_t m = __atomic_exchange_n(&s_pending_mask, 0, __ATOMIC_ACQ_REL);
        if (m && s_sound_on) {
            for (int i = 0; i < SFX_COUNT && i < 32; i++) {
                if (m & (1u << i)) start_voice((sfx_t)i);
            }
        }
        bool any = false;
        for (int i = 0; i < 4; i++) if (s_v[i].active) any = true;
        if (!any) {
            if (quiet_chunks < 2) {
                memset(buf, 0, CHUNK * 2 * sizeof(int16_t));
                if (spk) esp_codec_dev_write(spk, buf, CHUNK * 4);
                quiet_chunks++;
            } else {
                s_busy = false;
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60));
            }
            continue;
        }
        s_busy = true;
        quiet_chunks = 0;
        for (int i = 0; i < CHUNK; i++) {
            float acc = 0.0f;
            for (int k = 0; k < 4; k++) {
                if (s_v[k].active) acc += sample_voice(&s_v[k]);
            }
            if (acc > 0.95f) acc = 0.95f; else if (acc < -0.95f) acc = -0.95f;
            int16_t v16 = (int16_t)(acc * 26000.0f);
            buf[2 * i]     = v16;
            buf[2 * i + 1] = v16;
        }
        if (spk) esp_codec_dev_write(spk, buf, CHUNK * 4);
    }
}

esp_err_t audio_init(void)
{
    if (!board_speaker()) return ESP_ERR_INVALID_STATE;
    board_set_volume(78);
    xTaskCreatePinnedToCore(mixer_task, "audio", 3072, NULL, 5, &s_task, 0);
    ESP_LOGI(TAG, "feline synth mixer ready (16 kHz ES8311)");
    return ESP_OK;
}

void audio_play(sfx_t id)
{
    if (!s_sound_on || id >= SFX_COUNT) return;
    __atomic_fetch_or(&s_pending_mask, (1u << (unsigned)id), __ATOMIC_RELEASE);
    if (s_task) xTaskNotifyGive(s_task);
}

void audio_set_sound(bool on) { s_sound_on = on; }
bool audio_busy(void) { return s_busy; }
