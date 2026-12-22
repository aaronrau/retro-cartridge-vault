#pragma once
#include <stdint.h>

int png_write(const char *path, const uint8_t *rgb, int w, int h);
