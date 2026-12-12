// State shared between the simulator driver (sim.c) and its platform layer (plat_host.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

extern double sim_t;            /* simulated seconds since boot */
extern double sim_clock_base;   /* plat_clock_s offset (RTC) */
extern bool sim_cold;           /* plat_cold_boot() */
extern bool sim_cable;
extern float sim_mic;
extern bool sim_quiet_sfx;
extern const char *sim_save_path;
extern int sim_says;            /* lines spoken so far */
extern char sim_last_say[200];
