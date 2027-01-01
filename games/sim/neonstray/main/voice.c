// NEON STRAY — Offline ESP-SR MultiNet7 Hands-Free Voice Controller for Your Cat!
// Loads mn7_en straight from the shared 'model' partition (0x110000), uses pre-computed ARPAbet->MN7
// phonemes (saving 610 KB flash vs flite), cooperates cleanly with cart_voice PTT via external mic tap,
// and listens hands-free with adaptive room noise floor & echo guard!
#include "voice.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "board.h"
#include "cart_voice.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"
#include "model_path.h"

static const char *TAG = "voice";

/* Stub replaces 610 KB flite lexicon since all cat command phonemes are pre-computed below! */
char *flite_g2p(const char *graphemes, int map_phonemes)
{
    (void)graphemes; (void)map_phonemes;
    return NULL;
}

typedef struct {
    voice_cmd_t cmd;
    const char *phrase;
    const char *phonemes;
} cat_phrase_t;

/* 62 natural spoken cat commands mapped to exact ESP-SR MultiNet7 English phoneme alphabet! */
static const cat_phrase_t CAT_PHRASES[] = {
    /* Directional movement (isometric screen-relative!) */
    {VCMD_LEFT,      "LEFT",         "LfFT"},
    {VCMD_LEFT,      "GO LEFT",      "Gb LfFT"},
    {VCMD_LEFT,      "WALK LEFT",    "WeK LfFT"},
    {VCMD_RIGHT,     "RIGHT",        "RiT"},
    {VCMD_RIGHT,     "GO RIGHT",     "Gb RiT"},
    {VCMD_RIGHT,     "WALK RIGHT",   "WeK RiT"},
    {VCMD_UP,        "GO UP",        "Gb cP"},
    {VCMD_UP,        "FORWARD",      "FeRWkD"},
    {VCMD_UP,        "GO FORWARD",   "Gb FeRWkD"},
    {VCMD_UP,        "WALK UP",      "WeK cP"},
    {VCMD_DOWN,      "GO DOWN",      "Gb DtN"},
    {VCMD_DOWN,      "GO BACK",      "Gb BaK"},
    {VCMD_DOWN,      "WALK BACK",    "WeK BaK"},
    {VCMD_DOWN,      "BACK",         "BaK"},

    /* Speed & Gaits (Walk -> Trot -> Gallop / Sneak) */
    {VCMD_RUN,       "RUN",          "RcN"},
    {VCMD_RUN,       "RUN FAST",     "RcN FaST"},
    {VCMD_RUN,       "SPRINT",       "SPRgNT"},
    {VCMD_RUN,       "FASTER",       "FaSTk"},
    {VCMD_RUN,       "ZOOM",         "ZoM"},
    {VCMD_WALK,      "WALK",         "WeK"},
    {VCMD_WALK,      "SLOW DOWN",    "SLb DtN"},
    {VCMD_WALK,      "SNEAK",        "SNmK"},
    {VCMD_WALK,      "STALK",        "STeK"},
    {VCMD_STOP,      "STOP",         "STnP"},
    {VCMD_STOP,      "STAY",         "STd"},
    {VCMD_STOP,      "WAIT",         "WdT"},
    {VCMD_COME,      "COME",         "KcM"},
    {VCMD_COME,      "COME HERE",    "KcM hmR"},
    {VCMD_COME,      "FOLLOW ME",    "FnLb Mm"},
    {VCMD_COME,      "HERE KITTY",   "hmR KgTm"},

    /* 3D Verticality (Stray contextual jumping up/down ledges!) */
    {VCMD_JUMP_UP,   "JUMP",         "qcMP"},
    {VCMD_JUMP_UP,   "JUMP UP",      "qcMP cP"},
    {VCMD_JUMP_UP,   "CLIMB",        "KLiM"},
    {VCMD_JUMP_UP,   "CLIMB UP",     "KLiM cP"},
    {VCMD_JUMP_UP,   "HOP UP",       "hnP cP"},
    {VCMD_JUMP_DOWN, "JUMP DOWN",    "qcMP DtN"},
    {VCMD_JUMP_DOWN, "GET DOWN",     "GfT DtN"},
    {VCMD_JUMP_DOWN, "CLIMB DOWN",   "KLiM DtN"},

    /* Iconic Stray Cat Actions & Social Interactions */
    {VCMD_MEOW,      "MEOW",         "Mmt"},
    {VCMD_MEOW,      "SAY HI",       "Sd hi"},
    {VCMD_MEOW,      "SPEAK",        "SPmK"},
    {VCMD_MEOW,      "CALL",         "KeL"},
    {VCMD_SLEEP,     "SLEEP",        "SLmP"},
    {VCMD_SLEEP,     "GO TO SLEEP",  "Gb To SLmP"},
    {VCMD_SLEEP,     "TAKE A NAP",   "TdK c NaP"},
    {VCMD_SLEEP,     "NAP",          "NaP"},
    {VCMD_SLEEP,     "REST",         "RfST"},
    {VCMD_WAKE,      "WAKE UP",      "WdK cP"},
    {VCMD_WAKE,      "GET UP",       "GfT cP"},
    {VCMD_WAKE,      "STRETCH",      "STRfp"},
    {VCMD_SIT,       "SIT",          "SgT"},
    {VCMD_SIT,       "SIT DOWN",     "SgT DtN"},
    {VCMD_GROOM,     "GROOM",        "GRoM"},
    {VCMD_GROOM,     "CLEAN",        "KLmN"},
    {VCMD_GROOM,     "WASH",         "Wns"},
    {VCMD_PLAY,      "PLAY",         "PLd"},
    {VCMD_PLAY,      "POUNCE",       "PtNS"},
    {VCMD_PLAY,      "CHASE",        "pdS"},
    {VCMD_PLAY,      "KNOCK",        "NnK"},
    {VCMD_SCRATCH,   "SCRATCH",      "SKRap"},
    {VCMD_SCRATCH,   "CLAW",         "KLe"},
    {VCMD_GREET,     "GREET",        "GRmT"},
    {VCMD_GREET,     "NUZZLE",       "NcZcL"},
    {VCMD_GREET,     "SAY HELLO",    "Sd hcLb"},
    {VCMD_GREET,     "FRIENDS",      "FRfNDZ"},
    {VCMD_EXPLORE,   "EXPLORE",      "gKSPLeR"},
    {VCMD_EXPLORE,   "ROAM",         "RbM"},
    {VCMD_EXPLORE,   "FREE",         "FRm"},
    {VCMD_EXPLORE,   "AUTO",         "eTb"},
    {VCMD_PRAISE,    "GOOD KITTY",   "GwD KgTm"},
    {VCMD_PRAISE,    "GOOD CAT",     "GwD KaT"},
    {VCMD_PRAISE,    "LOVE YOU",     "LcV Yo"},
};

