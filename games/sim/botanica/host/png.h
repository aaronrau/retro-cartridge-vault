#pragma once
#include <stdbool.h>
#include <stdint.h>

bool png_write_rgb565(const char *path, const uint16_t *fb, int w, int h, bool circular_mask);
