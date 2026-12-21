// PC host platform bindings for POCKET WATCH simulator (ASan/UBSan verified).
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>

static int64_t s_wall_us = 1797819000LL * 1000000LL; /* Deterministic test epoch: 2026-12-20 18:10:00 PST */

void *plat_alloc_psram(size_t bytes) { return calloc(1, bytes); }
void *plat_alloc_sram(size_t bytes)  { return calloc(1, bytes); }
void  plat_parallel_run(void (*fn)(int half, void *ctx), void *ctx) { fn(0, ctx); fn(1, ctx); }
void  plat_sfx(sfx_t id)             { (void)id; }
void  plat_audio_mode(int mode)      { (void)mode; }

bool plat_save(const void *rec, size_t n)
{
    FILE *f = fopen("save.bin", "wb");
    if (!f) return false;
    size_t w = fwrite(rec, 1, n, f);
    fclose(f);
    return w == n;
}

size_t plat_load(void *rec, size_t n)
{
    FILE *f = fopen("save.bin", "rb");
    if (!f) return 0;
    size_t r = fread(rec, 1, n, f);
    fclose(f);
    return r;
}

int64_t plat_wall_epoch_us(void)              { return s_wall_us; }
void    plat_set_wall_epoch_us(int64_t utc_us){ s_wall_us = utc_us; }
bool    plat_wifi_time_synced(void)           { return true; }
void    plat_request_wifi_resync(void)        {}
bool plat_battery_read(plat_battery_t *out)
{
    if (!out) return false;
    out->valid    = true;
    out->present  = true;
    out->usb      = false;
    out->charging = false;
    out->percent  = 86;
    out->mv       = 4050;
    return true;
}

void    plat_return_to_library(void)          {}
void    plat_power_off(void)                  {}
