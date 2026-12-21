#pragma once
#include "esp_err.h"
#include "plat.h"

esp_err_t audio_init(void);
void      audio_play(sfx_t id);
void      audio_set_mode(int mode);
