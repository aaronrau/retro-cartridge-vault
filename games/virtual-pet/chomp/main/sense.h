// Touch (CST9217) and the two buttons, turned into game events.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t sense_start(void);
/** Last touch for the console: screen pixels, and whether a finger is down. */
void sense_last_touch(int *x, int *y, bool *down, int *count);
/** One raw report from the touch controller (console). */
bool sense_probe(uint8_t raw[10]);
