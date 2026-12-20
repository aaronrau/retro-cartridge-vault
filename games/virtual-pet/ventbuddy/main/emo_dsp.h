// VENT BUDDY — Real-Time Embedded eGeMAPS + MFCC + Distilled Neural Emotional Voice Engine.
// Portable C99: runs identically on ESP32-S3 (16 kHz ES7210 dual-mic I2S), PC host sim, and Python ctypes trainer.
//
// Acoustic & affective DSP + ML pipeline (512-sample = 32 ms frames @ 16 kHz):
//   1. DC-blocking HPF + adaptive ambient noise-floor & speech-band VAD
//   2. 256-pt Radix-2 FFT + analytical pre-emphasis -> 16-band Mel filterbank -> 12 MFCCs (c1..c12) + Delta-MFCC
//   3. openSMILE eGeMAPS spectral features: Alpha Ratio (100-1k vs 1k-5k), Hammarberg Index,
//      Spectral Slopes (125-500 & 500-2k), Log Centroid, 85% Rolloff, Wiener Flatness, Normalized Flux, ZCR
//   4. YIN F0 (70..444 Hz @ 8 kHz) + HNR + Jitter + Shimmer + Kaiser TEO nonlinear vocal stress
//   5. Speech-band syllable nucleus rate + active-utterance rolling 64-frame (2.05 s) functional pooling (52-d)
//   6. Embedded Neural MLP (52 -> 64 -> 32 -> 5 classes + 3 continuous Russell Affect heads) distilled from
//      open-source Wav2Vec2 SER models & multi-speaker real human emotional corpora (RAVDESS, CREMA-D, JL, EMNS)
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define EMO_SR        16000
#define EMO_FRAME     512     /* 32 ms per frame at 16 kHz */
#define EMO_FRAME_SEC (512.0f / 16000.0f)
#define EMO_WIN       112     /* Rolling active-speech window (~3.58 s full-sentence context) */
#define EMO_NMFCC     12
#define EMO_NMEL      16

#ifdef EMO_NO_MODEL
#define EMO_FEAT_DIM 52
#define EMO_SEQ_T    32
#define EMO_SEQ_C    26
#define EMO_C1_OUT   48
#define EMO_C2_OUT   64
#define EMO_KSIZE    5
#define EMO_C3_K     3
#define EMO_ATT_H    32
#define EMO_G_OUT    48
#define EMO_FUS_IN   (EMO_C2_OUT * 2 + EMO_G_OUT)
#define EMO_FUS_OUT  64
#define EMO_NCLS     5
#define EMO_NCONT    3
#define EMO_MODEL_TRAINED 0
#else
#include "emo_model.h"
#endif

typedef enum {
    EMO_QUIET = 0,     /* Room calm / idle listening */
    EMO_CALM,          /* Grounded, smooth harmonic voice, steady cadence */
    EMO_HAPPY,         /* Buoyant pitch contour, bright warm timbre, laughter */
    EMO_STRESSED,      /* Rapid/anxious speech, vocal tremor/tension, high jitter/TEO */
    EMO_ANGRY,         /* Intense vocal effort, sharp attacks, flat spectral tilt, high flux */
    EMO_SAD,           /* Subdued/soft, falling/flat pitch, steep tilt, sighs */
    EMO_COUNT
} emo_state_t;

/* Real-time snapshot consumed by the visual buddy every frame (lock-free copy). */
typedef struct {
    /* Primary classified emotion & confidence */
    emo_state_t emo;
    float       confidence;     /* 0..1 certainty of current emotion */
    float       probs[EMO_NCLS];/* Live 5-class probabilities [CALM, HAPPY, STRESSED, ANGRY, SAD] */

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
    uint8_t stress_bias;    /* 1..5 (default 3): STRESSED/ANGRY sensitivity */
    uint8_t pitch_react;    /* 1..5 (default 3): HAPPY/SAD expressiveness sensitivity */
    uint8_t smoothing;      /* 1..5 (default 3): 1=fast snappy .. 5=slow calm blend */
    uint8_t preset;         /* algo_preset_t */
} emo_algo_cfg_t;

