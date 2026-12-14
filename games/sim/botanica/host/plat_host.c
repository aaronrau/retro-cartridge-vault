// PC Host platform bindings for BOTANICA 3D simulator.
#include "plat.h"

#include <stdio.h>
#include <string.h>

static uint8_t s_save[512];
static size_t  s_save_len;

void plat_sfx(sfx_t s) { (void)s; }
void plat_set_sound_mode(int mode) { (void)mode; }

bool plat_save(const void *rec, size_t n)
{
    if (n > sizeof(s_save)) return false;
    memcpy(s_save, rec, n);
    s_save_len = n;
    return true;
}

size_t plat_load(void *rec, size_t n)
{
    if (!s_save_len) return 0;
    size_t m = s_save_len < n ? s_save_len : n;
    memcpy(rec, s_save, m);
    return m;
}

void plat_return_to_library(void) { puts("[host] return_to_library"); }
void plat_power_off(void)         { puts("[host] power_off"); }
