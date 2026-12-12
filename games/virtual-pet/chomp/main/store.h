// The pet's save record in flash (see store.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

esp_err_t store_init(void);
/** Append a record (<= 496 bytes). */
bool store_save(const void *rec, size_t n);
/** The newest valid record; bytes read, 0 if none. */
size_t store_load(void *rec, size_t n);
/** Erase every save (console "pet wipe"). */
esp_err_t store_wipe(void);
