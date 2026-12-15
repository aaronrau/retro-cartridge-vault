#include "voice.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "console.h"
#include "dialog.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"
#include "audio.h"
#include "game.h"
#include "s2i.h"

static const char *TAG = "voice";

#define PREROLL_FRAMES 18     /* 18 x 32 ms = 576 ms: pre-roll before button hold engages */
#define PASSIVE_PRE    10     /* 10 x 32 ms = 320 ms: pre-roll for automatic passive VAD onset */
#define HOLD_FRAMES    5      /* BOOT held 160 ms = talking (a shorter press is a tap, sense.c) */
#define VAD_ON_FRAMES  3      /* 96 ms clearly above ambient noise floor triggers passive listen */
#define VAD_SIL_FRAMES 14     /* 448 ms of silence ends a passive utterance */
#define VAD_MAX_FRAMES 95     /* 3.0 s max passive utterance (caps constant TV/music) */
#define BLOW_FRAMES    12     /* 384 ms of loud, unbroken sound with nobody holding BOOT */
#define BLOW_LEVEL     0.8f   /* about -22 dBFS */
#define SPEECH_LEVEL   0.28f  /* about -46.5 dBFS: picks up normal arm's-length speaking */
#define S2I_FALLBACK   0.45f  /* MultiNet heard nothing: solid s2i guess beats unknown */
#define TAIL_FRAMES    2      /* 64 ms more audio after the 64 ms release debounce */
#define FLUSH_FRAMES   40     /* up to 1.28 s of silence to make MultiNet decide */
#define MN_WINDOW_MS   8000   /* longest utterance per press */

#define INJ_MAX        (16000 * 5)   /* loopback test: up to 5 s of synthesized speech */

static const esp_mn_iface_t *mn;
static model_iface_data_t *md;
static int chunk;
static int16_t *s_inj;
static int s_inj_len, s_inj_pos;
static volatile bool s_inj_req;
static char s_inj_text[128];
static volatile int s_loader_req = -1;
static volatile int s_flush_noise;      /* 0 = flush with digital silence, else noise amplitude */
static volatile bool s_peek;            /* log get_results() during the flush (experiment) */
static volatile int s_s2i_mode = VOICE_S2I_HYBRID;
static int16_t *s_pc;                   /* PCM streamed from the PC (console "pcm") */
static volatile int s_pc_len;
static int16_t *s_rec;                  /* mic recording for the PC (console "rec") */
static volatile int s_rec_len, s_rec_want;
static int16_t *s_parrot;               /* the last utterance, for the parrot */
static volatile int s_parrot_len;
static volatile float s_level;          /* room loudness 0..1 (0 while Chomp makes sound) */
static int s_utt_ms;
static float s_utt_db;

float voice_mic_level(void) { return s_level; }
void voice_parrot(void) { if (s_parrot_len) audio_parrot(s_parrot, s_parrot_len); }

/* MultiNet's text-to-phoneme path (esp_mn_commands_add/_modify) links a 610 KB English lexicon
 * (flite). Chomp only registers phonemes computed on the PC, so this stub replaces it. */
char *flite_g2p(const char *graphemes, int map_phonemes)
{
    ESP_LOGE(TAG, "on-device G2P is not linked; add phrases with phonemes (tools/compile_dialog.py)");
    return NULL;
}

void voice_set_s2i_mode(int mode) { s_s2i_mode = mode; }

int16_t *voice_pcm_buffer(int *max) { *max = INJ_MAX; return s_pc; }
void voice_pcm_play(int n) { s_pc_len = n; }

const int16_t *voice_rec(int ms, int *n)
{
    if (ms > 0) {                          /* start: the listen task fills s_rec */
        s_rec_len = 0;
        s_rec_want = ms * 16 > INJ_MAX ? INJ_MAX : ms * 16;
        return NULL;
    }
    *n = s_rec_len;
    return s_rec_want == 0 ? s_rec : NULL;
}

void voice_set_flush(int noise_amp, bool peek)
{
    s_flush_noise = noise_amp;
    s_peek = peek;   /* off by default */
}

