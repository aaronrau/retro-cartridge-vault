// POCKET WATCH — Clean One-Shot Boot Atomic SNTP Time Sync using Saved Library NVS Wi-Fi Credentials.
// Connects briefly before 3D SRAM buffers allocate, fetches atomic UTC via NTP, updates ESP32-S3 RTC,
// and cleanly tears down Wi-Fi so the 3D engine gets 100% of Internal SRAM and Dual-Core CPU!
#include "wifi_sync.h"

#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "board.h"
#include "cartlib.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

static const char *TAG = "wifi_sync";
static bool s_synced;
static EventGroupHandle_t s_ev;

#define BIT_GOT_IP BIT0
#define BIT_FAILED BIT1

static void on_wifi_ev(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ev) xEventGroupSetBits(s_ev, BIT_FAILED);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        if (s_ev) xEventGroupSetBits(s_ev, BIT_GOT_IP);
    }
}

void wifi_sync_boot(bool force_sync)
{
    s_synced = false;
    time_t now = time(NULL);
    if (!force_sync && now >= 1700000000LL) {
        ESP_LOGI(TAG, "Hardware RTC already valid (epoch %lld); skipping boot Wi-Fi sync", (long long)now);
        s_synced = true;
        return;
    }

    cartlib_net_t cfg = {0};
    if (!cartlib_get_net(&cfg) || !cfg.ssid[0]) {
        ESP_LOGI(TAG, "No saved Library Wi-Fi credentials; using local RTC/NVS clock");
        return;
    }
    if (board_boot_pressed()) {
        ESP_LOGI(TAG, "BOOT held; skipping Wi-Fi SNTP sync");
        return;
    }

    ESP_LOGI(TAG, "Quick atomic SNTP boot sync on '%s'...", cfg.ssid);
    if (esp_netif_init() != ESP_OK) return;
    esp_err_t ev_err = esp_event_loop_create_default();
    if (ev_err != ESP_OK && ev_err != ESP_ERR_INVALID_STATE) return;

    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    if (!sta) return;

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&wcfg) != ESP_OK) {
        esp_netif_destroy_default_wifi(sta);
        return;
    }

    s_ev = xEventGroupCreate();
    esp_event_handler_instance_t inst_w = NULL, inst_ip = NULL;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_ev, NULL, &inst_w);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_ev, NULL, &inst_ip);

    wifi_config_t w = {0};
    strncpy((char *)w.sta.ssid, cfg.ssid, sizeof(w.sta.ssid) - 1);
    strncpy((char *)w.sta.password, cfg.pass, sizeof(w.sta.password) - 1);
    w.sta.threshold.authmode = cfg.pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;

    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &w);
    esp_wifi_start();

    /* Wait up to 3.8 s for DHCP IP (abort immediately if BOOT pressed or disconnect) */
    EventBits_t bits = 0;
    for (int i = 0; i < 38 && !board_boot_pressed(); i++) {
        bits = xEventGroupWaitBits(s_ev, BIT_GOT_IP | BIT_FAILED, pdFALSE, pdFALSE, pdMS_TO_TICKS(100));
        if (bits & (BIT_GOT_IP | BIT_FAILED)) break;
    }

    if (bits & BIT_GOT_IP) {
        ESP_LOGI(TAG, "Wi-Fi joined; querying atomic NTP (pool.ntp.org / time.google.com)...");
        esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
        esp_sntp_setservername(0, "pool.ntp.org");
        esp_sntp_setservername(1, "time.google.com");
        esp_sntp_init();

        for (int i = 0; i < 30 && !board_boot_pressed(); i++) {
            vTaskDelay(pdMS_TO_TICKS(100));
            if (esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED || time(NULL) >= 1700000000LL) {
                s_synced = true;
                break;
            }
        }
        esp_sntp_stop();
        if (s_synced) {
            ESP_LOGI(TAG, "Atomic NTP synced! UTC epoch = %lld", (long long)time(NULL));
        } else {
            ESP_LOGW(TAG, "NTP timeout; falling back to local RTC/NVS");
        }
    } else {
        ESP_LOGW(TAG, "Wi-Fi connect skipped/failed (bits=0x%lx); offline mode", (unsigned long)bits);
    }

    /* Cleanly tear down Wi-Fi so 100% of Internal SRAM returns to the 3D Pocket Watch engine! */
    esp_wifi_disconnect();
    esp_wifi_stop();
    if (inst_w)  esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, inst_w);
    if (inst_ip) esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, inst_ip);
    esp_wifi_deinit();
    esp_netif_destroy_default_wifi(sta);
    if (s_ev) { vEventGroupDelete(s_ev); s_ev = NULL; }
}

bool wifi_sync_was_ok(void) { return s_synced; }
