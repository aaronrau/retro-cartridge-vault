// PC Host simulator stubs for BOMB BLITZ (with real BLE RX/TX packet queue for 2P verification!).
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

double host_t = 0.0;
static uint32_t s_rng = 0x42424C5Au;
static uint8_t  s_save[256];
static size_t   s_save_n = 0;

static plat_mp_state_t s_mp_state = PLAT_MP_OFF;
static bool s_mp_host = false;
static int  s_tx_count = 0;

typedef struct { uint8_t len; uint8_t data[20]; } host_pkt_t;
static host_pkt_t s_rx[16];
static int s_rxh = 0, s_rxt = 0;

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
void plat_power_off(void) { plat_log("power off device"); }

void plat_mp_start(int role)
{
    s_mp_host = (role == 1);
    s_mp_state = (role == 1) ? PLAT_MP_ADVERTISING : PLAT_MP_SCANNING;
    s_rxh = s_rxt = 0;
    s_tx_count = 0;
}
void plat_mp_stop(void) { s_mp_state = PLAT_MP_OFF; s_rxh = s_rxt = 0; }
plat_mp_state_t plat_mp_state(void) { return s_mp_state; }
bool plat_mp_is_host(void) { return s_mp_host; }
int plat_mp_rssi(void) { return s_mp_state == PLAT_MP_CONNECTED ? -42 : 0; }

bool plat_mp_send(const void *data, size_t len)
{
    (void)data;
    if (s_mp_state != PLAT_MP_CONNECTED || len == 0 || len > 20) return false;
    s_tx_count++;
    return true;
}

size_t plat_mp_recv(void *buf, size_t max_len)
{
    if (s_rxh == s_rxt) return 0;
    size_t n = s_rx[s_rxh].len;
    if (n > max_len) n = max_len;
    memcpy(buf, s_rx[s_rxh].data, n);
    s_rxh = (s_rxh + 1) & 15;
    return n;
}

void host_ble_connect(bool as_host)
{
    s_mp_host = as_host;
    s_mp_state = PLAT_MP_CONNECTED;
}

void host_ble_inject(const uint8_t *data, size_t len)
{
    if (len == 0 || len > 20) return;
    int next = (s_rxt + 1) & 15;
    if (next == s_rxh) s_rxh = (s_rxh + 1) & 15;
    s_rx[s_rxt].len = (uint8_t)len;
    memcpy(s_rx[s_rxt].data, data, len);
    s_rxt = next;
}

int host_ble_tx_count(void) { return s_tx_count; }