void voice_inject(const char *text)
{
    strlcpy(s_inj_text, text, sizeof(s_inj_text));
    s_inj_req = true;
}

void voice_set_loader(int mode) { s_loader_req = mode; }

static int register_phrases(void)
{
    esp_mn_commands_alloc((esp_mn_iface_t *)mn, md);
    esp_mn_commands_clear();
    int added = 0;
    for (int i = 0; i < dialog_intent_count(); i++) {
        for (int j = 0; j < dialog_phrase_count(i); j++) {
            /* Phonemes come from the PC (tools/compile_dialog.py): the on-device G2P crashed. */
            const char *ph = dialog_phrase_phonemes(i, j);
            if (ph && esp_mn_commands_phoneme_add(i + 1, dialog_phrase(i, j), ph) == ESP_OK) added++;
            else ESP_LOGW(TAG, "could not add \"%s\" (%s)", dialog_phrase(i, j), ph ? ph : "no phonemes");
        }
    }
    esp_mn_error_t *err = esp_mn_commands_update();
    if (err) {
        for (int i = 0; i < err->num; i++) {
            ESP_LOGW(TAG, "MultiNet rejected \"%s\"", err->phrases[i]->string);
        }
    }
    return added - (err ? err->num : 0);
}

/* ESP_MN_LOAD_FROM_PSRAM / _PSRAM_FLASH / _FLASH: where MultiNet keeps its weights. */
static void set_loader(int mode)
{
    if (!mn->switch_loader_mode) {   /* NULL for mn7_en in esp-sr 2.6.2: calling it jumps to 0 */
        ESP_LOGW(TAG, "this MultiNet build has no loader modes (weights are already copied to PSRAM)");
        return;
    }
    int64_t t0 = esp_timer_get_time();
    model_iface_data_t *nmd = mn->switch_loader_mode(md, (esp_mn_loader_mode_t)mode);
    if (!nmd) {
        ESP_LOGE(TAG, "switch to loader mode %d failed", mode);
        return;
    }
    md = nmd;
    esp_mn_commands_free();
    int n = register_phrases();
    ESP_LOGI(TAG, "loader mode %d: %d phrases, switched in %lld ms; PSRAM free %u KB, internal %u KB (min %u KB)",
             mode, n, (esp_timer_get_time() - t0) / 1000, heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024, heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
}

/* Which phrase of an intent was heard. MultiNet's phrase_id just repeats command_id; the top
 * hypothesis' phonemes are in results->string, so match those against our phoneme table. */
static const char *heard_phrase(int intent, const char *phon)
{
    char key[96];
    while (phon && *phon == ' ') phon++;
    strlcpy(key, phon ? phon : "", sizeof(key));
    for (int k = strlen(key) - 1; k >= 0 && key[k] == ' '; k--) key[k] = 0;
    for (int j = 0; j < dialog_phrase_count(intent); j++) {
        if (!strcmp(dialog_phrase_phonemes(intent, j), key)) return dialog_phrase(intent, j);
    }
    return dialog_phrase(intent, 0);
}

/* Answer from the speech-to-intent model. It knows the intent, not which of its phrases was said. */
static void respond_s2i(const s2i_result_t *r)
{
    dialog_cand_t c[S2I_TOPK];
    for (int i = 0; i < r->n; i++) {
        c[i].intent = r->intent[i];
        c[i].prob = r->prob[i];
        c[i].phrase = dialog_phrase(r->intent[i], 0);
    }
    dialog_result_t res;
    dialog_handle(c, r->n, &res);
    game_speech(res.intent, res.prob, res.heard, res.reply, s_utt_ms, s_utt_db);
}

static void log_s2i(const s2i_result_t *r, int64_t t_release)
{
    ESP_LOGI(TAG, "s2i: %s p=%.3f (2nd %s %.3f, 3rd %s, unknown %.3f) %s; inference %.1f ms, ready %lld ms after release",
             r->n ? dialog_intent_name(r->intent[0]) : "-", r->n ? r->prob[0] : 0.0f,
             r->n > 1 ? dialog_intent_name(r->intent[1]) : "-", r->n > 1 ? r->prob[1] : 0.0f,
             r->n > 2 ? dialog_intent_name(r->intent[2]) : "-", r->unknown,
             r->confident ? "CONFIDENT" : "unsure", r->infer_ms, (esp_timer_get_time() - t_release) / 1000);
}

static void respond(const esp_mn_results_t *r)
{
    dialog_cand_t c[ESP_MN_RESULT_MAX_NUM];
    int n = 0;
    for (int i = 0; r && i < r->num && i < ESP_MN_RESULT_MAX_NUM; i++) {
        int intent = r->command_id[i] - 1;
        if (intent < 0 || intent >= dialog_intent_count()) continue;
        c[n].intent = intent;
        c[n].prob = r->prob[i];
        c[n].phrase = heard_phrase(intent, i == 0 ? r->string : NULL);
        ESP_LOGI(TAG, "  #%d \"%s\" (cmd %d) p=%.3f", i, c[n].phrase, r->command_id[i], r->prob[i]);
        n++;
    }
    if (r) ESP_LOGI(TAG, "  phonemes \"%s\"", r->string);
    dialog_result_t res;
    dialog_handle(c, n, &res);
    game_speech(res.intent, res.prob, res.heard, res.reply, s_utt_ms, s_utt_db);
}

static float level_of(const int16_t *x, int n, int16_t *peak)
{
    float acc = 0;
    int16_t pk = 0;
    for (int i = 0; i < n; i++) {
        acc += (float)x[i] * x[i];
        int16_t a = x[i] < 0 ? -x[i] : x[i];
        if (a > pk) pk = a;
    }
    *peak = pk;
    float rms = sqrtf(acc / n);
    /* map -60 dBFS..-12 dBFS to 0..1 for the listening ring */
    float db = 20.0f * log10f(rms / 32768.0f + 1e-9f);
    float v = (db + 60.0f) / 48.0f;
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

static void listen_task(void *arg)
{
    /* 1. Load MultiNet7 from the "model" partition and register the dialog phrases. */
    int64_t t0 = esp_timer_get_time();
    srmodel_list_t *models = esp_srmodel_init("model");
    char *name = models ? esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH) : NULL;
    if (!name) {
        ESP_LOGE(TAG, "no English MultiNet model in the 'model' partition (was it flashed?)");
        vTaskDelete(NULL);
    }
    mn = esp_mn_handle_from_name(name);
    ESP_LOGI(TAG, "before create: internal free %u KB (min %u KB)", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
    md = mn->create(name, MN_WINDOW_MS);
    ESP_LOGI(TAG, "after create: internal free %u KB (min %u KB)", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
    chunk = mn->get_samp_chunksize(md);
    int nph = register_phrases();
    ESP_LOGI(TAG, "after phrases: internal free %u KB (min %u KB), largest block %u KB",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024, heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024);
    ESP_LOGI(TAG, "model %s ready: %d phrases, chunk %d samples @ %d Hz, load %lld ms, free PSRAM %u KB, internal %u KB",
             name, nph, chunk, mn->get_samp_rate(md), (esp_timer_get_time() - t0) / 1000,
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    int16_t *stereo = heap_caps_malloc(chunk * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *mono = heap_caps_malloc(chunk * sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *zeros = heap_caps_calloc(chunk, sizeof(int16_t), MALLOC_CAP_INTERNAL);
    int16_t *pre = heap_caps_malloc(PREROLL_FRAMES * chunk * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_inj = heap_caps_malloc(INJ_MAX * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_pc = heap_caps_malloc(INJ_MAX * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_rec = heap_caps_malloc(INJ_MAX * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_parrot = heap_caps_malloc(INJ_MAX * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    assert(stereo && mono && zeros && pre && s_inj && s_pc && s_rec && s_parrot);
    if (s2i_init() != ESP_OK) ESP_LOGW(TAG, "speech-to-intent model unavailable: MultiNet only");
    int pre_head = 0, pre_count = 0;

    /* 2. Listen. (The game greets.) */
    enum { IDLE, LISTEN, WAIT_RELEASE } st = IDLE;
    int held = 0, released = 0, frames = 0, flush = 0, blow = 0, blow_cool = 0, loud = 0;
    int vad_on = 0, vad_sil = 0, echo_guard = 25;   /* wait ~800 ms after boot/speech before passive VAD */
    float noise_lv = 0.20f;
    bool end_posted = false, passive = false;
    int64_t det_us = 0, det_max = 0, t_release = 0;
    int16_t peak_max = 0;
    esp_codec_dev_handle_t mic = board_mic();
    if (mic) {
        esp_codec_dev_set_in_gain(mic, 36.0f);   /* +6 dB sensitivity for natural arm's-length voice */
        ESP_LOGI(TAG, "mic gain boosted to 36 dB");
    }

    /* 3. Main loop: one 32 ms frame per iteration. */
    while (1) {
        if (esp_codec_dev_read(mic, stereo, chunk * 2 * sizeof(int16_t)) != ESP_CODEC_DEV_OK) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        for (int i = 0; i < chunk; i++) {
            mono[i] = (int16_t)(((int32_t)stereo[2 * i] + stereo[2 * i + 1]) / 2);   /* MIC1 + MIC2 */
        }
        if (st == IDLE && s_loader_req >= 0) {
            set_loader(s_loader_req);
            s_loader_req = -1;
        }
        if (s_rec_want > 0) {                                       /* console "rec": raw mic to the PC */
            int n = s_rec_want - s_rec_len < chunk ? s_rec_want - s_rec_len : chunk;
            memcpy(s_rec + s_rec_len, mono, n * sizeof(int16_t));
            s_rec_len += n;
            if (s_rec_len >= s_rec_want) s_rec_want = 0;
        }
        if (st == IDLE && s_pc_len > 0 && !audio_busy() && s_inj_pos >= s_inj_len) {
            /* PC audio (console "pcm"): Piper voices, recordings, ... through the press path. */
            memcpy(s_inj, s_pc, s_pc_len * sizeof(int16_t));
            s_inj_len = s_pc_len;
            s_inj_pos = 0;
            s_pc_len = 0;
            ESP_LOGI(TAG, "pc audio: %d ms", s_inj_len / 16);
        }
        if (st == IDLE && s_inj_req && !audio_busy() && s_inj_pos >= s_inj_len) {
            /* Loopback test: SAM speech goes straight into the recognizer as if spoken with the
             * button held, through exactly the same press/release path as the microphone. */
            s_inj_req = false;
            int64_t t = esp_timer_get_time();
            s_inj_len = audio_render_mono16k(s_inj_text, s_inj, INJ_MAX);
            for (int i = 0; i < s_inj_len; i++) s_inj[i] /= 4;      /* about a close-talking mic level */
            s_inj_pos = 0;
            ESP_LOGI(TAG, "loopback \"%s\": %d ms of SAM speech (rendered in %lld us)", s_inj_text,
                     s_inj_len / 16, esp_timer_get_time() - t);
        }
        bool injecting = s_inj_pos < s_inj_len;
        if (injecting) {
            int n = s_inj_len - s_inj_pos < chunk ? s_inj_len - s_inj_pos : chunk;
            memcpy(mono, s_inj + s_inj_pos, n * sizeof(int16_t));
            memset(mono + n, 0, (chunk - n) * sizeof(int16_t));
            s_inj_pos += chunk;
        }
        bool pressed = injecting || board_boot_pressed() || console_virtual_press();
        held = pressed ? held + 1 : 0;
        released = pressed ? 0 : released + 1;

        switch (st) {
        case IDLE: {
            static int tick;
            static bool busy_in_hold;
            int16_t pk;
            float lv = level_of(mono, chunk, &pk);
            bool busy = audio_busy();
            s_level = busy ? 0 : s_level + (lv - s_level) * 0.5f;
            if (++tick % 30 == 0) console_report_mic_db(lv * 48.0f - 60.0f);
            /* blowing on the mic (active when manual button-only mode) */
            if (blow_cool > 0) blow_cool--;
            bool allow_passive = game_wants_passive();
            if (!allow_passive) {
                blow = !pressed && !busy && lv > BLOW_LEVEL ? blow + 1 : 0;
                if (blow >= BLOW_FRAMES && !blow_cool) {
                    game_post_simple(EV_BLOW, 0, 0);
                    ESP_LOGI(TAG, "blow");
                    blow = 0;
                    blow_cool = 60;
                }
            } else {
                blow = 0;
            }
            /* Echo-immunity & adaptive room noise floor for always-on passive listening */
            if (busy) {
                echo_guard = 16;   /* 512 ms after Chomp stops speaking so room reverb never self-triggers */
                vad_on = 0;
                pre_count = 0;
            } else {
                memcpy(pre + pre_head * chunk, mono, chunk * sizeof(int16_t));
                pre_head = (pre_head + 1) % PREROLL_FRAMES;
                if (pre_count < PREROLL_FRAMES) pre_count++;
                if (echo_guard > 0) {
                    echo_guard--;
                    vad_on = 0;
                } else if (!pressed) {
                    if (lv < noise_lv + 0.12f) noise_lv += (lv - noise_lv) * 0.04f;
                    if (noise_lv < 0.08f) noise_lv = 0.08f;
                    if (noise_lv > 0.50f) noise_lv = 0.50f;
                    float onset = noise_lv + 0.17f;
                    if (onset < 0.34f) onset = 0.34f;
                    if (allow_passive && lv > onset) vad_on++;
                    else vad_on = 0;
                } else {
                    vad_on = 0;
                }
            }
            if (held == 1) busy_in_hold = busy;
            else if (held > 1) busy_in_hold |= busy;
            bool manual_start = (held >= HOLD_FRAMES && game_wants_listen());
            bool passive_start = (!manual_start && vad_on >= VAD_ON_FRAMES && allow_passive && !busy && echo_guard == 0);
            if (manual_start || passive_start) {
                passive = passive_start;
                vad_on = 0;
                vad_sil = 0;
                int use_pre = pre_count;
                if (passive && use_pre > PASSIVE_PRE) use_pre = PASSIVE_PRE;
                /* Chomp was making noise during manual press: keep only frames since the press */
                if (!passive && busy_in_hold && use_pre > held) use_pre = held;
                audio_set_listening(true);
                audio_parrot(NULL, 0);
                game_post_simple(EV_LISTEN_START, passive ? 1 : 0, 0);
                mn->clean(md);
                s2i_reset();
                int start = (pre_head - use_pre + PREROLL_FRAMES) % PREROLL_FRAMES;
                s_parrot_len = 0;
                for (int i = 0; i < use_pre; i++) {
                    const int16_t *f = pre + ((start + i) % PREROLL_FRAMES) * chunk;
                    mn->detect(md, (int16_t *)f);
                    s2i_push(f, chunk);
                    memcpy(s_parrot + s_parrot_len, f, chunk * sizeof(int16_t));
                    s_parrot_len += chunk;
                }
                if (passive) ESP_LOGI(TAG, "passive VAD start (lv=%.2f noise=%.2f)", lv, noise_lv);
                frames = 0;
                loud = 0;
                peak_max = 0;
                det_us = det_max = t_release = 0;
                flush = 0;
                end_posted = false;
                st = LISTEN;
            }
            break;
        }

        case LISTEN: {
            int16_t pk;
            float lv = level_of(mono, chunk, &pk);
            s_level = lv;
            loud += lv > SPEECH_LEVEL;
            if (pk > peak_max) peak_max = pk;
            frames++;
            /* If user presses BOOT mid-passive-utterance, upgrade seamlessly to manual push-to-talk! */
            if (passive && held >= HOLD_FRAMES) {
                passive = false;
                game_post_simple(EV_LISTEN_START, 0, 0);
            }
            if (passive) {
                float sil_th = noise_lv + 0.10f;
                if (sil_th < 0.26f) sil_th = 0.26f;
                if (lv < sil_th) vad_sil++;
                else vad_sil = 0;
            }
            if (s_parrot_len + chunk <= INJ_MAX) {
                memcpy(s_parrot + s_parrot_len, mono, chunk * sizeof(int16_t));
                s_parrot_len += chunk;
            }
            s2i_push(mono, chunk);
            int64_t td = esp_timer_get_time();
            esp_mn_state_t s = mn->detect(md, mono);
            td = esp_timer_get_time() - td;
            det_us += td;
            if (td > det_max) det_max = td;
            const esp_mn_results_t *res = NULL;
            bool done = false, s2i_answered = false, s2i_rejected = false, s2i_have = false;
            s2i_result_t sr;
            bool end_trigger = passive ? ((frames >= 8 && vad_sil >= VAD_SIL_FRAMES) || frames >= VAD_MAX_FRAMES ||
                                          !game_wants_passive())
                                       : (released >= 2);
            if (s == ESP_MN_STATE_DETECTED) {
                res = mn->get_results(md);                          /* decided mid-stream! */
                done = true;
            } else if (s == ESP_MN_STATE_TIMEOUT) {
                done = true;
            } else if (end_trigger) {
                /* Let go: a little more real audio, then silence until MultiNet decides. */
                game_post_simple(EV_LISTEN_END, loud >= 3, 0);
                end_posted = true;
                audio_set_listening(false);
                s_level = 0;
                t_release = esp_timer_get_time();
                int mode = s2i_ready() ? s_s2i_mode : VOICE_S2I_OFF;
                if (mode != VOICE_S2I_OFF) s2i_start();             /* core 1, while MultiNet flushes */
                for (int i = 0; i < TAIL_FRAMES + FLUSH_FRAMES && s == ESP_MN_STATE_DETECTING; i++, flush++) {
                    if (mode != VOICE_S2I_OFF && !s2i_have && s2i_poll(&sr)) {
                        s2i_have = true;
                        log_s2i(&sr, t_release);
                        if (mode == VOICE_S2I_HYBRID && sr.confident) {
                            s2i_answered = true;
                            break;
                        }
                        /* Do NOT abort MultiNet7 on s2i unknown: let MultiNet7's 2.7 MB ASR finish! */
                    }
                    if (i < TAIL_FRAMES &&
                        esp_codec_dev_read(mic, stereo, chunk * 2 * sizeof(int16_t)) == ESP_CODEC_DEV_OK) {
                        for (int k = 0; k < chunk; k++) mono[k] = (int16_t)(((int32_t)stereo[2 * k] + stereo[2 * k + 1]) / 2);
                        s = mn->detect(md, mono);
                    } else if (s_flush_noise) {
                        static uint32_t lcg = 1;
                        for (int k = 0; k < chunk; k++) {
                            lcg = lcg * 1664525u + 1013904223u;
                            mono[k] = (int16_t)((int32_t)(lcg >> 16) % s_flush_noise);
                        }
                        s = mn->detect(md, mono);
                    } else {
                        s = mn->detect(md, zeros);
                    }
                    if (s_peek && s == ESP_MN_STATE_DETECTING) {
                        esp_mn_results_t *pk = mn->get_results(md);
                        ESP_LOGI(TAG, "  flush %2d: num %d cmd %d p=%.3f \"%s\"", i, pk ? pk->num : -1,
                                 pk && pk->num ? pk->command_id[0] : 0, pk && pk->num ? pk->prob[0] : 0.0f,
                                 pk ? pk->string : "");
                    }
                }
                if (s == ESP_MN_STATE_DETECTED) res = mn->get_results(md);
                if (mode != VOICE_S2I_OFF && !s2i_have) {            /* MultiNet beat it: note s2i anyway */
                    while (!s2i_poll(&sr)) vTaskDelay(1);
                    s2i_have = true;
                    log_s2i(&sr, t_release);
                }
                done = true;
            }
            if (done && !s2i_have && !t_release && s2i_ready() && s_s2i_mode != VOICE_S2I_OFF) {
                /* MultiNet decided while the button was still held: s2i checks it too (about 30 ms) */
                s2i_start();
                while (!s2i_poll(&sr)) vTaskDelay(1);
                s2i_have = true;
                log_s2i(&sr, esp_timer_get_time());
            }
            if (done && s_s2i_mode == VOICE_S2I_HYBRID && s2i_have && !s2i_answered && !s2i_rejected && sr.confident)
                s2i_answered = true;                                /* a confident s2i always wins */
            if (done) {
                if (!end_posted) game_post_simple(EV_LISTEN_END, loud >= 3, 0);
                end_posted = true;
                audio_set_listening(false);
                s_level = 0;
                s_utt_ms = frames * 32;
                s_utt_db = 20.0f * log10f(peak_max / 32768.0f + 1e-9f);
                int64_t t_decided = esp_timer_get_time();
                ESP_LOGI(TAG, "utterance: %d ms, peak %.1f dBFS, %s; detect avg %lld us max %lld us; "
                         "flush %d frames, release->decision %lld ms",
                         frames * 32, 20.0f * log10f(peak_max / 32768.0f + 1e-9f),
                         s2i_answered ? "s2i" : s2i_rejected ? "rejected" : res ? "recognized" :
                         (s == ESP_MN_STATE_TIMEOUT ? "timeout" : "nothing"),
                         frames ? det_us / frames : 0, det_max, flush, t_release ? (t_decided - t_release) / 1000 : 0);
                audio_mark_request(t_release ? t_release : t_decided);
                /* Hybrid fusion: trust MultiNet7's full 2.7 MB real-human English ASR!
                 * In passive mode, require slightly firmer confidence on single-word triggers so
                 * background room chatter/TV never spams false actions. */
                bool veto = false;
                if (!s2i_answered && !s2i_rejected && s2i_have && res && res->num) {
                    int mi = res->command_id[0] - 1;
                    bool agree = false;
                    for (int k = 0; k < sr.n; k++) agree |= sr.intent[k] == mi;
                    if (passive) {
                        const char *phr = heard_phrase(mi, res->string);
                        bool multi = phr && strchr(phr, ' ') != NULL;
                        float min_p = multi ? 0.28f : (agree ? 0.28f : 0.48f);
                        veto = (res->prob[0] < min_p) || (!agree && res->prob[0] < 0.40f && sr.unknown > 0.90f);
                    } else {
                        veto = !agree && res->prob[0] < 0.20f && sr.unknown > 0.85f;
                    }
                    if (veto) ESP_LOGI(TAG, "%s veto multinet %s (p=%.3f unk=%.3f)",
                                       passive ? "passive" : "s2i",
                                       dialog_intent_name(mi), res->prob[0], sr.unknown);
                }
                bool mn_empty = !res || !res->num;
                bool fallback = s_s2i_mode == VOICE_S2I_HYBRID && !s2i_answered && !s2i_rejected && s2i_have && mn_empty &&
                                sr.n && (passive ? (sr.prob[0] >= 0.62f && sr.prob[0] > sr.unknown + 0.25f)
                                                 : (sr.prob[0] >= S2I_FALLBACK && sr.prob[0] > sr.unknown));
                if (fallback) {
                    ESP_LOGI(TAG, "s2i fallback: %s p=%.3f", dialog_intent_name(sr.intent[0]), sr.prob[0]);
                    respond_s2i(&sr);
                } else if (s2i_rejected || (veto && s_s2i_mode == VOICE_S2I_HYBRID)) {
                    respond(NULL);
                } else if (s2i_answered) {
                    respond_s2i(&sr);
                } else {
                    if (res && res->num) {
                        ESP_LOGI(TAG, "multinet%s: %s p=%.3f (s2i %s)", passive ? " (passive)" : "",
                                 dialog_intent_name(res->command_id[0] - 1),
                                 res->prob[0], !s2i_have ? "-" : sr.n && sr.intent[0] == res->command_id[0] - 1 ?
                                 "agrees" : "differs");
                    }
                    respond(res);
                }
                mn->clean(md);
                pre_count = 0;
                echo_guard = passive ? 14 : 16;   /* prevent immediate echo/reverb re-trigger */
                passive = false;
                st = pressed ? WAIT_RELEASE : IDLE;
            }
            break;
        }

        case WAIT_RELEASE:
            if (released >= 2) st = IDLE;
            break;
        }
    }
}

esp_err_t voice_start(void)
{
    /* MultiNet create() and phrase compile peak at about 3.2 KB of stack (measured); core 0 beside audio. */
    BaseType_t ok = xTaskCreatePinnedToCore(listen_task, "listen", 8 * 1024, NULL, 5, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_FAIL;
}