/* Compact per-frame acoustic record stored in rolling active-speech buffer */
typedef struct {
    uint32_t frame_idx;      /* Monotonic frame index for exact windowed syllable rate */
    float   lmel[EMO_NMEL];  /* 16 voice-band (100..3600 Hz) log-Mel energies for CMVN 1D-CNN */
    float   mfcc[EMO_NMFCC]; /* c1..c12 */
    float   dmfcc;
    float   alpha_db;
    float   hammarberg_db;
    float   slope_lo;
    float   slope_hi;
    float   centroid_log;
    float   rolloff_log;
    float   flatness;
    float   flux;
    float   zcr;
    float   f0_hz;           /* 0 if unvoiced */
    float   hnr_db;
    float   jitter;
    float   shimmer;
    float   teo_ratio;
    float   sb_db;
    float   attack_db;
    float   crest;
    float   snr_db;
} emo_frame_feat_t;

/* Internal persistent DSP + ML state (~9 KB, zero dynamic allocation). */
typedef struct {
    /* Live tunable algorithm config */
    emo_algo_cfg_t cfg;
    int      sens;

    /* DC blocker state */
    float    dc_x1, dc_y1;

    /* Ambient noise & VAD */
    float    noise_db;
    float    prev_db;
    float    prev_sb_db;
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

    /* Previous frame spectral state for Delta-MFCC & Spectral Flux */
    float    prev_mfcc[EMO_NMFCC];
    float    prev_mag[96];
    bool     has_prev_spec;

    /* Active-speech rolling functional window */
    emo_frame_feat_t win[EMO_WIN];
    int      win_head;
    int      win_count;
    int      win_syls;
    float    last_feat[EMO_FEAT_DIM];
    bool     last_feat_valid;
    float    nn_probs[EMO_NCLS];
    float    nn_cont[EMO_NCONT];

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

    /* Speech-band syllable / laugh / sigh tracking */
    float    sb_fast, sb_slow;
    bool     syl_armed;
    int      syl_refractory;
    uint32_t syl_frames[48];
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

    /* Scratch work buffers (in struct BSS instead of RTOS task stack -> <512 B stack usage!) */
    float    w_s16[EMO_FRAME];
    float    w_s8[256];
    float    w_re[256];
    float    w_im[256];
    float    w_P[128];
    float    w_mag[96];
    float    w_seq[EMO_SEQ_T][EMO_SEQ_C];
    float    w_c1[16][EMO_C1_OUT];
    float    w_c2[8][EMO_C2_OUT];
    float    w_c3[8][EMO_C2_OUT];
} emo_dsp_t;

void emo_dsp_init(emo_dsp_t *d);
void emo_dsp_reset_baseline(emo_dsp_t *d);
void emo_dsp_set_sensitivity(emo_dsp_t *d, int sens);
void emo_dsp_set_config(emo_dsp_t *d, const emo_algo_cfg_t *cfg);
void emo_algo_preset(algo_preset_t preset, emo_algo_cfg_t *out);
const char *emo_preset_name(algo_preset_t p);

/* Feed one 512-sample (32 ms) 16 kHz mono PCM frame into the emotion engine. */
void emo_dsp_process_frame(emo_dsp_t *d, const int16_t *pcm, int n);

/* Compute latest 52-d eGeMAPS/MFCC/Prosodic utterance feature vector (returns false if <6 active frames). */
bool emo_dsp_get_features(const emo_dsp_t *d, float out[EMO_FEAT_DIM]);

/* Compute latest 32x22 utterance-CMVN temporal spectrogram+prosody sequence (EQ-invariant!). */
bool emo_dsp_get_sequence(const emo_dsp_t *d, float out_seq[EMO_SEQ_T][EMO_SEQ_C]);

/* Copy latest snapshot safely. */
static inline emo_snapshot_t emo_dsp_snapshot(const emo_dsp_t *d) { return d->out; }
const char *emo_name(emo_state_t e);
