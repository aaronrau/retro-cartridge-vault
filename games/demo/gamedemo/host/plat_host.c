// PC host simulator platform implementation for GAME DEMO.
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>

int host_sfx_count[SFX_COUNT];

void *plat_alloc_psram(size_t bytes) { return calloc(1, bytes); }
void *plat_alloc_sram(size_t bytes)  { return calloc(1, bytes); }
void  plat_parallel_run(void (*fn)(int half, void *ctx), void *ctx) { if (fn) { fn(0, ctx); fn(1, ctx); } }
void  plat_sfx(sfx_t id) { if (id >= 0 && id < SFX_COUNT) host_sfx_count[id]++; }
void  plat_audio_mode(int mode) { (void)mode; }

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

void plat_return_to_library(void) { puts("[host] return_to_library"); }
void plat_power_off(void)         { puts("[host] power_off"); }
