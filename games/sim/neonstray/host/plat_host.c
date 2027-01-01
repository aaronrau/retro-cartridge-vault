// PC Host Simulator platform stubs for NEON STRAY.
#include "plat.h"

#include <string.h>

int   host_sfx_counts[SFX_COUNT];
bool  host_sound_on = true;
bool  host_returned = false;
bool  host_powered_off = false;
float host_mic_lv = 0.25f;

static uint8_t s_save[256];
static size_t  s_save_len = 0;

void   plat_lock(void)                     {}
void   plat_unlock(void)                   {}
void   plat_sfx(sfx_t id)                  { if (id < SFX_COUNT) host_sfx_counts[id]++; }
void   plat_set_sound(bool on)             { host_sound_on = on; }
bool   plat_audio_busy(void)               { return false; }
float  plat_mic_level(void)                { return host_mic_lv; }
bool   plat_voice_ready(void)              { return true; }
bool   plat_save(const void *rec, size_t n)
{
    if (!rec || n > sizeof(s_save)) return false;
    memcpy(s_save, rec, n);
    s_save_len = n;
    return true;
}
size_t plat_load(void *rec, size_t n)
{
    if (!rec || s_save_len == 0 || n < s_save_len) return 0;
    memcpy(rec, s_save, s_save_len);
    return s_save_len;
}
void   plat_return_to_library(void)        { host_returned = true; }
void   plat_power_off(void)                { host_powered_off = true; }
