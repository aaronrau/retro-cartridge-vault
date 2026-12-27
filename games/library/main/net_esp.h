// Wi-Fi STA + SoftAP setup portal + UDP server discovery + HTTP catalog & OTA installer.
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "lib.h"

esp_err_t net_esp_start(void);
void      net_esp_request_sync(void);
void      net_esp_request_install(const lib_game_t *game);
void      net_esp_request_os_update(const lib_os_update_t *upd);
void      net_esp_ap_start(void);
void      net_esp_ap_stop(void);
void      net_esp_set_wifi(const char *ssid, const char *pass);
void      net_esp_set_server(const char *url);
void      net_esp_use_default_server(void);
void      net_esp_find_lan(void);
bool      net_esp_is_default_server(const char *url);
void      net_esp_request_scan(void);
void      net_esp_prepare_sleep(void);
