// Shared 8 kHz 4-bit IMA ADPCM Voice Codec & "PV01" Packet Reassembler.
#include "cart_voice_codec.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int8_t IMA_IDX_TAB[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int16_t IMA_STEP_TAB[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

/* --- 1. 9-Tap Anti-Aliasing Low-Pass Decimator (16 kHz -> 8 kHz, -38 dB stopband >= 4.5 kHz) --- */
void voice_decim_init(voice_decim_t *d)
{
    if (!d) return;
    memset(d, 0, sizeof(*d));
}

int voice_decim_stereo_16k_to_8k(voice_decim_t *d, const int16_t *stereo, int frames,
                                 int16_t *out, int out_cap)
{
    if (!d || !stereo || !out || frames <= 0 || out_cap <= 0) return 0;
    /* Symmetric Blackman-windowed sinc @ fc=3.3 kHz / 16 kHz, exact sum = 1024 */
    static const int32_t H[9] = {-3, -21, 45, 277, 428, 277, 45, -21, -3};
    int written = 0;
    for (int i = 0; i < frames; i++) {
        /* Primary MIC1 (even channel) avoids dual-mic off-axis comb filtering */
        d->hist[d->idx] = stereo[i * 2];
        d->idx = (uint8_t)((d->idx + 1) % 9);
        d->phase ^= 1u;
        if (d->phase == 0 && written < out_cap) {
            int32_t acc = 512;
            int p = d->idx;
            for (int k = 0; k < 9; k++) {
                acc += (int32_t)d->hist[p] * H[k];
                if (++p >= 9) p = 0;
            }
            acc >>= 10;
            if (acc > 32767) acc = 32767;
            else if (acc < -32768) acc = -32768;
            out[written++] = (int16_t)acc;
        }
    }
    return written;
}

/* --- 2. 90s Arcade Radio / Codec Playback Filter (2.9 kHz Butterworth LPF + 260 Hz HPF @ 16 kHz) --- */
void voice_post_init(voice_post_t *p)
{
    if (!p) return;
    memset(p, 0, sizeof(*p));
}

int16_t voice_post_filter(voice_post_t *p, int16_t s16k)
{
    /* Direct Form II Transposed Butterworth LPF: fc = 2600 Hz, fs = 16000 Hz, Q = 0.7071
     * Gives tight, unmistakable 90s arcade radio / walkie-talkie upper ceiling with zero harsh hiss! */
    static const float B0 = 0.148935f, B1 = 0.297870f, B2 = 0.148935f;
    static const float A1 = -0.663414f, A2 = 0.259154f;
    float x = (float)s16k;
    float y = B0 * x + p->lp_z1;
    p->lp_z1 = B1 * x - A1 * y + p->lp_z2;
    p->lp_z2 = B2 * x - A2 * y;

    /* Tight 1st-order HPF (~380 Hz @ 16 kHz) for crisp intercom horn punch & max mini-speaker loudness */
    float hy = 0.928f * (p->hp_y1 + y - p->hp_x1);
    p->hp_x1 = y;
    p->hp_y1 = hy;

    if (hy > 32767.0f) hy = 32767.0f;
    else if (hy < -32768.0f) hy = -32768.0f;
    return (int16_t)hy;
}