#define PREROLL_FRAMES 10   /* 320 ms pre-roll so first syllable is never clipped */
#define VAD_ON_FRAMES   3   /* 96 ms clearly above ambient noise triggers listening */
#define VAD_SIL_FRAMES 13   /* 416 ms silence ends utterance */
#define VAD_MAX_FRAMES 85   /* 2.7 s max utterance */
#define FLUSH_FRAMES   34   /* up to ~1.1 s silence flush for MultiNet7 finalization */
#define MN_WINDOW_MS 6500

static volatile float s_level;
static volatile bool  s_ready;

float voice_mic_level(void) { return s_level; }
bool  voice_is_ready(void)  { return s_ready; }

static float frame_level(const int16_t *pcm, int n)
{
    double sq = 0.0;
    for (int i = 0; i < n; i++) {
        double v = (double)pcm[i] / 32768.0;
        sq += v * v;
    }
    float rms = (float)sqrt(sq / (double)(n > 0 ? n : 1));
    float db = 20.0f * log10f(rms + 1e-6f);
    float norm = (db + 60.0f) / 48.0f;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    return norm;
}

static void listen_task(void *arg)
{
    (void)arg;
    int64_t t0 = esp_timer_get_time();

    srmodel_list_t *models = esp_srmodel_init("model");
    char *name = models ? esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH) : NULL;
    if (!name) {
        ESP_LOGW(TAG, "no English MultiNet7 model in 'model' partition; touch-only mode");
        vTaskDelete(NULL);
        return;
    }
    const esp_mn_iface_t *mn = esp_mn_handle_from_name(name);
    model_iface_data_t *md = mn ? mn->create(name, MN_WINDOW_MS) : NULL;
    if (!md) {
        ESP_LOGE(TAG, "MultiNet7 create failed (internal=%u KB)",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        vTaskDelete(NULL);
        return;
    }

    int chunk = mn->get_samp_chunksize(md);
    esp_mn_commands_alloc((esp_mn_iface_t *)mn, md);
    esp_mn_commands_clear();
    int added = 0;
    for (int i = 0; i < (int)(sizeof(CAT_PHRASES) / sizeof(CAT_PHRASES[0])); i++) {
        if (esp_mn_commands_phoneme_add((int)CAT_PHRASES[i].cmd,
                                        CAT_PHRASES[i].phrase,
                                        CAT_PHRASES[i].phonemes) == ESP_OK) {
            added++;
        } else {
            ESP_LOGW(TAG, "rejected phrase '%s' (%s)", CAT_PHRASES[i].phrase, CAT_PHRASES[i].phonemes);
        }
    }
    esp_mn_error_t *err = esp_mn_commands_update();
    int rej = err ? err->num : 0;
    if (err) {
        for (int i = 0; i < err->num; i++) {
            ESP_LOGW(TAG, "MN7 update rejected '%s'", err->phrases[i]->string);
        }
    }
    ESP_LOGI(TAG, "MultiNet7 '%s' ready: %d/%d cat phrases (rej=%d), chunk=%d @ %d Hz, load=%lld ms, int=%u KB",
             name, added - rej, added, rej, chunk, mn->get_samp_rate(md),
             (long long)((esp_timer_get_time() - t0) / 1000),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));

    int16_t *stereo = heap_caps_malloc((size_t)chunk * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *mono   = heap_caps_malloc((size_t)chunk * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *zeros  = heap_caps_calloc((size_t)chunk, sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *pre    = heap_caps_malloc((size_t)PREROLL_FRAMES * chunk * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!stereo || !mono || !zeros || !pre) {
        ESP_LOGE(TAG, "voice buffer alloc failed");
        free(stereo); free(mono); free(zeros); free(pre);
        vTaskDelete(NULL);
        return;
    }

    /* Cooperate cleanly with shared watch-to-watch PTT voice (cart_voice taps our esp_codec_dev_read!) */
    cart_voice_mark_external_mic();
    esp_codec_dev_handle_t mic = board_mic();
    if (mic) esp_codec_dev_set_in_gain(mic, 36.0f);
    s_ready = true;

    enum { ST_IDLE = 0, ST_LISTEN } st = ST_IDLE;
    int pre_head = 0, pre_cnt = 0;
    int vad_on = 0, vad_sil = 0, frames = 0, echo_guard = 20;
    float noise_lv = 0.20f;

    while (1) {
        if (!mic || esp_codec_dev_read(mic, stereo, chunk * 2 * sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        /* Primary MIC1 cleanly avoids off-axis comb cancellation between opposite watch mics */
        for (int i = 0; i < chunk; i++) mono[i] = stereo[2 * i];

        float lv = frame_level(mono, chunk);
        bool spk_busy = audio_busy();
        /* Pause local cat ASR while user holds BOOT button for cross-watch walkie-talkie PTT! */
        bool ptt_held = board_boot_pressed();

        if (st == ST_IDLE) {
            s_level = spk_busy ? 0.0f : s_level + (lv - s_level) * 0.45f;
            if (spk_busy || ptt_held || !game_wants_voice()) {
                echo_guard = 14;
                vad_on = 0;
                pre_cnt = 0;
                continue;
            }
            memcpy(pre + pre_head * chunk, mono, (size_t)chunk * sizeof(int16_t));
            pre_head = (pre_head + 1) % PREROLL_FRAMES;
            if (pre_cnt < PREROLL_FRAMES) pre_cnt++;

            if (echo_guard > 0) {
                echo_guard--;
                vad_on = 0;
                continue;
            }
            if (lv < noise_lv + 0.12f) noise_lv += (lv - noise_lv) * 0.04f;
            if (noise_lv < 0.08f) noise_lv = 0.08f;
            if (noise_lv > 0.50f) noise_lv = 0.50f;
            float onset = noise_lv + 0.16f;
            if (onset < 0.32f) onset = 0.32f;

            if (lv > onset) vad_on++;
            else vad_on = 0;

            if (vad_on >= VAD_ON_FRAMES) {
                vad_on = 0;
                vad_sil = 0;
                frames = 0;
                mn->clean(md);
                int start = (pre_head - pre_cnt + PREROLL_FRAMES) % PREROLL_FRAMES;
                for (int i = 0; i < pre_cnt; i++) {
                    mn->detect(md, pre + ((start + i) % PREROLL_FRAMES) * chunk);
                }
                game_post_simple(EV_LISTEN_START, 0, 0);
                st = ST_LISTEN;
            }
        } else {
            s_level = lv;
            frames++;
            if (ptt_held || !game_wants_voice()) {
                game_post_simple(EV_LISTEN_END, 0, 0);
                st = ST_IDLE;
                echo_guard = 10;
                continue;
            }
            float sil_th = noise_lv + 0.10f;
            if (sil_th < 0.25f) sil_th = 0.25f;
            if (lv < sil_th) vad_sil++;
            else vad_sil = 0;

            esp_mn_state_t ms = mn->detect(md, mono);
            bool end_utt = (frames >= 7 && vad_sil >= VAD_SIL_FRAMES) || frames >= VAD_MAX_FRAMES;

            if (ms == ESP_MN_STATE_DETECTING && end_utt) {
                for (int i = 0; i < FLUSH_FRAMES && ms == ESP_MN_STATE_DETECTING; i++) {
                    ms = mn->detect(md, zeros);
                }
            }
            if (ms == ESP_MN_STATE_DETECTED) {
                esp_mn_results_t *res = mn->get_results(md);
                if (res && res->num > 0 && res->prob[0] >= 0.38f) {
                    int cmd = res->command_id[0];
                    int conf = (int)(res->prob[0] * 100.0f);
                    ESP_LOGI(TAG, "HEARD '%s' -> cmd=%d (%s, p=%d%%)",
                             res->string ? res->string : "?", cmd, voice_cmd_label((voice_cmd_t)cmd), conf);
                    game_post_simple(EV_VOICE_CMD, cmd, conf);
                }
                game_post_simple(EV_LISTEN_END, 0, 0);
                st = ST_IDLE;
                echo_guard = 12;
                pre_cnt = 0;
            } else if (ms == ESP_MN_STATE_TIMEOUT || end_utt) {
                game_post_simple(EV_LISTEN_END, 0, 0);
                st = ST_IDLE;
                echo_guard = 8;
                pre_cnt = 0;
            }
        }
    }
}

esp_err_t voice_start(void)
{
    if (!board_mic()) return ESP_ERR_INVALID_STATE;
    BaseType_t ok = xTaskCreatePinnedToCore(listen_task, "listen", 8192, NULL, 4, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
