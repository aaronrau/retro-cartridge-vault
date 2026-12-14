#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "game.h"
#include "plat.h"

esp_err_t audio_init(void);
bool audio_say(const char *text);
void audio_hush(void);
bool audio_talking(void);
void audio_sfx(sfx_t s);
void audio_set_mode(int mode);
