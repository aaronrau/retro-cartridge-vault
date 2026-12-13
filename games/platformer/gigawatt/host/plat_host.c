// PC host platform layer for GigaWatt (virtual clock, save RAM, dual-board BLE pipe).
#include "host.h"
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define QMAX 32
typedef struct {
    uint8_t len;
    uint8_t data[20];
} pkt_t;

typedef struct {
    uint32_t rng;
    uint8_t save[512];
    size_t save_len;
    plat_mp_state_t mp_state;
    bool is_host;
    pkt_t rx[QMAX];
    int rx_h, rx_t;
    int sfx_cnt[SFX_COUNT];
    int lib_ret;
} board_host_t;

static board_host_t s_b[2];
static int s_cur = 0;
static int64_t s_now_us = 1000000;
static bool s_ble_linked = false;

void host_reset(void)
{
    memset(s_b, 0, sizeof(s_b));
    s_b[0].rng = 0x11223344u;
    s_b[1].rng = 0x55667788u;
    s_cur = 0;
    s_now_us = 1000000;
    s_ble_linked = false;
}

void host_set_board(int id) { s_cur = (id & 1); }
void host_step_clock(int64_t dt_us) { s_now_us += dt_us; }
int host_library_returns(void) { return s_b[s_cur].lib_ret; }
int host_sfx_count(sfx_t s) { return s < SFX_COUNT ? s_b[s_cur].sfx_cnt[s] : 0; }

void host_ble_link(bool on)
{
    s_ble_linked = on;
    if (on) {
        s_b[0].mp_state = PLAT_MP_CONNECTED;
        s_b[0].is_host = true;
        s_b[1].mp_state = PLAT_MP_CONNECTED;
        s_b[1].is_host = false;
    } else {
        s_b[0].mp_state = PLAT_MP_AUTO;
        s_b[1].mp_state = PLAT_MP_AUTO;
        s_b[0].is_host = s_b[1].is_host = false;
    }
}

int64_t plat_now_us(void) { return s_now_us; }

uint32_t plat_rand(void)
{
    uint32_t x = s_b[s_cur].rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_b[s_cur].rng = x;
    return x;
}

void plat_log(const char *fmt, ...)
{
    char b[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    (void)b;
}

void plat_sfx(sfx_t s)
{
    if (s < SFX_COUNT) s_b[s_cur].sfx_cnt[s]++;
}

void plat_set_volume_mode(int mode) { (void)mode; }

bool plat_save(const void *rec, size_t n)
{
    if (n > sizeof(s_b[s_cur].save)) return false;
    memcpy(s_b[s_cur].save, rec, n);
    s_b[s_cur].save_len = n;
    return true;
}

size_t plat_load(void *rec, size_t n)
{
    size_t k = s_b[s_cur].save_len < n ? s_b[s_cur].save_len : n;
    if (k > 0) memcpy(rec, s_b[s_cur].save, k);
    return k;
}

void plat_lock(void) {}
void plat_unlock(void) {}

void plat_mp_auto(void)
{
    if (!s_ble_linked) s_b[s_cur].mp_state = PLAT_MP_AUTO;
}

void plat_mp_start(bool host)
{
    s_b[s_cur].is_host = host;
    if (!s_ble_linked) s_b[s_cur].mp_state = host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING;
}

void plat_mp_stop(void)
{
    s_ble_linked = false;
    s_b[s_cur].mp_state = PLAT_MP_OFF;
    s_b[s_cur].is_host = false;
}

plat_mp_state_t plat_mp_state(void) { return s_b[s_cur].mp_state; }
bool plat_mp_is_host(void) { return s_b[s_cur].is_host; }
int plat_mp_rssi(void) { return s_ble_linked ? -46 : 0; }

bool plat_mp_send(const void *data, size_t len)
{
    if (!s_ble_linked || len == 0 || len > 20) return false;
    board_host_t *peer = &s_b[s_cur ^ 1];
    int next = (peer->rx_t + 1) % QMAX;
    if (next == peer->rx_h) peer->rx_h = (peer->rx_h + 1) % QMAX;
    peer->rx[peer->rx_t].len = (uint8_t)len;
    memcpy(peer->rx[peer->rx_t].data, data, len);
    peer->rx_t = next;
    return true;
}

size_t plat_mp_recv(void *buf, size_t max_len)
{
    board_host_t *me = &s_b[s_cur];
    if (me->rx_h == me->rx_t) return 0;
    size_t n = me->rx[me->rx_h].len;
    if (n > max_len) n = max_len;
    memcpy(buf, me->rx[me->rx_h].data, n);
    me->rx_h = (me->rx_h + 1) % QMAX;
    return n;
}

void plat_open_library(void)
{
    s_b[s_cur].lib_ret++;
}

void plat_power_off(void)
{
    s_b[s_cur].lib_ret++;
}
