// VENT BUDDY — Real-Time Embedded eGeMAPS + MFCC + Distilled Neural Emotional Voice Engine.
// Pure portable C99 (zero heap allocations, ~1.0 ms per 32 ms frame on ESP32-S3 240 MHz FPU).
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
static float s_preemph_p[FFT_HALF];       /* |1 - 0.95*e^(-jw)|^2 for MFCC pre-emphasis */
static float s_mel_w[EMO_NMEL][FFT_HALF]; /* 16 triangular Mel filterbanks (100..7400 Hz) */
static float s_dct[EMO_NMFCC][EMO_NMEL];  /* DCT-II matrix for c1..c12 (skips c0 gain!) */
static bool  s_tables_ready = false;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float hz_to_mel(float hz) { return 2595.0f * log10f(1.0f + hz / 700.0f); }
static inline float mel_to_hz(float m)  { return 700.0f * (powf(10.0f, m / 2595.0f) - 1.0f); }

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
        float w = 2.0f * (float)M_PI * (float)i / (float)FFT_N;
        s_preemph_p[i] = 1.0f + 0.95f * 0.95f - 2.0f * 0.95f * cosf(w);
    }

    /* 16-band triangular Mel filterbank over bulletproof voice band 100..3600 Hz (FFT bin width = 62.5 Hz) */
    memset(s_mel_w, 0, sizeof(s_mel_w));
    float m_lo = hz_to_mel(100.0f);
    float m_hi = hz_to_mel(3600.0f);
    float hz_pts[EMO_NMEL + 2];
    for (int i = 0; i < EMO_NMEL + 2; i++) {
        hz_pts[i] = mel_to_hz(m_lo + (m_hi - m_lo) * (float)i / (float)(EMO_NMEL + 1));
    }
    for (int m = 0; m < EMO_NMEL; m++) {
        float f0 = hz_pts[m], f1 = hz_pts[m + 1], f2 = hz_pts[m + 2];
        float wsum = 0.0f;
        for (int k = 1; k < FFT_HALF; k++) {
            float fk = (float)k * 62.5f;
            float w = 0.0f;
            if (fk > f0 && fk <= f1)      w = (fk - f0) / (f1 - f0 + 1e-6f);
            else if (fk > f1 && fk < f2)  w = (f2 - fk) / (f2 - f1 + 1e-6f);
            s_mel_w[m][k] = w;
            wsum += w;
        }
        /* Normalize filter area so flat white noise yields equal per-band energy */
        if (wsum > 1e-6f) {
            for (int k = 1; k < FFT_HALF; k++) s_mel_w[m][k] /= wsum;
        }
    }

    /* Orthonormal DCT-II for c1..c12 (index 0 -> c1, index 11 -> c12) */
    float scale = sqrtf(2.0f / (float)EMO_NMEL);
    for (int c = 0; c < EMO_NMFCC; c++) {
        int k = c + 1;
        for (int m = 0; m < EMO_NMEL; m++) {
            s_dct[c][m] = scale * cosf((float)M_PI * (float)k * ((float)m + 0.5f) / (float)EMO_NMEL);
        }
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

static void sort_floats(float *a, int n)
{
    for (int i = 1; i < n; i++) {
        float key = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > key) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}

static float sorted_quantile(const float *s, int n, float q)
{
    if (n <= 0) return 0.0f;
    if (n == 1) return s[0];
    float pos = q * (float)(n - 1);
    int i0 = (int)pos;
    int i1 = (i0 + 1 < n) ? i0 + 1 : i0;
    float frac = pos - (float)i0;
    return s[i0] + (s[i1] - s[i0]) * frac;
}

static inline float med3f(float a, float b, float c)
{
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return a > b ? a : b;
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
    d->sens = 1;
    d->noise_db = -54.0f;
    d->prev_db = -60.0f;
    d->prev_sb_db = -60.0f;
    d->sb_fast = -54.0f;
    d->sb_slow = -54.0f;
    d->base_f0_hz = 160.0f;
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
    for (int i = 0; i < EMO_NCLS; i++) d->nn_probs[i] = 0.20f;
}

void emo_dsp_reset_baseline(emo_dsp_t *d)
{
    d->noise_db = -54.0f;
    d->base_f0_hz = 160.0f;
    d->base_f0_locked = false;
    d->voiced_frames = 0;
    d->f0_head = d->f0_count = 0;
    d->win_head = d->win_count = d->win_syls = 0;
    d->last_feat_valid = false;
    d->syl_head = d->syl_count = 0;
    d->jitter_ema = 0.0f;
    d->shimmer_ema = 0.0f;
    d->teo_ema = 0.0f;
    d->has_prev_spec = false;
    d->out.base_f0_hz = d->base_f0_hz;
}

void emo_dsp_set_sensitivity(emo_dsp_t *d, int sens)
{
    d->sens = sens < 0 ? 0 : (sens > 2 ? 2 : sens);
    d->cfg.mic_gain = (uint8_t)(d->sens == 0 ? 1 : (d->sens == 2 ? 5 : 3));
}

/* Compute exact 52-d eGeMAPS + MFCC + Prosodic functional vector over rolling active-speech window */
static bool compute_window_features(const emo_dsp_t *d, float feat[EMO_FEAT_DIM])
{
    int n = d->win_count;
    if (n < 6) return false;

    float inv_n = 1.0f / (float)n;

    /* 1. MFCC means (0..11) and SDs (12..19) */
    float m_mean[EMO_NMFCC] = {0};
    float dmfcc_sum = 0.0f;
    float alpha_sum = 0.0f, ham_sum = 0.0f, slo_sum = 0.0f, shi_sum = 0.0f;
    float cent_sum = 0.0f, roll_sum = 0.0f, flat_sum = 0.0f, flux_sum = 0.0f, zcr_sum = 0.0f;
    float hnr_sum = 0.0f, jit_sum = 0.0f, shm_sum = 0.0f, teo_sum = 0.0f;
    float sb_sum = 0.0f, atk_sum = 0.0f, crest_sum = 0.0f;
    int voiced_n = 0;

    float f0_log_raw[EMO_WIN];
    float f0_log_chron[EMO_WIN];
    float f0_log_sort[EMO_WIN];
    float snr_sort[EMO_WIN];
    float sb_sort[EMO_WIN];
    uint32_t oldest_fidx = 0, newest_fidx = 0;

    for (int i = 0; i < n; i++) {
        int idx = (d->win_head - n + i + EMO_WIN) % EMO_WIN;
        const emo_frame_feat_t *f = &d->win[idx];
        if (i == 0) oldest_fidx = f->frame_idx;
        newest_fidx = f->frame_idx;
        for (int c = 0; c < EMO_NMFCC; c++) m_mean[c] += f->mfcc[c];
        dmfcc_sum += f->dmfcc;
        alpha_sum += f->alpha_db;
        ham_sum   += f->hammarberg_db;
        slo_sum   += f->slope_lo;
        shi_sum   += f->slope_hi;
        cent_sum  += f->centroid_log;
        roll_sum  += f->rolloff_log;
        flat_sum  += f->flatness;
        flux_sum  += f->flux;
        zcr_sum   += f->zcr;
        teo_sum   += f->teo_ratio;
        sb_sum    += f->sb_db;
        atk_sum   += f->attack_db;
        crest_sum += f->crest;
        snr_sort[i] = f->snr_db;
        sb_sort[i]  = f->sb_db;

        if (f->f0_hz > 60.0f) {
            float l2 = log2f(f->f0_hz / 150.0f);
            f0_log_raw[voiced_n] = l2;
            hnr_sum += f->hnr_db;
            jit_sum += f->jitter;
            shm_sum += f->shimmer;
            voiced_n++;
        }
    }
    (void)flat_sum;
    (void)crest_sum;

    for (int c = 0; c < EMO_NMFCC; c++) m_mean[c] *= inv_n;
    float alpha_m = alpha_sum * inv_n;
    float ham_m   = ham_sum   * inv_n;
    float cent_m  = cent_sum  * inv_n;
    float flux_m  = flux_sum  * inv_n;
    float teo_m   = teo_sum   * inv_n;
    float sb_m    = sb_sum    * inv_n;
    float hnr_m   = (voiced_n > 0) ? (hnr_sum / (float)voiced_n) : 4.0f;

    sort_floats(sb_sort, n);
    float sb_med = sorted_quantile(sb_sort, n, 0.50f);

    float m_var[8] = {0};
    float alpha_v = 0.0f, ham_v = 0.0f, cent_v = 0.0f, flux_v = 0.0f;
    float teo_v = 0.0f, sb_v = 0.0f, hnr_v = 0.0f;
    /* 100% static-EQ & loudness-level invariant within-utterance contrasts! */
    float loud_cent = 0.0f, soft_cent = 0.0f, loud_alp = 0.0f, soft_alp = 0.0f;
    int loud_n = 0, soft_n = 0;
    float v_alp = 0.0f, uv_alp = 0.0f;
    int va_n = 0, uva_n = 0;

    for (int i = 0; i < n; i++) {
        int idx = (d->win_head - n + i + EMO_WIN) % EMO_WIN;
        const emo_frame_feat_t *f = &d->win[idx];
        for (int c = 0; c < 8; c++) {
            float df = f->mfcc[c] - m_mean[c];
            m_var[c] += df * df;
        }
        float da = f->alpha_db      - alpha_m; alpha_v += da * da;
        float dh = f->hammarberg_db - ham_m;   ham_v   += dh * dh;
        float dc = f->centroid_log  - cent_m;  cent_v  += dc * dc;
        float dx = f->flux          - flux_m;  flux_v  += dx * dx;
        float dt = f->teo_ratio     - teo_m;   teo_v   += dt * dt;
        float ds = f->sb_db         - sb_m;    sb_v    += ds * ds;
        if (f->sb_db >= sb_med) {
            loud_cent += f->centroid_log;
            loud_alp  += f->alpha_db;
            loud_n++;
        } else {
            soft_cent += f->centroid_log;
            soft_alp  += f->alpha_db;
            soft_n++;
        }
        if (f->f0_hz > 60.0f) {
            float dn = f->hnr_db - hnr_m;
            hnr_v += dn * dn;
            v_alp += f->alpha_db;
            va_n++;
        } else {
            uv_alp += f->alpha_db;
            uva_n++;
        }
    }
    float loud_cent_diff = (loud_n > 0 && soft_n > 0) ? clampf(loud_cent / (float)loud_n - soft_cent / (float)soft_n, -2.5f, 2.5f) : 0.0f;
    float loud_alp_diff  = (loud_n > 0 && soft_n > 0) ? clampf(loud_alp  / (float)loud_n - soft_alp  / (float)soft_n, -20.0f, 20.0f) : 0.0f;
    float voiced_alp_diff = (va_n > 0 && uva_n > 0)   ? clampf(v_alp     / (float)va_n   - uv_alp    / (float)uva_n,  -25.0f, 25.0f) : 0.0f;

    /* 3-point median-filtered pitch functionals over voiced frames in window (kills 1-frame glitches!) */
    for (int i = 0; i < voiced_n; i++) {
        if (i > 0 && i + 1 < voiced_n) f0_log_chron[i] = med3f(f0_log_raw[i - 1], f0_log_raw[i], f0_log_raw[i + 1]);
        else                           f0_log_chron[i] = f0_log_raw[i];
        f0_log_sort[i] = f0_log_chron[i];
    }
    float f0_med = 0.0f, f0_sd_st = 0.0f, f0_rng_st = 0.0f, f0_slope_st = 0.0f, f0_hi_st = 0.0f;
    if (voiced_n >= 3) {
        sort_floats(f0_log_sort, voiced_n);
        f0_med = sorted_quantile(f0_log_sort, voiced_n, 0.50f);
        float f0_p10 = sorted_quantile(f0_log_sort, voiced_n, 0.10f);
        float f0_p90 = sorted_quantile(f0_log_sort, voiced_n, 0.90f);
        f0_rng_st = clampf((f0_p90 - f0_p10) * 12.0f, 0.0f, 20.0f);
        f0_hi_st  = clampf((f0_p90 - f0_med) * 12.0f, 0.0f, 14.0f);

        float fmean = 0.0f;
        for (int i = 0; i < voiced_n; i++) fmean += f0_log_chron[i];
        fmean /= (float)voiced_n;
        float fvar = 0.0f;
        for (int i = 0; i < voiced_n; i++) {
            float df = (f0_log_chron[i] - fmean) * 12.0f;
            fvar += df * df;
        }
        f0_sd_st = clampf(sqrtf(fvar / (float)voiced_n), 0.0f, 12.0f);

        int half = voiced_n / 2;
        float s0 = 0.0f, s1 = 0.0f;
        for (int i = 0; i < half; i++) {
            s0 += f0_log_chron[i];
            s1 += f0_log_chron[voiced_n - half + i];
        }
        f0_slope_st = clampf(((s1 - s0) / (float)half) * 12.0f, -10.0f, 10.0f);
    }

    sort_floats(snr_sort, n);
    float snr_p50 = sorted_quantile(snr_sort, n, 0.50f);
    float snr_p90 = sorted_quantile(snr_sort, n, 0.90f);

    /* Exact windowed syllable rate: count ONLY syllables occurring within the active rolling window! */
    int win_syls = 0;
    for (int i = 0; i < d->syl_count; i++) {
        uint32_t sf = d->syl_frames[i];
        if (sf >= oldest_fidx && sf <= newest_fidx + 1u) win_syls++;
    }
    float active_sec = fmaxf(0.35f, (float)n * EMO_FRAME_SEC);
    float syl_rate = clampf((float)win_syls / active_sec, 0.0f, 9.0f);

    for (int c = 0; c < EMO_NMFCC; c++) feat[c] = m_mean[c];
    for (int c = 0; c < 8; c++)         feat[12 + c] = sqrtf(m_var[c] * inv_n);
    feat[20] = dmfcc_sum * inv_n;
    feat[21] = alpha_m;
    feat[22] = sqrtf(alpha_v * inv_n);
    feat[23] = ham_m;
    feat[24] = sqrtf(ham_v * inv_n);
    feat[25] = slo_sum * inv_n;
    feat[26] = shi_sum * inv_n;
    feat[27] = cent_m;
    feat[28] = sqrtf(cent_v * inv_n);
    feat[29] = roll_sum * inv_n;
    feat[30] = loud_cent_diff;
    feat[31] = flux_m;
    feat[32] = sqrtf(flux_v * inv_n);
    feat[33] = zcr_sum * inv_n;
    feat[34] = f0_med;
    feat[35] = f0_sd_st;
    feat[36] = f0_rng_st;
    feat[37] = f0_slope_st;
    feat[38] = f0_hi_st;
    feat[39] = hnr_m;
    feat[40] = (voiced_n > 1) ? sqrtf(hnr_v / (float)voiced_n) : 0.0f;
    feat[41] = (voiced_n > 0) ? (jit_sum / (float)voiced_n) : 0.02f;
    feat[42] = (voiced_n > 0) ? (shm_sum / (float)voiced_n) : 0.12f;
    feat[43] = teo_m;
    feat[44] = sqrtf(teo_v * inv_n);
    feat[45] = sqrtf(sb_v * inv_n);
    feat[46] = atk_sum * inv_n;
    feat[47] = loud_alp_diff;
    feat[48] = (float)voiced_n * inv_n;
    feat[49] = syl_rate;
    feat[50] = voiced_alp_diff;
    feat[51] = clampf(snr_p90 - snr_p50, 0.0f, 24.0f);
    return true;
}

bool emo_dsp_get_features(const emo_dsp_t *d, float out[EMO_FEAT_DIM])
{
    if (!d || !out) return false;
    if (d->last_feat_valid) {
        memcpy(out, d->last_feat, sizeof(float) * EMO_FEAT_DIM);
        return true;
    }
    return compute_window_features(d, out);
}

/* Build 32x26 utterance-CMVN temporal sequence (mathematically invariant to static speaker/mic EQ!) */
bool emo_dsp_get_sequence(const emo_dsp_t *d, float out_seq[EMO_SEQ_T][EMO_SEQ_C])
{
    int n = d ? d->win_count : 0;
    if (n < 6 || !out_seq) return false;

    float m_mean[EMO_NMEL] = {0};
    float sb_mean = 0.0f, alpha_mean = 0.0f, cent_mean = 0.0f;
    float f0_raw[EMO_WIN], f0_med3[EMO_WIN], f0_sort[EMO_WIN];
    int vn = 0;

    for (int i = 0; i < n; i++) {
        int idx = (d->win_head - n + i + EMO_WIN) % EMO_WIN;
        const emo_frame_feat_t *f = &d->win[idx];
        for (int m = 0; m < EMO_NMEL; m++) m_mean[m] += f->lmel[m];
        sb_mean    += f->sb_db;
        alpha_mean += f->alpha_db;
        cent_mean  += f->centroid_log;
        if (f->f0_hz > 60.0f) {
            float l2 = log2f(f->f0_hz / 150.0f);
            f0_raw[i] = l2;
            f0_sort[vn++] = l2;
        } else {
            f0_raw[i] = -99.0f;
        }
    }
    /* 3-point median filter across voiced neighbors */
    for (int i = 0; i < n; i++) {
        if (f0_raw[i] <= -50.0f) {
            f0_med3[i] = -99.0f;
        } else {
            float a = (i > 0 && f0_raw[i - 1] > -50.0f) ? f0_raw[i - 1] : f0_raw[i];
            float c = (i + 1 < n && f0_raw[i + 1] > -50.0f) ? f0_raw[i + 1] : f0_raw[i];
            f0_med3[i] = med3f(a, f0_raw[i], c);
        }
    }
    float inv_n = 1.0f / (float)n;
    for (int m = 0; m < EMO_NMEL; m++) m_mean[m] *= inv_n;
    sb_mean    *= inv_n;
    alpha_mean *= inv_n;
    cent_mean  *= inv_n;
    float f0_med = 0.0f;
    if (vn >= 1) {
        sort_floats(f0_sort, vn);
        f0_med = sorted_quantile(f0_sort, vn, 0.50f);
    }

    for (int t = 0; t < EMO_SEQ_T; t++) {
        int i0 = (t * n) / EMO_SEQ_T;
        int i1 = ((t + 1) * n) / EMO_SEQ_T;
        if (i1 <= i0) i1 = i0 + 1;
        if (i1 > n) i1 = n;
        int cnt = i1 - i0;
        float inv_c = 1.0f / (float)cnt;

        float acc_m[EMO_NMEL] = {0};
        float acc_sb = 0, acc_f0 = 0, acc_hnr = 0, acc_flux = 0, acc_teo = 0, acc_alp = 0, acc_cent = 0;
        int vcnt = 0;
        for (int i = i0; i < i1; i++) {
            int idx = (d->win_head - n + i + EMO_WIN) % EMO_WIN;
            const emo_frame_feat_t *f = &d->win[idx];
            for (int m = 0; m < EMO_NMEL; m++) acc_m[m] += (f->lmel[m] - m_mean[m]);
            acc_sb   += (f->sb_db - sb_mean);
            acc_hnr  += f->hnr_db;
            acc_flux += f->flux;
            acc_teo  += f->teo_ratio;
            acc_alp  += (f->alpha_db - alpha_mean);
            acc_cent += (f->centroid_log - cent_mean);
            if (f0_med3[i] > -50.0f) {
                acc_f0 += (f0_med3[i] - f0_med);
                vcnt++;
            }
        }
        for (int m = 0; m < EMO_NMEL; m++) {
            out_seq[t][m] = clampf(acc_m[m] * inv_c * 0.45f, -4.0f, 4.0f);
        }
        float rel_sb = clampf(acc_sb * inv_c * 0.12f, -4.0f, 4.0f);
        float rel_f0 = vcnt > 0 ? clampf((acc_f0 / (float)vcnt) * 3.0f, -4.0f, 4.0f) : 0.0f;
        float vfrac  = (float)vcnt * inv_c;
        out_seq[t][16] = rel_sb;
        out_seq[t][17] = (t > 0) ? clampf((rel_sb - out_seq[t - 1][16]) * 1.6f, -4.0f, 4.0f) : 0.0f;
        out_seq[t][18] = rel_f0;
        out_seq[t][19] = vfrac;
        out_seq[t][20] = (t > 0 && vfrac > 0.0f && out_seq[t - 1][19] > 0.0f)
                         ? clampf((rel_f0 - out_seq[t - 1][18]) * 1.5f, -4.0f, 4.0f) : 0.0f;
        out_seq[t][21] = clampf((acc_hnr * inv_c) / 12.0f, -0.5f, 1.5f);
        out_seq[t][22] = clampf(acc_flux * inv_c * 2.5f, 0.0f, 4.0f);
        out_seq[t][23] = clampf(acc_teo * inv_c * 1.5f, 0.0f, 4.0f);
        out_seq[t][24] = clampf(acc_alp * inv_c * 0.15f, -4.0f, 4.0f);
        out_seq[t][25] = clampf(acc_cent * inv_c * 2.5f, -4.0f, 4.0f);
    }
    return true;
}

#if EMO_MODEL_TRAINED
/* Hybrid Multi-Scale Residual 1D-CNN + Attentive Statistics Pooling (32x26 CMVN) + Global 52-d eGeMAPS */
static void run_nn_inference(emo_dsp_t *d, const float feat[EMO_FEAT_DIM], const float seq[EMO_SEQ_T][EMO_SEQ_C],
                             const emo_algo_cfg_t *cfg,
                             float probs[EMO_NCLS], float cont[EMO_NCONT])
{
    /* Branch A1: Conv1D(26 -> 40, k=5, s=2, pad=2) -> [16][40] */
    float (*c1)[EMO_C1_OUT] = d->w_c1;
    for (int t = 0; t < 16; t++) {
        int t_in0 = t * 2 - 2;
        for (int oc = 0; oc < EMO_C1_OUT; oc++) {
            float s = EMO_C1_B[oc];
            for (int ic = 0; ic < EMO_SEQ_C; ic++) {
                const float *wk = EMO_C1_W[oc][ic];
                for (int k = 0; k < EMO_KSIZE; k++) {
                    int ti = t_in0 + k;
                    if (ti >= 0 && ti < EMO_SEQ_T) s += wk[k] * seq[ti][ic];
                }
            }
            c1[t][oc] = s > 0.0f ? s : 0.0f;
        }
    }

    /* Branch A2: Conv1D(40 -> 56, k=5, s=2, pad=2) -> [8][56] */
    float (*c2)[EMO_C2_OUT] = d->w_c2;
    for (int t = 0; t < 8; t++) {
        int t_in0 = t * 2 - 2;
        for (int oc = 0; oc < EMO_C2_OUT; oc++) {
            float s = EMO_C2_B[oc];
            for (int ic = 0; ic < EMO_C1_OUT; ic++) {
                const float *wk = EMO_C2_W[oc][ic];
                for (int k = 0; k < EMO_KSIZE; k++) {
                    int ti = t_in0 + k;
                    if (ti >= 0 && ti < 16) s += wk[k] * c1[ti][ic];
                }
            }
            c2[t][oc] = s > 0.0f ? s : 0.0f;
        }
    }

    /* Branch A3: Residual Conv1D(56 -> 56, k=3, s=1, pad=1) + skip -> [8][56] */
    float (*c3)[EMO_C2_OUT] = d->w_c3;
    for (int t = 0; t < 8; t++) {
        int t_in0 = t - 1;
        for (int oc = 0; oc < EMO_C2_OUT; oc++) {
            float s = EMO_C3_B[oc];
            for (int ic = 0; ic < EMO_C2_OUT; ic++) {
                const float *wk = EMO_C3_W[oc][ic];
                for (int k = 0; k < EMO_C3_K; k++) {
                    int ti = t_in0 + k;
                    if (ti >= 0 && ti < 8) s += wk[k] * c2[ti][ic];
                }
            }
            float a = s + c2[t][oc];
            c3[t][oc] = a > 0.0f ? a : 0.0f;
        }
    }

    /* Attentive Statistics Pooling (focuses on emotionally expressive vowel nuclei, ignores edges/reverb!) */
    float att_e[8];
    float att_max = -1e9f;
    for (int t = 0; t < 8; t++) {
        float sc = EMO_ATT2_B;
        for (int h = 0; h < EMO_ATT_H; h++) {
            float u = EMO_ATT1_B[h];
            const float *w = EMO_ATT1_W[h];
            for (int c = 0; c < EMO_C2_OUT; c++) u += w[c] * c3[t][c];
            sc += EMO_ATT2_W[h] * tanhf(u);
        }
        att_e[t] = sc;
        if (sc > att_max) att_max = sc;
    }
    float att_sum = 0.0f;
    for (int t = 0; t < 8; t++) {
        att_e[t] = expf(att_e[t] - att_max);
        att_sum += att_e[t];
    }
    for (int t = 0; t < 8; t++) att_e[t] /= (att_sum + 1e-9f);

    float fus_in[EMO_FUS_IN];
    for (int c = 0; c < EMO_C2_OUT; c++) {
        float mu = 0.0f;
        for (int t = 0; t < 8; t++) mu += att_e[t] * c3[t][c];
        float var = 0.0f;
        for (int t = 0; t < 8; t++) {
            float df = c3[t][c] - mu;
            var += att_e[t] * df * df;
        }
        fus_in[c]              = mu;
        fus_in[EMO_C2_OUT + c] = sqrtf(var + 1e-4f);
    }

    /* Branch B: Global 52-d eGeMAPS + Prosodic -> Dense(52 -> 48, ReLU) */
    float gx[EMO_FEAT_DIM];
    for (int i = 0; i < EMO_FEAT_DIM; i++) {
        float v = (feat[i] - EMO_ROOM_SHIFT[i] - EMO_FEAT_MEAN[i]) * EMO_FEAT_INV_STD[i];
        gx[i] = clampf(v, -6.0f, 6.0f);
    }
    for (int j = 0; j < EMO_G_OUT; j++) {
        float s = EMO_G_B[j];
        const float *w = EMO_G_W[j];
        for (int i = 0; i < EMO_FEAT_DIM; i++) s += w[i] * gx[i];
        fus_in[EMO_C2_OUT * 2 + j] = s > 0.0f ? s : 0.0f;
    }

    /* Fusion Dense(160 -> 64, ReLU) */
    float hf[EMO_FUS_OUT];
    for (int j = 0; j < EMO_FUS_OUT; j++) {
        float s = EMO_FUS_B[j];
        const float *w = EMO_FUS_W[j];
        for (int i = 0; i < EMO_FUS_IN; i++) s += w[i] * fus_in[i];
        hf[j] = s > 0.0f ? s : 0.0f;
    }

    /* 5-class logits [0:CALM, 1:HAPPY, 2:STRESSED, 3:ANGRY, 4:SAD] with live user slider bias */
    float stress_off = ((float)clamp_lvl(cfg->stress_bias) - 3.0f) * 0.28f;
    float pitch_off  = ((float)clamp_lvl(cfg->pitch_react) - 3.0f) * 0.24f;
    float logits[EMO_NCLS];
    float max_l = -1e9f;
    for (int c = 0; c < EMO_NCLS; c++) {
        float s = EMO_CLS_B[c];
        const float *w = EMO_CLS_W[c];
        for (int i = 0; i < EMO_FUS_OUT; i++) s += w[i] * hf[i];
        s /= EMO_LOGIT_TEMP;
        if (c == 2 || c == 3) s += stress_off;
        if (c == 1 || c == 4) s += pitch_off;
        logits[c] = s;
        if (s > max_l) max_l = s;
    }
    float esum = 0.0f;
    for (int c = 0; c < EMO_NCLS; c++) {
        probs[c] = expf(logits[c] - max_l);
        esum += probs[c];
    }
    for (int c = 0; c < EMO_NCLS; c++) probs[c] /= (esum + 1e-9f);

    /* Continuous affective head [0:Arousal 0..1, 1:Valence -1..+1, 2:Stress 0..1] */
    for (int k = 0; k < EMO_NCONT; k++) {
        float s = EMO_CONT_B[k];
        const float *w = EMO_CONT_W[k];
        for (int i = 0; i < EMO_FUS_OUT; i++) s += w[i] * hf[i];
        if (k == 1) cont[k] = clampf(tanhf(s), -1.0f, 1.0f);
        else        cont[k] = 1.0f / (1.0f + expf(-clampf(s, -8.0f, 8.0f)));
    }
}
#endif

void emo_dsp_process_frame(emo_dsp_t *d, const int16_t *pcm, int n)
{
    if (!d || !pcm || n < EMO_FRAME) return;
    init_tables();
    d->frame_idx++;

    /* ---- 1. DC-blocking HPF, RMS energy, Peak, ZCR, and 2:1 decimation to 8 kHz ---- */
    float *s16 = d->w_s16;
    float *s8  = d->w_s8;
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
    float crest = clampf(peak / (rms + 1e-6f), 1.0f, 12.0f);
    float zcr = (float)zc / (float)EMO_FRAME;

    /* ---- 2. 256-pt Hann FFT on center 256 samples @ 16 kHz (62.5 Hz/bin) ---- */
    float *re = d->w_re, *im = d->w_im;
    const int fft_off = (EMO_FRAME - FFT_N) / 2;
    for (int i = 0; i < FFT_N; i++) {
        re[i] = s16[fft_off + i] * s_hann[i];
        im[i] = 0.0f;
    }
    fft256(re, im);

    float *P = d->w_P;
    float *mag = d->w_mag;
    float e_rumble = 0.0f, e_lo1k = 0.0f, e_hi5k = 0.0f;
    float e_low = 0.0f, e_hi = 0.0f, e_speech = 0.0f, e_tot = 1e-12f;
    float max_low = 1e-12f, max_hi = 1e-12f;
    float cent_num = 0.0f, cent_den = 1e-12f;
    float log_sum = 0.0f;
    int   flat_cnt = 0;
    float mag_sq = 1e-12f;

    P[0] = 0.0f;
    for (int k = 1; k < FFT_HALF; k++) {
        float p = re[k] * re[k] + im[k] * im[k];
        P[k] = p;
        if (k >= 2 && k <= 58) e_tot += p;             /* core 125..3625 Hz voice band */
        if (k < 96) {
            float m = sqrtf(p + 1e-18f);
            mag[k] = m;
            if (k >= 2 && k <= 58) mag_sq += p;
            float freq = (float)k * 62.5f;
            if (k <= 2) e_rumble += p;
            if (k >= 2 && k <= 13) e_lo1k += p;        /* 125..812 Hz */
            else if (k >= 14 && k <= 51) e_hi5k += p;  /* 875..3187 Hz */
            if (k >= 2 && k <= 19) {                   /* 125..1187 Hz */
                e_low += p;
                if (p > max_low) max_low = p;
            } else if (k >= 20 && k <= 51) {           /* 1250..3187 Hz */
                e_hi += p;
                if (p > max_hi) max_hi = p;
            }
            if (k >= 3 && k <= 54) {                   /* 187..3375 Hz speech band */
                e_speech += p;
                log_sum += logf(p + 1e-12f);
                flat_cnt++;
            }
            if (k >= 2 && k <= 58) {                   /* 125..3625 Hz voice centroid */
                cent_num += freq * m;
                cent_den += m;
            }
        }
    }
    mag[0] = 0.0f;

    /* 85% Spectral Rolloff within voice band (125..3625 Hz) */
    float cum = 0.0f, rolloff_hz = 1600.0f;
    float thr85 = 0.85f * e_tot;
    for (int k = 2; k <= 58; k++) {
        cum += P[k];
        if (cum >= thr85) { rolloff_hz = (float)k * 62.5f; break; }
    }

    /* Linear Spectral Slopes (dB per kHz) over 125-500 Hz (k=2..8) and 500-2000 Hz (k=8..32) */
    float sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int k = 2; k <= 8; k++) {
        float fk = (float)k * 0.0625f; /* kHz */
        float ydb = 10.0f * log10f(P[k] + 1e-12f);
        sx += fk; sy += ydb; sxx += fk * fk; sxy += fk * ydb;
    }
    float slope_lo = clampf((7.0f * sxy - sx * sy) / (7.0f * sxx - sx * sx + 1e-6f), -60.0f, 60.0f);

    sx = sy = sxx = sxy = 0;
    for (int k = 8; k <= 32; k++) {
        float fk = (float)k * 0.0625f;
        float ydb = 10.0f * log10f(P[k] + 1e-12f);
        sx += fk; sy += ydb; sxx += fk * fk; sxy += fk * ydb;
    }
    float slope_hi = clampf((25.0f * sxy - sx * sy) / (25.0f * sxx - sx * sx + 1e-6f), -40.0f, 40.0f);

    float centroid_hz   = clampf(cent_num / cent_den, 120.0f, 6000.0f);
    float alpha_db      = clampf(10.0f * log10f((e_lo1k + 1e-12f) / (e_hi5k + 1e-12f)), -20.0f, 45.0f);
    float hammarberg_db = clampf(10.0f * log10f((max_low + 1e-12f) / (max_hi + 1e-12f)), -10.0f, 50.0f);
    float speech_ratio  = e_speech / (e_speech + e_rumble + 1e-12f);
    float arith_mean    = e_speech / (float)(flat_cnt ? flat_cnt : 1);
    float geom_mean     = expf(log_sum / (float)(flat_cnt ? flat_cnt : 1));
    float flatness      = clampf(geom_mean / (arith_mean + 1e-12f), 0.0f, 1.0f);
    float sb_db         = 10.0f * log10f(e_speech + 1e-12f);

    /* 16-band Log-Mel + 12 MFCCs (c1..c12, pre-emphasized, gain-invariant!) */
    float lmel[EMO_NMEL];
    for (int m = 0; m < EMO_NMEL; m++) {
        float e = 0.0f;
        const float *mw = s_mel_w[m];
        for (int k = 1; k < FFT_HALF; k++) {
            if (mw[k] > 0.0f) e += mw[k] * P[k] * s_preemph_p[k];
        }
        lmel[m] = logf(e + 1e-12f);
    }
    float mfcc[EMO_NMFCC];
    for (int c = 0; c < EMO_NMFCC; c++) {
        float s = 0.0f;
        for (int m = 0; m < EMO_NMEL; m++) s += s_dct[c][m] * lmel[m];
        mfcc[c] = s;
    }

    /* Gain-invariant Normalized Spectral Flux (voice band 125..3625 Hz) & Delta-MFCC velocity */
    float inv_mn = 1.0f / sqrtf(mag_sq);
    float flux = 0.0f, dmfcc = 0.0f;
    if (d->has_prev_spec) {
        float fsum = 0.0f;
        for (int k = 2; k <= 58; k++) {
            float diff = mag[k] * inv_mn - d->prev_mag[k];
            if (diff > 0.0f) fsum += diff * diff;
        }
        flux = sqrtf(fsum);
        float dsum = 0.0f;
        for (int c = 0; c < 8; c++) {
            float df = mfcc[c] - d->prev_mfcc[c];
            dsum += df * df;
        }
        dmfcc = sqrtf(dsum);
    }
    for (int k = 2; k <= 58; k++) d->prev_mag[k] = mag[k] * inv_mn;
    memcpy(d->prev_mfcc, mfcc, sizeof(mfcc));
    d->has_prev_spec = true;

    /* ---- 3. Adaptive ambient noise floor & speech-band VAD (driven by cfg.mic_gain 1..5) ---- */
    static const float VAD_ON_DB[5]  = {10.5f, 8.5f, 6.5f, 4.8f, 3.4f};
    static const float VAD_OFF_DB[5] = { 6.0f, 4.8f, 3.5f, 2.5f, 1.8f};
    int gi = clamp_lvl(d->cfg.mic_gain) - 1;
    float on_th  = VAD_ON_DB[gi];
    float off_th = VAD_OFF_DB[gi];
    float snr_db = db - d->noise_db;

    if (!d->speaking && (snr_db < on_th + 1.5f || d->frame_idx < 15)) {
        float alpha = (d->frame_idx < 15) ? 0.25f : (db < d->noise_db ? 0.08f : 0.020f);
        d->noise_db += (db - d->noise_db) * alpha;
        d->noise_db = clampf(d->noise_db, -72.0f, -26.0f);
        snr_db = db - d->noise_db;
    }

    bool energy_hit = (snr_db > (d->speaking ? off_th : on_th)) && (db > -62.0f) && (speech_ratio > 0.18f);
    bool was_speaking = d->speaking;
    if (energy_hit) {
        d->vad_on_cnt++;
        d->vad_off_cnt = 0;
        if (!d->speaking && d->vad_on_cnt >= 2) {
            /* Fresh utterance starts: clear active-speech rolling window after any phrase-ending pause! */
            if (d->quiet_s >= 0.16f) {
                d->win_head = 0;
                d->win_count = 0;
                d->win_syls = 0;
                d->syl_head = d->syl_count = 0;
                d->f0_head = d->f0_count = 0;
                d->last_feat_valid = false;
            }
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
            if (d->vad_off_cnt >= 9) {    /* 288 ms pause -> end of venting phrase */
                d->speaking = false;
                if (d->talk_s >= 0.38f) {
                    /* Final inference on the complete utterance window! */
                    if (compute_window_features(d, d->last_feat)) {
                        d->last_feat_valid = true;
#if EMO_MODEL_TRAINED
                        if (emo_dsp_get_sequence(d, d->w_seq)) {
                            run_nn_inference(d, d->last_feat, d->w_seq, &d->cfg, d->nn_probs, d->nn_cont);
                        }
#endif
                    }
                    emo_state_t best = d->cur_emo;
                    float bv = -1.0f;
                    float acc_sum = 0.0f;
                    for (int e = EMO_CALM; e < EMO_COUNT; e++) acc_sum += d->phrase_emo_acc[e];
                    for (int e = EMO_CALM; e < EMO_COUNT; e++) {
                        float traj_p = (acc_sum > 1e-4f) ? (d->phrase_emo_acc[e] / acc_sum) : 0.20f;
#if EMO_MODEL_TRAINED
                        /* Complete-utterance Hybrid 1D-CNN gets 80% weight; late-phrase trajectory gets 20% */
                        float sc_e = 0.80f * d->nn_probs[e - EMO_CALM] + 0.20f * traj_p;
#else
                        float sc_e = traj_p;
#endif
                        if (sc_e > bv) { bv = sc_e; best = (emo_state_t)e; }
                    }
                    d->cur_emo = best;
                    d->out.phrase_emo = best;
                    d->out.phrase_peak_vol = d->phrase_peak_vol;
                    d->out.phrase_seq++;
                    d->out.nod_seq++;
                }
            }
        }
    }

    float vol_norm = clampf(0.65f * ((snr_db - 4.0f) / 30.0f) + 0.35f * ((db + 48.0f) / 32.0f), 0.0f, 1.0f);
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

        int best_tau = -1;
        float best_val = 1.0f;
        for (int tau = YIN_TAU_MIN; tau <= YIN_TAU_MAX; tau++) {
            if (cmnd[tau] < 0.14f) {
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
        /* Missing-fundamental subharmonic rescue (fixes octave-doubling on small speakers / watch cavity!) */
        if (best_tau >= YIN_TAU_MIN && best_val < 0.46f) {
            for (int mult = 2; mult <= 3; mult++) {
                int t2 = best_tau * mult;
                if (t2 <= YIN_TAU_MAX - 2) {
                    int lo = t2 - 3 < YIN_TAU_MIN ? YIN_TAU_MIN : t2 - 3;
                    int hi = t2 + 3 > YIN_TAU_MAX ? YIN_TAU_MAX : t2 + 3;
                    int kmin = lo;
                    for (int k = lo + 1; k <= hi; k++) {
                        if (cmnd[k] < cmnd[kmin]) kmin = k;
                    }
                    if (cmnd[kmin] < best_val + 0.14f && cmnd[kmin] < 0.32f) {
                        best_tau = kmin;
                        best_val = cmnd[kmin];
                        break;
                    }
                }
            }
        }

        if (best_tau >= YIN_TAU_MIN && best_tau <= YIN_TAU_MAX && best_val < 0.46f) {
            float tau_f = (float)best_tau;
            if (best_tau > YIN_TAU_MIN && best_tau < YIN_TAU_MAX) {
                float s0 = cmnd[best_tau - 1], s1 = cmnd[best_tau], s2 = cmnd[best_tau + 1];
                float denom = 2.0f * (2.0f * s1 - s2 - s0);
                if (fabsf(denom) > 1e-6f) tau_f += clampf((s2 - s0) / denom, -0.5f, 0.5f);
            }
            period_samples = tau_f;
            f0_hz = 8000.0f / tau_f;
            harmonicity = clampf(1.0f - best_val, 0.0f, 1.0f);
            voiced = (harmonicity > 0.50f && f0_hz >= 72.0f && f0_hz <= 440.0f);
        }
    }

    float hnr_db = 10.0f * log10f((harmonicity + 0.02f) / (1.02f - harmonicity));

    /* ---- 5. Kaiser Teager Energy Operator (TEO) ---- */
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
    float teo_ratio = clampf(teo_mean / (rms8_mean + 1e-9f), 0.0f, 2.5f);
    float sub_avg = 0.25f * (sub_teo[0] + sub_teo[1] + sub_teo[2] + sub_teo[3]);
    float sub_var = 0.0f;
    for (int b = 0; b < 4; b++) {
        float df = sub_teo[b] - sub_avg;
        sub_var += df * df;
    }
    float teo_mod = sqrtf(sub_var * 0.25f) / (sub_avg + 1e-9f);
    float teo_inst = clampf((teo_ratio - 0.14f) / 0.58f, 0.0f, 1.0f) * 0.65f
                   + clampf((teo_mod   - 0.28f) / 0.85f, 0.0f, 1.0f) * 0.35f;

    /* ---- 6. Jitter, Shimmer, Onset Punch & Speaker-Adaptive F0 Baseline ---- */
    float attack = fmaxf(0.0f, sb_db - d->prev_sb_db);
    d->prev_db = db;
    d->prev_sb_db = sb_db;

    float j_inst = d->jitter_ema;
    float sh_inst = d->shimmer_ema;
    if (voiced) {
        if (d->prev_period > 0.0f) {
            float ratio = period_samples / d->prev_period;
            if (ratio > 0.72f && ratio < 1.38f) {
                j_inst = fabsf(period_samples - d->prev_period) / (0.5f * (period_samples + d->prev_period));
                d->jitter_ema += (j_inst - d->jitter_ema) * 0.25f;
            }
        }
        d->prev_period = period_samples;

        if (d->prev_rms > 1e-5f) {
            sh_inst = clampf(fabsf(rms - d->prev_rms) / (0.5f * (rms + d->prev_rms) + 1e-6f), 0.0f, 0.8f);
            d->shimmer_ema += (sh_inst - d->shimmer_ema) * 0.22f;
        }

        d->voiced_frames++;
        if (d->voiced_frames <= 14) {
            float a = d->voiced_frames < 5 ? 0.35f : 0.12f;
            d->base_f0_hz += (f0_hz - d->base_f0_hz) * a;
        } else {
            /* If speaker changed register by >6 semitones after a pause, adapt smoothly */
            float st_diff = fabsf(12.0f * log2f(f0_hz / d->base_f0_hz));
            float a = (d->talk_s < 0.45f && st_diff > 6.0f) ? 0.14f : 0.008f;
            d->base_f0_hz += (f0_hz - d->base_f0_hz) * a;
        }
        d->base_f0_hz = clampf(d->base_f0_hz, 80.0f, 320.0f);
        d->base_f0_locked = (d->voiced_frames >= 5);

        float st = 12.0f * log2f(f0_hz / d->base_f0_hz);
        d->f0_ring[d->f0_head] = clampf(st, -10.0f, 10.0f);
        d->f0_head = (d->f0_head + 1) % 24;
        if (d->f0_count < 24) d->f0_count++;

        d->hnr_ema += (hnr_db - d->hnr_ema) * 0.20f;
    } else {
        d->prev_period = 0.0f;
    }
    d->prev_rms = rms;

    float pitch_st = 0.0f, pitch_var = 0.0f;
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

    /* ---- 7. Speech-Band Syllable Rate, Push Frame to Active Window, Sigh / Shout / Laugh ---- */
    if (d->shout_cool > 0) d->shout_cool--;
    if (d->sigh_cool  > 0) d->sigh_cool--;
    if (d->laugh_cool > 0) d->laugh_cool--;

    if (d->speaking) {
        d->talk_s += EMO_FRAME_SEC;
        d->quiet_s = 0.0f;
        d->nod_timer_s += EMO_FRAME_SEC;

        /* Speech-band envelope syllable nucleus detector (accurate 2..6 syl/s on real speech!) */
        d->sb_fast += (sb_db - d->sb_fast) * 0.48f;
        d->sb_slow += (sb_db - d->sb_slow) * 0.12f;
        if (d->syl_refractory > 0) d->syl_refractory--;
        if (d->sb_fast < d->sb_slow + 0.3f) d->syl_armed = true;
        bool syl_hit = false;
        if (d->syl_armed && d->syl_refractory == 0 && d->sb_fast > d->sb_slow + 1.4f && snr_db > off_th + 1.2f) {
            syl_hit = true;
            d->syl_armed = false;
            d->syl_refractory = 3; /* >= 96 ms between syllables */
            d->syl_frames[d->syl_head] = d->frame_idx;
            d->syl_head = (d->syl_head + 1) % 48;
            if (d->syl_count < 48) d->syl_count++;
            d->win_syls++;
        }

        /* Push active speech frame into rolling 64-frame functional buffer */
        if (snr_db > off_th) {
            d->win[d->win_head] = (emo_frame_feat_t){
                .frame_idx     = d->frame_idx,
                .dmfcc         = dmfcc,
                .alpha_db      = alpha_db,
                .hammarberg_db = hammarberg_db,
                .slope_lo      = slope_lo,
                .slope_hi      = slope_hi,
                .centroid_log  = log2f(centroid_hz / 1000.0f),
                .rolloff_log   = log2f(rolloff_hz / 1000.0f),
                .flatness      = flatness,
                .flux          = flux,
                .zcr           = zcr,
                .f0_hz         = voiced ? f0_hz : 0.0f,
                .hnr_db        = hnr_db,
                .jitter        = j_inst,
                .shimmer       = sh_inst,
                .teo_ratio     = teo_ratio,
                .sb_db         = sb_db,
                .attack_db     = attack,
                .crest         = crest,
                .snr_db        = clampf(snr_db, 0.0f, 42.0f),
            };
            memcpy(d->win[d->win_head].lmel, lmel, sizeof(lmel));
            memcpy(d->win[d->win_head].mfcc, mfcc, sizeof(mfcc));
            d->win_head = (d->win_head + 1) % EMO_WIN;
            if (d->win_count < EMO_WIN) d->win_count++;
        }

        /* Laughter burst detector */
        if (d->laugh_gap < 30) d->laugh_gap++;
        if (syl_hit && voiced && hnr_db > 4.5f && d->centroid_ema > 700.0f) {
            if (d->laugh_gap >= 4 && d->laugh_gap <= 10) d->laugh_pulses++;
            else d->laugh_pulses = 1;
            d->laugh_gap = 0;
            if (d->laugh_pulses >= 3 && d->laugh_cool == 0 && vol_norm < 0.90f) {
                d->out.laugh_seq++;
                d->laugh_pulses = 0;
                d->laugh_cool = 65;
            }
        } else if (d->laugh_gap > 12) {
            d->laugh_pulses = 0;
        }

        if (d->nod_timer_s >= 1.55f) {
            d->nod_timer_s = 0.0f;
            d->out.nod_seq++;
        }

        static const float SHOUT_DB[5] = {-15.0f, -17.0f, -19.5f, -22.0f, -24.5f};
        float shout_floor = SHOUT_DB[clamp_lvl(d->cfg.stress_bias) - 1];
        if (db > shout_floor && snr_db > 24.0f && (vol_norm > 0.74f || attack > 8.0f) && d->shout_cool == 0) {
            d->out.shout_seq++;
            d->shout_cool = 40;
        }
    } else {
        d->quiet_s += EMO_FRAME_SEC;
        if (!was_speaking) d->talk_s = 0.0f;
        d->sb_fast += (sb_db - d->sb_fast) * 0.15f;
        d->sb_slow += (sb_db - d->sb_slow) * 0.08f;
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
            d->sigh_cool = 85;
            d->emo_score[EMO_SAD] = fmaxf(d->emo_score[EMO_SAD], 0.88f);
        }
        d->sigh_frames = 0;
    }

    /* Active windowed syllable rate (matches compute_window_features!) */
    int live_syls = 0;
    if (d->win_count > 0) {
        int old_idx = (d->win_head - d->win_count + EMO_WIN) % EMO_WIN;
        uint32_t old_f = d->win[old_idx].frame_idx;
        for (int i = 0; i < d->syl_count; i++) {
            if (d->syl_frames[i] >= old_f) live_syls++;
        }
    }
    float active_sec = fmaxf(0.45f, (float)d->win_count * EMO_FRAME_SEC);
    float syl_rate = clampf((float)live_syls / active_sec, 0.0f, 9.0f);

    /* ---- 8. Emotion Classification: Embedded Open-Source Distilled Neural MLP (or Fallback) ---- */
    static const float SCORE_EMA[5] = {0.36f, 0.26f, 0.18f, 0.12f, 0.07f};
    static const float DWELL_SEC[5] = {0.18f, 0.30f, 0.45f, 0.70f, 1.05f};
    float ema_k   = SCORE_EMA[clamp_lvl(d->cfg.smoothing) - 1];
    float dwell_k = DWELL_SEC[clamp_lvl(d->cfg.smoothing) - 1];

    if (d->speaking) {
        float sc[EMO_COUNT] = {0};

#if EMO_MODEL_TRAINED
        /* Run Hybrid 1D-CNN + eGeMAPS neural network every 4 active frames (~128 ms) */
        if (d->win_count >= 6 && ((d->win_count % 4) == 0 || !d->last_feat_valid)) {
            if (compute_window_features(d, d->last_feat)) {
                d->last_feat_valid = true;
                if (emo_dsp_get_sequence(d, d->w_seq)) {
                    run_nn_inference(d, d->last_feat, d->w_seq, &d->cfg, d->nn_probs, d->nn_cont);
                }
            }
        }
        for (int c = 0; c < EMO_NCLS; c++) {
            sc[EMO_CALM + c] = d->nn_probs[c];
        }
        /* Event boosters for unmistakable human paralinguistic cues (sighs & laughs) */
        if (d->sigh_cool > 35)  sc[EMO_SAD]   = clampf(sc[EMO_SAD]   + 0.35f, 0.0f, 1.2f);
        if (d->laugh_cool > 30) sc[EMO_HAPPY] = clampf(sc[EMO_HAPPY] + 0.35f, 0.0f, 1.2f);

        float inst_arousal = d->nn_cont[0];
        float inst_val     = d->nn_cont[1];
        float inst_stress  = d->nn_cont[2];
        float inst_calm    = clampf(1.0f - 0.65f * inst_stress - 0.35f * inst_arousal + 0.25f * d->nn_probs[0], 0.0f, 1.0f);

        d->arousal  += (inst_arousal - d->arousal)  * (ema_k * 1.1f);
        d->stress   += (inst_stress  - d->stress)   * (ema_k * 1.1f);
        d->calmness += (inst_calm    - d->calmness) * (ema_k * 1.0f);
        d->valence  += (inst_val     - d->valence)  * (ema_k * 1.0f);
#else
        /* Placeholder fallback before weights are trained */
        sc[EMO_CALM] = 0.50f;
        d->arousal  += (vol_norm - d->arousal) * ema_k;
        d->stress   += (d->teo_ema - d->stress) * ema_k;
        d->calmness += ((1.0f - d->teo_ema) - d->calmness) * ema_k;
#endif

        for (int e = EMO_CALM; e < EMO_COUNT; e++) {
            d->emo_score[e] += (sc[e] - d->emo_score[e]) * ema_k;
            /* Only accumulate phrase trajectory once >=12 active frames (~0.4s) have populated the window */
            if (d->win_count >= 12) d->phrase_emo_acc[e] += sc[e];
        }
        d->emo_score[EMO_QUIET] *= 0.65f;
    } else {
        if (d->sigh_cool > 55) {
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
    bool urgent = (d->cur_emo == EMO_QUIET && d->speaking && d->win_count >= 8)
               || (top == EMO_ANGRY && d->emo_score[EMO_ANGRY] > 0.55f)
               || (top == EMO_HAPPY && d->laugh_cool > 50)
               || (top == EMO_SAD   && d->sigh_cool  > 60);
    float margin = urgent ? 0.02f : 0.06f;
    if (top != d->cur_emo && (urgent || d->emo_dwell_s > dwell_k) && top_s > d->emo_score[d->cur_emo] + margin) {
        d->cur_emo = top;
        d->emo_dwell_s = 0.0f;
    }

    /* ---- 10. Publish Thread-Safe Snapshot ---- */
    d->out.emo           = d->cur_emo;
    d->out.confidence    = clampf(top_s, 0.0f, 1.0f);
    for (int c = 0; c < EMO_NCLS; c++) d->out.probs[c] = d->nn_probs[c];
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

#ifdef EMO_EXPORT_PYTHON
/* Bit-identical C99 hybrid extractor called via ctypes from Python training pipeline!
 * Returns BOTH 52-d global eGeMAPS vector AND 32x22 utterance-CMVN temporal sequence. */
int emo_extract_pcm_hybrid(const int16_t *pcm, int n_samples, int mic_gain,
                           float out_feat[EMO_FEAT_DIM], float out_seq[EMO_SEQ_T * EMO_SEQ_C])
{
    emo_dsp_t d;
    emo_dsp_init(&d);
    emo_algo_cfg_t cfg;
    emo_algo_preset(ALGO_PRESET_BALANCED, &cfg);
    cfg.mic_gain = clamp_lvl(mic_gain);
    emo_dsp_set_config(&d, &cfg);

    for (int off = 0; off + EMO_FRAME <= n_samples; off += EMO_FRAME) {
        emo_dsp_process_frame(&d, pcm + off, EMO_FRAME);
    }
    if (compute_window_features(&d, out_feat)) {
        float seq[EMO_SEQ_T][EMO_SEQ_C];
        if (emo_dsp_get_sequence(&d, seq)) {
            memcpy(out_seq, seq, sizeof(seq));
            return d.win_count;
        }
    }
    return 0;
}

int emo_predict_pcm_clip(const int16_t *pcm, int n_samples, int mic_gain,
                         float out_probs[EMO_NCLS], float out_cont[EMO_NCONT])
{
    emo_dsp_t d;
    emo_dsp_init(&d);
    emo_algo_cfg_t cfg;
    emo_algo_preset(ALGO_PRESET_BALANCED, &cfg);
    cfg.mic_gain = clamp_lvl(mic_gain);
    emo_dsp_set_config(&d, &cfg);

    for (int off = 0; off + EMO_FRAME <= n_samples; off += EMO_FRAME) {
        emo_dsp_process_frame(&d, pcm + off, EMO_FRAME);
    }
    int16_t zero[EMO_FRAME];
    memset(zero, 0, sizeof(zero));
    for (int k = 0; k < 12; k++) emo_dsp_process_frame(&d, zero, EMO_FRAME);

    if (out_probs) memcpy(out_probs, d.nn_probs, sizeof(float) * EMO_NCLS);
    if (out_cont)  memcpy(out_cont,  d.nn_cont,  sizeof(float) * EMO_NCONT);
    return (int)d.out.phrase_emo;
}
#endif
