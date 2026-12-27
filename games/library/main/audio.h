#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "plat.h"

esp_err_t audio_init(void);
void      audio_sfx(sfx_t s);
void      audio_set_mode(int mode);

/* Push-to-Talk mic capture (8 kHz IMA ADPCM in PSRAM) + speaker playback */
void      audio_ptt_start(void);
size_t    audio_ptt_stop(uint8_t *adpcm_out, size_t max_bytes);
uint8_t   audio_ptt_level(void);
bool      audio_ptt_is_recording(void);
void      audio_play_voice_adpcm(const uint8_t *adpcm, size_t len);
void      audio_enqueue_voice_adpcm(uint16_t sender_id, const char *sender_name, const uint8_t *adpcm, size_t len);
bool      audio_voice_replay(void);
void      audio_voice_delete(void);
bool      audio_is_playing_voice(void);
