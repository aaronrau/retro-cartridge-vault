// PAW POUNCE PC host platform stub: deterministic RNG, SFX telemetry & in-memory save.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static uint32_t s_rng = 0x50415731u;
static uint8_t  s_save[256];
static size_t   s_save_n;
int host_sfx_counts[SFX_COUNT];
int host_sound_mode = 2;
int host_library_calls = 0;
int host_power_off_calls = 0;

void host_reset_platform(void)
{
    s_rng = 0x50415731u;
    s_save_n = 0;
    memset(host_sfx_counts, 0, sizeof(host_sfx_counts));
    host_sound_mode = 2;
    host_library_calls = 0;
    host_power_off_calls = 0;
}

uint32_t plat_rand(void)
{
    uint32_t x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng = x;
    return x;
}

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("  [game] ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

void plat_lock(void)   {}
void plat_unlock(void) {}

void plat_sfx(sfx_t s)
{
    if ((unsigned)s < SFX_COUNT) host_sfx_counts[s]++;
}

void plat_set_sound_mode(int mode) { host_sound_mode = mode; }

bool plat_save(const void *rec, size_t n)
{
    if (n > sizeof(s_save)) return false;
    memcpy(s_save, rec, n);
    s_save_n = n;
    return true;
}

size_t plat_load(void *rec, size_t n)
{
    if (s_save_n == 0 || s_save_n > n) return 0;
    memcpy(rec, s_save, s_save_n);
    return s_save_n;
}

void plat_wipe_save(void) { s_save_n = 0; }
void plat_open_library(void) { host_library_calls++; }
void plat_power_off(void) { host_power_off_calls++; }
