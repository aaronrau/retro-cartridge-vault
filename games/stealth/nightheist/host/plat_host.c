// Night Heist PC host platform implementation (deterministic PRNG, file save, mock BLE peer).
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static uint32_t s_rng = 0xCAFEBABEu;
static int64_t  s_now_us = 0;
static char     s_save_path[256] = "out/save.bin";
static bool     s_no_save = false;

static plat_mp_state_t s_mp_state = PLAT_MP_OFF;
static bool     s_mp_host = false;
static uint8_t  s_rx_q[8][20];
static size_t   s_rx_len[8];
static int      s_rx_h, s_rx_t;

void host_set_seed(uint32_t seed) { s_rng = seed ? seed : 1; }
void host_set_time_us(int64_t us) { s_now_us = us; }
void host_set_save(const char *path, bool no_save)
{
    if (path) snprintf(s_save_path, sizeof(s_save_path), "%s", path);
    s_no_save = no_save;
}

void host_mp_inject(const void *data, size_t len)
{
    if (len > 20) len = 20;
    int n = (s_rx_t + 1) & 7;
    if (n != s_rx_h) {
        memcpy(s_rx_q[s_rx_t], data, len);
        s_rx_len[s_rx_t] = len;
        s_rx_t = n;
    }
}

void host_mp_set_linked(bool linked, bool is_host)
{
    s_mp_state = linked ? PLAT_MP_LINKED : PLAT_MP_OFF;
    s_mp_host = is_host;
}

int64_t  plat_now_us(void) { return s_now_us; }
uint32_t plat_rand(void) { s_rng = s_rng * 1664525u + 1013904223u; return s_rng; }

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

void plat_sfx(sfx_t s)            { (void)s; }
void plat_bgm(bgm_t b)            { (void)b; }
void plat_set_volume(int mode)    { (void)mode; }
void plat_lock(void)              {}
void plat_unlock(void)            {}
void plat_open_library(void)      { printf("[host] open library\n"); }
void plat_power_off(void)         { printf("[host] power off\n"); }

bool plat_save(const void *rec, size_t n)
{
    if (s_no_save) return true;
    FILE *f = fopen(s_save_path, "wb");
    if (!f) return false;
    bool ok = fwrite(rec, 1, n, f) == n;
    fclose(f);
    return ok;
}

size_t plat_load(void *rec, size_t n)
{
    if (s_no_save) return 0;
    FILE *f = fopen(s_save_path, "rb");
    if (!f) return 0;
    size_t r = fread(rec, 1, n, f);
    fclose(f);
    return r;
}

void            plat_mp_auto(void)        { if (s_mp_state != PLAT_MP_LINKED) s_mp_state = PLAT_MP_AUTO; }
void            plat_mp_start(bool host)  { s_mp_host = host; s_mp_state = host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING; }
void            plat_mp_stop(void)        { s_mp_state = PLAT_MP_OFF; }
plat_mp_state_t plat_mp_state(void)       { return s_mp_state; }
bool            plat_mp_is_host(void)     { return s_mp_host; }
int             plat_mp_rssi(void)        { return -48; }
bool            plat_mp_send(const void *d, size_t len) { (void)d; (void)len; return s_mp_state == PLAT_MP_LINKED; }

size_t plat_mp_recv(void *data, size_t max_len)
{
    if (s_rx_h == s_rx_t) return 0;
    size_t len = s_rx_len[s_rx_h];
    if (len > max_len) len = max_len;
    memcpy(data, s_rx_q[s_rx_h], len);
    s_rx_h = (s_rx_h + 1) & 7;
    return len;
}
