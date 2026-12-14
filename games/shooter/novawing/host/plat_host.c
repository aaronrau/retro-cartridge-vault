// PC Host simulator stubs for NOVA WING.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

double host_t = 0.0;
static uint32_t s_rng = 0x57A4F0C5u;
static uint8_t  s_save[256];
static size_t   s_save_n = 0;

uint32_t plat_rand(void) { s_rng = s_rng * 1664525u + 1013904223u; return s_rng; }
void plat_log(const char *fmt, ...)
{
    printf("[%6.2f] ", host_t);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}
void plat_sfx(sfx_t s) { (void)s; }
void plat_say(const char *text) { plat_log("radio: %s", text ? text : ""); }
void plat_hush(void) {}
void plat_set_volume_mode(int mode) { (void)mode; }
void plat_lock(void) {}
void plat_unlock(void) {}
bool plat_save(const void *rec, size_t n)
{
    if (n > sizeof(s_save)) return false;
    memcpy(s_save, rec, n);
    s_save_n = n;
    return true;
}
size_t plat_load(void *rec, size_t n)
{
    if (!s_save_n) return 0;
    size_t c = s_save_n < n ? s_save_n : n;
    memcpy(rec, s_save, c);
    return c;
}
void plat_wipe_save(void) { s_save_n = 0; }
void plat_open_library(void) { plat_log("open Retro Cartridge Library"); }
void plat_power_off(void) { plat_log("power off device (next PWR press boots Library)"); }
