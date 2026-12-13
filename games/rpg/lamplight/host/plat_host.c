// plat.h on the PC: the simulator's clock, a seeded random generator, a save file, and
// printing what would be said or played.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "host.h"
#include "plat.h"

double sim_t;
const char *sim_save_path = "out/save.bin";
int sim_says;
char sim_last_say[160];
bool sim_quiet;
static uint32_t s_rng = 12345;

void sim_seed(uint32_t s) { s_rng = s ? s : 1; }
int64_t plat_now_us(void) { return (int64_t)(sim_t * 1e6); }

uint32_t plat_rand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

void plat_log(const char *fmt, ...)
{
    if (sim_quiet) return;
    va_list ap;
    va_start(ap, fmt);
    printf("[%7.2f] ", sim_t);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

bool plat_say(const char *text)
{
    sim_says++;
    snprintf(sim_last_say, sizeof(sim_last_say), "%s", text);
    return true;
}

void plat_hush(void) {}
bool plat_talking(void) { return false; }

void sim_sfx(int s);   /* sim.c: into the same synthesiser as the board's */
void plat_sfx(sfx_t s)
{
    static const char *const N[SFX_COUNT] = {"tick", "ok", "back", "bump", "hit", "crit", "miss", "hurt",
                                             "fire", "ice", "bolt", "holy", "heal", "die", "level", "chest",
                                             "stairs", "run", "encounter", "buy", "lamp", "poison", "guard"};
    if (!sim_quiet && s != SFX_TICK && s != SFX_BUMP) printf("[%7.2f] sfx %s\n", sim_t, N[s]);
    sim_sfx(s);
}

void plat_set_volume_mode(int mode) { (void)mode; }

bool plat_save(const void *rec, size_t n)
{
    FILE *f = fopen(sim_save_path, "wb");
    if (!f) return false;
    fwrite(rec, 1, n, f);
    fclose(f);
    return true;
}

size_t plat_load(void *rec, size_t n)
{
    FILE *f = fopen(sim_save_path, "rb");
    if (!f) return 0;
    size_t r = fread(rec, 1, n, f);
    fclose(f);
    return r;
}

void plat_lock(void) {}
void plat_unlock(void) {}

/* ------------------------------------------------------------------ virtual BLE peer */

#define SIM_RX_N 32
static plat_mp_state_t s_mp_state = PLAT_MP_OFF;
static bool s_mp_host;
static bool s_mp_was_auto;
static int s_mp_rssi;
static uint8_t s_rx_buf[SIM_RX_N][20];
static int s_rx_len[SIM_RX_N];
static int s_rx_h, s_rx_t;
static int s_tx_count;

void sim_mp_reset(void)
{
    s_mp_state = PLAT_MP_OFF;
    s_mp_host = false;
    s_mp_was_auto = false;
    s_mp_rssi = 0;
    s_rx_h = s_rx_t = 0;
    s_tx_count = 0;
}

void sim_mp_link(bool connected, int rssi)
{
    if (connected) {
        if (s_mp_state == PLAT_MP_OFF || s_mp_state == PLAT_MP_AUTO) {
            s_mp_was_auto = (s_mp_state == PLAT_MP_AUTO);
            s_mp_host = true;
        } else {
            s_mp_was_auto = false;
        }
        s_mp_state = PLAT_MP_CONNECTED;
        s_mp_rssi = rssi;
    } else if (s_mp_state == PLAT_MP_CONNECTED) {
        s_mp_state = s_mp_was_auto ? PLAT_MP_AUTO : (s_mp_host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING);
        s_mp_rssi = 0;
    }
}

void sim_mp_push_rx(const void *data, int len)
{
    if (len <= 0 || len > 20) return;
    int next = (s_rx_t + 1) % SIM_RX_N;
    if (next == s_rx_h) s_rx_h = (s_rx_h + 1) % SIM_RX_N;
    memcpy(s_rx_buf[s_rx_t], data, (size_t)len);
    s_rx_len[s_rx_t] = len;
    s_rx_t = next;
}

int sim_mp_tx_count(void) { return s_tx_count; }

void plat_mp_auto(void)
{
    s_mp_host = false;
    s_mp_was_auto = true;
    s_mp_state = PLAT_MP_AUTO;
    s_mp_rssi = 0;
    s_rx_h = s_rx_t = 0;
}

void plat_mp_start(bool host)
{
    s_mp_host = host;
    s_mp_was_auto = false;
    s_mp_state = host ? PLAT_MP_HOSTING : PLAT_MP_SCANNING;
    s_mp_rssi = 0;
    s_rx_h = s_rx_t = 0;
}

void plat_mp_stop(void)
{
    s_mp_state = PLAT_MP_OFF;
    s_mp_host = false;
    s_mp_was_auto = false;
    s_mp_rssi = 0;
    s_rx_h = s_rx_t = 0;
}

plat_mp_state_t plat_mp_state(void) { return s_mp_state; }
bool plat_mp_is_host(void) { return s_mp_host; }
int plat_mp_rssi(void) { return s_mp_rssi; }

bool plat_mp_send(const void *data, size_t len)
{
    if (s_mp_state != PLAT_MP_CONNECTED || !data || len == 0 || len > 20) return false;
    s_tx_count++;
    return true;
}

size_t plat_mp_recv(void *buf, size_t max_len)
{
    if (s_rx_h == s_rx_t) return 0;
    int n = s_rx_len[s_rx_h];
    if ((size_t)n > max_len) n = (int)max_len;
    memcpy(buf, s_rx_buf[s_rx_h], (size_t)n);
    s_rx_h = (s_rx_h + 1) % SIM_RX_N;
    return (size_t)n;
}

void plat_open_library(void) { plat_log("open Retro Cartridge Library"); }
void plat_power_off(void) { plat_log("power off device (next PWR press boots Library)"); }
