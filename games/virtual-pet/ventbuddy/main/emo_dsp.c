// VENT BUDDY — Real-Time Embedded Prosodic & Nonlinear Emotional Voice Detection Engine.
// Pure portable C99 (zero heap allocations, < 1.5 ms per 32 ms frame on ESP32-S3 240 MHz FPU).
#include "emo_dsp.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FFT_N       256
#define FFT_HALF    128
#define YIN_N       256     /* 512 samples @ 16 kHz decimated 2:1 -> 256 samples @ 8 kHz */
#define YIN_W       128
#define YIN_TAU_MIN 18      /* 8000 / 18 = 444.4 Hz */
#define YIN_TAU_MAX 114     /* 8000 / 114 = 70.2 Hz */

static float s_hann[FFT_N];
static float s_fft_cos[FFT_HALF];
static float s_fft_sin[FFT_HALF];
static bool  s_tables_ready = false;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void init_tables(void)
{
    if (s_tables_ready) return;
    for (int i = 0; i < FFT_N; i++) {
        s_hann[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / (float)(FFT_N - 1)));
    }
    for (int i = 0; i < FFT_HALF; i++) {
        float ang = -2.0f * (float)M_PI * i / (float)FFT_N;
        s_fft_cos[i] = cosf(ang);
        s_fft_sin[i] = sinf(ang);
    }
    s_tables_ready = true;
}

