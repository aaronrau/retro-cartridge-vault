// ESP32-S3 ParkLink 10-Player Multi-Transport Driver:
//   Tier 1: NimBLE BLE 5.0 Connectionless Presence Mesh (Broadcaster + Observer, zero GATT slots)
//   Tier 2: Local Network Wi-Fi UDP Broadcast + Unicast (:8091)
//   Tier 3: Direct WAN IPv4 UDP (decoded from Park Code) + Automatic Internet Cloud Relay (/api/party)
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "park_link.h"

esp_err_t park_net_esp_start(void);
void      park_net_esp_stop(void);
void      park_net_esp_set_ota_busy(bool busy);
void      park_net_esp_notify_state(const park_link_t *pl);
void      park_net_esp_set_network(bool wifi_up, const char *lan_ip, const char *server_url);
void      park_net_esp_request_relay_now(void);

/* Queue an 8 kHz IMA ADPCM Push-to-Talk voice clip for immediate LAN UDP + BLE GATT delivery */
void      park_net_esp_send_voice(const uint8_t *adpcm, size_t len);
/* Synthesize & send a 0.75 s or 2.80 s walkie-talkie test voice clip (for console verification) */
void      park_net_esp_send_test_voice(void);
void      park_net_esp_send_long_test_voice(void);
