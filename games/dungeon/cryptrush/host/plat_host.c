// Crypt Rush PC host platform bindings with dual-board BLE Co-Op loopback.
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define PKT_MAX 20
#define QN      32

typedef struct {
    uint8_t data[PKT_MAX];
    size_t  len;
} pkt_t;

typedef struct {
    uint8_t         save_buf[512];
    size_t          save_len;
    plat_mp_state_t mp_state;
    bool            mp_host;
    int             mp_role;
    pkt_t           rx[QN];
    int             rh, rt;
    bool            returned_lib;
    bool            powered_off;
} host_board_t;

static host_board_t s_boards[2];
static int s_cur = 0;

void host_set_board(int b) { s_cur = b & 1; }
void host_reset_boards(void) { memset(s_boards, 0, sizeof(s_boards)); s_cur = 0; }

void host_mp_step_pair(void)
{
    host_board_t *a = &s_boards[0], *b = &s_boards[1];
    if (a->mp_state == PLAT_MP_CONNECTED && b->mp_state == PLAT_MP_CONNECTED) return;
    if (a->mp_role > 0 && b->mp_role > 0) {
        bool a_host = (a->mp_role == 1) || (a->mp_role == 3 && b->mp_role != 1);
        a->mp_host = a_host;
        b->mp_host = !a_host;
        a->mp_state = PLAT_MP_CONNECTED;
        b->mp_state = PLAT_MP_CONNECTED;
    }
}

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

void plat_sfx(sfx_t s) { (void)s; }
void plat_bgm(bgm_t b) { (void)b; }
void plat_set_volume_mode(int mode) { (void)mode; }

bool plat_save_write(const void *data, size_t n)
{
    if (n > sizeof(s_boards[s_cur].save_buf)) return false;
    memcpy(s_boards[s_cur].save_buf, data, n);
    s_boards[s_cur].save_len = n;
    return true;
}

size_t plat_save_read(void *data, size_t n)
{
    size_t k = s_boards[s_cur].save_len;
    if (k == 0) return 0;
    if (k > n) k = n;
    memcpy(data, s_boards[s_cur].save_buf, k);
    return k;
}

void plat_save_wipe(void) { s_boards[s_cur].save_len = 0; }

void plat_mp_start(int role)
{
    host_board_t *me = &s_boards[s_cur];
    me->mp_role = role;
    me->mp_host = (role == 1);
    me->mp_state = (role == 1) ? PLAT_MP_ADVERTISING : PLAT_MP_SCANNING;
    host_mp_step_pair();
}

void plat_mp_stop(void)
{
    host_board_t *me = &s_boards[s_cur], *peer = &s_boards[s_cur ^ 1];
    me->mp_role = 0;
    me->mp_state = PLAT_MP_OFF;
    me->rh = me->rt = 0;
    if (peer->mp_state == PLAT_MP_CONNECTED) peer->mp_state = PLAT_MP_SCANNING;
}

plat_mp_state_t plat_mp_state(void) { return s_boards[s_cur].mp_state; }
bool plat_mp_is_host(void) { return s_boards[s_cur].mp_host; }
int8_t plat_mp_rssi(void) { return -42; }

bool plat_mp_send(const void *data, size_t len)
{
    host_board_t *me = &s_boards[s_cur], *peer = &s_boards[s_cur ^ 1];
    if (me->mp_state != PLAT_MP_CONNECTED || peer->mp_state != PLAT_MP_CONNECTED) return false;
    if (len == 0 || len > PKT_MAX) return false;
    int nxt = (peer->rt + 1) % QN;
    if (nxt == peer->rh) peer->rh = (peer->rh + 1) % QN;
    memcpy(peer->rx[peer->rt].data, data, len);
    peer->rx[peer->rt].len = len;
    peer->rt = nxt;
    return true;
}

size_t plat_mp_recv(void *out, size_t max_len)
{
    host_board_t *me = &s_boards[s_cur];
    if (me->rh == me->rt) return 0;
    size_t n = me->rx[me->rh].len;
    if (n > max_len) n = max_len;
    memcpy(out, me->rx[me->rh].data, n);
    me->rh = (me->rh + 1) % QN;
    return n;
}

void plat_return_to_library(void) { s_boards[s_cur].returned_lib = true; }
void plat_power_off(void) { s_boards[s_cur].powered_off = true; }
