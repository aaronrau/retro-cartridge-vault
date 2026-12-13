#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "plat.h"

void host_reset(void);
void host_set_board(int id);
void host_step_clock(int64_t dt_us);
void host_ble_link(bool on);
int host_library_returns(void);
int host_sfx_count(sfx_t s);