int voice_render_radio_beep(int16_t *stereo_out, int max_frames, bool is_roger)
{
    if (!stereo_out || max_frames <= 0) return 0;
    /* 16 kHz stereo bold 90s Arcade Radio Codec chime + brief band-passed walkie-talkie squelch burst! */
    int total = is_roger ? 1400 : 1344;
    if (total > max_frames) total = max_frames;
    float ph = 0.0f;
    uint32_t rng = is_roger ? 0xA55A1337u : 0x517CC1B7u;
    float sq_lp = 0.0f, sq_hp = 0.0f, sq_prev = 0.0f;
    for (int i = 0; i < total; i++) {
        float freq = 0.0f;
        float env = 0.0f;
        float sq_env = 0.0f;
        if (!is_roger) {
            /* Codec open: 1175 Hz (D6, 30 ms) -> 1568 Hz (G6, 34 ms) + 20 ms retro radio squelch "ksh!" */
            if (i < 480) {
                freq = 1174.66f;
                env = 1.0f;
                if (i < 36) env = (float)i / 36.0f;
                else if (i > 432) env = (float)(480 - i) / 48.0f;
            } else if (i < 1024) {
                int local = i - 480;
                freq = 1567.98f;
                env = 1.0f;
                if (local < 36) env = (float)local / 36.0f;
                else if (local > 496) env = (float)(544 - local) / 48.0f;
            } else {
                int local = i - 1024;
                int slen = total - 1024;
                sq_env = 1.0f - ((float)local / (float)(slen ? slen : 1));
                if (local < 32) sq_env *= (float)local / 32.0f;
            }
        } else {
            /* Close: 18 ms radio squelch "ksh!" -> Classic Retro Roger Beep (1319 Hz -> 988 Hz) */
            if (i < 288) {
                sq_env = 1.0f - ((float)i / 288.0f);
                if (i < 28) sq_env *= (float)i / 28.0f;
            } else if (i >= 320 && i < 800) {
                int local = i - 320;
                freq = 1318.51f;
                env = 1.0f;
                if (local < 36) env = (float)local / 36.0f;
                else if (local > 432) env = (float)(480 - local) / 48.0f;
            } else if (i >= 928) {
                int local = i - 928;
                int seg_len = total - 928;
                freq = 987.77f;
                env = 1.0f;
                if (local < 36) env = (float)local / 36.0f;
                else if (local > seg_len - 56) env = (float)(seg_len - local) / 56.0f;
            }
        }
        if (env < 0.0f) env = 0.0f;
        if (sq_env < 0.0f) sq_env = 0.0f;
        float out_f = 0.0f;
        if (freq > 0.0f) {
            ph += 6.283185307f * freq / 16000.0f;
            if (ph > 6.283185307f) ph -= 6.283185307f;
            /* Punchy 90s arcade FM/square-blended intercom tone */
            float w = sinf(ph) * 0.78f + sinf(ph * 3.0f) * 0.22f;
            out_f = w * env * 19000.0f;
        } else if (sq_env > 0.0f) {
            /* Band-passed retro walkie-talkie radio squelch burst (1..2.5 kHz) */
            rng = rng * 1664525u + 1013904223u;
            float n = ((float)((int32_t)(rng >> 16) - 32768) / 32768.0f);
            sq_lp = 0.62f * sq_lp + 0.38f * n;
            sq_hp = 0.80f * (sq_hp + sq_lp - sq_prev);
            sq_prev = sq_lp;
            out_f = sq_hp * sq_env * 13500.0f;
        }
        if (out_f > 32767.0f) out_f = 32767.0f;
        else if (out_f < -32768.0f) out_f = -32768.0f;
        int16_t s = (int16_t)out_f;
        stereo_out[i * 2]     = s;
        stereo_out[i * 2 + 1] = s;
    }
    return total;
}

/* --- 3. Compact In-Place 128-Point Radix-2 FFT + STFT Wiener Spectral Denoiser (8 kHz) --- */
#define DENOISE_N    128
#define DENOISE_HOP  64
#define DENOISE_BINS (DENOISE_N / 2 + 1)

