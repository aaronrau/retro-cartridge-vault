// BOTANICA 3D — ESP32-S3 platform bindings.
#include "plat.h"

#include "audio.h"
#include "cartlib.h"
#include "store.h"

void   plat_sfx(sfx_t s)                  { audio_sfx(s); }
void   plat_set_sound_mode(int mode)      { audio_set_mode(mode); }
bool   plat_save(const void *rec, size_t n) { return store_save(rec, n); }
size_t plat_load(void *rec, size_t n)     { return store_load(rec, n); }
void   plat_return_to_library(void)       { cartlib_return_to_library(); }
void   plat_power_off(void)               { cartlib_power_off(); }
