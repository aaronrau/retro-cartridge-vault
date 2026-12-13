// PC host implementation of plat.h for Mini GP simulator (virtual clock, save file, virtual BLE).
#include "host.h"
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

double host_t;
static uint32_t s_rng = 0x12345678u;

void host_seed(uint32_t s) { s_rng = s ? s : 1u; }
int64_t plat_now_us(void) { return (int64_t)(host_t * 1e6); }
uint32_t plat_rand(void) { s_rng = s_rng * 1664525u + 1013904223u; return s_rng; }

void plat_log(const char *fmt, ...)
{
    printf("[%7.2f] ", host_t);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

bool plat_say(const char *text) { (void)text; return true; }
void plat_hush(void) {}
bool plat_talking(void) { return false; }
void plat_sfx(sfx_t s) { (void)s; }
void plat_set_volume_mode(int mode) { (void)mode; }
void plat_lock(void) {}
void plat_unlock(void) {}

bool plat_save(const void *rec, size_t n)
{
    FILE *f = fopen("out/save.bin", "wb");
    if (!f) return false;
    bool ok = fwrite(rec, 1, n, f) == n;
    fclose(f);
    return ok;
}

size_t plat_load(void *rec, size_t n)
{
    FILE *f = fopen("out/save.bin", "rb");
    if (!f) return 0;
    size_t r = fread(rec, 1, n, f);
    fclose(f);
    return r;
}

/* Virtual BLE transport */
static plat_mp_state_t s_st = PLAT_MP_OFF;
static bool s_host;
static int s_rssi;
static uint8_t s_rx[32][20];
static uint8_t s_rx_len[32];
static int s_rx_h, s_rx_t;
static int s_tx_cnt;

void host_mp_reset(void)
{
    s_st = PLAT_MP_OFF;
    s_host = false;
    s_rssi = 0;
    s_rx_h = s_rx_t = 0;
    s_tx_cnt = 0;
}

void host_mp_link(bool as_host, int rssi)
{
    s_host = as_host;
    s_rssi = rssi;
    s_st = PLAT_MP_CONNECTED;
}

void host_mp_unlink(void)
{
    s_st = PLAT_MP_AUTO;
    s_host = false;
    s_rssi = 0;
}

void host_mp_inject(const uint8_t *pkt, size_t len)
{
    if (len == 0 || len > 20) return;
    int next = (s_rx_t + 1) % 32;
    if (next == s_rx_h) s_rx_h = (s_rx_h + 1) % 32;
    memcpy(s_rx[s_rx_t], pkt, len);
    s_rx_len[s_rx_t] = (uint8_t)len;
    s_rx_t = next;
}

int host_mp_tx_count(void) { return s_tx_cnt; }

void plat_mp_auto(void) { s_st = PLAT_MP_AUTO; s_host = false; }
void plat_mp_start(bool host) { s_st = host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING; s_host = host; }
void plat_mp_stop(void) { s_st = PLAT_MP_OFF; s_host = false; s_rssi = 0; }
plat_mp_state_t plat_mp_state(void) { return s_st; }
bool plat_mp_is_host(void) { return s_host; }
int plat_mp_rssi(void) { return s_rssi; }

bool plat_mp_send(const void *data, size_t len)
{
    (void)data; (void)len;
    if (s_st != PLAT_MP_CONNECTED) return false;
    s_tx_cnt++;
    return true;
}

size_t plat_mp_recv(void *buf, size_t max_len)
{
    if (s_rx_h == s_rx_t) return 0;
    size_t n = s_rx_len[s_rx_h];
    if (n > max_len) n = max_len;
    memcpy(buf, s_rx[s_rx_h], n);
    s_rx_h = (s_rx_h + 1) % 32;
    return n;
}

void plat_open_library(void) { plat_log("open Retro Cartridge Library"); }
void plat_power_off(void) { plat_log("power off device (next PWR press boots Library)"); }
