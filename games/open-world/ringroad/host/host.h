// State shared between the simulator driver (sim.c) and its platform layer (plat_host.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

extern double sim_t;            /* simulated seconds since start */
extern const char *sim_save_path;
extern int sim_says;            /* lines spoken so far */
extern char sim_last_say[160];
extern bool sim_quiet;          /* no log lines (fast-forwarding) */
void sim_seed(uint32_t s);

/* Virtual BLE peer for scripted multiplayer testing in rr-sim */
void sim_mp_reset(void);
void sim_mp_link(bool connected, int rssi);
void sim_mp_push_rx(const void *data, int len);
int sim_mp_tx_count(void);
int sim_mp_last_tx_type(void);
