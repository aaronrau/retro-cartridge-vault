// Sound out: one mixer task is the only writer to the speaker. It mixes Chomp's voice (SAM,
// rendered a clause at a time by the speak task), synthesised 8-bit sound effects, and the
// parrot (your last utterance played back an octave up).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "plat.h"
#include "sam_tts.h"

esp_err_t audio_init(const sam_voice_t *base_voice);
/** Queue a line (copied; split into clauses). False if the queue is full. */
bool audio_say(const char *text, voice_t v);
/** Stop talking and drop the queue (sound effects keep playing). */
void audio_hush(void);
/** Speech queued or playing. */
bool audio_talking(void);
/** Anything audible right now (speech, effects, parrot): the mic hears it. */
bool audio_busy(void);
/** Mouth opening 0..1 and voice brightness 0..1, in step with what is heard. */
float audio_mouth(void);
float audio_viseme(void);
void audio_sfx(sfx_t s);
/** Play n samples of 16 kHz mono an octave up. The buffer must stay valid until played. */
void audio_parrot(const int16_t *pcm, int n);
/** While the recognizer listens: speech is stopped and everything else is muted. */
void audio_set_listening(bool on);
/** 0 mute, 1 quiet, 2 loud. */
void audio_set_mode(int mode);
/** Timestamp (esp_timer us) of the user letting go of the button, for latency logs. */
void audio_mark_request(int64_t t_us);
/** Render text with SAM straight to 16 kHz mono (the recognizer loopback test). Returns samples. */
int audio_render_mono16k(const char *text, int16_t *out, int max);
