// NEON STRAY — ESP32-S3 Platform Bindings.
#include "plat.h"

#include "audio.h"
#include "cartlib.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "store.h"
#include "voice.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

void   plat_lock(void)                     { portENTER_CRITICAL(&s_lock); }
void   plat_unlock(void)                   { portEXIT_CRITICAL(&s_lock); }
void   plat_sfx(sfx_t id)                  { audio_play(id); }
void   plat_set_sound(bool on)             { audio_set_sound(on); }
bool   plat_audio_busy(void)               { return audio_busy(); }
float  plat_mic_level(void)                { return voice_mic_level(); }
bool   plat_voice_ready(void)              { return voice_is_ready(); }
bool   plat_save(const void *rec, size_t n){ return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)      { return store_load(rec, n); }
void   plat_return_to_library(void)        { cartlib_return_to_library(); }
void   plat_power_off(void)                { cartlib_power_off(); }
