// VENT BUDDY — Real-Time Embedded Prosodic & Nonlinear Emotional Voice Detection Engine.
// Portable C99: runs identically on ESP32-S3 (16 kHz ES7210 dual-mic I2S) and PC host simulator.
//
// Acoustic & affective DSP pipeline (512-sample = 32 ms frames @ 16 kHz):
//   1. DC-blocking high-pass filter + adaptive ambient noise-floor & speech-band VAD
//   2. YIN pitch tracker (F0 @ 8 kHz, 70..444 Hz) + Harmonics-to-Noise Ratio (HNR) + Jitter
//   3. Kaiser Teager Energy Operator (TEO) nonlinear vocal stress ratio & AM/FM modulation
//   4. 256-pt Radix-2 FFT: Spectral Centroid, Hammarberg Index (0-2 kHz vs 2-5 kHz tilt),
//      High-Frequency Vocal Effort Ratio, and Wiener Spectral Flatness
//   5. Amplitude Dynamics: SNR loudness, Shimmer, Crest Factor, and Onset Punch
//   6. Prosodic Cadence: Syllable Rate (syl/s), Natural Phrase-Pause Nod pulses, Sigh & Laugh detectors
//   7. Speaker-Adaptive Online Baseline (semitone F0 normalization) -> Russell Arousal/Valence/Stress/Calmness
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define EMO_SR        16000
#define EMO_FRAME     512     /* 32 ms per frame at 16 kHz */
#define EMO_FRAME_SEC (512.0f / 16000.0f)

typedef enum {
    EMO_QUIET = 0,     /* Room calm / idle listening */
    EMO_CALM,          /* Grounded, smooth harmonic voice, steady cadence */
    EMO_HAPPY,         /* Buoyant pitch contour, bright warm timbre, laughter */
    EMO_STRESSED,      /* Rapid speech, high jitter/TEO, vocal strain / anxiety */
    EMO_ANGRY,         /* Loud volume, sharp plosive attacks, flat spectral tilt, high TEO */
    EMO_SAD,           /* Soft/quiet, falling/flat pitch, steep tilt (high Hammarberg), sighs */
    EMO_COUNT
} emo_state_t;

/* Real-time snapshot consumed by the visual buddy every frame (lock-free copy). */
typedef struct {
    /* Primary classified emotion & confidence */
    emo_state_t emo;
    float       confidence;     /* 0..1 certainty of current emotion */

    /* Continuous affective space (smoothed) */
    float       arousal;        /* 0 (sleepy/flat) .. 1 (intense/loud/fast) */
    float       valence;        /* -1 (negative/upset) .. +1 (positive/joyful) */
    float       stress;         /* 0 (relaxed) .. 1 (acute vocal stress/strain) */
    float       calmness;       /* 0 (agitated) .. 1 (serene/grounded) */

    /* Instantaneous acoustic cues for live body conformity */
    bool        speaking;       /* True while user voice is actively detected */
    bool        voiced;         /* True when pitch F0 is cleanly periodic */
    float       volume;         /* 0..1 normalized loudness above room noise floor */
    float       snr_db;         /* Current dB above adaptive ambient noise floor */
    float       noise_db;       /* Current ambient floor in dBFS */
    float       f0_hz;          /* Instantaneous fundamental frequency (Hz, 0 if unvoiced) */
    float       base_f0_hz;     /* Speaker-adapted baseline F0 (Hz) */
    float       pitch_st;       /* Semitones relative to speaker baseline (-8..+8) */
    float       pitch_var;      /* Pitch contour variability (semitones SD) */
    float       hnr_db;         /* Harmonics-to-Noise Ratio proxy (dB) */
    float       jitter;         /* Relative cycle-to-cycle F0 perturbation (0..0.15) */
    float       shimmer;        /* Relative frame-to-frame amplitude instability (0..0.5) */
    float       teo_stress;     /* Normalized Teager Energy nonlinear stress index (0..1) */
    float       centroid_hz;    /* Spectral centroid (Hz) */
    float       hammarberg_db;  /* Spectral tilt: peak(0-2kHz) - peak(2-5kHz) in dB */
    float       syl_rate;       /* Speaking rate (syllables/sec, 0..9) */
    float       talk_dur_s;     /* Duration of current continuous utterance (s) */
    float       quiet_dur_s;    /* Seconds since user last spoke */

    /* Monotonic event counters (game compares against last seen count) */
    uint32_t    nod_seq;        /* Increments at natural phrase pauses / supportive listening beats */
    uint32_t    phrase_seq;     /* Increments when user finishes a venting phrase (trigger cheer-up!) */
    uint32_t    shout_seq;      /* Increments on sudden loud burst / yell (wind-blast flinch!) */
    uint32_t    sigh_seq;       /* Increments on detected long breathy sigh */
    uint32_t    laugh_seq;      /* Increments on detected chuckle / laugh burst */
    emo_state_t phrase_emo;     /* Dominant emotion of the just-completed venting phrase */
    float       phrase_peak_vol;/* Peak loudness of the just-completed phrase */
} emo_snapshot_t;

