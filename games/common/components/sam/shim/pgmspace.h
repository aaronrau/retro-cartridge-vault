// Minimal stand-in for Arduino's <pgmspace.h>: on ESP32 const data is readable directly.
#pragma once
#include <stdint.h>
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t *)(p))
