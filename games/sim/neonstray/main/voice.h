#pragma once
#include <stdbool.h>
#include "esp_err.h"

esp_err_t voice_start(void);
float     voice_mic_level(void);
bool      voice_is_ready(void);
