#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern double host_t;
void host_seed(uint32_t s);
void host_mp_reset(void);
void host_mp_link(bool as_host, int rssi);
void host_mp_unlink(void);
void host_mp_inject(const uint8_t *pkt, size_t len);
int host_mp_tx_count(void);