/* Real-time tunable algorithm parameters (adjustable via 2nd button / PWR -> Algo Tuner). */
typedef enum {
    ALGO_PRESET_BALANCED = 0,   /* Balanced all-around emotional voice detection */
    ALGO_PRESET_QUIET_RM,       /* Soft-spoken / quiet room: high mic gain & gentle triggers */
    ALGO_PRESET_NOISY_RM,       /* Noisy environment: stronger noise gate & venting focus */
    ALGO_PRESET_ZEN,            /* Ultra-smooth calming biofeedback & slow color drift */
    ALGO_PRESET_CUSTOM,         /* User fine-tuned sliders */
    ALGO_PRESET_COUNT
} algo_preset_t;

typedef struct {
    uint8_t mic_gain;       /* 1..5 (default 3): ES7210 preamp + VAD noise gate */
    uint8_t stress_bias;    /* 1..5 (default 3): TEO/jitter/shimmer/anger sensitivity */
    uint8_t pitch_react;    /* 1..5 (default 3): YIN F0 pitch contour & happy/sad weight */
    uint8_t smoothing;      /* 1..5 (default 3): 1=fast snappy .. 5=slow calm blend */
    uint8_t preset;         /* algo_preset_t */
} emo_algo_cfg_t;

/* Internal persistent DSP state (~3 KB, zero dynamic allocation). */
typedef struct {
    /* Live tunable algorithm config */
    emo_algo_cfg_t cfg;
    int      sens;          /* Legacy 0..2 mirror */

    /* DC blocker state */
    float    dc_x1, dc_y1;

    /* Ambient noise & VAD */
    float    noise_db;
    float    prev_db;
    float    prev_rms;
    int      vad_on_cnt;
    int      vad_off_cnt;
    bool     speaking;
    float    talk_s;
    float    quiet_s;
    float    nod_timer_s;
    float    phrase_peak_vol;
    float    phrase_emo_acc[EMO_COUNT];
    uint32_t frame_idx;

    /* YIN & pitch contour ring buffer */
    float    prev_period;
    float    base_f0_hz;
    bool     base_f0_locked;
    int      voiced_frames;
    float    f0_ring[24];
    int      f0_head, f0_count;
    float    jitter_ema;
    float    shimmer_ema;
    float    hnr_ema;
    float    teo_ema;
    float    centroid_ema;
    float    hammarberg_ema;
    float    attack_ema;

    /* Syllable / laugh / sigh tracking */
    float    env_fast, env_slow;
    bool     syl_armed;
    int      syl_refractory;
    uint32_t syl_frames[24];
    int      syl_head, syl_count;
    int      laugh_pulses;
    int      laugh_gap;
    int      sigh_frames;
    int      shout_cool;
    int      sigh_cool;
    int      laugh_cool;

    /* Emotion scores & hysteresis */
    float    emo_score[EMO_COUNT];
    emo_state_t cur_emo;
    float    emo_dwell_s;
    float    arousal, valence, stress, calmness;

    /* Output snapshot */
    emo_snapshot_t out;
} emo_dsp_t;

void emo_dsp_init(emo_dsp_t *d);
void emo_dsp_reset_baseline(emo_dsp_t *d);
void emo_dsp_set_sensitivity(emo_dsp_t *d, int sens);   /* 0=Low, 1=Normal, 2=High */
void emo_dsp_set_config(emo_dsp_t *d, const emo_algo_cfg_t *cfg);
void emo_algo_preset(algo_preset_t preset, emo_algo_cfg_t *out);
const char *emo_preset_name(algo_preset_t p);

/* Feed one 512-sample (32 ms) 16 kHz mono PCM frame into the emotion engine. */
void emo_dsp_process_frame(emo_dsp_t *d, const int16_t *pcm, int n);

/* Get latest snapshot (safe to call after process_frame). */
static inline emo_snapshot_t emo_dsp_snapshot(const emo_dsp_t *d) { return d->out; }

const char *emo_name(emo_state_t e);