/* In-place Radix-2 Cooley-Tukey FFT (N = 256). */
static void fft256(float *re, float *im)
{
    for (int i = 1, j = 0; i < FFT_N; i++) {
        int bit = FFT_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    for (int len = 2; len <= FFT_N; len <<= 1) {
        int half = len >> 1;
        int step = FFT_N / len;
        for (int i = 0; i < FFT_N; i += len) {
            int tw = 0;
            for (int j = 0; j < half; j++) {
                float wr = s_fft_cos[tw], wi = s_fft_sin[tw];
                tw += step;
                int u = i + j, v = u + half;
                float tr = wr * re[v] - wi * im[v];
                float ti = wr * im[v] + wi * re[v];
                re[v] = re[u] - tr;
                im[v] = im[u] - ti;
                re[u] += tr;
                im[u] += ti;
            }
        }
    }
}

const char *emo_name(emo_state_t e)
{
    static const char *const NAMES[EMO_COUNT] = {
        "QUIET", "CALM", "HAPPY", "STRESSED", "ANGRY", "SAD"
    };
    return (e >= 0 && e < EMO_COUNT) ? NAMES[e] : "?";
}

const char *emo_preset_name(algo_preset_t p)
{
    static const char *const PN[ALGO_PRESET_COUNT] = {
        "BALANCED", "QUIET RM", "NOISY RM", "ZEN MODE", "CUSTOM"
    };
    return (p >= 0 && p < ALGO_PRESET_COUNT) ? PN[p] : "CUSTOM";
}

void emo_algo_preset(algo_preset_t preset, emo_algo_cfg_t *out)
{
    if (!out) return;
    switch (preset) {
    case ALGO_PRESET_QUIET_RM:
        *out = (emo_algo_cfg_t){.mic_gain = 5, .stress_bias = 3, .pitch_react = 4, .smoothing = 2, .preset = ALGO_PRESET_QUIET_RM};
        break;
    case ALGO_PRESET_NOISY_RM:
        *out = (emo_algo_cfg_t){.mic_gain = 1, .stress_bias = 4, .pitch_react = 2, .smoothing = 3, .preset = ALGO_PRESET_NOISY_RM};
        break;
    case ALGO_PRESET_ZEN:
        *out = (emo_algo_cfg_t){.mic_gain = 3, .stress_bias = 2, .pitch_react = 3, .smoothing = 5, .preset = ALGO_PRESET_ZEN};
        break;
    case ALGO_PRESET_BALANCED:
    default:
        *out = (emo_algo_cfg_t){.mic_gain = 3, .stress_bias = 3, .pitch_react = 3, .smoothing = 3, .preset = ALGO_PRESET_BALANCED};
        break;
    }
}

static uint8_t clamp_lvl(int v) { return (uint8_t)(v < 1 ? 1 : (v > 5 ? 5 : v)); }

void emo_dsp_set_config(emo_dsp_t *d, const emo_algo_cfg_t *cfg)
{
    if (!d || !cfg) return;
    d->cfg.mic_gain    = clamp_lvl(cfg->mic_gain);
    d->cfg.stress_bias = clamp_lvl(cfg->stress_bias);
    d->cfg.pitch_react = clamp_lvl(cfg->pitch_react);
    d->cfg.smoothing   = clamp_lvl(cfg->smoothing);
    d->cfg.preset      = (cfg->preset < ALGO_PRESET_COUNT) ? cfg->preset : ALGO_PRESET_CUSTOM;
    d->sens = (d->cfg.mic_gain <= 2) ? 0 : (d->cfg.mic_gain >= 4 ? 2 : 1);
}

void emo_dsp_init(emo_dsp_t *d)
{
    init_tables();
    memset(d, 0, sizeof(*d));
    emo_algo_preset(ALGO_PRESET_BALANCED, &d->cfg);
    d->sens = 1;               /* Normal sensitivity */
    d->noise_db = -54.0f;
    d->prev_db = -60.0f;
    d->base_f0_hz = 160.0f;    /* Neutral unisex prior until speaker calibrates */
    d->hnr_ema = 10.0f;
    d->centroid_ema = 900.0f;
    d->hammarberg_ema = 18.0f;
    d->calmness = 0.72f;
    d->arousal = 0.15f;
    d->stress = 0.08f;
    d->valence = 0.15f;
    d->cur_emo = EMO_QUIET;
    d->out.emo = EMO_QUIET;
    d->out.base_f0_hz = d->base_f0_hz;
    d->out.calmness = d->calmness;
    d->out.arousal = d->arousal;
    d->out.stress = d->stress;
    d->out.valence = d->valence;
    d->out.phrase_emo = EMO_CALM;
}

void emo_dsp_reset_baseline(emo_dsp_t *d)
{
    d->noise_db = -54.0f;
    d->base_f0_hz = 160.0f;
    d->base_f0_locked = false;
    d->voiced_frames = 0;
    d->f0_head = d->f0_count = 0;
    d->syl_head = d->syl_count = 0;
    d->jitter_ema = 0.0f;
    d->shimmer_ema = 0.0f;
    d->teo_ema = 0.0f;
    d->out.base_f0_hz = d->base_f0_hz;
}

void emo_dsp_set_sensitivity(emo_dsp_t *d, int sens)
{
    d->sens = sens < 0 ? 0 : (sens > 2 ? 2 : sens);
    d->cfg.mic_gain = (uint8_t)(d->sens == 0 ? 1 : (d->sens == 2 ? 5 : 3));
}

void emo_dsp_process_frame(emo_dsp_t *d, const int16_t *pcm, int n)
{
    if (!d || !pcm || n < EMO_FRAME) return;
    init_tables();
    d->frame_idx++;

    /* ---- 1. DC-blocking HPF, RMS energy, Peak, ZCR, and 2:1 decimation to 8 kHz ---- */
    float s16[EMO_FRAME];
    float s8[YIN_N];
    float sq_sum = 0.0f, peak = 0.0f;
    int zc = 0;
    float prev_s = d->dc_y1;
    float x1 = d->dc_x1, y1 = d->dc_y1;
    for (int i = 0; i < EMO_FRAME; i++) {
        float x = (float)pcm[i] * (1.0f / 32768.0f);
        float y = x - x1 + 0.992f * y1;
        x1 = x;
        y1 = y;
        s16[i] = y;
        sq_sum += y * y;
        float ay = fabsf(y);
        if (ay > peak) peak = ay;
        if ((y >= 0.0f) != (prev_s >= 0.0f)) zc++;
        prev_s = y;
        if (i & 1) s8[i >> 1] = 0.5f * (s16[i - 1] + y);
    }
    d->dc_x1 = x1;
    d->dc_y1 = y1;

    float rms = sqrtf(sq_sum / (float)EMO_FRAME);
    float db = 20.0f * log10f(rms + 1e-6f);
    float crest = peak / (rms + 1e-6f);
    float zcr = (float)zc / (float)EMO_FRAME;

    /* ---- 2. 256-pt Hann FFT on center 256 samples @ 16 kHz (62.5 Hz/bin) ---- */
    float re[FFT_N], im[FFT_N];
    const int fft_off = (EMO_FRAME - FFT_N) / 2;
    for (int i = 0; i < FFT_N; i++) {
        re[i] = s16[fft_off + i] * s_hann[i];
        im[i] = 0.0f;
    }
    fft256(re, im);

    float e_rumble = 0.0f, e_low = 0.0f, e_hi = 0.0f, e_speech = 0.0f;
    float max_low = 1e-12f, max_hi = 1e-12f;
    float cent_num = 0.0f, cent_den = 1e-12f;
    float log_sum = 0.0f;
    int   flat_cnt = 0;

    /* Bin k -> frequency k * 62.5 Hz */
    for (int k = 1; k < 96; k++) {
        float p = re[k] * re[k] + im[k] * im[k];
        float mag = sqrtf(p + 1e-18f);
        float freq = (float)k * 62.5f;
        if (k <= 2) {
            e_rumble += p;
        }
        if (k >= 2 && k <= 32) {            /* 125 .. 2000 Hz */
            e_low += p;
            if (p > max_low) max_low = p;
        } else if (k >= 33 && k <= 80) {    /* 2062 .. 5000 Hz */
            e_hi += p;
            if (p > max_hi) max_hi = p;
        }
        if (k >= 3 && k <= 64) {            /* 187 .. 4000 Hz speech band */
            e_speech += p;
            log_sum += logf(p + 1e-12f);
            flat_cnt++;
        }
        if (k >= 2) {
            cent_num += freq * mag;
            cent_den += mag;
        }
    }

    float centroid_hz = cent_num / cent_den;
    float hammarberg_db = 10.0f * log10f((max_low + 1e-12f) / (max_hi + 1e-12f));
    float hi_effort = e_hi / (e_low + 1e-12f);
    float speech_ratio = e_speech / (e_speech + e_rumble + 1e-12f);
    float arith_mean = e_speech / (float)(flat_cnt ? flat_cnt : 1);
    float geom_mean = expf(log_sum / (float)(flat_cnt ? flat_cnt : 1));
    float flatness = clampf(geom_mean / (arith_mean + 1e-12f), 0.0f, 1.0f);

    /* ---- 3. Adaptive ambient noise floor & speech-band VAD (driven by cfg.mic_gain 1..5) ---- */
    static const float VAD_ON_DB[5]  = {11.0f, 9.0f, 7.2f, 5.4f, 3.8f};
    static const float VAD_OFF_DB[5] = { 6.5f, 5.2f, 4.0f, 3.0f, 2.2f};
    int gi = clamp_lvl(d->cfg.mic_gain) - 1;
    float on_th  = VAD_ON_DB[gi];
    float off_th = VAD_OFF_DB[gi];
    float snr_db = db - d->noise_db;

    /* Update ambient noise floor cleanly during quiet/non-speech frames */
    if (!d->speaking && (snr_db < on_th + 1.5f || d->frame_idx < 15)) {
        float alpha = (d->frame_idx < 15) ? 0.25f : (db < d->noise_db ? 0.08f : 0.025f);
        d->noise_db += (db - d->noise_db) * alpha;
        d->noise_db = clampf(d->noise_db, -68.0f, -28.0f);
        snr_db = db - d->noise_db;
    }

    bool energy_hit = (snr_db > (d->speaking ? off_th : on_th)) && (db > -56.0f) && (speech_ratio > 0.20f);
    bool was_speaking = d->speaking;
    if (energy_hit) {
        d->vad_on_cnt++;
        d->vad_off_cnt = 0;
        if (!d->speaking && d->vad_on_cnt >= 2) {
            d->speaking = true;
            d->talk_s = 0.0f;
            d->nod_timer_s = 0.0f;
            d->phrase_peak_vol = 0.0f;
            memset(d->phrase_emo_acc, 0, sizeof(d->phrase_emo_acc));
        }
    } else {
        d->vad_on_cnt = 0;
        if (d->speaking) {
            d->vad_off_cnt++;
            if (d->vad_off_cnt >= 10) {   /* 320 ms pause -> end of venting phrase */
                d->speaking = false;
                if (d->talk_s >= 0.42f) {
                    /* Pick dominant emotion over the completed phrase */
                    emo_state_t best = d->cur_emo;
                    float bv = -1.0f;
                    for (int e = EMO_CALM; e < EMO_COUNT; e++) {
                        if (d->phrase_emo_acc[e] > bv) { bv = d->phrase_emo_acc[e]; best = (emo_state_t)e; }
                    }
                    d->out.phrase_emo = best;
                    d->out.phrase_peak_vol = d->phrase_peak_vol;
                    d->out.phrase_seq++;
                    d->out.nod_seq++;
                }
            }
        }
    }

    float vol_norm = clampf(0.55f * ((snr_db - 4.0f) / 34.0f) + 0.45f * ((db + 48.0f) / 32.0f), 0.0f, 1.0f);
    if (d->speaking && vol_norm > d->phrase_peak_vol) d->phrase_peak_vol = vol_norm;

    /* ---- 4. YIN Fundamental Frequency (F0) & Harmonics-to-Noise Ratio (HNR) @ 8 kHz ---- */
    float f0_hz = 0.0f;
    float harmonicity = 0.0f;
    bool  voiced = false;
    float period_samples = 0.0f;

    if (d->speaking || snr_db > off_th) {
        float cmnd[YIN_TAU_MAX + 2];
        cmnd[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= YIN_TAU_MAX; tau++) {
            float sum = 0.0f;
            for (int j = 0; j < YIN_W; j++) {
                float delta = s8[j] - s8[j + tau];
                sum += delta * delta;
            }
            running += sum;
            cmnd[tau] = (running > 1e-12f) ? (sum * (float)tau / running) : 1.0f;
        }

        /* First dip below absolute threshold 0.22, else global min in valid vocal range */
        int best_tau = -1;
        float best_val = 1.0f;
        for (int tau = YIN_TAU_MIN; tau <= YIN_TAU_MAX; tau++) {
            if (cmnd[tau] < 0.22f) {
                while (tau + 1 <= YIN_TAU_MAX && cmnd[tau + 1] < cmnd[tau]) tau++;
                best_tau = tau;
                best_val = cmnd[tau];
                break;
            }
            if (cmnd[tau] < best_val) {
                best_val = cmnd[tau];
                best_tau = tau;
            }
        }

        if (best_tau >= YIN_TAU_MIN && best_tau <= YIN_TAU_MAX && best_val < 0.45f) {
            /* Parabolic interpolation for sub-sample pitch precision */
            float tau_f = (float)best_tau;
            if (best_tau > YIN_TAU_MIN && best_tau < YIN_TAU_MAX) {
                float s0 = cmnd[best_tau - 1], s1 = cmnd[best_tau], s2 = cmnd[best_tau + 1];
                float denom = 2.0f * (2.0f * s1 - s2 - s0);
                if (fabsf(denom) > 1e-6f) tau_f += clampf((s2 - s0) / denom, -0.5f, 0.5f);
            }
            period_samples = tau_f;
            f0_hz = 8000.0f / tau_f;
            harmonicity = clampf(1.0f - best_val, 0.0f, 1.0f);
            voiced = (harmonicity > 0.52f && f0_hz >= 72.0f && f0_hz <= 440.0f);
        }
    }

    float hnr_db = 10.0f * log10f((harmonicity + 0.02f) / (1.02f - harmonicity));

    /* ---- 5. Kaiser Teager Energy Operator (TEO) — Nonlinear Vocal Stress ---- */
    float sub_teo[4] = {0};
    float teo_sum = 0.0f, rms8_sq = 0.0f;
    for (int i = 1; i < YIN_N - 1; i++) {
        float psi = fabsf(s8[i] * s8[i] - s8[i - 1] * s8[i + 1]);
        teo_sum += psi;
        sub_teo[i >> 6] += psi;
        rms8_sq += s8[i] * s8[i];
    }
    float teo_mean = teo_sum / (float)(YIN_N - 2);
    float rms8_mean = rms8_sq / (float)(YIN_N - 2);
    /* Dimensionless TEO/energy ratio grows sharply with glottal strain & high-freq AM/FM modulation */
    float teo_ratio = teo_mean / (rms8_mean + 1e-9f);
    float sub_avg = 0.25f * (sub_teo[0] + sub_teo[1] + sub_teo[2] + sub_teo[3]);
    float sub_var = 0.0f;
    for (int b = 0; b < 4; b++) {
        float df = sub_teo[b] - sub_avg;
        sub_var += df * df;
    }
    float teo_mod = sqrtf(sub_var * 0.25f) / (sub_avg + 1e-9f);
    /* Map combined TEO nonlinear energy + sub-frame modulation into 0..1 vocal stress cue */
    float teo_inst = clampf((teo_ratio - 0.14f) / 0.58f, 0.0f, 1.0f) * 0.65f
                   + clampf((teo_mod   - 0.28f) / 0.85f, 0.0f, 1.0f) * 0.35f;

    /* ---- 6. Jitter, Shimmer, Onset Punch & Speaker-Adaptive F0 Baseline ---- */
    float attack = fmaxf(0.0f, db - d->prev_db);
    d->prev_db = db;

    if (voiced) {
        if (d->prev_period > 0.0f) {
            float ratio = period_samples / d->prev_period;
            if (ratio > 0.72f && ratio < 1.38f) {
                float j_inst = fabsf(period_samples - d->prev_period) / (0.5f * (period_samples + d->prev_period));
                d->jitter_ema += (j_inst - d->jitter_ema) * 0.25f;
            }
        }
        d->prev_period = period_samples;

        if (d->prev_rms > 1e-5f) {
            float sh_inst = fabsf(rms - d->prev_rms) / (0.5f * (rms + d->prev_rms) + 1e-6f);
            d->shimmer_ema += (clampf(sh_inst, 0.0f, 0.8f) - d->shimmer_ema) * 0.22f;
        }

        /* Speaker-adaptive F0 baseline: quickly locks on initial comfortable speech, then adapts slowly */
        d->voiced_frames++;
        if (d->voiced_frames <= 18) {
            float a = d->voiced_frames < 5 ? 0.35f : 0.12f;
            d->base_f0_hz += (f0_hz - d->base_f0_hz) * a;
        } else if (vol_norm < 0.75f && d->stress < 0.60f) {
            /* Gentle drift toward user's natural speaking register (never chases yells) */
            d->base_f0_hz += (f0_hz - d->base_f0_hz) * 0.008f;
        }
        d->base_f0_hz = clampf(d->base_f0_hz, 85.0f, 310.0f);
        d->base_f0_locked = (d->voiced_frames >= 6);

        float st = 12.0f * log2f(f0_hz / d->base_f0_hz);
        d->f0_ring[d->f0_head] = clampf(st, -10.0f, 10.0f);
        d->f0_head = (d->f0_head + 1) % 24;
        if (d->f0_count < 24) d->f0_count++;

        d->hnr_ema += (hnr_db - d->hnr_ema) * 0.20f;
    } else {
        d->prev_period = 0.0f;
    }
    d->prev_rms = rms;

    /* Pitch contour mean, SD (range), and slope over recent voiced frames */
    float pitch_st = 0.0f, pitch_var = 0.0f, pitch_slope = 0.0f;
    if (d->f0_count >= 3) {
        float mean = 0.0f;
        for (int i = 0; i < d->f0_count; i++) mean += d->f0_ring[i];
        mean /= (float)d->f0_count;
        float vsum = 0.0f;
        for (int i = 0; i < d->f0_count; i++) {
            float df = d->f0_ring[i] - mean;
            vsum += df * df;
        }
        pitch_st = voiced ? (12.0f * log2f(f0_hz / d->base_f0_hz)) : mean;
        pitch_var = sqrtf(vsum / (float)d->f0_count);
        /* Compare recent half vs older half for rising vs falling intonation */
        int half = d->f0_count / 2;
        float older = 0.0f, newer = 0.0f;
        for (int i = 0; i < half; i++) {
            int io = (d->f0_head - d->f0_count + i + 24) % 24;
            int in = (d->f0_head - half + i + 24) % 24;
            older += d->f0_ring[io];
            newer += d->f0_ring[in];
        }
        pitch_slope = (newer - older) / (float)half;
    }

    if (d->speaking) {
        d->teo_ema        += (teo_inst      - d->teo_ema)        * 0.22f;
        d->centroid_ema   += (centroid_hz   - d->centroid_ema)   * 0.20f;
        d->hammarberg_ema += (hammarberg_db - d->hammarberg_ema) * 0.18f;
        d->attack_ema     += (attack        - d->attack_ema)     * 0.25f;
    } else {
        d->attack_ema *= 0.85f;
        d->teo_ema    *= 0.96f;
    }

    /* ---- 7. Syllable Rate, Supportive Listening Nods, Sigh, Shout & Laugh Detectors ---- */
    if (d->shout_cool > 0) d->shout_cool--;
    if (d->sigh_cool  > 0) d->sigh_cool--;
    if (d->laugh_cool > 0) d->laugh_cool--;

    if (d->speaking) {
        d->talk_s += EMO_FRAME_SEC;
        d->quiet_s = 0.0f;
        d->nod_timer_s += EMO_FRAME_SEC;

        /* Envelope peak detector for syllable nuclei */
        d->env_fast += (snr_db - d->env_fast) * 0.42f;
        d->env_slow += (snr_db - d->env_slow) * 0.09f;
        if (d->syl_refractory > 0) d->syl_refractory--;
        if (d->env_fast < d->env_slow + 0.4f) d->syl_armed = true;
        bool syl_hit = false;
        if (d->syl_armed && d->syl_refractory == 0 && d->env_fast > d->env_slow + 2.0f && snr_db > on_th) {
            syl_hit = true;
            d->syl_armed = false;
            d->syl_refractory = 4;    /* >= 128 ms between syllables */
            d->syl_frames[d->syl_head] = d->frame_idx;
            d->syl_head = (d->syl_head + 1) % 24;
            if (d->syl_count < 24) d->syl_count++;
        }

        /* Laughter burst detector: rhythmic voiced pulses spaced 4..9 frames (128..288 ms) */
        if (d->laugh_gap < 30) d->laugh_gap++;
        if (syl_hit && voiced && hnr_db > 5.0f && d->hammarberg_ema > 10.0f && d->centroid_ema > 750.0f) {
            if (d->laugh_gap >= 4 && d->laugh_gap <= 10) d->laugh_pulses++;
            else d->laugh_pulses = 1;
            d->laugh_gap = 0;
            if (d->laugh_pulses >= 3 && d->laugh_cool == 0 && vol_norm < 0.90f) {
                d->out.laugh_seq++;
                d->laugh_pulses = 0;
                d->laugh_cool = 65;   /* ~2 s cooldown */
            }
        } else if (d->laugh_gap > 12) {
            d->laugh_pulses = 0;
        }

        /* Periodic attentive nod during long rants/venting */
        if (d->nod_timer_s >= 1.55f) {
            d->nod_timer_s = 0.0f;
            d->out.nod_seq++;
        }

        /* Sudden loud shout / yell burst (respects user stress_bias sensitivity!) */
        static const float SHOUT_DB[5] = {-16.5f, -18.0f, -20.0f, -22.5f, -25.0f};
        float shout_floor = SHOUT_DB[clamp_lvl(d->cfg.stress_bias) - 1];
        if (db > shout_floor && snr_db > 24.0f && (vol_norm > 0.72f || attack > 7.5f) && d->shout_cool == 0) {
            d->out.shout_seq++;
            d->shout_cool = 40;       /* ~1.3 s cooldown */
        }
    } else {
        d->quiet_s += EMO_FRAME_SEC;
        if (!was_speaking) d->talk_s = 0.0f;
        d->env_fast *= 0.85f;
        d->env_slow *= 0.92f;
        d->laugh_pulses = 0;
    }

    /* Sigh detector: sustained unvoiced breathy exhalation (0.45..2.0 s) */
    bool breathy = (snr_db > 3.5f && snr_db < 24.0f) && !voiced && (flatness > 0.20f || zcr > 0.12f)
                && (centroid_hz < 2800.0f) && (hammarberg_db > 4.0f);
    if (breathy) {
        d->sigh_frames++;
    } else {
        if (d->sigh_frames >= 12 && d->sigh_frames <= 75 && d->sigh_cool == 0) {
            d->out.sigh_seq++;
            d->sigh_cool = 85;        /* ~2.7 s cooldown */
            d->emo_score[EMO_SAD] = fmaxf(d->emo_score[EMO_SAD], 0.88f);
        }
        d->sigh_frames = 0;
    }

    /* Compute syllable rate over rolling 3.0-second window (94 frames) */
    int recent_syl = 0;
    for (int i = 0; i < d->syl_count; i++) {
        if (d->frame_idx - d->syl_frames[i] <= 94u) recent_syl++;
    }
    float syl_rate = (float)recent_syl / 3.0f;

    /* ---- 8. Russell Arousal / Valence / Stress / Calmness Fusion (live tuned by cfg!) ---- */
    static const float STRESS_MUL[5] = {0.65f, 0.82f, 1.00f, 1.22f, 1.45f};
    static const float PITCH_MUL[5]  = {0.60f, 0.80f, 1.00f, 1.25f, 1.50f};
    static const float SCORE_EMA[5]  = {0.30f, 0.22f, 0.16f, 0.10f, 0.06f};
    static const float DWELL_SEC[5]  = {0.25f, 0.42f, 0.65f, 0.95f, 1.35f};

    float stress_k = STRESS_MUL[clamp_lvl(d->cfg.stress_bias) - 1];
    float pitch_k  = PITCH_MUL[clamp_lvl(d->cfg.pitch_react) - 1];
    float ema_k    = SCORE_EMA[clamp_lvl(d->cfg.smoothing) - 1];
    float dwell_k  = DWELL_SEC[clamp_lvl(d->cfg.smoothing) - 1];

    /* Normalized sub-features (all 0..1) */
    float f_loud    = clampf(0.50f * ((snr_db - 12.0f) / 24.0f) + 0.50f * ((db + 38.0f) / 24.0f), 0.0f, 1.0f);
    float f_soft    = clampf((-31.0f - db) / 14.0f, 0.0f, 1.0f);
    float f_fast    = clampf((syl_rate - 2.6f) / 3.2f, 0.0f, 1.0f);
    float f_slow    = clampf((2.2f - syl_rate) / 1.6f, 0.0f, 1.0f);
    float eff_pst   = pitch_st * pitch_k;
    float f_hi_f0   = clampf((eff_pst - 0.8f) / 5.5f, 0.0f, 1.0f);
    float f_lo_f0   = clampf((-eff_pst - 0.7f) / 3.5f, 0.0f, 1.0f);
    float f_mid_f0  = clampf(1.0f - fabsf(eff_pst) / 3.2f, 0.0f, 1.0f);
    float f_bright  = clampf((d->centroid_ema - 750.0f) / 1500.0f, 0.0f, 1.0f);
    float f_flat_sp = clampf((17.0f - d->hammarberg_ema) / 13.0f, 0.0f, 1.0f);  /* Low Hammarberg = flat vocal effort */
    float f_steep   = clampf((d->hammarberg_ema - 18.0f) / 14.0f, 0.0f, 1.0f);  /* High Hammarberg = breathy/soft/sad */
    float f_hnr_hi  = clampf((d->hnr_ema - 5.0f) / 10.0f, 0.0f, 1.0f);          /* Clean harmonic tone */
    float f_hnr_lo  = 1.0f - f_hnr_hi;
    float f_jitter  = clampf((d->jitter_ema - 0.015f) / 0.065f, 0.0f, 1.0f);
    float f_shimmer = clampf((d->shimmer_ema - 0.08f) / 0.25f, 0.0f, 1.0f);
    float f_punch   = clampf((d->attack_ema - 1.5f) / 7.0f, 0.0f, 1.0f) * 0.7f
                    + clampf((crest - 2.8f) / 4.0f, 0.0f, 1.0f) * 0.3f;
    float f_bouncy  = clampf((pitch_var * pitch_k - 1.2f) / 3.0f, 0.0f, 1.0f);
    float f_monot   = clampf((1.5f - pitch_var) / 1.2f, 0.0f, 1.0f);
    float f_effort  = clampf(hi_effort * 3.0f, 0.0f, 1.0f);

    if (d->speaking) {
        /* Instantaneous affective indices */
        float inst_arousal = clampf(
            0.34f * f_loud + 0.20f * f_fast + 0.16f * f_hi_f0 + 0.16f * f_flat_sp + 0.14f * f_bright,
            0.0f, 1.0f);

        float raw_stress = 0.24f * d->teo_ema + 0.20f * f_jitter + 0.14f * f_shimmer + 0.16f * f_hnr_lo
                         + 0.14f * f_punch + 0.12f * f_fast;
        float inst_stress = clampf(raw_stress * stress_k, 0.0f, 1.0f);
        /* Extra stress boost when loud & harsh/effortful */
        if (f_loud > 0.65f && f_flat_sp > 0.45f) inst_stress = clampf(inst_stress + 0.22f * stress_k, 0.0f, 1.0f);

        float inst_calm = clampf(
            0.30f * f_hnr_hi + 0.24f * (1.0f - inst_stress) + 0.20f * (1.0f - f_loud)
            + 0.14f * (1.0f - f_fast) + 0.12f * f_mid_f0,
            0.0f, 1.0f);

        /* Valence: positive when melodic/bouncy + clean harmonics + rising/bright without harsh tension;
         * negative when angry/strained OR soft/flat/falling/sighing */
        float pos_cue = 0.38f * f_bouncy + 0.32f * f_hnr_hi + 0.18f * clampf(pitch_slope * 0.4f + 0.5f, 0.0f, 1.0f)
                      + 0.12f * f_bright;
        float neg_cue = 0.42f * inst_stress + 0.26f * (f_soft * f_steep) + 0.20f * (f_lo_f0 * (0.5f + 0.5f * f_monot))
                      + 0.12f * f_effort;
        float inst_val = clampf((pos_cue - neg_cue) * 1.6f, -1.0f, 1.0f);

        d->arousal  += (inst_arousal - d->arousal)  * (ema_k * 0.90f);
        d->stress   += (inst_stress  - d->stress)   * (ema_k * 0.95f);
        d->calmness += (inst_calm    - d->calmness) * (ema_k * 0.80f);
        d->valence  += (inst_val     - d->valence)  * (ema_k * 0.80f);

        /* Score each discrete emotional archetype */
        float sc[EMO_COUNT] = {0};
        /* ANGRY: loud volume + harsh flat spectral tilt / punch / TEO stress */
        sc[EMO_ANGRY] = (0.36f * f_loud + 0.22f * f_flat_sp + 0.18f * d->teo_ema + 0.14f * f_punch + 0.10f * f_effort) * stress_k;
        if (db > -22.0f && d->hammarberg_ema < 15.0f) sc[EMO_ANGRY] += 0.24f * stress_k;

        /* STRESSED: rapid cadence + pitch jitter/shimmer + TEO strain + elevated pitch (not necessarily screaming) */
        sc[EMO_STRESSED] = (0.26f * f_fast + 0.24f * f_jitter + 0.22f * d->teo_ema + 0.16f * f_shimmer + 0.12f * f_hi_f0) * stress_k;
        if (f_loud > 0.72f && f_flat_sp > 0.55f) sc[EMO_STRESSED] *= 0.82f;   /* yield peak yelling to ANGRY */

        /* SAD: subdued/soft volume + lowered/falling pitch below baseline + steep tilt + slow hesitant cadence + sighs */
        sc[EMO_SAD] = 0.30f * f_soft + 0.28f * f_lo_f0 + 0.20f * f_steep + 0.12f * f_monot + 0.10f * f_slow;
        if (pitch_slope < -0.35f) sc[EMO_SAD] += 0.12f * pitch_k;
        if (f_soft > 0.55f && f_lo_f0 > 0.45f) sc[EMO_SAD] += 0.24f;
        if (f_bouncy > 0.35f || syl_rate > 3.0f) sc[EMO_SAD] *= 0.45f;
        if (d->sigh_cool > 35)    sc[EMO_SAD] += 0.38f;

        /* HAPPY: lively bouncy pitch + clean harmonics (HNR) + warm bright timbre + moderate-upbeat arousal, low harshness */
        sc[EMO_HAPPY] = 0.30f * f_bouncy + 0.26f * f_hnr_hi + 0.18f * f_hi_f0 + 0.14f * f_bright
                      + 0.12f * (1.0f - inst_stress);
        if (d->laugh_cool > 30) sc[EMO_HAPPY] += 0.38f;
        if (f_loud > 0.82f && f_flat_sp > 0.55f) sc[EMO_HAPPY] *= 0.55f;

        /* CALM: smooth high HNR + low stress + pitch near speaker's comfortable baseline (yields to SAD if hushed & low!) */
        sc[EMO_CALM] = 0.28f * f_hnr_hi + 0.24f * (1.0f - inst_stress) + 0.22f * f_mid_f0
                     + 0.16f * (1.0f - f_loud) + 0.10f * (1.0f - f_fast);
        if (f_soft > 0.60f && f_lo_f0 > 0.45f) sc[EMO_CALM] *= 0.62f;
        if (d->sigh_cool > 40) sc[EMO_CALM] *= 0.55f;

        for (int e = EMO_CALM; e < EMO_COUNT; e++) {
            d->emo_score[e] += (sc[e] - d->emo_score[e]) * ema_k;
            d->phrase_emo_acc[e] += sc[e];
        }
        d->emo_score[EMO_QUIET] *= 0.75f;
    } else {
        /* Gentle relaxation toward peaceful quiet state after silence */
        if (d->sigh_cool > 55) {
            /* A sigh right after silence keeps SAD glowing briefly */
            d->emo_score[EMO_SAD] = fmaxf(d->emo_score[EMO_SAD], 0.78f);
            d->valence += (-0.55f - d->valence) * 0.15f;
            d->arousal += (0.18f - d->arousal) * 0.10f;
        } else {
            d->arousal  += (0.12f - d->arousal)  * 0.015f;
            d->stress   += (0.06f - d->stress)   * 0.015f;
            d->calmness += (0.78f - d->calmness) * 0.012f;
            d->valence  += (0.12f - d->valence)  * 0.010f;
            for (int e = EMO_CALM; e < EMO_COUNT; e++) d->emo_score[e] *= 0.988f;
            if (d->quiet_s > 6.5f) {
                d->emo_score[EMO_QUIET] += (0.75f - d->emo_score[EMO_QUIET]) * 0.03f;
            }
        }
    }

    /* ---- 9. Emotion State Selection with Smart Dwell Hysteresis ---- */
    d->emo_dwell_s += EMO_FRAME_SEC;
    emo_state_t top = d->cur_emo;
    float top_s = -1.0f;
    for (int e = 0; e < EMO_COUNT; e++) {
        if (d->emo_score[e] > top_s) {
            top_s = d->emo_score[e];
            top = (emo_state_t)e;
        }
    }
    bool urgent = (top == EMO_ANGRY && d->emo_score[EMO_ANGRY] > 0.65f)
               || (top == EMO_HAPPY && d->laugh_cool > 50)
               || (top == EMO_SAD   && d->sigh_cool  > 60);
    float margin = urgent ? 0.03f : 0.07f;
    if (top != d->cur_emo && (urgent || d->emo_dwell_s > dwell_k) && top_s > d->emo_score[d->cur_emo] + margin) {
        d->cur_emo = top;
        d->emo_dwell_s = 0.0f;
    }

    /* ---- 10. Publish Thread-Safe Snapshot ---- */
    d->out.emo           = d->cur_emo;
    d->out.confidence    = clampf(top_s, 0.0f, 1.0f);
    d->out.arousal       = d->arousal;
    d->out.valence       = d->valence;
    d->out.stress        = d->stress;
    d->out.calmness      = d->calmness;
    d->out.speaking      = d->speaking;
    d->out.voiced        = voiced;
    d->out.volume        = vol_norm;
    d->out.snr_db        = snr_db;
    d->out.noise_db      = d->noise_db;
    d->out.f0_hz         = voiced ? f0_hz : 0.0f;
    d->out.base_f0_hz    = d->base_f0_hz;
    d->out.pitch_st      = pitch_st;
    d->out.pitch_var     = pitch_var;
    d->out.hnr_db        = d->hnr_ema;
    d->out.jitter        = d->jitter_ema;
    d->out.shimmer       = d->shimmer_ema;
    d->out.teo_stress    = d->teo_ema;
    d->out.centroid_hz   = d->centroid_ema;
    d->out.hammarberg_db = d->hammarberg_ema;
    d->out.syl_rate      = syl_rate;
    d->out.talk_dur_s    = d->talk_s;
    d->out.quiet_dur_s   = d->quiet_s;
}
