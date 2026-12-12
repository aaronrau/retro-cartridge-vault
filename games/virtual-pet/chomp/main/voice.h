// Push-to-talk speech recognition with ESP-SR MultiNet7 (English), no wake word.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/** Start the listen task: loads the model, registers dialog phrases, then loops forever. */
esp_err_t voice_start(void);
/** Loopback test: synthesize text with SAM and feed it to the recognizer as a button press. */
void voice_inject(const char *text);
/** Switch MultiNet's weight placement: 0 = all PSRAM, 1 = PSRAM + flash (default), 2 = flash. */
void voice_set_loader(int mode);
/** Experiment knobs: flush with noise of this amplitude instead of zeros; log interim results. */
void voice_set_flush(int noise_amp, bool peek);

enum { VOICE_S2I_OFF, VOICE_S2I_HYBRID, VOICE_S2I_COMPARE };
/** off: MultiNet only. hybrid: a confident s2i answer wins at once. compare: log both, MultiNet answers. */
void voice_set_s2i_mode(int mode);
/** PC audio test: fill the returned buffer (16 kHz mono, up to *max samples), then play n samples. */
int16_t *voice_pcm_buffer(int *max);
void voice_pcm_play(int n);
/** voice_rec(ms > 0, NULL) starts a mic recording; voice_rec(0, &n) returns it when done, else NULL. */
const int16_t *voice_rec(int ms, int *n);
/** Room loudness 0..1 (0 while Chomp is making sound); while listening, the speaker's level. */
float voice_mic_level(void);
/** Play the last utterance back an octave up. */
void voice_parrot(void);
