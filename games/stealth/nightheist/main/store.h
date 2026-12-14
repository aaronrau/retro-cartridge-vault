// Crypt Rush persistent save store ("crypt" 64 KB partition magic CRP1 + NVS fallback).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

esp_err_t store_init(void);
bool      store_save(const void *rec, size_t n);
size_t    store_load(void *rec, size_t n);
esp_err_t store_wipe(void);