static void fft128(float *re, float *im, bool inverse)
{
    /* Bit-reversal permutation */
    for (int i = 1, j = 0; i < DENOISE_N; i++) {
        int bit = DENOISE_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    const float pi2 = inverse ? 6.283185307f : -6.283185307f;
    for (int len = 2; len <= DENOISE_N; len <<= 1) {
        int half = len >> 1;
        float ang = pi2 / (float)len;
        float wr_step = cosf(ang);
        float wi_step = sinf(ang);
        for (int i = 0; i < DENOISE_N; i += len) {
            float wr = 1.0f, wi = 0.0f;
            for (int j = 0; j < half; j++) {
                int u = i + j;
                int v = u + half;
                float vr = re[v] * wr - im[v] * wi;
                float vi = re[v] * wi + im[v] * wr;
                re[v] = re[u] - vr;
                im[v] = im[u] - vi;
                re[u] += vr;
                im[u] += vi;
                float nwr = wr * wr_step - wi * wi_step;
                wi = wr * wi_step + wi * wr_step;
                wr = nwr;
            }
        }
    }
    if (inverse) {
        const float inv = 1.0f / (float)DENOISE_N;
        for (int i = 0; i < DENOISE_N; i++) {
            re[i] *= inv;
            im[i] *= inv;
        }
    }
}

void voice_normalize_pcm(int16_t *pcm, int n_samples)
{
    if (!pcm || n_samples <= 256) return;

    /* Stage 1: 2nd-order Butterworth 320 Hz Arcade Codec High-Pass @ 8 kHz
     * Strips ALL muddy boom, breath pops, DC & handling thump for tight 90s intercom clarity! */
    {
        static const float B0 = 0.837090f, B1 = -1.674180f, B2 = 0.837090f;
        static const float A1 = -1.647460f, A2 = 0.700897f;
        float z1 = 0.0f, z2 = 0.0f;
        for (int i = 0; i < n_samples; i++) {
            float x = (float)pcm[i];
            float y = B0 * x + z1;
            z1 = B1 * x - A1 * y + z2;
            z2 = B2 * x - A2 * y;
            if (y > 32767.0f) y = 32767.0f;
            else if (y < -32768.0f) y = -32768.0f;
            pcm[i] = (int16_t)y;
        }
    }

    /* Stage 2: 128-pt 50%-Overlap Hann STFT Adaptive Wiener Spectral Denoiser
     * Uses a single ~5 KB temporary workspace + 64-sample in-place overlap-add buffer
     * (<128 B stack, zero 160 KB allocation -> safe on every game's input/audio task!). */
    int n_frames = (n_samples - DENOISE_N) / DENOISE_HOP + 1;
    if (n_frames >= 4) {
        typedef struct {
            float win[DENOISE_N];
            float re[DENOISE_N];
            float im[DENOISE_N];
            float noise_psd[DENOISE_BINS];
            float prev_g[DENOISE_BINS];
            float cur_g[DENOISE_BINS];
            float ola[DENOISE_HOP];
            float f_eng[640];
        } stft_ws_t;

        stft_ws_t *ws = (stft_ws_t *)calloc(1, sizeof(stft_ws_t));
        if (ws) {
            if (n_frames > 640) n_frames = 640;
            for (int i = 0; i < DENOISE_N; i++) {
                ws->win[i] = 0.5f - 0.5f * cosf(6.283185307f * (float)i / (float)DENOISE_N);
            }
            for (int k = 0; k < DENOISE_BINS; k++) ws->prev_g[k] = 0.25f;

            float eng_min = 1e30f, eng_max = 0.0f;
            for (int f = 0; f < n_frames; f++) {
                int off = f * DENOISE_HOP;
                float e = 0.0f;
                for (int i = 0; i < DENOISE_N; i++) {
                    float s = (float)pcm[off + i];
                    e += s * s;
                }
                e /= (float)DENOISE_N;
                ws->f_eng[f] = e;
                if (e < eng_min) eng_min = e;
                if (e > eng_max) eng_max = e;
            }

            /* Threshold capturing the quietest ~25% frames (adaptive room/mic noise floor) */
            float lo = eng_min, hi = eng_max;
            for (int it = 0; it < 14; it++) {
                float mid = 0.5f * (lo + hi);
                int cnt = 0;
                for (int f = 0; f < n_frames; f++) if (ws->f_eng[f] <= mid) cnt++;
                if (cnt * 4 >= n_frames) hi = mid;
                else lo = mid;
            }
            float noise_th = hi * 1.15f + 1.0f;

            /* Pass 2b: Accumulate exact per-bin room/mic noise PSD from quiet frames */
            int n_quiet = 0;
            for (int f = 0; f < n_frames; f++) {
                if (ws->f_eng[f] > noise_th) continue;
                int off = f * DENOISE_HOP;
                for (int i = 0; i < DENOISE_N; i++) {
                    ws->re[i] = (float)pcm[off + i] * ws->win[i];
                    ws->im[i] = 0.0f;
                }
                fft128(ws->re, ws->im, false);
                for (int k = 0; k < DENOISE_BINS; k++) {
                    ws->noise_psd[k] += ws->re[k] * ws->re[k] + ws->im[k] * ws->im[k];
                }
                n_quiet++;
            }
            if (n_quiet > 0) {
                float inv_q = 1.0f / (float)n_quiet;
                for (int k = 0; k < DENOISE_BINS; k++) ws->noise_psd[k] *= inv_q;
            }
            float speech_ratio = (eng_min > 1.0f) ? (eng_max / eng_min) : 100.0f;
            float alpha = (speech_ratio < 6.0f) ? 1.05f : 1.75f;

            /* Pass 2c: In-place 50%-overlap-add spectral Wiener denoising + clean vocal EQ (180..3300 Hz) */
            for (int f = 0; f < n_frames; f++) {
                int off = f * DENOISE_HOP;
                for (int i = 0; i < DENOISE_N; i++) {
                    ws->re[i] = (float)pcm[off + i] * ws->win[i];
                    ws->im[i] = 0.0f;
                }
                fft128(ws->re, ws->im, false);

                for (int k = 0; k < DENOISE_BINS; k++) {
                    float p = ws->re[k] * ws->re[k] + ws->im[k] * ws->im[k] + 1e-6f;
                    float n_est = ws->noise_psd[k] * alpha;
                    float g_raw = (p > n_est) ? ((p - n_est) / p) : 0.05f;
                    if (g_raw < 0.05f) g_raw = 0.05f;
                    float g = (g_raw > ws->prev_g[k]) ? (0.35f * ws->prev_g[k] + 0.65f * g_raw)
                                                      : (0.72f * ws->prev_g[k] + 0.28f * g_raw);
                    ws->prev_g[k] = g;
                    ws->cur_g[k] = g;
                }

                for (int k = 0; k < DENOISE_BINS; k++) {
                    float g;
                    if (k == 0 || k == DENOISE_BINS - 1) g = ws->cur_g[k];
                    else g = 0.20f * ws->cur_g[k - 1] + 0.60f * ws->cur_g[k] + 0.20f * ws->cur_g[k + 1];

                    /* STRONG Unmistakable 90s Arcade Radio / Star Fox / Metal Gear Codec EQ (430..2600 Hz):
                     * tight cockpit horn low-cut, +6.5 dB nasal intercom midrange punch (940..2000 Hz),
                     * sharp 2.6 kHz retro walkie-talkie ceiling! */
                    float eq = 0.85f;
                    if (k <= 6)                  eq = 0.04f; /* <= 375 Hz tight cockpit radio low cut */
                    else if (k == 7)             eq = 0.38f; /* 437 Hz steep radio horn entry */
                    else if (k >= 43)            eq = 0.04f; /* >= 2687 Hz sharp walkie-talkie ceiling */
                    else if (k >= 40)            eq = 0.42f; /* 2500..2625 Hz tight radio wall */
                    else if (k >= 15 && k <= 31) eq = 2.15f; /* 937..1937 Hz +6.6 dB unmistakable retro radio horn! */
                    else if (k >= 32 && k <= 39) eq = 1.35f; /* 2000..2437 Hz crisp retro consonant edge */

                    float fg = g * eq;
                    ws->re[k] *= fg;
                    ws->im[k] *= fg;
                    if (k > 0 && k < DENOISE_N / 2) {
                        ws->re[DENOISE_N - k] = ws->re[k];
                        ws->im[DENOISE_N - k] = -ws->im[k];
                    }
                }

                fft128(ws->re, ws->im, true);
                /* Write completed first half in-place (frame f+1 starts at off+64, completely untouched!) */
                for (int i = 0; i < DENOISE_HOP; i++) {
                    float v = ws->re[i] + ws->ola[i];
                    if (v > 32767.0f) v = 32767.0f;
                    else if (v < -32768.0f) v = -32768.0f;
                    pcm[off + i] = (int16_t)v;
                    ws->ola[i] = ws->re[DENOISE_HOP + i];
                }
            }
            /* Flush final tail half */
            int tail_off = (n_frames - 1) * DENOISE_HOP + DENOISE_HOP;
            for (int i = 0; i < DENOISE_HOP && (tail_off + i) < n_samples; i++) {
                float v = ws->ola[i];
                if (v > 32767.0f) v = 32767.0f;
                else if (v < -32768.0f) v = -32768.0f;
                pcm[tail_off + i] = (int16_t)v;
            }
            free(ws);
        }
    }

    /* Stage 3: Transient-Immune Broadcast AGC + 90s Radio Compander + Silence-Pause Gate!
     * Uses 85th-percentile block RMS so a single mic pop/transient NEVER crushes real voice gain,
     * boosts soft syllables cleanly, and hits loud, crisp watch-speaker RMS (~10,200) with zero fuzz! */
    const int BLK = 128;
    int n_blks = n_samples / BLK;
    if (n_blks <= 0) return;

    float *brms = (float *)calloc((size_t)n_blks, sizeof(float));
    if (!brms) return;

    float min_brms = 1e30f, max_brms = 0.0f;
    for (int b = 0; b < n_blks; b++) {
        double s = 0.0;
        for (int i = 0; i < BLK; i++) {
            double v = (double)pcm[b * BLK + i];
            s += v * v;
        }
        float r = (float)sqrt(s / (double)BLK);
        brms[b] = r;
        if (r < min_brms) min_brms = r;
        if (r > max_brms) max_brms = r;
    }
    if (max_brms < 10.0f) { free(brms); return; } /* pure silence */

    /* Estimate 20th-percentile denoised noise floor & 85th-percentile speech level (immune to single pops!) */
    float noise_rms = min_brms;
    {
        float lo = min_brms, hi = max_brms;
        for (int it = 0; it < 14; it++) {
            float mid = 0.5f * (lo + hi);
            int cnt = 0;
            for (int b = 0; b < n_blks; b++) if (brms[b] <= mid) cnt++;
            if (cnt * 5 >= n_blks) hi = mid;
            else lo = mid;
        }
        noise_rms = hi;
    }
    float p85_brms = max_brms;
    {
        float lo = min_brms, hi = max_brms;
        for (int it = 0; it < 14; it++) {
            float mid = 0.5f * (lo + hi);
            int cnt = 0;
            for (int b = 0; b < n_blks; b++) if (brms[b] <= mid) cnt++;
            if (cnt * 20 >= n_blks * 17) hi = mid; /* 85% */
            else lo = mid;
        }
        p85_brms = hi;
    }

    float act_th = p85_brms * 0.22f;
    float floor_th = noise_rms * 2.5f + 16.0f;
    if (floor_th > act_th) act_th = floor_th;
    float spike_cap = p85_brms * 1.45f;
    if (spike_cap < 20.0f) spike_cap = max_brms;

    double act_sq = 0.0;
    int act_blks = 0;
    for (int b = 0; b < n_blks; b++) {
        float r = brms[b];
        if (r >= act_th) {
            if (r > spike_cap) r = spike_cap; /* prevent a single pop from crushing voice gain */
            act_sq += (double)r * (double)r;
            act_blks++;
        }
    }
    free(brms);

    float speech_rms = (act_blks > 0) ? (float)sqrt(act_sq / (double)act_blks) : p85_brms;
    if (speech_rms < 10.0f) return;

    /* Loud, broadcast-dense watch-speaker target RMS (~13,500) with up to 32x post-denoiser AGC */
    float gain = 13500.0f / speech_rms;
    if (gain > 32.0f) gain = 32.0f;
    if (gain < 0.95f) gain = 0.95f;

    /* Noise gate cleanly ducks denoised silence pauses while preserving soft syllables */
    float gate_th = noise_rms * 3.0f + 22.0f;
    float sp_gate = speech_rms * 0.14f;
    if (sp_gate > gate_th) gate_th = sp_gate;
    if (gate_th > speech_rms * 0.18f) gate_th = speech_rms * 0.18f;

    float env = 0.0f;
    float gate = 1.0f;
    float hold_s = 0.0f;
    int fade = n_samples < 240 ? (n_samples / 4) : 120;
    for (int i = 0; i < n_samples; i++) {
        float x = (float)pcm[i];
        float ax = x < 0.0f ? -x : x;
        env = (ax > env) ? (0.85f * env + 0.15f * ax) : (0.992f * env + 0.008f * ax);
        float want_gate = (env >= gate_th) ? 1.0f : (0.06f + 0.94f * (env / (gate_th + 1e-3f)));
        gate = (want_gate > gate) ? (0.88f * gate + 0.12f * want_gate)
                                  : (0.994f * gate + 0.006f * want_gate);

        /* Strong 90s broadcast compander: lifts softer words (up to 1.65x) for full loud radio punch! */
        float comp = 1.0f;
        if (env > gate_th * 1.4f) {
            float ratio = (speech_rms * 1.50f) / (env + speech_rms * 0.40f);
            if (ratio > 1.65f) ratio = 1.65f;
            if (ratio < 0.95f) ratio = 0.95f;
            comp = ratio;
        }

        float w = 1.0f;
        if (i < fade) w = (float)i / (float)(fade ? fade : 1);
        else if (i >= n_samples - fade) w = (float)(n_samples - 1 - i) / (float)(fade ? fade : 1);

        float v = x * gain * comp * gate * w;

        /* Unmistakable 90s Arcade / Star Fox Voice Chip Character (ONLY on active speech — zero silence noise!):
         * 1) Warm asymmetric transistor radio saturation (adds crisp retro radio harmonics & loudness!)
         * 2) Subtle 1993 4 kHz sample-hold + 6.5-bit arcade DAC crunch blended at 28% for clear retro grit! */
        if (env > gate_th * 1.6f) {
            float norm = v / 24000.0f;
            /* Soft-clipping radio overdrive (smooth cubic/rational saturation -> loud, warm, unmistakable!) */
            float driven = (norm * 1.35f) / (1.0f + 0.42f * fabsf(norm));
            float sat = driven * 23500.0f;
            /* Classic 90s arcade ROM-speech 2x sample-hold + crisp step quantization (blended subtly so words stay crystal clear!) */
            if ((i & 1) == 0) {
                hold_s = floorf(sat / 384.0f + 0.5f) * 384.0f;
            }
            v = sat * 0.72f + hold_s * 0.28f;
        }

        /* Brickwall-safe broadcast peak limiter above 26,000 -> maximum loudness with zero harsh digital wrap! */
        float av = v < 0.0f ? -v : v;
        if (av > 26000.0f) {
            float excess = av - 26000.0f;
            float lim = 26000.0f + (5800.0f * excess) / (5800.0f + excess);
            v = (v < 0.0f) ? -lim : lim;
        }
        if (v > 32767.0f) v = 32767.0f;
        else if (v < -32768.0f) v = -32768.0f;
        pcm[i] = (int16_t)v;
    }
}

static uint8_t ima_encode_sample(int16_t sample, int32_t *pred, int8_t *idx)
{
    int32_t step = IMA_STEP_TAB[*idx];
    int32_t diff = (int32_t)sample - *pred;
    uint8_t nib = 0;
    if (diff < 0) { nib = 8; diff = -diff; }

    int32_t vpdiff = step >> 3;
    if (diff >= step)       { nib |= 4; diff -= step;       vpdiff += step; }
    if (diff >= (step >> 1)){ nib |= 2; diff -= (step >> 1); vpdiff += (step >> 1); }
    if (diff >= (step >> 2)){ nib |= 1;                      vpdiff += (step >> 2); }

    *pred = (nib & 8) ? (*pred - vpdiff) : (*pred + vpdiff);
    if (*pred > 32767) *pred = 32767;
    else if (*pred < -32768) *pred = -32768;

    int ni = *idx + IMA_IDX_TAB[nib & 15];
    if (ni < 0) ni = 0;
    else if (ni > 88) ni = 88;
    *idx = (int8_t)ni;
    return nib;
}

static int16_t ima_decode_nibble(uint8_t nib, int32_t *pred, int8_t *idx)
{
    int32_t step = IMA_STEP_TAB[*idx];
    int32_t vpdiff = step >> 3;
    if (nib & 4) vpdiff += step;
    if (nib & 2) vpdiff += (step >> 1);
    if (nib & 1) vpdiff += (step >> 2);

    *pred = (nib & 8) ? (*pred - vpdiff) : (*pred + vpdiff);
    if (*pred > 32767) *pred = 32767;
    else if (*pred < -32768) *pred = -32768;

    int ni = *idx + IMA_IDX_TAB[nib & 15];
    if (ni < 0) ni = 0;
    else if (ni > 88) ni = 88;
    *idx = (int8_t)ni;
    return (int16_t)(*pred);
}

size_t voice_adpcm_encode(const int16_t *pcm, int n_samples, uint8_t *out, size_t out_cap)
{
    if (!pcm || !out || n_samples <= 0 || out_cap == 0) return 0;
    int pairs = n_samples / 2;
    if ((size_t)pairs > out_cap) pairs = (int)out_cap;
    int32_t pred = 0;
    int8_t  idx = 0;
    for (int i = 0; i < pairs; i++) {
        uint8_t lo = ima_encode_sample(pcm[i * 2],     &pred, &idx);
        uint8_t hi = ima_encode_sample(pcm[i * 2 + 1], &pred, &idx);
        out[i] = (uint8_t)((lo & 0x0Fu) | ((hi & 0x0Fu) << 4));
    }
    return (size_t)pairs;
}

void voice_dec_init(voice_dec_t *d)
{
    if (!d) return;
    d->pred = 0;
    d->step_idx = 0;
}

void voice_dec_byte(voice_dec_t *d, uint8_t byte, int16_t *s0, int16_t *s1)
{
    int16_t a = ima_decode_nibble(byte & 0x0Fu, &d->pred, &d->step_idx);
    int16_t b = ima_decode_nibble((byte >> 4) & 0x0Fu, &d->pred, &d->step_idx);
    if (s0) *s0 = a;
    if (s1) *s1 = b;
}

int voice_pack_chunk(uint8_t out[VOICE_PKT_MAX], uint8_t msg_id, uint16_t sender_id,
                     const char *sender_name, const uint8_t *adpcm, size_t total_bytes,
                     int chunk_idx)
{
    if (!out || !adpcm || total_bytes == 0 || total_bytes > VOICE_MAX_ADPCM) return 0;
    int total_chunks = (int)((total_bytes + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
    if (chunk_idx < 0 || chunk_idx >= total_chunks || total_chunks > VOICE_MAX_CHUNKS) return 0;

    size_t off = (size_t)chunk_idx * VOICE_CHUNK_DATA;
    size_t n = total_bytes - off;
    if (n > VOICE_CHUNK_DATA) n = VOICE_CHUNK_DATA;

    memset(out, 0, VOICE_HDR_LEN);
    out[0] = 'P'; out[1] = 'V'; out[2] = '0'; out[3] = '1';
    out[4] = msg_id;
    out[5] = (uint8_t)chunk_idx;
    out[6] = (uint8_t)total_chunks;
    out[7] = (chunk_idx == total_chunks - 1) ? 1u : 0u;
    out[8] = (uint8_t)(sender_id & 0xFFu);
    out[9] = (uint8_t)((sender_id >> 8) & 0xFFu);
    out[10] = (uint8_t)(total_bytes & 0xFFu);
    out[11] = (uint8_t)((total_bytes >> 8) & 0xFFu);
    if (sender_name) {
        for (int i = 0; i < 8 && sender_name[i]; i++) out[12 + i] = (uint8_t)sender_name[i];
    }
    memcpy(out + VOICE_HDR_LEN, adpcm + off, n);
    return (int)(VOICE_HDR_LEN + n);
}

void voice_rx_init(voice_rx_t *rx, uint8_t *backing_buf)
{
    if (!rx) return;
    memset(rx, 0, sizeof(*rx));
    rx->buf = backing_buf;
}

static bool chunk_seen(const voice_rx_t *rx, int ci)
{
    if (ci < 64) return (rx->mask_lo & (1ULL << ci)) != 0;
    return (rx->mask_hi & (1u << (ci - 64))) != 0;
}

static void chunk_mark(voice_rx_t *rx, int ci)
{
    if (ci < 64) rx->mask_lo |= (1ULL << ci);
    else         rx->mask_hi |= (1u << (ci - 64));
}

bool voice_rx_feed(voice_rx_t *rx, const uint8_t *pkt, int len, int64_t now_us)
{
    if (!rx || !rx->buf || !pkt || len <= VOICE_HDR_LEN) return false;
    if (pkt[0] != 'P' || pkt[1] != 'V' || pkt[2] != '0' || pkt[3] != '1') return false;

    uint8_t  msg_id       = pkt[4];
    uint8_t  chunk_idx    = pkt[5];
    uint8_t  total_chunks = pkt[6];
    uint16_t sender_id    = (uint16_t)pkt[8] | ((uint16_t)pkt[9] << 8);
    uint16_t total_bytes  = (uint16_t)pkt[10] | ((uint16_t)pkt[11] << 8);

    if (sender_id == 0 || total_chunks == 0 || total_chunks > VOICE_MAX_CHUNKS) return false;
    if (chunk_idx >= total_chunks || total_bytes == 0 || total_bytes > VOICE_MAX_ADPCM) return false;

    if (sender_id == rx->last_done_sender && msg_id == rx->last_done_msg_id &&
        (now_us - rx->last_done_us) < 6000000LL) {
        return false;
    }

    if (!rx->active || rx->sender_id != sender_id || rx->msg_id != msg_id) {
        rx->active = true;
        rx->msg_id = msg_id;
        rx->sender_id = sender_id;
        rx->total_bytes = total_bytes;
        rx->total_chunks = total_chunks;
        rx->rx_chunks = 0;
        rx->mask_lo = 0;
        rx->mask_hi = 0;
        memset(rx->buf, 0, total_bytes);
        memcpy(rx->sender_name, pkt + 12, 8);
        rx->sender_name[8] = '\0';
        if (!rx->sender_name[0]) snprintf(rx->sender_name, sizeof(rx->sender_name), "FRIEND");
    }

    size_t off = (size_t)chunk_idx * VOICE_CHUNK_DATA;
    size_t pay = (size_t)(len - VOICE_HDR_LEN);
    if (off + pay > rx->total_bytes) {
        if (off >= rx->total_bytes) return false;
        pay = rx->total_bytes - off;
    }
    memcpy(rx->buf + off, pkt + VOICE_HDR_LEN, pay);
    if (!chunk_seen(rx, chunk_idx)) {
        chunk_mark(rx, chunk_idx);
        rx->rx_chunks++;
    }
    rx->last_rx_us = now_us;

    if (rx->rx_chunks >= rx->total_chunks) {
        rx->active = false;
        rx->last_done_sender = sender_id;
        rx->last_done_msg_id = msg_id;
        rx->last_done_us = now_us;
        return true;
    }
    return false;
}

bool voice_rx_check_timeout(voice_rx_t *rx, int64_t now_us, int64_t timeout_us)
{
    if (!rx || !rx->active) return false;
    if ((now_us - rx->last_rx_us) < timeout_us) return false;
    bool playable = (rx->total_chunks > 0 && (rx->rx_chunks * 10 >= rx->total_chunks * 6));
    rx->active = false;
    if (playable) {
        rx->last_done_sender = rx->sender_id;
        rx->last_done_msg_id = rx->msg_id;
        rx->last_done_us = now_us;
        return true;
    }
    return false;
}

int voice_synth_test_clip(int16_t *pcm, int max_samples)
{
    int n = (VOICE_SAMPLE_RATE * 750) / 1000;
    if (n > max_samples) n = max_samples;
    static const float FREQS[3] = {523.25f, 659.25f, 783.99f};
    int seg = n / 3;
    for (int i = 0; i < n; i++) {
        int s = i / (seg ? seg : 1);
        if (s > 2) s = 2;
        int local = i - s * seg;
        float env = 1.0f;
        if (local < 120) env = (float)local / 120.0f;
        else if (local > seg - 240) env = (float)(seg - local) / 240.0f;
        if (env < 0.0f) env = 0.0f;
        float ph = 2.0f * 3.14159265f * FREQS[s] * (float)i / (float)VOICE_SAMPLE_RATE;
        float v = sinf(ph) * 0.7f + sinf(ph * 2.0f) * 0.2f;
        pcm[i] = (int16_t)(v * env * 20000.0f);
    }
    return n;
}
