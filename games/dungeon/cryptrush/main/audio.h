// Crypt Rush 4-channel retro dungeon synth & SFX engine.
#pragma once
#include "esp_err.h"
#include "game.h"

esp_err_t audio_init(void);
void      audio_sfx(sfx_t s);
void      audio_bgm(bgm_t b);
void      audio_set_mode(int mode);
