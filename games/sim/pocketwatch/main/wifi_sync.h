#pragma once
#include <stdbool.h>

/* Attempt quick one-shot Wi-Fi SNTP atomic time sync at boot using saved Library NVS Wi-Fi credentials.
 * Completely shuts down & deinitializes Wi-Fi before returning so 100% of Internal SRAM is free for 3D! */
void wifi_sync_boot(bool force_sync);
bool wifi_sync_was_ok(void);
