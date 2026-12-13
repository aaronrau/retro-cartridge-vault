// GigaWatt original news-inspired 4-channel chiptune BGM & 22-SFX mixer.
#pragma once
#include "esp_err.h"
#include "plat.h"

esp_err_t audio_init(void);
void audio_sfx(sfx_t s);
void audio_set_mode(int mode);
