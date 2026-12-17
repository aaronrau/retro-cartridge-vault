// PC host platform implementation for VENT BUDDY (wires live emo_dsp_t directly into game!).
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

double    host_t = 0.0;
emo_dsp_t host_dsp;
bool      host_dsp_inited = false;
static uint32_t s_rng = 0x56454E54u;

uint32_t plat_rand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("[%6.2f] ", host_t);
    vprintf(fmt, ap);
    putchar('\n');
    va_end(ap);
}

void plat_lock(void) {}
void plat_unlock(void) {}

bool plat_get_emotion(emo_snapshot_t *out)
{
    if (!host_dsp_inited || !out) return false;
    *out = emo_dsp_snapshot(&host_dsp);
    return true;
}

void plat_set_mic_sens(int sens)
{
    if (!host_dsp_inited) { emo_dsp_init(&host_dsp); host_dsp_inited = true; }
    emo_dsp_set_sensitivity(&host_dsp, sens);
}

void plat_set_algo_cfg(const emo_algo_cfg_t *cfg)
{
    if (!host_dsp_inited) { emo_dsp_init(&host_dsp); host_dsp_inited = true; }
    emo_dsp_set_config(&host_dsp, cfg);
}

void plat_reset_voice_baseline(void)
{
    if (host_dsp_inited) emo_dsp_reset_baseline(&host_dsp);
}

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

void plat_wipe_save(void)    { remove("save.bin"); }
void plat_open_library(void) { printf("[HOST] plat_open_library()\n"); }
void plat_power_off(void)    { printf("[HOST] plat_power_off()\n"); }
